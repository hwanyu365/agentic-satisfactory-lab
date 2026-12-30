#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableLightSource.h"
#include "Buildables/FGBuildablePipeline.h"
#include "Buildables/FGBuildableRailroadSignal.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "Buildables/FGBuildableStorage.h"
#include "Buildables/FGBuildableWidgetSign.h"
#include "Buildables/FGBuildableWire.h"
#include "CheckActor.h"
#include "Core/Entrance.h"
#include "Core/Facade.h"
#include "Core/RailPlan.h"
#include "Core/RoadDeck.h"
#include "Core/StationPlan.h"
#include "Core/WayDesign.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGConveyorChainActor.h"
#include "FGFactoryConnectionComponent.h"
#include "FGGamePhaseManager.h"
#include "FGInventoryComponent.h"
#include "FGLightweightBuildableSubsystem.h"
#include "FGPipeConnectionComponent.h"
#include "FGPowerConnectionComponent.h"
#include "FGRailroadTrackConnectionComponent.h"
#include "FGSaveInterface.h"
#include "FGSaveSession.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "UObject/UObjectIterator.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace ReloadCheck
{
const FVector WaysAt(-60000.0, -300000.0, 60000.0);
// 벨트의 줄을 가르는 첫 공장의 둘레. 옆 공장은 들지 않는다.
const FBox SplitArea(FVector(-102000.0, -202000.0, 59000.0), FVector(-90000.0, -196000.0, 64000.0));
constexpr double WarmSeconds = 300.0;
constexpr double MeasureSeconds = 240.0;
constexpr double WalkSeconds = 75.0;
constexpr float SpeedUp = 4.0f;
constexpr int32 PaidParts = 7;
constexpr int32 SplitJoints = 6;
// 게임이 스스로 저장하는 간격보다 짧아야 한다.
constexpr double LeastMinutes = 2.0;
constexpr int32 ShownLines = 12;
const TCHAR* const SaveName = TEXT("fa_autotest_reload");
const TCHAR* const CensusFile = TEXT("census.txt");

FString Place(const FTransform& At)
{
	const FVector Where = At.GetLocation() / 10.0;
	const FVector Ahead = At.GetUnitAxis(EAxis::X) * 10.0;
	const FVector Up = At.GetUnitAxis(EAxis::Z) * 10.0;
	return FString::Printf(TEXT("%d %d %d ahead %d %d up %d"), FMath::RoundToInt32(Where.X), FMath::RoundToInt32(Where.Y), FMath::RoundToInt32(Where.Z), FMath::RoundToInt32(Ahead.X), FMath::RoundToInt32(Ahead.Y), FMath::RoundToInt32(Up.Z));
}

FString SignText(const AFGBuildableWidgetSign& Sign)
{
	FPrefabSignData Data;
	Sign.GetSignPrefabData(Data);
	TArray<FString> Words;
	for (const TPair<FString, FString>& Word : Data.TextElementData)
	{
		Words.Add(Word.Key + TEXT("=") + Word.Value);
	}
	for (const TPair<FString, int32>& Icon : Data.IconElementData)
	{
		Words.Add(FString::Printf(TEXT("%s=%d"), *Icon.Key, Icon.Value));
	}
	Words.Sort();
	return FString::Printf(TEXT(" sign %s %s %s"), *FString::Join(Words, TEXT(",")), *Data.ForegroundColor.ToString(), *Data.BackgroundColor.ToString());
}

FString Sizes(const TMap<int32, int32>& Groups)
{
	TArray<int32> Counts;
	Groups.GenerateValueArray(Counts);
	Counts.Sort();
	return FString::JoinBy(Counts, TEXT(" "), [](int32 Count) { return FString::FromInt(Count); });
}

// 세상에 서 있는 모든 건물의 자리와 이음. 새 세션이라 모두 이 시험이 지은 것이다.
TArray<FString> Census(UWorld& World)
{
	TArray<FString> Lines;
	TMap<int32, int32> Circuits;
	TMap<int32, int32> Rails;
	for (TActorIterator<AFGBuildable> One(&World); One; ++One)
	{
		// 플레이어 둘레의 외관 부품에 게임이 잠시 빌려주는 액터다.
		if (One->GetIsLightweightTemporary())
		{
			continue;
		}
		FString Line = One->GetClass()->GetPathName() + TEXT(" ") + Place(One->GetActorTransform());
		int32 Belts = 0;
		int32 Pipes = 0;
		int32 Wires = 0;
		TInlineComponentArray<UFGFactoryConnectionComponent*> Ports(*One);
		for (const UFGFactoryConnectionComponent* Port : Ports)
		{
			Belts += Port->IsConnected() ? 1 : 0;
		}
		TInlineComponentArray<UFGPipeConnectionComponentBase*> Mouths(*One);
		for (const UFGPipeConnectionComponentBase* Mouth : Mouths)
		{
			Pipes += Mouth->IsConnected() ? 1 : 0;
		}
		TInlineComponentArray<UFGPowerConnectionComponent*> Sockets(*One);
		for (const UFGPowerConnectionComponent* Socket : Sockets)
		{
			Wires += Socket->GetNumConnections();
			if (Socket->GetCircuitID() != INDEX_NONE)
			{
				++Circuits.FindOrAdd(Socket->GetCircuitID());
			}
		}
		Line += FString::Printf(TEXT(" belts %d pipes %d wires %d"), Belts, Pipes, Wires);
		if (const AFGBuildableRailroadTrack* Track = Cast<AFGBuildableRailroadTrack>(*One))
		{
			++Rails.FindOrAdd(Track->GetTrackGraphID());
			Line += FString::Printf(TEXT(" length %d ends %d %d"), FMath::RoundToInt32(Track->GetLength() / 10.0), Track->GetConnection(0)->GetConnections().Num(), Track->GetConnection(1)->GetConnections().Num());
		}
		if (const AFGBuildableRailroadSignal* Signal = Cast<AFGBuildableRailroadSignal>(*One))
		{
			Line += FString::Printf(TEXT(" signal %d two-way %d guards %d observes %d"), static_cast<int32>(Signal->GetBlockValidation()), Signal->IsBiDirectional(), Signal->GetGuardedConnections().Num(), Signal->GetObservedConnections().Num());
		}
		if (const AFGBuildableWidgetSign* Sign = Cast<AFGBuildableWidgetSign>(*One))
		{
			Line += SignText(*Sign);
		}
		if (const AFGBuildableLightSource* Light = Cast<AFGBuildableLightSource>(*One))
		{
			Line += FString::Printf(TEXT(" lit %d"), Light->HasPower());
		}
		Lines.Add(Line);
	}
	for (const auto& [Class, Instances] : AFGLightweightBuildableSubsystem::Get(&World)->GetAllLightweightBuildableInstances())
	{
		for (const FRuntimeBuildableInstanceData& One : Instances)
		{
			if (One.BuiltWithRecipe != nullptr)
			{
				Lines.Add(FString::Printf(TEXT("%s %s light by %s in %s %s"), *GetPathNameSafe(Class), *Place(One.Transform), *GetPathNameSafe(One.BuiltWithRecipe), *GetNameSafe(One.CustomizationData.SwatchDesc), *One.CustomizationData.OverrideColorData.PrimaryColor.ToString()));
			}
		}
	}
	Lines.Add(TEXT("circuits ") + Sizes(Circuits));
	Lines.Add(TEXT("rail networks ") + Sizes(Rails));
	Lines.Sort();
	return Lines;
}
}

TArray<FString> ACheckActor::Standing(UWorld& World) { return ReloadCheck::Census(World); }

int32 ACheckActor::ItemsOnJoinedBelts(UWorld& World)
{
	// 물건은 줄이 있으면 줄에, 없으면 벨트에 있고, 벨트의 목록은 상속한 형식에서만 보인다.
	struct FBelt : AFGBuildableConveyorBase
	{
		static int32 Held(const AFGBuildableConveyorBase& Belt) { return (Belt.*(&FBelt::mItems)).Num(); }
	};
	TSet<const AFGConveyorChainActor*> Chains;
	int32 Items = 0;
	for (TActorIterator<AFGBuildableConveyorBase> One(&World); One; ++One)
	{
		const auto Joined = [](const UFGFactoryConnectionComponent* Port) { return Port != nullptr && Port->IsConnected() && Port->GetConnection()->GetOwner()->IsA<AFGBuildableConveyorBase>(); };
		if (!ReloadCheck::SplitArea.IsInside(One->GetActorLocation()) || (!Joined(One->GetConnection0()) && !Joined(One->GetConnection1())))
		{
			continue;
		}
		Items += FBelt::Held(**One);
		if (One->GetConveyorChainActor() != nullptr)
		{
			Chains.Add(One->GetConveyorChainActor());
		}
	}
	for (const AFGConveyorChainActor* Chain : Chains)
	{
		Items += Chain->GetNumActualItems();
	}
	return Items;
}

// 줄이 갈라진 세이브도 열 수 있는지 보려고, 벨트를 혼자 등록한 뒤 승강기에 잇는다.
void ACheckActor::SplitChains(const FFactory& Factory)
{
	AFGBuildableSubsystem* Subsystem = AFGBuildableSubsystem::Get(GetWorld());
	int32 Links = 0;
	int32 Kept = 0;
	for (const FBuiltPart& One : Factory.Built)
	{
		AFGBuildableConveyorBelt* Belt = Cast<AFGBuildableConveyorBelt>(One.Actor.Get());
		if (Belt == nullptr)
		{
			continue;
		}
		for (UFGFactoryConnectionComponent* Port : {Belt->GetConnection0(), Belt->GetConnection1()})
		{
			UFGFactoryConnectionComponent* Other = Port->GetConnection();
			if (Other == nullptr || !Other->GetOwner()->IsA<AFGBuildableConveyorBase>())
			{
				continue;
			}
			// 승강기에서 나가는 벨트의 절반은 승강기와 한 줄로 남긴다 → 갈라진 줄에 벨트가 여럿인 경우도 생긴다.
			if (Port == Belt->GetConnection0() && ++Kept % 2 == 0)
			{
				continue;
			}
			Port->ClearConnection();
			Subsystem->RemoveConveyor(Belt);
			Subsystem->AddConveyor(Belt);
			Port->SetConnection(Other);
			++Links;
		}
	}
	Expect(Links == ReloadCheck::SplitJoints, FString::Printf(TEXT("%s split %d belts from lifts"), *Factory.Name, Links));
}

// 이어진 벨트와 승강기는 게임이 한 줄로 굴려야 한다.
void ACheckActor::CheckChains(const TCHAR* When, int32 Wanted)
{
	int32 Links = 0;
	int32 Split = 0;
	int32 Idle = 0;
	for (TActorIterator<AFGBuildableConveyorBase> One(GetWorld()); One; ++One)
	{
		Idle += One->GetConveyorChainActor() == nullptr ? 1 : 0;
		const UFGFactoryConnectionComponent* Out = One->GetConnection1();
		const AFGBuildableConveyorBase* Next = Out != nullptr && Out->IsConnected() ? Cast<AFGBuildableConveyorBase>(Out->GetConnection()->GetOwner()) : nullptr;
		if (Next != nullptr)
		{
			++Links;
			Split += One->GetConveyorChainActor() != Next->GetConveyorChainActor() ? 1 : 0;
		}
	}
	Expect(Links > 0 && Split == Wanted && Idle == 0, FString::Printf(TEXT("%s: belts joined to lifts %d, on different chains %d, on no chain %d"), When, Links, Split, Idle));
}

void ACheckActor::AskReload()
{
	const auto Ask = [this](const TCHAR* Name, Product Item, int32 LineCount, std::size_t Style, std::size_t Shape, int32 Storeys, RecipeKind Recipe = RecipeKind::IronIngot, std::optional<RecipeKind> Boosted = std::nullopt, bool bParts = false) {
		Request One;
		One.Item = Item;
		One.MakesParts = bParts;
		One = WithRecipe(One, Recipe);
		One = Boosted ? WithBoost(One, *Boosted, true) : One;
		One.PerMinute = LineRateOf(One, Game.Catalog).value_or(0.0) * LineCount;
		One.Style = Style;
		One.Shape = Shape;
		One.Storeys = Storeys;
		One.Facade = static_cast<std::size_t>(Factories.Num()) % Facades().size();
		One.Interior = static_cast<std::size_t>(Factories.Num() / 2) % 2;
		One.Entrance = static_cast<std::size_t>(Factories.Num()) % Entrances().size();
		Add(Name, One);
	};
	Ask(TEXT("three-storeys"), Product::IronPlate, 6, 0, 0, 3);
	Ask(TEXT("assemblers"), Product::Rotor, 2, 1, 1, 2);
	Ask(TEXT("faster-belts"), Product::AiLimiter, 2, 0, 0, 2);
	Ask(TEXT("manufacturers"), Product::AdaptiveControlUnit, 3, 0, 1, 3);
	Ask(TEXT("glass-monitor"), Product::IronPlate, 4, 2, 3, 1);
	Ask(TEXT("glass-terraced"), Product::IronPlate, 4, 2, 7, 1);
	Ask(TEXT("concrete"), Product::IronPlate, 4, 3, 0, 1);
	Ask(TEXT("alternate-recipe"), Product::Cable, 2, 0, 0, 1, RecipeKind::FusedWire);
	Ask(TEXT("mixed-lanes"), Product::ReinforcedPlate, 4, 0, 0, 2, RecipeKind::IronAlloyIngot);
	Ask(TEXT("boosted"), Product::Rotor, 2, 0, 0, 2, RecipeKind::IronIngot, RecipeKind::Rotor);
	Ask(TEXT("own-parts"), Product::Stator, 2, 0, 0, 2, RecipeKind::IronIngot, std::nullopt, true);
	// 유체는 시험 모드가 붓고 빼낸다 → 모드가 없으면 멈춘다.
	if (!RanWithoutMods())
	{
		Ask(TEXT("power"), Product::CoalPower, 2, 3, 4, 1);
		Ask(TEXT("fluid-out"), Product::SuperpositionOscillator, 2, 0, 0, 1);
	}
}

void ACheckActor::StartReload()
{
	using namespace ReloadCheck;
	AskReload();
	Then(0.0, [this] {
		BuildAll();
		for (FFactory& Factory : Factories)
		{
			CheckInside(Factory);
			for (const FBuiltPart& One : Factory.Built)
			{
				if (const AFGBuildableGeneratorFuel* Burner = Cast<AFGBuildableGeneratorFuel>(One.Actor.Get()))
				{
					const TSubclassOf<UFGItemDescriptor> Coal = Game.Used[static_cast<std::size_t>(RecipeKind::CoalPower)];
					Burner->GetFuelInventory()->AddStack(FInventoryStack(UFGItemDescriptor::GetStackSize(Coal), Coal), true);
				}
			}
		}
		BuildWays();
		ClimbStairs(Factories[0]);
	});
	Then(3.0, [this] { ForkFrom(WaysAt + FVector(4100.0, 850.0, 20.0), 0.0, 70.0, false, TEXT("saved-fork")); });
	Then(2.0, [this] { CheckChains(TEXT("built")); });
	Then(WalkSeconds, [this] {
		const ACharacter* Walker = Cast<ACharacter>(GetWorld()->GetFirstPlayerController()->GetPawn());
		const double Floor = (Factories[0].Plan.Storeys - 1) * Factories[0].Plan.StoreyMeters;
		const double Height = Walker == nullptr ? -1.0 : Factories[0].Site.InverseTransformPosition(Walker->GetActorLocation()).Z / 100.0;
		const FString Line = FString::Printf(TEXT("climbs to %.1f m, top floor %.1f m, %d turns left"), Height, Floor, Path.Num());
		Expect(Path.IsEmpty() && Height > Floor && Height < Floor + 3.0, Line);
		if (Walker != nullptr && !Path.IsEmpty())
		{
			Report(FString::Printf(TEXT("  stopped at %s before %s"), *Factories[0].Site.InverseTransformPosition(Walker->GetActorLocation()).ToString(), *Factories[0].Site.InverseTransformPosition(Path[0]).ToString()));
		}
		Path.Empty();
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), SpeedUp);
	});
	Then(WarmSeconds, [this] {
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.0f);
		if (!RanWithoutMods())
		{
			SplitChains(Factories[0]);
		}
	});
	Then(5.0, [this] {
		CheckChains(TEXT("about to save"), RanWithoutMods() ? 0 : SplitJoints);
		AFGGamePhaseManager* Phases = AFGGamePhaseManager::Get(GetWorld());
		const int32 Need = Game.ElevatorNeed(*GetWorld(), Product::SmartPlating);
		const int32 Paid = Phases->PayOffOnTargetGamePhase(FItemAmount(Game.ProductOf(Product::SmartPlating), PaidParts));
		const int32 Left = Game.ElevatorNeed(*GetWorld(), Product::SmartPlating);
		Expect(Need > PaidParts && Paid == PaidParts && Left == Need - PaidParts, FString::Printf(TEXT("elevator needs %d, paid %d, left %d"), Need, Paid, Left));

		int32 Ours = 0;
		for (TObjectIterator<UClass> Class; Class; ++Class)
		{
			Ours += Class->GetPathName().Contains(TEXT("FactoryArchitect")) && Class->ImplementsInterface(UFGSaveInterface::StaticClass()) ? 1 : 0;
		}
		const TArray<FString> Now = Census(*GetWorld());
		const int32 Foreign = Now.FilterByPredicate([](const FString& Line) { return Line.StartsWith(TEXT("/")) && (!Line.StartsWith(TEXT("/Game/FactoryGame/")) || Line.Contains(TEXT("FactoryArchitect"))); }).Num();
		Expect(Ours == 0 && Foreign == 0, FString::Printf(TEXT("save needs no mod: %d saved mod classes, %d mod parts of %d"), Ours, Foreign, Now.Num()));
		Report(FString::Printf(TEXT("elevator left %d"), Left));
		for (const FFactory& Factory : Factories)
		{
			Report(FString::Printf(TEXT("stocked %s %d"), *Factory.Name, MadeBy(Factory)));
		}
		FFileHelper::SaveStringArrayToFile(Now, *(Folder / CensusFile), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UFGSaveSession::Get(GetWorld())->SaveGame(SaveName, FOnSaveGameComplete::CreateWeakLambda(this, [this](bool bSaved, const FText& Why, void*) {
			bWasSaved = bSaved;
			Report(FString::Printf(TEXT("saved %d %s"), bSaved, *Why.ToString()));
		}), nullptr);
	});
	Then(10.0, [this] { Expect(bWasSaved, TEXT("game saved")); });
}

// 분기는 선로가 자리를 잡은 뒤에 낸다.
void ACheckActor::BuildWays()
{
	using namespace ReloadCheck;
	const FTransform Rail(WaysAt);
	Stations.AddDefaulted_GetRef().Name = TEXT("saved-station");
	FStation& Station = Stations.Last();
	Station.Rail = LayRail(TEXT("saved-rail"), Rail);
	BuildStation(Station);

	FRoad Pair;
	Pair.Place.Name = TEXT("saved-pair");
	Pair.Place.Site = FTransform(WaysAt - FVector(0.0, 40000.0, 0.0));
	Pair.Layout.WidthTiles = 3;
	Pair.Layout.Slices = RailSlices(304.0, 0.0, 3);
	Pair.Layout.Raised.assign(Pair.Layout.Slices.size(), true);
	Pair.Layout.Levels.assign(Pair.Layout.Slices.size() + 1, 0);
	Pair.Place.Plan = std::get<Plan>(MakeRail(Pair.Layout, {true, true, 0, 12, false, true}, Game.Catalog));
	BuildRail(Pair);

	FRoad Road;
	Road.Place.Name = TEXT("saved-road");
	Road.Place.Site = FTransform(WaysAt - FVector(0.0, 30000.0, 0.0));
	const RoadRequest Request{2, false, true, true, 1, true};
	Road.Layout.WidthTiles = Request.WidthTiles;
	Road.Layout.Slices = RoadSlices(72.0, 72.0, Request.WidthTiles);
	RoundCorner(Road.Layout);
	Road.Layout.Raised.assign(Road.Layout.Slices.size(), true);
	Road.Layout.Levels.assign(Road.Layout.Slices.size() + 1, 0);
	Road.Place.Plan = std::get<Plan>(MakeRoad(Road.Layout, Request, Game.Catalog));
	const FBuildOutcome Outcome = Build(*GetWorld(), Game, Road.Place.Plan, Road.Place.Site, {});
	Outcome.bSucceeded ? Report(TEXT("built saved-road")) : Fail(TEXT("saved-road build: ") + Outcome.Problem);
}

// 조명과 전봇대는 벽 안에, 조명 전선은 지붕 아래에 있어야 한다.
void ACheckActor::CheckInside(const FFactory& Factory)
{
	const FBox Walls(FVector::ZeroVector, FVector(Factory.Plan.DepthTiles * TileMeters, Factory.Plan.WidthTiles * TileMeters, Factory.Plan.HeightMeters) * 100.0);
	int32 Seen = 0;
	int32 Outside = 0;
	int32 Points = 0;
	int32 Bare = 0;
	for (const FBuiltPart& One : Factory.Built)
	{
		const AFGBuildable* Building = One.Actor.Get();
		if (Building == nullptr)
		{
			continue;
		}
		if (Building->IsA<AFGBuildableLightSource>() || One.Class == Game.PartOf(Part::PowerPole).Class)
		{
			++Seen;
			// 건물 전체의 크기에는 빛이 닿는 범위도 들어간다.
			FBox Bounds(ForceInit);
			TInlineComponentArray<UStaticMeshComponent*> Meshes(Building);
			for (const UStaticMeshComponent* Mesh : Meshes)
			{
				if (Mesh->GetStaticMesh() != nullptr)
				{
					Bounds += Mesh->GetStaticMesh()->GetBoundingBox().TransformBy(Mesh->GetComponentTransform());
				}
			}
			// 전봇대의 모양은 다른 액터가 그린다 → 바닥 자리와 전선을 거는 자리로 본다.
			if (!Bounds.IsValid)
			{
				Bounds += Building->GetActorLocation();
				TInlineComponentArray<UFGPowerConnectionComponent*> Sockets(Building);
				for (const UFGPowerConnectionComponent* Socket : Sockets)
				{
					Bounds += Socket->GetComponentLocation();
				}
			}
			const FBox Local = Bounds.IsValid ? Bounds.InverseTransformBy(Factory.Site) : FBox(ForceInit);
			// 외벽 조명은 옆벽 밖에 걸리고 앞뒤와 위아래로는 건물을 벗어나지 않는다.
			const double Beside = One.Class == Game.PartOf(Part::Floodlight).Class ? FloodlightReach * 100.0 : 0.0;
			if (!Local.IsValid || !Walls.ExpandBy(FVector(1.0, 1.0 + Beside, 1.0)).IsInside(Local))
			{
				++Outside;
				Step(FString::Printf(TEXT("outside %s %s"), *One.Class->GetName(), *Local.ToString()));
			}
		}
	}
	for (const Connection& Wire : Factory.Plan.LightWires)
	{
		const FVector From = FVector(Wire.From.Position.X, Wire.From.Position.Y, Wire.From.Position.Z) * 100.0;
		const FVector To = FVector(Wire.To.Position.X, Wire.To.Position.Y, Wire.To.Position.Z) * 100.0;
		for (const double Along : {0.1, 0.3, 0.5, 0.7, 0.9})
		{
			const FVector At = Factory.Site.TransformPosition(FMath::Lerp(From, To, Along));
			TArray<FHitResult> Hits;
			GetWorld()->LineTraceMultiByObjectType(Hits, At, At + FVector(0.0, 0.0, 10000.0), FCollisionObjectQueryParams(ECC_WorldStatic));
			++Points;
			Bare += Hits.ContainsByPredicate([](const FHitResult& Hit) { return IsBuilding(Hit.GetActor()); }) ? 0 : 1;
		}
	}
	Expect(Seen > 0 && Outside == 0 && Points > 0 && Bare == 0, FString::Printf(TEXT("%s lights and poles %d outside %d, light wire points %d without roof %d"), *Factory.Name, Seen, Outside, Points, Bare));
}

// 층마다 계단을 오르고, 통로로 앞쪽 계단까지 돌아온다.
void ACheckActor::ClimbStairs(const FFactory& Factory)
{
	TArray<Vector> Ramps;
	for (const Placement& One : Factory.Plan.Placements)
	{
		if (One.Kind == Part::Ramp)
		{
			Ramps.Add(One.Position);
		}
	}
	if (Ramps.IsEmpty())
	{
		Fail(Factory.Name + TEXT(" has no stairs"));
		return;
	}
	double First = MAX_dbl;
	double Last = 0.0;
	for (const Vector& Ramp : Ramps)
	{
		First = FMath::Min(First, Ramp.X - TileMeters / 2.0);
		Last = FMath::Max(Last, Ramp.X + TileMeters / 2.0);
	}
	const double Stairs = Ramps[0].Y;
	const double Aisle = Stairs - TileMeters;
	for (int32 Storey = 0; Storey + 1 < Factory.Plan.Storeys; ++Storey)
	{
		for (const FVector& Turn : {FVector(First - 3.0, Aisle, 0.0), FVector(First - 3.0, Stairs, 0.0), FVector(Last + 3.0, Stairs, 0.0), FVector(Last + 3.0, Aisle, 0.0)})
		{
			Path.Add(Factory.Site.TransformPosition(Turn * 100.0));
		}
	}
	// 맨 위층은 설비가 통로 쪽으로 비껴 있다.
	Path.Pop();
	GetWorld()->GetFirstPlayerController()->GetPawn()->TeleportTo(Path[0] + FVector(0.0, 0.0, 200.0), FRotator::ZeroRotator);
}

void ACheckActor::Walk()
{
	APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	if (Path.IsEmpty() || Pawn == nullptr)
	{
		return;
	}
	const FVector Way = (Path[0] - Pawn->GetActorLocation()) * FVector(1.0, 1.0, 0.0);
	if (Way.Size() < 60.0)
	{
		Path.RemoveAt(0);
		return;
	}
	Pawn->AddMovementInput(Way.GetSafeNormal(), 1.0f, true);
}

void ACheckActor::StartReloaded()
{
	using namespace ReloadCheck;
	AskReload();
	Then(5.0, [this] {
		CheckChains(TEXT("reloaded"));
		const int32 Split = RanWithoutMods() ? 0 : SplitJoints;
		Expect(MendedJoints == Split, FString::Printf(TEXT("mended %d joints of %d"), MendedJoints, Split));
		// 세 프레임 동안 줄마다 물건이 하나쯤 드나든다.
		Expect(Split == 0 || (LoadedItems > 0 && MendedItems == LoadedItems && FMath::Abs(RunningItems - LoadedItems) <= SplitJoints), FString::Printf(TEXT("items on joined belts: loaded %d, mended %d, running %d"), LoadedItems, MendedItems, RunningItems));
		TArray<FString> Before;
		FFileHelper::LoadFileToStringArray(Before, *(Folder / CensusFile));
		TArray<FString> Now = Census(*GetWorld());
		const int32 All = Now.Num();
		TArray<FString> Lost;
		for (const FString& Line : Before)
		{
			if (!Line.IsEmpty() && Now.RemoveSingle(Line) == 0)
			{
				Lost.Add(Line);
			}
		}
		for (const TArray<FString>* Off : {&Lost, &Now})
		{
			for (int32 Index = 0; Index < FMath::Min(Off->Num(), ShownLines); ++Index)
			{
				Report((Off == &Lost ? TEXT("  before ") : TEXT("  after ")) + (*Off)[Index]);
			}
		}
		Expect(All > 100 && Lost.IsEmpty() && Now.IsEmpty(), FString::Printf(TEXT("buildings after reload %d, changed %d, new %d"), All, Lost.Num(), Now.Num()));

		const int32 Left = Game.ElevatorNeed(*GetWorld(), Product::SmartPlating);
		Expect(Lines.Contains(FString::Printf(TEXT("elevator left %d"), Left)), FString::Printf(TEXT("elevator still needs %d"), Left));
		AFGGamePhaseManager::Get(GetWorld())->UnlockAllGamePhases();
		int32 Asked = 0;
		for (std::size_t Item = 0; Item < ProductCount; ++Item)
		{
			Asked += Game.ElevatorNeed(*GetWorld(), static_cast<Product>(Item));
		}
		Expect(Asked == 0, FString::Printf(TEXT("finished elevator needs %d"), Asked));

		for (FFactory& Factory : Factories)
		{
			Reattach(Factory, true);
		}
		if (RanWithoutMods())
		{
			CheckStock();
		}
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), SpeedUp);
	});
	Then(20.0, [this] {
		MeasuredFrom = GetWorld()->GetTimeSeconds();
		for (FFactory& Factory : Factories)
		{
			Factory.MadeBefore = MadeBy(Factory);
			Factory.WaterUsed = 0.0;
			Factory.FluidTaken = 0.0;
		}
	});
	Then(MeasureSeconds, [this] {
		MeasureRates();
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.0f);
		// 벨트 줄의 일부만 남은 채로도 게임이 돌아야 한다.
		for (const FFactory& Factory : Factories)
		{
			CheckRefunds(Factory);
			TArray<FBuiltPart> Half;
			for (int32 Index = 0; Index < Factory.Built.Num(); Index += 2)
			{
				Half.Add(Factory.Built[Index]);
			}
			Remove(*GetWorld(), Half);
		}
	});
	Then(5.0, [this] {
		for (const FFactory& Factory : Factories)
		{
			Remove(*GetWorld(), Factory.Built);
		}
	});
	Then(5.0, [this] {
		for (const FFactory& Factory : Factories)
		{
			const int32 Left = CountRemaining(*GetWorld(), Factory.Built);
			Expect(Factory.Built.Num() > 0 && Left == 0, FString::Printf(TEXT("%s dismantled %d parts, left %d"), *Factory.Name, Factory.Built.Num(), Left));
		}
	});
}

// 기계는 안에 든 재료도, 전선이 이어진 것은 전선의 재료도 함께 돌려준다 → 쓴 재료보다 적은 것만 본다.
void ACheckActor::CheckRefunds(const FFactory& Factory)
{
	int32 Seen = 0;
	int32 Short = 0;
	for (const FBuiltPart& One : Factory.Built)
	{
		AFGBuildable* Building = One.Actor.Get();
		const int32 Slot = Game.Parts.IndexOfByPredicate([&](const FPart& Known) { return Known.Class == One.Class; });
		if (Building == nullptr || Slot == INDEX_NONE)
		{
			continue;
		}
		TArray<FInventoryStack> Back;
		IFGDismantleInterface::Execute_GetDismantleRefund(Building, Back, false);
		++Seen;
		for (const ItemAmount& Paid : Game.Catalog.Cost[static_cast<std::size_t>(Slot)])
		{
			int32 Got = 0;
			for (const FInventoryStack& Stack : Back)
			{
				Got += Stack.Item.GetItemClass() == Game.Items[static_cast<int32>(Paid.Item)] ? Stack.NumItems : 0;
			}
			if (Got < Paid.Amount)
			{
				++Short;
				Report(FString::Printf(TEXT("  %s returns %d of %d"), *One.Class->GetName(), Got, Paid.Amount));
			}
		}
	}
	Expect(Seen > 0 && Short == 0, FString::Printf(TEXT("%s refunds %d parts, %d short"), *Factory.Name, Seen, Short));
}

// 밖에서 유체를 받는 파이프를 왼쪽부터 재료의 순서대로 짝짓는다.
void ACheckActor::FindPipes(FFactory& Factory)
{
	Factory.Pipes.Reset();
	Factory.Drains.Reset();
	for (const FBuiltPart& One : Factory.Built)
	{
		const AFGBuildablePipeline* Pipe = Cast<AFGBuildablePipeline>(One.Actor.Get());
		if (Pipe != nullptr && !Pipe->GetPipeConnection0()->IsConnected())
		{
			Factory.Pipes.Add({Pipe->GetPipeConnection0()});
		}
		if (Pipe != nullptr && !Pipe->GetPipeConnection1()->IsConnected())
		{
			const bool bMade = MakesFluid(Factory.Request.Item);
			Factory.Drains.Add({Pipe->GetPipeConnection1(), bMade ? Game.ProductOf(Factory.Request.Item) : Game.ByproductOf(Factory.Request), (bMade ? Factory.Plan.MaxPerMinute : Factory.Plan.ByproductPerMinute) / FMath::Max(1, OutsideBeltsOf(Factory.Plan).FluidOut)});
		}
	}
	Factory.Pipes.Sort([&](const FPipeInlet& A, const FPipeInlet& B) { return Factory.Site.InverseTransformPosition(A.Port->GetConnectorLocation()).Y < Factory.Site.InverseTransformPosition(B.Port->GetConnectorLocation()).Y; });
	const TArray<TSubclassOf<UFGItemDescriptor>> Raws = Game.RawsOf(Factory.Request);
	TArray<int32> Fluids;
	for (int32 Index = 0; Index < Raws.Num(); ++Index)
	{
		if (IsFluid(Factory.Plan.Raws[Index]))
		{
			Fluids.Add(Index);
		}
	}
	for (int32 Index = 0; Index < Factory.Pipes.Num() && !Fluids.IsEmpty(); ++Index)
	{
		const int32 Raw = Fluids[Index % Fluids.Num()];
		Factory.Pipes[Index].Item = Raws[Raw];
		Factory.Pipes[Index].PerMinute = Factory.Plan.Raws[Raw].PerMinute * Fluids.Num() / Factory.Pipes.Num();
	}
	Expect(Factory.Pipes.Num() == OutsideBeltsOf(Factory.Plan).Water, FString::Printf(TEXT("%s has %d open pipes"), *Factory.Name, Factory.Pipes.Num()));
	Expect(Factory.Drains.Num() == OutsideBeltsOf(Factory.Plan).FluidOut, FString::Printf(TEXT("%s has %d pipes going out"), *Factory.Name, Factory.Drains.Num()));
}

// 저장할 때보다 완제품이 늘었으면 그사이 게임이 혼자 만든 것이다.
void ACheckActor::CheckStock()
{
	for (const FFactory& Factory : Factories)
	{
		const FString Head = FString::Printf(TEXT("stocked %s "), *Factory.Name);
		const FString* Line = Lines.FindByPredicate([&](const FString& One) { return One.StartsWith(Head); });
		const int32 Before = Line != nullptr ? FCString::Atoi(*Line->RightChop(Head.Len())) : MAX_int32;
		const int32 Now = MadeBy(Factory);
		Expect(Line != nullptr && Now - Before >= Factory.Request.PerMinute * ReloadCheck::LeastMinutes, FString::Printf(TEXT("%s made %d without mods, %.1f per minute planned"), *Factory.Name, Now - Before, Factory.Request.PerMinute));
	}
}

// 불러온 세상에서 이 공장의 건물과, 원료와 완제품을 담는 상자를 다시 찾는다.
void ACheckActor::Reattach(FFactory& Factory, bool bBoxed)
{
	const FBox Inside = FBox(FVector(-300.0, -100.0, -300.0), FVector(Factory.Plan.DepthTiles * TileMeters + 3.0, Factory.Plan.WidthTiles * TileMeters + 1.0, Factory.Plan.HeightMeters + 10.0) * 100.0);
	// 상자는 바깥 벨트마다 하나씩 12 m 간격으로 있다.
	const auto Belts = static_cast<int32>(std::count_if(Factory.Plan.Connections.begin(), Factory.Plan.Connections.end(), [](const Connection& Link) { return Link.Kind == Part::Belt && (!Link.From.Placement || !Link.To.Placement); }));
	for (TActorIterator<AFGBuildable> One(GetWorld()); One; ++One)
	{
		const FVector At = Factory.Site.InverseTransformPosition(One->GetActorLocation());
		if (AFGBuildableStorage* Box = Cast<AFGBuildableStorage>(*One))
		{
			if (FMath::Abs(At.Y) > 1000.0 || At.X < 0.0 || At.X > (Belts + 0.5) * 1200.0)
			{
				continue;
			}
			TInlineComponentArray<UFGFactoryConnectionComponent*> Ports(Box);
			const bool bGives = Ports.ContainsByPredicate([](const UFGFactoryConnectionComponent* Port) { return Port->IsConnected() && Port->GetDirection() == EFactoryConnectionDirection::FCD_OUTPUT; });
			if (!bGives)
			{
				Factory.Outlets.Add(Box);
				continue;
			}
			TArray<FInventoryStack> Held;
			Box->GetStorageInventory()->GetInventoryStacks(Held);
			Held.IsEmpty() ? Fail(FString::Printf(TEXT("%s empty box %s"), *Factory.Name, *At.ToString())) : static_cast<void>(Factory.Inlets.Add({Box, Held[0].Item.GetItemClass()}));
		}
		else if (Inside.IsInside(At))
		{
			const AFGBuildableWire* Wire = Cast<AFGBuildableWire>(*One);
			const auto IsOutside = [&](const UFGCircuitConnectionComponent* End) { return End == nullptr || !Inside.IsInside(Factory.Site.InverseTransformPosition(End->GetOwner()->GetActorLocation())); };
			if (One->GetIsLightweightTemporary() || (Wire != nullptr && (IsOutside(Wire->GetConnection(0)) || IsOutside(Wire->GetConnection(1)))))
			{
				continue;
			}
			Factory.Built.Add({*One, One->GetClass(), One->GetBuiltWithRecipe(), One->GetActorTransform()});
		}
	}
	for (const auto& [Class, Instances] : AFGLightweightBuildableSubsystem::Get(GetWorld())->GetAllLightweightBuildableInstances())
	{
		for (const FRuntimeBuildableInstanceData& One : Instances)
		{
			if (One.BuiltWithRecipe != nullptr && Inside.IsInside(Factory.Site.InverseTransformPosition(One.Transform.GetLocation())))
			{
				Factory.Built.Add({nullptr, Class, One.BuiltWithRecipe, One.Transform});
			}
		}
	}
	FindPipes(Factory);
	const int32 Boxes = bBoxed ? Belts : 0;
	Expect(Factory.Inlets.Num() + Factory.Outlets.Num() == Boxes, FString::Printf(TEXT("found %s parts %d inlets %d outlets %d of %d boxes"), *Factory.Name, Factory.Built.Num(), Factory.Inlets.Num(), Factory.Outlets.Num(), Boxes));
}
