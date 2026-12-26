#pragma once

#include "../Core/SitePlacement.h"
#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "Resources/FGItemDescriptor.h"
#include "Templates/SubclassOf.h"

class AFGBuildable;
class AFGCharacterPlayer;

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

	bool IsValid() const { return Recipe && Class; }
};

struct FGameParts
{
	// SlotOf 로 찾는다.
	TArray<FPart> Parts;
	TStaticArray<TSubclassOf<UFGRecipe>, FactoryArchitect::RecipeCount> Recipes;
	TStaticArray<FactoryArchitect::ProductionRecipe, FactoryArchitect::RecipeCount> Production;
	TStaticArray<TSubclassOf<UFGItemDescriptor>, FactoryArchitect::RecipeCount> Made;
	TStaticArray<TSubclassOf<UFGItemDescriptor>, FactoryArchitect::RecipeCount> Used;
	TArray<TSubclassOf<UFGItemDescriptor>> Items;
	FactoryArchitect::Catalog Catalog;

	// 게임의 재료 배율이 적용된 값을 담으므로 월드마다 다시 읽는다.
	const FPart& PartOf(FactoryArchitect::Part Kind, std::size_t Style = 0) const { return Parts[static_cast<int32>(FactoryArchitect::SlotOf(Style, Kind))]; }

	bool Load(UWorld& World);
	void UpdateUnlocks(UWorld& World);
	std::vector<FactoryArchitect::ItemAmount> Owned(const AFGCharacterPlayer& Player) const;
	void Consume(const AFGCharacterPlayer& Player, const std::vector<FactoryArchitect::ItemAmount>& Cost) const;
	FText NameOf(const FactoryArchitect::Locked& Locked) const;
	TSubclassOf<UFGItemDescriptor> ProductOf(FactoryArchitect::Product Item) const;
	FText NameOf(FactoryArchitect::Product Item) const;
	FText RawNameOf(FactoryArchitect::Product Item) const;
};

struct FBuiltPart
{
	TWeakObjectPtr<AFGBuildable> Actor;
	TSubclassOf<AFGBuildable> Class;
	TSubclassOf<UFGRecipe> Recipe;
	FTransform Transform;
};

struct FBuildOutcome
{
	bool bSucceeded = false;
	FString Problem;
	TArray<FBuiltPart> Built;
};

// 이미 있는 평평한 토대. 위치는 m 단위다.
std::vector<FactoryArchitect::FloorTile> NearbyFloors(UWorld& World, const FVector& Center, double Radius);

// 맞닿은 건물의 벽이 이미 서 있는 자리의 벽 번호.
std::vector<std::size_t> CoveredWalls(UWorld& World, const FGameParts& Game, const FactoryArchitect::Plan& Plan, const FTransform& Site);

// Pillars 는 부지 기준 위치다.
FBuildOutcome Build(UWorld& World, const FGameParts& Game, const FactoryArchitect::Plan& Plan, const FTransform& Site, const TArray<FVector>& Pillars);

// 승강기를 모드로 놓을 수 있는지 게임에서 보는 시험.
FBuildOutcome BuildLiftTrial(UWorld& World, const FGameParts& Game, const FTransform& Site);

int32 LiftTrialArrivals(const TArray<FBuiltPart>& Built);

void Remove(UWorld& World, const TArray<FBuiltPart>& Built);
int32 CountRemaining(UWorld& World, const TArray<FBuiltPart>& Built);
}
