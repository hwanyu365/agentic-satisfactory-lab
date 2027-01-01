#pragma once

#include "../Core/ProductionBoost.h"
#include "../Core/RecipeChoice.h"
#include "../Core/RoadJunction.h"
#include "../Core/RoadPlan.h"
#include "../Core/SitePlacement.h"
#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "Resources/FGItemDescriptor.h"
#include "Templates/SubclassOf.h"
#include "UnlockGuide.h"

class AFGBlueprintProxy;
class AFGBuildable;
class AFGBuildableConveyorBelt;
class AFGBuildablePipeline;
class AFGCharacterPlayer;
class AFGResourceNode;
class UFGRailroadTrackConnectionComponent;

DECLARE_LOG_CATEGORY_EXTERN(LogFactoryArchitect, Log, All);

namespace ArchitectGame
{
// 비정상 종료 때 어느 단계였는지 로그로 알아야 하므로 단계마다 파일에 바로 쓴다.
void Step(const FString& Text);

// 게임 구조가 헤더와 어긋난 채로 건물을 놓으면 세이브가 망가질 수 있다.
bool LayoutMatches();

struct FPart
{
	TSubclassOf<UFGRecipe> Recipe;
	TSubclassOf<AFGBuildable> Class;
	FText Name;

	bool IsValid() const;
};

struct FFasterBelt
{
	FPart Belt;
	FPart Lift;
};

struct FNodePurity
{
	FText Name;
	// 채굴기의 속도에 곱한다.
	double Speed = 0.0;
};

struct FGameParts
{
	// SlotOf 로 찾는다.
	TArray<FPart> Parts;
	// Catalog.FasterBelts 와 순서가 같다.
	TArray<FFasterBelt> FasterBelts;
	// Catalog.Miners 와 순서가 같다.
	TArray<FPart> Miners;
	// 느린 것부터.
	TArray<FNodePurity> Purities;
	FPart BeltPole;
	// 낮은 것부터(cm).
	TArray<double> BeltPoleHeights;
	bool bBeltPole = false;
	FPart PipePole;
	// 낮은 것부터(cm).
	TArray<double> PipePoleHeights;
	bool bPipePole = false;
	// 유체를 내보내는 기계가 액체를 밀어 올리는 높이(m). 모르면 0 이다.
	double PipeLift = 0.0;
	bool bPipeLinks = false;
	// 전력선 하나의 가장 긴 길이(m).
	double WireMeters = 0.0;
	TStaticArray<TSubclassOf<UFGRecipe>, FactoryArchitect::RecipeCount> Recipes;
	TStaticArray<FactoryArchitect::ProductionRecipe, FactoryArchitect::RecipeCount> Production;
	TStaticArray<TSubclassOf<UFGItemDescriptor>, FactoryArchitect::RecipeCount> Made;
	TStaticArray<TSubclassOf<UFGItemDescriptor>, FactoryArchitect::RecipeCount> Used;
	TStaticArray<TSubclassOf<UFGItemDescriptor>, FactoryArchitect::RecipeCount> UsedSecond;
	// 셋째부터의 재료.
	TStaticArray<TArray<TSubclassOf<UFGItemDescriptor>>, FactoryArchitect::RecipeCount> UsedMore;
	TStaticArray<TSubclassOf<UFGItemDescriptor>, FactoryArchitect::RecipeCount> Byproducts;
	TStaticArray<TSubclassOf<UFGItemDescriptor>, FactoryArchitect::RecipeCount> Waste;
	TArray<TSubclassOf<UFGItemDescriptor>> Items;
	// 플랫폼 안에 까는 선로. 재료가 들지 않는다.
	FPart PlatformTrack;
	FactoryArchitect::Catalog Catalog;
	// 물 추출기 하나가 분당 퍼 올리는 물(m³).
	double ExtractorPerMinute = 0.0;
	FUnlockGuide Guide;

	// 게임의 재료 배율이 적용된 값을 담으므로 월드마다 다시 읽는다.
	const FPart& PartOf(FactoryArchitect::Part Kind, std::size_t Style = 0) const { return Parts[static_cast<int32>(FactoryArchitect::SlotOf(Style, Kind))]; }

	const FPart& BeltOf(std::size_t Grade) const { return Grade == 0 ? PartOf(FactoryArchitect::Part::Belt) : FasterBelts[static_cast<int32>(Grade) - 1].Belt; }
	const FPart& LiftOf(std::size_t Grade) const { return Grade == 0 ? PartOf(FactoryArchitect::Part::Lift) : FasterBelts[static_cast<int32>(Grade) - 1].Lift; }

	bool Load(UWorld& World);
	void UpdateUnlocks(UWorld& World);
	std::vector<FactoryArchitect::ItemAmount> Owned(const AFGCharacterPlayer& Player) const;
	void Consume(const AFGCharacterPlayer& Player, const std::vector<FactoryArchitect::ItemAmount>& Cost) const;
	FText NameOf(const FactoryArchitect::LockedKind& Kind) const;
	TSubclassOf<UFGRecipe> UnlockerOf(const FactoryArchitect::LockedKind& Kind) const;
	FText NameOf(FactoryArchitect::RecipeKind Recipe) const;
	// 이름 뒤에 해제하는 곳을 붙인다.
	FString LockedText(const FactoryArchitect::Locked& Locked) const;
	static std::vector<FactoryArchitect::LockedKind> AllOf(const FactoryArchitect::Locked& Locked);
	// SlotOf 의 값마다 이름을 한 번씩 적고, 해제하는 곳은 끝에 모아 붙인다.
	FString LockedText(const std::vector<std::size_t>& Slots) const;
	FString LockedText(const std::vector<FactoryArchitect::Part>& Kinds, std::size_t Style = 0) const;
	FString MinerHint() const { return Miners.IsEmpty() ? FString() : Guide.Hint({Miners[0].Recipe}); }
	TSubclassOf<UFGItemDescriptor> ProductOf(FactoryArchitect::Product Item) const;
	FText NameOf(FactoryArchitect::Product Item) const;
	// 보관함 하나의 칸 수. 모르면 0 이다.
	int32 SlotsOf(FactoryArchitect::Product Storage) const;
	FText RawNameOf(const FactoryArchitect::Request& Wanted) const;
	// 원료가 하나면 비어 있다.
	FText SecondRawNameOf(const FactoryArchitect::Request& Wanted) const;
	// 광맥에서 채굴기로 캐는 원료인가.
	static bool IsMined(TSubclassOf<UFGItemDescriptor> Item);
	// 한 줄의 입구마다 받는 재료. 왼쪽부터이고 같은 재료가 여러 번 나올 수 있다.
	TArray<TSubclassOf<UFGItemDescriptor>> RawsOf(const FactoryArchitect::Request& Wanted) const;
	TSubclassOf<UFGItemDescriptor> InputOf(FactoryArchitect::RecipeKind Kind, std::size_t Input) const;
	// 제품과 함께 나오는 유체. 없으면 비어 있다.
	TSubclassOf<UFGItemDescriptor> ByproductOf(const FactoryArchitect::Request& Wanted) const;
	// 발전한 뒤 남는 폐기물. 없으면 비어 있다.
	TSubclassOf<UFGItemDescriptor> WasteOf(const FactoryArchitect::Request& Wanted) const;
	// 우주 엘리베이터의 지금 단계에 더 넣어야 하는 수. 드는 부품이 아니면 0 이다.
	int32 ElevatorNeed(UWorld& World, FactoryArchitect::Product Item) const;

private:
	void LoadFasterBelts(UWorld& World);
	void LoadMiners(UWorld& World);
	void LoadPoles(UWorld& World);
	std::vector<FactoryArchitect::ItemAmount> CostOf(UWorld& World, const FPart& One);
	void LoadPurities(UWorld& World);
	void LoadPipe();
	void LoadPower();
	void LoadFuelPower();
	void LoadNuclearPower();
	void LoadBiomassPower();
	void LoadStorage();
	void LoadRecipeItems();
	void LoadBoosts(UWorld& World);
	void LoadStation(bool bUsable);
	void LoadGuide(UWorld& World);
};

FNodePurity PurityOf(const AFGResourceNode& Node);

struct FBuiltPart
{
	TWeakObjectPtr<AFGBuildable> Actor;
	TSubclassOf<AFGBuildable> Class;
	TSubclassOf<UFGRecipe> Recipe;
	FTransform Transform;
};

// 가운데를 비우고 둘로 나눈 기존 벨트.
struct FCutBelt
{
	TWeakObjectPtr<AFGBuildableConveyorBelt> Before;
	TWeakObjectPtr<AFGBuildableConveyorBelt> After;
};

struct FCutPipe
{
	TWeakObjectPtr<AFGBuildablePipeline> Before;
	TWeakObjectPtr<AFGBuildablePipeline> After;
};

struct FBuildOutcome
{
	bool bSucceeded = false;
	FString Problem;
	TArray<FBuiltPart> Built;
	// 짓는 동안 둘로 나눈 기존 선로.
	TArray<const AActor*> Divided;
	TArray<FCutBelt> Cuts;
	TArray<FCutPipe> CutPipes;
	TWeakObjectPtr<AFGBlueprintProxy> Bundle;
};

// 게임은 벨트, 파이프, 선로를 나누거나 합칠 때 묶음을 물려주지 않는다.
void Rebundle(AFGBlueprintProxy* Owner, AFGBuildable* Line);

bool IsBuilding(const AActor* Actor);

// 자리를 막은 건물. Bounds 는 월드 좌표다.
struct FBlocker
{
	FString Name;
	FString Detail;
	FBox Bounds = FBox(ForceInit);
	bool bFoundation = false;
};

FBlocker BlockerOf(const FHitResult& Hit);
TOptional<FBlocker> FindBeltBlocker(const UWorld& World, const FTransform& Site, const FBox& Local);

// 옆에 맞붙은 건물은 겹친 것으로 보지 않는다.
TOptional<FBlocker> FindBlocker(const UWorld& World, const FTransform& Site, const FBox& Local);

// 옆에 맞붙은 건물은 겹친 것으로 보지 않는다.
bool OverlapsBuilding(const UWorld& World, const FTransform& Site, const FBox& Local, bool bCountsRails = true, const AActor* Except = nullptr);

// Headroom 은 윗면 위로 비어 있어야 하는 높이, Structure 는 얹을 구조물의 높이다(cm).
bool RoadOverlaps(const UWorld& World, const FTransform& Site, const FactoryArchitect::RoadLayout& Layout, double Headroom, double Structure = 0.0);

// Height 는 정류장을 덮는 건물의 높이다(cm).
bool YardOverlaps(const UWorld& World, const FTransform& Site, const FactoryArchitect::RoadLayout& Layout, double Height = 0.0);

// 이미 지은 정류장의 뒤쪽 가장자리인지. 거기에 붙이면 그 정류장에 벨트를 이을 수 없다.
bool IsBehindYard(const UWorld& World, const FTransform& Site, const FactoryArchitect::RoadLayout& Layout);

// 새 도로가 닿는 변에 서 있는 기존 도로의 난간.
TArray<FBuiltPart> BarriersIn(UWorld& World, const FGameParts& Game, const FTransform& Site, const FactoryArchitect::RoadMouth& Mouth, std::int32_t WidthTiles);

// 기존 도로 쪽 입구를 난간보다 높은 것이 막는지 본다.
bool IsMouthBlocked(const UWorld& World, const FTransform& Site, const FactoryArchitect::RoadMouth& Mouth, std::int32_t WidthTiles);

// 조각 하나를 땅에 붙여 놓을 때 부딪히는 건물. Ground 는 그 조각의 땅 높이이고 단위는 cm 다. 없으면 비어 있다.
std::optional<FactoryArchitect::Obstacle> ObstacleOn(UWorld& World, const FTransform& Site, const FactoryArchitect::RoadLayout& Layout, std::size_t Index, double Ground, double Headroom);

// 이미 있는 평평한 토대. 위치는 m 단위다.
std::vector<FactoryArchitect::FloorTile> NearbyFloors(UWorld& World, const FVector& Center, double Radius);

// 아직 이어지지 않은 평평한 선로 끝 중 가장 가까운 것에 노반의 시작하는 변을 맞춘 자리와 방향.
TOptional<FTransform> OpenRailEnd(UWorld& World, const FVector& Near, double Radius, bool bDouble);

// 맞닿은 건물의 벽이 이미 서 있는 자리의 벽 번호.
std::vector<std::size_t> CoveredWalls(UWorld& World, const FGameParts& Game, const FactoryArchitect::Plan& Plan, const FTransform& Site);

inline const TCHAR* const BuildingBundle = TEXT("FactoryArchitect");

// Pillars 는 부지 기준 위치다. BundleName 이 있으면 게임의 청사진 해체로 한 번에 치울 수 있게 묶는다.
FBuildOutcome Build(UWorld& World, const FGameParts& Game, const FactoryArchitect::Plan& Plan, const FTransform& Site, const TArray<FVector>& Pillars, const FString& BundleName = FString());

// 승강기와 벨트가 따로 묶인 자리를 한 줄로 다시 묶고 그 수를 돌려준다. 첫 프레임 전에 불러야 게임이 멈추지 않는다.
int32 MendBeltChains(UWorld& World);

// 철도망이 합쳐지거나 갈라진 뒤에는 게임이 신호 구간을 다시 나누지 않을 때가 있다 → 신호가 기차를 막지 못한다.
void RenewSignalBlocks(UWorld& World, int32 Tries = 5);

// 기차는 Before 에서 After 로 지난다.
bool PlaceSignal(UWorld& World, const FGameParts& Game, bool bPath, const FTransform& Transform, UFGRailroadTrackConnectionComponent& Before, UFGRailroadTrackConnectionComponent& After, AFGBlueprintProxy* Bundle, TArray<FBuiltPart>& Into);

void Remove(UWorld& World, const TArray<FBuiltPart>& Built);
int32 CountRemaining(UWorld& World, const TArray<FBuiltPart>& Built);
}
