#include "CheckActor.h"
#include "FGBuildableSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGRecipeManager.h"
#include "FGSchematic.h"
#include "FGSchematicManager.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Play/PlayActor.h"
#include "PlayInput.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace FirstCheck
{
const FVector Plate(-160000.0, -200000.0, 60000.0);
constexpr double Settle = 0.7;
constexpr double WarmSeconds = 60.0;
constexpr double MeasureSeconds = 60.0;
constexpr int32 FirstTiers = 2;
}

// 아무것도 해제하지 않은 새 게임에서, 화면이 안내한 것만 한 번에 해제해 첫 철판 공장을 짓는다.
void ACheckActor::StartFirst()
{
	using namespace FirstCheck;
	Ground(Plate - FVector(0.0, 0.0, 100.0), FVector(40000.0, 40000.0, 200.0));
	APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	Pawn->SetCanBeDamaged(false);
	Pawn->TeleportTo(Plate + FVector(-19000.0, 19000.0, 200.0), FRotator::ZeroRotator);
	Play = GetWorld()->SpawnActor<APlayActor>();
	Then(1.0, [this] {
		if (Play->GetCharacter() == nullptr)
		{
			Fail(TEXT("no player character"));
			return;
		}
		Play->OpenMenu();
		const FString Why = Play->MenuState().Blocked.ToString();
		Expect(Play->Mode == APlayActor::EMode::Menu && Play->Request.Item == Product::IronPlate && !Play->CanPlace() && Why.Contains(TEXT("먼저 해제해야 합니다")), TEXT("nothing unlocked: ") + Why);
	});
	Snap(TEXT("first menu"), [] {});
	Then(0.0, [this] { UnlockWhatIsAsked(); });
	Snap(TEXT("menu after the first steps"), [] {});
	Then(0.0, [this] {
		if (!Play->CanPlace())
		{
			return;
		}
		const std::vector<ItemAmount> Cost = TotalCost(Play->ChosenPlan(), Play->Game.Catalog, 0);
		UFGInventoryComponent* Bag = Play->GetCharacter()->GetInventory();
		int32 Slots = 0;
		for (const ItemAmount& One : Cost)
		{
			const TSubclassOf<UFGItemDescriptor> Item = Play->Game.Items[static_cast<int32>(One.Item)];
			const int32 Stack = UFGItemDescriptor::GetStackSize(Item);
			Slots += FMath::DivideAndRoundUp(One.Amount, Stack);
			Report(FString::Printf(TEXT("  costs %d %s"), One.Amount, *UFGItemDescriptor::GetItemName(Item).ToString()));
		}
		Expect(Slots <= Bag->GetSizeLinear(), FString::Printf(TEXT("the materials take %d of %d slots"), Slots, Bag->GetSizeLinear()));
		Bag->Empty();
		Bag->Resize(FMath::Max(Slots, Bag->GetSizeLinear()));
		for (const ItemAmount& One : Cost)
		{
			const TSubclassOf<UFGItemDescriptor> Item = Play->Game.Items[static_cast<int32>(One.Item)];
			const int32 Stack = UFGItemDescriptor::GetStackSize(Item);
			for (int32 Left = One.Amount; Left > 0; Left -= Stack)
			{
				Bag->AddStack(FInventoryStack(FMath::Min(Left, Stack), Item), true);
			}
		}
		PlayInput::Actions().Place();
		AimAt(Plate);
	});
	Then(Settle, [this] {
		if (Play->Mode != APlayActor::EMode::Preview)
		{
			Fail(TEXT("no preview"));
			return;
		}
		FFactory& Factory = Factories.AddDefaulted_GetRef();
		Factory.Name = TEXT("first");
		Factory.Request = Play->Request;
		Factory.Plan = Play->ChosenPlan();
		Factory.Site = Play->Current.Site;
		const TSet<AFGBuildable*> Old(AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef());
		ClickBuild(TEXT("first"));
		for (AFGBuildable* One : AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef())
		{
			if (!Old.Contains(One))
			{
				FBuiltPart& Part = Factory.Built.AddDefaulted_GetRef();
				Part.Actor = One;
				Part.Class = One->GetClass();
				Part.Transform = One->GetActorTransform();
			}
		}
		Supply(Factory);
	});
	SnapFrom(TEXT("first factory"), Plate + FVector(-4000.0, -3000.0, 2500.0), Plate + FVector(2000.0, 1000.0, 400.0));
	Then(WarmSeconds, [this] {
		MeasuredFrom = GetWorld()->GetTimeSeconds();
		for (FFactory& Factory : Factories)
		{
			Factory.MadeBefore = MadeBy(Factory);
		}
	});
	Then(MeasureSeconds, [this] { MeasureRates(); });
}

void ACheckActor::UnlockWhatIsAsked()
{
	AFGSchematicManager* Schematics = AFGSchematicManager::Get(GetWorld());
	AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(UGameplayStatics::GetPlayerCharacter(GetWorld(), 0));
	const Locked* Missing = std::get_if<Locked>(&Play->Result);
	if (Missing == nullptr)
	{
		Fail(TEXT("nothing is locked"));
		return;
	}
	Report(TEXT("  asks ") + Play->MenuState().Blocked.ToString());
	for (const auto& Row : Play->MenuState().Unlocks)
	{
		Report(FString::Printf(TEXT("  needs %s: %s"), *Row.Name.ToString(), *Row.Where.ToString()));
	}
	int32 Late = 0;
	TArray<TSubclassOf<UFGSchematic>> Guided;
	for (const LockedKind& One : FGameParts::AllOf(*Missing))
	{
		const TArray<TSubclassOf<UFGSchematic>> Each = Play->Game.Guide.StepsFor(Play->Game.UnlockerOf(One));
		if (Each.IsEmpty())
		{
			Fail(TEXT("the guide does not help: ") + Play->Game.NameOf(One).ToString());
		}
		for (const TSubclassOf<UFGSchematic>& Next : Each)
		{
			Guided.AddUnique(Next);
		}
	}
	for (const TSubclassOf<UFGSchematic>& One : Guided)
	{
		Late += UFGSchematic::GetTechTier(One) > FirstCheck::FirstTiers || UFGSchematic::GetType(One) == ESchematicType::EST_MAM ? 1 : 0;
		Report(FString::Printf(TEXT("    unlock %s (tier %d)"), *UFGSchematic::GetSchematicDisplayName(One).ToString(), UFGSchematic::GetTechTier(One)));
		Schematics->GiveAccessToSchematic(One, Player);
	}
	Play->RefreshMenu();
	const int32 Unlocks = Guided.Num();
	Expect(Unlocks > 0 && Late == 0 && Play->CanPlace(), FString::Printf(TEXT("%d unlocks open the first factory, %d of them late: %s"), Unlocks, Late, *Play->MenuState().Blocked.ToString()));
	for (const FText& Note : Play->MenuState().Notes)
	{
		Report(TEXT("  note ") + Note.ToString());
	}
}
