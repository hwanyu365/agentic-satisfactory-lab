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
	Pawn->TeleportTo(WaitAt, FRotator::ZeroRotator);
	Play = GetWorld()->SpawnActor<APlayActor>();
	Until(LoadSeconds, [this, WaitAt] {
		// 땅이 없는 동안에는 떨어진다.
		GetWorld()->GetFirstPlayerController()->GetPawn()->TeleportTo(WaitAt, FRotator::ZeroRotator);
		FVector Found;
		const FVector Out = FRotator(0.0, Heading, 0.0).Vector();
		return GroundAt(*GetWorld(), SiteAt, Found) && GroundAt(*GetWorld(), SiteAt - Out * Ahead, Found);
	}, [this] {
		// 화면을 처음 열 때 게임 자료를 읽는다.
		Play->OpenMenu();
		Play->HandleKey(EKeys::Escape, false);
		AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
		const FPart& Pipe = Play->Game.PartOf(Part::Pipe);
		for (const FPart& One : Play->Game.Parts)
		{
			if (One.IsValid() && One.Recipe != Pipe.Recipe && !Manager->IsRecipeAvailable(One.Recipe))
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
	RefuseWay(TEXT("joined pump"), NearAt, TEXT(""));
	CloseWay();
	// 물이 조금씩 오는 동안 멈춘 발전기가 차단기를 내린다. 플레이어처럼 물이 모인 뒤에 올린다.
	constexpr double EnoughWater = 15.0;
	Until(PumpSeconds, [this] { return WaterIn(Factories[0].Built).X >= EnoughWater; }, [this] {
		for (const FBuiltPart& One : Factories[0].Built)
		{
			const AFGBuildableGeneratorFuel* Burner = Cast<AFGBuildableGeneratorFuel>(One.Actor.Get());
			UFGPowerCircuit* Circuit = Burner != nullptr ? Burner->GetPowerInfo()->GetPowerCircuit() : nullptr;
			if (Circuit != nullptr && Circuit->IsFuseTriggered())
			{
				Report(TEXT("the fuse is reset"));
				Circuit->ResetFuse();
			}
		}
	});
	Until(PumpSeconds, [this] { return HasWater(); }, [this] { MeasureWater(); });
}
