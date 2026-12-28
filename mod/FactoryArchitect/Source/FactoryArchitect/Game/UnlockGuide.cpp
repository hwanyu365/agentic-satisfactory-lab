#include "UnlockGuide.h"

#include "AvailabilityDependencies/FGSchematicPurchasedDependency.h"
#include "FGSchematic.h"
#include "FGSchematicManager.h"
#include "FactorySpawner.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "Unlocks/FGUnlockSchematic.h"

using namespace FactoryArchitect;

namespace ArchitectGame
{
namespace UnlockGuide
{
template <typename T>
bool Fits()
{
	return T::StaticClass()->GetStructureSize() == static_cast<int32>(sizeof(T));
}

UnlockKind KindOf(ESchematicType Type)
{
	switch (Type)
	{
	case ESchematicType::EST_Tutorial: return UnlockKind::Hub;
	case ESchematicType::EST_Milestone: return UnlockKind::Milestone;
	case ESchematicType::EST_MAM: return UnlockKind::Research;
	case ESchematicType::EST_ResourceSink: return UnlockKind::Shop;
	case ESchematicType::EST_Alternate: return UnlockKind::Drive;
	default: return UnlockKind::Hidden;
	}
}

TArray<TSubclassOf<UFGSchematic>> NeedsOf(TSubclassOf<UFGSchematic> Schematic)
{
	TArray<TSubclassOf<UFGSchematic>> Needs;
	TArray<UFGAvailabilityDependency*> Dependencies;
	UFGSchematic::GetSchematicDependencies(Schematic, Dependencies);
	for (const UFGAvailabilityDependency* Each : Dependencies)
	{
		const UFGSchematicPurchasedDependency* Bought = Cast<UFGSchematicPurchasedDependency>(Each);
		if (Bought == nullptr || Bought->IsA<UFGSchematicNotPurchasedDependency>())
		{
			continue;
		}
		const FBoolProperty* All = FindFProperty<FBoolProperty>(Bought->GetClass(), TEXT("mRequireAllSchematicsToBePurchased"));
		if (All != nullptr && All->GetPropertyValue_InContainer(Bought))
		{
			Bought->GetSchematics(Needs);
		}
	}
	return Needs;
}
}

void FUnlockGuide::Load(UWorld& World, const TArray<TSubclassOf<UFGRecipe>>& Wanted)
{
	Recipes = Wanted;
	Schematics.Reset();
	Entries.clear();
	const AFGSchematicManager* Manager = AFGSchematicManager::Get(&World);
	if (Manager == nullptr || !UnlockGuide::Fits<UFGUnlockRecipe>() || !UnlockGuide::Fits<UFGUnlockSchematic>())
	{
		Step(TEXT("unlock structure is unknown"));
		return;
	}
	Manager->GetAllSchematics(Schematics);
	Schematics.RemoveAll([](const TSubclassOf<UFGSchematic>& One) { return !One || UFGSchematic::GetSchematicDisplayName(One).ToString().StartsWith(TEXT("Discontinued")); });
	const auto Put = [&](std::vector<std::size_t>& Into, TSubclassOf<UFGSchematic> One) {
		if (const int32 Index = Schematics.IndexOfByKey(One); Index != INDEX_NONE)
		{
			Into.push_back(static_cast<std::size_t>(Index));
		}
	};
	for (const TSubclassOf<UFGSchematic>& One : Schematics)
	{
		UnlockEntry Entry;
		Entry.Kind = UnlockGuide::KindOf(UFGSchematic::GetType(One));
		Entry.Tier = UFGSchematic::GetTechTier(One);
		Entry.Name = *UFGSchematic::GetSchematicDisplayName(One).ToString();
		for (const UFGUnlock* Unlock : UFGSchematic::GetUnlocks(One))
		{
			if (const UFGUnlockRecipe* Gives = Cast<UFGUnlockRecipe>(Unlock))
			{
				for (const TSubclassOf<UFGRecipe>& Recipe : Gives->GetRecipesToUnlock())
				{
					if (const int32 Index = Recipes.IndexOfByKey(Recipe); Index != INDEX_NONE)
					{
						Entry.Recipes.push_back(static_cast<std::size_t>(Index));
					}
				}
			}
			else if (const UFGUnlockSchematic* Opens = Cast<UFGUnlockSchematic>(Unlock))
			{
				for (const TSubclassOf<UFGSchematic>& Other : Opens->GetSchematicsToUnlock())
				{
					Put(Entry.Opens, Other);
				}
			}
		}
		if (Entry.Kind == UnlockKind::Hidden)
		{
			for (const TSubclassOf<UFGSchematic>& Need : UnlockGuide::NeedsOf(One))
			{
				Put(Entry.Needs, Need);
			}
		}
		Entries.push_back(std::move(Entry));
	}
	Step(FString::Printf(TEXT("unlock entries %d"), Schematics.Num()));
}

void FUnlockGuide::Update(UWorld& World)
{
	const AFGSchematicManager* Manager = AFGSchematicManager::Get(&World);
	if (Manager == nullptr || Entries.empty())
	{
		return;
	}
	TArray<TSubclassOf<UFGSchematic>> Bought;
	Manager->GetAllPurchasedSchematics(Bought);
	const TSet<TSubclassOf<UFGSchematic>> Known(Bought);
	for (int32 Index = 0; Index < Schematics.Num(); ++Index)
	{
		Entries[static_cast<std::size_t>(Index)].Done = Known.Contains(Schematics[Index]);
	}
}

FString FUnlockGuide::Hint(const TArray<TSubclassOf<UFGRecipe>>& Locked) const
{
	const FString Text = Where(Locked);
	return Text.IsEmpty() ? FString() : FString::Printf(TEXT(" (%s)"), *Text);
}

FString FUnlockGuide::Where(const TArray<TSubclassOf<UFGRecipe>>& Locked) const
{
	std::vector<std::size_t> Wanted;
	for (const TSubclassOf<UFGRecipe>& Recipe : Locked)
	{
		if (const int32 Index = Recipe ? Recipes.IndexOfByKey(Recipe) : INDEX_NONE; Index != INDEX_NONE)
		{
			const std::vector<std::size_t> Steps = UnlocksFor(Entries, static_cast<std::size_t>(Index));
			Wanted.insert(Wanted.end(), Steps.begin(), Steps.end());
		}
	}
	return FString(DescribeUnlocks(Entries, Wanted).c_str());
}

TArray<TSubclassOf<UFGSchematic>> FUnlockGuide::StepsFor(TSubclassOf<UFGRecipe> Recipe) const
{
	TArray<TSubclassOf<UFGSchematic>> Steps;
	if (const int32 Index = Recipes.IndexOfByKey(Recipe); Index != INDEX_NONE)
	{
		for (const std::size_t One : UnlocksFor(Entries, static_cast<std::size_t>(Index)))
		{
			Steps.Add(Schematics[static_cast<int32>(One)]);
		}
	}
	return Steps;
}
}
