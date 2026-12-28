#include "CheckActor.h"
#include "FGCharacterPlayer.h"
#include "FGRecipeManager.h"
#include "FGSchematic.h"
#include "FGSchematicManager.h"
#include "Game/FactorySpawner.h"
#include "Kismet/GameplayStatics.h"
#include "Play/PlayActor.h"
#include "PlayInput.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

// 안내한 항목을 게임의 방법으로 얻어, 해제하지 않은 것이 모두 해제되는지 본다.
void ACheckActor::CheckGuide()
{
	AFGSchematicManager* Schematics = AFGSchematicManager::Get(GetWorld());
	const AFGRecipeManager* Known = AFGRecipeManager::Get(GetWorld());
	AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(UGameplayStatics::GetPlayerCharacter(GetWorld(), 0));
	int32 Followed = 0;
	int32 Off = 0;
	const auto Follow = [&](TSubclassOf<UFGRecipe> Recipe, const FString& Name) {
		if (!Recipe || Known->IsRecipeAvailable(Recipe))
		{
			return;
		}
		Play->Game.UpdateUnlocks(*GetWorld());
		const FString Hint = Play->Game.Guide.Hint({Recipe});
		for (int32 Round = 0; Round < 2 && !Known->IsRecipeAvailable(Recipe); ++Round)
		{
			for (const TSubclassOf<UFGSchematic>& Step : Play->Game.Guide.StepsFor(Recipe))
			{
				Schematics->GiveAccessToSchematic(Step, Player);
			}
			Play->Game.UpdateUnlocks(*GetWorld());
		}
		const bool bDone = Known->IsRecipeAvailable(Recipe) && Play->Game.Guide.Hint({Recipe}).IsEmpty();
		++Followed;
		Off += bDone ? 0 : 1;
		Report(FString::Printf(TEXT("  %s %s %s%s"), bDone ? TEXT("guided") : TEXT("lost"), *Recipe->GetName(), *Name, *Hint));
	};

	const auto Told = [this] {
		const FMenuState Menu = Play->MenuState();
		FString Text = Menu.Blocked.ToString();
		for (const FUnlockRow& Row : Menu.Unlocks)
		{
			Text += FString::Printf(TEXT(" | %s (%s)"), *Row.Name.ToString(), *Row.Where.ToString());
		}
		return Text;
	};
	const FMenuActions& Do = PlayInput::Actions();
	Do.PickPage(EMenuPage::Factory);
	Do.PickProduct(static_cast<int32>(Product::SmartPlating));
	Expect(Told().Contains(TEXT("조립기 (마일스톤 2단계: ")), TEXT("locked machine: ") + Told());
	Do.PickProduct(static_cast<int32>(Product::Quickwire));
	Expect(Told().Contains(TEXT("(MAM: ")), TEXT("locked recipe: ") + Told());
	Do.PickProduct(static_cast<int32>(Product::IronPlate));
	const FPart* Tar = Play->Game.Parts.FindByPredicate([](const FPart& One) { return One.Recipe && One.Recipe->GetName() == TEXT("Recipe_Roof_Tar_01_C"); });
	const FString Both = Tar != nullptr ? Play->Game.Guide.Hint({Tar->Recipe}) : FString();
	Expect(Both.Contains(TEXT("FICSIT 지붕")) && Both.Contains(TEXT("타르 지붕 자재")), TEXT("needs both entries:") + Both);
	for (const Part Kind : {Part::Floor, Part::Wall})
	{
		Follow(Play->Game.PartOf(Kind).Recipe, Play->Game.PartOf(Kind).Name.ToString());
	}
	const auto Steel = std::find_if(Styles().begin(), Styles().end(), [](const auto& One) { return FString(One.Name) == TEXT("강철"); });
	Do.PickStyle(static_cast<std::size_t>(Steel - Styles().begin()));
	FString Notes;
	for (const FText& Note : Play->MenuState().Notes)
	{
		Notes += Note.ToString() + TEXT(" | ");
	}
	Expect(Notes.Contains(TEXT("대신합니다")) && Notes.Contains(TEXT("금속 벽 자재")), TEXT("replaced style: ") + Notes);
	Do.PickStyle(0);

	for (const FPart& One : Play->Game.Parts)
	{
		if (One.IsValid())
		{
			Follow(One.Recipe, One.Name.ToString());
		}
	}
	for (const FPart& One : Play->Game.Miners)
	{
		Follow(One.Recipe, One.Name.ToString());
	}
	for (const TSubclassOf<UFGRecipe>& One : Play->Game.Recipes)
	{
		Follow(One, One ? UFGRecipe::GetRecipeName(One).ToString() : FString());
	}
	Expect(Followed > 0 && Off == 0, FString::Printf(TEXT("followed the guide for %d locked recipes, %d off"), Followed, Off));
	Play->RefreshMenu();
}
