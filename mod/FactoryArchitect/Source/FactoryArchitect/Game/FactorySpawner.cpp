#include "FactorySpawner.h"

#include "Buildables/FGBuildableAttachmentMerger.h"
#include "Buildables/FGBuildableAttachmentSplitter.h"
#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableFoundation.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableWire.h"
#include "Engine/World.h"
#include "FGBuildableSubsystem.h"
#include "FGCentralStorageSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGFactoryConnectionComponent.h"
#include "FGInventoryComponent.h"
#include "FGInventoryLibrary.h"
#include "FGLightweightBuildableSubsystem.h"
#include "FGPlayerState.h"
#include "FGPowerConnectionComponent.h"
#include "FGRecipeManager.h"
#include "Resources/FGBuildingDescriptor.h"

DEFINE_LOG_CATEGORY(LogFactoryArchitect);

namespace ArchitectGame
{
using namespace FactoryArchitect;

namespace
{
constexpr double Meter = 100.0;
constexpr double FloorHalfHeight = 50.0;
constexpr double PortTolerance = 5.0;

struct FPartSource
{
	Part Kind;
	const TCHAR* Folder;
	const TCHAR* Recipe;
};

const FPartSource PartSources[] = {
	{Part::Smelter, TEXT(""), TEXT("Recipe_SmelterBasicMk1")},
	{Part::Constructor, TEXT(""), TEXT("Recipe_ConstructorMk1")},
	{Part::Splitter, TEXT(""), TEXT("Recipe_ConveyorAttachmentSplitter")},
	{Part::Merger, TEXT(""), TEXT("Recipe_ConveyorAttachmentMerger")},
	{Part::Belt, TEXT(""), TEXT("Recipe_ConveyorBeltMk1")},
	{Part::PowerPole, TEXT(""), TEXT("Recipe_PowerPoleMk1")},
	{Part::PowerLine, TEXT(""), TEXT("Recipe_PowerLine")},
	{Part::Floor, TEXT("Foundations/"), TEXT("Recipe_Foundation_8x1_01")},
	{Part::Wall, TEXT("Walls/"), TEXT("Recipe_Wall_8x4_01")},
	{Part::WindowWall, TEXT("Walls/"), TEXT("Recipe_Wall_Window_8x4_01")},
	{Part::BeltWall, TEXT("Walls/"), TEXT("Recipe_Wall_Conveyor_8x4_03")},
	{Part::LowWall, TEXT("Walls/"), TEXT("Recipe_Wall_Orange_8x1")},
	{Part::TriangleHighLeft, TEXT("Walls/"), TEXT("Recipe_Wall_Orange_Tris_8x2")},
	{Part::TriangleHighRight, TEXT("Walls/"), TEXT("Recipe_Wall_Orange_Tris_8x2")},
	{Part::SlopedRoof, TEXT("Roof/"), TEXT("Recipe_Roof_Orange_03")},
	{Part::FlatRoof, TEXT("Roof/"), TEXT("Recipe_Roof_Orange_01")},
	{Part::Pillar, TEXT("Foundations/"), TEXT("Recipe_PillarMiddle_Concrete")},
};
static_assert(UE_ARRAY_COUNT(PartSources) == PartCount);

struct FRecipeSource
{
	RecipeKind Kind;
	const TCHAR* Folder;
	const TCHAR* Recipe;
};

const FRecipeSource RecipeSources[] = {
	{RecipeKind::IronIngot, TEXT("Smelter/"), TEXT("Recipe_IngotIron")},
	{RecipeKind::IronPlate, TEXT("Constructor/"), TEXT("Recipe_IronPlate")},
	{RecipeKind::IronRod, TEXT("Constructor/"), TEXT("Recipe_IronRod")},
	{RecipeKind::Screw, TEXT("Constructor/"), TEXT("Recipe_Screw")},
};
static_assert(UE_ARRAY_COUNT(RecipeSources) == RecipeCount);

template <typename T>
bool SizeMatches()
{
	const int32 Expected = static_cast<int32>(sizeof(T));
	const int32 Actual = T::StaticClass()->GetStructureSize();
	Step(FString::Printf(TEXT("layout %s header=%d game=%d %s"), *T::StaticClass()->GetName(), Expected, Actual, Expected == Actual ? TEXT("OK") : TEXT("MISMATCH")));
	return Expected == Actual;
}

template <typename T>
TSubclassOf<T> LoadGameClass(const FString& Folder, const FString& Name)
{
	UClass* Class = LoadClass<T>(nullptr, *FString::Printf(TEXT("/Game/FactoryGame/%s%s.%s_C"), *Folder, *Name, *Name));
	if (Class == nullptr)
	{
		Step(FString::Printf(TEXT("MISSING CLASS %s%s"), *Folder, *Name));
	}
	return Class;
}

// 건물 클래스를 레시피의 산출물에서 얻어야 해체할 때 돌려받는 재료가 실제 건물과 어긋나지 않는다.
FPart LoadPart(const FString& Folder, const FString& RecipeName)
{
	FPart Result;
	Result.Recipe = LoadGameClass<UFGRecipe>(TEXT("Recipes/Buildings/") + Folder, RecipeName);
	if (Result.Recipe)
	{
		const TArray<FItemAmount> Products = UFGRecipe::GetProducts(Result.Recipe);
		if (Products.Num() > 0 && Products[0].ItemClass && Products[0].ItemClass->IsChildOf<UFGBuildingDescriptor>())
		{
			Result.Class = UFGBuildingDescriptor::GetBuildableClass(TSubclassOf<UFGBuildingDescriptor>(Products[0].ItemClass.Get()));
			Result.Name = UFGItemDescriptor::GetItemName(Products[0].ItemClass);
		}
	}
	if (!Result.IsValid())
	{
		Step(FString::Printf(TEXT("MISSING PART %s"), *RecipeName));
	}
	return Result;
}

double YawOf(Direction Facing)
{
	switch (Facing)
	{
	case Direction::Back: return 0.0;
	case Direction::Right: return 90.0;
	case Direction::Front: return 180.0;
	default: return -90.0;
	}
}

// 에셋마다 앞쪽으로 삼은 축이 다르다.
double AssetYaw(Part Kind)
{
	switch (Kind)
	{
	case Part::Smelter:
	case Part::Constructor: return -90.0;
	case Part::SlopedRoof:
	case Part::TriangleHighRight: return 180.0;
	default: return 0.0;
	}
}

FVector ToLocal(const Vector& Position) { return FVector(Position.X, Position.Y, Position.Z) * Meter; }

FTransform LocalTransform(const Placement& Item)
{
	FVector Local = ToLocal(Item.Position);
	if (Item.Kind == Part::Floor)
	{
		Local.Z -= FloorHalfHeight;
	}
	return FTransform(FRotator(0.0, YawOf(Item.Facing) + AssetYaw(Item.Kind), 0.0), Local);
}

// 모서리 경사로와 곡면 토대도 클래스와 크기 값이 평평한 토대와 같아 이름으로만 가려진다.
bool IsFlatFloor(const UClass& Class)
{
	const FString Name = Class.GetName();
	return Class.IsChildOf<AFGBuildableFoundation>() && (Name.StartsWith(TEXT("Build_Foundation")) || Name.StartsWith(TEXT("Build_Flat_Frame")));
}

class FSpawner
{
public:
	FSpawner(UWorld& InWorld, const FGameParts& InGame, const FTransform& InSite, FBuildOutcome& InOutcome) : World(InWorld), Game(InGame), Site(InSite), Outcome(InOutcome) {}

	bool Fail(const FString& Problem)
	{
		Step(FString::Printf(TEXT("FAIL %s"), *Problem));
		if (Outcome.Problem.IsEmpty())
		{
			Outcome.Problem = Problem;
		}
		return false;
	}

	AFGBuildable* Spawn(const FPart& What, const FTransform& Transform, TArray<FBuiltPart>& Into)
	{
		AFGBuildable* Building = AFGBuildableSubsystem::Get(&World)->BeginSpawnBuildable(What.Class, Transform);
		if (Building == nullptr)
		{
			Fail(FString::Printf(TEXT("spawn %s"), *What.Class->GetName()));
			return nullptr;
		}
		Building->SetBuiltWithRecipe(What.Recipe);
		Into.Add({Building, What.Class, What.Recipe, Transform});
		Building->FinishSpawning(Transform);
		return Building;
	}

	FTransform WorldTransform(const FVector& Local, double Yaw) const { return FTransform(FRotator(0.0, Yaw, 0.0), Local) * Site; }

	UFGFactoryConnectionComponent* FindPort(const AFGBuildable& Building, const FVector& WorldPosition, EFactoryConnectionDirection Direction)
	{
		TInlineComponentArray<UFGFactoryConnectionComponent*> Ports(&Building);
		for (UFGFactoryConnectionComponent* Port : Ports)
		{
			if (Port->GetDirection() == Direction && !Port->IsConnected() && FVector::Dist(Port->GetConnectorLocation(), WorldPosition) <= PortTolerance)
			{
				return Port;
			}
		}
		for (const UFGFactoryConnectionComponent* Port : Ports)
		{
			Step(FString::Printf(TEXT("port %s direction=%d connected=%d at=%s wanted=%s"), *Port->GetName(), static_cast<int32>(Port->GetDirection()), Port->IsConnected(),
				*Site.InverseTransformPosition(Port->GetConnectorLocation()).ToString(), *Site.InverseTransformPosition(WorldPosition).ToString()));
		}
		Fail(FString::Printf(TEXT("no port on %s"), *Building.GetName()));
		return nullptr;
	}

	AFGBuildableConveyorBelt* Belt(const FVector& Start, const FVector& End, AFGBuildable* From, AFGBuildable* To, TArray<FBuiltPart>& Into)
	{
		UFGFactoryConnectionComponent* Out = From != nullptr ? FindPort(*From, Start, EFactoryConnectionDirection::FCD_OUTPUT) : nullptr;
		UFGFactoryConnectionComponent* In = To != nullptr ? FindPort(*To, End, EFactoryConnectionDirection::FCD_INPUT) : nullptr;
		if ((From != nullptr && Out == nullptr) || (To != nullptr && In == nullptr))
		{
			return nullptr;
		}

		const FPart& What = Game.Parts[static_cast<std::size_t>(Part::Belt)];
		const FTransform Transform(Start);
		AFGBuildableConveyorBelt* Line = Cast<AFGBuildableConveyorBelt>(AFGBuildableSubsystem::Get(&World)->BeginSpawnBuildable(What.Class, Transform));
		if (Line == nullptr)
		{
			Fail(TEXT("spawn belt"));
			return nullptr;
		}
		Line->SetBuiltWithRecipe(What.Recipe);
		Into.Add({Line, What.Class, What.Recipe, Transform});
		const FVector Span = End - Start;
		TArray<FSplinePointData>& Points = *Line->GetMutableSplinePointData();
		Points.Reset();
		Points.Add(FSplinePointData(FVector::ZeroVector, Span));
		Points.Add(FSplinePointData(Span, Span));
		Line->FinishSpawning(Transform);

		if ((Out != nullptr && !Join(*Out, *Line->GetConnection0())) || (In != nullptr && !Join(*Line->GetConnection1(), *In)))
		{
			return nullptr;
		}
		return Line;
	}

	bool Join(UFGFactoryConnectionComponent& From, UFGFactoryConnectionComponent& To)
	{
		if (!From.CanConnectTo(&To))
		{
			return Fail(FString::Printf(TEXT("cannot connect %s to %s"), *From.GetPathName(), *To.GetPathName()));
		}
		From.SetConnection(&To);
		return From.IsConnected() && To.IsConnected() ? true : Fail(TEXT("belt connection did not hold"));
	}

	bool Wire(const AActor& From, const AActor& To, TArray<FBuiltPart>& Into)
	{
		UFGPowerConnectionComponent* First = From.FindComponentByClass<UFGPowerConnectionComponent>();
		UFGPowerConnectionComponent* Second = To.FindComponentByClass<UFGPowerConnectionComponent>();
		if (First == nullptr || Second == nullptr || First->GetNumFreeConnections() < 1 || Second->GetNumFreeConnections() < 1)
		{
			return Fail(FString::Printf(TEXT("no free power connection %s -> %s"), *From.GetName(), *To.GetName()));
		}
		const FPart& What = Game.Parts[static_cast<std::size_t>(Part::PowerLine)];
		const FTransform Transform(First->GetComponentLocation());
		AFGBuildableWire* Line = Cast<AFGBuildableWire>(AFGBuildableSubsystem::Get(&World)->BeginSpawnBuildable(What.Class, Transform));
		if (Line == nullptr)
		{
			return Fail(TEXT("spawn wire"));
		}
		Line->SetBuiltWithRecipe(What.Recipe);
		Into.Add({Line, What.Class, What.Recipe, Transform});
		const bool bConnected = Line->Connect(First, Second);
		Line->FinishSpawning(Transform);
		return bConnected ? true : Fail(TEXT("wire did not connect"));
	}

	UWorld& World;
	const FGameParts& Game;
	const FTransform Site;
	FBuildOutcome& Outcome;
};

const TArray<FRuntimeBuildableInstanceData>* LightweightsOf(UWorld& World, TSubclassOf<AFGBuildable> Class)
{
	const AFGLightweightBuildableSubsystem* Subsystem = AFGLightweightBuildableSubsystem::Get(&World);
	return Subsystem != nullptr ? Subsystem->GetAllLightweightBuildableInstances().Find(Class) : nullptr;
}

int32 FindLightweight(UWorld& World, const FBuiltPart& Built)
{
	const TArray<FRuntimeBuildableInstanceData>* Instances = LightweightsOf(World, Built.Class);
	return Instances == nullptr ? INDEX_NONE : Instances->IndexOfByPredicate([&](const FRuntimeBuildableInstanceData& Data) {
		return Data.BuiltWithRecipe != nullptr && Data.Transform.Equals(Built.Transform, 0.5);
	});
}

bool IsLiveActor(const FBuiltPart& Built)
{
	return Built.Actor.IsValid() && !Built.Actor->IsActorBeingDestroyed();
}
}

void Step(const FString& Text)
{
	UE_LOG(LogFactoryArchitect, Display, TEXT("%s"), *Text);
	GLog->Flush();
}

bool LayoutMatches()
{
	bool bMatches = SizeMatches<AFGBuildable>();
	bMatches &= SizeMatches<AFGBuildableManufacturer>();
	bMatches &= SizeMatches<AFGBuildableConveyorBelt>();
	bMatches &= SizeMatches<AFGBuildableAttachmentSplitter>();
	bMatches &= SizeMatches<AFGBuildableAttachmentMerger>();
	bMatches &= SizeMatches<AFGBuildableWire>();
	bMatches &= SizeMatches<AFGBuildableFactory>();
	bMatches &= SizeMatches<AFGBuildableFoundation>();
	bMatches &= SizeMatches<AFGBuildableSubsystem>();
	bMatches &= SizeMatches<AFGLightweightBuildableSubsystem>();
	const int32 InstanceSize = FRuntimeBuildableInstanceData::StaticStruct()->GetStructureSize();
	const bool bInstanceMatches = InstanceSize == static_cast<int32>(sizeof(FRuntimeBuildableInstanceData));
	Step(FString::Printf(TEXT("layout RuntimeBuildableInstanceData header=%d game=%d %s"), static_cast<int32>(sizeof(FRuntimeBuildableInstanceData)), InstanceSize, bInstanceMatches ? TEXT("OK") : TEXT("MISMATCH")));
	bMatches &= bInstanceMatches;
	bMatches &= SizeMatches<UFGFactoryConnectionComponent>();
	bMatches &= SizeMatches<UFGPowerConnectionComponent>();
	bMatches &= SizeMatches<UFGInventoryComponent>();
	bMatches &= SizeMatches<UFGRecipe>();
	bMatches &= SizeMatches<AFGCentralStorageSubsystem>();
	bMatches &= SizeMatches<AFGRecipeManager>();
	bMatches &= SizeMatches<AFGCharacterPlayer>();
	bMatches &= SizeMatches<AFGPlayerState>();
	return bMatches;
}

bool FGameParts::Load(UWorld& World)
{
	Items.Reset();
	Catalog = FactoryArchitect::Catalog();
	bool bLoaded = true;
	const auto ItemIdOf = [&](TSubclassOf<UFGItemDescriptor> Item) { return static_cast<ItemId>(Items.AddUnique(Item)); };

	for (const FPartSource& Source : PartSources)
	{
		const std::size_t Index = static_cast<std::size_t>(Source.Kind);
		Parts[Index] = LoadPart(Source.Folder, Source.Recipe);
		if (!Parts[Index].IsValid())
		{
			bLoaded = false;
			continue;
		}
		for (const FItemAmount& Cost : UFGRecipe::GetIngredients(&World, Parts[Index].Recipe))
		{
			Catalog.Cost[Index].push_back({ItemIdOf(Cost.ItemClass), Cost.Amount});
			Step(FString::Printf(TEXT("cost %s %s x%d"), Source.Recipe, *Cost.ItemClass->GetName(), Cost.Amount));
		}
	}
	for (const FRecipeSource& Source : RecipeSources)
	{
		const std::size_t Index = static_cast<std::size_t>(Source.Kind);
		Recipes[Index] = LoadGameClass<UFGRecipe>(FString(TEXT("Recipes/")) + Source.Folder, Source.Recipe);
		if (!Recipes[Index])
		{
			bLoaded = false;
			continue;
		}
		const TArray<FItemAmount> In = UFGRecipe::GetIngredients(&World, Recipes[Index]);
		const TArray<FItemAmount> Out = UFGRecipe::GetProducts(Recipes[Index]);
		if (In.Num() != 1 || Out.Num() != 1)
		{
			Step(FString::Printf(TEXT("unexpected recipe %s"), Source.Recipe));
			bLoaded = false;
			continue;
		}
		Production[Index] = ProductionRecipe{UFGRecipe::GetManufacturingDuration(Recipes[Index]), static_cast<double>(In[0].Amount), static_cast<double>(Out[0].Amount)};
	}
	if (!bLoaded)
	{
		return false;
	}

	const auto MegawattsOf = [&](Part Kind) {
		const AFGBuildableFactory* Machine = Cast<AFGBuildableFactory>(Parts[static_cast<std::size_t>(Kind)].Class.GetDefaultObject());
		return Machine != nullptr ? Machine->GetProducingPowerConsumptionBase() : 0.0f;
	};
	Catalog.SmelterMegawatts = MegawattsOf(Part::Smelter);
	Catalog.ConstructorMegawatts = MegawattsOf(Part::Constructor);
	const AFGBuildableConveyorBelt* Belt = Cast<AFGBuildableConveyorBelt>(Parts[static_cast<std::size_t>(Part::Belt)].Class.GetDefaultObject());
	const AFGBuildableWire* Line = Cast<AFGBuildableWire>(Parts[static_cast<std::size_t>(Part::PowerLine)].Class.GetDefaultObject());
	if (Belt == nullptr || Line == nullptr)
	{
		return false;
	}
	// 벨트 속력은 분당 운반량의 두 배로 저장된다.
	Catalog.BeltPerMinute = Belt->GetSpeed() / 2.0;
	Catalog.BeltMetersPerCost = Belt->GetMeshLength() / Meter;
	Catalog.PowerLineMetersPerCost = Line->mLengthPerCost / Meter;
	Step(FString::Printf(TEXT("catalog smelter=%.1fMW constructor=%.1fMW belt=%.1f/min beltUnit=%.1fm wireUnit=%.1fm"), Catalog.SmelterMegawatts, Catalog.ConstructorMegawatts, Catalog.BeltPerMinute,
		Catalog.BeltMetersPerCost, Catalog.PowerLineMetersPerCost));
	return true;
}

void FGameParts::UpdateUnlocks(UWorld& World)
{
	const AFGRecipeManager* Manager = AFGRecipeManager::Get(&World);
	for (std::size_t Index = 0; Index < PartCount; ++Index)
	{
		Catalog.Unlocked[Index] = Manager != nullptr && Manager->IsRecipeAvailable(Parts[Index].Recipe);
	}
	for (std::size_t Index = 0; Index < RecipeCount; ++Index)
	{
		Catalog.Recipes[Index].reset();
		if (Manager != nullptr && Manager->IsRecipeAvailable(Recipes[Index]))
		{
			Catalog.Recipes[Index] = Production[Index];
		}
	}
}

std::vector<ItemAmount> FGameParts::Owned(const AFGCharacterPlayer& Player) const
{
	const AFGCentralStorageSubsystem* Central = AFGCentralStorageSubsystem::Get(Player.GetWorld());
	std::vector<ItemAmount> Result;
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		const int32 Carried = Player.GetInventory() != nullptr ? Player.GetInventory()->GetNumItems(Items[Index]) : 0;
		const int32 Stored = Central != nullptr ? Central->GetNumItemsFromCentralStorage(Items[Index]) : 0;
		Result.push_back({static_cast<ItemId>(Index), Carried + Stored});
	}
	return Result;
}

void FGameParts::Consume(const AFGCharacterPlayer& Player, const std::vector<ItemAmount>& Cost) const
{
	UFGInventoryComponent* Inventory = Player.GetInventory();
	const AFGPlayerState* State = Player.GetPlayerState<AFGPlayerState>();
	if (Inventory == nullptr || Inventory->GetNoBuildCost())
	{
		return;
	}
	const bool bInventoryFirst = State == nullptr || State->GetTakeFromInventoryBeforeCentralStorage();
	const std::vector<ItemAmount> Before = Owned(Player);
	for (const ItemAmount& Item : Cost)
	{
		UFGInventoryLibrary::GrabItemsFromInventoryAndCentralStorage(Inventory, AFGCentralStorageSubsystem::Get(Player.GetWorld()), bInventoryFirst, Items[static_cast<int32>(Item.Item)], Item.Amount);
	}
	const std::vector<ItemAmount> After = Owned(Player);
	for (const ItemAmount& Item : Cost)
	{
		Step(FString::Printf(TEXT("consume %s x%d owned %d -> %d"), *Items[static_cast<int32>(Item.Item)]->GetName(), Item.Amount, Before[Item.Item].Amount, After[Item.Item].Amount));
	}
}

FText FGameParts::NameOf(const Locked& Locked) const
{
	if (const Part* Kind = std::get_if<Part>(&Locked.Missing))
	{
		return Parts[static_cast<std::size_t>(*Kind)].Name;
	}
	return UFGRecipe::GetRecipeName(Recipes[static_cast<std::size_t>(std::get<RecipeKind>(Locked.Missing))]);
}

std::vector<FloorTile> NearbyFloors(UWorld& World, const FVector& Center, double Radius)
{
	std::vector<FloorTile> Floors;
	const AFGLightweightBuildableSubsystem* Subsystem = AFGLightweightBuildableSubsystem::Get(&World);
	if (Subsystem == nullptr)
	{
		return Floors;
	}
	for (const auto& Entry : Subsystem->GetAllLightweightBuildableInstances())
	{
		const UClass* Class = Entry.Key.Get();
		if (Class == nullptr || !IsFlatFloor(*Class))
		{
			continue;
		}
		const AFGBuildableFoundation* Defaults = Class->GetDefaultObject<AFGBuildableFoundation>();
		if (Defaults->mWidth != TileMeters * Meter || Defaults->mDepth != TileMeters * Meter)
		{
			continue;
		}
		for (const FRuntimeBuildableInstanceData& Data : Entry.Value)
		{
			const FVector Location = Data.Transform.GetLocation();
			if (Data.BuiltWithRecipe == nullptr || FVector::DistSquared(Location, Center) > Radius * Radius)
			{
				continue;
			}
			Floors.push_back({Location.X / Meter, Location.Y / Meter, (Location.Z + Defaults->mHeight / 2.0) / Meter, Data.Transform.Rotator().Yaw});
		}
	}
	return Floors;
}

std::vector<std::size_t> CoveredWalls(UWorld& World, const FGameParts& Game, const Plan& Plan, const FTransform& Site)
{
	constexpr double SamePlace = 10.0;
	const auto IsWhole = [](Part Kind) { return Kind == Part::Wall || Kind == Part::WindowWall; };
	std::vector<std::size_t> Covered;
	for (std::size_t Index = 0; Index < Plan.Placements.size(); ++Index)
	{
		const Placement& Item = Plan.Placements[Index];
		if (!IsWhole(Item.Kind) && Item.Kind != Part::LowWall)
		{
			continue;
		}
		const FTransform Wanted = LocalTransform(Item) * Site;
		const auto StandsIn = [&](Part Existing) {
			const TArray<FRuntimeBuildableInstanceData>* Instances = LightweightsOf(World, Game.Parts[static_cast<std::size_t>(Existing)].Class);
			return Instances != nullptr && Instances->ContainsByPredicate([&](const FRuntimeBuildableInstanceData& Data) {
				return Data.BuiltWithRecipe != nullptr && FVector::DistSquared(Data.Transform.GetLocation(), Wanted.GetLocation()) < SamePlace * SamePlace
					&& FMath::Abs(FVector::DotProduct(Data.Transform.GetUnitAxis(EAxis::X), Wanted.GetUnitAxis(EAxis::X))) > 0.99;
			});
		};
		if (IsWhole(Item.Kind) ? StandsIn(Part::Wall) || StandsIn(Part::WindowWall) : StandsIn(Item.Kind))
		{
			Covered.push_back(Index);
		}
	}
	return Covered;
}

FBuildOutcome Build(UWorld& World, const FGameParts& Game, const Plan& Plan, const FTransform& Site, const TArray<FVector>& Pillars)
{
	FBuildOutcome Outcome;
	FSpawner Spawner(World, Game, Site, Outcome);
	Step(FString::Printf(TEXT("build start lines=%d placements=%d connections=%d pillars=%d site=%s"), Plan.Lines, static_cast<int32>(Plan.Placements.size()), static_cast<int32>(Plan.Connections.size()), Pillars.Num(), *Site.ToString()));

	std::vector<AFGBuildable*> Actors(Plan.Placements.size(), nullptr);
	const auto PlaceAll = [&](bool bShell) {
		for (std::size_t Index = 0; Index < Plan.Placements.size(); ++Index)
		{
			const Placement& Item = Plan.Placements[Index];
			if ((Item.Kind >= Part::Floor) != bShell)
			{
				continue;
			}
			AFGBuildable* Building = Spawner.Spawn(Game.Parts[static_cast<std::size_t>(Item.Kind)], LocalTransform(Item) * Site, Outcome.Built);
			if (Building == nullptr)
			{
				return false;
			}
			Actors[Index] = Building;
			if (Item.Recipe)
			{
				AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Building);
				if (Machine == nullptr)
				{
					return Spawner.Fail(TEXT("machine class"));
				}
				Machine->SetRecipe(Game.Recipes[static_cast<std::size_t>(*Item.Recipe)]);
			}
		}
		return true;
	};
	const auto ActorOf = [&](const Endpoint& End) { return End.Placement ? Actors[*End.Placement] : nullptr; };
	const auto ConnectAll = [&](Part Kind) {
		for (const Connection& Link : Plan.Connections)
		{
			if (Link.Kind != Kind)
			{
				continue;
			}
			const bool bConnected = Kind == Part::Belt
				? Spawner.Belt(Site.TransformPosition(ToLocal(Link.From.Position)), Site.TransformPosition(ToLocal(Link.To.Position)), ActorOf(Link.From), ActorOf(Link.To), Outcome.Built) != nullptr
				: Spawner.Wire(*ActorOf(Link.From), *ActorOf(Link.To), Outcome.Built);
			if (!bConnected)
			{
				return false;
			}
		}
		return true;
	};

	Step(TEXT("build equipment"));
	bool bBuilt = PlaceAll(false);
	Step(TEXT("build belts"));
	bBuilt = bBuilt && ConnectAll(Part::Belt);
	Step(TEXT("build wires"));
	bBuilt = bBuilt && ConnectAll(Part::PowerLine);
	Step(TEXT("build shell"));
	bBuilt = bBuilt && PlaceAll(true);
	for (int32 Index = 0; bBuilt && Index < Pillars.Num(); ++Index)
	{
		bBuilt = Spawner.Spawn(Game.Parts[static_cast<std::size_t>(Part::Pillar)], Spawner.WorldTransform(Pillars[Index], 0.0), Outcome.Built) != nullptr;
	}
	Outcome.bSucceeded = bBuilt;
	Step(FString::Printf(TEXT("build end success=%d built=%d"), bBuilt, Outcome.Built.Num()));
	return Outcome;
}

void Remove(UWorld& World, const TArray<FBuiltPart>& Built)
{
	int32 Actors = 0;
	int32 Lightweights = 0;
	int32 Missing = 0;
	for (int32 Index = Built.Num() - 1; Index >= 0; --Index)
	{
		const FBuiltPart& Item = Built[Index];
		const int32 Lightweight = FindLightweight(World, Item);
		if (Lightweight != INDEX_NONE)
		{
			FLightweightBuildableInstanceRef Reference;
			Reference.Initialize(AFGLightweightBuildableSubsystem::Get(&World), Item.Class, Lightweight);
			Lightweights += Reference.Remove() ? 1 : 0;
		}
		else if (IsLiveActor(Item))
		{
			IFGDismantleInterface::Execute_Dismantle(Item.Actor.Get());
			++Actors;
		}
		else
		{
			++Missing;
		}
	}
	Step(FString::Printf(TEXT("remove total=%d actors=%d lightweights=%d missing=%d"), Built.Num(), Actors, Lightweights, Missing));
}

int32 CountRemaining(UWorld& World, const TArray<FBuiltPart>& Built)
{
	int32 Remaining = 0;
	for (const FBuiltPart& Item : Built)
	{
		if (IsLiveActor(Item) || FindLightweight(World, Item) != INDEX_NONE)
		{
			Step(FString::Printf(TEXT("remaining %s at %s"), *Item.Class->GetName(), *Item.Transform.GetLocation().ToString()));
			++Remaining;
		}
	}
	return Remaining;
}
}
