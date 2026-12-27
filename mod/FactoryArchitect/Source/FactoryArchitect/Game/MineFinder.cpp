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

TOptional<FMineInlet> InletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius)
{
	// 건물의 위치에서 투입구까지의 거리보다 넉넉하다.
	constexpr double Largest = 3000.0;
	// 입구는 바라본 바닥보다 위에 있어 시선이 닿은 곳보다 조금 뒤일 수 있다.
	constexpr double Past = 200.0;
	// 거의 수평인 투입구만 벨트로 이을 수 있다.
	constexpr double Level = 0.2;
	const FVector Far = Aim + (Aim - Eye).GetSafeNormal() * Past;
	TOptional<FMineInlet> Best;
	double Closest = Radius;
	for (TActorIterator<AFGBuildable> One(&World); One; ++One)
	{
		if (FMath::PointDistToSegment(One->GetActorLocation(), Eye, Far) > Largest || One->IsActorBeingDestroyed())
		{
			continue;
		}
		for (UFGFactoryConnectionComponent* Port : FPorts(*One))
		{
			const FVector At = Port->GetConnectorLocation();
			const FVector Into = -Port->GetConnectorNormal();
			const double Away = FVector::Dist(At, Aim) > Radius * 2.0 ? MAX_dbl : FMath::PointDistToSegment(At, Eye, Far);
			if (Away > Closest || Port->GetDirection() != EFactoryConnectionDirection::FCD_INPUT || Port->IsConnected() || FMath::Abs(Into.Z) > Level)
			{
				continue;
			}
			const FVector Flat = Into.GetSafeNormal2D();
			Closest = Away;
			Best = FMineInlet{Port, {{At.X / Centimeters, At.Y / Centimeters, At.Z / Centimeters}, Flat.X, Flat.Y}};
		}
	}
	return Best;
}

FInletUse UseOf(const UFGFactoryConnectionComponent& Inlet, TSubclassOf<UFGItemDescriptor> Raw)
{
	FInletUse Use;
	const TSet<const AActor*> Reached = Follow(*Inlet.GetOwner(), false);
	for (const AActor* One : Reached)
	{
		if (const AFGBuildableGeneratorFuel* Generator = Cast<AFGBuildableGeneratorFuel>(One))
		{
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

TArray<FBeltBox> BoxesOf(const LinkRoute& Route)
{
	constexpr double HalfWidth = 95.0;
	constexpr double Under = 40.0;
	constexpr double Over = 110.0;
	constexpr int32 BendPieces = 4;
	// 채굴기와 입구에 닿는 끝은 비워 둔다.
	constexpr double EndGap = 60.0;
	TArray<FBeltBox> Boxes;
	const std::vector<LinkBelt> Belts = BeltsOf(Route);
	for (std::size_t Index = 0; Index < Belts.size(); ++Index)
	{
		const int32 Pieces = Index == Route.Bend ? BendPieces : 1;
		for (int32 Piece = 0; Piece < Pieces; ++Piece)
		{
			const FVector From = PointOn(Belts[Index], static_cast<double>(Piece) / Pieces);
			const FVector To = PointOn(Belts[Index], static_cast<double>(Piece + 1) / Pieces);
			const double Start = Index == 0 ? EndGap : 0.0;
			const double End = FVector::Dist(From, To) - (Index + 1 == Belts.size() ? EndGap : 0.0);
			Boxes.Add({FTransform((To - From).Rotation(), From), FBox(FVector(Start, -HalfWidth, -Under), FVector(End, HalfWidth, Over)), Index + 1 == Belts.size()});
		}
	}
	return Boxes;
}
}
