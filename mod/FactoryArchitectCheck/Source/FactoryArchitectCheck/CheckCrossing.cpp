#include "CheckActor.h"
#include "Core/RailPlan.h"
#include "Core/RoadJunction.h"
#include "Engine/World.h"

#include <algorithm>

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace CrossingCheck
{
const FTransform Site(FRotator(0.0, 37.0, 0.0), FVector(-100000.0, -200000.0, 60000.0));
constexpr double Reach = 4000.0;

FVector At(double Along, double Across) { return Site.TransformPosition(FVector(Along, Across, 0.0) * 100.0); }

RoadLayout Flat(std::int32_t Width, double Forward)
{
	RoadLayout Layout;
	Layout.WidthTiles = Width;
	Layout.Slices = RoadSlices(Forward, 0.0, Width);
	Layout.Levels.assign(Layout.Slices.size() + 1, 0);
	return Layout;
}
}

// 시작점과 끝점 중 하나가 이미 지은 도로 위에 있는 곧은 길을 짓고 입구를 연다.
void ACheckActor::JoinRoad(const FVector& From, const FVector& Aim, const RoadRequest& Request, const FString& Name)
{
	const SiteSize Mouth{TileMeters, Request.WidthTiles * TileMeters};
	const auto Near = [&](const FVector& Point) { return NearbyFloors(*GetWorld(), Point, CrossingCheck::Reach); };
	const auto Under = [](const std::vector<FloorTile>& Floors, const FVector& Point) { return FloorUnder(Floors, Point.X / 100.0, Point.Y / 100.0, Point.Z / 100.0); };
	std::vector<FloorTile> Floors = Near(From);
	const std::optional<FloorTile> Start = Under(Floors, From);
	const std::vector<FloorTile> EndFloors = Near(Aim);
	const std::optional<FloorTile> End = Under(EndFloors, Aim);
	if (Start.has_value() == End.has_value())
	{
		Fail(Name + TEXT(" did not find the old road"));
		return;
	}
	Floors.insert(Floors.end(), EndFloors.begin(), EndFloors.end());
	const FloorTile& Old = Start ? *Start : *End;
	SitePose Pose = AlignToFloor(PoseFromFront(From.X / 100.0, From.Y / 100.0, (Aim - From).Rotation().Yaw, Mouth), Mouth, Old);
	if (Start)
	{
		Pose = MoveAhead(Pose, TilesToEdge(LocalFloors(Pose, Floors), Request.WidthTiles, Old.Top).value_or(0) * TileMeters);
	}
	FRoad Road;
	Road.Place.Name = Name;
	Road.Place.Site = FTransform(FRotator(0.0, Pose.Yaw, 0.0), FVector(Pose.X, Pose.Y, Old.Top) * 100.0);
	Road.Layout = CrossingCheck::Flat(Request.WidthTiles, Road.Place.Site.InverseTransformPosition(Aim).X / 100.0);
	const std::vector<LocalFloor> Local = LocalFloors(Pose, Floors);
	if (End && !(StopAtFloor(Road.Layout, Local, Old.Top) && EndsAtFloor(Road.Layout, Local, Old.Top)))
	{
		Fail(Name + TEXT(" does not reach the old road"));
		return;
	}
	const std::vector<RoadMouth> Mouths = MouthsOf(Road.Layout, Local, Old.Top);
	const bool bApart = !RoadOverlaps(*GetWorld(), Road.Place.Site, Road.Layout, 400.0);
	const int32 Closed = Mouths.empty() ? 0 : BarriersIn(*GetWorld(), Game, Road.Place.Site, Mouths.front(), Request.WidthTiles).Num();
	const bool bBlocked = Mouths.empty() || IsMouthBlocked(*GetWorld(), Road.Place.Site, Mouths.front(), Request.WidthTiles);
	const FString Line = FString::Printf(TEXT("%s mouths %d apart %d barriers %d/%d blocked %d"), *Name, static_cast<int32>(Mouths.size()), bApart, Closed, 2 * Request.WidthTiles, bBlocked);
	const bool bExpectBlocked = Name.StartsWith(TEXT("lamp"));
	Mouths.size() == 1 && bApart && Closed == 2 * Request.WidthTiles && bBlocked == bExpectBlocked ? Report(TEXT("ok ") + Line) : Fail(Line);
	if (Mouths.size() != 1 || bExpectBlocked)
	{
		return;
	}
	Road.Place.Plan = std::get<Plan>(MakeRoad(Road.Layout, Request, Game.Catalog));
	const FBuildOutcome Outcome = Build(*GetWorld(), Game, Road.Place.Plan, Road.Place.Site, {});
	Road.Place.Built = Outcome.Built;
	if (!Outcome.bSucceeded)
	{
		Fail(Name + TEXT(" build: ") + Outcome.Problem);
		return;
	}
	const RoadMouth Open = Mouths.front();
	const auto Passes = [this, Open, Site = Road.Place.Site, Width = Request.WidthTiles] {
		// 바닥에 닿지 않게 위로 띄워 두 도로에 걸친 자리를 본다.
		const FTransform Edge(FVector(Open.At.X, Open.At.Y, Open.At.Z) * 100.0);
		const FVector Extent(3.0, MouthHalfWidth(Width), 2.2);
		return !OverlapsBuilding(*GetWorld(), Edge * Site, FBox((FVector(0, 0, 2.8) - Extent) * 100.0, (FVector(0, 0, 2.8) + Extent) * 100.0));
	};
	const bool bShut = !Passes();
	const TArray<FBuiltPart> Gates = BarriersIn(*GetWorld(), Game, Road.Place.Site, Open, Request.WidthTiles);
	OpenedBarriers += Gates.Num();
	Remove(*GetWorld(), Gates);
	Roads.Add(Road);
	Then(2.0, [this, Name, Passes, Gates, Closed, bShut, Open, Site = Road.Place.Site, Width = Request.WidthTiles] {
		const int32 Gone = Gates.Num() - CountRemaining(*GetWorld(), Gates);
		const int32 Left = BarriersIn(*GetWorld(), Game, Site, Open, Width).Num();
		const bool bOpen = Passes();
		const FString Result = FString::Printf(TEXT("%s removed %d/%d left %d shut before %d open after %d"), *Name, Gone, Closed, Left, bShut, bOpen);
		Gone == Closed && Left == 0 && bShut && bOpen ? Report(TEXT("ok ") + Result) : Fail(Result);
	});
}

// 아래 길의 가운데를 직각으로 건너는 도로를 짓는다.
void ACheckActor::PassOver(const FRoad& Below, const FString& Name)
{
	constexpr int32 Slices = 30;
	constexpr double Run = Slices * TileMeters;
	constexpr double GroundCm = -100.0;
	FRoad Road;
	Road.Place.Name = Name;
	const FVector Middle = Below.Place.Site.TransformPosition(FVector(Below.Layout.Slices.size() * TileMeters / 2.0, 0.0, 0.0) * 100.0);
	const FRotator Turned = Below.Place.Site.Rotator() + FRotator(0.0, 90.0, 0.0);
	Road.Place.Site = FTransform(Turned, Middle - Turned.Vector() * Run * 50.0);
	Road.Layout = CrossingCheck::Flat(2, Run);
	std::vector<double> Ground;
	int32 Over = 0;
	bool bRail = false;
	for (std::size_t Index = 0; Index < Road.Layout.Slices.size(); ++Index)
	{
		const std::optional<Obstacle> Found = ObstacleOn(*GetWorld(), Road.Place.Site, Road.Layout, Index, Road.Place.Site.GetLocation().Z + GroundCm, 400.0);
		const std::optional<double> Deck = Found ? DeckOver({Found->Ground / 100.0, Found->Top / 100.0, Found->Rail}) : std::optional<double>();
		Over += Deck ? 1 : 0;
		bRail |= Found && Found->Rail;
		Ground.push_back(Deck ? *Deck - Road.Place.Site.GetLocation().Z / 100.0 : 0.0);
	}
	Road.Layout.Levels = RoadLevels(Road.Layout.Slices, Ground, 1);
	const bool bWantRail = !Below.Place.Plan.Tracks.empty();
	const FString Line = FString::Printf(TEXT("%s slices over %d/%d rail %d/%d highest %d m"), *Name, Over, Below.Layout.WidthTiles, bRail, bWantRail, *std::max_element(Road.Layout.Levels.begin(), Road.Layout.Levels.end()));
	const bool bFree = !RoadOverlaps(*GetWorld(), Road.Place.Site, Road.Layout, 400.0);
	Over == Below.Layout.WidthTiles && bRail == bWantRail && bFree && Road.Layout.Levels.front() == 0 ? Report(TEXT("ok ") + Line) : Fail(Line);
	Road.Place.Plan = std::get<Plan>(MakeRoad(Road.Layout, {2, false, false, true, 0}, Game.Catalog));
	const FBuildOutcome Outcome = Build(*GetWorld(), Game, Road.Place.Plan, Road.Place.Site, {});
	Road.Place.Built = Outcome.Built;
	Outcome.bSucceeded ? Roads.Add(Road) : (Fail(Name + TEXT(" build: ") + Outcome.Problem), 0);
}

void ACheckActor::StartCrossing()
{
	const auto Old = [this](const FString& Name, const FTransform& Site, std::size_t Design) {
		FRoad Road;
		Road.Place.Name = Name;
		Road.Place.Site = Site;
		Road.Layout = CrossingCheck::Flat(2, 160.0);
		Road.Place.Plan = std::get<Plan>(MakeRoad(Road.Layout, {2, false, false, true, Design}, Game.Catalog));
		const FBuildOutcome Outcome = Build(*GetWorld(), Game, Road.Place.Plan, Site, {});
		Road.Place.Built = Outcome.Built;
		Outcome.bSucceeded ? Roads.Add(Road) : (Fail(Name + TEXT(" build: ") + Outcome.Problem), 0);
	};
	Then(0.0, [this, Old] {
		Old(TEXT("old"), CrossingCheck::Site, 0);
		Old(TEXT("under"), FTransform(FRotator(0.0, 37.0, 0.0), CrossingCheck::At(0.0, 700.0)), 0);
		FRoad Rail;
		Rail.Place.Name = TEXT("under-rail");
		Rail.Place.Site = FTransform(FRotator(0.0, 37.0, 0.0), CrossingCheck::At(0.0, 1100.0));
		Rail.Layout.WidthTiles = 2;
		Rail.Layout.Slices = RailSlices(160.0, 0.0, 2);
		Rail.Layout.Levels.assign(Rail.Layout.Slices.size() + 1, 0);
		Rail.Place.Plan = std::get<Plan>(MakeRail(Rail.Layout, {}, Game.Catalog));
		const FBuildOutcome Outcome = Build(*GetWorld(), Game, Rail.Place.Plan, Rail.Place.Site, {});
		Rail.Place.Built = Outcome.Built;
		Outcome.bSucceeded ? Roads.Add(Rail) : (Fail(TEXT("under-rail build: ") + Outcome.Problem), 0);
		Old(TEXT("lit"), FTransform(FRotator(0.0, 37.0, 0.0), CrossingCheck::At(0.0, 300.0)), 1);
	});
	Then(3.0, [this] {
		using CrossingCheck::At;
		JoinRoad(At(50.0, 10.0), At(50.0, 60.0), {2, false, false, true, 0}, TEXT("from-old"));
		JoinRoad(At(52.0, -45.0), At(52.0, 6.0), {2, false, true, true, 0}, TEXT("onto-old"));
		JoinRoad(At(120.0, 3.0), At(120.0, -50.0), {3, false, false, true, 0}, TEXT("wide-from-old"));
		JoinRoad(At(100.0, 45.0), At(100.0, 13.0), {1, false, false, true, 0}, TEXT("narrow-onto-old"));
		// 가로등은 오른쪽 가장자리에 32 m 마다 선다.
		JoinRoad(At(16.0, 310.0), At(16.0, 360.0), {2, false, false, true, 0}, TEXT("lamp-in-the-way"));
		const TArray<FRoad> Before = Roads;
		for (const FRoad& Road : Before)
		{
			if (Road.Place.Name.StartsWith(TEXT("under")))
			{
				PassOver(Road, TEXT("over-") + Road.Place.Name);
			}
		}
	});
	Then(4.0, [this] {
		const int32 Lost = Roads[0].Place.Built.Num() - CountRemaining(*GetWorld(), Roads[0].Place.Built);
		const FString Total = FString::Printf(TEXT("old road lost %d parts, opened %d"), Lost, OpenedBarriers);
		Lost == OpenedBarriers ? Report(TEXT("ok ") + Total) : Fail(Total);
		for (const FRoad& Road : Roads)
		{
			// 선로가 있으면 바닥이 아니라 선로의 높이가 재진다.
			if (Road.Place.Plan.Tracks.empty())
			{
				MeasureRoad(Road);
			}
			if (Road.Place.Name.StartsWith(TEXT("under")))
			{
				CheckClear(Road);
			}
		}
	});
}
