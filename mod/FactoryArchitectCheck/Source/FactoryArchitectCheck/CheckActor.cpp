#include "CheckActor.h"

#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableConveyorLift.h"
#include "Buildables/FGBuildableGenerator.h"
#include "Buildables/FGBuildableFloodlight.h"
#include "Buildables/FGBuildableLightSource.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableManufacturerVariablePower.h"
#include "Buildables/FGBuildablePipeline.h"
#include "Buildables/FGBuildableStorage.h"
#include "Buildables/FGBuildableWidgetSign.h"
#include "Buildables/FGBuildableWire.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "FGBuildableSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGFactoryConnectionComponent.h"
#include "FGGameState.h"
#include "FGInventoryComponent.h"
#include "FGPowerConnectionComponent.h"
#include "FGPowerInfoComponent.h"
#include "FGSignTypes.h"
#include "FGTimeSubsystem.h"
#include "FGUnlockSubsystem.h"
#include "FGVertexAnimatedMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#include <algorithm>
#include <tuple>

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace
{
constexpr double SettleSeconds = 8.0;
// 새 세션의 시작 자리는 지도 경계 밖이라 캐릭터가 죽는다. 지도 안쪽이면서 땅이 닿지 않는 높이에 짓는다.
const FVector FirstSite(-100000.0, -200000.0, 60000.0);
constexpr double GapMeters = 60.0;
constexpr double RowMeters = 200.0;
constexpr int32 FactoriesPerRow = 8;
constexpr double HeartbeatSeconds = 5.0;
constexpr double WarmSeconds = 300.0;
constexpr double MeasureSeconds = 240.0;
// 이보다 느린 공장은 짧게 재면 한두 개 차이로 판정이 갈린다.
constexpr double SlowPerMinute = 10.0;
// 분배기 뒤쪽 줄은 앞 기계의 재고가 다 찬 뒤에야 제 속도가 난다.
constexpr double SlowWarmSeconds = 2700.0;
constexpr double SlowMeasureSeconds = 3600.0;
// 재료가 두 배인 모듈식 프레임은 7분에 한 번 나온다.
// 단계가 많아 앞 단계의 기계가 차례로 가득 차야 뒤가 쉬지 않는다.
constexpr double InsideWarmSeconds = 14400.0;
constexpr double InsideMeasureSeconds = 1800.0;
constexpr double DearWarmSeconds = 7200.0;
constexpr double DearMeasureSeconds = 1800.0;
constexpr float SpeedUp = 4.0f;
// 게임 설정이 허락하는 재료 배율 가운데 하나.
constexpr float DearParts = 2.0f;
constexpr double FrameSeconds = 1.0 / 60.0;
constexpr double PictureSeconds = 1.0;
constexpr float NoonSeconds = 12.0f * 3600.0f;

FVector ToWorld(const FTransform& Site, const Vector& Meters) { return Site.TransformPosition(FVector(Meters.X, Meters.Y, Meters.Z) * 100.0); }

template <typename T>
T* SpawnBuilding(UWorld& World, const TCHAR* Path, const FTransform& Transform)
{
	UClass* Class = LoadClass<T>(nullptr, Path);
	if (Class == nullptr)
	{
		return nullptr;
	}
	T* Building = Cast<T>(AFGBuildableSubsystem::Get(&World)->BeginSpawnBuildable(Class, Transform));
	if (Building != nullptr)
	{
		Building->FinishSpawning(Transform);
	}
	return Building;
}

UFGFactoryConnectionComponent* FreePort(const AActor& Building, EFactoryConnectionDirection Direction)
{
	TInlineComponentArray<UFGFactoryConnectionComponent*> Ports(&Building);
	for (UFGFactoryConnectionComponent* Port : Ports)
	{
		if (Port->GetDirection() == Direction && !Port->IsConnected())
		{
			return Port;
		}
	}
	return nullptr;
}
}

ACheckActor::ACheckActor()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ACheckActor::Then(double Wait, TFunction<void()> Run) { Steps.Add({Wait, MoveTemp(Run), nullptr}); }

void ACheckActor::Until(double Most, TFunction<bool()> Ready, TFunction<void()> Run) { Steps.Add({Most, MoveTemp(Run), MoveTemp(Ready)}); }

void ACheckActor::WaitFor(const FVector& At)
{
	// 땅이 없는 동안에는 떨어진다.
	GetWorld()->GetFirstPlayerController()->GetPawn()->TeleportTo(At, FRotator::ZeroRotator);
	// 게임은 보고 있는 카메라 주위의 땅만 불러온다.
	Camera->SetActorLocation(At);
}

void ACheckActor::Report(const FString& Line)
{
	Lines.Add(Line);
	Step(FString::Printf(TEXT("check %s"), *Line));
	FFileHelper::SaveStringArrayToFile(Lines, *(Folder / TEXT("result.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

void ACheckActor::Fail(const FString& Line)
{
	++Failures;
	Report(TEXT("FAIL ") + Line);
}

void ACheckActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (++Frames == 3)
	{
		RunningItems = ItemsOnJoinedBelts(*GetWorld());
	}
	const double Now = GetWorld()->GetTimeSeconds();
	APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (bFinished || Now < SettleSeconds || Controller == nullptr || (!bStarted && Controller->GetPawn() == nullptr))
	{
		return;
	}
	for (FFactory& Factory : Factories)
	{
		PourWater(Factory, DeltaSeconds);
		DrainFluid(Factory, DeltaSeconds);
	}
	Walk();
	Steer();
	if (Now >= NextHeartbeat)
	{
		NextHeartbeat = Now + HeartbeatSeconds;
		for (const FFactory& Factory : Factories)
		{
			Refill(Factory);
		}
		// 오래 데우면 출구의 상자가 차서 공장이 멈춘다.
		if (Scenario == TEXT("inside"))
		{
			for (FFactory& Factory : Factories)
			{
				for (const TWeakObjectPtr<AFGBuildableStorage>& Box : Factory.Outlets)
				{
					if (Box.IsValid())
					{
						Factory.Drained += Box->GetStorageInventory()->GetNumItems(Game.ProductOf(Factory.Request.Item));
						Box->GetStorageInventory()->Empty();
					}
				}
			}
		}
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("step %d of %d, %.0f s"), NextStep, Steps.Num(), Now), *(FPaths::ProjectSavedDir() / TEXT("FactoryArchitectCheck/heartbeat.txt")));
	}
	if (Camera != nullptr && Controller->GetViewTarget() != Camera)
	{
		Controller->SetViewTarget(Camera);
	}
	if (AFGTimeOfDaySubsystem* Clock = AFGTimeOfDaySubsystem::Get(GetWorld()))
	{
		Clock->SetDaySeconds(bNight ? 0.0f : NoonSeconds);
	}
	if (!bStarted)
	{
		bStarted = true;
		Start();
		Due = Now + (Steps.IsEmpty() ? 0.0 : Steps[0].Wait);
	}
	if (NextStep >= Steps.Num())
	{
		Finish();
		return;
	}
	if (Now >= Due || (Steps[NextStep].Ready && Steps[NextStep].Ready()))
	{
		// 실행 중에 단계가 더해지면 배열이 옮겨진다.
		const TFunction<void()> Run = Steps[NextStep++].Run;
		Run();
		Due = Now + (NextStep < Steps.Num() ? Steps[NextStep].Wait : 0.0);
	}
}

void ACheckActor::Start()
{
	Folder = FPaths::ProjectSavedDir() / TEXT("FactoryArchitectCheck");
	if (Scenario.EndsWith(TEXT("reloaded")))
	{
		// 게임을 다시 켠 뒤에도 앞부분의 결과에 이어 적는다.
		FFileHelper::LoadFileToStringArray(Lines, *(Folder / TEXT("result.txt")));
		Lines.RemoveAll([](const FString& Line) { return Line.StartsWith(TEXT("finished")); });
		Failures = Lines.FilterByPredicate([](const FString& Line) { return Line.StartsWith(TEXT("FAIL")); }).Num();
	}
	Report(FString::Printf(TEXT("scenario %s"), *Scenario));
	StartedAt = FPlatformTime::Seconds();
	StartedFrame = Frames;
	// 화면이 없으면 실제 시간을 기다리지 않는다. 배속과 달리 차와 기차의 물리 계산 간격이 커지지 않는다.
	if (!FApp::CanEverRender())
	{
		FApp::SetFixedDeltaTime(FrameSeconds);
		FApp::SetUseFixedTimeStep(true);
	}
	if (Scenario == TEXT("costs"))
	{
		GetWorld()->GetGameState<AFGGameState>()->SetPartsCostMultiplier(DearParts);
	}
	if (!LayoutMatches() || !Game.Load(*GetWorld()))
	{
		Fail(TEXT("game parts"));
		return;
	}
	for (const FPart& Part : Game.Parts)
	{
		KeepAlive.Add(Part.Recipe);
		KeepAlive.Add(Part.Class);
	}
	KeepAlive.Add(Game.PlatformTrack.Recipe);
	KeepAlive.Add(Game.PlatformTrack.Class);
	for (std::size_t Index = 0; Index < Game.Catalog.FasterBelts.size(); ++Index)
	{
		const FFasterBelt& Faster = Game.FasterBelts[static_cast<int32>(Index)];
		KeepAlive.Append({Faster.Belt.Recipe.Get(), Faster.Belt.Class.Get(), Faster.Lift.Recipe.Get(), Faster.Lift.Class.Get()});
		Game.Catalog.FasterBelts[Index].Unlocked = true;
	}
	for (const TSubclassOf<UFGRecipe>& Recipe : Game.Recipes)
	{
		KeepAlive.Add(Recipe);
	}
	for (const TSubclassOf<UFGItemDescriptor>& Item : Game.Items)
	{
		KeepAlive.Add(Item);
	}
	for (const TSubclassOf<UFGItemDescriptor>& Item : Game.Used)
	{
		KeepAlive.Add(Item);
	}
	// 새 세션이라 아무것도 해제되지 않았다. 해제 조건은 이 시험의 대상이 아니다.
	for (int32 Slot = 0; Slot < Game.Parts.Num(); ++Slot)
	{
		Game.Catalog.Unlocked[static_cast<std::size_t>(Slot)] = Game.Parts[Slot].IsValid();
	}
	for (std::size_t Index = 0; Index < RecipeCount; ++Index)
	{
		if (Game.Production[Index].DurationSeconds > 0.0)
		{
			Game.Catalog.Recipes[Index] = Game.Production[Index];
		}
		else
		{
			Fail(FString::Printf(TEXT("recipe %d is not usable"), static_cast<int32>(Index)));
		}
	}
	if (Scenario != TEXT("play"))
	{
		UnlockBoost();
	}
	Camera = GetWorld()->SpawnActor<ACameraActor>();
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);

	const auto Ask = [&](Product Item, int32 LineCount, std::size_t Style, std::size_t Shape, int32 Storeys, std::initializer_list<RecipeKind> Recipes = {}, std::initializer_list<RecipeKind> Boosted = {}, bool bParts = false) {
		Request One;
		One.Item = Item;
		One.MakesParts = bParts;
		for (const RecipeKind Recipe : Recipes)
		{
			One = WithRecipe(One, Recipe);
		}
		for (const RecipeKind Step : Boosted)
		{
			One = WithBoost(One, Step, true);
		}
		One.PerMinute = LineRateOf(One, Game.Catalog).value_or(0.0) * LineCount;
		One.Style = Style;
		One.Shape = Shape;
		One.Storeys = Storeys;
		FString Name = FString::Printf(TEXT("item%02d-lines%d-style%d-shape%d-storeys%d"), static_cast<int32>(Item), LineCount, static_cast<int32>(Style), static_cast<int32>(Shape), Storeys);
		for (const RecipeKind Recipe : One.Recipes)
		{
			Name += FString::Printf(TEXT("-recipe%d"), static_cast<int32>(Recipe));
		}
		for (const RecipeKind Step : One.Boosted)
		{
			Name += FString::Printf(TEXT("-boost%d"), static_cast<int32>(Step));
		}
		Name += bParts ? TEXT("-parts") : TEXT("");
		Add(Name, One);
	};
	if (Scenario == TEXT("looks"))
	{
		for (std::size_t Style = 0; Style < Styles().size(); ++Style)
		{
			for (std::size_t Shape = 0; Shape < Shapes().size(); ++Shape)
			{
				Ask(Product::IronPlate, Shape % 2 == 0 ? 3 : 4, Style, Shape, Shape == 0 ? 2 : 1);
			}
			Ask(Product::CoalPower, 2, Style, Style, 1);
			Ask(Product::FuelPower, 2, Style, Style, 1);
		}
		for (std::size_t Shape = 0; Shape < Shapes().size(); ++Shape)
		{
			if (Shapes()[Shape].Name == std::wstring_view(L"쌍둥이 탑"))
			{
				Ask(Product::IronPlate, 6, 0, Shape, 3);
			}
		}
		// 안의 모습이 다른 배치마다 하나씩: 제조기, 여러 층의 제조기, 레인마다 다른 원료, 부품까지 만드는 공장.
		Ask(Product::HeavyFrame, 2, 0, 0, 1);
		Ask(Product::AdaptiveControlUnit, 3, 0, 0, 3);
		Ask(Product::ReinforcedPlate, 4, 0, 0, 2, {RecipeKind::IronAlloyIngot});
		Ask(Product::ReinforcedPlate, 2, 0, 0, 1, {RecipeKind::StitchedPlate}, {}, true);
		for (const auto& [Name, Item, LineCount, Style, Storeys] : std::initializer_list<std::tuple<const TCHAR*, Product, int32, std::size_t, int32>>{{TEXT("aisle-plate"), Product::IronPlate, 4, 0, 1}, {TEXT("aisle-frame"), Product::HeavyFrame, 2, 3, 1}, {TEXT("aisle-encoder"), Product::NeuralProcessor, 1, 0, 1}, {TEXT("aisle-storeys"), Product::IronPlate, 6, 0, 3}})
		{
			Request One;
			One.Item = Item;
			One.PerMinute = LineRateOf(One, Game.Catalog).value_or(0.0) * LineCount * Storeys;
			One.Style = Style;
			One.Storeys = Storeys;
			One.Interior = 1;
			Add(Name, One);
		}
		// 앞의 모습이 다른 배치마다 하나씩: 벨트만, 벨트와 재료 여럿, 파이프와 폐기물, 여러 층.
		for (const auto& [Name, Item, LineCount, Style, Storeys, Facade] : std::initializer_list<std::tuple<const TCHAR*, Product, int32, std::size_t, int32, std::size_t>>{{TEXT("yard-plate"), Product::IronPlate, 4, 0, 1, 0}, {TEXT("yard-frame"), Product::HeavyFrame, 2, 3, 1, 4}, {TEXT("yard-nuclear"), Product::NuclearPower, 1, 1, 1, 0}, {TEXT("yard-storeys"), Product::IronPlate, 6, 2, 3, 2}})
		{
			Request One;
			One.Item = Item;
			One.PerMinute = LineRateOf(One, Game.Catalog).value_or(0.0) * LineCount * Storeys;
			One.Style = Style;
			One.Storeys = Storeys;
			One.Facade = Facade;
			One.Entrance = 1;
			Add(Name, One);
		}
		for (const auto& [Name, Item, LineCount, Style, Storeys, Facade] : std::initializer_list<std::tuple<const TCHAR*, Product, int32, std::size_t, int32, std::size_t>>{{TEXT("depot-frame"), Product::HeavyFrame, 2, 3, 1, 4}, {TEXT("depot-plate"), Product::IronPlate, 4, 0, 1, 0}})
		{
			Request One;
			One.Item = Item;
			One.PerMinute = LineRateOf(One, Game.Catalog).value_or(0.0) * LineCount * Storeys;
			One.Style = Style;
			One.Storeys = Storeys;
			One.Facade = Facade;
			One.Entrance = 2;
			Add(Name, One);
		}
		ShowAll();
		return;
	}
	if (Scenario == TEXT("machines"))
	{
		// 높거나 파이프가 드는 기계마다 하나씩.
		Ask(Product::NuclearPasta, 1, 0, 0, 1);
		Ask(Product::DarkMatterCrystal, 1, 1, 0, 1);
		Ask(Product::AiExpansionServer, 1, 2, 0, 1);
		Ask(Product::TimeCrystal, 2, 0, 0, 1);
		Ask(Product::Plastic, 2, 1, 0, 1);
		Ask(Product::CoolingSystem, 1, 2, 0, 1);
		Ask(Product::IronPlate, 3, 0, 0, 1, {RecipeKind::PureIronIngot});
		Ask(Product::Cable, 2, 1, 0, 1, {RecipeKind::LeachedCopperIngot});
		Ask(Product::FuelPower, 2, 0, 0, 1);
		Ask(Product::CoalPower, 2, 1, 0, 1);
		Ask(Product::NuclearPower, 1, 2, 3, 1);
		Ask(Product::PackagedWater, 4, 1, 0, 1);
		Ask(Product::Ficsonium, 1, 0, 0, 1);
		ShowAll();
		return;
	}
	if (Scenario == TEXT("costs"))
	{
		CheckCosts();
		// 기계마다 하나씩. 재료가 두 배라 느린 것이 섞인다.
		Ask(Product::IronPlate, 2, 0, 0, 1);
		Ask(Product::IronPlate, 4, 0, 0, 2);
		Ask(Product::Concrete, 2, 0, 0, 1);
		Ask(Product::SteelBeam, 2, 0, 0, 1);
		Ask(Product::ReinforcedPlate, 2, 0, 0, 1);
		Ask(Product::ReinforcedPlate, 2, 0, 0, 1, {RecipeKind::IronAlloyIngot});
		Ask(Product::ModularFrame, 1, 0, 0, 1);
		Ask(Product::Stator, 1, 0, 0, 1, {}, {}, true);
		Ask(Product::HeavyFrame, 1, 0, 0, 1);
		StartMeasuring(DearWarmSeconds, DearMeasureSeconds);
		Then(0.0, [this] {
			for (const FFactory& Factory : Factories)
			{
				CheckRefunds(Factory);
			}
		});
		return;
	}
	if (Scenario == TEXT("rates") || Scenario == TEXT("slow"))
	{
		const bool bSlow = Scenario == TEXT("slow");
		if (!bSlow)
		{
			CheckDigging();
		}
		const auto AskRate = [&](Product Item, int32 LineCount, std::size_t Style, std::size_t Shape, int32 Storeys, std::initializer_list<RecipeKind> Recipes = {}, std::initializer_list<RecipeKind> Boosted = {}, bool bParts = false) {
			Request One{Item};
			One.MakesParts = bParts;
			for (const RecipeKind Recipe : Recipes)
			{
				One = WithRecipe(One, Recipe);
			}
			for (const RecipeKind Step : Boosted)
			{
				One = WithBoost(One, Step, true);
			}
			if ((LineRateOf(One, Game.Catalog).value_or(0.0) * LineCount < SlowPerMinute) == bSlow)
			{
				Ask(Item, LineCount, Style, Shape, Storeys, Recipes, Boosted, bParts);
			}
		};
		for (std::size_t Item = 0; Item < ProductCount; ++Item)
		{
			if (MakesPower(static_cast<Product>(Item)))
			{
				continue;
			}
			AskRate(static_cast<Product>(Item), FMath::Min(2, MaxLinesOf({static_cast<Product>(Item)})), Item % Styles().size(), Item % Shapes().size(), 1);
		}
		AskRate(Product::IronPlate, 4, 0, 0, 2);
		AskRate(Product::IronPlate, 6, 0, 0, 3);
		AskRate(Product::Rotor, 2, 0, 0, 2);
		AskRate(Product::AiLimiter, 2, 0, 0, 2);
		// 기본 레시피에 없는 기계 순서마다 하나씩.
		AskRate(Product::Screw, 2, 0, 0, 1, {RecipeKind::IronAlloyIngot});
		AskRate(Product::Screw, 2, 0, 0, 1, {RecipeKind::CastScrew});
		AskRate(Product::SteelPipe, 2, 0, 0, 1, {RecipeKind::MoldedPipe});
		AskRate(Product::Cable, 2, 0, 0, 1, {RecipeKind::FusedWire});
		AskRate(Product::Cable, 4, 0, 0, 2, {RecipeKind::FusedWire});
		AskRate(Product::Concrete, 4, 0, 0, 2, {RecipeKind::FineConcrete});
		AskRate(Product::SteelBeam, 2, 0, 0, 1, {RecipeKind::AluminumBeam});
		AskRate(Product::ReinforcedPlate, 2, 0, 0, 1, {RecipeKind::CastScrew});
		AskRate(Product::ReinforcedPlate, 2, 0, 0, 1, {RecipeKind::AdheredPlate});
		// 레인마다 원료가 다른 배치: 두 칸 레인, 한 칸과 두 칸을 섞음, 조립기로 시작함, 셋째 레인의 기계가 하나임.
		AskRate(Product::ReinforcedPlate, 4, 0, 0, 2, {RecipeKind::IronAlloyIngot});
		AskRate(Product::ReinforcedPlate, 2, 0, 0, 1, {RecipeKind::SteelScrew});
		AskRate(Product::ReinforcedPlate, 2, 0, 0, 1, {RecipeKind::CoatedIronPlate});
		AskRate(Product::Rotor, 2, 0, 0, 1, {RecipeKind::AluminumRod, RecipeKind::CastScrew});
		AskRate(Product::ModularFrame, 2, 0, 0, 1, {RecipeKind::IronAlloyIngot, RecipeKind::AluminumRod});
		AskRate(Product::ModularFrame, 3, 0, 0, 3, {RecipeKind::IronAlloyIngot});
		AskRate(Product::HeavyFrame, 4, 0, 1, 2);
		AskRate(Product::AdaptiveControlUnit, 3, 0, 0, 3);
		for (const auto& [Item, Recipe] : std::initializer_list<std::pair<Product, RecipeKind>>{{Product::Computer, RecipeKind::CateriumComputer}, {Product::HeavyFrame, RecipeKind::EncasedHeavyFrame}, {Product::HeavyFrame, RecipeKind::FlexibleHeavyFrame}, {Product::Motor, RecipeKind::RigorMotor},
				 {Product::SmartPlating, RecipeKind::PlasticSmartPlating}, {Product::AutomatedWiring, RecipeKind::HighSpeedWiring}, {Product::VersatileFramework, RecipeKind::FlexibleFramework},
				 {Product::ElectromagneticControlRod, RecipeKind::ElectromagneticConnectionRod}, {Product::HighSpeedConnector, RecipeKind::SiliconConnector}, {Product::Supercomputer, RecipeKind::SuperStateComputer}, {Product::Supercomputer, RecipeKind::OverclockedSupercomputer}, {Product::RadioControlUnit, RecipeKind::RadioConnectionUnit}, {Product::RadioControlUnit, RecipeKind::RadioControlSystem}, {Product::TurboMotor, RecipeKind::ElectricTurboMotor}, {Product::TurboMotor, RecipeKind::PressureTurboMotor}})
		{
			AskRate(Item, 1, 0, 0, 1, {Recipe});
		}
		AskRate(Product::Computer, 2, 0, 0, 1, {}, {RecipeKind::Computer});
		AskRate(Product::NuclearPasta, 1, 0, 0, 1, {}, {RecipeKind::NuclearPasta});
		for (const RecipeKind Recipe : {RecipeKind::TurboDiamond, RecipeKind::PetroleumDiamond, RecipeKind::OilDiamond, RecipeKind::CloudyDiamond})
		{
			AskRate(Product::Diamond, 1, 0, 0, 1, {Recipe});
		}
		AskRate(Product::DarkMatterCrystal, 1, 0, 0, 1, {RecipeKind::DarkMatterTrap}, {RecipeKind::DarkMatterTrap});
		AskRate(Product::DarkMatterCrystal, 1, 0, 0, 1, {RecipeKind::DarkMatterCrystallization});
		AskRate(Product::CoolingSystem, 1, 0, 0, 1, {RecipeKind::CoolingDevice}, {RecipeKind::CoolingDevice});
		AskRate(Product::FusedFrame, 1, 0, 0, 1, {RecipeKind::HeatFusedFrame});
		AskRate(Product::Plastic, 1, 0, 0, 1, {RecipeKind::RecycledPlastic}, {RecipeKind::RecycledPlastic});
		AskRate(Product::Rubber, 4, 0, 0, 1, {RecipeKind::RecycledRubber});
		AskRate(Product::Plastic, 2, 0, 0, 1, {RecipeKind::CrudePlastic});
		AskRate(Product::Rubber, 1, 0, 0, 1, {RecipeKind::CrudeRubber}, {RecipeKind::CrudeRubber});
		AskRate(Product::AluminumScrap, 1, 0, 0, 1, {RecipeKind::ElectrodeScrap});
		AskRate(Product::AluminumScrap, 1, 0, 0, 1, {RecipeKind::InstantScrap});
		AskRate(Product::NonFissileUranium, 2, 0, 0, 1, {RecipeKind::FertileUranium});
		AskRate(Product::AiExpansionServer, 1, 0, 0, 1, {}, {RecipeKind::AiExpansionServer});
		// 유체가 들거나 층수의 한도가 품목의 기본 레시피와 다른 것.
		AskRate(Product::Concrete, 2, 0, 0, 1, {RecipeKind::WetConcrete});
		AskRate(Product::Fabric, 1, 0, 0, 1, {RecipeKind::PolyesterFabric});
		AskRate(Product::FicsiteIngot, 1, 0, 0, 1, {RecipeKind::AluminumFicsiteIngot});
		AskRate(Product::FicsiteIngot, 1, 0, 0, 1, {RecipeKind::CateriumFicsiteIngot});
		AskRate(Product::Diamond, 1, 0, 0, 1, {RecipeKind::PinkDiamond}, {RecipeKind::PinkDiamond});
		AskRate(Product::CopperSheet, 1, 0, 0, 1, {RecipeKind::SteamedCopperSheet});
		AskRate(Product::QuartzCrystal, 1, 0, 0, 1, {RecipeKind::PureQuartzCrystal});
		AskRate(Product::QuartzCrystal, 2, 0, 0, 1, {RecipeKind::PurifiedQuartz});
		AskRate(Product::Cable, 1, 0, 0, 1, {RecipeKind::CoatedCable});
		AskRate(Product::Silica, 1, 0, 0, 1, {RecipeKind::DistilledSilica});
		AskRate(Product::PlutoniumCell, 1, 0, 0, 1, {RecipeKind::InstantPlutoniumCell});
		AskRate(Product::Battery, 2, 0, 0, 2, {RecipeKind::ClassicBattery});
		AskRate(Product::UraniumCell, 1, 0, 0, 1, {RecipeKind::InfusedUraniumCell});
		AskRate(Product::IronPlate, 3, 0, 0, 1, {RecipeKind::PureIronIngot});
		AskRate(Product::Screw, 2, 0, 0, 1, {RecipeKind::PureIronIngot});
		AskRate(Product::Wire, 1, 0, 0, 1, {RecipeKind::PureCopperIngot});
		AskRate(Product::Quickwire, 1, 0, 0, 1, {RecipeKind::PureCateriumIngot});
		AskRate(Product::IronRod, 1, 0, 0, 1, {RecipeKind::LeachedIronIngot});
		AskRate(Product::Cable, 2, 0, 0, 1, {RecipeKind::LeachedCopperIngot});
		AskRate(Product::Quickwire, 1, 0, 0, 1, {RecipeKind::LeachedCateriumIngot});
		// 두 부품을 함께 만드는 레시피는 저마다 레인의 짝이 다르다.
		for (const auto& [Item, Recipe] : std::initializer_list<std::pair<Product, RecipeKind>>{{Product::ReinforcedPlate, RecipeKind::StitchedPlate}, {Product::ReinforcedPlate, RecipeKind::BoltedPlate}, {Product::Rotor, RecipeKind::CopperRotor}, {Product::Rotor, RecipeKind::SteelRotor}, {Product::ModularFrame, RecipeKind::BoltedFrame}, {Product::ModularFrame, RecipeKind::SteeledFrame},
				 {Product::Stator, RecipeKind::Stator}, {Product::Stator, RecipeKind::QuickwireStator}, {Product::EncasedBeam, RecipeKind::EncasedBeam}, {Product::EncasedBeam, RecipeKind::EncasedPipe}, {Product::AiLimiter, RecipeKind::AiLimiter}, {Product::AutomatedWiring, RecipeKind::AutomatedWiring}})
		{
			AskRate(Item, 1, 0, 0, 1, {Recipe}, {}, true);
		}
		AskRate(Product::Stator, 2, 0, 0, 2, {}, {}, true);
		// 유체와 고체가 나가는 길의 짝마다 하나씩.
		AskRate(Product::LiquidFuel, 2, 0, 0, 1, {RecipeKind::ResidualFuel});
		AskRate(Product::LiquidFuel, 1, 0, 0, 1, {RecipeKind::UnpackedFuel});
		AskRate(Product::TurboFuel, 1, 0, 0, 1, {RecipeKind::TurboBlendFuel}, {RecipeKind::TurboBlendFuel});
		AskRate(Product::PackagedWater, 4, 0, 0, 1);
		AskRate(Product::Biomass, 2, 0, 0, 1, {RecipeKind::WoodBiomass});
		AskRate(Product::Biomass, 1, 0, 0, 1, {RecipeKind::MyceliaBiomass});
		AskRate(Product::Water, 4, 0, 0, 1);
		AskRate(Product::TurboAmmo, 1, 0, 0, 1, {RecipeKind::PackagedTurboAmmo});
		AskRate(Product::ModularFrame, 1, 0, 0, 1, {RecipeKind::StitchedPlate});
		AskRate(Product::ModularFrame, 1, 0, 0, 1, {RecipeKind::SteeledFrame, RecipeKind::MoldedPipe}, {}, true);
		// 증폭할 수 있는 기계마다 하나씩, 마지막과 앞 단계를 섞는다.
		AskRate(Product::IronPlate, 2, 0, 0, 1, {}, {RecipeKind::IronPlate});
		AskRate(Product::IronPlate, 4, 0, 0, 2, {}, {RecipeKind::IronPlate, RecipeKind::IronIngot});
		AskRate(Product::SteelBeam, 2, 0, 0, 1, {}, {RecipeKind::SteelIngot});
		AskRate(Product::EncasedBeam, 2, 0, 0, 1, {}, {RecipeKind::EncasedBeam});
		AskRate(Product::Rotor, 2, 0, 0, 1, {}, {RecipeKind::Rotor, RecipeKind::Screw});
		const auto AskDeck = [&](const TCHAR* Name, Product Item, int32 LineCount, int32 Storeys) {
			Request One{Item};
			One.WithBuilding = false;
			One.Deck = true;
			One.Storeys = Storeys;
			One.PerMinute = LineRateOf(One, Game.Catalog).value_or(0.0) * LineCount;
			if ((One.PerMinute < SlowPerMinute) == bSlow)
			{
				Add(Name, One);
			}
		};
		AskDeck(TEXT("deck-concrete"), Product::Concrete, 4, 1);
		AskDeck(TEXT("deck-plate"), Product::IronPlate, 12, 3);
		AskDeck(TEXT("deck-screw"), Product::Screw, 4, 2);
		AskDeck(TEXT("deck-reinforced"), Product::ReinforcedPlate, 4, 2);
		AskDeck(TEXT("deck-computer"), Product::Computer, 3, 3);
		AskDeck(TEXT("deck-rubber"), Product::Rubber, 2, 1);
		StartMeasuring(bSlow ? SlowWarmSeconds : WarmSeconds, bSlow ? SlowMeasureSeconds : MeasureSeconds);
		return;
	}
	if (Scenario == TEXT("inside"))
	{
		const auto AskInside = [&](const TCHAR* Name, Product Item, double PerMinute, int32 Steps, int32 Storeys, std::size_t Interior = 0) {
			Request One{Item, PerMinute};
			One.InsideSteps = Steps;
			One.Storeys = Storeys;
			One.Interior = Interior;
			Add(Name, One);
		};
		StartInsideMenu();
		AskInside(TEXT("smart-ore-1f"), Product::SmartPlating, 4.0, 4, 1, 1);
		AskInside(TEXT("smart-ore-2f"), Product::SmartPlating, 4.0, 4, 2);
		AskInside(TEXT("smart-ore-3f"), Product::SmartPlating, 4.0, 4, 3);
		// 재료가 둘, 주조소, 낮게 짓는 것.
		AskInside(TEXT("motor-ore"), Product::Motor, 5.0, 9, 3);
		AskInside(TEXT("beam-ore"), Product::EncasedBeam, 6.0, 9, 2);
		AskInside(TEXT("plate-ore"), Product::IronPlate, 60.0, 2, 3);
		AskInside(TEXT("computer-parts"), Product::Computer, 2.5, 1, 1);
		for (const FFactory& Factory : Factories)
		{
			const auto Lifts = std::count_if(Factory.Plan.Placements.begin(), Factory.Plan.Placements.end(), [](const Placement& One) { return One.Kind == Part::Lift; });
			const auto Turned = std::count_if(Factory.Plan.Placements.begin(), Factory.Plan.Placements.end(), [](const Placement& One) { return One.Leaves.has_value(); });
			Report(FString::Printf(TEXT("%s storeys %d tiles %d (%d x %d) belt grade %d inlets %d lifts %d turned %d"), *Factory.Name, Factory.Plan.Storeys, Factory.Plan.DepthTiles * Factory.Plan.WidthTiles, Factory.Plan.DepthTiles, Factory.Plan.WidthTiles, static_cast<int32>(Factory.Plan.BeltGrade), static_cast<int32>(Factory.Plan.Raws.size()), static_cast<int32>(Lifts), static_cast<int32>(Turned)));
		}
		for (int32 Index = 1; Index < 3 && Factories.Num() > 2; ++Index)
		{
			const auto TilesOf = [&](int32 Order) { return Factories[Order].Plan.DepthTiles * Factories[Order].Plan.WidthTiles; };
			Expect(TilesOf(Index) < TilesOf(Index - 1), FString::Printf(TEXT("%s takes less land than one storey lower"), *Factories[Index].Name));
		}
		// 생산량까지 재면 데우는 시간이 길어 화면을 그리는 게임은 시간 한도를 넘는다.
		FString Wanted;
		if (FParse::Value(FCommandLine::Get(), TEXT("ArchitectPhotos="), Wanted, false))
		{
			ShowAll();
			return;
		}
		StartMeasuring(InsideWarmSeconds, InsideMeasureSeconds);
		Then(0.0, [this] {
			for (const FFactory& Factory : Factories)
			{
				CheckRefunds(Factory);
				Photograph(Factory);
			}
		});
		return;
	}
	if (Scenario == TEXT("roads"))
	{
		StartRoads();
		return;
	}
	if (Scenario == TEXT("crossing"))
	{
		StartCrossing();
		return;
	}
	if (Scenario == TEXT("fork"))
	{
		StartForks();
		return;
	}
	if (Scenario == TEXT("play"))
	{
		StartPlay();
		return;
	}
	if (Scenario == TEXT("reload") || Scenario == TEXT("nomod"))
	{
		StartReload();
		return;
	}
	if (Scenario == TEXT("pipe-reloaded"))
	{
		StartPipeReloaded();
		return;
	}
	if (Scenario == TEXT("facades"))
	{
		StartFacades();
		return;
	}
	if (Scenario == TEXT("reuse"))
	{
		StartReuse();
		return;
	}
	if (Scenario == TEXT("store"))
	{
		StartStore();
		return;
	}
	if (Scenario == TEXT("bundle"))
	{
		StartBundles();
		return;
	}
	if (Scenario == TEXT("bundle-reloaded"))
	{
		StartBundlesReloaded();
		return;
	}
	if (Scenario == TEXT("mine-reloaded"))
	{
		StartMineReloaded();
		return;
	}
	if (Scenario.EndsWith(TEXT("reloaded")))
	{
		StartReloaded();
		return;
	}
	if (Scenario == TEXT("first"))
	{
		StartFirst();
		return;
	}
	if (Scenario == TEXT("mine"))
	{
		StartMine();
		return;
	}
	if (Scenario == TEXT("chain"))
	{
		StartChain();
		return;
	}
	if (Scenario == TEXT("pipe"))
	{
		StartPipe();
		return;
	}
	if (Scenario == TEXT("dock"))
	{
		StartDocks();
		return;
	}
	if (Scenario == TEXT("wire"))
	{
		StartWire();
		return;
	}
	if (Scenario == TEXT("yard"))
	{
		StartYards();
		return;
	}
	if (Scenario == TEXT("drive"))
	{
		StartDrive();
		return;
	}
	if (Scenario == TEXT("ways"))
	{
		StartWays();
		return;
	}
	if (Scenario == TEXT("station"))
	{
		StartStations();
		return;
	}
	if (Scenario == TEXT("signals"))
	{
		StartSignals();
		return;
	}
	if (Scenario == TEXT("forksignals"))
	{
		StartForkSignals();
		return;
	}
	if (Scenario == TEXT("rails"))
	{
		StartRails();
		return;
	}
	if (Scenario == TEXT("power"))
	{
		StartPower();
		return;
	}
	Fail(TEXT("unknown scenario"));
}

void ACheckActor::Add(const FString& Name, const Request& Request)
{
	std::vector<ItemAmount> Plenty;
	for (int32 Index = 0; Index < Game.Items.Num(); ++Index)
	{
		Plenty.push_back({static_cast<ItemId>(Index), MAX_int32 / 2});
	}
	const PlanResult Result = MakePlan(Request, Game.Catalog, Plenty);
	const Plan* Bare = std::get_if<Plan>(&Result);
	if (Bare == nullptr)
	{
		Fail(Name + TEXT(" no plan"));
		return;
	}
	FFactory Factory;
	Factory.Name = Name;
	Factory.Request = Request;
	Factory.Plan = Decorate(*Bare, Request, Game.Catalog, Plenty, 0);
	if (Factories.Num() % FactoriesPerRow == 0)
	{
		Offset = 0.0;
	}
	Factory.Site = FTransform(FirstSite + FVector(Factories.Num() / FactoriesPerRow * RowMeters, Offset, 0.0) * 100.0);
	Offset += Factory.Plan.WidthTiles * TileMeters + GapMeters;
	Factories.Add(MoveTemp(Factory));
}

void ACheckActor::BuildAll()
{
	for (FFactory& Factory : Factories)
	{
		FBuildOutcome Outcome = Build(*GetWorld(), Game, Factory.Plan, Factory.Site, {}, Factory.Name);
		Factory.Built = MoveTemp(Outcome.Built);
		if (!Outcome.bSucceeded)
		{
			Fail(Factory.Name + TEXT(" build: ") + Outcome.Problem);
			continue;
		}
		Supply(Factory);
	}
	if (APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn(); Pawn != nullptr && !Factories.IsEmpty())
	{
		Pawn->SetCanBeDamaged(false);
		Pawn->TeleportTo(Factories[0].Site.TransformPosition(FVector(300.0, 300.0, 250.0)), FRotator::ZeroRotator);
	}
	Report(FString::Printf(TEXT("built %d factories"), Factories.Num()));
}

TSubclassOf<UFGItemDescriptor> ACheckActor::RawInto(const FFactory& Factory, const AFGBuildableConveyorBelt& Belt) const
{
	// 원료가 여럿인 공장은 왼쪽 입구부터 층수만큼씩 번갈아 받는다.
	std::vector<double> Inlets;
	for (const Connection& Link : Factory.Plan.Connections)
	{
		if (Link.Kind == Part::Belt && !Link.From.Placement)
		{
			Inlets.push_back(Link.From.Position.Y);
		}
	}
	const double Y = Factory.Site.InverseTransformPosition(Belt.GetConnection0()->GetComponentLocation()).Y / 100.0;
	const auto Order = std::count_if(Inlets.begin(), Inlets.end(), [&](double Inlet) { return Inlet < Y - 0.5; });
	// 유체는 재료의 맨 뒤에 있고 벨트로 오지 않는다.
	const auto Solids = std::count_if(Factory.Plan.Raws.begin(), Factory.Plan.Raws.end(), [](const RawFlow& Raw) { return !IsFluid(Raw); });
	const RawFlow& Raw = Factory.Plan.Raws[static_cast<std::size_t>(Order / Factory.Plan.RepeatedStoreys % Solids)];
	return Game.InputOf(Raw.Recipe, Raw.Input);
}

void ACheckActor::Supply(FFactory& Factory)
{
	UWorld& World = *GetWorld();
	const FVector Hidden = Factory.Site.GetLocation() - FVector(0.0, 0.0, 3000.0);
	int32 Belts = 0;
	for (const FBuiltPart& Part : Factory.Built)
	{
		AFGBuildableConveyorBelt* Belt = Cast<AFGBuildableConveyorBelt>(Part.Actor.Get());
		if (Belt == nullptr || (Belt->GetConnection0()->IsConnected() && Belt->GetConnection1()->IsConnected()))
		{
			continue;
		}
		const bool bInlet = !Belt->GetConnection0()->IsConnected();
		AFGBuildableStorage* Box = SpawnBuilding<AFGBuildableStorage>(World, TEXT("/Game/FactoryGame/Buildable/Factory/StorageContainerMk1/Build_StorageContainerMk1.Build_StorageContainerMk1_C"), FTransform(Hidden + FVector(++Belts * 1200.0, 0.0, 0.0)));
		UFGFactoryConnectionComponent* Port = Box != nullptr ? FreePort(*Box, bInlet ? EFactoryConnectionDirection::FCD_OUTPUT : EFactoryConnectionDirection::FCD_INPUT) : nullptr;
		if (Port == nullptr)
		{
			Fail(Factory.Name + TEXT(" storage"));
			continue;
		}
		if (bInlet)
		{
			const TSubclassOf<UFGItemDescriptor> Item = RawInto(Factory, *Belt);
			Factory.Inlets.Add({Box, Item});
			Port->SetConnection(Belt->GetConnection0());
		}
		else
		{
			Belt->GetConnection1()->SetConnection(Port);
			Factory.Outlets.Add(Box);
		}
	}

	Refill(Factory);
	FindPipes(Factory);
	if (!MakesPower(Factory.Request.Item))
	{
		PowerUp(Factory);
	}
}

void ACheckActor::PowerUp(const FFactory& Factory)
{
	AFGBuildable* Pole = nullptr;
	const FVector PoleAt = ToWorld(Factory.Site, Factory.Plan.Placements[Factory.Plan.ExternalPowerPole].Position);
	for (const FBuiltPart& Part : Factory.Built)
	{
		if (Part.Class == Game.PartOf(FactoryArchitect::Part::PowerPole).Class && Part.Transform.GetLocation().Equals(PoleAt, 5.0))
		{
			Pole = Part.Actor.Get();
		}
	}
	UFGPowerConnectionComponent* Target = Pole != nullptr ? Pole->FindComponentByClass<UFGPowerConnectionComponent>() : nullptr;
	if (Target == nullptr || !GivePower(*Target))
	{
		Fail(Factory.Name + TEXT(" power"));
	}
}

// 땅속에 숨긴 발전기에 전선으로 잇는다.
bool ACheckActor::GivePower(UFGPowerConnectionComponent& Target, double Megawatts)
{
	UWorld& World = *GetWorld();
	const FTransform At(Target.GetComponentLocation());
	AFGBuildableGenerator* Generator = SpawnBuilding<AFGBuildableGenerator>(World, TEXT("/Game/FactoryGame/Buildable/Factory/GeneratorBiomass/Build_GeneratorBiomass_Automated.Build_GeneratorBiomass_Automated_C"), FTransform(At.GetLocation() - FVector(0.0, 0.0, 3500.0)));
	UFGPowerConnectionComponent* Source = Generator != nullptr ? Generator->FindComponentByClass<UFGPowerConnectionComponent>() : nullptr;
	AFGBuildableWire* Wire = Source != nullptr ? Cast<AFGBuildableWire>(AFGBuildableSubsystem::Get(&World)->BeginSpawnBuildable(Game.PartOf(FactoryArchitect::Part::PowerLine).Class, At)) : nullptr;
	if (Wire == nullptr || Source->GetPowerInfo() == nullptr)
	{
		return false;
	}
	const bool bWired = Wire->Connect(Source, &Target);
	Wire->FinishSpawning(At);
	Source->GetPowerInfo()->SetBaseProduction(static_cast<float>(Megawatts));
	return bWired;
}

void ACheckActor::Refill(const FFactory& Factory) const
{
	for (const FInlet& Inlet : Factory.Inlets)
	{
		if (!Inlet.Box.IsValid())
		{
			continue;
		}
		UFGInventoryComponent* Inventory = Inlet.Box->GetStorageInventory();
		const int32 Stack = UFGItemDescriptor::GetStackSize(Inlet.Item);
		for (int32 Room = Inventory->GetSizeLinear() * Stack - Inventory->GetNumItems(Inlet.Item); Room > 0; Room -= Stack)
		{
			Inventory->AddStack(FInventoryStack(FMath::Min(Room, Stack), Inlet.Item), true);
		}
	}
}

int32 ACheckActor::MadeBy(const FFactory& Factory) const
{
	const TSubclassOf<UFGItemDescriptor> Item = MakesPower(Factory.Request.Item) ? Game.WasteOf(Factory.Request) : MakesFluid(Factory.Request.Item) ? Game.ByproductOf(Factory.Request) : Game.ProductOf(Factory.Request.Item);
	int32 Made = 0;
	for (const TWeakObjectPtr<AFGBuildableStorage>& Box : Factory.Outlets)
	{
		Made += Box.IsValid() ? Box->GetStorageInventory()->GetNumItems(Item) : 0;
	}
	return Made + Factory.Drained + PlatesEaten();
}

void ACheckActor::StartMeasuring(double Warm, double Measure)
{
	Then(0.0, [this] {
		BuildAll();
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), SpeedUp);
	});
	const FVector Eye = Factories.IsEmpty() ? FirstSite : Factories[0].Site.TransformPosition(FVector(-6000.0, -4000.0, 4000.0));
	Camera->SetActorLocationAndRotation(Eye, FRotator(-20.0, 45.0, 0.0));
	Then(Warm, [this] {
		MeasuredFrom = GetWorld()->GetTimeSeconds();
		for (FFactory& Factory : Factories)
		{
			Factory.MadeBefore = MadeBy(Factory);
			Factory.FluidTaken = 0.0;
		}
	});
	Then(Measure, [this] { MeasureRates(); });
}

// 배율이 걸리지 않으면 뒤의 생산량은 보통 게임과 같아 아무것도 가리지 못한다.
void ACheckActor::CheckCosts()
{
	// 게임은 이 태그가 붙은 레시피에만 배율을 건다. 포장과 포장 풀기에는 없다.
	const FGameplayTag Dear = FGameplayTag::RequestGameplayTag(TEXT("Recipe.Part"), false);
	int32 Seen = 0;
	int32 Doubled = 0;
	int32 Wrong = 0;
	for (std::size_t Index = 0; Index < RecipeCount; ++Index)
	{
		if (Generates(FactsOf(static_cast<RecipeKind>(Index)).Machine) || !Game.Recipes[Index])
		{
			continue;
		}
		++Seen;
		const TArray<FItemAmount> In = Game.Recipes[Index].GetDefaultObject()->GetIngredients();
		const FItemAmount* Solid = In.FindByPredicate([](const FItemAmount& One) { return UFGItemDescriptor::GetForm(One.ItemClass) == EResourceForm::RF_SOLID; });
		const double Plain = Solid != nullptr ? Solid->Amount : In.IsEmpty() ? 0.0 : In[0].Amount / 1000.0;
		const double Times = UFGRecipe::GetAllGameplayTags(Game.Recipes[Index]).HasTag(Dear) ? DearParts : 1.0;
		Doubled += Times > 1.0 ? 1 : 0;
		if (Game.Production[Index].InputPerCycle != Plain * Times)
		{
			++Wrong;
			Report(FString::Printf(TEXT("  %s takes %.1f, not %.1f"), *Game.Recipes[Index]->GetName(), Game.Production[Index].InputPerCycle, Plain * Times));
		}
	}
	const FString Line = FString::Printf(TEXT("%d of %d recipes take twice as much, %d off"), Doubled, Seen, Wrong);
	Doubled > 0 && Wrong == 0 ? Report(TEXT("ok ") + Line) : Fail(Line);
}

void ACheckActor::MeasureRates()
{
	const double Minutes = (GetWorld()->GetTimeSeconds() - MeasuredFrom) / 60.0;
	for (const FFactory& Factory : Factories)
	{
		if (MakesPower(Factory.Request.Item))
		{
			MeasurePower(Factory);
			continue;
		}
		const double Wanted = Factory.Plan.MaxPerMinute;
		const bool bFluid = MakesFluid(Factory.Request.Item);
		const double Belted = (MadeBy(Factory) - Factory.MadeBefore) / Minutes;
		const double Piped = Factory.FluidTaken / Minutes;
		const double Rate = bFluid ? Piped : Belted;
		int32 Idle = 0;
		TMap<UClass*, int32> Recipes;
		for (const Placement& One : Factory.Plan.Placements)
		{
			if (One.Recipe && One.Kind != Part::Sign && !Generates(One.Kind))
			{
				++Recipes.FindOrAdd(Game.Recipes[static_cast<std::size_t>(*One.Recipe)]);
			}
		}
		for (const FBuiltPart& Part : Factory.Built)
		{
			if (const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Part.Actor.Get()))
			{
				Idle += Machine->GetProductivity() < 0.01f ? 1 : 0;
				--Recipes.FindOrAdd(Machine->GetCurrentRecipe());
			}
		}
		for (const TPair<UClass*, int32>& One : Recipes)
		{
			if (One.Value != 0)
			{
				Fail(FString::Printf(TEXT("%s recipe %s is off by %d machines"), *Factory.Name, *GetNameSafe(One.Key), One.Value));
			}
		}
		// 재는 구간의 양 끝에서 줄마다 한 묶음씩 어긋날 수 있다. 구간은 정한 시간보다 한 프레임쯤 길어 딱 한 묶음이 한도를 조금 넘는다.
		constexpr double FrameSlack = 0.001;
		const RecipeKind Last = RecipeOf(Factory.Request);
		const double Batch = Game.Production[static_cast<std::size_t>(Last)].OutputPerCycle * (IsBoosted(Factory.Request, Last) ? Game.Catalog.Boosts[static_cast<std::size_t>(FactsOf(Last).Machine)].Output : 1.0);
		const double Slack = FMath::Max(Wanted * 0.03, Factory.Plan.Lines * Batch * (1.0 + FrameSlack) / Minutes);
		const FString Line = FString::Printf(TEXT("%s rate %.2f wanted %.2f idle machines %d"), *Factory.Name, Rate, Wanted, Idle);
		if (FMath::Abs(Rate - Wanted) > Slack || Idle > 0)
		{
			Fail(Line);
		}
		else
		{
			Report(TEXT("ok ") + Line);
		}
		if (FactsOf(Last).GivesByproduct)
		{
			const double SecondBatch = Game.Production[static_cast<std::size_t>(Last)].ByproductPerCycle * (IsBoosted(Factory.Request, Last) ? Game.Catalog.Boosts[static_cast<std::size_t>(FactsOf(Last).Machine)].Output : 1.0);
			const double Taken = bFluid ? Belted : Piped;
			const double Planned = Factory.Plan.ByproductPerMinute;
			Expect(FMath::Abs(Taken - Planned) <= FMath::Max(Planned * 0.03, Factory.Plan.Lines * SecondBatch * (1.0 + FrameSlack) / Minutes), FString::Printf(TEXT("%s gives %.2f of the byproduct, wanted %.2f"), *Factory.Name, Taken, Planned));
		}
		CheckPower(Factory);
		CheckUnits(Factory);
		CheckBoost(Factory);
	}
}

// 연구 조건은 이 시험의 대상이 아니다.
void ACheckActor::UnlockBoost()
{
	const FBoolProperty* Unlocked = FindFProperty<FBoolProperty>(AFGUnlockSubsystem::StaticClass(), TEXT("mIsBuildingProductionBoostUnlocked"));
	AFGUnlockSubsystem* Unlocks = AFGUnlockSubsystem::Get(GetWorld());
	if (Unlocked == nullptr || Unlocks == nullptr)
	{
		Fail(TEXT("production boost cannot be unlocked"));
		return;
	}
	Unlocked->SetPropertyValue_InContainer(Unlocks, true);
	Game.Catalog.BoostUnlocked = true;
}

int32 ACheckActor::ShardsIn(AFGBuildable& Building, const FGameParts& Parts)
{
	int32 Shards = 0;
	TArray<FInventoryStack> Back;
	IFGDismantleInterface::Execute_GetDismantleRefund(&Building, Back, false);
	for (const FInventoryStack& Stack : Back)
	{
		Shards += Stack.Item.GetItemClass() == Parts.Items[static_cast<int32>(Parts.Catalog.BoostItem)] ? Stack.NumItems : 0;
	}
	return Shards;
}

void ACheckActor::CheckBoost(const FFactory& Factory)
{
	int32 Shards = 0;
	int32 Boosted = 0;
	double Megawatts = 0.0;
	for (const FBuiltPart& Part : Factory.Built)
	{
		if (AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Part.Actor.Get()))
		{
			Shards += ShardsIn(*Machine, Game);
			Boosted += Machine->GetCurrentProductionBoost() > 1.5f ? 1 : 0;
			const AFGBuildableManufacturerVariablePower* Changing = Cast<AFGBuildableManufacturerVariablePower>(Machine);
			Megawatts += Changing != nullptr ? Changing->GetMaxPowerConsumption() : Machine->GetProducingPowerConsumption();
		}
	}
	double Wanted = Factory.Plan.MaxMegawatts;
	int32 Machines = 0;
	for (const Placement& One : Factory.Plan.Placements)
	{
		Wanted -= One.Kind == Part::CeilingLight ? Game.Catalog.LightMegawatts : One.Kind == Part::Floodlight ? Game.Catalog.FloodlightMegawatts : 0.0;
		Machines += One.Shards > 0 ? 1 : 0;
	}
	const bool bAsked = !Factory.Request.Boosted.empty();
	const bool bGood = Shards == Factory.Plan.Shards && Boosted == Machines && FMath::IsNearlyEqual(Megawatts, Wanted, 0.1) && bAsked == (Shards > 0);
	const FString Line = FString::Printf(TEXT("%s somersloops %d planned %d, boosted machines %d planned %d, %.1f MW planned %.1f"), *Factory.Name, Shards, Factory.Plan.Shards, Boosted, Machines, Megawatts, Wanted);
	bGood ? Report(TEXT("ok ") + Line) : Fail(Line);
}

void ACheckActor::CheckSign(const FFactory& Factory)
{
	int32 Signs = 0;
	for (const FBuiltPart& One : Factory.Built)
	{
		const AFGBuildableWidgetSign* Sign = Cast<AFGBuildableWidgetSign>(One.Actor.Get());
		if (Sign == nullptr)
		{
			continue;
		}
		++Signs;
		FPrefabSignData Data;
		Sign->GetSignPrefabData(Data);
		const UClass* Layout = Data.PrefabLayout.LoadSynchronous();
		const UFGSignPrefabWidget* Look = Layout != nullptr ? Layout->GetDefaultObject<UFGSignPrefabWidget>() : nullptr;
		const FString* Written = Data.TextElementData.Find(TEXT("Name"));
		const bool bName = Look != nullptr && Look->GetCachedBoundTextElements().Contains(TEXT("Name")) && Written != nullptr && !Written->IsEmpty();
		const bool bIcon = Look != nullptr && Look->bContainsIcon && Data.IconElementData.Contains(TEXT("Icon"));
		const FString Line = FString::Printf(TEXT("%s sign %s name '%s' shown %d icon shown %d"), *Factory.Name, *GetNameSafe(Layout), Written != nullptr ? **Written : TEXT(""), bName, bIcon);
		bName && bIcon ? Report(TEXT("ok ") + Line) : Fail(Line);
	}
	const std::vector<Placement>& Parts = Factory.Plan.Placements;
	const int32 PortSigns = static_cast<int32>(std::count_if(Parts.begin(), Parts.end(), [](const Placement& One) { return One.Kind == Part::InletSign || One.Kind == Part::OutletSign; }));
	if (Signs != 1 + PortSigns)
	{
		Fail(FString::Printf(TEXT("%s signs %d"), *Factory.Name, Signs));
	}
}

// 길이로 재료를 세는 부품은 게임이 해체할 때 돌려주는 몫과 받은 몫이 같아야 한다.
void ACheckActor::CheckUnits(const FFactory& Factory)
{
	const TSubclassOf<AFGBuildable> BeltClass = Game.BeltOf(Factory.Plan.BeltGrade).Class;
	const TSubclassOf<AFGBuildable> LiftClass = Game.LiftOf(Factory.Plan.BeltGrade).Class;
	int32 OtherGrade = 0;
	int32 RealBelts = 0;
	int32 RealWires = 0;
	int32 RealLifts = 0;
	int32 RealPipes = 0;
	for (const FBuiltPart& One : Factory.Built)
	{
		if (const AFGBuildableConveyorBelt* Belt = Cast<AFGBuildableConveyorBelt>(One.Actor.Get()))
		{
			RealBelts += Belt->GetDismantleRefundReturnsMultiplier();
			OtherGrade += Belt->GetClass() == BeltClass ? 0 : 1;
		}
		else if (const AFGBuildableConveyorLift* Lift = Cast<AFGBuildableConveyorLift>(One.Actor.Get()))
		{
			RealLifts += Lift->GetDismantleRefundReturnsMultiplier();
			OtherGrade += Lift->GetClass() == LiftClass ? 0 : 1;
		}
		else if (const AFGBuildableWire* Wire = Cast<AFGBuildableWire>(One.Actor.Get()))
		{
			RealWires += Wire->GetDismantleRefundReturnsMultiplier();
		}
		else if (const AFGBuildablePipeline* Pipe = Cast<AFGBuildablePipeline>(One.Actor.Get()))
		{
			RealPipes += Pipe->GetDismantleRefundReturnsMultiplier();
		}
	}
	const auto Compare = [&](const TCHAR* Name, int32 Real, int32 Planned) {
		const FString Line = FString::Printf(TEXT("%s %s units %d planned %d"), *Factory.Name, Name, Real, Planned);
		Real == Planned ? Report(TEXT("ok ") + Line) : Fail(Line);
	};
	const auto Meters = [](const Connection& Link) { return FVector(Link.To.Position.X - Link.From.Position.X, Link.To.Position.Y - Link.From.Position.Y, Link.To.Position.Z - Link.From.Position.Z).Size(); };
	int32 Belts = 0;
	int32 Wires = 0;
	int32 Lifts = 0;
	int32 Pipes = 0;
	for (const Connection& Link : Factory.Plan.Connections)
	{
		Belts += Link.Kind == Part::Belt ? RoundedUnits(Meters(Link), Game.Catalog.BeltMetersPerCost) : 0;
		Wires += Link.Kind == Part::PowerLine ? RoundedUnits(Meters(Link), Game.Catalog.PowerLineMetersPerCost) : 0;
		Pipes += Link.Kind == Part::Pipe ? RoundedUnits(Meters(Link), Game.Catalog.PipeMetersPerCost) : 0;
	}
	for (const Connection& Wire : Factory.Plan.LightWires)
	{
		Wires += RoundedUnits(Meters(Wire), Game.Catalog.PowerLineMetersPerCost);
	}
	for (const Placement& One : Factory.Plan.Placements)
	{
		Lifts += One.Kind == Part::Lift ? CostUnits(FMath::Abs(One.Rise), Game.Catalog.LiftMetersPerCost) : 0;
	}
	Compare(*FString::Printf(TEXT("grade %d belts of another grade"), static_cast<int32>(Factory.Plan.BeltGrade)), OtherGrade, 0);
	Compare(TEXT("belt"), RealBelts, Belts);
	Compare(TEXT("wire"), RealWires, Wires);
	Compare(TEXT("lift"), RealLifts, Lifts);
	Compare(TEXT("pipe"), RealPipes, Pipes);
}

void ACheckActor::CheckPower(const FFactory& Factory)
{
	int32 Lights = 0;
	int32 Dark = 0;
	for (const FBuiltPart& Part : Factory.Built)
	{
		if (const AFGBuildableLightSource* Light = Cast<AFGBuildableLightSource>(Part.Actor.Get()))
		{
			++Lights;
			// 외벽 조명은 밤에만 전력을 쓴다.
			const bool bResting = Light->IsA<AFGBuildableFloodlight>() && !Light->ShouldLightBeOn();
			Dark += Light->HasPower() || bResting ? 0 : 1;
		}
	}
	const FString Line = FString::Printf(TEXT("%s lights %d dark %d"), *Factory.Name, Lights, Dark);
	const auto Has = [&Factory](Part Kind) { return std::any_of(Factory.Plan.Placements.begin(), Factory.Plan.Placements.end(), [Kind](const Placement& One) { return One.Kind == Kind; }); };
	const bool bDeck = Has(Part::Floor) && !Has(Part::Wall) && !Has(Part::WindowWall);
	if ((Lights == 0 && Has(Part::Floor) && !bDeck) || (Lights > 0 && bDeck) || Dark > 0)
	{
		Fail(Line);
	}
	else
	{
		Report(TEXT("ok ") + Line);
	}
}

void ACheckActor::Look(const FFactory& Factory, const FString& View, const FVector& From, const FVector& To)
{
	if (!FApp::CanEverRender())
	{
		return;
	}
	const FVector Eye = Factory.Site.TransformPosition(From * 100.0);
	const FVector Aim = Factory.Site.TransformPosition(To * 100.0);
	const FString File = Folder / FString::Printf(TEXT("%s-%s.png"), *Factory.Name, *View);
	Then(0.0, [this, Eye, Aim] { Camera->SetActorLocationAndRotation(Eye, (Aim - Eye).Rotation()); });
	Then(PictureSeconds, [File] { FScreenshotRequest::RequestScreenshot(File, false, false); });
	Then(0.1, [] {});
}

void ACheckActor::Snap(const FString& Name, TFunction<void()> Point)
{
	if (!FApp::CanEverRender())
	{
		return;
	}
	const FString File = Folder / FPaths::MakeValidFileName(Name.Replace(TEXT(" "), TEXT("-"))) + TEXT(".png");
	Then(0.0, MoveTemp(Point));
	Then(PictureSeconds, [File] { FScreenshotRequest::RequestScreenshot(File, true, false); });
	Then(0.1, [] {});
}

void ACheckActor::SnapFrom(const FString& Name, const FVector& Eye, const FVector& Aim)
{
	Snap(Name, [this, Eye, Aim] { Camera->SetActorLocationAndRotation(Eye, (Aim - Eye).Rotation()); });
}

void ACheckActor::ShowAll()
{
	Then(0.0, [this] {
		BuildAll();
		// 소리를 끄고 켠 게임은 가까운 기계의 움직임에 붙은 소리를 내다 멈춘다.
		for (TObjectIterator<UFGAnimatedSFXNotify> Sound(RF_NoFlags); Sound; ++Sound)
		{
			Sound->MaximumDistance = 0.0f;
			Sound->NotifyTriggerTime = MAX_flt;
		}
	});
	Then(5.0, [this] {
		FString Wanted;
		TArray<FString> Names;
		FParse::Value(FCommandLine::Get(), TEXT("ArchitectPhotos="), Wanted, false);
		Wanted.ParseIntoArray(Names, TEXT(","));
		const TArray<FFactory> Shown = Factories.FilterByPredicate([&](const FFactory& Factory) { return Names.IsEmpty() || Names.ContainsByPredicate([&](const FString& Name) { return Factory.Name.Contains(Name); }); });
		if (!Names.IsEmpty())
		{
			Expect(!Shown.IsEmpty(), FString::Printf(TEXT("%d of %d factories are named %s"), Shown.Num(), Factories.Num(), *Wanted));
		}
		for (const FFactory& Factory : Shown)
		{
			Photograph(Factory);
		}
		if (Scenario == TEXT("machines") && FApp::CanEverRender())
		{
			// 높은 천장의 조명이 바닥을 밝히는지는 밤에만 보인다.
			constexpr double Dusk = 3.0;
			Then(0.0, [this] { bNight = true; });
			Then(Dusk, [] {});
			for (const FFactory& Factory : Shown)
			{
				const double Width = Factory.Plan.WidthTiles * TileMeters;
				const double Depth = Factory.Plan.DepthTiles * TileMeters;
				Look(Factory, TEXT("night"), FVector(3.0, Width - 3.0, 2.5), FVector(Depth - 4.0, 4.0, 6.0));
				Look(Factory, TEXT("night-front"), FVector(-Width * 0.7 - 8.0, -Width * 0.25, Factory.Plan.HeightMeters + 6.0), FVector(Depth * 0.3, Width * 0.5, Factory.Plan.HeightMeters * 0.4));
			}
		}
		Then(1.0, [this] {
			for (const FFactory& Factory : Factories)
			{
				// 여기서는 물을 주지 않아 발전소가 전기를 내지 않는다.
				if (!MakesPower(Factory.Request.Item))
				{
					CheckPower(Factory);
				}
				CheckUnits(Factory);
				CheckSign(Factory);
			}
		});
	});
}

void ACheckActor::ReportForecourt(const FFactory& Factory)
{
	int32 Gates = 0;
	for (const FBuiltPart& One : Factory.Built)
	{
		const AFGBuildable* Building = One.Actor.Get();
		const bool bGate = One.Class == Game.PartOf(Part::Gate).Class;
		if (Building == nullptr || (!bGate && One.Class != Game.PartOf(Part::InletSign).Class && One.Class != Game.PartOf(Part::Container).Class))
		{
			continue;
		}
		Gates += bGate ? 1 : 0;
		FBox Box(ForceInit);
		for (const UActorComponent* Piece : Building->GetComponents())
		{
			const UPrimitiveComponent* Solid = Cast<UPrimitiveComponent>(Piece);
			if (Solid != nullptr && Solid->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
			{
				Box += Solid->Bounds.GetBox().InverseTransformBy(Factory.Site);
			}
		}
		TInlineComponentArray<const UFGPowerConnectionComponent*> Sockets(Building);
		Report(FString::Printf(TEXT("  %s %s at %s box %s ~ %s sockets %d"), *Factory.Name, *One.Class->GetName(), *Factory.Site.InverseTransformPosition(Building->GetActorLocation()).ToCompactString(), *Box.Min.ToCompactString(), *Box.Max.ToCompactString(), Sockets.Num()));
	}
	Gates == 1 ? Report(FString::Printf(TEXT("ok %s has a gate"), *Factory.Name)) : Fail(FString::Printf(TEXT("%s has %d gates"), *Factory.Name, Gates));
}

void ACheckActor::Photograph(const FFactory& Factory)
{
	const double Width = Factory.Plan.WidthTiles * TileMeters;
	const double Depth = Factory.Plan.DepthTiles * TileMeters;
	const double Height = Factory.Plan.HeightMeters;
	Look(Factory, TEXT("front"), FVector(-Width * 0.7 - 8.0, -Width * 0.25, Height + 6.0), FVector(Depth * 0.3, Width * 0.5, Height * 0.4));
	Look(Factory, TEXT("back"), FVector(Depth + Width * 0.7 + 8.0, Width * 1.25, Height + 6.0), FVector(Depth * 0.7, Width * 0.5, Height * 0.4));
	Look(Factory, TEXT("corner-left"), FVector(-7.0, -6.0, 3.0), FVector(2.0, 1.0, 4.0));
	Look(Factory, TEXT("corner-door"), FVector(-4.0, Width + 9.0, 3.0), FVector(1.0, Width - 1.0, 4.0));
	const double Door = CanopyY(Factory.Plan.WidthTiles);
	Look(Factory, TEXT("door"), FVector(-11.0, Door, 2.0), FVector(2.0, Door, 4.0));
	Look(Factory, TEXT("inside"), FVector(3.0, Width - 3.0, 2.5), FVector(Depth - 4.0, 4.0, 6.0));
	// 통합 공장은 왼쪽까지 설비가 차 있어 뒤쪽 사진도 문과 경사로가 있는 오른쪽 통로에서 찍는다.
	const double Back = Factory.Request.InsideSteps > 0 ? Width - 3.0 : 3.0;
	Look(Factory, TEXT("inside-back"), FVector(Depth - 3.0, Back, 2.5), FVector(4.0, Width - Back, 6.0));
	// 통합 공장의 위층 설비는 바닥의 눈높이에서 보이지 않는다.
	for (int32 Storey = 1; Factory.Request.InsideSteps > 0 && Storey < Factory.Plan.Storeys; ++Storey)
	{
		const double Floor = Storey * Factory.Plan.StoreyMeters;
		Look(Factory, FString::Printf(TEXT("inside-%df"), Storey + 1), FVector(3.0, Width - 3.0, Floor + 2.5), FVector(Depth - 4.0, 4.0, Floor + 6.0));
		Look(Factory, FString::Printf(TEXT("inside-back-%df"), Storey + 1), FVector(Depth - 3.0, Back, Floor + 2.5), FVector(4.0, Width - Back, Floor + 6.0));
	}
	if (Factory.Request.Entrance != 0)
	{
		ReportForecourt(Factory);
		Look(Factory, TEXT("forecourt"), FVector(-26.0, Width + 14.0, 11.0), FVector(0.0, Width * 0.55, 3.0));
		Look(Factory, TEXT("containers"), FVector(-14.0, Width + 1.0, 3.0), FVector(0.0, Width + 5.0, 3.5));
		if (Factory.Plan.HasYard)
		{
			Look(Factory, TEXT("side"), FVector(-22.0, Width + 34.0, 16.0), FVector(Depth * 0.45, Width + 4.0, 3.0));
			Look(Factory, TEXT("lane"), FVector(-6.0, Width + 5.9, 2.2), FVector(Depth, Width + 6.5, 3.5));
		}
		Look(Factory, TEXT("inlets"), FVector(-7.0, 9.0, 3.0), FVector(0.0, 5.0, 3.0));
		Look(Factory, TEXT("outlets"), FVector(Depth + 12.0, Width * 0.5 + 6.0, 4.0), FVector(Depth, Width * 0.5, 3.0));
		const FVector Mat = Factory.Site.TransformPosition(FVector(-1.5, Door, 1.2) * 100.0);
		Then(0.0, [this, Mat] { GetWorld()->GetFirstPlayerController()->GetPawn()->TeleportTo(Mat, FRotator::ZeroRotator); });
		Then(2.0, [] {});
		Look(Factory, TEXT("door-open"), FVector(-11.0, Door, 2.0), FVector(2.0, Door, 2.5));
	}
	if (Factory.Request.Interior != 0)
	{
		Look(Factory, TEXT("aisle"), FVector(1.5, Width - 5.0, 1.8), FVector(Depth, Width - 5.0, 3.0));
		Look(Factory, TEXT("gallery"), FVector(9.0, Width - 2.25, 5.8), FVector(Depth, Width - 9.0, 3.5));
		if (Factory.Plan.Storeys > 1)
		{
			const double Floor = (Factory.Plan.Storeys - 1) * Factory.Plan.StoreyMeters;
			Look(Factory, TEXT("top"), FVector(2.0, Width - 12.0, Floor + 5.0), FVector(20.0, Width - 4.0, Floor));
		}
	}
}

void ACheckActor::Finish()
{
	bFinished = true;
	Report(FString::Printf(TEXT("took %.0f s for %.0f s of game in %d frames"), FPlatformTime::Seconds() - StartedAt, GetWorld()->GetTimeSeconds(), Frames - StartedFrame));
	Report(FString::Printf(TEXT("finished failures=%d"), Failures));
	FPlatformMisc::RequestExit(false);
}
