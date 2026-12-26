#include "FactorySpawner.h"

#include "Buildables/FGBuildableAttachmentMerger.h"
#include "Buildables/FGBuildableAttachmentSplitter.h"
#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableConveyorLift.h"
#include "Buildables/FGBuildableFoundation.h"
#include "Buildables/FGBuildableLightSource.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableStorage.h"
#include "Buildables/FGBuildableWidgetSign.h"
#include "Buildables/FGBuildableWire.h"
#include "Engine/World.h"
#include "FGBuildableSubsystem.h"
#include "FGCentralStorageSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGFactoryConnectionComponent.h"
#include "FGIconDatabaseSubsystem.h"
#include "FGInventoryComponent.h"
#include "FGInventoryLibrary.h"
#include "FGLightweightBuildableSubsystem.h"
#include "FGPlayerState.h"
#include "FGPowerConnectionComponent.h"
#include "FGRecipeManager.h"
#include "Misc/Paths.h"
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
constexpr int32 TrialStacks = 3;

struct FPartSource
{
	Part Kind;
	const TCHAR* Recipe;
};

const FPartSource EquipmentSources[] = {
	{Part::Smelter, TEXT("Recipes/Buildings/Recipe_SmelterBasicMk1")},
	{Part::Constructor, TEXT("Recipes/Buildings/Recipe_ConstructorMk1")},
	{Part::Assembler, TEXT("Recipes/Buildings/Recipe_AssemblerMk1")},
	{Part::Splitter, TEXT("Recipes/Buildings/Recipe_ConveyorAttachmentSplitter")},
	{Part::Merger, TEXT("Recipes/Buildings/Recipe_ConveyorAttachmentMerger")},
	{Part::Belt, TEXT("Recipes/Buildings/Recipe_ConveyorBeltMk1")},
	{Part::PowerPole, TEXT("Recipes/Buildings/Recipe_PowerPoleMk1")},
	{Part::PowerLine, TEXT("Recipes/Buildings/Recipe_PowerLine")},
};
static_assert(UE_ARRAY_COUNT(EquipmentSources) == static_cast<std::size_t>(Part::Floor));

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
	{RecipeKind::CopperIngot, TEXT("Smelter/"), TEXT("Recipe_IngotCopper")},
	{RecipeKind::CopperSheet, TEXT("Constructor/"), TEXT("Recipe_CopperSheet")},
	{RecipeKind::Wire, TEXT("Constructor/"), TEXT("Recipe_Wire")},
	{RecipeKind::Cable, TEXT("Constructor/"), TEXT("Recipe_Cable")},
	{RecipeKind::Concrete, TEXT("Constructor/"), TEXT("Recipe_Concrete")},
	{RecipeKind::ReinforcedPlate, TEXT("Assembler/"), TEXT("Recipe_IronPlateReinforced")},
	{RecipeKind::Rotor, TEXT("Assembler/"), TEXT("Recipe_Rotor")},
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

bool StructMatches(const UScriptStruct& Struct, int32 Expected)
{
	const int32 Actual = Struct.GetStructureSize();
	Step(FString::Printf(TEXT("layout %s header=%d game=%d %s"), *Struct.GetName(), Expected, Actual, Expected == Actual ? TEXT("OK") : TEXT("MISMATCH")));
	return Expected == Actual;
}

bool SignLayoutMatches()
{
	bool bMatches = SizeMatches<AFGBuildableWidgetSign>();
	bMatches &= SizeMatches<UFGSignTypeDescriptor>();
	bMatches &= SizeMatches<AFGIconDatabaseSubsystem>();
	return bMatches && StructMatches(*FPrefabSignData::StaticStruct(), static_cast<int32>(sizeof(FPrefabSignData)));
}

template <typename T>
TSubclassOf<T> LoadGameClass(const FString& Path)
{
	UClass* Class = LoadClass<T>(nullptr, *FString::Printf(TEXT("/Game/FactoryGame/%s.%s_C"), *Path, *FPaths::GetBaseFilename(Path)));
	if (Class == nullptr)
	{
		Step(FString::Printf(TEXT("MISSING CLASS %s"), *Path));
	}
	return Class;
}

// 건물 클래스를 레시피의 산출물에서 얻어야 해체할 때 돌려받는 재료가 실제 건물과 어긋나지 않는다.
FPart LoadPart(const FString& RecipePath)
{
	FPart Result;
	Result.Recipe = LoadGameClass<UFGRecipe>(RecipePath);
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
		Step(FString::Printf(TEXT("MISSING PART %s"), *RecipePath));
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
	case Part::Constructor:
	case Part::Assembler:
	case Part::Sign: return -90.0;
	case Part::GentleRoof:
	case Part::SlopedRoof:
	case Part::SteepRoof:
	case Part::GentleTriangleHighRight:
	case Part::TriangleHighRight:
	case Part::SteepTriangleHighRight: return 180.0;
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

		const FPart& What = Game.PartOf(Part::Belt);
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

	// Start 는 물건이 들어오는 끝이고, 물건은 부지의 +X 쪽으로 흐른다.
	AFGBuildableConveyorLift* Lift(const FPart& What, const FVector& Start, double Rise)
	{
		const FStructProperty* Top = FindFProperty<FStructProperty>(What.Class, TEXT("mTopTransform"));
		const FArrayProperty* Snapped = FindFProperty<FArrayProperty>(What.Class, TEXT("mSnappedPassthroughs"));
		if (Top == nullptr || Top->Struct != TBaseStructure<FTransform>::Get() || Snapped == nullptr)
		{
			Fail(TEXT("lift properties"));
			return nullptr;
		}
		const FTransform Transform = WorldTransform(Start, 180.0);
		AFGBuildableConveyorLift* Line = Cast<AFGBuildableConveyorLift>(AFGBuildableSubsystem::Get(&World)->BeginSpawnBuildable(What.Class, Transform));
		if (Line == nullptr)
		{
			Fail(TEXT("spawn lift"));
			return nullptr;
		}
		Line->SetBuiltWithRecipe(What.Recipe);
		Outcome.Built.Add({Line, What.Class, What.Recipe, Transform});
		*Top->ContainerPtrToValuePtr<FTransform>(Line) = FTransform(FRotator(0.0, 180.0, 0.0), FVector(0.0, 0.0, Rise));
		FScriptArrayHelper Holes(Snapped, Snapped->ContainerPtrToValuePtr<void>(Line));
		Step(FString::Printf(TEXT("lift passthroughs=%d"), Holes.Num()));
		if (Holes.Num() < 2)
		{
			Holes.Resize(2);
		}
		Line->FinishSpawning(Transform);
		for (const UFGFactoryConnectionComponent* Port : {Line->GetConnection0(), Line->GetConnection1()})
		{
			if (Port == nullptr)
			{
				Fail(TEXT("lift port"));
				return nullptr;
			}
			Step(FString::Printf(TEXT("lift port %s direction=%d at=%s normal=%s"), *Port->GetName(), static_cast<int32>(Port->GetDirection()), *Site.InverseTransformPosition(Port->GetConnectorLocation()).ToString(),
				*Site.InverseTransformVectorNoScale(Port->GetConnectorNormal()).ToString()));
		}
		Step(FString::Printf(TEXT("lift height=%.0f upwards=%d"), Line->GetHeight(), Line->IsFlowUpwards()));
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
		const FPart& What = Game.PartOf(Part::PowerLine);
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

// 아이콘 번호는 세이브마다 다를 수 있어 그림으로 찾는다.
void WriteSign(UWorld& World, AFGBuildable& Building, TSubclassOf<UFGItemDescriptor> Item)
{
	AFGBuildableWidgetSign* Sign = Cast<AFGBuildableWidgetSign>(&Building);
	const AFGIconDatabaseSubsystem* Icons = AFGIconDatabaseSubsystem::Get(static_cast<const UWorld*>(&World));
	const TSubclassOf<UFGSignTypeDescriptor> Type = Sign != nullptr ? IFGSignInterface::Execute_GetSignTypeDescriptor(Sign) : nullptr;
	const int32 Icon = Icons != nullptr ? Icons->GetIconIDForTexture(UFGItemDescriptor::GetBigIcon(Item)) : INDEX_NONE;
	const TArray<TSoftClassPtr<UFGSignPrefabWidget>> Layouts = Type ? Type.GetDefaultObject()->GetPrefabArray() : TArray<TSoftClassPtr<UFGSignPrefabWidget>>();
	if (Icon == INDEX_NONE || Layouts.IsEmpty())
	{
		Step(FString::Printf(TEXT("sign not written icon=%d layouts=%d"), Icon, Layouts.Num()));
		return;
	}
	const UFGSignTypeDescriptor* Defaults = Type.GetDefaultObject();
	FPrefabSignData Data;
	Sign->GetSignPrefabData(Data);
	Data.PrefabLayout = Layouts[0];
	Data.SignTypeDesc = Type;
	Data.TextElementData.Add(TEXT("Name"), UFGItemDescriptor::GetItemName(Item).ToString());
	Data.TextElementData.Add(TEXT("Other_Text"), FString());
	Data.IconElementData.Add(TEXT("Icon"), Icon);
	Data.ForegroundColor = Defaults->GetDefaultForegroundColor();
	Data.BackgroundColor = Defaults->GetDefaultBackgroundColor();
	Data.AuxiliaryColor = Defaults->GetDefaultAuxiliaryColor();
	Sign->SetPrefabSignData(Data);
	Step(FString::Printf(TEXT("sign written icon=%d layout=%s"), Icon, *Data.PrefabLayout.ToString()));
}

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
	bMatches &= StructMatches(*FRuntimeBuildableInstanceData::StaticStruct(), static_cast<int32>(sizeof(FRuntimeBuildableInstanceData)));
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

	Parts.Reset();
	Parts.SetNum(static_cast<int32>(Styles().size() * PartCount));
	const bool bUseSign = SignLayoutMatches();
	const bool bUseLight = SizeMatches<AFGBuildableLightSource>();
	const auto LoadInto = [&](std::size_t Style, Part Kind, const TCHAR* Recipe) {
		const std::size_t Slot = SlotOf(Style, Kind);
		FPart& Target = Parts[static_cast<int32>(Slot)];
		const bool bUsable = (Kind != Part::Sign || bUseSign) && (Kind != Part::CeilingLight || bUseLight);
		Target = bUsable ? LoadPart(Recipe) : FPart();
		if (!Target.IsValid())
		{
			Target = FPart();
			bLoaded &= Style != 0 || IsDecor(Kind);
			return;
		}
		for (const FItemAmount& Cost : UFGRecipe::GetIngredients(&World, Target.Recipe))
		{
			Catalog.Cost[Slot].push_back({ItemIdOf(Cost.ItemClass), Cost.Amount});
			Step(FString::Printf(TEXT("cost %s %s x%d"), Recipe, *Cost.ItemClass->GetName(), Cost.Amount));
		}
	};
	for (const FPartSource& Source : EquipmentSources)
	{
		LoadInto(0, Source.Kind, Source.Recipe);
	}
	for (std::size_t Style = 0; Style < Styles().size(); ++Style)
	{
		for (const StylePart& Source : Styles()[Style].Parts)
		{
			LoadInto(Style, Source.Kind, Source.Recipe);
		}
	}
	struct FInputs
	{
		double First = 0.0;
		double Second = 0.0;
	};
	// 조립 레시피의 재료 순서는 레인 순서와 다를 수 있어 품목으로 맞춘다.
	const auto InputsOf = [this](RecipeKind Kind, const TArray<FItemAmount>& In) -> std::optional<FInputs> {
		const auto AmountMadeBy = [&](const std::vector<RecipeKind>& Lane) {
			const TSubclassOf<UFGItemDescriptor> Item = Made[static_cast<std::size_t>(Lane.back())];
			const FItemAmount* Found = In.FindByPredicate([&](const FItemAmount& Each) { return Item && Each.ItemClass == Item; });
			return Found != nullptr ? static_cast<double>(Found->Amount) : 0.0;
		};
		for (std::size_t Item = 0; Item < ProductCount; ++Item)
		{
			const FactoryArchitect::Production Making = ProductionOf(static_cast<Product>(Item));
			if (Making.Assembly == Kind)
			{
				const FInputs Inputs{AmountMadeBy(Making.Lanes.front()), AmountMadeBy(Making.Lanes.back())};
				return In.Num() == 2 && Inputs.First > 0.0 && Inputs.Second > 0.0 ? std::optional(Inputs) : std::nullopt;
			}
		}
		return In.Num() == 1 ? std::optional(FInputs{static_cast<double>(In[0].Amount), 0.0}) : std::nullopt;
	};
	for (const FRecipeSource& Source : RecipeSources)
	{
		const std::size_t Index = static_cast<std::size_t>(Source.Kind);
		Recipes[Index] = LoadGameClass<UFGRecipe>(FString(TEXT("Recipes/")) + Source.Folder + Source.Recipe);
		if (!Recipes[Index])
		{
			bLoaded = false;
			continue;
		}
		const TArray<FItemAmount> In = UFGRecipe::GetIngredients(&World, Recipes[Index]);
		const TArray<FItemAmount> Out = UFGRecipe::GetProducts(Recipes[Index]);
		const std::optional<FInputs> Inputs = InputsOf(Source.Kind, In);
		if (!Inputs || Out.Num() != 1)
		{
			Step(FString::Printf(TEXT("unexpected recipe %s"), Source.Recipe));
			bLoaded = false;
			continue;
		}
		Made[Index] = Out[0].ItemClass;
		Used[Index] = In[0].ItemClass;
		Production[Index] = ProductionRecipe{UFGRecipe::GetManufacturingDuration(Recipes[Index]), Inputs->First, static_cast<double>(Out[0].Amount), Inputs->Second};
	}
	if (!bLoaded)
	{
		return false;
	}

	const auto MegawattsOf = [&](Part Kind) {
		const AFGBuildableFactory* Machine = Cast<AFGBuildableFactory>(PartOf(Kind).Class.GetDefaultObject());
		return Machine != nullptr ? Machine->GetProducingPowerConsumptionBase() : 0.0f;
	};
	Catalog.SmelterMegawatts = MegawattsOf(Part::Smelter);
	Catalog.ConstructorMegawatts = MegawattsOf(Part::Constructor);
	Catalog.AssemblerMegawatts = MegawattsOf(Part::Assembler);
	if (FPart& Light = Parts[static_cast<int32>(SlotOf(0, Part::CeilingLight))]; Light.IsValid())
	{
		if (const FFloatProperty* Power = FindFProperty<FFloatProperty>(Light.Class, TEXT("mPowerConsumption")))
		{
			Catalog.LightMegawatts = Power->GetPropertyValue_InContainer(Light.Class.GetDefaultObject());
		}
		else
		{
			Step(TEXT("light power is unknown"));
			Light = FPart();
		}
	}
	const AFGBuildableConveyorBelt* Belt = Cast<AFGBuildableConveyorBelt>(PartOf(Part::Belt).Class.GetDefaultObject());
	const AFGBuildableWire* Line = Cast<AFGBuildableWire>(PartOf(Part::PowerLine).Class.GetDefaultObject());
	if (Belt == nullptr || Line == nullptr)
	{
		return false;
	}
	// 벨트 속력은 분당 운반량의 두 배로 저장된다.
	Catalog.BeltPerMinute = Belt->GetSpeed() / 2.0;
	Catalog.BeltMetersPerCost = Belt->GetMeshLength() / Meter;
	Catalog.PowerLineMetersPerCost = Line->mLengthPerCost / Meter;
	Step(FString::Printf(TEXT("catalog smelter=%.1fMW constructor=%.1fMW assembler=%.1fMW light=%.1fMW belt=%.1f/min beltUnit=%.1fm wireUnit=%.1fm"), Catalog.SmelterMegawatts, Catalog.ConstructorMegawatts, Catalog.AssemblerMegawatts, Catalog.LightMegawatts, Catalog.BeltPerMinute,
		Catalog.BeltMetersPerCost, Catalog.PowerLineMetersPerCost));
	return true;
}

void FGameParts::UpdateUnlocks(UWorld& World)
{
	const AFGRecipeManager* Manager = AFGRecipeManager::Get(&World);
	for (int32 Slot = 0; Slot < Parts.Num(); ++Slot)
	{
		Catalog.Unlocked[static_cast<std::size_t>(Slot)] = Manager != nullptr && Parts[Slot].IsValid() && Manager->IsRecipeAvailable(Parts[Slot].Recipe);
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

TSubclassOf<UFGItemDescriptor> FGameParts::ProductOf(Product Item) const
{
	return Made[static_cast<std::size_t>(RecipeOf(Item))];
}

FText FGameParts::NameOf(Product Item) const { return UFGItemDescriptor::GetItemName(ProductOf(Item)); }

FText FGameParts::RawNameOf(Product Item) const { return UFGItemDescriptor::GetItemName(Used[static_cast<std::size_t>(ProductionOf(Item).Lanes.front().front())]); }

FText FGameParts::NameOf(const Locked& Locked) const
{
	if (const Part* Kind = std::get_if<Part>(&Locked.Missing))
	{
		return PartOf(*Kind).Name;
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
		const auto StandsWith = [&](Part Existing, std::size_t Style) {
			const TSubclassOf<AFGBuildable> Class = Game.PartOf(Existing, Style).Class;
			const TArray<FRuntimeBuildableInstanceData>* Instances = Class ? LightweightsOf(World, Class) : nullptr;
			return Instances != nullptr && Instances->ContainsByPredicate([&](const FRuntimeBuildableInstanceData& Data) {
				return Data.BuiltWithRecipe != nullptr && FVector::DistSquared(Data.Transform.GetLocation(), Wanted.GetLocation()) < SamePlace * SamePlace
					&& FMath::Abs(FVector::DotProduct(Data.Transform.GetUnitAxis(EAxis::X), Wanted.GetUnitAxis(EAxis::X))) > 0.99;
			});
		};
		const auto StandsIn = [&](Part Existing) {
			for (std::size_t Style = 0; Style < Styles().size(); ++Style)
			{
				if (StandsWith(Existing, Style))
				{
					return true;
				}
			}
			return false;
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
			AFGBuildable* Building = Spawner.Spawn(Game.PartOf(Item.Kind, Item.Style), LocalTransform(Item) * Site, Outcome.Built);
			if (Building == nullptr)
			{
				return false;
			}
			Actors[Index] = Building;
			if (Item.Kind == Part::Sign)
			{
				if (Item.Recipe)
				{
					WriteSign(World, *Building, Game.Made[static_cast<std::size_t>(*Item.Recipe)]);
				}
			}
			else if (Item.Recipe)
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
	const auto ConnectAll = [&](const std::vector<Connection>& Links, Part Kind) {
		for (const Connection& Link : Links)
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
	bBuilt = bBuilt && ConnectAll(Plan.Connections, Part::Belt);
	Step(TEXT("build wires"));
	bBuilt = bBuilt && ConnectAll(Plan.Connections, Part::PowerLine);
	Step(TEXT("build shell"));
	bBuilt = bBuilt && PlaceAll(true);
	Step(TEXT("build light wires"));
	bBuilt = bBuilt && ConnectAll(Plan.LightWires, Part::PowerLine);
	for (int32 Index = 0; bBuilt && Index < Pillars.Num(); ++Index)
	{
		bBuilt = Spawner.Spawn(Game.PartOf(Part::Pillar), Spawner.WorldTransform(Pillars[Index], 0.0), Outcome.Built) != nullptr;
	}
	Outcome.bSucceeded = bBuilt;
	Step(FString::Printf(TEXT("build end success=%d built=%d"), bBuilt, Outcome.Built.Num()));
	return Outcome;
}

int32 LiftTrialArrivals(const TArray<FBuiltPart>& Built)
{
	AFGBuildableStorage* Sink = nullptr;
	for (const FBuiltPart& Item : Built)
	{
		AFGBuildableStorage* Storage = Cast<AFGBuildableStorage>(Item.Actor.Get());
		Sink = Storage != nullptr ? Storage : Sink;
	}
	TArray<FInventoryStack> Stacks;
	if (Sink != nullptr && Sink->GetStorageInventory() != nullptr)
	{
		Sink->GetStorageInventory()->GetInventoryStacks(Stacks);
	}
	int32 Count = 0;
	for (const FInventoryStack& Stack : Stacks)
	{
		Count += Stack.NumItems;
	}
	return Count;
}

FBuildOutcome BuildLiftTrial(UWorld& World, const FGameParts& Game, const FTransform& Site)
{
	constexpr double Rise = 800.0;
	FBuildOutcome Outcome;
	FSpawner Spawner(World, Game, Site, Outcome);
	Step(TEXT("lift trial start"));
	const FPart What = LoadPart(TEXT("Recipes/Buildings/Recipe_ConveyorLiftMk1"));
	if (!What.IsValid() || !What.Class->IsChildOf<AFGBuildableConveyorLift>() || !SizeMatches<AFGBuildableConveyorLift>())
	{
		Spawner.Fail(TEXT("lift class"));
		return Outcome;
	}

	const auto Place = [&](Part Kind, const Vector& Position) {
		return Spawner.Spawn(Game.PartOf(Kind), LocalTransform({Kind, Position, Direction::Back, std::nullopt}) * Site, Outcome.Built);
	};
	const auto At = [&](double X, double Z) { return Site.TransformPosition(FVector(X, 0.0, Z)); };
	const auto Run = [&](AFGBuildable* From, const FVector& Start, AFGBuildable* To, const FVector& End, AFGBuildableConveyorLift* After, AFGBuildableConveyorLift* Before) {
		AFGBuildableConveyorBelt* Line = Spawner.Belt(Start, End, From, To, Outcome.Built);
		return Line != nullptr && (After == nullptr || Spawner.Join(*After->GetConnection1(), *Line->GetConnection0())) && (Before == nullptr || Spawner.Join(*Line->GetConnection1(), *Before->GetConnection0()));
	};

	const FPart Storage = LoadPart(TEXT("Recipes/Buildings/Recipe_StorageContainerMk1"));
	if (!Storage.IsValid() || !Storage.Class->IsChildOf<AFGBuildableStorage>() || !SizeMatches<AFGBuildableStorage>())
	{
		Spawner.Fail(TEXT("storage class"));
		return Outcome;
	}
	// 보관함은 자기 +Y 쪽으로 내보낸다.
	const auto Store = [&](double X) { return Cast<AFGBuildableStorage>(Spawner.Spawn(Storage, FTransform(FRotator(0.0, -90.0, 0.0), FVector(X, 0.0, 0.0)) * Site, Outcome.Built)); };
	AFGBuildableStorage* Source = Store(-800.0);
	AFGBuildableStorage* Sink = Store(3200.0);

	AFGBuildable* First = Place(Part::Splitter, {0.0, 0.0, 1.0});
	AFGBuildable* Upper = Place(Part::Splitter, {12.0, 0.0, 1.0 + Rise / Meter});
	AFGBuildable* Last = Place(Part::Merger, {24.0, 0.0, 1.0});
	AFGBuildableConveyorLift* Up = Spawner.Lift(What, FVector(600.0, 0.0, 100.0), Rise);
	AFGBuildableConveyorLift* Down = Spawner.Lift(What, FVector(1800.0, 0.0, 100.0 + Rise), -Rise);
	Outcome.bSucceeded = First != nullptr && Upper != nullptr && Last != nullptr && Up != nullptr && Down != nullptr && Source != nullptr && Sink != nullptr
		&& Run(Source, At(-400.0, 100.0), First, At(-100.0, 100.0), nullptr, nullptr)
		&& Run(First, At(100.0, 100.0), nullptr, At(600.0, 100.0), nullptr, Up)
		&& Run(nullptr, At(600.0, 100.0 + Rise), Upper, At(1100.0, 100.0 + Rise), Up, nullptr)
		&& Run(Upper, At(1300.0, 100.0 + Rise), nullptr, At(1800.0, 100.0 + Rise), nullptr, Down)
		&& Run(nullptr, At(1800.0, 100.0), Last, At(2300.0, 100.0), Down, nullptr)
		&& Run(Last, At(2500.0, 100.0), Sink, At(2800.0, 100.0), nullptr, nullptr);
	if (Outcome.bSucceeded)
	{
		const TSubclassOf<UFGItemDescriptor> Item = LoadClass<UFGItemDescriptor>(nullptr, TEXT("/Game/FactoryGame/Resource/Parts/IronPlate/Desc_IronPlate.Desc_IronPlate_C"));
		UFGInventoryComponent* Inventory = Source->GetStorageInventory();
		int32 Added = 0;
		for (int32 Stack = 0; Inventory != nullptr && Item != nullptr && Stack < TrialStacks; ++Stack)
		{
			Added += Inventory->AddStack(FInventoryStack(UFGItemDescriptor::GetStackSize(Item), Item), true);
		}
		Step(FString::Printf(TEXT("lift trial items=%d"), Added));
		Outcome.bSucceeded = Added > 0 || Spawner.Fail(TEXT("fill storage"));
	}
	Step(FString::Printf(TEXT("lift trial end success=%d built=%d"), Outcome.bSucceeded, Outcome.Built.Num()));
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
