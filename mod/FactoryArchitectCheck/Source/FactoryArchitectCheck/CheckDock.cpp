#include "Buildables/FGBuildableDockingStation.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "CheckActor.h"
#include "FGFactoryConnectionComponent.h"
#include "FGInventoryComponent.h"
#include "FGPipeConnectionComponent.h"
#include "FGPowerConnectionComponent.h"
#include "FGRecipeManager.h"
#include "GameFramework/PlayerController.h"
#include "Play/PlayActor.h"
#include "PlayInput.h"
#include "Ui/ArchitectHud.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace DockCheck
{
const FVector Flat(-160000.0, -200000.0, 60000.0);
constexpr double FlatSize = 80000.0;
constexpr double Ahead = 6000.0;
constexpr double Beside = 1800.0;
constexpr double FlowSeconds = 120.0;
constexpr double StillSeconds = 30.0;
constexpr int32 Rods = 100;
constexpr int32 Litres = 200000;

template <typename T, typename Way>
TArray<T*> PortsOf(const AActor& Building, Way Wanted)
{
	TArray<T*> Found;
	for (T* Port : TInlineComponentArray<T*>(&Building))
	{
		if constexpr (std::is_same_v<T, UFGPipeConnectionComponent>)
		{
			if (Port->GetPipeConnectionType() == Wanted)
			{
				Found.Add(Port);
			}
		}
		else if (Port->GetDirection() == Wanted)
		{
			Found.Add(Port);
		}
	}
	Found.Sort([](const T& A, const T& B) { return A.GetConnectorLocation().Z < B.GetConnectorLocation().Z; });
	return Found;
}

AFGBuildableTrainPlatformCargo* PlatformOf(const TArray<FBuiltPart>& Built)
{
	for (const FBuiltPart& One : Built)
	{
		if (AFGBuildableTrainPlatformCargo* Platform = Cast<AFGBuildableTrainPlatformCargo>(One.Actor.Get()))
		{
			return Platform;
		}
	}
	return nullptr;
}

TArray<UFGFactoryConnectionComponent*> BeltsOut(const AActor& Building) { return PortsOf<UFGFactoryConnectionComponent>(Building, EFactoryConnectionDirection::FCD_OUTPUT); }
TArray<UFGFactoryConnectionComponent*> BeltsIn(const AActor& Building) { return PortsOf<UFGFactoryConnectionComponent>(Building, EFactoryConnectionDirection::FCD_INPUT); }
TArray<UFGPipeConnectionComponent*> PipesOut(const AActor& Building) { return PortsOf<UFGPipeConnectionComponent>(Building, EPipeConnectionType::PCT_PRODUCER); }
TArray<UFGPipeConnectionComponent*> PipesIn(const AActor& Building) { return PortsOf<UFGPipeConnectionComponent>(Building, EPipeConnectionType::PCT_CONSUMER); }
}

AFGBuildable* ACheckActor::PutOne(Part Kind, const FTransform& At, RecipeKind Recipe)
{
	Plan One;
	Placement Building;
	Building.Kind = Kind;
	Building.Recipe = Recipe;
	One.Placements.push_back(Building);
	const TArray<FBuiltPart> Built = Build(*GetWorld(), Game, One, At, {}).Built;
	AFGBuildable* Stood = Built.Num() == 1 ? Built[0].Actor.Get() : nullptr;
	UFGPowerConnectionComponent* Socket = Stood != nullptr ? Stood->FindComponentByClass<UFGPowerConnectionComponent>() : nullptr;
	if (Socket == nullptr || !GivePower(*Socket))
	{
		Fail(FString::Printf(TEXT("part %d does not stand with power"), static_cast<int32>(Kind)));
	}
	return Stood;
}

void ACheckActor::StartDocks()
{
	using namespace DockCheck;
	Ground(Flat - FVector(0.0, 0.0, 100.0), FVector(FlatSize, FlatSize, 200.0));
	APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	Pawn->SetCanBeDamaged(false);
	Pawn->TeleportTo(Flat + FVector(-29000.0, 29000.0, 200.0), FRotator::ZeroRotator);
	Play = GetWorld()->SpawnActor<APlayActor>();
	Then(1.0, [this] {
		Play->OpenMenu();
		Play->HandleKey(EKeys::Escape, false);
		AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
		for (const FPart& One : Play->Game.Parts)
		{
			if (One.IsValid() && !Manager->IsRecipeAvailable(One.Recipe))
			{
				Manager->AddAvailableRecipe(One.Recipe);
			}
		}
		Give(500);
		LinkStop();
		for (const bool bFluid : {true, false})
		{
			FStation& Station = Stations.AddDefaulted_GetRef();
			Station.Name = bFluid ? TEXT("fluid-dock") : TEXT("freight-dock");
			Station.bFluid = bFluid;
			Station.RailSite = FTransform(Flat + FVector(-6000.0, bFluid ? 20000.0 : -24000.0, 400.0));
			Station.Rail = LayRail(Station.Name + TEXT("-rail"), Station.RailSite);
		}
		Then(2.0, [this] {
			for (FStation& Station : Stations)
			{
				BuildStation(Station);
				PowerStation(Station);
			}
			LinkPlatform();
			LinkFreight();
		});
	});
}

void ACheckActor::LinkStop()
{
	using namespace DockCheck;
	AFGBuildableDockingStation* Stop = Cast<AFGBuildableDockingStation>(PutOne(Part::TruckStation, FTransform(Flat)));
	const TArray<UFGFactoryConnectionComponent*> Outs = Stop != nullptr ? BeltsOut(*Stop) : TArray<UFGFactoryConnectionComponent*>();
	if (Outs.Num() < 2)
	{
		Fail(TEXT("stop has too few belts out"));
		return;
	}
	// 두 출구가 위아래로 겹쳐 있어, 위에서 보면 위쪽이 잡힌다.
	UFGFactoryConnectionComponent* Outlet = Outs.Last();
	UFGFactoryConnectionComponent* Lower = Outs[0];
	const FVector From = Outlet->GetConnectorLocation();
	const FVector Out = Outlet->GetConnectorNormal().GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Out);
	const auto Put = [&](Part Kind, RecipeKind Recipe, double Away) {
		FVector At = From + Out * Ahead + Side * Away;
		At.Z = Flat.Z;
		return Cast<AFGBuildableManufacturer>(PutOne(Kind, FTransform(Out.Rotation(), At), Recipe));
	};
	AFGBuildableManufacturer* Screws = Put(Part::Constructor, RecipeKind::Screw, 0.0);
	AFGBuildableManufacturer* More = Put(Part::Constructor, RecipeKind::Screw, Beside);
	AFGBuildableManufacturer* Plates = Put(Part::Assembler, RecipeKind::ReinforcedPlate, -Beside);
	if (Screws == nullptr || More == nullptr || Plates == nullptr)
	{
		return;
	}
	// 위에서 보면 제작기의 몸체가 투입구를 가린다.
	const FVector Into = BeltsIn(*Screws)[0]->GetConnectorLocation() - Out * 200.0;
	const FVector Second = BeltsIn(*More)[0]->GetConnectorLocation() - Out * 200.0;
	const FVector Several = BeltsIn(*Plates)[0]->GetConnectorLocation();
	const TSubclassOf<UFGItemDescriptor> Rod = Game.ProductOf(Product::IronRod);
	const TSubclassOf<UFGItemDescriptor> Plate = Game.ProductOf(Product::IronPlate);
	const auto Pick = [this, From, Out](const TCHAR* Name) {
		OpenWay(EMenuPage::Mine, 0.0, Name);
		Then(0.0, [this, Out] { AimYaw = (-Out).Rotation().Yaw; });
		ClickWay(Name, From, false);
		Then(0.0, [this, Out] { AimYaw = Out.Rotation().Yaw; });
	};
	const auto Load = [Stop](std::initializer_list<TSubclassOf<UFGItemDescriptor>> Items) {
		Stop->GetInventory()->Empty();
		for (const TSubclassOf<UFGItemDescriptor>& One : Items)
		{
			Stop->GetInventory()->AddStack(FInventoryStack(Rods, One), true);
		}
	};

	Then(0.0, [Load, Plate] { Load({Plate}); });
	Pick(TEXT("stop with plates"));
	RefuseWay(TEXT("plates into a screw machine"), Into, TEXT("쓰지 않는 재료"));
	CloseWay();
	Then(0.0, [Load, Plate, Rod] { Load({Plate, Rod}); });
	OpenWay(EMenuPage::Mine, 0.0, TEXT("mixed stop"));
	Then(0.0, [this, Out] { AimYaw = (-Out).Rotation().Yaw; });
	RefuseWay(TEXT("stop with two items"), From, TEXT("두 가지 이상"));
	CloseWay();
	Then(0.0, [Load] { Load({}); });
	Pick(TEXT("empty stop"));
	RefuseWay(TEXT("empty stop into an assembler"), Several, TEXT("여러 재료"));
	SplicePipe(TEXT("empty stop into a screw machine"), Into, TEXT("분당"), TEXT("하역장에 분당 10개를 내려야"), true);
	Then(0.0, [this, Outlet, Screws, Stop, Load, Rod] {
		Expect(Outlet->IsConnected() && BeltsIn(*Screws)[0]->IsConnected(), TEXT("stop and machine are joined"));
		Stop->SetIsInLoadMode(true);
		Load({Rod});
	});
	Then(StillSeconds, [this, Stop, Screws, Load, Rod] {
		Report(FString::Printf(TEXT("a stop set to load sends %d of %d"), Rods - Stop->GetInventory()->GetNumItems(Rod), Rods));
		Stop->SetIsInLoadMode(false);
		Load({Rod});
	});
	Until(FlowSeconds, [Screws, this] { return Screws->GetOutputInventory()->GetNumItems(Game.ProductOf(Product::Screw)) > 0; }, [this, Screws] {
		const int32 Made = Screws->GetOutputInventory()->GetNumItems(Game.ProductOf(Product::Screw));
		Expect(Made > 0, FString::Printf(TEXT("the machine makes %d screws from the stop"), Made));
	});
	Then(0.0, [Load, Lower, Plates] {
		Load({});
		// 비어 있는 출구가 남으면 그쪽이 먼저 잡힌다.
		Lower->SetConnection(BeltsIn(*Plates).Last());
	});
	Pick(TEXT("joined stop"));
	RefuseWay(TEXT("joined stop into a machine that shares nothing"), Several, TEXT("무엇을 보낼지 알 수 없습니다"));
	SplicePipe(TEXT("joined stop into a second machine"), Second, TEXT("분배기"), TEXT("하역장에 분당 20개를 내려야"), true);
	Then(0.0, [this, More, Screws, Outlet] { Expect(SharesLine(*Outlet, *BeltsIn(*More)[0]) && SharesLine(*Outlet, *BeltsIn(*Screws)[0]), TEXT("one outlet feeds two machines")); });
	CloseWay();
}

void ACheckActor::LinkPlatform()
{
	using namespace DockCheck;
	AFGBuildableTrainPlatformCargo* Platform = PlatformOf(Stations[0].Built);
	const TArray<UFGPipeConnectionComponent*> Outs = Platform != nullptr ? PipesOut(*Platform) : TArray<UFGPipeConnectionComponent*>();
	if (Outs.IsEmpty())
	{
		Fail(TEXT("platform has no pipe out"));
		return;
	}
	UFGPipeConnectionComponent* Outlet = Outs[0];
	const FVector From = Outlet->GetConnectorLocation();
	const FVector Out = Outlet->GetConnectorNormal().GetSafeNormal2D();
	FVector At = From + Out * Ahead;
	At.Z = Flat.Z;
	AFGBuildableManufacturer* Refinery = Cast<AFGBuildableManufacturer>(PutOne(Part::OilRefinery, FTransform(Out.Rotation(), At), RecipeKind::CrudePlastic));
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Out) * Beside;
	AFGBuildableManufacturer* Other = Cast<AFGBuildableManufacturer>(PutOne(Part::OilRefinery, FTransform(Out.Rotation(), At + Side), RecipeKind::CrudePlastic));
	AFGBuildableManufacturer* Last = Cast<AFGBuildableManufacturer>(PutOne(Part::OilRefinery, FTransform(Out.Rotation(), At - Side), RecipeKind::CrudePlastic));
	if (Refinery == nullptr || Other == nullptr || Last == nullptr)
	{
		return;
	}
	const FVector Second = PipesIn(*Other)[0]->GetConnectorLocation();
	const FVector Third = PipesIn(*Last)[0]->GetConnectorLocation();
	const TArray<FItemAmount> Needs = UFGRecipe::GetIngredients(GetWorld(), Refinery->GetCurrentRecipe());
	const TSubclassOf<UFGItemDescriptor> Crude = Needs[0].ItemClass;
	const FVector Into = PipesIn(*Refinery)[0]->GetConnectorLocation();
	const auto Pick = [this, From, Out](const TCHAR* Name) {
		OpenWay(EMenuPage::Mine, 0.0, Name);
		Then(0.0, [this, Out] { AimYaw = (-Out).Rotation().Yaw; });
		ClickWay(Name, From, false);
		Then(0.0, [this, Out] { AimYaw = Out.Rotation().Yaw; });
	};
	Then(0.0, [this, Platform] { Platform->GetInventory()->AddStack(FInventoryStack(Litres, Game.ProductOf(Product::LiquidFuel)), true); });
	Pick(TEXT("platform with fuel"));
	RefuseWay(TEXT("fuel into an oil refinery"), Into, TEXT("쓰지 않는 유체"));
	CloseWay();
	Then(0.0, [Platform] { Platform->GetInventory()->Empty(); });
	Pick(TEXT("empty platform"));
	SplicePipe(TEXT("empty platform into an oil refinery"), Into, TEXT("분당 30 m³"), TEXT("하역장에 분당 30 m³를 내려야"), true);
	Then(0.0, [this, Platform, Crude] {
		Platform->SetIsInLoadMode(true);
		Platform->GetInventory()->AddStack(FInventoryStack(Litres, Crude), true);
	});
	Then(StillSeconds, [this, Platform, Crude] {
		Report(FString::Printf(TEXT("a platform set to load sends %d of %d"), Litres - Platform->GetInventory()->GetNumItems(Crude), Litres));
		Platform->SetIsInLoadMode(false);
	});
	SnapFrom(TEXT("piped platform"), (From + Into) / 2.0 + FVector(4500.0, 0.0, 2500.0), (From + Into) / 2.0);
	Until(FlowSeconds, [Refinery] { return Refinery->GetOutputInventory()->GetNumItems(nullptr) > 0; }, [this, Refinery] {
		const int32 Made = Refinery->GetOutputInventory()->GetNumItems(nullptr);
		Expect(Made > 0, FString::Printf(TEXT("the refinery makes %d from the platform"), Made));
	});
	// 출구 둘이 모두 이어진 뒤에야 이어진 출구를 나눈다.
	Pick(TEXT("other outlet"));
	SplicePipe(TEXT("other outlet into a second refinery"), Second, TEXT("분당 30 m³"), TEXT("하역장에 분당 30 m³를 내려야"), true);
	Then(0.0, [this, Outs] { Expect(!Outs.ContainsByPredicate([](const UFGPipeConnectionComponent* One) { return !One->IsConnected(); }), TEXT("every outlet of the platform is joined")); });
	Pick(TEXT("joined platform"));
	SplicePipe(TEXT("joined platform into a third refinery"), Third, TEXT("분당 30 m³ · 접합부"), TEXT("하역장에 분당 60 m³를 내려야"), true);
	Until(FlowSeconds, [Last] { return Last->GetOutputInventory()->GetNumItems(nullptr) > 0; }, [this, Last] {
		const int32 Made = Last->GetOutputInventory()->GetNumItems(nullptr);
		Expect(Made > 0, FString::Printf(TEXT("the third refinery makes %d from the platform"), Made));
	});
	CloseWay();
}

void ACheckActor::LinkFreight()
{
	using namespace DockCheck;
	AFGBuildableTrainPlatformCargo* Platform = PlatformOf(Stations[1].Built);
	const TArray<UFGFactoryConnectionComponent*> Outs = Platform != nullptr ? BeltsOut(*Platform) : TArray<UFGFactoryConnectionComponent*>();
	if (Outs.IsEmpty())
	{
		Fail(TEXT("platform has no belt out"));
		return;
	}
	const FVector From = Outs.Last()->GetConnectorLocation();
	const FVector Out = Outs.Last()->GetConnectorNormal().GetSafeNormal2D();
	FVector At = From + Out * Ahead;
	At.Z = Flat.Z;
	AFGBuildableManufacturer* Plates = Cast<AFGBuildableManufacturer>(PutOne(Part::Assembler, FTransform(Out.Rotation(), At), RecipeKind::ReinforcedPlate));
	if (Plates == nullptr)
	{
		return;
	}
	const TSubclassOf<UFGItemDescriptor> Plate = Game.ProductOf(Product::IronPlate);
	Then(0.0, [Platform, Plate] { Platform->GetInventory()->AddStack(FInventoryStack(Rods, Plate), true); });
	OpenWay(EMenuPage::Mine, 0.0, TEXT("freight platform with plates"));
	Then(0.0, [this, Out] { AimYaw = (-Out).Rotation().Yaw; });
	ClickWay(TEXT("freight platform with plates"), From, false);
	Then(0.0, [this, Out] { AimYaw = Out.Rotation().Yaw; });
	SplicePipe(TEXT("plates into an assembler"), BeltsIn(*Plates)[0]->GetConnectorLocation() - Out * 200.0, TEXT("분당 30개"), TEXT("하역장에 분당 30개를 내려야"), true);
	Until(FlowSeconds, [Plates, Plate] { return Plates->GetInputInventory()->GetNumItems(Plate) > 0; }, [this, Plates, Plate] {
		const int32 Came = Plates->GetInputInventory()->GetNumItems(Plate);
		Expect(Came > 0, FString::Printf(TEXT("%d plates reach the assembler from the platform"), Came));
	});
	CloseWay();
}
