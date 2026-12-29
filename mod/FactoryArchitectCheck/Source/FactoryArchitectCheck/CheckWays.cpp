#include "Algo/AllOf.h"
#include "Algo/Count.h"
#include "Buildables/FGBuildableRailroadSignal.h"
#include "Buildables/FGBuildableRailroadSwitchControl.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "CheckActor.h"
#include "Core/RoadDeck.h"
#include "Core/WayDesign.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGBuildableSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGCrate.h"
#include "FGInventoryComponent.h"
#include "FGRailroadTrackConnectionComponent.h"
#include "FGRecipeManager.h"
#include "FGTextRenderer.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "Play/PlayActor.h"
#include "PlayInput.h"
#include "Ui/ArchitectHud.h"
#include "WheeledVehicles/FGVehiclePathNode.h"

#include <algorithm>

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace WaysCheck
{
const FVector Flat(-160000.0, -200000.0, 60000.0);
constexpr double FlatSize = 60000.0;
constexpr double Settle = 0.7;
// 기울기 1/8 이 한 칸에 1 m 다. 그보다 완만해야 보통 경사로도 따라간다.
constexpr double HillDegrees = 5.0;
constexpr double HillLength = 30000.0;
const FVector Hill = Flat + FVector(0.0, -60000.0, 0.0);

double HillTop(double X) { return Hill.Z + X * FMath::Tan(FMath::DegreesToRadians(HillDegrees)); }
FVector OnHill(double X, double Y) { return FVector(Hill.X + X, Hill.Y + Y, HillTop(X)); }

// 화면을 그리지 않는 게임은 가까운 역의 이름판을 그리다 멈춘다.
void HideSigns()
{
	if (FApp::CanEverRender())
	{
		return;
	}
	// 원본도 함께 끈다. 새로 짓는 역의 이름판은 원본의 값을 물려받는다.
	for (TObjectIterator<UFGTextRenderer> Sign(RF_NoFlags); Sign; ++Sign)
	{
		Sign->PrimaryComponentTick.bCanEverTick = false;
		Sign->PrimaryComponentTick.UnRegisterTickFunction();
	}
}
}

// 조준하고 누른다. 끝점을 누르면 줄어든 재료가 계획과 같은지 본다.
void ACheckActor::ClickWay(const FString& Name, const FVector& At, bool bBuilds)
{
	using namespace WaysCheck;
	if (bBuilds)
	{
		constexpr double Far = 3500.0;
		Snap(Name + TEXT(" preview"), [this, At] { AimAt(At, Far); });
	}
	Then(0.0, [this, At] { AimAt(At); });
	Then(Settle, [this, Name, bBuilds] {
		const FHudState Hud = Play->HudState();
		if (Hud.Placing != EPlacing::Ready)
		{
			Fail(FString::Printf(TEXT("%s is not ready: %s"), *Name, *Hud.Reason.ToString()));
			return;
		}
		const AFGCharacterPlayer& Player = *Play->GetCharacter();
		const std::vector<ItemAmount> Cost = Play->RoadCheck.Cost;
		const std::vector<ItemAmount> Before = Play->Game.Owned(Player);
		const double Length = Play->RoadCheck.Layout.Slices.size() * TileMeters;
		const std::vector<std::int32_t> Levels = Play->RoadCheck.Layout.Levels;
		const FString Snap = Hud.Snap.ToString();
		const int32 Pillars = Play->RoadCheck.Pillars.Num();
		const Plan& Chosen = Play->RoadCheck.Chosen;
		const std::size_t Design = Play->OnRail() ? Play->Rail.Design : Play->Road.Design;
		const std::size_t Framed = Chosen.DesignLocked || Play->OnDock() || Play->RoadFork ? 0 : FrameOf(Play->RoadCheck.Layout, Design).Beams.size() + (Play->Page == EMenuPage::Road && Play->Road.Lanes ? DeckBeams(Play->RoadCheck.Layout).size() : 0);
		const auto Raised = Play->OnRail() ? std::count_if(Chosen.Beams.begin(), Chosen.Beams.end(), [](const BeamLine& Beam) { return Beam.Kind == Part::Kerb || Beam.Kind == Part::Girder; }) : 0;
		const int32 Braces = static_cast<int32>(Chosen.Beams.size() - Framed - Raised);
		const bool bStation = Play->OnDock() && !Play->OnLoop();
		const TSet<AFGBuildable*> Old(AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef());
		const bool bTaken = Play->HandleMouse(EKeys::LeftMouseButton);
		if (!bBuilds)
		{
			Expect(bTaken && Play->RoadStart.IsSet(), Name + TEXT(" start ") + Snap);
			return;
		}
		const std::vector<ItemAmount> After = Play->Game.Owned(Player);
		int32 Off = 0;
		int32 Spent = 0;
		for (const ItemAmount& One : Cost)
		{
			const int32 Used = Before[One.Item].Amount - After[One.Item].Amount;
			Spent += Used;
			Off += Used == One.Amount ? 0 : 1;
		}
		TArray<FString> Wrong;
		for (const AFGBuildable* One : AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef())
		{
			if (Old.Contains(One) || One->IsA<AFGVehiclePathNode>() || One->IsA<AFGBuildableRailroadSwitchControl>())
			{
				continue;
			}
			// 플랫폼에 딸린 선로는 해체 도구가 따로 해체할 수 없다.
			const bool bWanted = !Play->OnMine() && (!bStation || !One->IsA<AFGBuildableRailroadTrack>());
			if ((One->GetBlueprintProxy() != nullptr) != bWanted)
			{
				Wrong.Add(One->GetClass()->GetName());
			}
		}
		Expect(Wrong.IsEmpty(), FString::Printf(TEXT("%s is %s, wrong parts: %s"), *Name, Play->OnMine() ? TEXT("left loose") : TEXT("bundled"), *FString::Join(Wrong, TEXT(" "))));
		const int32 Highest = Levels.empty() ? 0 : *std::max_element(Levels.begin(), Levels.end());
		const int32 Lowest = Levels.empty() ? 0 : *std::min_element(Levels.begin(), Levels.end());
		LastRise = Highest - Lowest;
		Expect(bTaken && Off == 0 && Spent > 0, FString::Printf(TEXT("%s built %.0f m, rise %d m, pillars %d, braces %d, spent %d items, %d kinds off, %s"), *Name, Length, LastRise, Pillars, Braces, Spent, Off, *Hud.Advice.ToString()));
	});
	if (bBuilds)
	{
		SnapFrom(Name + TEXT(" built"), At + FVector(-4000.0, -4000.0, 3000.0), At);
	}
}

// 조준해 둔 것을 짓다 실패시키고, 세상과 가방이 짓기 전으로 돌아오는지 본다.
void ACheckActor::BreakBuild(const FString& Name, bool bClears, EBreak Where)
{
	constexpr double UndoSeconds = 6.0;
	Then(WaysCheck::Settle, [this, Name, bClears, Where] {
		const FHudState Hud = Play->HudState();
		if (Hud.Placing != EPlacing::Ready)
		{
			Fail(FString::Printf(TEXT("%s is not ready to break: %s"), *Name, *Hud.Reason.ToString()));
			return;
		}
		const int32 Clears = Play->RoadCheck.Cleared.Num();
		StoodBefore = Standing(*GetWorld());
		const std::vector<ItemAmount> Before = Play->Game.Owned(*Play->GetCharacter());
		// 앞의 알림이 남아 있으면 이번 알림이 줄을 서서 기다린다.
		for (double Later = GetWorld()->GetTimeSeconds() + 3600.0; !Play->Notices.Visible().empty(); Later += 3600.0)
		{
			Play->Notices.Advance(Later);
		}
		PlayInput::PutBeforeBreak() = 0;
		PlayInput::BreakNext() = Where == EBreak::InBuild;
		PlayInput::BreakShards() = Where == EBreak::InShards;
		PlayInput::BreakAfterJoin() = Where == EBreak::SplittingRail || Where == EBreak::AtSeam;
		Play->HandleMouse(EKeys::LeftMouseButton);
		PlayInput::BreakNext() = PlayInput::BreakAfterJoin() = PlayInput::BreakShards() = false;
		const std::vector<ItemAmount> After = Play->Game.Owned(*Play->GetCharacter());
		int32 Spent = 0;
		for (std::size_t Index = 0; Index < Before.size(); ++Index)
		{
			Spent += FMath::Abs(Before[Index].Amount - After[Index].Amount);
		}
		const std::vector<Notice>& Shown = Play->Notices.Visible();
		const FString Told = Shown.empty() ? FString() : FString(Shown.back().Title.c_str());
		Expect(PlayInput::PutBeforeBreak() > 0 && Spent == 0 && Told.Contains(TEXT("짓지 못했습니다")), FString::Printf(TEXT("%s breaks after %d parts, spent %d items: %s"), *Name, PlayInput::PutBeforeBreak(), Spent, *Told));
		Expect(!bClears || Clears > 0, FString::Printf(TEXT("%s would clear %d barriers"), *Name, Clears));
	});
	Then(UndoSeconds, [this, Name, Where] {
		int32 Crates = 0;
		for (TActorIterator<AFGCrate> One(GetWorld()); One; ++One)
		{
			++Crates;
		}
		Expect(Crates == 0, FString::Printf(TEXT("%s drops %d crates"), *Name, Crates));
		const TArray<FString> Now = Standing(*GetWorld());
		const std::vector<Notice>& Shown = Play->Notices.Visible();
		const bool bLeft = std::any_of(Shown.begin(), Shown.end(), [](const Notice& One) { return FString(One.Title.c_str()).Contains(TEXT("되돌리지 못한")); });
		bool bSame = Now == StoodBefore;
		if (!bSame)
		{
			const TSet<FString> Old(StoodBefore);
			const TSet<FString> New(Now);
			// 기존 선로 하나가 둘로 나뉜 채 남는다. 가지의 선로가 남으면 수가 더 늘어난다.
			const auto OnlyRails = [](const TSet<FString>& Lines, int32 Wanted) {
				const auto IsRail = [](const FString& Line) { return Line.Contains(TEXT("RailroadTrack")); };
				return Algo::CountIf(Lines, IsRail) == Wanted && Algo::AllOf(Lines, [&](const FString& Line) { return IsRail(Line) || Line.StartsWith(TEXT("rail networks")); });
			};
			bSame = Where == EBreak::SplittingRail && Now.Num() == StoodBefore.Num() + 1 && OnlyRails(New.Difference(Old), 2) && OnlyRails(Old.Difference(New), 1);
			for (const FString& One : New.Difference(Old).Array())
			{
				Report(TEXT("  only after ") + One);
			}
			for (const FString& One : Old.Difference(New).Array())
			{
				Report(TEXT("  only before ") + One);
			}
		}
		Expect(bSame && !bLeft && Play->Mode == APlayActor::EMode::Idle, FString::Printf(TEXT("%s is undone: %d parts stand, %d before"), *Name, Now.Num(), StoodBefore.Num()));
	});
}

void ACheckActor::RefuseWay(const FString& Name, const FVector& At, const FString& Why)
{
	Then(0.0, [this, At] { AimAt(At); });
	Then(WaysCheck::Settle, [this, Name, Why] {
		const int32 Buildings = AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef().Num();
		const std::vector<ItemAmount> Before = Play->Game.Owned(*Play->GetCharacter());
		Play->HandleMouse(EKeys::LeftMouseButton);
		const std::vector<ItemAmount> After = Play->Game.Owned(*Play->GetCharacter());
		int32 Spent = 0;
		for (std::size_t Index = 0; Index < Before.size(); ++Index)
		{
			Spent += Before[Index].Amount - After[Index].Amount;
		}
		const FHudState Hud = Play->HudState();
		const bool bSame = AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef().Num() == Buildings && Spent == 0;
		Expect(bSame && Hud.Placing != EPlacing::Ready && Hud.Reason.ToString().Contains(Why), Name + TEXT(" refused: ") + Hud.Reason.ToString());
	});
}

void ACheckActor::OpenWay(EMenuPage Page, double Yaw, const FString& Name)
{
	Then(0.1, [this, Page, Yaw, Name] {
		GetWorld()->GetFirstPlayerController()->SetControlRotation(FRotator(0.0, Yaw, 0.0));
		Play->OpenMenu();
		PlayInput::Actions().PickPage(Page);
		const FMenuState Menu = Play->MenuState();
		int32 Short = 0;
		for (const FMaterialRow& Row : Menu.RoadMaterials)
		{
			Short += Row.Owned < Row.Needed ? 1 : 0;
		}
		Expect(Menu.RoadBlocked.IsEmpty() && Menu.RoadMaterials.Num() > 0 && Short == 0, FString::Printf(TEXT("%s menu shows %d materials %s"), *Name, Menu.RoadMaterials.Num(), *Menu.RoadBlocked.ToString()));
		PlayInput::Actions().Place();
	});
}

void ACheckActor::CloseWay()
{
	Then(0.0, [this] {
		Play->HandleKey(EKeys::Escape, false);
		Expect(Play->Mode == APlayActor::EMode::Idle, TEXT("escape ends"));
	});
}

// 토대 없이 땅에 바로 놓은 36 m 선로.
void ACheckActor::LooseRail(const FVector& At)
{
	const FPart& Rail = Play->Game.PartOf(Part::RailTrack);
	AFGBuildableRailroadTrack* Track = Cast<AFGBuildableRailroadTrack>(AFGBuildableSubsystem::Get(GetWorld())->BeginSpawnBuildable(Rail.Class, FTransform(At)));
	Track->SetBuiltWithRecipe(Rail.Recipe);
	TArray<FSplinePointData> Points;
	Points.Emplace(FVector::ZeroVector, FVector(3600.0, 0.0, 0.0));
	Points.Emplace(FVector(3600.0, 0.0, 0.0), FVector(3600.0, 0.0, 0.0));
	*Track->GetMutableSplinePointData() = Points;
	Track->FinishSpawning(FTransform(At));
}

void ACheckActor::StartWays()
{
	using namespace WaysCheck;
	HideSigns();
	Ground(Flat - FVector(0.0, 0.0, 100.0), FVector(FlatSize, FlatSize, 200.0));
	const FRotator Tilt(HillDegrees, 0.0, 0.0);
	Ground(Hill - Tilt.RotateVector(FVector(0.0, 0.0, 100.0)), FVector(HillLength * 2.0, 50000.0, 200.0), Tilt);
	APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	Pawn->SetCanBeDamaged(false);
	Pawn->TeleportTo(Flat + FVector(-29000.0, 29000.0, 200.0), FRotator::ZeroRotator);
	Play = GetWorld()->SpawnActor<APlayActor>();
	Then(1.0, [this] {
		Play->OpenMenu();
		AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
		PlayInput::Actions().PickPage(EMenuPage::Rail);
		if (Play->MenuState().bRailLocked)
		{
			Expect(!Play->MenuState().RoadBlocked.IsEmpty(), TEXT("locked rail: ") + Play->MenuState().RoadBlocked.ToString());
		}
		PlayInput::Actions().PickPage(EMenuPage::Dock);
		if (!Play->Game.Catalog.Unlocked[SlotOf(0, Part::TrainStation)])
		{
			Expect(!Play->MenuState().RoadBlocked.IsEmpty(), TEXT("locked station: ") + Play->MenuState().RoadBlocked.ToString());
		}
		CheckGuide();
		for (const FPart& One : Play->Game.Parts)
		{
			if (One.IsValid() && !Manager->IsRecipeAvailable(One.Recipe))
			{
				Manager->AddAvailableRecipe(One.Recipe);
			}
		}
		Give(FullBag);
		Play->HandleKey(EKeys::Escape, false);
	});

	const FVector A = Flat + FVector(-20000.0, -20000.0, 0.0);
	OpenWay(EMenuPage::Road, 0.0, TEXT("road"));
	ClickWay(TEXT("road"), A, false);
	ClickWay(TEXT("road"), A + FVector(8000.0, 0.0, 0.0), true);
	ClickWay(TEXT("road goes on"), A + FVector(16000.0, 6400.0, 0.0), true);
	Then(0.0, [this] { Expect(Play->RoadJoin.IsSet() && Play->HudState().Snap.ToString().Contains(TEXT("이어 짓기")), TEXT("next stretch starts at the end")); });
	Then(0.0, [this] { Give(0); });
	RefuseWay(TEXT("road without materials"), A + FVector(16000.0, 12000.0, 0.0), TEXT("개"));
	Then(0.0, [this] { Give(FullBag); });
	CloseWay();
	OpenWay(EMenuPage::Road, 0.0, TEXT("edge road"));
	ClickWay(TEXT("edge road"), Flat + FVector(19700.0, -10000.0, 0.0), false);
	RefuseWay(TEXT("road off the ground"), Flat + FVector(29990.0, -10000.0, 0.0), TEXT("땅을 찾을 수 없습니다"));
	CloseWay();

	// 옆에서 와서 기존 도로에 닿고, 다른 하나는 위로 건넌다.
	OpenWay(EMenuPage::Road, 90.0, TEXT("broken junction"));
	ClickWay(TEXT("broken junction"), A + FVector(3000.0, -8000.0, 0.0), false);
	Then(0.0, [this, A] { AimAt(A + FVector(3000.0, 100.0, 120.0)); });
	BreakBuild(TEXT("junction"), true);
	OpenWay(EMenuPage::Road, 90.0, TEXT("junction"));
	ClickWay(TEXT("junction"), A + FVector(3000.0, -8000.0, 0.0), false);
	ClickWay(TEXT("junction"), A + FVector(3000.0, 100.0, 120.0), true);
	CloseWay();
	OpenWay(EMenuPage::Road, 90.0, TEXT("bridge"));
	ClickWay(TEXT("bridge"), A + FVector(6000.0, -8400.0, 0.0), false);
	ClickWay(TEXT("bridge"), A + FVector(6000.0, 9000.0, 0.0), true);
	Then(0.0, [this] { Expect(LastRise >= 5, FString::Printf(TEXT("bridge rises %d m over the road"), LastRise)); });
	CloseWay();

	OpenWay(EMenuPage::Road, 0.0, TEXT("hill road"));
	ClickWay(TEXT("hill road"), OnHill(-20000.0, -10000.0), false);
	ClickWay(TEXT("hill road"), OnHill(-6000.0, -10000.0), true);
	Then(0.0, [this] { Expect(LastRise >= 8, FString::Printf(TEXT("hill road rises %d m"), LastRise)); });
	CloseWay();

	const FVector B = Flat + FVector(-24000.0, 6000.0, 0.0);
	OpenWay(EMenuPage::Rail, 0.0, TEXT("rail"));
	ClickWay(TEXT("rail"), B, false);
	ClickWay(TEXT("rail"), B + FVector(12000.0, 0.0, 0.0), true);
	CloseWay();
	OpenWay(EMenuPage::Rail, 0.0, TEXT("broken fork"));
	ClickWay(TEXT("broken fork"), B + FVector(4000.0, 0.0, 150.0), false);
	Then(0.0, [this, B] { AimAt(B + FVector(12000.0, 7000.0, 0.0)); });
	BreakBuild(TEXT("fork"), false);
	for (const EBreak Where : {EBreak::SplittingRail, EBreak::AtSeam})
	{
		OpenWay(EMenuPage::Rail, 0.0, TEXT("broken after joining"));
		ClickWay(TEXT("broken after joining"), B + FVector(4000.0, 0.0, 150.0), false);
		Then(0.0, [this, B] { AimAt(B + FVector(12000.0, 7000.0, 0.0)); });
		BreakBuild(Where == EBreak::AtSeam ? TEXT("fork at a seam") : TEXT("fork after joining"), false, Where);
	}
	OpenWay(EMenuPage::Rail, 0.0, TEXT("broken rail"));
	ClickWay(TEXT("broken rail"), B + FVector(12000.0, 0.0, 120.0), false);
	Then(0.0, [this, B] { AimAt(B + FVector(20000.0, 0.0, 0.0)); });
	BreakBuild(TEXT("rail from the end"), false);
	OpenWay(EMenuPage::Rail, 0.0, TEXT("fork"));
	ClickWay(TEXT("fork"), B + FVector(4000.0, 0.0, 150.0), false);
	Then(0.0, [this] { Expect(Play->RoadFork.IsSet(), TEXT("fork leaves the rail")); });
	ClickWay(TEXT("fork"), B + FVector(12000.0, 7000.0, 0.0), true);
	CloseWay();
	OpenWay(EMenuPage::Rail, 0.0, TEXT("rail from the end"));
	ClickWay(TEXT("rail from the end"), B + FVector(12000.0, 0.0, 120.0), false);
	Then(0.0, [this] { Expect(Play->RoadJoin.IsSet() && Play->bRoadFromRail, TEXT("joins the old rail")); });
	ClickWay(TEXT("rail from the end"), B + FVector(20000.0, 0.0, 0.0), true);
	CloseWay();
	OpenWay(EMenuPage::Rail, 0.0, TEXT("hill rail"));
	ClickWay(TEXT("hill rail"), OnHill(-20000.0, 5000.0), false);
	ClickWay(TEXT("hill rail"), OnHill(-6000.0, 5000.0), true);
	Then(0.0, [this] { Expect(LastRise >= 7, FString::Printf(TEXT("hill rail rises %d m"), LastRise)); });
	CloseWay();

	const FVector Pair = Flat + FVector(-24000.0, -4000.0, 0.0);
	const auto CountSignals = [this](int32 Wanted, const TCHAR* Name) {
		Then(0.0, [this, Wanted, Name] {
			int32 Stood = 0;
			for (TActorIterator<AFGBuildableRailroadSignal> One(GetWorld()); One; ++One)
			{
				++Stood;
			}
			Expect(Stood == Wanted, FString::Printf(TEXT("%s: signals %d of %d"), Name, Stood, Wanted));
		});
	};
	Then(0.0, [] { PlayInput::Actions().SetRail({true, false, 0, 12}); });
	OpenWay(EMenuPage::Rail, 0.0, TEXT("signalled rail"));
	ClickWay(TEXT("signalled rail"), Pair, false);
	ClickWay(TEXT("signalled rail"), Pair + FVector(11200.0, 0.0, 0.0), true);
	CountSignals(2, TEXT("signalled rail"));
	SnapFrom(TEXT("signal beside"), Pair + FVector(9000.0, -1500.0, 700.0), Pair + FVector(11000.0, 800.0, 400.0));
	SnapFrom(TEXT("signal along"), Pair + FVector(8000.0, 800.0, 500.0), Pair + FVector(11000.0, 800.0, 300.0));
	// 기차는 지나가지만 신호는 걸리는 높이의 다리.
	const auto Span = [this, Pair](double Along, double Across) {
		Then(0.0, [this, Pair, Along, Across] {
			Plan Slab;
			Slab.Placements.push_back({Part::Floor, {Along, Across, 10.0}, Direction::Back});
			Loose = Build(*GetWorld(), Play->Game, Slab, FTransform(Pair), {}).Built;
		});
	};
	for (const double Along : {196.0, 188.0})
	{
		Span(Along, 8.0);
		RefuseWay(TEXT("signal under a bridge"), Pair + FVector(24000.0, 0.0, 0.0), TEXT("신호가 설 자리"));
		Then(0.0, [this] { Remove(*GetWorld(), Loose); });
	}
	Span(160.0, 8.0);
	ClickWay(TEXT("signalled rail goes on"), Pair + FVector(24050.0, 0.0, 0.0), true);
	Then(0.0, [this] { Remove(*GetWorld(), Loose); });
	CountSignals(4, TEXT("signalled rail goes on"));
	CloseWay();
	OpenWay(EMenuPage::Rail, 0.0, TEXT("signalled fork"));
	RefuseWay(TEXT("fork at a signal"), Pair + FVector(9600.0, 400.0, 150.0), TEXT("신호가 선 자리"));
	ClickWay(TEXT("signalled fork"), Pair + FVector(4000.0, 0.0, 150.0), false);
	Then(0.0, [this, Pair] { AimAt(Pair + FVector(6000.0, 2000.0, 0.0)); });
	Then(Settle, [this] {
		const FHudState Hud = Play->HudState();
		Expect(Play->RoadFork.IsSet() && Hud.Placing == EPlacing::Ready && Hud.Advice.ToString().Contains(TEXT("가지가 짧아 신호 없이")), TEXT("short fork goes without signals: ") + Hud.Reason.ToString() + Hud.Advice.ToString());
	});
	Then(0.0, [this, Pair] { AimAt(Pair + FVector(10000.0, 7000.0, 0.0)); });
	Then(Settle, [this] {
		const FHudState Hud = Play->HudState();
		Expect(Hud.Placing == EPlacing::Ready && Play->RoadCheck.Chosen.Signals.size() == 6, FString::Printf(TEXT("fork plans %d signals: "), static_cast<int32>(Play->RoadCheck.Chosen.Signals.size())) + Hud.Reason.ToString() + Hud.Advice.ToString());
	});
	SnapFrom(TEXT("fork planned"), Pair + FVector(1000.0, -3000.0, 4500.0), Pair + FVector(5500.0, 7000.0, 0.0));
	ClickWay(TEXT("signalled fork"), Pair + FVector(10000.0, 7000.0, 0.0), true);
	CountSignals(10, TEXT("signalled fork"));
	SnapFrom(TEXT("fork above"), Pair + FVector(1000.0, -3000.0, 5000.0), Pair + FVector(6000.0, 1500.0, 0.0));
	SnapFrom(TEXT("fork beside"), Pair + FVector(2500.0, 3500.0, 1200.0), Pair + FVector(5000.0, 800.0, 200.0));
	CloseWay();
	const FVector Glass = Flat + FVector(-24000.0, 27000.0, 0.0);
	Then(0.0, [] { PlayInput::Actions().SetRail({true, false, 2, 0}); });
	OpenWay(EMenuPage::Rail, 0.0, TEXT("glass rail"));
	ClickWay(TEXT("glass rail"), Glass, false);
	ClickWay(TEXT("glass rail"), Glass + FVector(4800.0, 0.0, 0.0), true);
	CloseWay();
	Then(0.0, [] { PlayInput::Actions().SetRail({true, false, 0, 12}); });
	OpenWay(EMenuPage::Rail, 0.0, TEXT("signalled rail from glass"));
	ClickWay(TEXT("signalled rail from glass"), Glass + FVector(4800.0, 0.0, 100.0), false);
	ClickWay(TEXT("signalled rail from glass"), Glass + FVector(9600.0, 0.0, 0.0), true);
	CountSignals(12, TEXT("signalled rail from glass"));
	CloseWay();
	Then(0.0, [] {
		RailRequest Loop;
		Loop.Loop = true;
		PlayInput::Actions().SetRail(Loop);
	});
	OpenWay(EMenuPage::Rail, 0.0, TEXT("loop"));
	RefuseWay(TEXT("loop on a single rail"), B + FVector(20000.0, 0.0, 120.0), TEXT("복선의 끝"));
	RefuseWay(TEXT("loop in the middle"), Pair + FVector(12000.0, 0.0, 120.0), TEXT("복선의 끝"));
	Then(0.0, [this] { Give(0); });
	RefuseWay(TEXT("loop without materials"), Pair + FVector(24000.0, 0.0, 120.0), TEXT("개"));
	Then(0.0, [this, Pair] {
		Give(FullBag);
		Plan Slab;
		Slab.Placements.push_back({Part::Floor, {0.0, 0.0, 3.0}, Direction::Back});
		Loose = Build(*GetWorld(), Play->Game, Slab, FTransform(Pair + FVector(27000.0, 0.0, 100.0)), {}).Built;
	});
	RefuseWay(TEXT("loop under a floor"), Pair + FVector(24050.0, 0.0, 120.0), TEXT("겹칩니다"));
	Then(0.0, [this] { Remove(*GetWorld(), Loose); });
	Then(0.0, [this, Pair] { AimAt(Pair + FVector(24000.0, 0.0, 120.0)); });
	BreakBuild(TEXT("loop"), false);
	OpenWay(EMenuPage::Rail, 0.0, TEXT("loop again"));
	ClickWay(TEXT("loop"), Pair + FVector(24000.0, 0.0, 120.0), true);
	Then(0.0, [this, Pair] {
		Expect(Play->Mode == APlayActor::EMode::Idle, TEXT("loop ends placing"));
		Expect(!OpenRailEnd(*GetWorld(), Pair + FVector(24000.0, 0.0, 0.0), 1000.0, false), TEXT("loop leaves no open rail"));
	});
	SnapFrom(TEXT("loop above"), Pair + FVector(20000.0, -9000.0, 8000.0), Pair + FVector(30000.0, 800.0, 0.0));
	SnapFrom(TEXT("loop low"), Pair + FVector(23000.0, -5000.0, 800.0), Pair + FVector(30000.0, 0.0, 200.0));
	const FVector F = Flat + FVector(8000.0, 16000.0, 0.0);
	Then(0.0, [this, F] {
		for (const FVector& Aside : {FVector(0.0, 0.0, 0.0), FVector(0.0, 800.0, 0.0), FVector(0.0, 7000.0, 0.0), FVector(0.0, 7815.0, 0.0)})
		{
			LooseRail(F + Aside);
		}
		Ground(F + FVector(6000.0, 400.0, 100.0), FVector(3000.0, 3000.0, 200.0));
	});
	OpenWay(EMenuPage::Rail, 0.0, TEXT("loop on loose rails"));
	RefuseWay(TEXT("loop below the ground"), F + FVector(3600.0, 0.0, 0.0), TEXT("높습니다"));
	RefuseWay(TEXT("loop on rails apart"), F + FVector(3600.0, 7000.0, 0.0), TEXT("복선의 끝"));
	CloseWay();
	Then(0.0, [] { PlayInput::Actions().SetRail({}); });

	const FVector C = Flat + FVector(-20000.0, 22000.0, 0.0);
	Then(0.0, [this, C] {
		LooseRail(C);
	});
	OpenWay(EMenuPage::Rail, 0.0, TEXT("rail on the ground"));
	ClickWay(TEXT("rail on the ground"), C + FVector(3650.0, 0.0, 0.0), false);
	Then(0.0, [this] { Expect(Play->RoadJoin.IsSet() && Play->bRoadFromRail, TEXT("joins the rail on the ground")); });
	ClickWay(TEXT("rail on the ground"), C + FVector(12000.0, 0.0, 0.0), true);
	CloseWay();
	Then(2.0, [this, C] {
		int32 Joined = 0;
		for (TActorIterator<AFGBuildableRailroadTrack> Track(GetWorld()); Track; ++Track)
		{
			Joined += Track->GetActorLocation().Equals(C, 10.0) && Track->GetConnection(1)->IsConnected() ? 1 : 0;
		}
		Expect(Joined == 1, TEXT("rail on the ground is connected"));
	});

	const FVector D = Flat + FVector(0.0, -25000.0, 0.0);
	const auto Kind = [this](bool bTrucks, const HallRequest& Hall) {
		Then(0.0, [this, bTrucks, Hall] {
			Play->OpenMenu();
			PlayInput::Actions().PickPage(EMenuPage::Dock);
			DockRequest Wanted = Play->MenuState().Dock;
			Wanted.Trucks = bTrucks;
			Wanted.Rail.Hall = Wanted.Yard.Hall = HallRequest();
			PlayInput::Actions().SetDock(Wanted);
			const int32 Bare = Play->MenuState().RoadMaterials.Num();
			Wanted.Rail.Hall = Wanted.Yard.Hall = Hall;
			PlayInput::Actions().SetDock(Wanted);
			Expect(Play->MenuState().Dock.Trucks == bTrucks, FString::Printf(TEXT("dock menu shows trucks %d"), bTrucks));
			const int32 Full = Play->MenuState().RoadMaterials.Num();
			Expect((Full > Bare) == Hall.Built, FString::Printf(TEXT("dock materials %d kinds, with hall %d kinds"), Bare, Full));
			Play->HandleKey(EKeys::Escape, false);
		});
	};
	OpenWay(EMenuPage::Road, 0.0, TEXT("yard road"));
	ClickWay(TEXT("yard road"), D, false);
	ClickWay(TEXT("yard road"), D + FVector(12000.0, 0.0, 0.0), true);
	CloseWay();
	OpenWay(EMenuPage::Road, 0.0, TEXT("short road"));
	ClickWay(TEXT("short road"), D + FVector(20000.0, 0.0, 0.0), false);
	ClickWay(TEXT("short road"), D + FVector(22400.0, 0.0, 0.0), true);
	CloseWay();
	// 폭 24 m 인 가로등 길은 양쪽에 가로등이 선다.
	const FVector E = Flat + FVector(5000.0, -8000.0, 0.0);
	Then(0.0, [] { PlayInput::Actions().SetRoad({3, false, false, true, 1}); });
	Then(0.0, [this] { Give(FullBag); });
	OpenWay(EMenuPage::Road, 0.0, TEXT("lit road"));
	ClickWay(TEXT("lit road"), E, false);
	ClickWay(TEXT("lit road"), E + FVector(4800.0, 0.0, 0.0), true);
	CloseWay();
	Then(0.0, [] { PlayInput::Actions().SetRoad({2, false, true, true, 1, true}); });
	Then(0.0, [this] { Give(FullBag); });
	const FVector G = Flat + FVector(17000.0, 10000.0, 0.0);
	OpenWay(EMenuPage::Road, 0.0, TEXT("round road"));
	ClickWay(TEXT("round road"), G, false);
	Then(0.0, [this, G] { AimAt(G + FVector(1600.0, 7200.0, 0.0)); });
	Then(Settle, [this] {
		const FHudState Hud = Play->HudState();
		Expect(Hud.Placing == EPlacing::Ready && !Play->RoadCheck.Layout.Round && Hud.Advice.ToString().Contains(TEXT("직각으로 꺾습니다")), TEXT("short bend stays square: ") + Hud.Reason.ToString() + Hud.Advice.ToString());
	});
	Then(0.0, [this, G] { AimAt(G + FVector(7200.0, 7200.0, 0.0)); });
	Then(Settle, [this] {
		const std::optional<RoadSlice> Inner = InnerCorner(Play->RoadCheck.Layout);
		Expect(Inner.has_value(), TEXT("long bend is round"));
		if (Inner)
		{
			PutFloor(Play->RoadCheck.Site.TransformPosition(FVector(Inner->X * 100.0, Inner->Y * 100.0, 300.0)));
		}
	});
	Then(Settle, [this, G] {
		const RoadLayout& Layout = Play->RoadCheck.Layout;
		const std::optional<DeckArc> Arc = ArcOf(Layout);
		const double Top = Arc ? Play->RoadCheck.Site.GetLocation().Z + Layout.Levels[Arc->First] * 100.0 - G.Z : 0.0;
		Expect(Top > 900.0, FString::Printf(TEXT("round bend passes %.0f cm above the ground over its inner corner"), Top));
	});
	CloseWay();
	Then(0.0, [this] { Remove(*GetWorld(), Loose); });
	OpenWay(EMenuPage::Road, 0.0, TEXT("round road again"));
	ClickWay(TEXT("round road again"), G, false);
	ClickWay(TEXT("round road again"), G + FVector(7200.0, 7200.0, 0.0), true);
	SnapFrom(TEXT("round road above"), G + FVector(2000.0, 7000.0, 4000.0), G + FVector(6000.0, 1000.0, 0.0));
	CloseWay();
	Then(0.0, [] { PlayInput::Actions().SetRoad({}); });
	const auto TellsRaised = [this](const TCHAR* Name, bool bRaised) {
		Then(Settle, [this, Name, bRaised] {
			const FHudState Hud = Play->HudState();
			const std::vector<BeamLine>& Beams = Play->RoadCheck.Chosen.Beams;
			const auto Kerbs = std::count_if(Beams.begin(), Beams.end(), [](const BeamLine& Beam) { return Beam.Kind == Part::Kerb; });
			Expect(Hud.Placing == EPlacing::Ready && Hud.Title.ToString().Contains(TEXT("돋움")) == bRaised && (Kerbs > 0) == bRaised && Hud.Advice.ToString().Contains(TEXT("기본 모양으로")) != bRaised, FString::Printf(TEXT("%s shows %s, %d kerbs, %s%s"), Name, *Hud.Title.ToString(), static_cast<int32>(Kerbs), *Hud.Reason.ToString(), *Hud.Advice.ToString()));
		});
	};
	Then(0.0, [] { PlayInput::Actions().SetRail({false, true, 0, 0, false, true}); });
	Then(0.0, [this] { Give(FullBag); });
	const FVector H = G + FVector(0.0, 12000.0, 0.0);
	OpenWay(EMenuPage::Rail, 0.0, TEXT("raised rail"));
	ClickWay(TEXT("raised rail"), H, false);
	Then(0.0, [this, H] { AimAt(H + FVector(12000.0, 0.0, 0.0)); });
	TellsRaised(TEXT("raised rail"), true);
	ClickWay(TEXT("raised rail"), H + FVector(12000.0, 0.0, 0.0), true);
	CloseWay();
	OpenWay(EMenuPage::Rail, 0.0, TEXT("fork of a raised rail"));
	ClickWay(TEXT("fork of a raised rail"), H + FVector(4000.0, 0.0, 150.0), false);
	Then(0.0, [this, H] { AimAt(H + FVector(12000.0, 7000.0, 0.0)); });
	TellsRaised(TEXT("fork of a raised rail"), false);
	ClickWay(TEXT("fork of a raised rail"), H + FVector(12000.0, 7000.0, 0.0), true);
	CloseWay();
	Then(0.0, [] { PlayInput::Actions().SetRail({}); });
	Kind(true, {true, 1, 0, false, 2});
	OpenWay(EMenuPage::Dock, 0.0, TEXT("yard with a hall"));
	const auto HasFacade = [this] {
		const std::vector<BeamLine>& Beams = Play->RoadCheck.Chosen.Beams;
		return std::any_of(Beams.begin(), Beams.end(), [](const BeamLine& Beam) { return Beam.Kind == Part::Brace; });
	};
	Then(Settle, [this, D] { AimAt(D + FVector(6000.0, 400.0, 20.0)); });
	Then(Settle, [this, HasFacade] {
		Expect(Play->HudState().Placing == EPlacing::Ready, TEXT("hall fits beside the road ") + Play->HudState().Reason.ToString());
		Expect(HasFacade() && !Play->RoadCheck.Advice.Contains(TEXT("외벽 없이")), TEXT("hall has a facade ") + Play->RoadCheck.Advice);
		// 벨트 쪽 벽의 바로 밖.
		Plan Beside;
		Beside.Placements.push_back({Part::Floor, {37.0, 20.0, 12.0}, Direction::Back});
		Loose = Build(*GetWorld(), Play->Game, Beside, Play->RoadCheck.Site, {}).Built;
	});
	Then(Settle, [this, D] { AimAt(D + FVector(6050.0, 400.0, 20.0)); });
	Then(Settle, [this, HasFacade] {
		Expect(!HasFacade() && Play->HudState().Placing == EPlacing::Ready && Play->RoadCheck.Advice.Contains(TEXT("외벽 없이")), TEXT("blocked facade is left out ") + Play->RoadCheck.Advice + Play->HudState().Reason.ToString());
		Remove(*GetWorld(), Loose);
		// 정류장보다 높고 건물보다 낮은 자리.
		Plan Slab;
		Slab.Placements.push_back({Part::Floor, {20.0, 20.0, 15.5}, Direction::Back});
		Loose = Build(*GetWorld(), Play->Game, Slab, Play->RoadCheck.Site, {}).Built;
	});
	RefuseWay(TEXT("yard hall under a floor"), D + FVector(6050.0, 400.0, 20.0), TEXT("겹칩니다"));
	CloseWay();
	Then(0.0, [this] { Remove(*GetWorld(), Loose); });
	Kind(true, {});
	OpenWay(EMenuPage::Dock, 0.0, TEXT("broken yard"));
	Then(0.0, [this, D] { AimAt(D + FVector(6000.0, 400.0, 20.0)); });
	BreakBuild(TEXT("yard"), true);
	OpenWay(EMenuPage::Dock, 0.0, TEXT("yard"));
	RefuseWay(TEXT("yard between lamps"), E + FVector(2400.0, 400.0, 20.0), TEXT("가로등이나 구조물"));
	RefuseWay(TEXT("yard away from roads"), Flat + FVector(20000.0, -5000.0, 0.0), TEXT("이미 지은 도로"));
	RefuseWay(TEXT("yard on the slope"), OnHill(-13000.0, -10000.0) + FVector(0.0, 0.0, 200.0), TEXT("평평한 바닥"));
	RefuseWay(TEXT("yard on a short road"), D + FVector(21200.0, 400.0, 20.0), TEXT("이상 곧고"));
	Then(0.0, [this] { Give(0); });
	RefuseWay(TEXT("yard without materials"), D + FVector(6000.0, 400.0, 20.0), TEXT("개"));
	Then(0.0, [this] {
		Give(FullBag);
		YardSide = Play->RoadCheck.Site.GetUnitAxis(EAxis::X).Y;
		Expect(Play->HandleKey(EKeys::R, false), TEXT("R turns the yard"));
	});
	Then(0.0, [this, D] { AimAt(D + FVector(6100.0, 400.0, 20.0)); });
	Then(Settle, [this] {
		const double Now = Play->RoadCheck.Site.GetUnitAxis(EAxis::X).Y;
		Expect(YardSide > 0.9 && Now < -0.9, FString::Printf(TEXT("yard side %.0f turns to %.0f"), YardSide, Now));
	});
	ClickWay(TEXT("yard"), D + FVector(6000.0, 400.0, 20.0), true);
	SnapFrom(TEXT("yard left"), D + FVector(2500.0, -5500.0, 2500.0), D + FVector(6000.0, -500.0, 300.0));
	SnapFrom(TEXT("yard right"), D + FVector(2500.0, 6500.0, 2500.0), D + FVector(6000.0, 1500.0, 300.0));
	Then(0.0, [this, D] {
		Expect(Play->Mode == APlayActor::EMode::Idle, TEXT("yard ends placing"));
		PutFloor(D + FVector(6000.0, 2400.0, 100.0));
	});
	OpenWay(EMenuPage::Dock, 0.0, TEXT("yard over a floor"));
	RefuseWay(TEXT("yard over a floor"), D + FVector(6000.0, 400.0, 20.0), TEXT("겹칩니다"));
	CloseWay();
	Then(0.0, [this] {
		Ground(Flat + FVector(6000.0, -22600.0, 200.0), FVector(20000.0, 3200.0, 400.0));
	});
	OpenWay(EMenuPage::Dock, 0.0, TEXT("yard again"));
	Then(Settle, [this, D] { AimAt(D + FVector(6000.0, 400.0, 20.0)); });
	Then(Settle, [this] {
		const FString First = Play->HudState().Reason.ToString();
		Play->HandleKey(EKeys::R, false);
		YardReasons = First;
	});
	Then(0.0, [this, D] { AimAt(D + FVector(6100.0, 400.0, 20.0)); });
	Then(Settle, [this] {
		const FString Second = Play->HudState().Reason.ToString();
		const FString Both = YardReasons + TEXT(" / ") + Second;
		Expect(Both.Contains(TEXT("반대쪽에는 놓을 수 없습니다")) && Both.Contains(TEXT("높습니다")), TEXT("yard refused on both sides: ") + Both);
	});
	Then(0.0, [this] { Play->HandleKey(EKeys::R, false); });
	RefuseWay(TEXT("yard behind another"), D + FVector(6000.0, -3600.0, 20.0), TEXT("다른 정류장"));
	CloseWay();
	Kind(false, {true, 1, 0});
	OpenWay(EMenuPage::Dock, 0.0, TEXT("broken station"));
	Then(0.0, [this, B] { AimAt(B + FVector(20000.0, 0.0, 120.0)); });
	BreakBuild(TEXT("station"), false);

	OpenWay(EMenuPage::Dock, 0.0, TEXT("station"));
	RefuseWay(TEXT("station away from rails"), Flat + FVector(20000.0, -20000.0, 0.0), TEXT("선로 끝"));
	Then(0.0, [this] { Give(0); });
	Then(Settle, [this, B] { AimAt(B + FVector(20000.0, 0.0, 120.0)); });
	Then(Settle, [this] {
		// 역보다 높고 건물보다 낮은 자리.
		Plan Slab;
		Slab.Placements.push_back({Part::Floor, {12.0, 24.0, 23.0}, Direction::Back});
		Loose = Build(*GetWorld(), Play->Game, Slab, Play->RoadCheck.Site, {}).Built;
	});
	RefuseWay(TEXT("hall under a floor"), B + FVector(20000.0, 100.0, 120.0), TEXT("겹칩니다"));
	Then(0.0, [this] { Remove(*GetWorld(), Loose); });
	RefuseWay(TEXT("station without materials"), B + FVector(20000.0, 0.0, 120.0), TEXT("개"));
	Then(0.0, [this] { Give(FullBag); });
	ClickWay(TEXT("station"), B + FVector(20000.0, 0.0, 120.0), true);
	SnapFrom(TEXT("station left"), B + FVector(18000.0, -6000.0, 3500.0), B + FVector(24000.0, 500.0, 500.0));
	SnapFrom(TEXT("station right"), B + FVector(27000.0, 7000.0, 2500.0), B + FVector(23000.0, 500.0, 500.0));
	Then(0.0, [this] {
		Expect(Play->Mode == APlayActor::EMode::Idle, TEXT("station ends placing"));
	});
}
