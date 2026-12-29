#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildablePipeline.h"
#include "Buildables/FGBuildablePole.h"
#include "Buildables/FGBuildableWaterPump.h"
#include "CheckActor.h"
#include "EngineUtils.h"
#include "FGBuildableSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGPipeConnectionComponent.h"
#include "FGPowerCircuit.h"
#include "FGPowerConnectionComponent.h"
#include "FGPowerInfoComponent.h"
#include "FGRecipeManager.h"
#include "FGSaveSession.h"
#include "FGWaterVolume.h"
#include "GameFramework/PlayerController.h"
#include "Play/PlayActor.h"
#include "PlayInput.h"
#include "Ui/ArchitectHud.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace PipeCheck
{
const FVector SiteAt(-51134.0, 292406.0, -2526.0);
constexpr double Heading = 195.0;
constexpr double LoadSeconds = 1800.0;
constexpr double PumpSeconds = 300.0;
constexpr double DrySeconds = 90.0;
constexpr double Ahead = 5000.0;
constexpr double Aside = 1500.0;
constexpr double AboveGround = 1500.0;
const TCHAR* const PumpClass = TEXT("/Game/FactoryGame/Buildable/Factory/WaterPump/Build_WaterPump.Build_WaterPump_C");

bool GroundAt(const UWorld& World, const FVector& At, FVector& Found)
{
	FHitResult Hit;
	const bool bHit = World.LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 4000), At - FVector(0, 0, 4000), FCollisionObjectQueryParams(ECC_WorldStatic));
	Found = Hit.Location;
	return bHit;
}

// 두 발전소와 추출기, 그 사이의 파이프가 놓이는 범위에서 아직 땅이 없는 자리.
TArray<FVector> BareSpots(const UWorld& World)
{
	const FTransform Site(FRotator(0.0, Heading, 0.0), SiteAt);
	TArray<FVector> Bare;
	for (double X = -7000.0; X <= 3000.0; X += 1000.0)
	{
		for (double Y = -7000.0; Y <= 6000.0; Y += 1000.0)
		{
			const FVector At = Site.TransformPosition(FVector(X, Y, 0.0));
			FHitResult Hit;
			if (!World.LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 10000), At - FVector(0, 0, 10000), FCollisionObjectQueryParams(ECC_WorldStatic)))
			{
				Bare.Add(At);
			}
		}
	}
	return Bare;
}

// 발전기마다 안에 모인 물(m³) 가운데 가장 적은 것과 가장 많은 것.
FVector2D WaterIn(const TArray<FBuiltPart>& Built)
{
	FVector2D Range(MAX_dbl, 0.0);
	for (const FBuiltPart& One : Built)
	{
		if (const AFGBuildableGeneratorFuel* Burner = Cast<AFGBuildableGeneratorFuel>(One.Actor.Get()))
		{
			const double Held = Burner->GetFuelInventory()->GetNumItems(Burner->GetSupplementalResourceClass()) / 1000.0;
			Range = FVector2D(FMath::Min(Range.X, Held), FMath::Max(Range.Y, Held));
		}
	}
	return Range;
}

UFGPipeConnectionComponent* MouthOf(const AActor& Building, EPipeConnectionType Type)
{
	for (UFGPipeConnectionComponent* Port : TInlineComponentArray<UFGPipeConnectionComponent*>(&Building))
	{
		if (Port->GetPipeConnectionType() == Type && !Port->IsConnected())
		{
			return Port;
		}
	}
	return nullptr;
}
}

void ACheckActor::StartPipe()
{
	using namespace PipeCheck;
	const FVector WaitAt = SiteAt + FVector(0.0, -4000.0, 1500.0);
	APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	Pawn->SetCanBeDamaged(false);
	WaitFor(WaitAt);
	Play = GetWorld()->SpawnActor<APlayActor>();
	Until(LoadSeconds, [this, WaitAt] {
		WaitFor(WaitAt);
		return BareSpots(*GetWorld()).IsEmpty();
	}, [this] {
		const TArray<FVector> Bare = BareSpots(*GetWorld());
		Expect(Bare.IsEmpty(), FString::Printf(TEXT("ground is loaded, %d spots without it %s"), Bare.Num(), Bare.IsEmpty() ? TEXT("") : *Bare[0].ToCompactString()));
		// 화면을 처음 열 때 게임 자료를 읽는다.
		Play->OpenMenu();
		Play->HandleKey(EKeys::Escape, false);
		AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
		const FPart& Pipe = Play->Game.PartOf(Part::Pipe);
		const FPart& Joint = Play->Game.PartOf(Part::PipeJunction);
		for (const FPart& One : Play->Game.Parts)
		{
			if (One.IsValid() && One.Recipe != Pipe.Recipe && One.Recipe != Joint.Recipe && !Manager->IsRecipeAvailable(One.Recipe))
			{
				Manager->AddAvailableRecipe(One.Recipe);
			}
		}
		Manager->AddAvailableRecipe(Play->Game.Miners[0].Recipe);
		Manager->AddAvailableRecipe(Play->Game.PipePole.Recipe);
		Give(500);
		BuildByPipe();
	});
	Then(3.0, [this] { CheckPiping(); });
}

// 입구보다 Below 만큼 낮은 자리에서 입구를 마주 보는 물 추출기.
UFGPipeConnectionComponent* ACheckActor::PumpBelow(const UFGPipeConnectionComponent& Inlet, double Below, double Side)
{
	using namespace PipeCheck;
	AFGWaterVolume* Water = nullptr;
	for (TActorIterator<AFGWaterVolume> Volume(GetWorld()); Volume && Water == nullptr; ++Volume)
	{
		Water = *Volume;
	}
	UClass* Class = LoadClass<AFGBuildableWaterPump>(nullptr, PumpClass);
	const auto Put = [&](const FTransform& Where) {
		AFGBuildableWaterPump* Pump = Cast<AFGBuildableWaterPump>(AFGBuildableSubsystem::Get(GetWorld())->BeginSpawnBuildable(Class, Where));
		Pump->SetExtractableResource(Water);
		Pump->FinishSpawning(Where);
		return Pump;
	};
	if (Water == nullptr || Class == nullptr)
	{
		Fail(TEXT("no water to pump"));
		return nullptr;
	}
	const FVector Away = Inlet.GetConnectorNormal().GetSafeNormal2D();
	const FVector Wanted = Inlet.GetConnectorLocation() + Away * Ahead + FVector::CrossProduct(FVector::UpVector, Away) * Side - FVector(0.0, 0.0, Below);
	// 연결구가 추출기의 어디에 있는지는 놓아 보아야 안다.
	AFGBuildableWaterPump* Trial = Put(FTransform(Wanted + FVector(0.0, 0.0, 20000.0)));
	const UFGPipeConnectionComponent* TrialMouth = MouthOf(*Trial, EPipeConnectionType::PCT_PRODUCER);
	if (TrialMouth == nullptr)
	{
		Fail(TEXT("pump has no mouth"));
		return nullptr;
	}
	const FQuat Turn = ((-Away).Rotation() - TrialMouth->GetConnectorNormal().Rotation()).Quaternion();
	const FVector MouthFrom = TrialMouth->GetConnectorLocation() - Trial->GetActorLocation();
	Trial->Destroy();
	AFGBuildableWaterPump* Pump = Put(FTransform(Turn, Wanted - Turn.RotateVector(MouthFrom)));
	UFGPipeConnectionComponent* Mouth = MouthOf(*Pump, EPipeConnectionType::PCT_PRODUCER);
	UFGPowerConnectionComponent* Socket = Pump->FindComponentByClass<UFGPowerConnectionComponent>();
	Expect(Mouth != nullptr && Socket != nullptr && GivePower(*Socket) && FVector::DotProduct(Mouth->GetConnectorNormal(), Away) < -0.99, FString::Printf(TEXT("pump stands %.1f m below the inlet, gives %.1f"), Below / 100.0, Pump->GetExtractionPerMinute()));
	return Mouth;
}

void ACheckActor::BuildByPipe()
{
	using namespace PipeCheck;
	Request One;
	One.Item = Product::CoalPower;
	One.PerMinute = LineRateOf(One, Game.Catalog).value_or(0.0) * 2;
	Add(TEXT("piped-coal"), One);
	FVector Floor;
	GroundAt(*GetWorld(), SiteAt, Floor);
	Factories[0].Site = FTransform(FRotator(0.0, Heading, 0.0), Floor + FVector(0.0, 0.0, AboveGround));
	BuildAll();
	PipeInlet = Factories[0].Pipes.IsEmpty() ? nullptr : Factories[0].Pipes[0].Port;
	Factories[0].Pipes.Reset();
	Expect(PipeInlet.IsValid() && !PipeInlet->IsConnected(), TEXT("coal power has an open pipe"));
}

void ACheckActor::CheckPiping()
{
	using namespace PipeCheck;
	if (!PipeInlet.IsValid())
	{
		return;
	}
	const double Lift = Play->Game.PipeLift;
	const FPipeSide Into = SideOf(*PipeInlet, Lift);
	const double Over = Into.Top - PipeInlet->GetConnectorLocation().Z / 100.0;
	Expect(Lift > 1.0 && Lift < 50.0 && Into.Takers.Num() == 2 && Into.Makers.IsEmpty(), FString::Printf(TEXT("machines lift %.2f m, inlet feeds %d machines %.2f m above it"), Lift, Into.Takers.Num(), Over));
	Expect(Play->Game.PipePole.IsValid() && Play->Game.PipePoleHeights.Num() > 1, FString::Printf(TEXT("pipe pole has %d heights"), Play->Game.PipePoleHeights.Num()));
	// 파이프의 굵기만큼은 더 올라갈 수 있어, 닿지 않는 쪽은 그보다 낮게 둔다.
	constexpr double Margin = 1.5;
	constexpr double Beyond = 3.0;
	const TWeakObjectPtr<UFGPipeConnectionComponent> Low = PumpBelow(*PipeInlet, (Lift - Over + Beyond) * 100.0, -Aside);
	const TWeakObjectPtr<UFGPipeConnectionComponent> Near = PumpBelow(*PipeInlet, (Lift - Over - Margin) * 100.0, Aside);
	if (!Low.IsValid() || !Near.IsValid())
	{
		return;
	}
	const FVector Inlet = PipeInlet->GetConnectorLocation();
	const FVector Away = PipeInlet->GetConnectorNormal().GetSafeNormal2D();
	const FVector LowAt = Low->GetConnectorLocation();
	const FVector NearAt = Near->GetConnectorLocation();
	const auto Pick = [this, Away](const FVector& At) {
		Then(0.0, [this, Away] { AimYaw = Away.Rotation().Yaw; });
		ClickWay(TEXT("pump"), At, false);
		Then(0.0, [this, Away] { AimYaw = (-Away).Rotation().Yaw; });
	};
	Then(0.0, [this, NearAt, Away] {
		Play->OpenMenu();
		PlayInput::Actions().PickPage(EMenuPage::Mine);
		PlayInput::Actions().Place();
		AimYaw = Away.Rotation().Yaw;
	});
	RefuseWay(TEXT("pipe is locked"), NearAt, TEXT("먼저 해제해야 합니다"));
	Then(0.0, [this] { AFGRecipeManager::Get(GetWorld())->AddAvailableRecipe(Play->Game.PartOf(Part::Pipe).Recipe); });
	Then(0.0, [this, Away] { AimYaw = (-Away).Rotation().Yaw; });
	RefuseWay(TEXT("pipe without a source"), Inlet, TEXT("유체가 나오지 않는 파이프"));

	// 다른 유체를 쓰는 정제소와, 펌프에 물린 접합부.
	Then(0.0, [this, Inlet, Away, Near] {
		const FVector Beside = FVector::CrossProduct(FVector::UpVector, Away);
		Plan One;
		Placement Machine;
		Machine.Kind = Part::OilRefinery;
		Machine.Recipe = RecipeKind::CrudePlastic;
		One.Placements.push_back(Machine);
		Loose = Build(*GetWorld(), Game, One, FTransform((-Away).Rotation(), Inlet + Away * 1500.0 + Beside * 6000.0), {}).Built;
		UFGPipeConnectionComponent* Wrong = Loose.Num() == 1 ? MouthOf(*Loose[0].Actor, EPipeConnectionType::PCT_CONSUMER) : nullptr;
		if (Wrong == nullptr)
		{
			Fail(TEXT("refinery stands"));
			return;
		}
		WrongPipe = Wrong;
	});
	Pick(NearAt);
	Then(0.0, [this, Near] {
		Expect(Play->PipeOutlet == Near && FMath::IsNearlyEqual(Play->PipeCheck.Given, 120.0, 0.1), FString::Printf(TEXT("pump gives %.1f"), Play->PipeCheck.Given));
		AimAt(WrongPipe.IsValid() ? WrongPipe->GetConnectorLocation() : FVector::ZeroVector);
	});
	Then(1.0, [this] { Expect(Play->HudState().Placing == EPlacing::Blocked && Play->HudState().Reason.ToString().Contains(TEXT("쓰지 않는 유체")), TEXT("water into a refinery: ") + Play->HudState().Reason.ToString()); });
	Then(0.0, [this] {
		Remove(*GetWorld(), Loose);
		Give(0);
	});
	RefuseWay(TEXT("pipe without materials"), Inlet, TEXT("개"));
	Then(0.0, [this, Inlet, Away] {
		Give(500);
		Plan One;
		Placement Floor;
		Floor.Kind = Part::Floor;
		One.Placements.push_back(Floor);
		Loose = Build(*GetWorld(), Game, One, FTransform((-Away).Rotation(), Inlet + Away * 550.0 - FVector(0.0, 0.0, 50.0)), {}).Built;
		Expect(Loose.Num() == 1, TEXT("barrier stands"));
	});
	RefuseWay(TEXT("pipe in the way"), Inlet, TEXT("다른 건물"));
	Then(0.0, [this] { Remove(*GetWorld(), Loose); });
	Then(4.0, [this, Inlet] { AimAt(Inlet); });
	BreakBuild(TEXT("pipe"), false);
	Then(0.0, [this, Near] {
		Expect(!Near->IsConnected() && !PipeInlet->IsConnected(), TEXT("pipe ends are free after a broken build"));
		// 접합부의 나머지 두 끝은 이미 서로 이어져 있다.
		const FPart& Joint = Game.PartOf(Part::PipeJunction);
		const FTransform At(Near->GetConnectorLocation() + FVector(0.0, 0.0, 1500.0));
		AFGBuildable* Cross = AFGBuildableSubsystem::Get(GetWorld())->BeginSpawnBuildable(Joint.Class, At);
		Cross->FinishSpawning(At);
		TInlineComponentArray<UFGPipeConnectionComponent*> Ports(Cross);
		Ports[0]->SetConnection(Near.Get());
		const FPipeSide Side = SideOf(*Ports[1], Play->Game.PipeLift);
		const FPipeSupply Supply = SupplyOf(Side);
		Expect(Side.Ends.Contains(Ports.Last()) && Side.Makers.Num() == 1 && Side.Sources.size() == 1 && Supply.Items.Num() == 1 && FMath::IsNearlyEqual(Supply.PerMinute, 120.0, 0.1), FString::Printf(TEXT("junction reaches %d makers, %.1f"), Side.Makers.Num(), Supply.PerMinute));
		Ports[0]->ClearConnection();
		Cross->Destroy();
	});

	const auto Build = [this, Inlet](const TCHAR* Name, bool bShort) {
		Then(0.0, [this, Inlet] { AimAt(Inlet); });
		Then(1.0, [this, Name, bShort] {
			const FHudState Hud = Play->HudState();
			const FString Advice = Hud.Advice.ToString();
			Expect(Hud.Snap.ToString() == TEXT("분당 120 m³") && Advice.Contains(TEXT("분당 90 m³가 들어 30 m³가 남습니다")) && Advice.Contains(TEXT("펌프")) == bShort, FString::Printf(TEXT("%s shows %s, %s, %s %s, short %.2f"), Name, *Hud.Title.ToString(), *Hud.Snap.ToString(), *Advice, *Hud.Reason.ToString(), Play->PipeCheck.LiftShort));
			MineCost = Play->RoadCheck.Cost;
			StoodParts = TSet<AFGBuildable*>(AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef());
			Play->HandleMouse(EKeys::LeftMouseButton);
			CheckReturned(Name);
			Loose.Reset();
			int32 Poles = 0;
			double Off = 0.0;
			for (AFGBuildable* One : AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef())
			{
				if (StoodParts.Contains(One))
				{
					continue;
				}
				Loose.Add({One, One->GetClass(), One->GetBuiltWithRecipe(), One->GetActorTransform()});
			}
			for (const FBuiltPart& Stand : Loose)
			{
				const UFGConnectionComponent* Snap = Stand.Actor->IsA<AFGBuildablePole>() ? Stand.Actor->FindComponentByClass<UFGConnectionComponent>() : nullptr;
				if (Snap == nullptr)
				{
					continue;
				}
				++Poles;
				double Best = MAX_dbl;
				for (const FBuiltPart& Other : Loose)
				{
					const AFGBuildablePipeline* Pipe = Cast<AFGBuildablePipeline>(Other.Actor.Get());
					for (const UFGPipeConnectionComponentBase* End : {Pipe != nullptr ? Pipe->GetPipeConnection0() : nullptr, Pipe != nullptr ? Pipe->GetPipeConnection1() : nullptr})
					{
						Best = End != nullptr ? FMath::Min(Best, FVector::Dist(End->GetConnectorLocation(), Snap->GetComponentLocation())) : Best;
					}
				}
				Off = FMath::Max(Off, Best);
			}
			Expect((Poles > 0 || !bShort) && Off < 60.0, FString::Printf(TEXT("%s stands on %d supports, joints %.0f cm off"), Name, Poles, Off));
		});
	};
	OpenWay(EMenuPage::Mine, 0.0, TEXT("high pipe"));
	Pick(LowAt);
	Build(TEXT("high pipe"), true);
	Until(DrySeconds, [] { return false; }, [this, Low] {
		const double Most = WaterIn(Factories[0].Built).Y;
		Expect(Most == 0.0 && Low->IsConnected() && PipeInlet->IsConnected(), FString::Printf(TEXT("water that is too low brings %.2f m3"), Most));
		Remove(*GetWorld(), Loose);
	});
	Then(4.0, [this, Low] { Expect(!Low->IsConnected() && !PipeInlet->IsConnected(), TEXT("removed pipe frees both ends")); });
	Pick(NearAt);
	Build(TEXT("pipe"), false);
	SnapFrom(TEXT("pipe side"), (NearAt + Inlet) / 2.0 + FVector::CrossProduct(FVector::UpVector, Away) * 3500.0 + FVector(0.0, 0.0, 900.0), (NearAt + Inlet) / 2.0);
	SnapFrom(TEXT("pipe inlet"), Inlet + Away * 1800.0 + FVector::CrossProduct(FVector::UpVector, Away) * 900.0 + FVector(0.0, 0.0, 500.0), Inlet);
	Then(0.0, [this, Away] { AimYaw = Away.Rotation().Yaw; });
	RefuseWay(TEXT("joined pump without junctions"), NearAt, TEXT("먼저 해제해야 합니다"));
	CloseWay();
	// 물이 조금씩 오는 동안 멈춘 발전기가 차단기를 내린다. 플레이어처럼 물이 모인 뒤에 올린다.
	constexpr double EnoughWater = 15.0;
	Until(PumpSeconds, [this] { return WaterIn(Factories[0].Built).X >= EnoughWater; }, [this] {
		ResetFuses();
	});
	Until(PumpSeconds, [this] { return HasWater(); }, [this, Near, Low] {
		MeasureWater();
		CheckPipeSplices(*Near, *Low);
	});
}

void ACheckActor::ResetFuses()
{
	for (TActorIterator<AFGBuildableGeneratorFuel> Burner(GetWorld()); Burner; ++Burner)
	{
		UFGPowerCircuit* Circuit = Burner->GetPowerInfo()->GetPowerCircuit();
		if (Circuit != nullptr && Circuit->IsFuseTriggered())
		{
			Report(TEXT("the fuse is reset"));
			Circuit->ResetFuse();
		}
	}
}

void ACheckActor::SplicePipe(const FString& Name, const FVector& At, const FString& Told, const FString& Advice, bool bClean)
{
	Then(0.0, [this, At] { AimAt(At); });
	Then(1.0, [this, Name, Told, Advice, bClean] {
		const FHudState Hud = Play->HudState();
		const FString Shown = Hud.Advice.ToString();
		Expect(Hud.Placing == EPlacing::Ready && Hud.Snap.ToString().Contains(Told) && Shown.Contains(Advice) && !(bClean && Shown.Contains(TEXT("멈출 수"))), FString::Printf(TEXT("%s shows %s, %s, %s"), *Name, *Hud.Snap.ToString(), *Shown, *Hud.Reason.ToString()));
		const std::vector<ItemAmount> Cost = Play->RoadCheck.Cost;
		const std::vector<ItemAmount> Before = Play->Game.Owned(*Play->GetCharacter());
		Play->HandleMouse(EKeys::LeftMouseButton);
		const std::vector<ItemAmount> After = Play->Game.Owned(*Play->GetCharacter());
		const auto Off = std::count_if(Cost.begin(), Cost.end(), [&](const ItemAmount& One) { return Before[One.Item].Amount - After[One.Item].Amount != One.Amount; });
		Expect(Off == 0 && !Cost.empty() && !Play->RoadStart.IsSet(), Name + TEXT(" is built and spends what it shows"));
	});
}

void ACheckActor::CheckPipeSplices(UFGPipeConnectionComponent& Near, UFGPipeConnectionComponent& Low)
{
	using namespace PipeCheck;
	constexpr double Gap = 16.0;
	const TWeakObjectPtr<UFGPipeConnectionComponent> First = &Near;
	const TWeakObjectPtr<UFGPipeConnectionComponent> Bare = &Low;
	Add(TEXT("second-coal"), Factories[0].Request);
	FFactory& Twice = Factories.Last();
	Twice.Site = FTransform(Factories[0].Site.GetRotation(), Factories[0].Site.TransformPosition(FVector(0.0, -(Twice.Plan.WidthTiles * TileMeters + Gap) * 100.0, 0.0)));
	FBuildOutcome Outcome = Build(*GetWorld(), Game, Twice.Plan, Twice.Site, {});
	Twice.Built = MoveTemp(Outcome.Built);
	Expect(Outcome.bSucceeded, TEXT("second power stands ") + Outcome.Problem);
	Supply(Twice);
	const TWeakObjectPtr<UFGPipeConnectionComponent> Free = Twice.Pipes.IsEmpty() ? nullptr : Twice.Pipes[0].Port;
	Twice.Pipes.Reset();
	if (!Free.IsValid())
	{
		Fail(TEXT("second power has no open pipe"));
		return;
	}
	const double Over = SideOf(*Free, Play->Game.PipeLift).Top - Free->GetConnectorLocation().Z / 100.0;
	const TWeakObjectPtr<UFGPipeConnectionComponent> Second = PumpBelow(*Free, (Play->Game.PipeLift - Over - 1.5) * 100.0, Aside);
	if (!Second.IsValid())
	{
		return;
	}
	const FVector Away = Free->GetConnectorNormal().GetSafeNormal2D();
	const FVector NearAt = Near.GetConnectorLocation();
	const FVector LowAt = Low.GetConnectorLocation();
	const FVector SecondAt = Second->GetConnectorLocation();
	const FVector FreeAt = Free->GetConnectorLocation();
	const FVector FedAt = PipeInlet->GetConnectorLocation();
	const auto Pick = [this, Away](const TCHAR* Name, const FVector& At) {
		OpenWay(EMenuPage::Mine, 0.0, Name);
		Then(0.0, [this, Away] { AimYaw = Away.Rotation().Yaw; });
		ClickWay(Name, At, false);
		Then(0.0, [this, Away] { AimYaw = (-Away).Rotation().Yaw; });
	};
	Then(0.0, [this, Bare, Away] {
		AFGRecipeManager::Get(GetWorld())->AddAvailableRecipe(Play->Game.PartOf(Part::PipeJunction).Recipe);
		Give(500);
		Plan One;
		Placement Machine;
		Machine.Kind = Part::OilRefinery;
		Machine.Recipe = RecipeKind::CrudePlastic;
		One.Placements.push_back(Machine);
		Loose = Build(*GetWorld(), Game, One, FTransform(Bare->GetConnectorLocation() + Away * 6000.0 + FVector(0.0, 0.0, 6000.0)), {}).Built;
		UFGPipeConnectionComponent* Taker = Loose.Num() == 1 ? MouthOf(*Loose[0].Actor, EPipeConnectionType::PCT_CONSUMER) : nullptr;
		if (Taker != nullptr)
		{
			Bare->SetConnection(Taker);
		}
		Expect(Bare->IsConnected(), TEXT("low pump touches a machine without a pipe"));
	});
	Pick(TEXT("pump without a pipe"), LowAt);
	RefuseWay(TEXT("fork without room"), FreeAt, TEXT("접합부를 끼울 곧은 자리"));
	CloseWay();
	Then(0.0, [this, Bare] {
		Bare->ClearConnection();
		Remove(*GetWorld(), Loose);
	});
	Then(4.0, [] {});

	Pick(TEXT("joined pump"), NearAt);
	RefuseWay(TEXT("pump into its own pipe"), FedAt, TEXT("이미 이 출구와 이어진"));
	Then(1.0, [this, FreeAt] { AimAt(FreeAt); });
	BreakBuild(TEXT("pipe fork"), false);
	Then(0.0, [this, First, Free] {
		Expect(First->IsConnected() && PipeInlet->IsConnected() && !Free->IsConnected() && SideOf(*First, Play->Game.PipeLift).Ends.Contains(PipeInlet.Get()), TEXT("pipe is whole again after a broken fork"));
	});
	Pick(TEXT("joined pump again"), NearAt);
	SplicePipe(TEXT("pipe fork"), FreeAt, TEXT("분당 90 m³ · 접합부"), TEXT("60 m³까지 모자랄"));
	CloseWay();
	Then(0.0, [this, First, Free] {
		const FPipeSide Side = SideOf(*First, Play->Game.PipeLift);
		Expect(Side.Ends.Contains(PipeInlet.Get()) && Side.Ends.Contains(Free.Get()) && Side.Takers.Num() == 4, FString::Printf(TEXT("one pump reaches %d generators"), Side.Takers.Num()));
	});
	Pick(TEXT("second pump"), SecondAt);
	SplicePipe(TEXT("pipe join"), FreeAt, TEXT("접합부"), TEXT("입구에는 분당 60 m³가 들어 60 m³가 남습니다"), true);
	CloseWay();
	Then(0.0, [this, Second] {
		const FPipeSide Side = SideOf(*Second, Play->Game.PipeLift);
		Expect(Side.Takers.Num() == 4 && Side.Makers.Num() == 2, FString::Printf(TEXT("%d pumps reach %d generators"), Side.Makers.Num(), Side.Takers.Num()));
	});
	SnapFrom(TEXT("pipe junctions"), (NearAt + FreeAt) / 2.0 + Away * 3000.0 + FVector(0.0, 0.0, 3500.0), (NearAt + FreeAt) / 2.0);
	Until(PumpSeconds, [this] { return WaterIn(Factories[0].Built).X >= 15.0 && WaterIn(Factories[1].Built).X >= 15.0; }, [this] { ResetFuses(); });
	Until(PumpSeconds, [this] { return HasWater(); }, [this] { MeasureWater(); });
	Then(PumpSeconds, [this] {
		for (const FFactory& Factory : Factories)
		{
			Expect(WaterIn(Factory.Built).X > 1.0, FString::Printf(TEXT("%s still holds %.1f m3"), *Factory.Name, WaterIn(Factory.Built).X));
		}
		MeasureWater();
		UFGSaveSession::Get(GetWorld())->SaveGame(TEXT("fa_autotest_reload"), FOnSaveGameComplete::CreateWeakLambda(this, [this](bool bSaved, const FText&, void*) { bWasSaved = bSaved; }), nullptr);
	});
	Then(10.0, [this] { Expect(bWasSaved, TEXT("game saved")); });
}

void ACheckActor::StartPipeReloaded()
{
	using namespace PipeCheck;
	Then(5.0, [this] {
		int32 Pumps = 0;
		int32 Burners = 0;
		for (TActorIterator<AFGBuildableWaterPump> Pump(GetWorld()); Pump; ++Pump)
		{
			UFGPipeConnectionComponent* Mouth = nullptr;
			for (UFGPipeConnectionComponent* Port : TInlineComponentArray<UFGPipeConnectionComponent*>(*Pump))
			{
				Mouth = Port->GetPipeConnectionType() == EPipeConnectionType::PCT_PRODUCER && Port->IsConnected() ? Port : Mouth;
			}
			if (Mouth != nullptr)
			{
				++Pumps;
				Burners = SideOf(*Mouth, Game.PipeLift).Takers.Num();
			}
		}
		Expect(Pumps == 2 && Burners == 4, FString::Printf(TEXT("%d pumps reach %d generators after loading"), Pumps, Burners));
		// 시험용 발전기의 발전량은 저장되지 않는다.
		for (TActorIterator<AFGBuildableGenerator> One(GetWorld()); One; ++One)
		{
			if (!One->IsA<AFGBuildableGeneratorFuel>() || One->GetClass()->GetName().Contains(TEXT("Biomass")))
			{
				One->GetPowerInfo()->SetBaseProduction(10000.0f);
			}
		}
		ResetFuses();
	});
	Then(PumpSeconds, [this] {
		int32 Running = 0;
		for (TActorIterator<AFGBuildableGeneratorFuel> One(GetWorld()); One; ++One)
		{
			Running += One->GetRequiresSupplementalResource() && One->IsProducing() ? 1 : 0;
		}
		Expect(Running == 4, FString::Printf(TEXT("%d generators run after loading"), Running));
	});
}
