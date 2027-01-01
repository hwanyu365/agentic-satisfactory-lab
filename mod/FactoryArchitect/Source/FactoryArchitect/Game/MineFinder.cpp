#include "MineFinder.h"

#include "Buildables/FGBuildableConveyorAttachment.h"
#include "Buildables/FGBuildableConveyorBase.h"
#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableDockingStation.h"
#include "Buildables/FGBuildablePipeBase.h"
#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "Buildables/FGBuildableSplitterSmart.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGFactoryConnectionComponent.h"
#include "FGInventoryComponent.h"
#include "PortSearch.h"
#include "Resources/FGResourceNode.h"

using namespace FactoryArchitect;

namespace ArchitectGame
{
namespace
{
constexpr double Centimeters = 100.0;
constexpr int32 MostVisited = 4000;

using FPorts = TInlineComponentArray<UFGFactoryConnectionComponent*>;

const AActor* Beyond(const UFGFactoryConnectionComponent* Port)
{
	return Port != nullptr && Port->IsConnected() ? Port->GetConnection()->GetOwner() : nullptr;
}

// 벨트와 갈림길이 물건을 넘기는 쪽, bUp 이면 받는 쪽의 건물.
TArray<const AActor*> Neighbours(const AActor& From, bool bUp)
{
	TArray<const AActor*> Found;
	if (const AFGBuildableConveyorBase* Belt = Cast<AFGBuildableConveyorBase>(&From))
	{
		Found.Add(Beyond(bUp ? Belt->GetConnection0() : Belt->GetConnection1()));
	}
	else if (From.IsA<AFGBuildableConveyorAttachment>())
	{
		for (const UFGFactoryConnectionComponent* Port : FPorts(&From))
		{
			if (Port->GetDirection() == (bUp ? EFactoryConnectionDirection::FCD_INPUT : EFactoryConnectionDirection::FCD_OUTPUT))
			{
				Found.Add(Beyond(Port));
			}
		}
	}
	Found.Remove(nullptr);
	return Found;
}

// 이어진 벨트의 끝까지 가며 지나온 것을 모두 낸다.
TSet<const AActor*> Follow(TArray<const AActor*> Open, bool bUp)
{
	TSet<const AActor*> Seen(Open);
	while (!Open.IsEmpty() && Seen.Num() < MostVisited)
	{
		for (const AActor* Next : Neighbours(*Open.Pop(), bUp))
		{
			if (!Seen.Contains(Next))
			{
				Seen.Add(Next);
				Open.Add(Next);
			}
		}
	}
	return Seen;
}

TSet<const AActor*> Follow(const AActor& From, bool bUp) { return Follow(TArray<const AActor*>{&From}, bUp); }

bool IsOnBelts(const AActor* One) { return One->IsA<AFGBuildableConveyorBase>() || One->IsA<AFGBuildableConveyorAttachment>(); }

// 기계마다 재료가 대는 만큼 도는 비율.
using FRunning = TMap<const AActor*, double>;

double RunsAt(const AFGBuildableManufacturer& Machine, FRunning& Running);

double GivenBy(const AActor& One, TSubclassOf<UFGItemDescriptor> Item, FRunning& Running)
{
	if (const AFGBuildableResourceExtractor* Miner = Cast<AFGBuildableResourceExtractor>(&One))
	{
		const AFGResourceNode* Node = Cast<AFGResourceNode>(Miner->GetExtractableResource().GetObject());
		return Node != nullptr && Node->GetResourceClass() == Item ? Miner->GetExtractionPerMinute() : 0.0;
	}
	const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(&One);
	const TSubclassOf<UFGRecipe> Recipe = Machine != nullptr ? Machine->GetCurrentRecipe() : nullptr;
	if (!Recipe)
	{
		return 0.0;
	}
	const TArray<FItemAmount> Products = UFGRecipe::GetProducts(Recipe);
	const FItemAmount* Mine = Products.FindByPredicate([&](const FItemAmount& Each) { return Each.ItemClass == Item; });
	const double Seconds = Machine->GetProductionCycleTimeForRecipe(Recipe) / FMath::Max(0.01, static_cast<double>(Machine->GetPendingPotential()));
	return Mine != nullptr && Seconds > 0.0 ? Mine->Amount * Machine->GetPendingProductionBoost() * 60.0 / Seconds * RunsAt(*Machine, Running) : 0.0;
}

// 기계가 가득 돌 때 쓰는 양. 쓰지 않으면 0 이다.
double EatenBy(const AActor& One, TSubclassOf<UFGItemDescriptor> Item)
{
	if (const AFGBuildableGeneratorFuel* Generator = Cast<AFGBuildableGeneratorFuel>(&One))
	{
		const double Energy = UFGItemDescriptor::GetEnergyValue(Item);
		return Generator->IsValidFuel(Item) && Energy > 0.0 ? Generator->GetPowerProductionCapacity() * 60.0 / Energy : 0.0;
	}
	const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(&One);
	const TSubclassOf<UFGRecipe> Recipe = Machine != nullptr ? Machine->GetCurrentRecipe() : nullptr;
	if (!Recipe)
	{
		return 0.0;
	}
	const TArray<FItemAmount> Needed = UFGRecipe::GetIngredients(Machine->GetWorld(), Recipe);
	const FItemAmount* Mine = Needed.FindByPredicate([&](const FItemAmount& Each) { return Each.ItemClass == Item; });
	const double Seconds = Machine->GetProductionCycleTimeForRecipe(Recipe) / FMath::Max(0.01, static_cast<double>(Machine->GetPendingPotential()));
	return Mine != nullptr && Seconds > 0.0 ? Mine->Amount * 60.0 / Seconds : 0.0;
}

FMineInlet InletAt(UFGFactoryConnectionComponent& Port)
{
	const FVector At = Port.GetConnectorLocation();
	const FVector Flat = (-Port.GetConnectorNormal()).GetSafeNormal2D();
	return {&Port, {{At.X / Centimeters, At.Y / Centimeters, At.Z / Centimeters}, Flat.X, Flat.Y}};
}

FName SlotOn(const AActor& Machine, const UFGFactoryConnectionComponent& Inlet, const TSet<const AActor*>& Reached)
{
	for (const UFGFactoryConnectionComponent* Port : FPorts(&Machine))
	{
		if (Port == &Inlet || (Port->GetDirection() == EFactoryConnectionDirection::FCD_INPUT && Reached.Contains(Beyond(Port))))
		{
			return Port->GetFName();
		}
	}
	return NAME_None;
}

bool Gives(const AActor& Source, TSubclassOf<UFGItemDescriptor> Raw)
{
	if (const AFGBuildableResourceExtractor* Miner = Cast<AFGBuildableResourceExtractor>(&Source))
	{
		const AFGResourceNode* Node = Cast<AFGResourceNode>(Miner->GetExtractableResource().GetObject());
		return Node != nullptr && Node->GetResourceClass() == Raw;
	}
	TArray<TSubclassOf<UFGItemDescriptor>> Held;
	if (HeldAt(Source, false, Held))
	{
		return Held.Contains(Raw);
	}
	const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(&Source);
	return Machine != nullptr && Machine->GetCurrentRecipe() && UFGRecipe::GetProducts(Machine->GetCurrentRecipe()).ContainsByPredicate([&](const FItemAmount& One) { return One.ItemClass == Raw; });
}

// Aimed 로 들어오는 것은 세지 않는다.
bool IsFedElsewhere(const AActor& Machine, const UFGFactoryConnectionComponent& Aimed, const TSet<const AActor*>& Ours, TSubclassOf<UFGItemDescriptor> Raw)
{
	for (const UFGFactoryConnectionComponent* Port : FPorts(&Machine))
	{
		const AActor* Before = Port != &Aimed && Port->GetDirection() == EFactoryConnectionDirection::FCD_INPUT ? Beyond(Port) : nullptr;
		if (Before == nullptr || Ours.Contains(Before))
		{
			continue;
		}
		for (const AActor* One : Follow(*Before, true))
		{
			if (Gives(*One, Raw))
			{
				return true;
			}
		}
	}
	return false;
}
}

AFGResourceNode* NodeNear(UWorld& World, const FVector& Near, double Radius)
{
	// 채굴기가 선 광맥은 채굴기의 어디를 바라봐도 찾는다.
	constexpr double MinerTall = 2500.0;
	AFGResourceNode* Best = nullptr;
	double Closest = Radius;
	for (TActorIterator<AFGResourceNode> Node(&World); Node; ++Node)
	{
		const FVector At = Node->GetActorLocation();
		const bool bUsed = Node->IsOccupied();
		const double Away = bUsed && Near.Z > At.Z - Radius && Near.Z < At.Z + MinerTall ? FVector::Dist2D(At, Near) : FVector::Dist(At, Near);
		if (Away <= Closest && (bUsed || Node->CanPlaceResourceExtractor()) && Node->GetResourceNodeType() == EResourceNodeType::Node && Node->GetResourceClass() && UFGItemDescriptor::GetForm(Node->GetResourceClass()) == EResourceForm::RF_SOLID)
		{
			Best = *Node;
			Closest = Away;
		}
	}
	return Best;
}

namespace
{
TNearPort<UFGFactoryConnectionComponent> BeltPortNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, EFactoryConnectionDirection Direction, bool bJoined)
{
	return PortNear<UFGFactoryConnectionComponent>(World, Eye, Aim, Radius, [Direction](const UFGFactoryConnectionComponent& Port) { return Port.GetDirection() == Direction; }, bJoined);
}
}

TOptional<FMineInlet> InletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, bool bJoined)
{
	UFGFactoryConnectionComponent* Port = BeltPortNear(World, Eye, Aim, Radius, EFactoryConnectionDirection::FCD_INPUT, bJoined).Port;
	return Port != nullptr ? InletAt(*Port) : TOptional<FMineInlet>();
}

TOptional<FLinkOutlet> OutletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, bool bJoined)
{
	const TNearPort<UFGFactoryConnectionComponent> Near = BeltPortNear(World, Eye, Aim, Radius, EFactoryConnectionDirection::FCD_OUTPUT, bJoined);
	if (Near.Port == nullptr)
	{
		return {};
	}
	FLinkOutlet Outlet = OutletAt(*Near.Port);
	Outlet.Away = Near.Away;
	return Outlet;
}

FLinkOutlet OutletAt(UFGFactoryConnectionComponent& Port)
{
	const FVector At = Port.GetConnectorLocation() / Centimeters;
	const FVector Out = Port.GetConnectorNormal().GetSafeNormal2D();
	return {&Port, {{At.X, At.Y, At.Z}, Out.X, Out.Y}};
}

namespace
{
double RunsAt(const AFGBuildableManufacturer& Machine, FRunning& Running)
{
	if (const double* Known = Running.Find(&Machine))
	{
		return *Known;
	}
	// 서로의 재료를 대는 기계에서 끝난다.
	Running.Add(&Machine, 1.0);
	TArray<const AActor*> Open;
	for (const UFGFactoryConnectionComponent* Port : FPorts(&Machine))
	{
		if (const AActor* Next = Port->GetDirection() == EFactoryConnectionDirection::FCD_INPUT ? Beyond(Port) : nullptr)
		{
			Open.AddUnique(Next);
		}
	}
	const TSet<const AActor*> Up = Follow(Open, true);
	TArray<const AActor*> Belts;
	for (const AActor* One : Up)
	{
		const AFGBuildableConveyorBase* Belt = Cast<AFGBuildableConveyorBase>(One);
		const AFGBuildableManufacturer* Maker = Cast<AFGBuildableManufacturer>(One);
		if (IsOnBelts(One))
		{
			Belts.Add(One);
		}
		// 비어 있는 입구와 보관함에서는 얼마나 올지 알 수 없다 → 가득 도는 것으로 본다.
		if (Belt != nullptr ? !Belt->GetConnection0()->IsConnected() : !IsOnBelts(One) && !One->IsA<AFGBuildableResourceExtractor>() && (Maker == nullptr || !Maker->GetCurrentRecipe()))
		{
			return 1.0;
		}
	}
	const TSet<const AActor*> Down = Follow(Belts, false);
	double Runs = 1.0;
	for (const FItemAmount& Needed : UFGRecipe::GetIngredients(Machine.GetWorld(), Machine.GetCurrentRecipe()))
	{
		double Given = 0.0;
		for (const AActor* One : Up)
		{
			Given += GivenBy(*One, Needed.ItemClass, Running);
		}
		// 다른 레시피의 기계와 나누는 양은 알 수 없어, 같은 레시피의 기계끼리만 나눈다.
		double Eaten = 0.0;
		for (const AActor* One : Down)
		{
			const AFGBuildableManufacturer* Other = Cast<AFGBuildableManufacturer>(One);
			Eaten += Other != nullptr && Other->GetCurrentRecipe() == Machine.GetCurrentRecipe() ? EatenBy(*Other, Needed.ItemClass) : 0.0;
		}
		Runs = Given > 0.0 && Eaten > 0.0 ? FMath::Min(Runs, Given / Eaten) : Runs;
	}
	Running.Add(&Machine, Runs);
	return Runs;
}
}

bool HeldAt(const AActor& One, bool bFluid, TArray<TSubclassOf<UFGItemDescriptor>>& Held)
{
	const AFGBuildableDockingStation* Stop = Cast<AFGBuildableDockingStation>(&One);
	const AFGBuildableTrainPlatformCargo* Platform = Cast<AFGBuildableTrainPlatformCargo>(&One);
	const UFGInventoryComponent* Load = Stop != nullptr ? Stop->GetInventory() : Platform != nullptr ? Platform->GetInventory() : nullptr;
	if (Load != nullptr)
	{
		TArray<FInventoryStack> Stacks;
		Load->GetInventoryStacks(Stacks);
		for (const FInventoryStack& Stack : Stacks)
		{
			const TSubclassOf<UFGItemDescriptor> Item = Stack.Item.GetItemClass();
			if (Stack.HasItems() && (UFGItemDescriptor::GetForm(Item) != EResourceForm::RF_SOLID) == bFluid)
			{
				Held.AddUnique(Item);
			}
		}
	}
	return Stop != nullptr || Platform != nullptr;
}

FString ChooseDocked(const TArray<TSubclassOf<UFGItemDescriptor>>& Held, const TArray<TSubclassOf<UFGItemDescriptor>>& Wanted, TSubclassOf<UFGItemDescriptor>& Item)
{
	TArray<TSubclassOf<UFGItemDescriptor>> Known;
	const auto Number = [&Known](const TArray<TSubclassOf<UFGItemDescriptor>>& Items) {
		std::vector<std::size_t> Numbers;
		for (const TSubclassOf<UFGItemDescriptor>& One : Items)
		{
			Numbers.push_back(static_cast<std::size_t>(Known.AddUnique(One)));
		}
		return Numbers;
	};
	const std::vector<std::size_t> Loaded = Number(Held);
	const std::variant<std::size_t, DockProblem> Sent = DockItem(Loaded, Number(Wanted));
	const auto TwoOf = [](const TArray<TSubclassOf<UFGItemDescriptor>>& Items) { return FString::Printf(TEXT("%s, %s"), *UFGItemDescriptor::GetItemName(Items[0]).ToString(), *UFGItemDescriptor::GetItemName(Items[1]).ToString()); };
	if (const std::size_t* Found = std::get_if<std::size_t>(&Sent))
	{
		Item = Known[static_cast<int32>(*Found)];
		return FString();
	}
	switch (std::get<DockProblem>(Sent))
	{
	case DockProblem::Mixed: return FString::Printf(TEXT("하역장에 두 가지 이상이 실려 있습니다 (%s). 한 가지만 남기고 다시 골라 주세요."), *TwoOf(Held));
	case DockProblem::SeveralWanted: return FString::Printf(TEXT("이 입구는 여러 재료를 받습니다 (%s). 하역장에 보낼 것을 먼저 내린 뒤 이어 주세요."), *TwoOf(Wanted));
	default: return TEXT("이 입구에 무엇을 보낼지 알 수 없습니다. 하역장에 보낼 것을 먼저 내린 뒤 이어 주세요.");
	}
}

FOutletFlow FlowOf(const UFGFactoryConnectionComponent& Outlet)
{
	FRunning Running;
	int32 Docks = 0;
	int32 Others = 0;
	FOutletFlow Flow;
	const auto Give = [&](TSubclassOf<UFGItemDescriptor> Item, double PerMinute) {
		if (UFGItemDescriptor::GetForm(Item) == EResourceForm::RF_SOLID)
		{
			Flow.Items.AddUnique(Item);
			Flow.PerMinute += PerMinute;
		}
	};
	for (const AActor* One : Follow(*Outlet.GetOwner(), true))
	{
		if (IsOnBelts(One))
		{
			continue;
		}
		if (HeldAt(*One, false, Flow.Held))
		{
			++Docks;
			Flow.bUnknown = true;
			continue;
		}
		++Others;
		if (const AFGBuildableResourceExtractor* Miner = Cast<AFGBuildableResourceExtractor>(One))
		{
			const AFGResourceNode* Node = Cast<AFGResourceNode>(Miner->GetExtractableResource().GetObject());
			Flow.bUnknown |= Node == nullptr;
			Give(Node != nullptr ? Node->GetResourceClass() : nullptr, Miner->GetExtractionPerMinute());
			continue;
		}
		const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(One);
		const TSubclassOf<UFGRecipe> Recipe = Machine != nullptr ? Machine->GetCurrentRecipe() : nullptr;
		if (!Recipe)
		{
			Flow.bUnknown = true;
			continue;
		}
		for (const FItemAmount& Product : UFGRecipe::GetProducts(Recipe))
		{
			Give(Product.ItemClass, GivenBy(*Machine, Product.ItemClass, Running));
		}
	}
	Flow.bDock = Docks > 0 && Others == 0;
	return Flow;
}

double UsedFrom(const UFGFactoryConnectionComponent& Outlet, TSubclassOf<UFGItemDescriptor> Item)
{
	const TSet<const AActor*> Up = Follow(*Outlet.GetOwner(), true);
	TArray<const AActor*> Carry;
	for (const AActor* One : Up)
	{
		if (IsOnBelts(One))
		{
			Carry.Add(One);
		}
	}
	if (const AActor* Next = Beyond(&Outlet))
	{
		Carry.AddUnique(Next);
	}
	double Used = 0.0;
	for (const AActor* One : Follow(Carry, false))
	{
		Used += Up.Contains(One) ? 0.0 : EatenBy(*One, Item);
	}
	return Used;
}

LinkOutlet FSplice::Outlet() const { return Port.IsValid() ? Line : SideOutlet(Line, Side); }

LinkTarget FSplice::Inlet() const { return Port.IsValid() ? LinkTarget{Line.At, -Line.OutX, -Line.OutY} : SideInlet(Line, Side); }

const AActor* FSplice::Owner() const { return Port.IsValid() ? Port->GetOwner() : Belt.Get(); }

FTransform FSplice::Site() const { return FTransform(FVector(Line.OutX, Line.OutY, 0.0).Rotation(), FVector(Line.At.X, Line.At.Y, Line.At.Z) * Centimeters); }

FBeltLine LineAt(const UFGFactoryConnectionComponent& Port)
{
	constexpr double Level = 0.2;
	constexpr double Straight = 0.9995;
	constexpr double Reach = 200.0;
	constexpr int32 MostSplices = 12;
	FBeltLine Line;
	TSet<const AActor*> Seen;
	const bool bInlet = Port.GetDirection() == EFactoryConnectionDirection::FCD_INPUT;
	const auto AddBelt = [&](const AFGBuildableConveyorBelt& Belt, TArray<FSplice>& Into) {
		for (const double Offset : SpliceOffsets(Belt.GetLength() / Centimeters))
		{
			FVector At;
			FVector Along;
			bool bStraight = true;
			Belt.GetLocationAndDirectionAtOffset(Offset * Centimeters, At, Along);
			for (const double Away : {-Reach, Reach})
			{
				FVector Unused;
				FVector Beside;
				Belt.GetLocationAndDirectionAtOffset(Offset * Centimeters + Away, Unused, Beside);
				bStraight = bStraight && (Beside.GetSafeNormal() | Along.GetSafeNormal()) >= Straight;
			}
			const FVector Flat = Along.GetSafeNormal2D();
			if (bStraight && FMath::Abs(Along.Z) <= MaxSpliceSlope * Along.Size2D())
			{
				Into.Add({const_cast<AFGBuildableConveyorBelt*>(&Belt), Offset, nullptr, {{At.X / Centimeters, At.Y / Centimeters, At.Z / Centimeters}, Flat.X, Flat.Y}});
			}
		}
	};
	// 다음 갈림길이나 기계까지 따라가 그것을 낸다.
	const auto Walk = [&](const AActor* At, bool bUp, int32 Turn) {
		TArray<FSplice> Found;
		double PerMinute = MAX_dbl;
		while (At != nullptr && !Seen.Contains(At))
		{
			Seen.Add(At);
			const AFGBuildableConveyorBase* Conveyor = Cast<AFGBuildableConveyorBase>(At);
			if (Conveyor == nullptr)
			{
				break;
			}
			PerMinute = FMath::Min(PerMinute, Conveyor->GetSpeed() / 2.0);
			if (const AFGBuildableConveyorBelt* Belt = Cast<AFGBuildableConveyorBelt>(Conveyor))
			{
				AddBelt(*Belt, Found);
			}
			At = Beyond(bUp ? Conveyor->GetConnection0() : Conveyor->GetConnection1());
		}
		const int32 Kept = FMath::Min(Found.Num(), MostSplices);
		for (int32 Index = 0; Index < Kept; ++Index)
		{
			FSplice& One = Line.Splices.Add_GetRef(Found[Found.Num() <= MostSplices ? Index : Index * (Found.Num() - 1) / (MostSplices - 1)]);
			One.Turn = Turn;
			One.PerMinute = PerMinute;
		}
		// 거르는 분배기의 빈 쪽으로는 아무것도 나오지 않을 수 있다.
		if (At != nullptr && At->IsA<AFGBuildableConveyorAttachment>() && !At->IsA<AFGBuildableSplitterSmart>())
		{
			for (UFGFactoryConnectionComponent* Free : FPorts(At))
			{
				if (Free->GetDirection() == Port.GetDirection() && !Free->IsConnected() && FMath::Abs(Free->GetConnectorNormal().Z) <= Level)
				{
					FSplice& One = Line.Splices.Add_GetRef({nullptr, 0.0, Free, OutletAt(*Free).From});
					One.Turn = Turn;
					One.PerMinute = PerMinute;
				}
			}
		}
		Line.PerMinute = Turn == BeyondSplitter ? Line.PerMinute : FMath::Min(Line.PerMinute, PerMinute);
		return At;
	};
	const AActor* Far = Walk(Beyond(&Port), bInlet, 0);
	while (bInlet && Far != nullptr && Far->IsA<AFGBuildableConveyorAttachment>() && !Far->IsA<AFGBuildableSplitterSmart>())
	{
		TArray<UFGFactoryConnectionComponent*, TInlineAllocator<4>> Entries;
		for (UFGFactoryConnectionComponent* One : FPorts(Far))
		{
			if (One->GetDirection() == EFactoryConnectionDirection::FCD_INPUT)
			{
				Entries.Add(One);
			}
		}
		Far = Entries.Num() == 1 ? Walk(Beyond(Entries[0]), true, BeyondSplitter) : nullptr;
	}
	Walk(Port.GetOwner(), !bInlet, BehindPort);
	return Line;
}

bool Feeds(const AActor& Belt, const UFGFactoryConnectionComponent& Outlet) { return Follow(*Outlet.GetOwner(), true).Contains(&Belt); }

bool SharesLine(const UFGFactoryConnectionComponent& Outlet, const UFGFactoryConnectionComponent& Inlet)
{
	const AActor* Before = Beyond(&Inlet);
	const AActor* Into = Inlet.GetOwner();
	return (Before != nullptr && Follow(*Before, true).Contains(Outlet.GetOwner())) || (IsOnBelts(Into) && Follow(*Outlet.GetOwner(), true).Contains(Into));
}

TArray<FMineInlet> InletsBeside(UWorld& World, const FMineInlet& Chosen)
{
	constexpr double Reach = 6000.0;
	constexpr double Same = 10.0;
	const double SameWay = FMath::Cos(FMath::DegreesToRadians(1.0));
	const FVector At = Chosen.Port->GetConnectorLocation();
	const FVector Into(Chosen.Target.IntoX, Chosen.Target.IntoY, 0.0);
	TArray<FMineInlet> Found;
	for (TActorIterator<AFGBuildable> One(&World); One; ++One)
	{
		if (FVector::Dist(One->GetActorLocation(), At) > Reach + FarthestPort || One->IsActorBeingDestroyed())
		{
			continue;
		}
		for (UFGFactoryConnectionComponent* Port : FPorts(*One))
		{
			const FVector Away = Port->GetConnectorLocation() - At;
			const FVector Way = -Port->GetConnectorNormal();
			const bool bOpen = Port != Chosen.Port && Port->GetDirection() == EFactoryConnectionDirection::FCD_INPUT && !Port->IsConnected();
			if (bOpen && FVector::DotProduct(Way, Into) >= SameWay && FMath::Abs(Away.Z) <= Same && FMath::Abs(FVector::DotProduct(Away, Into)) <= Same && Away.Size() <= Reach)
			{
				Found.Add(InletAt(*Port));
			}
		}
	}
	return Found;
}

FInletUse UseOf(const UFGFactoryConnectionComponent& Inlet, TSubclassOf<UFGItemDescriptor> Raw)
{
	FInletUse Use;
	const TSet<const AActor*> Reached = Follow(*Inlet.GetOwner(), false);
	const auto Meet = [&](const AActor& Machine) {
		Use.Slot = Use.Machines.empty() ? SlotOn(Machine, Inlet, Reached) : Use.Slot;
		Use.Machines.push_back(&Machine);
	};
	for (const AActor* One : Reached)
	{
		const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(One);
		if (!One->IsA<AFGBuildableGeneratorFuel>() && (Machine == nullptr || !Machine->GetCurrentRecipe()))
		{
			continue;
		}
		Meet(*One);
		const double Eaten = EatenBy(*One, Raw);
		Use.bRefuses |= Eaten <= 0.0;
		Use.bFed |= Machine != nullptr && Eaten > 0.0 && IsFedElsewhere(*Machine, Inlet, Reached, Raw);
		Use.PerMinute = Use.PerMinute.value_or(0.0) + Eaten;
	}
	return Use;
}

TArray<TSubclassOf<UFGItemDescriptor>> WantedAt(const UFGFactoryConnectionComponent& Inlet)
{
	TArray<TSubclassOf<UFGItemDescriptor>> Wanted;
	for (const AActor* One : Follow(*Inlet.GetOwner(), false))
	{
		const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(One);
		if (Machine == nullptr || !Machine->GetCurrentRecipe())
		{
			continue;
		}
		for (const FItemAmount& Needed : UFGRecipe::GetIngredients(Machine->GetWorld(), Machine->GetCurrentRecipe()))
		{
			if (UFGItemDescriptor::GetForm(Needed.ItemClass) == EResourceForm::RF_SOLID)
			{
				Wanted.AddUnique(Needed.ItemClass);
			}
		}
	}
	Wanted.RemoveAll([&](const TSubclassOf<UFGItemDescriptor>& Item) {
		const FInletUse Use = UseOf(Inlet, Item);
		return Use.bRefuses || Use.bFed;
	});
	return Wanted;
}

FTransform MinerTransform(const AFGResourceNode& Node, const LinkRoute& Route)
{
	// 채굴기의 출구는 로컬 Y 쪽이다.
	const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Route.OutY, Route.OutX)) - 90.0;
	return FTransform(FRotator(0.0, Yaw, 0.0), Node.GetPlacementLocation(Node.GetActorLocation()));
}

FBox MinerBox() { return FBox(FVector(-320.0, -700.0, 50.0), FVector(320.0, 750.0, 1900.0)); }

FVector PointOn(const LinkBelt& Belt, double Share)
{
	const auto Scaled = [](const Vector& One) { return FVector(One.X, One.Y, One.Z) * Centimeters; };
	return FMath::CubicInterp(Scaled(Belt.From), Scaled(Belt.Leave), Scaled(Belt.To), Scaled(Belt.Arrive), Share);
}

namespace
{
// 출구와 입구에 닿는 끝은 비워 둔다.
constexpr double EndGap = 60.0;

void AddBoxes(TArray<FBeltBox>& Boxes, const LinkBelt& Belt, bool bBends, bool bLeaves, const AActor* Joined)
{
	constexpr double HalfWidth = 95.0;
	constexpr double Under = 40.0;
	constexpr double Over = 110.0;
	const int32 Pieces = bBends ? 4 : 1;
	for (int32 Piece = 0; Piece < Pieces; ++Piece)
	{
		const FVector From = PointOn(Belt, static_cast<double>(Piece) / Pieces);
		const FVector To = PointOn(Belt, static_cast<double>(Piece + 1) / Pieces);
		const double End = FVector::Dist(From, To) - (Joined != nullptr && !bLeaves && Piece + 1 == Pieces ? EndGap : 0.0);
		Boxes.Add({FTransform((To - From).Rotation(), From), FBox(FVector(bLeaves && Piece == 0 ? EndGap : 0.0, -HalfWidth, -Under), FVector(End, HalfWidth, Over)), Joined});
	}
}

const AActor* OwnerOf(const FMineLink& Link, std::size_t Inlet)
{
	const UFGFactoryConnectionComponent* Port = Link.Inlets[static_cast<int32>(Inlet)].Get();
	return Port != nullptr ? Port->GetOwner() : nullptr;
}
}

namespace
{
// 벨트와 파이프를 따라가며 잰 자리를 낸다. Visit 는 찾는 곳까지 적어도 남은 거리를 내고, 음수면 멈춘다.
bool AlongBelts(const UWorld& World, const FBox& Area, TFunctionRef<double(const AActor&, const FVector&)> Visit)
{
	constexpr double Step = 50.0;
	const auto Runs = [&](const auto& Line) {
		const double Length = Line.GetLength();
		if (Line.IsActorBeingDestroyed() || Area.ComputeSquaredDistanceToPoint(Line.GetActorLocation()) > Length * Length)
		{
			return false;
		}
		for (double Offset = 0.0; Offset <= Length;)
		{
			FVector At;
			FVector Along;
			Line.GetLocationAndDirectionAtOffset(Offset, At, Along);
			const double Outside = FMath::Sqrt(Area.ComputeSquaredDistanceToPoint(At));
			const double Left = Outside > 0.0 ? Outside : Visit(Line, At);
			if (Left < 0.0)
			{
				return true;
			}
			// 남은 거리 안에서는 벨트가 닿을 수 없다. 재는 눈금은 지킨다.
			Offset += Step * FMath::Max(1.0, FMath::FloorToDouble(Left / Step) - 1.0);
		}
		return false;
	};
	for (TActorIterator<AFGBuildableConveyorBelt> One(&World); One; ++One)
	{
		if (Runs(**One))
		{
			return true;
		}
	}
	for (TActorIterator<AFGBuildablePipeBase> One(&World); One; ++One)
	{
		if (Runs(**One))
		{
			return true;
		}
	}
	return false;
}
}

bool HitsBelt(const UWorld& World, const TArray<FBeltBox>& Boxes)
{
	constexpr double Beside = CrossingBeside * Centimeters;
	const auto Wide = [](const FBeltBox& Box) { return FBox(FVector(Box.Local.Min.X, -Beside, -Beside), FVector(Box.Local.Max.X, Beside, Beside)); };
	FBox Area(ForceInit);
	for (const FBeltBox& Box : Boxes)
	{
		Area += Wide(Box).TransformBy(Box.Site);
	}
	// 플레이어에게서 먼 벨트는 충돌 검사에 닿지 않는다 → 벨트의 자리로 견준다.
	return !Boxes.IsEmpty() && AlongBelts(World, Area, [&](const AActor& Belt, const FVector& At) {
		double Left = MAX_dbl;
		for (const FBeltBox& Box : Boxes)
		{
			if (Box.Joined != &Belt)
			{
				const FVector Local = Box.Site.InverseTransformPosition(At);
				if (Wide(Box).IsInside(Local))
				{
					return -1.0;
				}
				Left = FMath::Min(Left, FMath::Sqrt(Wide(Box).ComputeSquaredDistanceToPoint(Local)));
			}
		}
		return Left;
	});
}

TOptional<FBeltCrossing> BeltThrough(const UWorld& World, const FTransform& Site, const FBox& Local)
{
	TOptional<FBeltCrossing> Found;
	AlongBelts(World, Local.TransformBy(Site), [&](const AActor& Belt, const FVector& At) {
		const FVector Inside = Site.InverseTransformPosition(At);
		if (Local.IsInside(Inside))
		{
			Found = FBeltCrossing{&Belt, At};
			return -1.0;
		}
		return FMath::Sqrt(Local.ComputeSquaredDistanceToPoint(Inside));
	});
	return Found;
}

std::vector<Vector> HurdlesNear(const UWorld& World, const LinkRoute& Route, const TArray<FBeltBox>& Mine)
{
	constexpr double Beside = CrossingBeside * Centimeters;
	// 넘다가 만나는 높은 벨트까지 본다.
	constexpr double Above = 2000.0;
	FBox Area(ForceInit);
	for (const Vector& Joint : Route.Joints)
	{
		Area += FVector(Joint.X, Joint.Y, Joint.Z) * Centimeters;
	}
	Area = FBox(Area.Min - FVector(Beside), Area.Max + FVector(Beside, Beside, Above));
	std::vector<Vector> Hurdles;
	AlongBelts(World, Area, [&](const AActor& Belt, const FVector& At) {
		if (Mine.ContainsByPredicate([&](const FBeltBox& Box) { return Box.Joined == &Belt; }))
		{
			return MAX_dbl;
		}
		double Left = MAX_dbl;
		for (std::size_t Index = 0; Index + 1 < Route.Joints.size(); ++Index)
		{
			const Vector& From = Route.Joints[Index];
			const Vector& To = Route.Joints[Index + 1];
			Left = FMath::Min(Left, FMath::PointDistToSegment(FVector(At.X, At.Y, 0.0), FVector(From.X, From.Y, 0.0) * Centimeters, FVector(To.X, To.Y, 0.0) * Centimeters));
		}
		Left -= Beside * 2.0;
		if (Left <= 0.0)
		{
			Hurdles.push_back({At.X / Centimeters, At.Y / Centimeters, At.Z / Centimeters});
		}
		return FMath::Max(0.0, Left);
	});
	return Hurdles;
}

TArray<FBeltBox> RouteBoxes(const LinkRoute& Route, const AActor* Source, const AActor* Target)
{
	TArray<FBeltBox> Boxes;
	const std::vector<LinkBelt> Belts = BeltsOf(Route);
	for (std::size_t Index = 0; Index < Belts.size(); ++Index)
	{
		AddBoxes(Boxes, Belts[Index], Route.IsBend(Index), Index == 0, Index == 0 ? Source : Index + 1 == Belts.size() ? Target : nullptr);
	}
	return Boxes;
}

TArray<FBeltBox> TrunkBoxes(const FMineLink& Link)
{
	const ShareBranch& First = Link.Share.Branches.front();
	const AActor* Joined = Link.Join ? Link.Join->Owner() : First.Splitter || First.Lift ? nullptr : OwnerOf(Link, First.Inlet);
	return RouteBoxes(Link.Route, Link.Fork ? Link.Fork->Owner() : Link.Outlet.IsValid() ? Link.Outlet->GetOwner() : nullptr, Joined);
}

TArray<FBeltBox> SpliceBoxes(const FMineLink& Link)
{
	const FBox Body(FVector(-190.0, -190.0, -90.0), FVector(190.0, 190.0, 90.0));
	TArray<FBeltBox> Boxes;
	for (const TOptional<FSplice>* One : {&Link.Fork, &Link.Join})
	{
		if (One->IsSet() && (*One)->Belt.IsValid())
		{
			Boxes.Add({(*One)->Site(), Body, (*One)->Belt.Get()});
		}
	}
	return Boxes;
}

TArray<FBeltBox> ShareBoxes(const FMineLink& Link)
{
	constexpr double HalfSplitter = 200.0;
	constexpr double HalfLift = 100.0;
	constexpr double Around = 100.0;
	TArray<FBeltBox> Boxes;
	for (const ShareBelt& One : BeltsOf(Link.Share))
	{
		const bool bBends = One.Belt.Leave.X * One.Belt.Arrive.Y != One.Belt.Leave.Y * One.Belt.Arrive.X;
		AddBoxes(Boxes, One.Belt, bBends, false, One.Inlet ? OwnerOf(Link, *One.Inlet) : nullptr);
	}
	const FRotator Facing = FacingOf(Link.Share);
	const auto Centimetered = [](const Vector& At) { return FVector(At.X, At.Y, At.Z) * Centimeters; };
	for (const ShareBranch& Branch : Link.Share.Branches)
	{
		if (Branch.Splitter)
		{
			Boxes.Add({FTransform(Facing, Centimetered(*Branch.Splitter)), FBox(FVector(-HalfSplitter, -HalfSplitter, -Around), FVector(HalfSplitter, HalfSplitter, Around))});
		}
		if (Branch.Lift)
		{
			Boxes.Add({FTransform(Facing, Centimetered(*Branch.Lift)), FBox(FVector(-HalfLift, -HalfLift, -Link.Share.Rise * Centimeters - Around), FVector(HalfLift, HalfLift, Around))});
		}
	}
	return Boxes;
}

FRotator FacingOf(const LinkShare& Share) { return FVector(Share.Entry.IntoX, Share.Entry.IntoY, 0.0).Rotation(); }
}
