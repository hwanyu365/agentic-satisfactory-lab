#include "../Core/StationPlan.h"
#include "../Ui/ArchitectHud.h"
#include "../Ui/ArchitectMenu.h"
#include "ArchitectActor.h"
#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace ArchitectDock
{
constexpr double EndReach = 1000.0;
constexpr double LaneGap = 800.0;
constexpr double SameEnd = 20.0;
// 선로를 이을 높이가 정해져 있으므로 바닥이 땅에 조금 묻히는 것까지만 봐준다.
constexpr double BuriedLimit = 30.0;
constexpr double GroundStep = 400.0;
constexpr double GroundUp = 3000.0;
constexpr double GroundDown = 6000.0;
constexpr double Tall = 2100.0;
constexpr double HalfDeep = 1720.0;

FString NameOf(const StationRequest& Request) { return FString::Printf(TEXT("기차역 · 화물 %d칸"), Request.Cars); }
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
	RoadCheck.Site = FTransform(End.GetRotation(), End.TransformPosition(FVector(0.0, -StationRail(bRight) * 100.0, 0.0)));
	RoadCheck.Layout = StationLayout(Dock.Cars);
	const auto Made = MakeStation(Dock, bRight, Game.Catalog);
	if (const Locked* Missing = std::get_if<Locked>(&Made))
	{
		RoadCheck.Problem = FString::Printf(TEXT("%s 부품을 해제해야 합니다."), *Game.NameOf(*Missing).ToString());
		return;
	}
	RoadCheck.Chosen = std::get<Plan>(Made);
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
	const double Width = RoadCheck.Layout.WidthTiles * TileMeters * 100.0;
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
	const double Middle = StationRail(bRight) * 100.0;
	if (Highest > BuriedLimit)
	{
		RoadCheck.Problem = FString::Printf(TEXT("앞의 땅이 선로보다 %.1f m 높습니다. 평평한 곳까지 선로를 이은 뒤 지어 주세요."), Highest / 100.0);
	}
	else if (RoadOverlaps(*GetWorld(), RoadCheck.Site, RoadCheck.Layout, Tall) || OverlapsBuilding(*GetWorld(), RoadCheck.Site, FBox(FVector(0.0, Middle - HalfDeep, 0.0), FVector(Length, Middle + HalfDeep, Tall))))
	{
		RoadCheck.Problem = TEXT("다른 건물과 겹칩니다.");
	}
	PlacePillars();
	RoadCheck.Advice = TEXT("벨트는 화살표, 전력은 노란 표시에 이어 주세요.");
	RoadCheck.Cost = TotalCost(RoadCheck.Chosen, Game.Catalog, RoadCheck.Pillars.Num());
	CheckShortage();
}

void AArchitectActor::DrawDock()
{
	constexpr float Life = 0.5f;
	constexpr float Thick = 12.0f;
	constexpr double ArrowLength = 400.0;
	constexpr double ArrowHead = 100.0;
	constexpr double Outline = 600.0;
	const bool bGood = RoadCheck.Problem.IsEmpty() && ShortageText.IsEmpty();
	const FLinearColor Bad(1.0f, 0.05f, 0.05f);
	const auto Draw = [&](const FVector& From, const FVector& To, const FLinearColor& Tint) {
		Lines->DrawLine(RoadCheck.Site.TransformPosition(From), RoadCheck.Site.TransformPosition(To), bGood ? Tint : Bad, SDPG_World, Thick, Life);
	};
	const auto Local = [](const Vector& At) { return FVector(At.X, At.Y, At.Z) * 100.0; };
	for (const Placement& One : RoadCheck.Chosen.Placements)
	{
		if (One.Kind != Part::FreightPlatform && One.Kind != Part::TrainStation)
		{
			continue;
		}
		const FVector Center = Local(One.Position);
		const FVector Half(PlatformMeters * 50.0 - 20.0, 1700.0, 0.0);
		const FLinearColor Tint = One.Kind == Part::TrainStation ? FLinearColor(0.2f, 1.0f, 0.5f) : FLinearColor(0.1f, 0.6f, 1.0f);
		const FVector Corners[] = {FVector(-Half.X, -Half.Y, 0), FVector(Half.X, -Half.Y, 0), FVector(Half.X, Half.Y, 0), FVector(-Half.X, Half.Y, 0)};
		const FVector Top(0.0, 0.0, Outline);
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const FVector From = Center + Corners[Corner];
			const FVector To = Center + Corners[(Corner + 1) % 4];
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
			const FVector Out(0.0, At.Y > Center.Y ? 1.0 : -1.0, 0.0);
			const bool bLeaves = Port.Kind == StationPort::Use::BeltOut;
			const FVector Tip = bLeaves ? At + Out * ArrowLength : At;
			const FVector Tail = bLeaves ? At : At + Out * ArrowLength;
			const FVector Back = (Tail - Tip).GetSafeNormal() * ArrowHead;
			Draw(Tail, Tip, FLinearColor::White);
			Draw(Tip, Tip + Back + FVector(ArrowHead, 0, 0), FLinearColor::White);
			Draw(Tip, Tip + Back - FVector(ArrowHead, 0, 0), FLinearColor::White);
		}
	}
}

void AArchitectActor::BuildDock()
{
	Game.UpdateUnlocks(*GetWorld());
	PlanDock();
	const AFGCharacterPlayer* Character = GetCharacter();
	if (Character == nullptr || !RoadCheck.Problem.IsEmpty() || !ShortageText.IsEmpty())
	{
		return;
	}
	const FRoadCheck Done = RoadCheck;
	const FBuildOutcome Outcome = Build(*GetWorld(), Game, Done.Chosen, Done.Site, Done.Pillars);
	StopPreview();
	if (!Outcome.bSucceeded)
	{
		UndoBuild(Outcome);
		return;
	}
	Game.Consume(*Character, Done.Cost);
	Notify(NoticeKind::Success, TEXT("기차역을 지었습니다"), FString::Printf(TEXT("화물 플랫폼 %d칸. 역과 플랫폼에 전력을 잇고, 플랫폼마다 싣기와 내리기를 골라 주세요."), Dock.Cars));
}

FHudState AArchitectActor::DockHudState() const
{
	FHudState State;
	State.bPlacing = true;
	State.bRoad = true;
	State.bDock = true;
	State.Title = FText::FromString(ArchitectDock::NameOf(Dock));
	if (!bAiming || !RoadCheck.bPlanned)
	{
		return State;
	}
	State.Snap = FText::FromString(RoadCheck.bSnapped ? TEXT("기존 선로에 이음") : TEXT(""));
	State.Placing = !RoadCheck.Problem.IsEmpty() ? EPlacing::Blocked : !ShortageText.IsEmpty() ? EPlacing::Short : EPlacing::Ready;
	State.Reason = FText::FromString(State.Placing == EPlacing::Blocked ? RoadCheck.Problem : ShortageText);
	State.Advice = FText::FromString(State.Placing == EPlacing::Blocked ? FString() : RoadCheck.Advice);
	return State;
}

void AArchitectActor::FillDockMenu(FMenuState& State) const
{
	const auto Made = MakeStation(Dock, false, Game.Catalog);
	if (const Locked* Missing = std::get_if<Locked>(&Made))
	{
		State.RoadBlocked = FText::FromString(FString::Printf(TEXT("%s 부품을 해제해야 합니다."), *Game.NameOf(*Missing).ToString()));
		return;
	}
	FillWayMaterials(State, TotalCost(std::get<Plan>(Made), Game.Catalog, 0));
}
