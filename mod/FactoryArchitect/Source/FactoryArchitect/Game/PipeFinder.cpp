#include "PipeFinder.h"

#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildablePipeline.h"
#include "Buildables/FGBuildablePipelineJunction.h"
#include "Buildables/FGBuildablePipelinePump.h"
#include "Buildables/FGBuildablePole.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "FGFluidIntegrantInterface.h"
#include "FGPipeConnectionComponent.h"
#include "FGPipeConnectionFactory.h"
#include "PortSearch.h"
#include "Resources/FGExtractableResourceInterface.h"

using namespace FactoryArchitect;

namespace ArchitectGame
{
namespace PipePorts
{
constexpr double Centimetres = 100.0;
constexpr double LitresEach = 1000.0;
constexpr int32 MostPipes = 4000;

using FFlows = TMap<TSubclassOf<UFGItemDescriptor>, double>;

bool IsFluidItem(TSubclassOf<UFGItemDescriptor> Item)
{
	const EResourceForm Form = UFGItemDescriptor::GetForm(Item);
	return Form == EResourceForm::RF_LIQUID || Form == EResourceForm::RF_GAS;
}

// 받침대와 벽 구멍의 연결구에는 유체가 흐르지 않는다.
bool Carries(const UFGPipeConnectionComponent& Port) { return Port.GetPipeConnectionType() != EPipeConnectionType::PCT_SNAP_ONLY && !Port.GetOwner()->IsA<AFGBuildablePole>(); }

bool HasLift(const UFGPipeConnectionComponent& Port)
{
	const FBoolProperty* Applies = FindFProperty<FBoolProperty>(Port.GetClass(), TEXT("mApplyAdditionalPressure"));
	return Applies != nullptr && Applies->GetPropertyValue_InContainer(&Port);
}

// 기계의 연결구마다 정해진 재료가 있으면 그것만 낸다.
FFlows FlowsAt(const AFGBuildableManufacturer& Machine, UFGPipeConnectionComponent& Port, const TArray<FItemAmount>& Amounts, double Boost)
{
	FFlows Flows;
	const double Seconds = Machine.GetProductionCycleTimeForRecipe(Machine.GetCurrentRecipe()) / FMath::Max(0.01, static_cast<double>(Machine.GetPendingPotential()));
	const int32 Slot = Port.GetInventoryAccessIndex();
	const bool bOwnSlot = Amounts.IsValidIndex(Slot) && IsFluidItem(Amounts[Slot].ItemClass);
	for (int32 Index = 0; Index < Amounts.Num() && Seconds > 0.0; ++Index)
	{
		if (IsFluidItem(Amounts[Index].ItemClass) && (!bOwnSlot || Index == Slot))
		{
			Flows.FindOrAdd(Amounts[Index].ItemClass) += Amounts[Index].Amount * Boost / LitresEach * 60.0 / Seconds;
		}
	}
	return Flows;
}

// 비어 있으면 무엇이 나올지 알 수 없다.
FFlows MadeAt(const UFGPipeConnectionComponent& Port)
{
	const AActor* Owner = Port.GetOwner();
	if (const AFGBuildableResourceExtractor* Extractor = Cast<AFGBuildableResourceExtractor>(Owner))
	{
		const TScriptInterface<IFGExtractableResourceInterface> Resource = Extractor->GetExtractableResource();
		const TSubclassOf<UFGItemDescriptor> Item = Resource.GetInterface() != nullptr ? TSubclassOf<UFGItemDescriptor>(Resource->GetResourceClass()) : nullptr;
		return IsFluidItem(Item) ? FFlows{{Item, Extractor->GetExtractionPerMinute()}} : FFlows();
	}
	const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Owner);
	return Machine != nullptr && Machine->GetCurrentRecipe() ? FlowsAt(*Machine, const_cast<UFGPipeConnectionComponent&>(Port), UFGRecipe::GetProducts(Machine->GetCurrentRecipe()), Machine->GetPendingProductionBoost()) : FFlows();
}

FPipeNeed UsedAt(const UFGPipeConnectionComponent& Port, TSubclassOf<UFGItemDescriptor> Item)
{
	const AActor* Owner = Port.GetOwner();
	if (const AFGBuildableGeneratorFuel* Generator = Cast<AFGBuildableGeneratorFuel>(Owner))
	{
		if (Generator->GetRequiresSupplementalResource() && Generator->GetSupplementalResourceClass() == Item)
		{
			return {false, Generator->GetSupplementalConsumptionRateMaximum() * 60.0};
		}
		const double Energy = UFGItemDescriptor::GetEnergyValue(Item) * LitresEach;
		const bool bBurns = Generator->IsValidFuel(Item) && Energy > 0.0;
		return {!bBurns, bBurns ? Generator->GetPowerProductionCapacity() * 60.0 / Energy : std::optional<double>()};
	}
	const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Owner);
	if (Machine == nullptr || !Machine->GetCurrentRecipe())
	{
		return {};
	}
	const FFlows Flows = FlowsAt(*Machine, const_cast<UFGPipeConnectionComponent&>(Port), UFGRecipe::GetIngredients(Machine->GetWorld(), Machine->GetCurrentRecipe()), 1.0);
	const double* Mine = Flows.Find(Item);
	return {Mine == nullptr, Mine != nullptr ? *Mine : std::optional<double>()};
}
}

namespace PipePorts
{
FPipeSide Follow(const UFGPipeConnectionComponent& Start, bool bBothWays, double Lift)
{
	struct FStep
	{
		const UFGPipeConnectionComponent* Port;
		// 여기까지 오는 길에 펌프가 액체를 올려 준다.
		bool bPumped;
	};
	FPipeSide Side;
	Side.Top = Start.GetConnectorLocation().Z / PipePorts::Centimetres;
	TSet<const AActor*> Seen;
	TArray<FStep> Open{{&Start, false}};
	if (bBothWays && Start.IsConnected() && Start.GetPipeConnection() != nullptr)
	{
		Open.Add({Start.GetPipeConnection(), false});
	}
	while (!Open.IsEmpty() && Seen.Num() < PipePorts::MostPipes)
	{
		const FStep Step = Open.Pop();
		const UFGPipeConnectionComponent& Port = *Step.Port;
		const AActor* Owner = Port.GetOwner();
		const double Height = Port.GetConnectorLocation().Z / PipePorts::Centimetres;
		Side.Ends.Add(&Port);
		if (Cast<IFGFluidIntegrantInterface>(Owner) == nullptr)
		{
			const bool bTakes = Port.GetPipeConnectionType() == EPipeConnectionType::PCT_CONSUMER;
			(bTakes ? Side.Takers : Side.Makers).AddUnique(&Port);
			if (!bTakes && Lift > 0.0)
			{
				Side.Sources.push_back({Height, PipePorts::HasLift(Port) ? Lift : 0.0});
			}
			Side.Top = bTakes && !Step.bPumped ? FMath::Max(Side.Top, Height) : Side.Top;
			continue;
		}
		if (Seen.Contains(Owner))
		{
			continue;
		}
		Seen.Add(Owner);
		Side.Held = Port.GetFluidDescriptor() ? Port.GetFluidDescriptor() : Side.Held;
		const AFGBuildablePipelinePump* Pump = Cast<AFGBuildablePipelinePump>(Owner);
		const double Raise = Pump != nullptr ? Pump->GetDesignHeadLift() : 0.0;
		if (Raise > 0.0 && Lift > 0.0 && Port.GetPipeConnectionType() == EPipeConnectionType::PCT_PRODUCER)
		{
			Side.Sources.push_back({Height, Raise});
		}
		const bool bPumped = Step.bPumped || (Raise > 0.0 && Port.GetPipeConnectionType() == EPipeConnectionType::PCT_CONSUMER);
		for (const UFGPipeConnectionComponent* Other : TInlineComponentArray<UFGPipeConnectionComponent*>(Owner))
		{
			Side.Ends.Add(Other);
			if (Other != &Port && Other->IsConnected() && Other->GetPipeConnection() != nullptr)
			{
				Open.Add({Other->GetPipeConnection(), bPumped});
			}
		}
	}
	return Side;
}

// 이음매에는 연결구 둘이 겹쳐 있다. 고른 공장이나 기계 쪽의 것을 낸다.
UFGPipeConnectionComponent* InnerOf(UFGPipeConnectionComponent& Port, bool bOutlet)
{
	UFGPipeConnectionComponent* Other = Port.IsConnected() ? Cast<UFGPipeConnectionComponent>(Port.GetPipeConnection()) : nullptr;
	const auto Score = [bOutlet](const UFGPipeConnectionComponent& One) {
		const FPipeSide Side = Follow(One, false, 0.0);
		return ((bOutlet ? Side.Makers : Side.Takers).IsEmpty() ? 0 : 1) + ((bOutlet ? Side.Takers : Side.Makers).IsEmpty() ? 2 : 0);
	};
	if (Other == nullptr)
	{
		return &Port;
	}
	const int32 Mine = Score(Port);
	const int32 Theirs = Score(*Other);
	return Theirs > Mine || (Theirs == Mine && Other->GetUniqueID() < Port.GetUniqueID()) ? Other : &Port;
}

TOptional<FPipeNear> FoundJoint(const TNearPort<UFGPipeConnectionComponent>& Near, bool bOutlet) { return Near.Port != nullptr ? FPipeNear{InnerOf(*Near.Port, bOutlet), Near.Away} : TOptional<FPipeNear>(); }
}

TOptional<FPipeNear> PipeOutletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, bool bJoined)
{
	return PipePorts::FoundJoint(PortNear<UFGPipeConnectionComponent>(World, Eye, Aim, Radius, [](const UFGPipeConnectionComponent& Port) { return PipePorts::Carries(Port) && Port.GetPipeConnectionType() != EPipeConnectionType::PCT_CONSUMER; }, bJoined), true);
}

TOptional<FPipeNear> PipeInletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, const UFGPipeConnectionComponent& Outlet, bool bJoined)
{
	return PipePorts::FoundJoint(PortNear<UFGPipeConnectionComponent>(World, Eye, Aim, Radius, [&](const UFGPipeConnectionComponent& Port) { return &Port != &Outlet && PipePorts::Carries(Port) && Port.GetPipeConnectionType() != EPipeConnectionType::PCT_PRODUCER; }, bJoined), false);
}

LinkOutlet FPipeSplice::Outlet() const { return Port.IsValid() ? Line : SideOutlet(Line, Side); }

LinkTarget FPipeSplice::Inlet() const { return Port.IsValid() ? LinkTarget{Line.At, -Line.OutX, -Line.OutY} : SideInlet(Line, Side); }

const AActor* FPipeSplice::Owner() const { return Port.IsValid() ? Port->GetOwner() : Pipe.Get(); }

FVector FPipeSplice::Along() const { return FVector(Line.OutX, Line.OutY, Slope).GetSafeNormal(); }

FTransform FPipeSplice::Site() const { return FTransform((Side > 0.0 ? -Along() : Along()).Rotation(), FVector(Line.At.X, Line.At.Y, Line.At.Z) * PipePorts::Centimetres); }

TArray<FPipeSplice> PipeSplicesAt(const UFGPipeConnectionComponent& Port)
{
	constexpr double Level = 0.2;
	constexpr double Straight = 0.9995;
	constexpr double Reach = 200.0;
	constexpr int32 MostSplices = 12;
	constexpr double Steepest = 1.0;
	// 큰 파이프망에서 화면이 멈추지 않게 한다.
	constexpr int32 EnoughSplices = 96;
	TArray<FPipeSplice> Splices;
	TSet<const AActor*> Seen;
	const auto AddPipe = [&](const AFGBuildablePipeline& Pipe, TArray<FPipeSplice>& Into) {
		for (const double Offset : SpliceOffsets(Pipe.GetLength() / PipePorts::Centimetres))
		{
			FVector At;
			FVector Along;
			bool bStraight = true;
			Pipe.GetLocationAndDirectionAtOffset(Offset * PipePorts::Centimetres, At, Along);
			for (const double Away : {-Reach, Reach})
			{
				FVector Unused;
				FVector Beside;
				Pipe.GetLocationAndDirectionAtOffset(Offset * PipePorts::Centimetres + Away, Unused, Beside);
				bStraight = bStraight && (Beside.GetSafeNormal() | Along.GetSafeNormal()) >= Straight;
			}
			const FVector Flat = Along.GetSafeNormal2D();
			if (bStraight && FMath::Abs(Along.Z) <= Steepest * Along.Size2D())
			{
				const FVector Middle = At / PipePorts::Centimetres;
				Into.Add({const_cast<AFGBuildablePipeline*>(&Pipe), Offset, nullptr, {{Middle.X, Middle.Y, Middle.Z}, Flat.X, Flat.Y}, 1.0, Along.Z / Along.Size2D()});
			}
		}
	};
	TArray<const UFGPipeConnectionComponent*> Branches;
	const auto Walk = [&](const UFGPipeConnectionComponent* Enter) {
		TArray<FPipeSplice> Found;
		while (Enter != nullptr && !Seen.Contains(Enter->GetOwner()))
		{
			const AFGBuildablePipeline* Pipe = Cast<AFGBuildablePipeline>(Enter->GetOwner());
			if (Pipe == nullptr)
			{
				break;
			}
			Seen.Add(Pipe);
			AddPipe(*Pipe, Found);
			const UFGPipeConnectionComponent* Leave = Enter == Pipe->GetPipeConnection0() ? Pipe->GetPipeConnection1() : Pipe->GetPipeConnection0();
			Enter = Leave->IsConnected() ? Cast<UFGPipeConnectionComponent>(Leave->GetPipeConnection()) : nullptr;
		}
		const int32 Kept = FMath::Min(Found.Num(), MostSplices);
		for (int32 Index = 0; Index < Kept; ++Index)
		{
			for (const double Side : {1.0, -1.0})
			{
				Splices.Add_GetRef(Found[Found.Num() <= MostSplices ? Index : Index * (Found.Num() - 1) / (MostSplices - 1)]).Side = Side;
			}
		}
		const AFGBuildablePipelineJunction* Cross = Enter != nullptr ? Cast<AFGBuildablePipelineJunction>(Enter->GetOwner()) : nullptr;
		if (Cross != nullptr && !Seen.Contains(Cross))
		{
			Seen.Add(Cross);
			for (UFGPipeConnectionComponent* Free : TInlineComponentArray<UFGPipeConnectionComponent*>(Cross))
			{
				if (!PipePorts::Carries(*Free))
				{
					continue;
				}
				if (Free->IsConnected())
				{
					Branches.Add(Cast<UFGPipeConnectionComponent>(Free->GetPipeConnection()));
				}
				else if (FMath::Abs(Free->GetConnectorNormal().Z) <= Level)
				{
					Splices.Add({nullptr, 0.0, Free, OutletOf(*Free)});
				}
			}
		}
	};
	const auto WalkAll = [&](const UFGPipeConnectionComponent* Enter) {
		Branches = {Enter};
		for (int32 Index = 0; Index < Branches.Num() && Splices.Num() < EnoughSplices; ++Index)
		{
			Walk(Branches[Index]);
		}
	};
	// 공장의 출구와 입구는 뒤쪽이 건물 안이다 → 바깥쪽을 먼저 본다.
	WalkAll(Port.IsConnected() ? Cast<UFGPipeConnectionComponent>(Port.GetPipeConnection()) : nullptr);
	if (Splices.IsEmpty())
	{
		WalkAll(&Port);
	}
	return Splices;
}

FPipeSide SideOf(const UFGPipeConnectionComponent& Start, double Lift) { return PipePorts::Follow(Start, true, Lift); }

FPipeSupply SupplyOf(const FPipeSide& Side, TSubclassOf<UFGItemDescriptor> Docked)
{
	FPipeSupply Supply;
	int32 Docks = 0;
	for (const UFGPipeConnectionComponent* Port : Side.Makers)
	{
		Docks += HeldAt(*Port->GetOwner(), true, Supply.Held) ? 1 : 0;
		const PipePorts::FFlows Flows = PipePorts::MadeAt(*Port);
		Supply.bUnknown |= Flows.IsEmpty();
		for (const TPair<TSubclassOf<UFGItemDescriptor>, double>& One : Flows)
		{
			Supply.Items.AddUnique(One.Key);
			Supply.Made += One.Value;
		}
	}
	Supply.bDock = Docks > 0 && Docks == Side.Makers.Num();
	if (Side.Held)
	{
		Supply.Held.AddUnique(Side.Held);
	}
	if (Docked)
	{
		Supply.Items = {Docked};
	}
	for (const UFGPipeConnectionComponent* Port : Side.Takers)
	{
		Supply.Used += Supply.Items.Num() == 1 ? PipePorts::UsedAt(*Port, Supply.Items[0]).PerMinute.value_or(0.0) : 0.0;
	}
	Supply.PerMinute = FMath::Max(0.0, Supply.Made - Supply.Used);
	return Supply;
}

FPipeNeed NeedOf(const FPipeSide& Side, TSubclassOf<UFGItemDescriptor> Item)
{
	FPipeNeed Need;
	Need.bRefuses = Side.Held && Side.Held != Item;
	for (const UFGPipeConnectionComponent* Port : Side.Takers)
	{
		const FPipeNeed One = PipePorts::UsedAt(*Port, Item);
		Need.bRefuses |= One.bRefuses;
		Need.PerMinute = One.PerMinute ? Need.PerMinute.value_or(0.0) + *One.PerMinute : Need.PerMinute;
	}
	double Coming = 0.0;
	for (const UFGPipeConnectionComponent* Port : Side.Makers)
	{
		const PipePorts::FFlows Flows = PipePorts::MadeAt(*Port);
		const double* Mine = Flows.Find(Item);
		Need.bRefuses |= Mine == nullptr && !Flows.IsEmpty();
		Coming += Mine != nullptr ? *Mine : 0.0;
	}
	Need.PerMinute = Need.PerMinute ? FMath::Max(0.0, *Need.PerMinute - Coming) : Need.PerMinute;
	return Need;
}

TArray<TSubclassOf<UFGItemDescriptor>> WantedAt(const FPipeSide& Side)
{
	TArray<TSubclassOf<UFGItemDescriptor>> Wanted;
	if (Side.Held)
	{
		Wanted.Add(Side.Held);
	}
	for (const UFGPipeConnectionComponent* Port : Side.Takers)
	{
		const AFGBuildableGeneratorFuel* Generator = Cast<AFGBuildableGeneratorFuel>(Port->GetOwner());
		if (Generator != nullptr && Generator->GetRequiresSupplementalResource())
		{
			Wanted.AddUnique(Generator->GetSupplementalResourceClass());
		}
		const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Port->GetOwner());
		if (Machine == nullptr || !Machine->GetCurrentRecipe())
		{
			continue;
		}
		for (const TPair<TSubclassOf<UFGItemDescriptor>, double>& One : PipePorts::FlowsAt(*Machine, const_cast<UFGPipeConnectionComponent&>(*Port), UFGRecipe::GetIngredients(Machine->GetWorld(), Machine->GetCurrentRecipe()), 1.0))
		{
			Wanted.AddUnique(One.Key);
		}
	}
	Wanted.RemoveAll([&](const TSubclassOf<UFGItemDescriptor>& Item) {
		const FPipeNeed Need = NeedOf(Side, Item);
		return Need.bRefuses || Need.PerMinute.value_or(1.0) <= 0.0;
	});
	return Wanted;
}

LinkOutlet OutletOf(const UFGPipeConnectionComponent& Port)
{
	const FVector At = Port.GetConnectorLocation() / PipePorts::Centimetres;
	const FVector Out = Port.GetConnectorNormal().GetSafeNormal2D();
	return {{At.X, At.Y, At.Z}, Out.X, Out.Y};
}

LinkTarget TargetOf(const UFGPipeConnectionComponent& Port)
{
	const LinkOutlet Out = OutletOf(Port);
	return {Out.At, -Out.OutX, -Out.OutY};
}

TArray<FBeltBox> PipeSpliceBoxes(const FPipeLink& Link)
{
	const FBox Body(FVector(-90.0, -90.0, -60.0), FVector(90.0, 90.0, 60.0));
	TArray<FBeltBox> Boxes;
	for (const TOptional<FPipeSplice>* One : {&Link.Fork, &Link.Join})
	{
		if (One->IsSet() && (*One)->Pipe.IsValid())
		{
			Boxes.Add({(*One)->Site(), Body, (*One)->Pipe.Get()});
		}
	}
	return Boxes;
}

TArray<FBeltBox> PipeBoxes(const FPipeLink& Link)
{
	const auto OwnerOf = [](const TOptional<FPipeSplice>& Splice, const TWeakObjectPtr<UFGPipeConnectionComponent>& Port) { return Splice ? Splice->Owner() : Port.IsValid() ? Port->GetOwner() : nullptr; };
	return RouteBoxes(Link.Route, OwnerOf(Link.Fork, Link.Outlet), OwnerOf(Link.Join, Link.Inlet));
}
}
