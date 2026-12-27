#include "Buildables/FGBuildableLightSource.h"
#include "Buildables/FGBuildableWire.h"
#include "CheckActor.h"
#include "Core/WayDesign.h"
#include "Engine/World.h"
#include "FGBuildableBeam.h"
#include "FGLightweightBuildableSubsystem.h"
#include "FGPowerConnectionComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace RoadCheck
{
const FVector FirstSite(-100000.0, -200000.0, 60000.0);
constexpr double GapMeters = 250.0;
constexpr double AllowedMeters = 0.05;
// 콘크리트 경사로는 높은 쪽 끝이 평평하다.
constexpr double AllowedOnRampMeters = 0.07;
constexpr double Headroom = 400.0;
constexpr double SamePlace = 1.0;
constexpr int32 PlainRoads = 4;

const FBuildableBeamLightweightData* BeamAt(UWorld& World, const FBuiltPart& Built)
{
	const TArray<FRuntimeBuildableInstanceData>* Instances = AFGLightweightBuildableSubsystem::Get(&World)->GetAllLightweightBuildableInstances().Find(Built.Class);
	const FRuntimeBuildableInstanceData* Found = Instances == nullptr ? nullptr : Instances->FindByPredicate([&](const FRuntimeBuildableInstanceData& Data) { return Data.BuiltWithRecipe != nullptr && Data.Transform.GetLocation().Equals(Built.Transform.GetLocation(), SamePlace) && Data.Transform.GetRotation().AngularDistance(Built.Transform.GetRotation()) < 0.01; });
	return Found != nullptr ? Found->TypeSpecificData.GetValuePtr<FBuildableBeamLightweightData>() : nullptr;
}
}

void ACheckActor::StartRoads()
{
	const auto Ask = [this](const FString& Name, const RoadRequest& Request, double Forward, double Right, TFunction<double(int32)> GroundAt) {
		FRoad Road;
		Road.Place.Name = Name;
		Road.Place.Site = FTransform(RoadCheck::FirstSite + FVector(0.0, Roads.Num() * RoadCheck::GapMeters * 100.0, 0.0));
		Road.Layout.WidthTiles = Request.WidthTiles;
		Road.Layout.Slices = RoadSlices(Forward, Right, Request.WidthTiles);
		std::vector<double> Ground;
		for (std::size_t Slice = 0; Slice < Road.Layout.Slices.size(); ++Slice)
		{
			Ground.push_back(GroundAt(static_cast<int32>(Slice)));
		}
		Road.Layout.Levels = RoadLevels(Road.Layout.Slices, Ground, Request.Steep ? 2 : 1);
		const auto Made = MakeRoad(Road.Layout, Request, Game.Catalog);
		if (std::holds_alternative<Locked>(Made))
		{
			Fail(Name + TEXT(" no plan"));
			return;
		}
		Road.Place.Plan = std::get<Plan>(Made);
		Roads.Add(MoveTemp(Road));
	};
	const auto Hill = [](int32 Slice) { return Slice >= 4 && Slice <= 6 ? 3.0 : 0.0; };
	Ask(TEXT("straight-concrete"), {2, false, false, true}, 96.0, 0.0, Hill);
	Ask(TEXT("right-asphalt-steep"), {1, true, true, true}, 48.0, 60.0, [](int32 Slice) { return Slice >= 8 ? 6.0 : 0.0; });
	Ask(TEXT("left-wide-concrete"), {3, false, false, true}, 60.0, -76.0, [](int32 Slice) { return Slice >= 9 ? -3.0 : 0.0; });
	Ask(TEXT("right-asphalt"), {2, false, true, true}, 56.0, 72.0, Hill);

	for (std::size_t Design = 1; Design < WayDesigns().size(); ++Design)
	{
		const int32 Width = Design % 2 == 0 ? 2 : 3;
		Ask(FString::Printf(TEXT("design%d"), static_cast<int32>(Design)), {Width, false, Design % 2 == 0, true, Design}, 104.0, Design < 3 ? 96.0 : 0.0, Hill);
	}

	Then(0.0, [this] {
		for (FRoad& Road : Roads)
		{
			TArray<FVector> Pillars;
			for (const RoadPost& Post : RoadPosts(Road.Layout))
			{
				Pillars.Add(FVector(Post.X, Post.Y, Post.Top - PillarMeters / 2.0) * 100.0);
			}
			const FBuildOutcome Outcome = Build(*GetWorld(), Game, Road.Place.Plan, Road.Place.Site, Pillars);
			Road.Place.Built = Outcome.Built;
			if (!Outcome.bSucceeded)
			{
				Fail(Road.Place.Name + TEXT(" build: ") + Outcome.Problem);
			}
		}
		Report(FString::Printf(TEXT("built %d roads"), Roads.Num()));
	});
	Then(3.0, [this] {
		const FRoad& Before = Roads[0];
		const RoadSlice& Last = Before.Layout.Slices.back();
		FTransform Next = Before.Place.Site;
		Next.SetLocation(Before.Place.Site.TransformPosition(FVector(Last.X + TileMeters / 2.0, 0.0, Before.Layout.Levels.back()) * 100.0));
		CheckSpace(Before, Next, RoadCheck::Headroom);
		for (int32 Index = RoadCheck::PlainRoads; Index < Roads.Num(); ++Index)
		{
			const FRoad& Road = Roads[Index];
			CheckDesign(Road);
			const RoadSlice& End = Road.Layout.Slices.back();
			const FVector Ahead = End.Travel == Direction::Back ? FVector(1, 0, 0) : FVector(0, End.Travel == Direction::Right ? 1 : -1, 0);
			const FVector Across(-Ahead.Y, Ahead.X, 0.0);
			const FVector Corner = FVector(End.X, End.Y, Road.Layout.Levels.back()) + Ahead * TileMeters / 2.0 - Across * Road.Layout.WidthTiles * TileMeters / 2.0;
			CheckSpace(Road, FTransform(Ahead.Rotation(), Corner * 100.0) * Road.Place.Site, RoadCheck::Headroom, WayDesigns()[Index - RoadCheck::PlainRoads + 1].Height * 100.0);
		}
	});
	for (int32 Index = 0; Index < Roads.Num(); ++Index)
	{
		Then(0.0, [this, Index] {
			APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
			if (Pawn != nullptr)
			{
				Pawn->SetCanBeDamaged(false);
				const RoadSlice& First = Roads[Index].Layout.Slices.front();
				Pawn->TeleportTo(Roads[Index].Place.Site.TransformPosition(FVector(First.X, First.Y, 3.0) * 100.0), FRotator::ZeroRotator);
			}
		});
		Then(3.0, [this, Index] { MeasureRoad(Roads[Index]); });
		const FFactory& Place = Roads[Index].Place;
		Look(Place, TEXT("start"), FVector(-22.0, -16.0, 16.0), FVector(24.0, 8.0, 2.0));
		const RoadSlice& Last = Roads[Index].Layout.Slices.back();
		Look(Place, TEXT("above"), FVector(Last.X / 2.0 - 45.0, Last.Y / 2.0 - 45.0, 70.0), FVector(Last.X / 2.0, Last.Y / 2.0, 0.0));
		Look(Place, TEXT("drive"), FVector(1.0, Roads[Index].Layout.Slices.front().Y, 3.0), FVector(40.0, Roads[Index].Layout.Slices.front().Y, 2.0));
	}
	Then(1.0, [this] {
		for (int32 Index = RoadCheck::PlainRoads; Index < Roads.Num(); ++Index)
		{
			Remove(*GetWorld(), Roads[Index].Place.Built);
		}
	});
	Then(3.0, [this] {
		for (int32 Index = RoadCheck::PlainRoads; Index < Roads.Num(); ++Index)
		{
			const int32 Left = CountRemaining(*GetWorld(), Roads[Index].Place.Built);
			Left == 0 ? Report(TEXT("ok removed ") + Roads[Index].Place.Name) : Fail(FString::Printf(TEXT("%d parts of %s remain after removal"), Left, *Roads[Index].Place.Name));
		}
	});
}

void ACheckActor::CheckDesign(const FRoad& Road)
{
	int32 Beams = 0;
	int32 WrongLength = 0;
	int32 Units = 0;
	int32 WireUnits = 0;
	int32 Lamps = 0;
	int32 Absent = 0;
	double WireGap = 0.0;
	TSet<int32> Circuits;
	for (const FBuiltPart& One : Road.Place.Built)
	{
		if (const AFGBuildableBeam* Default = Cast<AFGBuildableBeam>(One.Class.GetDefaultObject()))
		{
			const FBuildableBeamLightweightData* Data = RoadCheck::BeamAt(*GetWorld(), One);
			const AFGBuildableBeam* Actor = Cast<AFGBuildableBeam>(One.Actor.Get());
			const float Length = Data != nullptr ? Data->BeamLength : Actor != nullptr ? Actor->GetLength() : 0.0f;
			const BeamLine& Wanted = Road.Place.Plan.Beams[static_cast<std::size_t>(Beams)];
			const double Long = FVector(Wanted.To.X - Wanted.From.X, Wanted.To.Y - Wanted.From.Y, Wanted.To.Z - Wanted.From.Z).Size() * 100.0;
			if (!FMath::IsNearlyEqual(static_cast<double>(Length), Long, 1.0))
			{
				Report(FString::Printf(TEXT("  beam %d is %.1f cm instead of %.1f, data %d actor %d"), Beams, Length, Long, Data != nullptr, Actor != nullptr));
				++WrongLength;
			}
			++Beams;
			const FVector Middle = Road.Place.Site.TransformPosition(FVector(Wanted.From.X + Wanted.To.X, Wanted.From.Y + Wanted.To.Y, Wanted.From.Z + Wanted.To.Z) * 50.0);
			const bool bThere = OverlapsBuilding(*GetWorld(), FTransform(Middle), FBox(FVector(-35.0), FVector(35.0)));
			Absent += bThere ? 0 : 1;
			Units += Default->GetDismantleReturnsMultiplierForBeam(Length);
		}
		else if (const AFGBuildableWire* Wire = Cast<AFGBuildableWire>(One.Actor.Get()))
		{
			WireUnits += Wire->GetDismantleRefundReturnsMultiplier();
		}
		else if (const AFGBuildableLightSource* Lamp = Cast<AFGBuildableLightSource>(One.Actor.Get()))
		{
			++Lamps;
			const FVector Port = Road.Place.Site.InverseTransformPosition(Lamp->FindComponentByClass<UFGPowerConnectionComponent>()->GetComponentLocation());
			double Nearest = TNumericLimits<double>::Max();
			for (const Connection& Line : Road.Place.Plan.LightWires)
			{
				for (const Vector& At : {Line.From.Position, Line.To.Position})
				{
					Nearest = FMath::Min(Nearest, FVector::Dist(Port, FVector(At.X, At.Y, At.Z) * 100.0));
				}
			}
			WireGap = FMath::Max(WireGap, Nearest);
			Circuits.Add(Lamp->FindComponentByClass<UFGPowerConnectionComponent>()->GetCircuitID());
		}
	}
	const Plan& Wanted = Road.Place.Plan;
	const auto Meters = [](const Vector& A, const Vector& B) { return FVector(B.X - A.X, B.Y - A.Y, B.Z - A.Z).Size(); };
	int32 WantedUnits = 0;
	for (const BeamLine& Beam : Wanted.Beams)
	{
		WantedUnits += BeamUnits(Meters(Beam.From, Beam.To), Game.Catalog.BeamMetersPerCost);
	}
	int32 WantedWires = 0;
	for (const Connection& Wire : Wanted.LightWires)
	{
		WantedWires += RoundedUnits(Meters(Wire.From.Position, Wire.To.Position), Game.Catalog.PowerLineMetersPerCost);
	}
	const int32 WantedLamps = static_cast<int32>(std::count_if(Wanted.Placements.begin(), Wanted.Placements.end(), [](const Placement& One) { return One.Kind == Part::StreetLight; }));
	const bool bOneCircuit = Circuits.Num() == (WantedLamps > 0 ? 1 : 0) && (WantedLamps < 2 || !Circuits.Contains(INDEX_NONE));
	const bool bBare = Wanted.DesignLocked || Wanted.DesignTooShort;
	const FString Line = FString::Printf(TEXT("%s beams %d/%d wrong length %d units %d/%d lamps %d/%d circuits %d wire units %d/%d bare %d absent %d wire gap %.1f cm"), *Road.Place.Name, Beams, static_cast<int32>(Wanted.Beams.size()), WrongLength, Units, WantedUnits, Lamps, WantedLamps, Circuits.Num(), WireUnits, WantedWires, bBare, Absent, WireGap);
	const bool bGood = !bBare && Beams == static_cast<int32>(Wanted.Beams.size()) && WrongLength == 0 && Units == WantedUnits && Lamps == WantedLamps && bOneCircuit && WireUnits == WantedWires && Absent == 0 && WireGap < 5.0;
	bGood ? Report(TEXT("ok ") + Line) : Fail(Line);
	CheckClear(Road);
}

// 부품의 굵기와 모양까지 포함해 지나는 자리가 비었는지 본다.
void ACheckActor::CheckClear(const FRoad& Road)
{
	const bool bRail = !Road.Place.Plan.Tracks.empty();
	const int32 Width = Road.Layout.WidthTiles;
	const double Half = bRail ? (Width == 3 ? 7.0 : 3.0) : Width == 1 ? 2.0 : Width * TileMeters / 2.0 - 1.5;
	const double Tall = bRail ? 7.0 : 5.0;
	int32 Blocked = 0;
	FString Where;
	for (std::size_t Index = 0; Index < Road.Layout.Slices.size(); ++Index)
	{
		const RoadSlice& Slice = Road.Layout.Slices[Index];
		const FVector Ahead = Slice.Travel == Direction::Back ? FVector(1, 0, 0) : FVector(0, Slice.Travel == Direction::Right ? 1 : -1, 0);
		for (int32 Step = 0; Step < 8; ++Step)
		{
			const double Along = Step + 0.5;
			const double Floor = FMath::Lerp(static_cast<double>(Road.Layout.Levels[Index]), static_cast<double>(Road.Layout.Levels[Index + 1]), Along / TileMeters);
			// 선로와 바닥에 닿지 않게 1.5 m 위부터 본다.
			const FTransform Local(Ahead.Rotation(), (FVector(Slice.X, Slice.Y, Floor + (Tall + 1.5) / 2.0) + Ahead * (Along - TileMeters / 2.0)) * 100.0);
			constexpr double Touch = 0.3;
			const FVector Extent(0.5 + Touch, Half + Touch, (Tall - 1.5) / 2.0);
			if (OverlapsBuilding(*GetWorld(), Local * Road.Place.Site, FBox(-Extent * 100.0, Extent * 100.0)))
			{
				++Blocked;
				Where += Blocked < 5 ? FString::Printf(TEXT(" %d.%d"), static_cast<int32>(Index), Step) : TEXT("");
			}
		}
	}
	const FString Line = FString::Printf(TEXT("%s blocked places %d%s"), *Road.Place.Name, Blocked, *Where);
	Blocked == 0 ? Report(TEXT("ok ") + Line) : Fail(Line);
}

void ACheckActor::CheckSpace(const FRoad& Before, const FTransform& Next, double Headroom, double Structure)
{
	RoadLayout Straight;
	Straight.WidthTiles = Before.Layout.WidthTiles;
	Straight.Slices = RoadSlices(40.0, 0.0, Straight.WidthTiles);
	Straight.Levels.assign(Straight.Slices.size() + 1, 0);
	const bool bFree = !RoadOverlaps(*GetWorld(), Next, Straight, Headroom, Structure);
	const bool bTaken = RoadOverlaps(*GetWorld(), Before.Place.Site, Before.Layout, Headroom, Structure);
	int32 Centimeters = 0;
	while (Centimeters < 200 && RoadOverlaps(*GetWorld(), FTransform(FVector(Centimeters, 0.0, 0.0)) * Next, Straight, Headroom, Structure))
	{
		++Centimeters;
	}
	const FString Line = FString::Printf(TEXT("%s next is free %d after %d cm, own place is taken %d"), *Before.Place.Name, bFree, Centimeters, bTaken);
	bFree && bTaken ? Report(TEXT("ok ") + Line) : Fail(Line);
}

void ACheckActor::MeasureRoad(const FRoad& Road)
{
	double Worst = 0.0;
	FString WorstAt;
	int32 Missing = 0;
	int32 Far = 0;
	for (std::size_t Index = 0; Index < Road.Layout.Slices.size(); ++Index)
	{
		const RoadSlice& Slice = Road.Layout.Slices[Index];
		const FVector Ahead = Slice.Travel == Direction::Back ? FVector(1, 0, 0) : FVector(0, Slice.Travel == Direction::Right ? 1 : -1, 0);
		const FVector Across(-Ahead.Y, Ahead.X, 0.0);
		const double From = Road.Layout.Levels[Index];
		const double Rise = Road.Layout.Levels[Index + 1] - From;
		for (int32 Lane = 0; Lane < Road.Layout.WidthTiles; ++Lane)
		{
			for (int32 Part = 0; Part < 8; ++Part)
			{
				const double Along = Part + 0.5;
				const double Wanted = From + Rise * Along / TileMeters;
				const FVector At = FVector(Slice.X, Slice.Y, Wanted) + Ahead * (Along - TileMeters / 2.0) + Across * ((Lane + 0.5 - Road.Layout.WidthTiles / 2.0) * TileMeters);
				const FVector Point = Road.Place.Site.TransformPosition(At * 100.0);
				FHitResult Hit;
				if (!GetWorld()->LineTraceSingleByChannel(Hit, Point + FVector(0, 0, 150.0), Point - FVector(0, 0, 400.0), ECC_WorldStatic, FCollisionQueryParams(FName(TEXT("CheckRoad")), false, GetWorld()->GetFirstPlayerController()->GetPawn())))
				{
					++Missing;
					continue;
				}
				const double Error = (Hit.ImpactPoint.Z - Point.Z) / 100.0;
				Far += FMath::Abs(Error) > (Rise != 0.0 ? RoadCheck::AllowedOnRampMeters : RoadCheck::AllowedMeters) ? 1 : 0;
				if (FMath::Abs(Error) > Worst)
				{
					Worst = FMath::Abs(Error);
					WorstAt = FString::Printf(TEXT(" at %.1f m of slice %d rising %.0f m, %+.3f m"), Along, static_cast<int32>(Index), Rise, Error);
				}
			}
		}
	}
	const FString Line = FString::Printf(TEXT("%s slices %d worst height error %.3f m%s missing %d"), *Road.Place.Name, static_cast<int32>(Road.Layout.Slices.size()), Worst, *WorstAt, Missing);
	if (Missing > 0 || Far > 0)
	{
		Fail(Line);
		return;
	}
	Report(TEXT("ok ") + Line);
}
