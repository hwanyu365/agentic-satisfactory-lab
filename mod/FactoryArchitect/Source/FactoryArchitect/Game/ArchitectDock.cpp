#include "../Core/Facade.h"
#include "../Core/StationPlan.h"
#include "../Ui/ArchitectHud.h"
#include "../Ui/ArchitectMenu.h"
#include "ArchitectActor.h"
#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"

#include <algorithm>

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace ArchitectDock
{
constexpr double EndReach = 1000.0;
constexpr double LaneGap = 800.0;
constexpr double SameEnd = 20.0;
// 건설이 선로를 잇는 거리보다 짧아야 지은 고리의 두 끝이 모두 이어진다.
constexpr double LoopEnd = 9.0;
// 선로나 도로에 이을 높이가 정해져 있으므로 바닥이 땅에 조금 묻히는 것까지만 봐준다.
constexpr double BuriedLimit = 30.0;
constexpr double GroundStep = 400.0;
constexpr double GroundUp = 3000.0;
constexpr double GroundDown = 6000.0;
constexpr double Tall = 2100.0;
constexpr double HalfDeep = 1720.0;
constexpr double LoopHeadroom = 700.0;

FString NameOf(const DockRequest& Request) { return Request.Trucks ? FString::Printf(TEXT("%s %d곳"), Request.Yard.Fluid ? TEXT("유체 트럭 정류장") : TEXT("트럭 정류장"), Request.Yard.Stops) : FString::Printf(TEXT("기차역 · %s %d칸"), Request.Rail.Fluid ? TEXT("유체") : TEXT("화물"), Request.Rail.Cars); }

FString HallNote(const FGameParts& Game, const Plan& Chosen, std::size_t Style, bool bOpen)
{
	if (std::find(Chosen.Missing.begin(), Chosen.Missing.end(), Part::Wall) != Chosen.Missing.end())
	{
		return FString::Printf(TEXT("해제하지 않아 건물 없이 짓습니다: %s"), *Game.LockedText(Locked{Part::Wall}));
	}
	if (bOpen && std::find(Chosen.Missing.begin(), Chosen.Missing.end(), Part::Beam) != Chosen.Missing.end())
	{
		return FString::Printf(TEXT("해제하지 않아 건물 없이 짓습니다: %s"), *Game.LockedText(Locked{Part::Beam}));
	}
	TArray<FString> Notes;
	if (!Chosen.Substituted.empty())
	{
		Notes.Add(FString::Printf(TEXT("해제하지 않아 %s 부품으로 대신합니다: %s"), Styles().front().Name, *Game.LockedText(Chosen.Substituted, Style)));
	}
	if (!Chosen.Missing.empty())
	{
		Notes.Add(FString::Printf(TEXT("해제하지 않아 빠지는 건물 부품: %s"), *Game.LockedText(Chosen.Missing)));
	}
	return FString::Join(Notes, TEXT("\n"));
}

// 윤곽의 네 모서리와 높이.
FBox OutlineOf(const Placement& One)
{
	const FVector Center = FVector(One.Position.X, One.Position.Y, One.Position.Z) * 100.0;
	const FVector Half(PlatformMeters * 50.0 - 20.0, 1700.0, 0.0);
	return IsTruckStop(One.Kind) ? FBox(Center + FVector(-243.0, -533.0, 0.0), Center + FVector(1197.0, 1051.0, 1110.0)) : FBox(Center - Half, Center + Half + FVector(0.0, 0.0, 600.0));
}
}

// 짓기로 한 바닥 위로 땅이 얼마나 솟았는지.
double AArchitectActor::GroundAbove(double Length, double Width) const
{
	using namespace ArchitectDock;
	double Highest = -MAX_dbl;
	for (double Along = GroundStep / 2.0; Along < Length; Along += GroundStep)
	{
		for (double Across = GroundStep / 2.0; Across < Width; Across += GroundStep)
		{
			const FVector Point = RoadCheck.Site.TransformPosition(FVector(Along, Across, 0.0));
			FVector Hit;
			ESurface Surface = ESurface::Ground;
			if (TraceSurface(Point + FVector(0, 0, GroundUp), Point - FVector(0, 0, GroundDown), Hit, Surface, true))
			{
				Highest = FMath::Max(Highest, Hit.Z - Point.Z);
			}
		}
	}
	return Highest;
}

// 외벽이 놓일 옆자리가 막혔으면 외벽만 빼고 다시 계산한다.
void AArchitectActor::DropBlockedFacade(HallRequest Hall, const TFunction<std::variant<Plan, Locked>(const HallRequest&)>& Make)
{
	std::vector<BeamLine>& Beams = RoadCheck.Chosen.Beams;
	const double Reach = Facades()[Hall.Facade].Reach * 100.0;
	if (!Hall.Built || Hall.Open || std::none_of(Beams.begin(), Beams.end(), [](const BeamLine& Beam) { return Beam.Kind == Part::Brace; }))
	{
		return;
	}
	const FVector Low(OnYard() ? TileMeters * 100.0 : 0.0, 0.0, ArcadeMeters * 100.0);
	const FVector High(RoadCheck.Layout.Slices.size() * TileMeters * 100.0, RoadCheck.Layout.WidthTiles * TileMeters * 100.0, RoadCheck.Chosen.HeightMeters * 100.0);
	const FVector Out = OnYard() ? FVector(Reach, 0.0, 0.0) : FVector(0.0, Reach, 0.0);
	const FVector Along = OnYard() ? FVector(0.0, High.Y, 0.0) : FVector(High.X, 0.0, 0.0);
	const FVector Up(0.0, 0.0, High.Z - Low.Z);
	const FVector Far = OnYard() ? FVector(High.X, 0.0, Low.Z) : FVector(0.0, High.Y, Low.Z);
	// 겹침 판정이 상자를 30 cm 씩 줄인다.
	const FVector Inset = Out.GetSafeNormal() * 30.0;
	if (OverlapsBuilding(*GetWorld(), RoadCheck.Site, FBox(Low - Out - Inset, Low + Along + Up)) || OverlapsBuilding(*GetWorld(), RoadCheck.Site, FBox(Far, Far + Along + Up + Out + Inset)))
	{
		Hall.Facade = 0;
		RoadCheck.Chosen = std::get<Plan>(Make(Hall));
		RoadCheck.Advice = TEXT("옆자리가 막혀 외벽 없이 짓습니다. ");
	}
}

void AArchitectActor::PlanDock()
{
	using namespace ArchitectDock;
	RoadCheck = FRoadCheck();
	RoadCheck.bPlanned = true;
	RoadCheck.RailEnd = OpenRailEnd(*GetWorld(), RoadAim, EndReach, false);
	if (!RoadCheck.RailEnd)
	{
		RoadCheck.Problem = TEXT("아직 이어지지 않은 평평한 선로 끝을 바라봐 주세요.");
		return;
	}
	RoadCheck.bSnapped = true;
	const FTransform End = *RoadCheck.RailEnd;
	const bool bRight = bRoadOtherWay;
	const bool bHall = Dock.Rail.Hall.Built;
	RoadCheck.Site = FTransform(End.GetRotation(), End.TransformPosition(FVector(0.0, -StationRail(bRight, bHall) * 100.0, 0.0)));
	RoadCheck.Layout = StationLayout(Dock.Rail.Cars, bHall);
	const auto Made = MakeStation(Dock.Rail, bRight, Game.Catalog);
	if (const Locked* Missing = std::get_if<Locked>(&Made))
	{
		RoadCheck.Problem = FString::Printf(TEXT("먼저 해제해야 합니다: %s"), *Game.LockedText(*Missing));
		return;
	}
	RoadCheck.Chosen = std::get<Plan>(Made);
	DropBlockedFacade(Dock.Rail.Hall, [&](const HallRequest& Hall) {
		StationRequest Plain = Dock.Rail;
		Plain.Hall = Hall;
		return MakeStation(Plain, bRight, Game.Catalog);
	});
	for (const double Side : {-LaneGap, LaneGap})
	{
		const FVector Beside = End.TransformPosition(FVector(0.0, Side, 0.0));
		if (const TOptional<FTransform> Other = OpenRailEnd(*GetWorld(), Beside, SameEnd, false); Other && (Other->GetUnitAxis(EAxis::X) | End.GetUnitAxis(EAxis::X)) > 0.99)
		{
			RoadCheck.Problem = TEXT("복선의 끝에는 놓을 수 없습니다. 플랫폼이 옆 선로를 덮습니다. 단선으로 떼어 낸 뒤 지어 주세요.");
			return;
		}
	}

	const double Length = RoadCheck.Layout.Slices.size() * TileMeters * 100.0;
	const double Middle = StationRail(bRight, bHall) * 100.0;
	CheckLevelSite(FMath::Max(Tall, RoadCheck.Chosen.HeightMeters * 100.0));
	if (RoadCheck.Problem.IsEmpty() && OverlapsBuilding(*GetWorld(), RoadCheck.Site, FBox(FVector(0.0, Middle - HalfDeep, 0.0), FVector(Length, Middle + HalfDeep, Tall))))
	{
		RoadCheck.Problem = TEXT("다른 건물과 겹칩니다.");
	}
	RoadCheck.Advice += Dock.Rail.Fluid ? TEXT("파이프는 화살표, 전력은 노란 표시에 이어 주세요.") : TEXT("벨트는 화살표, 전력은 노란 표시에 이어 주세요.");
	RoadCheck.Cost = TotalCost(RoadCheck.Chosen, Game.Catalog, RoadCheck.Pillars.Num());
	CheckShortage();
}

void AArchitectActor::CheckLevelSite(double Headroom)
{
	using namespace ArchitectDock;
	const double Highest = GroundAbove(RoadCheck.Layout.Slices.size() * TileMeters * 100.0, RoadCheck.Layout.WidthTiles * TileMeters * 100.0);
	if (Highest > BuriedLimit)
	{
		RoadCheck.Problem = FString::Printf(TEXT("앞의 땅이 선로보다 %.1f m 높습니다. 평평한 곳까지 선로를 이은 뒤 지어 주세요."), Highest / 100.0);
	}
	else if (RoadOverlaps(*GetWorld(), RoadCheck.Site, RoadCheck.Layout, Headroom))
	{
		RoadCheck.Problem = TEXT("다른 건물과 겹칩니다.");
	}
	PlaceSupports(RoadSupports(RoadCheck.Layout), true);
}

void AArchitectActor::PlanLoop()
{
	using namespace ArchitectDock;
	RoadCheck = FRoadCheck();
	RoadCheck.bPlanned = true;
	RoadCheck.RailEnd = OpenRailEnd(*GetWorld(), RoadAim, EndReach, true);
	const auto IsOpen = [&](double Side) {
		const TOptional<FTransform> One = OpenRailEnd(*GetWorld(), RoadCheck.RailEnd->TransformPosition(FVector(0.0, Side, 0.0)), LoopEnd, false);
		return One && (One->GetUnitAxis(EAxis::X) | RoadCheck.RailEnd->GetUnitAxis(EAxis::X)) > 0.99;
	};
	if (!RoadCheck.RailEnd || !IsOpen(-LaneGap / 2.0) || !IsOpen(LaneGap / 2.0))
	{
		RoadCheck.Problem = TEXT("아직 이어지지 않은 평평한 복선의 끝을 바라봐 주세요.");
		return;
	}
	RoadCheck.bSnapped = true;
	RoadCheck.Layout = LoopLayout();
	RoadCheck.Site = FTransform(RoadCheck.RailEnd->GetRotation(), RoadCheck.RailEnd->TransformPosition(FVector(0.0, -RoadCheck.Layout.WidthTiles * TileMeters * 50.0, 0.0)));
	const auto Made = MakeLoop(Rail, Game.Catalog);
	if (const Locked* Missing = std::get_if<Locked>(&Made))
	{
		RoadCheck.Problem = FString::Printf(TEXT("먼저 해제해야 합니다: %s"), *Game.LockedText(*Missing));
		return;
	}
	RoadCheck.Chosen = std::get<Plan>(Made);
	CheckLevelSite(LoopHeadroom);
	RoadCheck.Advice = TEXT("기차가 고리를 돌아 옆 선로로 돌아옵니다.");
	RoadCheck.Cost = TotalCost(RoadCheck.Chosen, Game.Catalog, RoadCheck.Pillars.Num());
	CheckShortage();
}

void AArchitectActor::PlanYard()
{
	using namespace ArchitectDock;
	RoadCheck = FRoadCheck();
	RoadCheck.bPlanned = true;
	const FVector Aim = RoadAim / 100.0;
	const std::vector<FloorTile> Nearby = NearbyFloors(*GetWorld(), RoadAim, YardReach * 100.0);
	const std::optional<FloorTile> Floor = FloorUnder(Nearby, Aim.X, Aim.Y, Aim.Z);
	if (!Floor)
	{
		RoadCheck.Problem = TEXT("이미 지은 도로의 평평한 바닥을 바라봐 주세요.");
		return;
	}
	const std::vector<RoadMouth> Mouths = YardMouths(Dock.Yard.Stops);
	const auto SiteOf = [&](const SitePose& Pose) { return FTransform(FRotator(0.0, Pose.Yaw, 0.0), FVector(Pose.X, Pose.Y, Floor->Top) * 100.0); };
	const auto IsOpen = [&](const SitePose& Pose) {
		return !IsBehindYard(*GetWorld(), SiteOf(Pose), YardLayout(Dock.Yard.Stops)) && std::none_of(Mouths.begin(), Mouths.end(), [&](const RoadMouth& Mouth) { return IsMouthBlocked(*GetWorld(), SiteOf(Pose), Mouth, YardMouthTiles); });
	};
	RoadCheck.Layout = YardLayout(Dock.Yard.Stops);
	const double Width = RoadCheck.Layout.WidthTiles * TileMeters * 100.0;
	const std::optional<YardSpot> Found = FindYard(Nearby, *Floor, Aim.X, Aim.Y, Dock.Yard.Stops, bRoadOtherWay, IsOpen);
	if (!Found)
	{
		RoadCheck.Layout = RoadLayout();
		RoadCheck.Problem = FString::Printf(TEXT("%s 도로에 %.0f m 이상 곧고 평평한 빈 가장자리가 있어야 합니다."), bRoadOtherWay ? TEXT("반대쪽에는 놓을 수 없습니다.") : TEXT("여기에는 붙일 수 없습니다."), Width / 100.0);
		return;
	}
	RoadCheck.bSnapped = true;
	RoadCheck.Site = SiteOf(Found->Pose);
	const auto Made = MakeYard(Dock.Yard, Game.Catalog);
	if (const Locked* Missing = std::get_if<Locked>(&Made))
	{
		RoadCheck.Problem = FString::Printf(TEXT("먼저 해제해야 합니다: %s"), *Game.LockedText(*Missing));
		return;
	}
	RoadCheck.Chosen = std::get<Plan>(Made);
	DropBlockedFacade(Dock.Yard.Hall, [&](const HallRequest& Hall) {
		YardRequest Plain = Dock.Yard;
		Plain.Hall = Hall;
		return MakeYard(Plain, Game.Catalog);
	});
	if (const double Highest = GroundAbove(RoadCheck.Layout.Slices.size() * TileMeters * 100.0, Width); Highest > BuriedLimit)
	{
		RoadCheck.Problem = FString::Printf(TEXT("옆의 땅이 도로보다 %.1f m 높습니다. 도로의 반대쪽이나 평평한 곳을 골라 주세요."), Highest / 100.0);
	}
	else if (YardOverlaps(*GetWorld(), RoadCheck.Site, RoadCheck.Layout, RoadCheck.Chosen.HeightMeters * 100.0))
	{
		RoadCheck.Problem = TEXT("다른 건물과 겹칩니다.");
	}
	else if (!Found->Open)
	{
		RoadCheck.Problem = TEXT("도로의 가로등이나 구조물이 드나드는 자리를 막거나, 다른 정류장의 뒤쪽입니다. 반대쪽이나 다른 도로를 골라 주세요.");
	}
	for (const RoadMouth& Mouth : Mouths)
	{
		RoadCheck.Cleared.Append(BarriersIn(*GetWorld(), Game, RoadCheck.Site, Mouth, YardMouthTiles));
	}
	std::vector<RoadSupport> Posts;
	for (const RoadPost& Post : YardPosts(Dock.Yard.Stops))
	{
		Posts.push_back({{Post}});
	}
	PlaceSupports(Posts, false);
	RoadCheck.Advice += FString::Printf(TEXT("%s는 흰 화살표, 연료 벨트는 주황 화살표, 전력은 노란 표시에 이어 주세요."), Dock.Yard.Fluid ? TEXT("파이프") : TEXT("벨트"));
	RoadCheck.Cost = TotalCost(RoadCheck.Chosen, Game.Catalog, RoadCheck.Pillars.Num());
	if (!RoadCheck.Cleared.IsEmpty())
	{
		RoadCheck.Advice += FString::Printf(TEXT(" 기존 도로의 난간 %d개를 치웁니다."), RoadCheck.Cleared.Num());
		RoadCheck.Cost = WithRefund(RoadCheck.Cost, Game.Catalog.Cost[SlotOf(0, Part::Barrier)], RoadCheck.Cleared.Num());
	}
	CheckShortage();
}

void AArchitectActor::DrawDock()
{
	constexpr float Life = 0.5f;
	constexpr float Thick = 12.0f;
	constexpr double ArrowLength = 400.0;
	constexpr double ArrowHead = 100.0;
	const bool bGood = RoadCheck.Problem.IsEmpty() && ShortageText.IsEmpty();
	const FLinearColor Bad(1.0f, 0.05f, 0.05f);
	const auto Draw = [&](const FVector& From, const FVector& To, const FLinearColor& Tint) {
		Lines->DrawLine(RoadCheck.Site.TransformPosition(From), RoadCheck.Site.TransformPosition(To), bGood ? Tint : Bad, SDPG_World, Thick, Life);
	};
	const auto Local = [](const Vector& At) { return FVector(At.X, At.Y, At.Z) * 100.0; };
	if (RoadCheck.Chosen.HeightMeters > 0.0)
	{
		const double Near = OnYard() ? TileMeters * 100.0 : 0.0;
		const double Length = RoadCheck.Layout.Slices.size() * TileMeters * 100.0;
		const double Width = RoadCheck.Layout.WidthTiles * TileMeters * 100.0;
		const FVector Corners[] = {FVector(Near, 0.0, 0.0), FVector(Length, 0.0, 0.0), FVector(Length, Width, 0.0), FVector(Near, Width, 0.0)};
		const FVector Top(0.0, 0.0, RoadCheck.Chosen.HeightMeters * 100.0);
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			Draw(Corners[Corner], Corners[Corner] + Top, FLinearColor(0.6f, 0.8f, 1.0f));
			Draw(Corners[Corner] + Top, Corners[(Corner + 1) % 4] + Top, FLinearColor(0.6f, 0.8f, 1.0f));
		}
		for (const BeamLine& Beam : RoadCheck.Chosen.Beams)
		{
			if (Beam.Kind == Part::Brace)
			{
				Lines->DrawLine(RoadCheck.Site.TransformPosition(Local(Beam.From)), RoadCheck.Site.TransformPosition(Local(Beam.To)), bGood ? FLinearColor(0.6f, 0.8f, 1.0f) : Bad, SDPG_World, Thick / 3, Life);
			}
		}
	}
	if (OnYard() && RoadCheck.bSnapped)
	{
		for (const RoadMouth& Mouth : YardMouths(Dock.Yard.Stops))
		{
			const FVector Half(0.0, YardMouthTiles * TileMeters * 50.0, 0.0);
			const FVector Above(0.0, 0.0, 20.0);
			Draw(Local(Mouth.At) - Half + Above, Local(Mouth.At) + Half + Above, FLinearColor::Green);
		}
	}
	for (const Placement& One : RoadCheck.Chosen.Placements)
	{
		const bool bTruck = IsTruckStop(One.Kind);
		if (!IsCargoPlatform(One.Kind) && One.Kind != Part::TrainStation && !bTruck)
		{
			continue;
		}
		const FVector Center = Local(One.Position);
		const FBox Outline = ArchitectDock::OutlineOf(One);
		const FLinearColor Tint = One.Kind == Part::TrainStation ? FLinearColor(0.2f, 1.0f, 0.5f) : FLinearColor(0.1f, 0.6f, 1.0f);
		const FVector Corners[] = {Outline.Min, FVector(Outline.Max.X, Outline.Min.Y, Outline.Min.Z), FVector(Outline.Max.X, Outline.Max.Y, Outline.Min.Z), FVector(Outline.Min.X, Outline.Max.Y, Outline.Min.Z)};
		const FVector Top(0.0, 0.0, Outline.Max.Z - Outline.Min.Z);
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const FVector& From = Corners[Corner];
			const FVector& To = Corners[(Corner + 1) % 4];
			Draw(From + Top, To + Top, Tint);
			Draw(From, From + Top, Tint);
		}
		for (const StationPort& Port : PortsOf(One))
		{
			const FVector At = Local(Port.At);
			if (Port.Kind == StationPort::Use::Power)
			{
				for (const FVector& Axis : {FVector(100, 0, 0), FVector(0, 100, 0), FVector(0, 0, 100)})
				{
					Draw(At - Axis, At + Axis, FLinearColor(1.0f, 0.8f, 0.1f));
				}
				continue;
			}
			const FVector Away = bTruck ? FVector(1.0, 0.0, 0.0) : FVector(0.0, At.Y > Center.Y ? 1.0 : -1.0, 0.0);
			const FVector Aside(Away.Y, Away.X, 0.0);
			const bool bLeaves = Port.Kind == StationPort::Use::BeltOut || Port.Kind == StationPort::Use::PipeOut;
			const FVector Tip = bLeaves ? At + Away * ArrowLength : At;
			const FVector Tail = bLeaves ? At : At + Away * ArrowLength;
			const FVector Back = (Tail - Tip).GetSafeNormal() * ArrowHead;
			const FLinearColor Shade = Port.Kind == StationPort::Use::Fuel ? FLinearColor(1.0f, 0.35f, 0.05f) : FLinearColor::White;
			Draw(Tail, Tip, Shade);
			Draw(Tip, Tip + Back + Aside * ArrowHead, Shade);
			Draw(Tip, Tip + Back - Aside * ArrowHead, Shade);
		}
	}
}

void AArchitectActor::BuildDock()
{
	Game.UpdateUnlocks(*GetWorld());
	OnYard() ? PlanYard() : OnLoop() ? PlanLoop() : PlanDock();
	const AFGCharacterPlayer* Character = GetCharacter();
	if (Character == nullptr || !RoadCheck.Problem.IsEmpty() || !ShortageText.IsEmpty())
	{
		return;
	}
	const FRoadCheck Done = RoadCheck;
	const FBuildOutcome Outcome = Build(*GetWorld(), Game, Done.Chosen, Done.Site, Done.Pillars, OnLoop() ? FString() : FString(BuildingBundle));
	StopPreview();
	if (!Outcome.bSucceeded)
	{
		UndoBuild(Outcome);
		return;
	}
	Remove(*GetWorld(), Done.Cleared);
	Game.Consume(*Character, Done.Cost);
	if (OnYard())
	{
		Notify(NoticeKind::Success, TEXT("트럭 정류장을 지었습니다"), FString::Printf(TEXT("정류장 %d곳. 전력과 연료를 잇고, 정류장마다 싣기와 내리기를 골라 주세요."), Dock.Yard.Stops));
		return;
	}
	if (OnLoop())
	{
		Notify(NoticeKind::Success, TEXT("되돌림 고리를 지었습니다"), TEXT("이제 기차가 이 끝에서 옆 선로로 돌아옵니다. 고리가 양 끝에 있으면 계속 돕니다."));
		return;
	}
	Notify(NoticeKind::Success, TEXT("기차역을 지었습니다"), FString::Printf(TEXT("화물 플랫폼 %d칸. 역과 플랫폼에 전력을 잇고, 플랫폼마다 싣기와 내리기를 골라 주세요."), Dock.Rail.Cars));
}

FHudState AArchitectActor::DockHudState() const
{
	FHudState State;
	State.bPlacing = true;
	State.bRoad = true;
	State.bDock = true;
	State.bYard = OnYard();
	State.bFluid = OnYard() ? Dock.Yard.Fluid : Dock.Rail.Fluid;
	State.bLoop = OnLoop();
	State.Title = FText::FromString(OnLoop() ? FString(TEXT("되돌림 고리")) : ArchitectDock::NameOf(Dock));
	if (!bAiming || !RoadCheck.bPlanned)
	{
		return State;
	}
	State.Snap = FText::FromString(!RoadCheck.bSnapped ? TEXT("") : OnYard() ? TEXT("기존 도로의 옆에 붙임") : TEXT("기존 선로에 이음"));
	State.Placing = !RoadCheck.Problem.IsEmpty() ? EPlacing::Blocked : !ShortageText.IsEmpty() ? EPlacing::Short : EPlacing::Ready;
	State.Reason = FText::FromString(State.Placing == EPlacing::Blocked ? RoadCheck.Problem : ShortageText);
	State.Advice = FText::FromString(State.Placing == EPlacing::Blocked ? FString() : RoadCheck.Advice);
	return State;
}

void AArchitectActor::FillDockMenu(FMenuState& State) const
{
	const auto IsLocked = [this](Part Kind) { return !Game.Catalog.Unlocked[SlotOf(0, Kind)]; };
	State.bStationLocked = IsLocked(Part::TrainStation) || (IsLocked(Part::FreightPlatform) && IsLocked(Part::FluidPlatform));
	State.bYardLocked = IsLocked(Part::TruckStation) && IsLocked(Part::FluidTruckStation);
	State.bSolidDockLocked = IsLocked(OnYard() ? Part::TruckStation : Part::FreightPlatform);
	State.bFluidDockLocked = IsLocked(OnYard() ? Part::FluidTruckStation : Part::FluidPlatform);
	const auto Made = OnYard() ? MakeYard(Dock.Yard, Game.Catalog) : MakeStation(Dock.Rail, false, Game.Catalog);
	if (const Locked* Missing = std::get_if<Locked>(&Made))
	{
		State.RoadBlocked = FText::FromString(FString::Printf(TEXT("먼저 해제해야 합니다: %s"), *Game.LockedText(*Missing)));
		return;
	}
	const Plan& Chosen = std::get<Plan>(Made);
	State.DesignNote = FText::FromString(ArchitectDock::HallNote(Game, Chosen, OnYard() ? Dock.Yard.Hall.Style : Dock.Rail.Hall.Style, OnYard() ? Dock.Yard.Hall.Open : Dock.Rail.Hall.Open));
	for (std::size_t Style = 0; Style < Styles().size(); ++Style)
	{
		DockRequest Tried = Dock;
		Tried.Rail.Hall = Tried.Yard.Hall = {true, Style, Dock.Rail.Hall.Shape, Dock.Rail.Hall.Open, Dock.Rail.Hall.Facade};
		const auto Hall = OnYard() ? MakeYard(Tried.Yard, Game.Catalog) : MakeStation(Tried.Rail, false, Game.Catalog);
		const Plan* Covered = std::get_if<Plan>(&Hall);
		State.HallLocked.Add(Covered != nullptr && (!Covered->Substituted.empty() || !Covered->Missing.empty()));
	}
	FillWayMaterials(State, TotalCost(Chosen, Game.Catalog, 0));
}
