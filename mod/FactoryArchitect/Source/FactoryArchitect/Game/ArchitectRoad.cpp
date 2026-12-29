#include "../Core/RailSignal.h"
#include "../Core/RoadDeck.h"
#include "../Core/WayDesign.h"
#include "../Ui/ArchitectHud.h"
#include "../Ui/ArchitectMenu.h"
#include "ArchitectActor.h"
#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"

#include <algorithm>

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace ArchitectRoad
{
constexpr double Tile = TileMeters * 100.0;
// 두 지점을 걸어서 옮겨 다니며 고르므로 멀리까지 본다.
constexpr double Reach = 20000.0;
constexpr double SearchUp = 1500.0;
constexpr double SearchDown = 6000.0;
constexpr double Headroom = 400.0;
constexpr double RailHeadroom = 700.0;
constexpr double RailReach = 1000.0;
constexpr double ForkReach = 500.0;
constexpr double Inset = 30.0;
constexpr double FloorRange = 4000.0;
constexpr double RefreshSeconds = 0.5;
// 조준하는 동안 한 프레임에 광맥의 배선을 찾는 시간.
constexpr double MineSeconds = 0.004;
constexpr double TallestPost = 20.0;
// 받침의 팔과 가로보, 그 아래로 기차가 지나는 높이.
constexpr double SupportRoom = 11.0;
constexpr double ForkHalf = 3.9;
constexpr double LowStep = 1.0;

// 고른 디자인이 빠졌으면 이유를, 아니면 빈 글을 낸다.
FString WhyBare(const FGameParts& Game, const Plan& Chosen, std::size_t Design)
{
	if (Chosen.DesignLocked)
	{
		const FString Name = Game.LockedText(std::vector<std::size_t>{*Chosen.DesignLocked});
		return FString::Printf(TEXT("%s 해제하지 않아 %s 없이 짓습니다."), Name.IsEmpty() ? TEXT("디자인에 드는 부품을") : *FString::Printf(TEXT("%s 부품을"), *Name), WayDesigns()[Design].Name);
	}
	return Chosen.DesignTooShort ? FString::Printf(TEXT("곧은 구간이 %.0f m 보다 짧아 %s 없이 짓습니다."), WayDesigns()[Design].MinTiles * TileMeters, WayDesigns()[Design].Name) : FString();
}

FString WhyUnsignalled(const FGameParts& Game, const Plan& Chosen, std::size_t Design)
{
	if (Chosen.SignalLocked)
	{
		const FString Name = Game.LockedText(std::vector<std::size_t>{SlotOf(0, *Chosen.SignalLocked)});
		return FString::Printf(TEXT("%s 해제하지 않아 신호 없이 짓습니다."), Name.IsEmpty() ? TEXT("신호를") : *FString::Printf(TEXT("%s 부품을"), *Name));
	}
	if (Chosen.SignalTooShort)
	{
		return TEXT("가지가 짧아 신호 없이 짓습니다. 끝점을 더 멀리 고르면 세울 수 있습니다.");
	}
	return Chosen.SignalBlocked ? FString::Printf(TEXT("%s의 구조물에 막혀 신호 없이 짓습니다."), WayDesigns()[Design].Name) : FString();
}

// 차선이나 돋움을 고른 길에서 빠진 것을 알린다.
FString WhyPlainDeck(const FGameParts& Game, const Plan& Chosen, const RoadLayout& Layout, bool bDeck, bool bRail)
{
	FString Why;
	if (Chosen.DeckLocked)
	{
		const FString Name = Game.LockedText(std::vector<std::size_t>{SlotOf(0, *Chosen.DeckLocked)});
		Why = FString::Printf(TEXT("%s 해제하지 않아 %s 없이 짓습니다."), Name.IsEmpty() ? TEXT("드는 부품을") : *FString::Printf(TEXT("%s 부품을"), *Name), *Chosen.DeckLocked == Part::Girder ? TEXT("거더") : bRail ? TEXT("노반과 턱") : TEXT("차선"));
	}
	if (bDeck && HasBend(Layout) && !Layout.Round)
	{
		Why += FString(Why.IsEmpty() ? TEXT("") : TEXT(" ")) + (bRail ? TEXT("자리가 좁아 바닥을 직각으로 깝니다. 굽이의 앞뒤로 16 m 이상 곧게 두면 바닥도 둥글게 굽습니다.") : TEXT("자리가 좁아 직각으로 꺾습니다. 굽이의 앞뒤로 16 m 이상 곧게 두면 둥글게 굽습니다."));
	}
	return Why;
}

// 신호 가운데 기차가 지날 높이보다 위로 솟은 자리. 이은 자리에서는 기존 길의 처마가 나와 있으므로 그 앞만 본다.
FBox AboveTrain(const SignalPost& Post)
{
	constexpr double HalfDepth = 120.0;
	constexpr double Eaves = 50.0;
	const double Behind = Post.At.X < 1.0 ? Eaves : -HalfDepth;
	const FVector At(Post.At.X, Post.At.Y, Post.At.Z);
	const FVector Aside = (FVector(Post.Foot.X, Post.Foot.Y, Post.Foot.Z) - At).GetSafeNormal2D();
	const FVector Onward = FVector(Aside.Y, -Aside.X, 0.0) * (Post.Ahead ? 1.0 : -1.0);
	FBox Box(ForceInit);
	Box += At * 100.0 + Aside * 90.0 + Onward * Behind + FVector(0.0, 0.0, RailHeadroom);
	Box += At * 100.0 + Aside * 500.0 + Onward * HalfDepth + FVector(0.0, 0.0, SignalMeters * 100.0);
	return Box;
}

void AddLine(FString& To, const FString& Line)
{
	To += Line.IsEmpty() ? FString() : (To.IsEmpty() ? TEXT("") : TEXT(" ")) + Line;
}
}

bool AArchitectActor::OnRail() const { return Page == EMenuPage::Rail; }

bool AArchitectActor::OnDock() const { return Page == EMenuPage::Dock; }

bool AArchitectActor::OnYard() const { return OnDock() && Dock.Trucks; }

bool AArchitectActor::OnLoop() const { return OnRail() && Rail.Loop; }

bool AArchitectActor::InOneClick() const { return OnDock() || OnLoop(); }

RoadRequest AArchitectActor::BedRequest() const { return OnRail() ? BedOf(Rail) : Road; }

void AArchitectActor::StartRoad()
{
	CloseMenu();
	BaseYaw = FMath::GridSnap(GetController()->GetControlRotation().Yaw, 90.0);
	RoadStart.Reset();
	RoadJoin.Reset();
	RoadFork.Reset();
	RoadCheck = FRoadCheck();
	MineCheck = FMineCheck();
	PipeCheck = FPipeCheck();
	WireCheck = FWireCheck();
	MineSearch = FMineSearch();
	PipeSearch = FPipeSearch();
	bRoadOtherWay = false;
	bAiming = false;
	NextShortageCheck = 0.0;
	Mode = EMode::Road;
}

void AArchitectActor::UpdateRoad()
{
	if (GetCharacter() == nullptr)
	{
		StopPreview();
		return;
	}
	FVector Eye;
	FRotator Look;
	GetController()->GetPlayerViewPoint(Eye, Look);
	FVector Aim;
	ESurface Surface = ESurface::Ground;
	bAiming = TraceSurface(Eye, Eye + Look.Vector() * ArchitectRoad::Reach, Aim, Surface);
	const double Now = GetWorld()->GetRealTimeSeconds();
	const bool bDue = Now >= NextShortageCheck;
	if (bDue)
	{
		NextShortageCheck = Now + ArchitectRoad::RefreshSeconds;
		Game.UpdateUnlocks(*GetWorld());
	}
	if (bAiming && (bDue || !RoadCheck.bPlanned || MineSearch.Next > 0 || PipeSearch.Next > 0 || FVector::Dist2D(Aim, RoadAim) > 50.0))
	{
		RoadAim = Aim;
		OnMine() ? PlanMine(ArchitectRoad::MineSeconds) : OnYard() ? PlanYard() : OnDock() ? PlanDock() : OnLoop() ? PlanLoop() : PlanRoad();
	}
	DrawRoad();
}

void AArchitectActor::PlanRoad()
{
	RoadCheck = FRoadCheck();
	RoadCheck.bPlanned = true;
	const RoadRequest Bed = BedRequest();
	const std::int32_t Width = Bed.WidthTiles;
	const SiteSize Mouth{TileMeters, Width * TileMeters};
	if (OnRail() && !RoadStart)
	{
		RoadCheck.RailEnd = OpenRailEnd(*GetWorld(), RoadAim, ArchitectRoad::RailReach, Rail.Double);
		RoadCheck.Fork = RoadCheck.RailEnd ? TOptional<FRailFork>() : RailForkAt(*GetWorld(), RoadAim, ArchitectRoad::ForkReach, GetController()->GetControlRotation().Yaw, Rail.Double);
		if (RoadCheck.Fork && !RoadCheck.Fork->Problem.IsEmpty())
		{
			RoadCheck.Problem = RoadCheck.Fork->Problem;
			return;
		}
	}
	const bool bFork = RoadCheck.Fork || RoadFork;
	const TOptional<FTransform> Join = RoadJoin ? RoadJoin : RoadCheck.Fork ? TOptional<FTransform>(RoadCheck.Fork->At) : RoadCheck.RailEnd;
	const FVector From = Join ? Join->GetLocation() : RoadStart.Get(RoadAim);
	const std::vector<FloorTile> StartFloors = NearbyFloors(*GetWorld(), From, ArchitectRoad::FloorRange);
	const std::vector<FloorTile> EndFloors = RoadStart && !OnRail() ? NearbyFloors(*GetWorld(), RoadAim, ArchitectRoad::FloorRange) : std::vector<FloorTile>();
	const std::optional<FloorTile> StartFloor = Join || OnRail() ? std::optional<FloorTile>() : FloorUnder(StartFloors, From.X / 100.0, From.Y / 100.0, From.Z / 100.0);
	const std::optional<FloorTile> EndFloor = FloorUnder(EndFloors, RoadAim.X / 100.0, RoadAim.Y / 100.0, RoadAim.Z / 100.0);
	// 기존 도로에 이으려면 그 도로의 칸과 방향을 따라야 한다.
	const double Basis = StartFloor ? StartFloor->Yaw : EndFloor ? EndFloor->Yaw : BaseYaw;
	const double Facing = Basis + FMath::GridSnap(FRotator::NormalizeAxis(BaseYaw - Basis), 90.0);

	SitePose Pose = PoseFromFront(From.X / 100.0, From.Y / 100.0, Join ? Join->Rotator().Yaw : Facing, Mouth);
	const auto PlaceAt = [&] {
		const FVector Center = FTransform(FRotator(0.0, Pose.Yaw, 0.0), FVector(Pose.X, Pose.Y, 0.0) * 100.0).TransformPosition(FVector(0.0, Width * ArchitectRoad::Tile / 2.0, 0.0));
		return FTransform(FRotator(0.0, Pose.Yaw, 0.0), FVector(Center.X, Center.Y, 0.0));
	};
	if (RoadStart && !Join)
	{
		const FVector Toward = PlaceAt().InverseTransformPosition(FVector(RoadAim.X, RoadAim.Y, 0.0)) / 100.0;
		Pose = PoseFromFront(From.X / 100.0, From.Y / 100.0, Facing + 90.0 * RoadTurns(Toward.X, Toward.Y, Width, bRoadOtherWay), Mouth);
	}
	const auto EdgeFrom = [&](double Yaw) {
		SitePose Edge = AlignToFloor(PoseFromFront(From.X / 100.0, From.Y / 100.0, Yaw, Mouth), Mouth, *StartFloor);
		const std::optional<std::int32_t> Tiles = TilesToEdge(LocalFloors(Edge, StartFloors), Width, StartFloor->Top);
		return std::pair(Tiles, MoveAhead(Edge, Tiles.value_or(0) * TileMeters));
	};
	TOptional<double> Fixed;
	if (Join)
	{
		Fixed = Join->GetLocation().Z;
	}
	else if (StartFloor)
	{
		auto Best = EdgeFrom(Pose.Yaw);
		for (int32 Turn = 1; Turn < 4 && !RoadStart; ++Turn)
		{
			const auto Other = EdgeFrom(Pose.Yaw + 90.0 * Turn);
			Best = Other.first && (!Best.first || *Other.first < *Best.first) ? Other : Best;
		}
		Pose = Best.second;
		Fixed = StartFloor->Top * 100.0;
	}
	else if (const std::optional<FloorSnap> Snapped = SnapToFloors(Pose, From.Z / 100.0, Mouth, StartFloors))
	{
		Pose = Snapped->Pose;
		Fixed = Snapped->Top * 100.0;
	}
	else if (EndFloor)
	{
		Pose = AlignToFloor(Pose, Mouth, *EndFloor);
	}
	else if (FSlateApplication::Get().GetModifierKeys().IsControlDown())
	{
		Pose = SnapToGrid(Pose);
	}
	RoadCheck.bSnapped = Fixed.IsSet();

	RoadLayout& Layout = RoadCheck.Layout;
	Layout.WidthTiles = Width;
	const FVector Toward = PlaceAt().InverseTransformPosition(FVector(RoadAim.X, RoadAim.Y, 0.0)) / 100.0;
	const double Ahead = RoadStart ? FMath::Max(0.0, Toward.X) : TileMeters;
	const double Aside = RoadStart ? Toward.Y : 0.0;
	Layout.Slices = RoadFork ? BranchSlices(Aside, Width) : OnRail() ? RailSlices(Ahead, Aside, Width) : RoadSlices(Ahead, Aside, Width);
	if (Layout.Slices.empty())
	{
		RoadCheck.Problem = FString::Printf(TEXT("선로에서 옆으로 %.0f m 이상 떨어진 끝점을 골라 주세요."), (Width + 1) * TileMeters / 2.0);
		return;
	}
	Layout.Levels.assign(Layout.Slices.size() + 1, 0);
	RoadCheck.Site = FTransform(FRotator(0.0, Pose.Yaw, 0.0), FVector(Pose.X * 100.0, Pose.Y * 100.0, Fixed.Get(From.Z)));
	const std::vector<LocalFloor> Onto = LocalFloors(Pose, EndFloors);
	const bool bJoins = EndFloor && StopAtFloor(Layout, Onto, EndFloor->Top) && EndsAtFloor(Layout, Onto, EndFloor->Top);
	if (EndFloor && LocalFloors(Pose, {*EndFloor}).empty())
	{
		RoadCheck.Problem = TEXT("시작한 자리와 칸이 어긋나 이 도로에 이을 수 없습니다. 땅에서 시작해 주세요.");
		return;
	}
	if (TrimRoad(Layout))
	{
		RoadCheck.Problem = FString::Printf(TEXT("한 번에 %.0f m 까지 지을 수 있습니다. 가까운 곳까지 짓고 이어 주세요."), MaxRoadSlices * TileMeters);
		return;
	}

	const bool bDeck = OnRail() ? Rail.Raised && !bFork : Bed.Lanes;
	if (bDeck)
	{
		RoundCorner(Layout);
	}
	const std::optional<DeckArc> Arc = ArcOf(Layout);
	const std::vector<LocalFloor> OldBed = bFork ? LocalFloors(Pose, StartFloors) : std::vector<LocalFloor>();
	const std::size_t Laid = bFork ? LaidSlices(Layout, OldBed, Fixed.Get(0.0) / 100.0) : 0;
	bool bOnBuilding = false;
	double Near = From.Z;
	TArray<double> Highest;
	TArray<double> Decks;
	const auto GroundUnder = [&](const RoadSlice& Slice, std::int32_t Tiles) -> TOptional<double> {
		const bool bAlong = Slice.Travel == Direction::Back;
		const FVector Half((bAlong ? 0.5 : Tiles / 2.0) * ArchitectRoad::Tile - ArchitectRoad::Inset, (bAlong ? Tiles / 2.0 : 0.5) * ArchitectRoad::Tile - ArchitectRoad::Inset, 0.0);
		const int32 StepsX = bAlong ? 2 : Tiles * 2;
		const int32 StepsY = bAlong ? Tiles * 2 : 2;
		double Top = -MAX_dbl;
		for (int32 X = 0; X <= StepsX; ++X)
		{
			for (int32 Y = 0; Y <= StepsY; ++Y)
			{
				FVector Point = RoadCheck.Site.TransformPosition(FVector(Slice.X * 100.0 + Half.X * (2.0 * X / StepsX - 1.0), Slice.Y * 100.0 + Half.Y * (2.0 * Y / StepsY - 1.0), 0.0));
				Point.Z = Near;
				FVector Hit;
				ESurface Surface = ESurface::Ground;
				if (!TraceSurface(Point + FVector(0, 0, ArchitectRoad::SearchUp), Point - FVector(0, 0, ArchitectRoad::SearchDown), Hit, Surface, true))
				{
					return {};
				}
				Top = FMath::Max(Top, Hit.Z);
			}
		}
		return Top;
	};
	for (std::size_t Index = 0; Index < Layout.Slices.size(); ++Index)
	{
		const std::optional<RoadSlice> Inner = Arc && Index == Arc->First ? InnerCorner(Layout) : std::nullopt;
		const TOptional<double> Under = GroundUnder(Layout.Slices[Index], Width);
		const TOptional<double> Beside = Inner ? GroundUnder(*Inner, 1) : Under;
		if (!Under || !Beside)
		{
			RoadCheck.Problem = FString::Printf(TEXT("시작점에서 %.0f m 떨어진 곳의 땅을 찾을 수 없습니다."), Highest.Num() * TileMeters);
			return;
		}
		const double Top = FMath::Max(*Under, *Beside);
		Highest.Add(Top);
		Near = Top;
		const bool bLast = Index + 1 == Layout.Slices.size();
		// 기존 바닥에 이은 칸의 높이는 이미 정해져 있다.
		const bool bHeld = (Index == 0 && Fixed.IsSet()) || (bLast && bJoins) || Index < Laid;
		const double Clear = OnRail() ? ArchitectRoad::RailHeadroom : ArchitectRoad::Headroom;
		double Wanted = Top;
		const auto RiseOver = [&](const std::optional<Obstacle>& Below) {
			const std::optional<double> Deck = Below ? DeckOver({Below->Ground / 100.0, Below->Top / 100.0, Below->Rail}, bDeck ? GirderMeters : 0.0) : std::optional<double>();
			bOnBuilding |= Below && (Index == 0 || bLast || !Deck);
			Wanted = Deck ? FMath::Max(Wanted, *Deck * 100.0) : Wanted;
		};
		if (!bHeld)
		{
			RiseOver(ObstacleOn(*GetWorld(), RoadCheck.Site, Layout, Index, Top, Clear));
		}
		if (Inner)
		{
			RiseOver(ObstacleOn(*GetWorld(), RoadCheck.Site, {1, {*Inner}, {}}, 0, Top, Clear));
		}
		Decks.Add(Wanted);
	}
	double Base = Fixed.Get(Highest[0] + RoadClearance * 100.0);
	std::optional<std::int32_t> End;
	if (bJoins)
	{
		// 높이는 1 m 단위로만 바뀌므로 시작하는 높이에서 나머지를 맞춘다.
		const double Goal = EndFloor->Top * 100.0;
		Base = Fixed.IsSet() ? Base : Goal - FMath::FloorToDouble((Goal - Base) / 100.0) * 100.0;
		End = FMath::RoundToInt32((Goal - Base) / 100.0);
		if (const double Off = (Goal - Base) / 100.0 - *End; FMath::Abs(Off) > JoinTolerance)
		{
			RoadCheck.Problem = FString::Printf(TEXT("시작한 자리와 높이가 %.1f m 어긋나 이 도로에 이을 수 없습니다. 땅에서 시작해 주세요."), FMath::Abs(Off));
			return;
		}
	}
	RoadCheck.Site.SetLocation(FVector(Pose.X * 100.0, Pose.Y * 100.0, Base));
	std::vector<double> Ground;
	for (const double Top : Decks)
	{
		Ground.push_back((Top - Base) / 100.0);
	}
	if (OnRail() && Join)
	{
		Ground = GroundFromRail(Layout.Slices, Ground);
	}
	else
	{
		std::for_each(Ground.begin(), Ground.end(), [](double& Top) { Top += RoadClearance; });
	}
	Layout.Levels = RoadLevels(Layout.Slices, Ground, Bed.Steep ? 2 : 1, Fixed.IsSet(), End);
	if (bDeck)
	{
		constexpr double GirderRoom = 2.0;
		for (std::size_t Index = 0; Index < Layout.Slices.size(); ++Index)
		{
			Layout.Raised.push_back(FMath::Min(Layout.Levels[Index], Layout.Levels[Index + 1]) - (Highest[static_cast<int32>(Index)] - Base) / 100.0 > GirderRoom);
		}
	}

	const std::size_t Design = bFork ? 0 : Bed.Design;
	const std::int32_t SignalTiles = (bFork && !RoadFork) || !OnRail() || !Rail.Double ? 0 : Rail.SignalTiles;
	const TOptional<double> Since = Join && !bFork && SignalTiles > 0 ? SinceSignal(*GetWorld(), *Join, SignalTiles * TileMeters) : TOptional<double>();
	auto Made = OnRail() ? MakeRail(Layout, {Rail.Double, Rail.Asphalt, Design, SignalTiles, false, bDeck}, Game.Catalog, Since ? std::optional<double>(*Since) : std::nullopt, RoadFork.IsSet()) : MakeRoad(Layout, Road, Game.Catalog);
	const FString Unsignalled = RoadFork && std::holds_alternative<Plan>(Made) ? WhyUnsignalledFork(*GetWorld(), RoadCheck.Site, std::get<Plan>(Made).Signals) : FString();
	if (!Unsignalled.IsEmpty())
	{
		Made = MakeRail(Layout, {Rail.Double, Rail.Asphalt, Design, 0}, Game.Catalog);
	}
	if (const Locked* Missing = std::get_if<Locked>(&Made))
	{
		RoadCheck.Problem = FString::Printf(TEXT("먼저 해제해야 합니다: %s"), *Game.LockedText(*Missing));
		return;
	}
	RoadCheck.Chosen = bFork ? WithoutLaid(std::get<Plan>(Made), OldBed, Base / 100.0) : std::get<Plan>(Made);
	if (Fixed && Layout.Levels.front() != 0)
	{
		RoadCheck.Problem = OnRail() ? TEXT("시작한 자리에서 바로 오르기에는 땅이 가파릅니다. 시작점을 옮겨 주세요.") : TEXT("시작한 토대에서 바로 오르기에는 땅이 가파릅니다. 시작점을 옮기거나 가파른 경사를 골라 주세요.");
	}
	if (End && Layout.Levels.back() != *End)
	{
		RoadCheck.Problem = TEXT("이을 도로의 높이까지 내려갈 수 없습니다. 더 멀리서 시작하거나 가파른 경사를 골라 주세요.");
	}
	const double Headroom = OnRail() ? ArchitectRoad::RailHeadroom : ArchitectRoad::Headroom;
	const bool bBare = Design == 0 || RoadCheck.Chosen.DesignLocked || RoadCheck.Chosen.DesignTooShort;
	if (!bFork)
	{
		bOnBuilding = bOnBuilding || RoadOverlaps(*GetWorld(), RoadCheck.Site, Layout, Headroom, bBare ? 0.0 : WayDesigns()[Design].Height * 100.0);
	}
	else if (RoadFork)
	{
		bOnBuilding = bOnBuilding || IsBranchBlocked(*GetWorld(), RoadCheck.Site, Layout, RoadCheck.Chosen.Tracks, OldBed, Laid, Headroom);
	}
	if (bOnBuilding)
	{
		RoadCheck.Problem = TEXT("다른 건물과 겹칩니다.");
	}
	else if (RoadCheck.Problem.IsEmpty() && std::any_of(RoadCheck.Chosen.Signals.begin(), RoadCheck.Chosen.Signals.end(), [&](const SignalPost& Post) { return !Post.OnMain && OverlapsBuilding(*GetWorld(), RoadCheck.Site, ArchitectRoad::AboveTrain(Post)); }))
	{
		RoadCheck.Problem = TEXT("신호가 설 자리를 위의 건물이 막습니다. 끝점을 옮기거나 신호 없이 지어 주세요.");
	}

	std::vector<LocalFloor> Around = LocalFloors(Pose, StartFloors);
	Around.insert(Around.end(), Onto.begin(), Onto.end());
	const std::vector<RoadMouth> Mouths = OnRail() ? std::vector<RoadMouth>() : MouthsOf(Layout, Around, Base / 100.0);
	for (const RoadMouth& One : Mouths)
	{
		RoadCheck.Cleared.Append(BarriersIn(*GetWorld(), Game, RoadCheck.Site, One, Width));
		if (RoadCheck.Problem.IsEmpty() && IsMouthBlocked(*GetWorld(), RoadCheck.Site, One, Width))
		{
			RoadCheck.Problem = TEXT("이을 도로의 구조물이나 가로등이 입구를 막고 있습니다. 옆으로 옮겨 주세요.");
		}
	}

	PlaceSupports(RoadSupports(RoadCheck.Layout), true);
	for (const auto& [Level, Below, Name] : {std::tuple(Layout.Levels.front(), Ground.front(), TEXT("시작")), std::tuple(Layout.Levels.back(), Ground.back(), TEXT("끝"))})
	{
		if (!OnRail() && RoadStart && Level - Below > ArchitectRoad::LowStep && !(Fixed && Level == 0) && !(End && Level == *End))
		{
			RoadCheck.Advice += FString::Printf(TEXT("%s%s 부분이 땅보다 %.0f m 높습니다."), RoadCheck.Advice.IsEmpty() ? TEXT("") : TEXT(" "), Name, Level - Below);
		}
	}
	if (const FString Why = RoadFork && (Bed.Design != 0 || Rail.Raised) ? FString(TEXT("갈라지는 구간은 기본 모양으로 짓습니다.")) : ArchitectRoad::WhyBare(Game, RoadCheck.Chosen, Design); RoadStart && !Why.IsEmpty())
	{
		ArchitectRoad::AddLine(RoadCheck.Advice, Why);
	}
	if (RoadStart)
	{
		ArchitectRoad::AddLine(RoadCheck.Advice, ArchitectRoad::WhyPlainDeck(Game, RoadCheck.Chosen, Layout, bDeck, OnRail()));
		ArchitectRoad::AddLine(RoadCheck.Advice, !Unsignalled.IsEmpty() ? Unsignalled : ArchitectRoad::WhyUnsignalled(Game, RoadCheck.Chosen, Design));
	}
	RoadCheck.Cost = TotalCost(RoadCheck.Chosen, Game.Catalog, RoadCheck.Pillars.Num());
	if (!RoadCheck.Cleared.IsEmpty())
	{
		RoadCheck.Advice += FString::Printf(TEXT("%s기존 도로의 난간 %d개를 치웁니다."), RoadCheck.Advice.IsEmpty() ? TEXT("") : TEXT(" "), RoadCheck.Cleared.Num());
		RoadCheck.Cost = WithRefund(RoadCheck.Cost, Game.Catalog.Cost[SlotOf(0, Part::Barrier)], RoadCheck.Cleared.Num());
	}
	CheckShortage();
}

void AArchitectActor::PlaceSupports(const std::vector<RoadSupport>& Supports, bool bShaped)
{
	const bool bHasPillar = Game.Catalog.Unlocked[SlotOf(0, Part::Pillar)];
	const std::optional<Part> Beam = bShaped ? SupportBeam(Game.Catalog) : std::nullopt;
	const auto DropAt = [&](const RoadPost& Post) -> std::optional<double> {
		const FVector Top(Post.X * 100.0, Post.Y * 100.0, Post.Top * 100.0);
		const FVector Start = RoadCheck.Site.TransformPosition(Top);
		FVector Hit;
		ESurface Surface = ESurface::Ground;
		if (!bHasPillar || !TraceSurface(Start, Start - FVector(0, 0, ArchitectRoad::TallestPost * 100.0), Hit, Surface) || Surface != ESurface::Ground)
		{
			return {};
		}
		const double Drop = (Start.Z - Hit.Z) / 100.0;
		const int32 Levels = PillarLevels(Drop);
		const FVector Half(PillarMeters * 50.0, PillarMeters * 50.0, 0.0);
		if (OverlapsBuilding(*GetWorld(), RoadCheck.Site, FBox(Top - Half - FVector(0, 0, Levels * PillarMeters * 100.0), Top + Half)))
		{
			return {};
		}
		return Drop;
	};
	for (const RoadSupport& Support : Supports)
	{
		std::vector<std::optional<double>> Drops;
		FVector Middle = FVector::ZeroVector;
		for (const RoadPost& Post : Support.Posts)
		{
			Drops.push_back(DropAt(Post));
			Middle += FVector(Post.X, Post.Y, Post.Top) * 100.0 / static_cast<double>(Support.Posts.size());
		}
		const double Across = Support.Reach > 0.0 ? Support.Reach : ArchitectRoad::ForkHalf;
		const bool bAlongX = Support.Travel == Direction::Back || Support.Travel == Direction::Front;
		const FVector Half = FVector(bAlongX ? PillarMeters / 2.0 : Across, bAlongX ? Across : PillarMeters / 2.0, 0.0) * 100.0;
		const FTransform Here = FTransform(FRotator(0.0, Support.Turn, 0.0), Middle) * RoadCheck.Site;
		const bool bOpen = Beam && !OverlapsBuilding(*GetWorld(), Here, FBox(-Half - FVector(0, 0, ArchitectRoad::SupportRoom * 100.0), Half));
		const SupportFrame Frame = RaiseSupport(Support, Drops, bOpen ? Beam : std::nullopt);
		for (const Vector& At : Frame.Pillars)
		{
			RoadCheck.Pillars.Add(FVector(At.X, At.Y, At.Z) * 100.0);
		}
		RoadCheck.Chosen.Beams.insert(RoadCheck.Chosen.Beams.end(), Frame.Beams.begin(), Frame.Beams.end());
	}
}

void AArchitectActor::CheckShortage()
{
	ShortageText.Empty();
	for (const ItemAmount& Item : Shortage(RoadCheck.Cost, Owned()))
	{
		ShortageText += FString::Printf(TEXT("%s%s %s개"), ShortageText.IsEmpty() ? TEXT("") : TEXT(", "), *UFGItemDescriptor::GetItemName(Game.Items[static_cast<int32>(Item.Item)]).ToString(), *Grouped(Item.Amount));
	}
}

void AArchitectActor::DrawRoad()
{
	Lines->Flush();
	if (!bAiming && !RoadStart)
	{
		return;
	}
	if (OnMine())
	{
		DrawMine();
		return;
	}
	constexpr float Life = 0.5f;
	constexpr float Thick = 12.0f;
	const bool bGood = RoadCheck.Problem.IsEmpty() && ((!RoadStart && !InOneClick()) || ShortageText.IsEmpty());
	const FLinearColor Ink = bGood ? FLinearColor(0.1f, 0.6f, 1.0f) : FLinearColor(1.0f, 0.05f, 0.05f);
	const auto Draw = [&](const FVector& From, const FVector& To, const FLinearColor& Tint, float Width) {
		Lines->DrawLine(RoadCheck.Site.TransformPosition(From), RoadCheck.Site.TransformPosition(To), Tint, SDPG_World, Width, Life);
	};
	const RoadLayout& Layout = RoadCheck.Layout;
	const double Side = Layout.WidthTiles * ArchitectRoad::Tile / 2.0;
	const std::optional<DeckArc> Arc = ArcOf(Layout);
	for (std::size_t Index = 0; Index < Layout.Slices.size(); ++Index)
	{
		if (Arc && Index >= Arc->First && Index < Arc->End)
		{
			continue;
		}
		const RoadSlice& Slice = Layout.Slices[Index];
		const FVector Ahead = Slice.Travel == Direction::Back ? FVector(1, 0, 0) : FVector(0, Slice.Travel == Direction::Right ? 1 : -1, 0);
		const FVector Across(-Ahead.Y, Ahead.X, 0.0);
		const FVector Center(Slice.X * 100.0, Slice.Y * 100.0, 0.0);
		const FVector Back = Center - Ahead * ArchitectRoad::Tile / 2.0 + FVector(0, 0, Layout.Levels[Index] * 100.0);
		const FVector Front = Center + Ahead * ArchitectRoad::Tile / 2.0 + FVector(0, 0, Layout.Levels[Index + 1] * 100.0);
		Draw(Back - Across * Side, Front - Across * Side, Ink, Thick);
		Draw(Back + Across * Side, Front + Across * Side, Ink, Thick);
		Draw(Back - Across * Side, Back + Across * Side, Index == 0 && bGood && !OnYard() ? FLinearColor::White : Ink, Index == 0 ? Thick : Thick / 3);
		if (Index + 1 == Layout.Slices.size())
		{
			Draw(Front - Across * Side, Front + Across * Side, (RoadStart || (OnDock() && !OnYard())) && bGood ? FLinearColor::Green : Ink, Thick);
		}
	}
	const auto Local = [](const Vector& At) { return FVector(At.X, At.Y, At.Z) * 100.0; };
	for (std::int32_t Piece = 0; Arc && Piece < Arc->Pieces; ++Piece)
	{
		const double Step = 90.0 / Arc->Pieces;
		for (const double Across : {-Side / 100.0, Side / 100.0})
		{
			Draw(Local(Arc->At(Piece * Step, Across)), Local(Arc->At((Piece + 1) * Step, Across)), Ink, Thick);
		}
		Draw(Local(Arc->At(Piece * Step, -Side / 100.0)), Local(Arc->At(Piece * Step, Side / 100.0)), Ink, Thick / 3);
	}
	const FVector Above(0, 0, 30.0);
	for (const RailTrack& Track : RoadCheck.Chosen.Tracks)
	{
		for (std::size_t Index = 0; Index + 1 < Track.Points.size(); ++Index)
		{
			const RailPoint& A = Track.Points[Index];
			const RailPoint& B = Track.Points[Index + 1];
			constexpr int32 Pieces = 4;
			for (int32 Piece = 0; Piece < Pieces; ++Piece)
			{
				const auto At = [&](int32 Part) { return FMath::CubicInterp(Local(A.At), Local(A.Leave), Local(B.At), Local(B.Arrive), static_cast<double>(Part) / Pieces) + Above; };
				Draw(At(Piece), At(Piece + 1), bGood ? FLinearColor::White : Ink, Thick);
			}
		}
	}
	for (const BeamLine& Beam : RoadCheck.Chosen.Beams)
	{
		const FLinearColor Tint = !bGood ? Ink : Beam.Kind == Part::WhiteLine ? FLinearColor::White : Beam.Kind == Part::YellowLine ? FLinearColor(1.0f, 0.7f, 0.0f) : Ink;
		Draw(Local(Beam.From), Local(Beam.To), Tint, Thick / 2);
	}
	for (const Placement& One : RoadCheck.Chosen.Placements)
	{
		if (One.Kind == Part::StreetLight)
		{
			Draw(Local(One.Position), Local(One.Position) + FVector(0, 0, 900.0), Ink, Thick);
		}
	}
	for (const SignalPost& Post : RoadCheck.Chosen.Signals)
	{
		Draw(Local(Post.Foot), Local(Post.Foot) + FVector(0, 0, SignalMeters * 100.0), bGood ? FLinearColor::Green : Ink, Thick);
	}
	if (OnDock())
	{
		DrawDock();
	}
	for (const FVector& Pillar : RoadCheck.Pillars)
	{
		const FVector Half(0, 0, PillarMeters * 50.0);
		Draw(Pillar - Half, Pillar + Half, Ink, Thick);
	}
}

void AArchitectActor::ClickRoad()
{
	if (!bAiming || !RoadCheck.bPlanned)
	{
		return;
	}
	if (OnMine())
	{
		ClickMine();
		return;
	}
	if (InOneClick())
	{
		BuildDock();
		return;
	}
	if (!RoadStart)
	{
		if (RoadCheck.Problem.IsEmpty())
		{
			RoadFork = RoadCheck.Fork;
			RoadJoin = RoadFork ? TOptional<FTransform>(RoadFork->At) : RoadCheck.RailEnd;
			bRoadFromRail = RoadJoin.IsSet();
			RoadStart = RoadJoin ? RoadJoin->GetLocation() : RoadAim;
			RoadCheck.bPlanned = false;
		}
		return;
	}
	Game.UpdateUnlocks(*GetWorld());
	PlanRoad();
	const AFGCharacterPlayer* Character = GetCharacter();
	if (Character == nullptr || !RoadCheck.Problem.IsEmpty() || !ShortageText.IsEmpty())
	{
		return;
	}
	const FRoadCheck Done = RoadCheck;
	FBuildOutcome Outcome = Build(*GetWorld(), Game, Done.Chosen, Done.Site, Done.Pillars, BuildingBundle);
	Outcome.bSucceeded = Outcome.bSucceeded && (!RoadFork || (JoinFork(*GetWorld(), *RoadFork, Outcome) && SignalFork(*GetWorld(), Game, Done.Site, Done.Chosen.Signals, Outcome)));
	if (!Outcome.bSucceeded)
	{
		StopPreview();
		UndoBuild(Outcome);
		return;
	}
	Remove(*GetWorld(), Done.Cleared);
	Game.Consume(*Character, Done.Cost);
	const RoadSlice& Last = Done.Layout.Slices.back();
	const FVector Ahead = Last.Travel == Direction::Back ? FVector(1, 0, 0) : FVector(0, Last.Travel == Direction::Right ? 1 : -1, 0);
	// 이어 짓기 쉽게 방금 끝낸 자리에서 다시 시작한다.
	RoadJoin = FTransform(FRotator(0.0, Done.Site.Rotator().Yaw + Ahead.Rotation().Yaw, 0.0), Done.Site.TransformPosition(FVector(Last.X * 100.0, Last.Y * 100.0, Done.Layout.Levels.back() * 100.0) + Ahead * ArchitectRoad::Tile / 2.0));
	RoadStart = RoadJoin->GetLocation();
	bRoadFromRail = false;
	const bool bForked = RoadFork.IsSet();
	RoadFork.Reset();
	RoadCheck = FRoadCheck();
	const bool bLit = std::any_of(Done.Chosen.Placements.begin(), Done.Chosen.Placements.end(), [](const Placement& One) { return One.Kind == Part::StreetLight; });
	const FString Notes = FString(bLit ? TEXT("가로등은 전력선을 하나 이어야 켜집니다. ") : TEXT("")) + (bForked ? TEXT("기차가 갈 쪽은 갈라지는 곳의 조작대로 바꿉니다. ") : TEXT("")) + (Done.Chosen.Signals.empty() ? TEXT("") : TEXT("끝의 신호는 되돌림 고리로 이을 때까지 오류로 표시됩니다. "));
	Notify(NoticeKind::Success, OnRail() ? TEXT("철도를 지었습니다") : TEXT("도로를 지었습니다"), FString::Printf(TEXT("길이 %.0f m. %s이어서 지으려면 다음 끝점을 클릭하세요."), Done.Layout.Slices.size() * TileMeters, *Notes));
}

void AArchitectActor::BackFromRoad()
{
	if (!RoadStart)
	{
		OpenMenu();
		return;
	}
	RoadStart.Reset();
	RoadJoin.Reset();
	RoadFork.Reset();
	RoadCheck = FRoadCheck();
	MineCheck = FMineCheck();
	PipeCheck = FPipeCheck();
	WireCheck = FWireCheck();
}

FHudState AArchitectActor::RoadHudState() const
{
	if (OnMine())
	{
		return MineHudState();
	}
	if (InOneClick())
	{
		return DockHudState();
	}
	FHudState State;
	State.bPlacing = true;
	State.bRoad = true;
	State.bRail = OnRail();
	State.bHasStart = RoadStart.IsSet();
	FString Name = OnRail() ? FString(Rail.Double ? TEXT("복선 철도") : TEXT("단선 철도")) : FString::Printf(TEXT("도로 폭 %.0f m"), Road.WidthTiles * TileMeters);
	if (const std::size_t Design = BedRequest().Design; Design != 0)
	{
		Name += FString::Printf(TEXT(" · %s"), WayDesigns()[Design].Name);
	}
	if (!OnRail() && Road.Lanes)
	{
		Name += TEXT(" · 차선");
	}
	if (OnRail() && Rail.Raised && !RoadFork)
	{
		Name += TEXT(" · 돋움");
	}
	State.Title = FText::FromString(RoadStart ? FString::Printf(TEXT("%s · 길이 %.0f m"), *Name, RoadCheck.Layout.Slices.size() * TileMeters) : Name);
	if (!bAiming || !RoadCheck.bPlanned)
	{
		return State;
	}
	State.Snap = FText::FromString(!RoadCheck.bSnapped ? TEXT("") : RoadCheck.Fork || RoadFork ? TEXT("기존 선로에서 갈라짐") : RoadCheck.RailEnd || (RoadJoin && bRoadFromRail) ? TEXT("기존 선로에 이음") : RoadJoin ? TEXT("앞에서 이어 짓기") : TEXT("기존 토대에 이음"));
	State.Placing = !RoadCheck.Problem.IsEmpty() ? EPlacing::Blocked : RoadStart && !ShortageText.IsEmpty() ? EPlacing::Short : EPlacing::Ready;
	State.Reason = FText::FromString(State.Placing == EPlacing::Blocked ? RoadCheck.Problem : RoadStart ? ShortageText : FString());
	State.Advice = FText::FromString(State.Placing == EPlacing::Blocked ? FString() : RoadCheck.Advice);
	return State;
}

void AArchitectActor::FillRoadMenu(FMenuState& State) const
{
	State.Page = Page;
	State.Road = Road;
	State.Rail = Rail;
	const RoadRequest Bed = BedRequest();
	const auto IsLocked = [&](Part Kind) { return !Game.Catalog.Unlocked[SlotOf(0, Kind)]; };
	State.bAsphaltLocked = IsLocked(Part::AsphaltFloor) || IsLocked(Part::AsphaltRamp) || IsLocked(Part::SteepAsphaltRamp);
	State.bBarrierLocked = IsLocked(Part::Barrier);
	State.bLanesLocked = IsLocked(Part::WhiteLine) || IsLocked(Part::YellowLine);
	State.bBedLocked = IsLocked(Part::Kerb);
	const AFGCharacterPlayer* Character = GetCharacter();
	State.bFree = Character != nullptr && Character->GetInventory() != nullptr && Character->GetInventory()->GetNoBuildCost();
	State.bRailLocked = IsLocked(Part::RailTrack);
	State.bSignalLocked = IsLocked(Part::RailSignal);
	State.Dock = Dock;
	if (OnMine())
	{
		FillMineMenu(State);
		return;
	}
	if (OnDock())
	{
		FillDockMenu(State);
		return;
	}
	if (OnLoop())
	{
		const auto Made = MakeLoop(Rail, Game.Catalog);
		if (const Locked* Missing = std::get_if<Locked>(&Made))
		{
			State.RoadBlocked = FText::FromString(FString::Printf(TEXT("먼저 해제해야 합니다: %s"), *Game.LockedText(*Missing)));
			return;
		}
		FillWayMaterials(State, TotalCost(std::get<Plan>(Made), Game.Catalog, 0));
		return;
	}
	RoadLayout Hill{Bed.WidthTiles, RoadSlices(RoadSampleSlices * TileMeters, 0.0, Bed.WidthTiles), std::vector<std::int32_t>(RoadSampleSlices + 1)};
	// 언덕에만 드는 지붕까지 해제했는지 본다.
	std::fill(Hill.Levels.begin() + 1, Hill.Levels.end(), Bed.Steep ? 2 : 1);
	for (std::size_t Design = 0; Design < WayDesigns().size(); ++Design)
	{
		Plan Tried;
		AddDesign(Tried, Hill, Design, Game.Catalog);
		State.DesignLocked.Add(Tried.DesignLocked.has_value());
	}
	std::vector<LockedKind> Needed;
	if (OnRail() && State.bRailLocked)
	{
		Needed.push_back(Part::RailTrack);
	}
	for (const Part Kind : Bed.Asphalt ? std::initializer_list<Part>{Part::AsphaltFloor, Part::AsphaltRamp, Part::SteepAsphaltRamp} : std::initializer_list<Part>{Part::Floor, Part::RoadRamp, Part::SteepRoadRamp})
	{
		if (IsLocked(Kind) && (Bed.Steep || (Kind != Part::SteepRoadRamp && Kind != Part::SteepAsphaltRamp)))
		{
			Needed.push_back(Kind);
		}
	}
	if (const std::optional<Locked> Missing = LockedAmong(Needed))
	{
		State.RoadBlocked = FText::FromString(FString::Printf(TEXT("먼저 해제해야 합니다: %s"), *Game.LockedText(*Missing)));
		return;
	}
	const FactoryArchitect::RoadLayout Sample{Bed.WidthTiles, RoadSlices(RoadSampleSlices * TileMeters, 0.0, Bed.WidthTiles), std::vector<std::int32_t>(RoadSampleSlices + 1)};
	const auto Made = OnRail() ? MakeRail(Sample, Rail, Game.Catalog, Rail.SignalTiles * TileMeters) : MakeRoad(Sample, Road, Game.Catalog);
	FString Note = ArchitectRoad::WhyBare(Game, std::get<Plan>(Made), Bed.Design);
	ArchitectRoad::AddLine(Note, ArchitectRoad::WhyUnsignalled(Game, std::get<Plan>(Made), Bed.Design));
	ArchitectRoad::AddLine(Note, ArchitectRoad::WhyPlainDeck(Game, std::get<Plan>(Made), Sample, OnRail() ? Rail.Raised : Road.Lanes, OnRail()));
	State.DesignNote = FText::FromString(Note);
	FillWayMaterials(State, TotalCost(std::get<Plan>(Made), Game.Catalog, 0));
}

void AArchitectActor::FillWayMaterials(FMenuState& State, const std::vector<ItemAmount>& Costs) const
{
	const AFGCharacterPlayer* Character = GetCharacter();
	const std::vector<ItemAmount> Have = Character != nullptr ? Game.Owned(*Character) : std::vector<ItemAmount>();
	for (const ItemAmount& Cost : Costs)
	{
		const auto Found = std::find_if(Have.begin(), Have.end(), [&](const ItemAmount& One) { return One.Item == Cost.Item; });
		State.RoadMaterials.Add({UFGItemDescriptor::GetItemName(Game.Items[static_cast<int32>(Cost.Item)]), IconOf(Cost.Item), Cost.Amount, Found == Have.end() ? 0 : Found->Amount});
	}
}
