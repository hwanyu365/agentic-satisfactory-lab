#include "Buildables/FGBuildableRailroadTrack.h"
#include "CheckActor.h"
#include "Core/RailPlan.h"
#include "Core/RoadDeck.h"
#include "Engine/World.h"
#include "FGRailroadTrackConnectionComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace RailCheck
{
const FVector FirstSite(-60000.0, -200000.0, 60000.0);
constexpr double GapMeters = 300.0;
constexpr double AllowedMeters = 0.25;
constexpr double SameEndCentimeters = 10.0;
constexpr double Headroom = 700.0;

TArray<AFGBuildableRailroadTrack*> TracksOf(const TArray<FBuiltPart>& Built)
{
	TArray<AFGBuildableRailroadTrack*> Tracks;
	for (const FBuiltPart& Part : Built)
	{
		if (AFGBuildableRailroadTrack* Track = Cast<AFGBuildableRailroadTrack>(Part.Actor.Get()))
		{
			Tracks.Add(Track);
		}
	}
	return Tracks;
}
}

void ACheckActor::StartRails()
{
	const auto Ask = [this](const FString& Name, const RailRequest& Request, double Forward, double Right, const FTransform& Site, TFunction<double(int32)> GroundAt) {
		FRoad Road;
		Road.Place.Name = Name;
		Road.Place.Site = Site;
		Road.Layout.WidthTiles = BedOf(Request).WidthTiles;
		Road.Layout.Slices = RailSlices(Forward, Right, Road.Layout.WidthTiles);
		if (Request.Raised)
		{
			RoundCorner(Road.Layout);
			Road.Layout.Raised.assign(Road.Layout.Slices.size(), true);
		}
		std::vector<double> Ground;
		for (std::size_t Slice = 0; Slice < Road.Layout.Slices.size(); ++Slice)
		{
			Ground.push_back(GroundAt(static_cast<int32>(Slice)));
		}
		Road.Layout.Levels = RoadLevels(Road.Layout.Slices, Ground, 1, true);
		const auto Made = MakeRail(Road.Layout, Request, Game.Catalog);
		if (std::holds_alternative<Locked>(Made))
		{
			Fail(Name + TEXT(" no plan"));
			return;
		}
		Road.Place.Plan = std::get<Plan>(Made);
		Roads.Add(MoveTemp(Road));
	};
	const auto SiteAt = [](int32 Row) { return FTransform(RailCheck::FirstSite + FVector(0.0, Row * RailCheck::GapMeters * 100.0, 0.0)); };
	const auto Hill = [](int32 Slice) { return Slice >= 5 && Slice <= 7 ? 3.0 : 0.0; };
	Ask(TEXT("single-straight"), {false, false, 3}, 160.0, 0.0, SiteAt(0), Hill);
	Ask(TEXT("double-right"), {true, true, 4}, 120.0, 130.0, SiteAt(1), Hill);
	Ask(TEXT("single-left"), {false, true, 5}, 90.0, -100.0, SiteAt(2), Hill);
	if (Failures > 0)
	{
		return;
	}
	Then(0.0, [this] {
		for (FRoad& Road : Roads)
		{
			BuildRail(Road);
		}
	});
	Then(5.0, [this, Ask, SiteAt, Hill] {
		for (const int32 From : {0, 1})
		{
			const FRoad Before = Roads[From];
			const RoadSlice& Last = Before.Layout.Slices.back();
			const FVector Ahead = Last.Travel == Direction::Back ? FVector(1, 0, 0) : FVector(0, Last.Travel == Direction::Right ? 1 : -1, 0);
			const FVector End = Before.Place.Site.TransformPosition(FVector(Last.X, Last.Y, Before.Layout.Levels.back()) * 100.0 + Ahead * 400.0);
			const TOptional<FTransform> Open = OpenRailEnd(*GetWorld(), End + FVector(300.0, 200.0, 0.0), 1000.0, From == 1);
			if (!Open || FVector::Dist(Open->GetLocation(), End) > RailCheck::SameEndCentimeters || (Open->GetUnitAxis(EAxis::X) | Ahead) < 0.999)
			{
				Fail(Before.Place.Name + TEXT(" open end ") + (Open ? Open->ToString() : FString(TEXT("not found"))));
				continue;
			}
			const FVector Corner = Open->TransformPosition(FVector(0.0, -Before.Layout.WidthTiles * 400.0, 0.0));
			CheckSpace(Before, FTransform(Open->GetRotation(), Corner), RailCheck::Headroom);
			const int32 Count = Roads.Num();
			Ask(Before.Place.Name + TEXT("-next"), {From == 1, false}, 80.0, 0.0, FTransform(Open->GetRotation(), Corner), [](int32) { return 0.0; });
			if (Roads.Num() > Count)
			{
				BuildRail(Roads.Last());
				CheckJoined(Roads[From], Roads.Last());
			}
		}
		const int32 Count = Roads.Num();
		Ask(TEXT("raised-double"), {true, true, 0, 12, false, true}, 120.0, 130.0, SiteAt(3), Hill);
		Ask(TEXT("raised-single"), {false, true, 0, 0, false, true}, 90.0, -100.0, SiteAt(4), Hill);
		Ask(TEXT("raised-tight"), {false, true, 0, 0, false, true}, 16.0, 40.0, SiteAt(5), [](int32) { return 0.0; });
		Ask(TEXT("raised-fork"), {true, true, 0, 0, false, true}, 160.0, 0.0, SiteAt(6), [](int32) { return 0.0; });
		for (int32 Index = Count; Index < Roads.Num(); ++Index)
		{
			Expect(Roads[Index].Layout.Round == (Roads[Index].Place.Name == TEXT("raised-double") || Roads[Index].Place.Name == TEXT("raised-single")), Roads[Index].Place.Name + TEXT(" floor bends where it has room"));
			BuildRail(Roads[Index]);
		}
	});
	Then(5.0, [this] {
		for (const FRoad& Road : Roads)
		{
			MeasureRail(Road);
			CheckDesign(Road);
		}
	});
	Then(0.0, [this, SiteAt] { ForkFrom(SiteAt(6).TransformPosition(FVector(64.0, 16.0, 0.2) * 100.0), 0.0, 60.0, true, TEXT("raised-branch")); });
	Then(3.0, [] {});
	const auto Show = [this](const TCHAR* Name, const FTransform& Site, const TCHAR* View, const FVector& From, const FVector& To) {
		FFactory Place;
		Place.Name = Name;
		Place.Site = Site;
		Look(Place, View, From, To);
	};
	Show(TEXT("raised-double"), SiteAt(3), TEXT("start"), FVector(-10.0, 12.0, 7.0), FVector(30.0, 12.0, 0.0));
	Show(TEXT("raised-double"), SiteAt(3), TEXT("bend"), FVector(84.0, -6.0, 26.0), FVector(122.0, 34.0, 0.0));
	Show(TEXT("raised-double"), SiteAt(3), TEXT("below"), FVector(90.0, 70.0, -18.0), FVector(120.0, 24.0, 0.0));
	Show(TEXT("raised-single"), SiteAt(4), TEXT("bend"), FVector(50.0, 14.0, 20.0), FVector(90.0, -14.0, 0.0));
	Show(TEXT("raised-tight"), SiteAt(5), TEXT("bend"), FVector(-14.0, 40.0, 30.0), FVector(16.0, 14.0, 0.0));
	Show(TEXT("raised-fork"), SiteAt(6), TEXT("branch"), FVector(56.0, 2.0, 14.0), FVector(92.0, 28.0, 0.0));
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Then(0.0, [this, Index] {
			if (APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn())
			{
				Pawn->SetCanBeDamaged(false);
				Pawn->TeleportTo(Roads[Index].Place.Site.TransformPosition(FVector(400.0, 400.0, 300.0)), FRotator::ZeroRotator);
			}
		});
		Then(3.0, [] {});
		const FFactory& Place = Roads[Index].Place;
		const RoadSlice& Last = Roads[Index].Layout.Slices.back();
		Look(Place, TEXT("start"), FVector(-22.0, -16.0, 16.0), FVector(30.0, 8.0, 2.0));
		Look(Place, TEXT("above"), FVector(Last.X / 2.0 - 60.0, Last.Y / 2.0 - 60.0, 100.0), FVector(Last.X / 2.0, Last.Y / 2.0, 0.0));
		Look(Place, TEXT("bend"), FVector(Last.X - 60.0, Last.Y > 20.0 ? -16.0 : 40.0, 30.0), FVector(Last.X, 8.0, 0.0));
	}
	Then(1.0, [this] {
		Remove(*GetWorld(), Roads[2].Place.Built);
		if (Roads.Num() > 3)
		{
			Remove(*GetWorld(), Roads[3].Place.Built);
		}
	});
	Then(3.0, [this] {
		const int32 Left = CountRemaining(*GetWorld(), Roads[2].Place.Built);
		Left == 0 ? Report(TEXT("ok removed ") + Roads[2].Place.Name) : Fail(FString::Printf(TEXT("%d parts remain after removal"), Left));
		for (int32 Index = Roads.Num() - 1; Index >= 5; --Index)
		{
			Remove(*GetWorld(), Roads[Index].Place.Built);
		}
		const FRoad& Before = Roads[0];
		const RoadSlice& Last = Before.Layout.Slices.back();
		const FVector End = Before.Place.Site.TransformPosition(FVector(Last.X + 4.0, Last.Y, Before.Layout.Levels.back()) * 100.0);
		const TOptional<FTransform> Open = OpenRailEnd(*GetWorld(), End, 1000.0, false);
		Open && FVector::Dist(Open->GetLocation(), End) <= RailCheck::SameEndCentimeters ? Report(TEXT("ok rail end is open again after removal")) : Fail(TEXT("rail end stays joined after removal"));
	});
	Then(3.0, [this] {
		for (int32 Index = 5; Index < Roads.Num(); ++Index)
		{
			const int32 Left = CountRemaining(*GetWorld(), Roads[Index].Place.Built);
			Expect(Left == 0, FString::Printf(TEXT("%s leaves %d parts"), *Roads[Index].Place.Name, Left));
		}
	});
}

void ACheckActor::BuildRail(FRoad& Road)
{
	const FBuildOutcome Outcome = Build(*GetWorld(), Game, Road.Place.Plan, Road.Place.Site, {});
	Road.Place.Built = Outcome.Built;
	Outcome.bSucceeded ? Report(TEXT("built ") + Road.Place.Name) : Fail(Road.Place.Name + TEXT(" build: ") + Outcome.Problem);
}

void ACheckActor::CheckJoined(const FRoad& Before, const FRoad& After)
{
	const TArray<AFGBuildableRailroadTrack*> Olds = RailCheck::TracksOf(Before.Place.Built);
	const TArray<AFGBuildableRailroadTrack*> News = RailCheck::TracksOf(After.Place.Built);
	const int32 Wanted = Before.Layout.WidthTiles == 3 ? 2 : 1;
	int32 Joined = 0;
	for (AFGBuildableRailroadTrack* Old : Olds)
	{
		for (AFGBuildableRailroadTrack* New : News)
		{
			Joined += Old->GetConnection(1)->GetConnections().Contains(New->GetConnection(0)) ? 1 : 0;
		}
	}
	const FString Line = FString::Printf(TEXT("%s joined %d of %d"), *After.Place.Name, Joined, Wanted);
	Joined == Wanted ? Report(TEXT("ok ") + Line) : Fail(Line);
}

void ACheckActor::MeasureRail(const FRoad& Road)
{
	const TArray<AFGBuildableRailroadTrack*> Tracks = RailCheck::TracksOf(Road.Place.Built);
	if (Tracks.Num() != static_cast<int32>(Road.Place.Plan.Tracks.size()))
	{
		Fail(FString::Printf(TEXT("%s tracks %d"), *Road.Place.Name, Tracks.Num()));
		return;
	}
	double Worst = 0.0;
	double Longest = 0.0;
	double LengthError = 0.0;
	int32 Broken = 0;
	int32 Units = 0;
	int32 PlannedUnits = 0;
	TSet<int32> Graphs;
	for (int32 Index = 0; Index < Tracks.Num(); ++Index)
	{
		const RailTrack& Wanted = Road.Place.Plan.Tracks[Index];
		Longest = FMath::Max(Longest, static_cast<double>(Tracks[Index]->GetLength()) / 100.0);
		Units += Tracks[Index]->GetDismantleRefundReturnsMultiplier();
		PlannedUnits += RoundedUnits(Wanted.Length, Game.Catalog.RailMetersPerCost);
		LengthError = FMath::Max(LengthError, FMath::Abs(Tracks[Index]->GetLength() / 100.0 - Wanted.Length));
		Graphs.Add(Tracks[Index]->GetTrackGraphID());
		for (const RailPoint& Point : Wanted.Points)
		{
			const FVector At = Road.Place.Site.TransformPosition(FVector(Point.At.X, Point.At.Y, Point.At.Z) * 100.0);
			FVector Found;
			FVector Along;
			Tracks[Index]->GetWorldLocationAndDirectionAtPosition(Tracks[Index]->FindTrackPositionClosestToWorldLocation(At), Found, Along);
			Worst = FMath::Max(Worst, FVector::Dist(At, Found) / 100.0);
		}
		if (Index > 0 && Road.Place.Plan.Tracks[Index - 1].Line == Wanted.Line && !Tracks[Index - 1]->GetConnection(1)->GetConnections().Contains(Tracks[Index]->GetConnection(0)))
		{
			++Broken;
		}
	}
	const FString Line = FString::Printf(TEXT("%s tracks %d longest %.1f m length error %.2f m position error %.3f m broken joints %d graphs %d cost units %d planned %d"), *Road.Place.Name, Tracks.Num(), Longest, LengthError, Worst, Broken, Graphs.Num(), Units, PlannedUnits);
	const bool bGood = Longest <= 100.0 && LengthError <= 0.5 && Worst <= RailCheck::AllowedMeters && Broken == 0 && Units == PlannedUnits && Graphs.Num() == (Road.Layout.WidthTiles == 3 ? 2 : 1) && !Graphs.Contains(INDEX_NONE);
	bGood ? Report(TEXT("ok ") + Line) : Fail(Line);
}
