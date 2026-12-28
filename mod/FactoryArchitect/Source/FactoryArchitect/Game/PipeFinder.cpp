#include "PipeFinder.h"

#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableManufacturer.h"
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

TOptional<FPipeNear> Found(const TNearPort<UFGPipeConnectionComponent>& Near) { return Near.Port != nullptr ? FPipeNear{Near.Port, Near.Away} : TOptional<FPipeNear>(); }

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

TOptional<FPipeNear> PipeOutletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius)
{
	return PipePorts::Found(PortNear<UFGPipeConnectionComponent>(World, Eye, Aim, Radius, [](const UFGPipeConnectionComponent& Port) { return PipePorts::Carries(Port) && Port.GetPipeConnectionType() != EPipeConnectionType::PCT_CONSUMER; }));
}

TOptional<FPipeNear> PipeInletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, const UFGPipeConnectionComponent& Outlet)
{
	return PipePorts::Found(PortNear<UFGPipeConnectionComponent>(World, Eye, Aim, Radius, [&](const UFGPipeConnectionComponent& Port) { return &Port != &Outlet && PipePorts::Carries(Port) && Port.GetPipeConnectionType() != EPipeConnectionType::PCT_PRODUCER; }));
}

FPipeSide SideOf(const UFGPipeConnectionComponent& Start, double Lift)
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

FPipeSupply SupplyOf(const FPipeSide& Side)
{
	FPipeSupply Supply;
	for (const UFGPipeConnectionComponent* Port : Side.Makers)
	{
		const PipePorts::FFlows Flows = PipePorts::MadeAt(*Port);
		Supply.bUnknown |= Flows.IsEmpty();
		for (const TPair<TSubclassOf<UFGItemDescriptor>, double>& One : Flows)
		{
			Supply.Items.AddUnique(One.Key);
			Supply.PerMinute += One.Value;
		}
	}
	for (const UFGPipeConnectionComponent* Port : Side.Takers)
	{
		Supply.PerMinute -= Supply.Items.Num() == 1 ? PipePorts::UsedAt(*Port, Supply.Items[0]).PerMinute.value_or(0.0) : 0.0;
	}
	Supply.PerMinute = FMath::Max(0.0, Supply.PerMinute);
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

TArray<FBeltBox> PipeBoxes(const FPipeLink& Link)
{
	const auto OwnerOf = [](const TWeakObjectPtr<UFGPipeConnectionComponent>& Port) { return Port.IsValid() ? Port->GetOwner() : nullptr; };
	return RouteBoxes(Link.Route, OwnerOf(Link.Outlet), OwnerOf(Link.Inlet));
}
}
