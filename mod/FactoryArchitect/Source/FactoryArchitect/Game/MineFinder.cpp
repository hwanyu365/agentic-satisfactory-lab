#include "MineFinder.h"

#include "Buildables/FGBuildableConveyorAttachment.h"
#include "Buildables/FGBuildableConveyorBase.h"
#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGFactoryConnectionComponent.h"
#include "Resources/FGResourceNode.h"

using namespace FactoryArchitect;

namespace ArchitectGame
{
namespace
{
constexpr double Centimeters = 100.0;
constexpr int32 MostVisited = 4000;
// 건물의 위치에서 투입구까지의 거리보다 넉넉하다.
constexpr double FarthestPort = 3000.0;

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
TSet<const AActor*> Follow(const AActor& From, bool bUp)
{
	TSet<const AActor*> Seen{&From};
	TArray<const AActor*> Open{&From};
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
	const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(&Source);
	return Machine != nullptr && Machine->GetCurrentRecipe() && UFGRecipe::GetProducts(Machine->GetCurrentRecipe()).ContainsByPredicate([&](const FItemAmount& One) { return One.ItemClass == Raw; });
}

bool IsFedElsewhere(const AActor& Machine, const TSet<const AActor*>& Ours, TSubclassOf<UFGItemDescriptor> Raw)
{
	for (const UFGFactoryConnectionComponent* Port : FPorts(&Machine))
	{
		const AActor* Before = Port->GetDirection() == EFactoryConnectionDirection::FCD_INPUT ? Beyond(Port) : nullptr;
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
UFGFactoryConnectionComponent* PortNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, EFactoryConnectionDirection Direction)
{
	// 연결구는 바라본 바닥보다 위에 있어 시선이 닿은 곳보다 조금 뒤일 수 있다.
	constexpr double Past = 200.0;
	// 거의 수평인 연결구만 벨트로 이을 수 있다.
	constexpr double Level = 0.2;
	const FVector Far = Aim + (Aim - Eye).GetSafeNormal() * Past;
	UFGFactoryConnectionComponent* Best = nullptr;
	double Closest = Radius;
	for (TActorIterator<AFGBuildable> One(&World); One; ++One)
	{
		if (FMath::PointDistToSegment(One->GetActorLocation(), Eye, Far) > FarthestPort || One->IsActorBeingDestroyed())
		{
			continue;
		}
		for (UFGFactoryConnectionComponent* Port : FPorts(*One))
		{
			const FVector At = Port->GetConnectorLocation();
			const FVector Into = -Port->GetConnectorNormal();
			const double Away = FVector::Dist(At, Aim) > Radius * 2.0 ? MAX_dbl : FMath::PointDistToSegment(At, Eye, Far);
			if (Away > Closest || Port->GetDirection() != Direction || Port->IsConnected() || FMath::Abs(Into.Z) > Level)
			{
				continue;
			}
			Closest = Away;
			Best = Port;
		}
	}
	return Best;
}
}

TOptional<FMineInlet> InletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius)
{
	UFGFactoryConnectionComponent* Port = PortNear(World, Eye, Aim, Radius, EFactoryConnectionDirection::FCD_INPUT);
	return Port != nullptr ? InletAt(*Port) : TOptional<FMineInlet>();
}

TOptional<FLinkOutlet> OutletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius)
{
	UFGFactoryConnectionComponent* Port = PortNear(World, Eye, Aim, Radius, EFactoryConnectionDirection::FCD_OUTPUT);
	return Port != nullptr ? OutletAt(*Port) : TOptional<FLinkOutlet>();
}

FLinkOutlet OutletAt(UFGFactoryConnectionComponent& Port)
{
	const FVector At = Port.GetConnectorLocation() / Centimeters;
	const FVector Out = Port.GetConnectorNormal().GetSafeNormal2D();
	return {&Port, {{At.X, At.Y, At.Z}, Out.X, Out.Y}};
}

FOutletFlow FlowOf(const UFGFactoryConnectionComponent& Outlet)
{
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
		if (One->IsA<AFGBuildableConveyorBase>() || One->IsA<AFGBuildableConveyorAttachment>())
		{
			continue;
		}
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
		const double Seconds = Machine->GetProductionCycleTimeForRecipe(Recipe) / FMath::Max(0.01, static_cast<double>(Machine->GetPendingPotential()));
		for (const FItemAmount& Product : UFGRecipe::GetProducts(Recipe))
		{
			Give(Product.ItemClass, Seconds > 0.0 ? Product.Amount * Machine->GetPendingProductionBoost() * 60.0 / Seconds : 0.0);
		}
	}
	return Flow;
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
		if (const AFGBuildableGeneratorFuel* Generator = Cast<AFGBuildableGeneratorFuel>(One))
		{
			Meet(*Generator);
			const double Energy = UFGItemDescriptor::GetEnergyValue(Raw);
			const bool bBurns = Generator->IsValidFuel(Raw) && Energy > 0.0;
			Use.bRefuses |= !bBurns;
			Use.PerMinute = Use.PerMinute.value_or(0.0) + (bBurns ? Generator->GetPowerProductionCapacity() * 60.0 / Energy : 0.0);
			continue;
		}
		const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(One);
		const TSubclassOf<UFGRecipe> Recipe = Machine != nullptr ? Machine->GetCurrentRecipe() : nullptr;
		if (!Recipe)
		{
			continue;
		}
		Meet(*Machine);
		const TArray<FItemAmount> Needed = UFGRecipe::GetIngredients(Machine->GetWorld(), Recipe);
		const FItemAmount* Mine = Needed.FindByPredicate([&](const FItemAmount& Each) { return Each.ItemClass == Raw; });
		const double Seconds = Machine->GetProductionCycleTimeForRecipe(Recipe) / FMath::Max(0.01, static_cast<double>(Machine->GetPendingPotential()));
		Use.bRefuses |= Mine == nullptr;
		Use.bFed |= Mine != nullptr && IsFedElsewhere(*Machine, Reached, Raw);
		Use.PerMinute = Use.PerMinute.value_or(0.0) + (Mine != nullptr && Seconds > 0.0 ? Mine->Amount * 60.0 / Seconds : 0.0);
	}
	return Use;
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

TArray<FBeltBox> TrunkBoxes(const FMineLink& Link)
{
	TArray<FBeltBox> Boxes;
	const ShareBranch& First = Link.Share.Branches.front();
	const AActor* Joined = First.Splitter || First.Lift ? nullptr : OwnerOf(Link, First.Inlet);
	const AActor* Source = Link.Outlet.IsValid() ? Link.Outlet->GetOwner() : nullptr;
	const std::vector<LinkBelt> Belts = BeltsOf(Link.Route);
	for (std::size_t Index = 0; Index < Belts.size(); ++Index)
	{
		AddBoxes(Boxes, Belts[Index], Link.Route.IsBend(Index), Index == 0, Index == 0 ? Source : Index + 1 == Belts.size() ? Joined : nullptr);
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
