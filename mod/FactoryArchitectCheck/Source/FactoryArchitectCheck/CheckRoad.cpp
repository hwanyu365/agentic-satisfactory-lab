#include "CheckActor.h"
#include "Engine/World.h"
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

	Then(0.0, [this] {
		for (FRoad& Road : Roads)
		{
			TArray<FVector> Pillars;
			for (const RoadPost& Post : RoadPosts(Road.Layout))
			{
				Pillars.Add(FVector(Post.X, Post.Y, Post.Top - PillarMeters / 2.0) * 100.0);
			}
			const FBuildOutcome Outcome = Build(*GetWorld(), Game, Road.Place.Plan, Road.Place.Site, Pillars);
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
}

void ACheckActor::CheckSpace(const FRoad& Before, const FTransform& Next, double Headroom)
{
	RoadLayout Straight;
	Straight.WidthTiles = Before.Layout.WidthTiles;
	Straight.Slices = RoadSlices(40.0, 0.0, Straight.WidthTiles);
	Straight.Levels.assign(Straight.Slices.size() + 1, 0);
	const bool bFree = !RoadOverlaps(*GetWorld(), Next, Straight, Headroom);
	const bool bTaken = RoadOverlaps(*GetWorld(), Before.Place.Site, Before.Layout, Headroom);
	const FString Line = FString::Printf(TEXT("%s next is free %d, own place is taken %d"), *Before.Place.Name, bFree, bTaken);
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
