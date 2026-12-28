#pragma once

#include "../Core/UnlockSource.h"
#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "Templates/SubclassOf.h"

class UFGSchematic;

namespace ArchitectGame
{
// 해제하지 않은 부품을 게임의 어디에서 해제하는지 찾는다.
class FUnlockGuide
{
public:
	void Load(UWorld& World, const TArray<TSubclassOf<UFGRecipe>>& Wanted);
	void Update(UWorld& World);
	// 앞에 빈칸이 있는 괄호. 찾지 못했거나 이미 해제했으면 비어 있다.
	FString Hint(const TArray<TSubclassOf<UFGRecipe>>& Locked) const;
	// 괄호가 없는 Hint.
	FString Where(const TArray<TSubclassOf<UFGRecipe>>& Locked) const;
	// 아직 얻어야 하는 항목. 시험이 안내한 대로 얻어 볼 때 쓴다.
	TArray<TSubclassOf<UFGSchematic>> StepsFor(TSubclassOf<UFGRecipe> Recipe) const;

private:
	TArray<TSubclassOf<UFGRecipe>> Recipes;
	TArray<TSubclassOf<UFGSchematic>> Schematics;
	std::vector<FactoryArchitect::UnlockEntry> Entries;
};
}
