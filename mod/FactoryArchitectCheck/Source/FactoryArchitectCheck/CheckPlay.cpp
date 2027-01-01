#include "Algo/AllOf.h"
#include "Camera/CameraActor.h"
#include "CheckActor.h"
#include "Components/BoxComponent.h"
#include "Core/Entrance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "FGBuildablePipelineFlowIndicator.h"
#include "FGBuildableSubsystem.h"
#include "FGCentralStorageSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGCircuitConnectionComponent.h"
#include "FGInventoryComponent.h"
#include "FGPlayerState.h"
#include "FGPowerConnectionComponent.h"
#include "FGRecipeManager.h"
#include "GameFramework/PlayerController.h"
#include "Hologram/FGHologram.h"
#include "Play/PlayActor.h"
#include "PlayInput.h"
#include "Ui/ArchitectHud.h"

#include <algorithm>

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace PlayCheck
{
const FVector Plate(-160000.0, -200000.0, 60000.0);
const FVector BoostPlate = Plate + FVector(50000.0, 0.0, 0.0);
const FVector PipedPlate = BoostPlate + FVector(40000.0, 0.0, 0.0);
const FVector PlannedPlate = PipedPlate + FVector(40000.0, 0.0, 0.0);
constexpr double PlateSize = 40000.0;
constexpr double Settle = 0.7;

struct FSpotState
{
	FVector At = FVector::ZeroVector;
	double Depth = 0.0;
	double Width = 0.0;
};

FVector SiteOf(const APlayActor& Play) { return Play.Current.Site.GetLocation(); }

FString LastNotice(const APlayActor& Play)
{
	const std::vector<Notice>& Shown = Play.Notices.Visible();
	return Shown.empty() ? FString() : FString(Shown.back().Title.c_str()) + TEXT(" ") + Shown.back().Body.c_str();
}

// 모드의 계산을 거치지 않고 게임 레시피에서 바로 구한다.
TArray<TPair<FString, double>> RawsFromGame(const APlayActor& Play)
{
	const TSubclassOf<UFGRecipe> Recipe = Play.Game.Recipes[static_cast<std::size_t>(ProductionOf(Play.Request).Lanes.front().front())];
	const double Cycles = Play.MenuState().MaxPerMinute / UFGRecipe::GetProducts(Recipe)[0].Amount;
	TArray<TPair<FString, double>> Raws;
	for (const FItemAmount& One : UFGRecipe::GetIngredients(Play.GetWorld(), Recipe))
	{
		Raws.Add({UFGItemDescriptor::GetItemName(One.ItemClass).ToString(), One.Amount * Cycles});
	}
	return Raws;
}

// 조립 한 번을 거치는 공장의 입구마다 드는 재료. 게임 레시피를 제품에서 원료 쪽으로 거슬러 구한다.
TArray<TPair<FString, double>> InletsFromGame(const APlayActor& Play)
{
	const Production Making = ProductionOf(Play.Request);
	if (Making.Assemblies.empty())
	{
		return {};
	}
	const auto RecipeOfKind = [&](RecipeKind Kind) { return Play.Game.Recipes[static_cast<std::size_t>(Kind)]; };
	const auto MadeOnce = [&](RecipeKind Kind) { return UFGRecipe::GetProducts(RecipeOfKind(Kind))[0]; };
	const auto Ingredients = [&](RecipeKind Kind) { return UFGRecipe::GetIngredients(Play.GetWorld(), RecipeOfKind(Kind)); };
	const RecipeKind Last = Making.Assemblies[0];
	const double Assembled = Play.MenuState().MaxPerMinute / MadeOnce(Last).Amount;
	TArray<TPair<FString, double>> Inlets;
	for (const std::vector<RecipeKind>& Lane : Making.Lanes)
	{
		double Wanted = 0.0;
		for (const FItemAmount& One : Ingredients(Last))
		{
			Wanted += One.ItemClass == MadeOnce(Lane.back()).ItemClass ? One.Amount * Assembled : 0.0;
		}
		for (auto Stage = Lane.rbegin(); Stage != Lane.rend(); ++Stage)
		{
			const double Cycles = Wanted / MadeOnce(*Stage).Amount;
			const TArray<FItemAmount> Used = Ingredients(*Stage);
			Wanted = Cycles * Used[0].Amount;
			for (int32 Index = 0; std::next(Stage) == Lane.rend() && Index < Used.Num(); ++Index)
			{
				Inlets.Add({UFGItemDescriptor::GetItemName(Used[Index].ItemClass).ToString(), Cycles * Used[Index].Amount});
			}
		}
	}
	return Inlets;
}

FString OrderOf(const TArray<TPair<FString, double>>& Raws, int32 Each)
{
	TArray<FString> Names;
	for (const TPair<FString, double>& Raw : Raws)
	{
		Names.Add(FString::Printf(TEXT("%s %d개(분당 %s개)"), *Raw.Key, Each, *FString::SanitizeFloat(FMath::RoundToDouble(Raw.Value * 10.0) / 10.0, 0)));
	}
	return FString::Join(Names, TEXT(", "));
}

struct FPipedRaws
{
	FString Order;
	// 함께 나오는 유체가 없으면 비어 있다.
	FString FluidOut;
	double Solids = 0.0;
	double Fluids = 0.0;
};

// 유체가 드는 공장이 안내해야 할 순서와 양. 게임 레시피에서 바로 구한다.
FPipedRaws PipedFromGame(const APlayActor& Play)
{
	const TSubclassOf<UFGRecipe> Recipe = Play.Game.Recipes[static_cast<std::size_t>(RecipeOf(Play.Request))];
	const double Cycles = Play.MenuState().MaxPerMinute / UFGRecipe::GetProducts(Recipe)[0].Amount;
	FPipedRaws Raws;
	TArray<FString> Solids;
	TArray<FString> Fluids;
	for (const FItemAmount& One : UFGRecipe::GetIngredients(Play.GetWorld(), Recipe))
	{
		const bool bSolid = UFGItemDescriptor::GetForm(One.ItemClass) == EResourceForm::RF_SOLID;
		const double Amount = One.Amount * Cycles / (bSolid ? 1.0 : 1000.0);
		(bSolid ? Raws.Solids : Raws.Fluids) += Amount;
		(bSolid ? Solids : Fluids).Add(FString::Printf(TEXT("%s(분당 %s%s)"), *UFGItemDescriptor::GetItemName(One.ItemClass).ToString(), *FString::SanitizeFloat(FMath::RoundToDouble(Amount * 10.0) / 10.0, 0), bSolid ? TEXT("개") : TEXT(" m³")));
	}
	Raws.Order = (Solids.IsEmpty() ? FString() : FString::Printf(TEXT("벨트: %s. "), *FString::Join(Solids, TEXT(", ")))) + FString::Printf(TEXT("파이프: %s."), *FString::Join(Fluids, TEXT(", ")));
	if (const TArray<FItemAmount> Out = UFGRecipe::GetProducts(Recipe); Out.Num() > 1)
	{
		Raws.FluidOut = FString::Printf(TEXT("%s(분당 %s m³)도 나옵니다. 빼내지 않으면 기계가 멈춥니다."), *UFGItemDescriptor::GetItemName(Out[1].ItemClass).ToString(), *FString::SanitizeFloat(FMath::RoundToDouble(Out[1].Amount * Cycles / 100.0) / 10.0, 0));
	}
	return Raws;
}

std::vector<ItemAmount> PlentyFor(const APlayActor& Play)
{
	std::vector<ItemAmount> Items;
	for (int32 Index = 0; Index < Play.Game.Items.Num(); ++Index)
	{
		Items.push_back({static_cast<ItemId>(Index), MAX_int32 / 2});
	}
	return Items;
}
}

AActor* ACheckActor::Ground(const FVector& Center, const FVector& Size, const FRotator& Turn)
{
	AActor* Slab = GetWorld()->SpawnActor<AActor>();
	UBoxComponent* Box = NewObject<UBoxComponent>(Slab);
	Slab->SetRootComponent(Box);
	Box->SetBoxExtent(Size / 2.0);
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Slab->SetActorLocationAndRotation(Center, Turn);
	return Slab;
}

void ACheckActor::AimAt(const FVector& Target, double Behind)
{
	const FVector Eye = Target + FRotator(0.0, AimYaw, 0.0).RotateVector(FVector(-Behind, 0.0, 1500.0));
	Camera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
}

void ACheckActor::Hold(bool bShift, bool bControl) { PlayInput::Keys() = FModifierKeysState(bShift, false, bControl, false, false, false, false, false, false); }

void ACheckActor::PutFloor(const FVector& At)
{
	Plan One;
	Placement Floor;
	Floor.Kind = Part::Floor;
	One.Placements.push_back(Floor);
	const FBuildOutcome Outcome = Build(*GetWorld(), Play->Game, One, FTransform(At), {});
	if (!Outcome.bSucceeded)
	{
		Fail(TEXT("floor in the way: ") + Outcome.Problem);
	}
}

void ACheckActor::PutBelt(const FVector& From, const FVector& To)
{
	const auto Meters = [](const FVector& At) { return Vector{At.X / 100.0, At.Y / 100.0, At.Z / 100.0}; };
	Plan One;
	Connection Belt;
	Belt.Kind = Part::Belt;
	Belt.To.Position = Meters(To - From);
	One.Connections.push_back(Belt);
	const FBuildOutcome Outcome = Build(*GetWorld(), Play->Game, One, FTransform(From), {});
	if (!Outcome.bSucceeded)
	{
		Fail(TEXT("belt in the way: ") + Outcome.Problem);
	}
}

void ACheckActor::Stock(int32 Each)
{
	TArray<FItemAmount> Items;
	for (const TSubclassOf<UFGItemDescriptor>& Item : Play->Game.Items)
	{
		Items.Add(FItemAmount(Item, Each));
	}
	AFGCentralStorageSubsystem* Central = AFGCentralStorageSubsystem::Get(GetWorld());
	const FArrayProperty* Stored = FindFProperty<FArrayProperty>(Central->GetClass(), TEXT("mStoredItems"));
	*Stored->ContainerPtrToValuePtr<TArray<FItemAmount>>(Central) = Items;
}

void ACheckActor::Give(int32 Each)
{
	UFGInventoryComponent* Bag = Play->GetCharacter()->GetInventory();
	Bag->Empty();
	int32 Slots = 0;
	for (const TSubclassOf<UFGItemDescriptor>& Item : Play->Game.Items)
	{
		Slots += FMath::DivideAndRoundUp(Each, UFGItemDescriptor::GetStackSize(Item));
	}
	Bag->Resize(Slots + 1);
	for (const TSubclassOf<UFGItemDescriptor>& Item : Play->Game.Items)
	{
		const int32 Stack = UFGItemDescriptor::GetStackSize(Item);
		for (int32 Left = Each; Left > 0; Left -= Stack)
		{
			Bag->AddStack(FInventoryStack(FMath::Min(Left, Stack), Item), true);
		}
	}
}

void ACheckActor::Expect(bool bGood, const FString& Line) { bGood ? Report(TEXT("ok ") + Line) : Fail(Line); }

// 자리를 잡은 공장을 클릭해 짓고, 줄어든 재료와 해체할 때 돌려받을 재료를 센다.
void ACheckActor::ClickBuild(const FString& Name)
{
	const AFGCharacterPlayer& Player = *Play->GetCharacter();
	const FHudState Hud = Play->HudState();
	if (Play->Mode != APlayActor::EMode::Preview || Hud.Placing != EPlacing::Ready)
	{
		Fail(FString::Printf(TEXT("%s is not ready: %s"), *Name, *Hud.Reason.ToString()));
		return;
	}
	const std::vector<ItemAmount> Cost = TotalCost(Play->ChosenPlan(), Play->Game.Catalog, Play->Current.Pillars.Num());
	const int32 Shards = Play->ChosenPlan().Shards;
	const std::vector<ItemAmount> Before = Play->Game.Owned(Player);
	const TSet<AFGBuildable*> Old(AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef());
	// 자리가 차 있으면 새 알림은 보이지 않고 기다린다.
	Play->Notices = NoticeQueue();
	const bool bTaken = Play->HandleMouse(EKeys::LeftMouseButton);
	const std::vector<ItemAmount> After = Play->Game.Owned(Player);
	int32 Wrong = 0;
	int32 Spent = 0;
	for (std::size_t Index = 0; Index < Before.size(); ++Index)
	{
		int32 Wanted = 0;
		for (const ItemAmount& One : Cost)
		{
			Wanted += One.Item == Before[Index].Item ? One.Amount : 0;
		}
		Spent += Before[Index].Amount - After[Index].Amount;
		Wrong += Before[Index].Amount - After[Index].Amount == Wanted ? 0 : 1;
	}
	Expect(bTaken && Wrong == 0 && Spent > 0, FString::Printf(TEXT("%s spent %d items, %d kinds off"), *Name, Spent, Wrong));
	Expect(Play->Mode == APlayActor::EMode::Idle && PlayCheck::LastNotice(*Play).Contains(TEXT("지었습니다")), Name + TEXT(" notice: ") + PlayCheck::LastNotice(*Play));

	int32 Refunds = 0;
	int32 Bad = 0;
	int32 Inside = 0;
	int32 Unbound = 0;
	for (AFGBuildable* One : AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef())
	{
		// 유량 표시기는 게임이 파이프마다 스스로 세운다.
		if (!Old.Contains(One) && One->GetBlueprintProxy() == nullptr && !One->IsA<AFGBuildablePipelineFlowIndicator>())
		{
			++Unbound;
			Report(FString::Printf(TEXT("%s is out of the bundle"), *One->GetClass()->GetName()));
		}
		Inside += Old.Contains(One) ? 0 : ShardsIn(*One, Play->Game);
		const int32 Slot = Old.Contains(One) ? INDEX_NONE : Play->Game.Parts.IndexOfByPredicate([&](const FPart& Part) { return Part.Class == One->GetClass(); });
		if (Slot == INDEX_NONE)
		{
			continue;
		}
		const Part Kind = static_cast<Part>(static_cast<std::size_t>(Slot) % PartCount);
		const bool bByLength = Kind == Part::Belt || Kind == Part::Lift || Kind == Part::Pipe || Kind == Part::PowerLine;
		TArray<FInventoryStack> Back;
		IFGDismantleInterface::Execute_GetDismantleRefund(One, Back, false);
		// 기계에 이은 전선은 기계와 함께 해체된다.
		int32 Wires = 0;
		TInlineComponentArray<UFGCircuitConnectionComponent*> Sockets(One);
		for (const UFGCircuitConnectionComponent* Socket : Sockets)
		{
			Wires += Socket->GetNumConnections();
		}
		const std::vector<ItemAmount>& Wire = Play->Game.Catalog.Cost[SlotOf(0, Part::PowerLine)];
		for (const ItemAmount& Paid : Play->Game.Catalog.Cost[static_cast<std::size_t>(Slot)])
		{
			int32 Got = 0;
			for (const FInventoryStack& Stack : Back)
			{
				Got += Stack.Item.GetItemClass() == Play->Game.Items[static_cast<int32>(Paid.Item)] ? Stack.NumItems : 0;
			}
			const bool bWithWires = Wire.front().Item == Paid.Item && Got > Paid.Amount && Got <= Paid.Amount + Wires * Wire.front().Amount * 4;
			if (Got != Paid.Amount && !bWithWires && !(bByLength && Got > 0 && Got % Paid.Amount == 0))
			{
				++Bad;
				Report(FString::Printf(TEXT("%s returns %d of %d"), *One->GetClass()->GetName(), Got, Paid.Amount));
			}
		}
		++Refunds;
	}
	Expect(Refunds > 0 && Bad == 0, FString::Printf(TEXT("%s refunds %d parts, %d off"), *Name, Refunds, Bad));
	Expect(Inside == Shards, FString::Printf(TEXT("%s returns %d somersloops of %d"), *Name, Inside, Shards));
	Expect(Unbound == 0, FString::Printf(TEXT("%s leaves %d parts out of its bundle"), *Name, Unbound));
}

void ACheckActor::CheckLocks()
{
	using namespace PlayCheck;
	AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
	const int32 Known = Manager->GetAllAvailableRecipes().Num();
	const FMenuActions& Do = PlayInput::Actions();

	Do.PickProduct(static_cast<int32>(Product::SmartPlating));
	Do.SetRate(7.0);
	Do.PickStoreys(2);
	Do.PickStoreys(1);
	const FString Why = Play->MenuState().Blocked.ToString();
	Expect(Play->Request.PerMinute == 7.0 && Why.Contains(TEXT("먼저 해제해야 합니다")), FString::Printf(TEXT("locked item keeps rate %.1f: %s"), Play->Request.PerMinute, *Why));
	Do.Place();
	Expect(Play->Mode == APlayActor::EMode::Menu, TEXT("locked item cannot be placed"));

	Do.PickProduct(static_cast<int32>(Product::IronPlate));
	if (!Play->Game.Catalog.Unlocked[SlotOf(0, Part::Lift)])
	{
		Do.PickStoreys(2);
		const FString Lift = Play->MenuState().Blocked.ToString();
		Expect(Lift.Contains(Play->Game.PartOf(Part::Lift).Name.ToString()) && !Play->CanPlace(), TEXT("two storeys without lifts: ") + Lift);
		Do.PickStoreys(1);
	}
	const std::vector<ItemAmount> Rich = PlentyFor(*Play);
	int32 Worse = 0;
	int32 Changed = Manager->GetAllAvailableRecipes().Num() == Known ? 0 : 1;
	std::size_t Missing = MAX_int32;
	std::size_t Placed = 0;
	for (int32 Slot = 0; Slot < Play->Game.Parts.Num(); ++Slot)
	{
		const FPart& One = Play->Game.Parts[Slot];
		if (!One.IsValid() || Play->Game.Catalog.Unlocked[static_cast<std::size_t>(Slot)])
		{
			continue;
		}
		Manager->AddAvailableRecipe(One.Recipe);
		const int32 Now = Manager->GetAllAvailableRecipes().Num();
		Play->RefreshMenu();
		Changed += Manager->GetAllAvailableRecipes().Num() == Now ? 0 : 1;
		const Plan* Chosen = std::get_if<Plan>(&Play->Result);
		if (!Play->Game.Catalog.Unlocked[static_cast<std::size_t>(Slot)])
		{
			Fail(TEXT("unlock is not seen: ") + One.Name.ToString());
		}
		if (Chosen != nullptr)
		{
			Worse += Chosen->Placements.size() < Placed ? 1 : 0;
			Placed = Chosen->Placements.size();
			if (Chosen->Missing.size() != Missing)
			{
				Report(FString::Printf(TEXT("%s unlocked, %d kinds missing, %d placements"), *One.Name.ToString(), static_cast<int32>(Chosen->Missing.size()), static_cast<int32>(Chosen->Placements.size())));
			}
			Missing = Chosen->Missing.size();
		}
	}
	for (std::size_t Index = 0; Index < RecipeCount; ++Index)
	{
		if (Play->Game.Recipes[Index] && !IsAlternate(static_cast<RecipeKind>(Index)) && !Play->Game.Catalog.Recipes[Index])
		{
			Manager->AddAvailableRecipe(Play->Game.Recipes[Index]);
		}
	}
	Play->RefreshMenu();
	const Plan* Full = std::get_if<Plan>(&Play->Result);
	const Plan Dressed = Full != nullptr ? Decorate(*Full, Play->Request, Play->Game.Catalog, Rich, 0) : Plan();
	const bool bLockedDecor = std::any_of(Dressed.Decorations.begin(), Dressed.Decorations.end(), [](const DecorResult& One) { return One.State == DecorState::Locked; });
	Expect(Full != nullptr && Full->Missing.empty() && Dressed.Substituted.empty() && !bLockedDecor && Worse == 0, FString::Printf(TEXT("everything unlocked builds the whole factory, missing %d substituted %d locked decor %d worse %d"), Full != nullptr ? static_cast<int32>(Full->Missing.size()) : -1, static_cast<int32>(Dressed.Substituted.size()), bLockedDecor, Worse));
	Expect(Changed == 0, TEXT("the menu unlocks nothing by itself"));
	KnownRecipes = Manager->GetAllAvailableRecipes().Num();
}

void ACheckActor::CheckMenu()
{
	using namespace PlayCheck;
	const FMenuActions& Do = PlayInput::Actions();
	const auto Total = [](const FMenuState& State) {
		int32 Sum = 0;
		for (const FMaterialRow& Row : State.Materials)
		{
			Sum += Row.Needed;
		}
		return Sum;
	};
	const auto Same = [](const FMenuState& A, const FMenuState& B) {
		bool bSame = A.Materials.Num() == B.Materials.Num();
		for (int32 Index = 0; bSame && Index < A.Materials.Num(); ++Index)
		{
			bSame = A.Materials[Index].Needed == B.Materials[Index].Needed && A.Materials[Index].Name.EqualTo(B.Materials[Index].Name);
		}
		return bSame;
	};
	const FMenuState Base = Play->MenuState();
	const auto Differs = [&](const TCHAR* Name, bool bMore) {
		const FMenuState Now = Play->MenuState();
		Expect(Now.Blocked.IsEmpty() && !Same(Now, Base) && bMore, FString::Printf(TEXT("%s: items %d -> %d, lines %d -> %d, height %.1f -> %.1f"), Name, Total(Base), Total(Now), Base.Lines, Now.Lines, Base.HeightMeters, Now.HeightMeters));
	};
	Do.SetRate(Play->LineRate * 4.0);
	Differs(TEXT("rate"), Play->MenuState().Lines == 4);
	Do.SetRate(100000.0);
	Expect(Play->MenuState().Blocked.ToString().Contains(TEXT("너무 큽니다")), TEXT("too large: ") + Play->MenuState().Blocked.ToString());
	Do.SetRate(-1.0);
	Expect(Play->MenuState().Blocked.ToString().Contains(TEXT("올바른")), TEXT("bad rate: ") + Play->MenuState().Blocked.ToString());
	Do.SetRate(Play->LineRate * 2.0);
	Do.PickStyle(1);
	Differs(TEXT("style"), Play->MenuState().Style == 1);
	Do.PickStyle(0);
	Do.PickShape(1);
	Differs(TEXT("shape"), Play->MenuState().Shape == 1);
	Do.PickShape(0);
	Do.SetBuilding(false);
	Differs(TEXT("no building"), Total(Play->MenuState()) < Total(Base));
	Do.SetBuilding(true);

	Do.PickStoreys(3);
	const double OneStorey = Play->LineRate * MaxLinesOf(Play->Request);
	Do.SetRate(OneStorey * 3.0);
	Expect(Play->CanPlace(), FString::Printf(TEXT("three storeys make %.0f"), Play->Request.PerMinute));
	Do.PickStoreys(1);
	Expect(Play->CanPlace() && Play->Request.PerMinute == OneStorey, FString::Printf(TEXT("one storey lowers the rate to %.0f"), Play->Request.PerMinute));
	Do.PickStoreys(3);
	Do.SetRate(OneStorey * 3.0);
	Do.SetBuilding(false);
	Expect(Play->CanPlace() && Play->Request.PerMinute == OneStorey, FString::Printf(TEXT("no building lowers the rate to %.0f"), Play->Request.PerMinute));
	Do.SetDeck(true);
	Do.SetRate(OneStorey * 3.0);
	const FMenuState Decked = Play->MenuState();
	Expect(Play->CanPlace() && Decked.bDeck && !Decked.bWithBuilding && Decked.Storeys == 3 && Decked.HeightMeters > 2.0 * Decked.StoreyMeters, FString::Printf(TEXT("floors only keep three storeys at %.0f, %d x %d tiles, %.0f m high"), Play->Request.PerMinute, Decked.WidthTiles, Decked.DepthTiles, Decked.HeightMeters));
	Do.SetBuilding(true);
	Expect(Play->CanPlace() && !Play->MenuState().bDeck && Play->MenuState().Storeys == 3, TEXT("the building comes back with its storeys"));
	Do.PickStoreys(1);
	Do.PickProduct(static_cast<int32>(Product::IronPlate));
}

void ACheckActor::CheckPlacing()
{
	using namespace PlayCheck;
	static FSpotState First;
	const FVector Near = Plate + FVector(-12000.0, -12000.0, 0.0);
	Then(0.0, [this, Near] {
		Give(FullBag);
		GetWorld()->GetFirstPlayerController()->SetControlRotation(FRotator::ZeroRotator);
		PlayInput::Actions().Place();
		AimAt(Near);
	});
	Snap(TEXT("factory preview"), [this, Near] { AimAt(Near, 5000.0); });
	Then(0.0, [this, Near] { AimAt(Near); });
	Then(Settle, [this] {
		const FHudState Hud = Play->HudState();
		Expect(Play->Mode == APlayActor::EMode::Preview && Hud.Placing == EPlacing::Ready && !Play->Menu.IsValid(), TEXT("preview is ready ") + Hud.Reason.ToString());
		const auto Moves = [this](const TCHAR* Name, const FKey& Key, const FVector& Wanted) {
			const FVector Before = SiteOf(*Play);
			const bool bTaken = Play->HandleKey(Key, false);
			const FVector Moved = (SiteOf(*Play) - Before) / 100.0;
			Expect(bTaken && Moved.Equals(Wanted, 0.01), FString::Printf(TEXT("%s moves %s"), Name, *Moved.ToCompactString()));
		};
		Moves(TEXT("up"), EKeys::Up, FVector(1, 0, 0));
		Expect(Play->bLocked && Play->HudState().bLocked, TEXT("arrow locks the place"));
		Moves(TEXT("down"), EKeys::Down, FVector(-1, 0, 0));
		Moves(TEXT("right"), EKeys::Right, FVector(0, 1, 0));
		Moves(TEXT("left"), EKeys::Left, FVector(0, -1, 0));
		Moves(TEXT("page up"), EKeys::PageUp, FVector(0, 0, 1));
		Expect(Play->HudState().Snap.ToString().Contains(TEXT("1 m 올림")), Play->HudState().Snap.ToString());
		Moves(TEXT("page down"), EKeys::PageDown, FVector(0, 0, -1));
		Hold(true, false);
		Moves(TEXT("shift up"), EKeys::Up, FVector(8, 0, 0));
		Moves(TEXT("shift page up"), EKeys::PageUp, FVector(0, 0, 4));
		Moves(TEXT("shift page down"), EKeys::PageDown, FVector(0, 0, -4));
		Moves(TEXT("shift down"), EKeys::Down, FVector(-8, 0, 0));
		Hold(false, false);
		const double Yaw = Play->Current.Site.Rotator().Yaw;
		const bool bWheel = Play->HandleWheel(1.0f);
		Expect(bWheel && FMath::IsNearlyEqual(FMath::Abs(FRotator::NormalizeAxis(Play->Current.Site.Rotator().Yaw - Yaw)), 90.0, 0.01), TEXT("wheel turns a locked place"));
		Play->HandleWheel(-1.0f);
		Expect(!Play->HandleKey(EKeys::W, false) && Play->HandleKey(EKeys::LeftControl, false), TEXT("walking keys stay with the game, control does not"));
		Play->HandleKey(EKeys::H, false);
		Expect(!Play->bLocked, TEXT("H unlocks"));
	});
	Then(Settle, [this] {
		Play->HandleKey(EKeys::H, false);
		First.At = SiteOf(*Play);
		AimAt(Plate + FVector(5000.0, 0.0, 0.0));
	});
	Then(Settle, [this] {
		Expect(SiteOf(*Play).Equals(First.At, 1.0), TEXT("locked place ignores the aim"));
		Play->HandleKey(EKeys::H, false);
		Hold(false, true);
		AimAt(Plate + FVector(-12030.0, -12170.0, 0.0));
	});
	Then(Settle, [this] {
		First.At = SiteOf(*Play);
		First.Depth = Play->SizeOfSite().Depth * 100.0;
		First.Width = Play->SizeOfSite().Width * 100.0;
		Expect(Play->HudState().Snap.ToString().Contains(TEXT("격자")), TEXT("control snaps: ") + Play->HudState().Snap.ToString());
		CheckWorldGrid(Plate + FVector(-12030.0, -12170.0, 0.0));
		const FMenuState Shown = Play->MenuState();
		int32 Off = 0;
		for (const ItemAmount& One : TotalCost(Play->ChosenPlan(), Play->Game.Catalog, Play->Current.Pillars.Num()))
		{
			const FText Name = UFGItemDescriptor::GetItemName(Play->Game.Items[static_cast<int32>(One.Item)]);
			const FMaterialRow* Row = Shown.Materials.FindByPredicate([&](const FMaterialRow& Each) { return Each.Name.EqualTo(Name); });
			Off += Row != nullptr && Row->Needed == One.Amount ? 0 : 1;
		}
		Expect(Off == 0, TEXT("flat ground costs what the menu shows"));
		ClickBuild(TEXT("first"));
		Play->OpenMenu();
		PlayInput::Actions().Place();
		AimAt(Plate + FVector(4333.0, 5777.0, 0.0));
	});
	Then(Settle, [this] {
		const FVector Apart = (SiteOf(*Play) - First.At) / 800.0;
		const auto Whole = [](double Value) { return FMath::IsNearlyEqual(Value, FMath::RoundToDouble(Value), 0.001); };
		Expect(Whole(Apart.X) && Whole(Apart.Y), FString::Printf(TEXT("control keeps one grid: %.3f %.3f tiles apart"), Apart.X, Apart.Y));
		Hold(false, false);
	});

	struct FSide
	{
		const TCHAR* Name;
		double X;
		double Y;
		double Behind;
		bool bFree;
	};
	for (const FSide& Side : {FSide{TEXT("right"), 0.0, 1.0, 600.0, true}, FSide{TEXT("left"), 0.0, -1.0, 600.0, true}, FSide{TEXT("front"), -1.0, 0.0, 600.0, false}, FSide{TEXT("back"), 1.0, 0.0, -600.0, false}})
	{
		Then(0.0, [this, Side] { AimAt(FVector(First.At.X + Side.X * First.Depth + 70.0, First.At.Y + (0.5 + Side.Y) * First.Width + 60.0, Plate.Z), Side.Behind); });
		Then(Settle, [this, Side] {
			const FVector Gap = SiteOf(*Play) - First.At - FVector(Side.X * First.Depth, Side.Y * First.Width, 0.0);
			const FString Why = Play->Current.Problem;
			Expect(Play->Spot.Snap == APlayActor::ESnap::Floor && Gap.IsNearlyZero(1.0), FString::Printf(TEXT("%s side joins the floor, off by %s cm"), Side.Name, *Gap.ToCompactString()));
			Expect(Side.bFree ? Why.IsEmpty() && Play->Current.CoveredWalls.size() > 0 && Play->Current.BlockedDecor.empty() : !Why.IsEmpty(), FString::Printf(TEXT("%s side: %s covered walls %d, blocked decor %d"), Side.Name, *Why, static_cast<int32>(Play->Current.CoveredWalls.size()), static_cast<int32>(Play->Current.BlockedDecor.size())));
		});
	}
	Then(0.0, [this] { AimAt(FVector(First.At.X + 1200.0, First.At.Y + First.Width * 0.8, Plate.Z)); });
	Then(Settle, [this] {
		Expect(Play->Current.Problem.Contains(TEXT("겹칩니다")), TEXT("on top of a factory: ") + Play->Current.Problem);
		AimAt(FVector(First.At.X + 70.0, First.At.Y + 1.5 * First.Width + 60.0, Plate.Z));
	});

	// 차원 저장소를 먼저 쓰는 설정.
	Then(Settle, [this] {
		AFGPlayerState* State = Play->GetCharacter()->GetPlayerState<AFGPlayerState>();
		State->SetTakeFromInventoryBeforeCentralStorage(false);
		Give(FullBag);
		Stock(30);
		const Plan Whole = Decorate(std::get<Plan>(Play->Result), Play->Request, Play->Game.Catalog, Play->Owned(), 0);
		const int32 Fewer = static_cast<int32>(Whole.Placements.size()) - static_cast<int32>(Play->ChosenPlan().Placements.size());
		Expect(Fewer > 0 && Fewer == static_cast<int32>(Play->Current.CoveredWalls.size()), FString::Printf(TEXT("shared wall is single, %d fewer parts"), Fewer));
		const std::vector<ItemAmount> Cost = TotalCost(Play->ChosenPlan(), Play->Game.Catalog, Play->Current.Pillars.Num());
		ClickBuild(TEXT("beside"));
		CheckOrder(TEXT("storage first"), Cost, false, FullBag, 30);
		State->SetTakeFromInventoryBeforeCentralStorage(true);
		Give(30);
		Stock(FullBag);
		Play->OpenMenu();
		PlayInput::Actions().Place();
		AimAt(Plate + FVector(-12000.0, 6000.0, 0.0));
	});
	Then(Settle, [this] {
		const std::vector<ItemAmount> Cost = TotalCost(Play->ChosenPlan(), Play->Game.Catalog, Play->Current.Pillars.Num());
		ClickBuild(TEXT("third"));
		CheckOrder(TEXT("bag first"), Cost, true, 30, FullBag);
		Stock(0);
		Play->OpenMenu();
		Give(FullBag);
		PlayInput::Actions().Place();
		AimAt(Plate + FVector(4000.0, 6000.0, 0.0));
	});
	BreakBuild(TEXT("factory"), false);
	Then(0.0, [this] {
		Play->OpenMenu();
		PlayInput::Actions().Place();
		AimAt(Plate + FVector(4000.0, 6000.0, 0.0));
	});
	Then(Settle, [this] {
		Expect(Play->HudState().Placing == EPlacing::Ready, TEXT("ready before the bag is emptied"));
		Play->GetCharacter()->GetInventory()->Empty();
		const int32 Buildings = AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef().Num();
		Play->HandleMouse(EKeys::LeftMouseButton);
		const FHudState Hud = Play->HudState();
		Expect(AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef().Num() == Buildings && Play->Mode == APlayActor::EMode::Preview && Hud.Placing == EPlacing::Short, TEXT("emptied bag builds nothing: ") + Hud.Reason.ToString());
		Play->HandleMouse(EKeys::RightMouseButton);
		Expect(Play->Mode == APlayActor::EMode::Menu, TEXT("right click goes back to the menu"));
		Expect(Play->HandleKey(EKeys::Escape, false) && Play->Mode == APlayActor::EMode::Idle && !Play->HandleKey(EKeys::Escape, false), TEXT("escape closes the menu"));
	});
}

void ACheckActor::CheckOrder(const FString& Name, const std::vector<ItemAmount>& Cost, bool bBagFirst, int32 Bag, int32 Stored)
{
	int32 Off = 0;
	int32 Both = 0;
	for (const ItemAmount& One : Cost)
	{
		const TSubclassOf<UFGItemDescriptor> Item = Play->Game.Items[static_cast<int32>(One.Item)];
		const int32 BagLeft = Play->GetCharacter()->GetInventory()->GetNumItems(Item);
		const int32 FirstUsed = FMath::Min(One.Amount, bBagFirst ? Bag : Stored);
		const int32 Wanted = Bag - (bBagFirst ? FirstUsed : One.Amount - FirstUsed);
		Off += BagLeft == Wanted ? 0 : 1;
		Both += FirstUsed < One.Amount ? 1 : 0;
	}
	Expect(Off == 0 && Both > 0, FString::Printf(TEXT("%s: %d kinds from both places, %d off"), *Name, Both, Off));
}

void ACheckActor::CheckForecourt()
{
	using namespace PlayCheck;
	const FVector Yard = Plate + FVector(0.0, -60000.0, 0.0);
	const FVector At = Yard + FVector(-4000.0, -5000.0, 0.0);
	const auto IsBlocked = [this](Decor Kind) { return std::find(Play->Current.BlockedDecor.begin(), Play->Current.BlockedDecor.end(), Kind) != Play->Current.BlockedDecor.end(); };
	Then(0.0, [this, At, Yard] {
		Ground(Yard - FVector(0.0, 0.0, 100.0), FVector(20000.0, 20000.0, 200.0));
		Give(FullBag);
		Play->OpenMenu();
		const double Plain = Play->SizeOfSite().Depth;
		PlayInput::Actions().PickEntrance(1);
		Expect(Play->MenuState().Entrance == 1 && FMath::IsNearlyEqual(Play->SizeOfSite().Depth - Plain, 8.0), FString::Printf(TEXT("forecourt deepens the site %.0f -> %.0f"), Plain, Play->SizeOfSite().Depth));
		PlayInput::Actions().Place();
		AimAt(At);
	});
	Snap(TEXT("forecourt preview"), [this, At] { AimAt(At, 5000.0); });
	Then(0.0, [this, At] { AimAt(At); });
	Then(Settle, [this, At, IsBlocked] {
		Expect(Play->HudState().Placing == EPlacing::Ready && !IsBlocked(Decor::Containers), TEXT("forecourt is ready ") + Play->HudState().Reason.ToString());
		const FVector Edge = Play->Current.Site.TransformPosition(FVector(-800.0, Play->SizeOfSite().Width * 50.0, 0.0));
		Expect(FVector::Dist2D(Edge, At) < 120.0, FString::Printf(TEXT("forecourt starts at the aim, off by %.0f cm"), FVector::Dist2D(Edge, At)));
		Play->HandleKey(EKeys::H, false);
		const FTransform Before = Play->Current.Site;
		const FVector Pivot(-800.0, FMath::FloorToDouble(Play->SizeOfSite().Width / 16.0) * 800.0, 0.0);
		const FVector Held = Before.TransformPosition(Pivot);
		Play->HandleWheel(1.0f);
		Expect(FVector::Dist2D(Play->Current.Site.TransformPosition(Pivot), Held) < 1.0, TEXT("turning holds the outer edge of the forecourt"));
		Play->HandleWheel(-1.0f);
		Expect(Play->Current.Site.Equals(Before, 1.0), TEXT("turning back returns to the same place"));
		PutFloor(Play->Current.Site.TransformPosition(FVector(300.0, Play->SizeOfSite().Width * 100.0 + 420.0, 600.0)));
	});
	Then(Settle, [this, Yard, IsBlocked] {
		const FHudState Hud = Play->HudState();
		Expect(Hud.Placing == EPlacing::Ready && IsBlocked(Decor::Containers) && Hud.Advice.ToString().Contains(TEXT("컨테이너")), TEXT("blocked container yard: ") + Hud.Reason.ToString() + Hud.Advice.ToString());
		ClickBuild(TEXT("forecourt"));
		Play->OpenMenu();
		PlayInput::Actions().Place();
		AimAt(Yard + FVector(-4000.0, 5000.0, 0.0));
	});
	Then(Settle, [this] {
		Expect(Play->HudState().Placing == EPlacing::Ready, TEXT("second forecourt is ready ") + Play->HudState().Reason.ToString());
		Play->HandleKey(EKeys::H, false);
		PutFloor(Play->Current.Site.TransformPosition(FVector(-400.0, 1200.0, 300.0)));
	});
	Then(Settle, [this] {
		Expect(Play->Current.Problem.Contains(TEXT("겹칩니다")), TEXT("building on the forecourt: ") + Play->Current.Problem);
		Play->HandleKey(EKeys::Escape, false);
		Play->OpenMenu();
		PlayInput::Actions().PickEntrance(0);
		Expect(Play->MenuState().Entrance == 0, TEXT("plain entrance again"));
		Play->HandleKey(EKeys::Escape, false);
	});
}

void ACheckActor::CheckYard()
{
	using namespace PlayCheck;
	const FVector Middle = Plate + FVector(0.0, -100000.0, 0.0);
	const FVector Half(10000.0, 15000.0, 100.0);
	const FVector At = Middle + FVector(-4000.0, -11000.0, 0.0);
	const auto IsBlocked = [this] { return std::find(Play->Current.BlockedDecor.begin(), Play->Current.BlockedDecor.end(), Decor::Containers) != Play->Current.BlockedDecor.end(); };
	const auto State = [this, IsBlocked] { return FString::Printf(TEXT("yard blocked %d, %s%s"), IsBlocked() ? 1 : 0, *Play->HudState().Reason.ToString(), *Play->HudState().Advice.ToString()); };
	const auto Built = [this] {
		const UClass* Kind = Play->Game.Parts[static_cast<int32>(SlotOf(0, Part::Container))].Class;
		int32 Count = 0;
		for (const AFGBuildable* One : AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef())
		{
			Count += One->GetClass() == Kind ? 1 : 0;
		}
		return Count;
	};
	const auto Choose = [this](const FVector& Target) {
		Give(FullBag);
		Play->OpenMenu();
		PlayInput::Actions().PickEntrance(2);
		PlayInput::Actions().Place();
		AimAt(Target);
	};
	Then(0.0, [this, Middle, Half, At, Choose] {
		Ground(Middle - FVector(0.0, 0.0, Half.Z), Half * 2.0);
		Choose(At);
	});
	Then(Settle, [this, Middle, Half, At, IsBlocked, State] {
		Expect(Play->HudState().Placing == EPlacing::Ready && !IsBlocked(), TEXT("open yard: ") + State());
		const FVector Out = Play->Current.Site.TransformVectorNoScale(FVector::YAxisVector);
		const FVector Edge = Play->Current.Site.TransformPosition(FVector(0.0, Play->SizeOfSite().Width * 100.0 + 1600.0, 0.0));
		const double Reach = FMath::Abs(Out.X) * Half.X + FMath::Abs(Out.Y) * Half.Y;
		AimAt(At + Out * (Reach + 500.0 - FVector::DotProduct(Edge - Middle, Out)));
	});
	Then(Settle, [this, At, IsBlocked, State] {
		Expect(Play->HudState().Placing == EPlacing::Ready && IsBlocked(), TEXT("yard over the edge of the ground: ") + State());
		AimAt(At);
	});
	const TSharedRef<TWeakObjectPtr<AActor>> Ledge = MakeShared<TWeakObjectPtr<AActor>>();
	Then(Settle, [this, Ledge] { *Ledge = Ground(Play->Current.Site.TransformPosition(FVector(Play->SizeOfSite().Depth * 100.0 - 1200.0, Play->SizeOfSite().Width * 100.0 + 1200.0, 1500.0)), FVector(1600.0, 1000.0, 100.0)); });
	Then(Settle, [this, Ledge, IsBlocked, State] {
		Expect(Play->HudState().Placing == EPlacing::Ready && IsBlocked(), TEXT("ground over the yard: ") + State());
		Ledge->Get()->Destroy();
	});
	Then(Settle, [this, IsBlocked, State] {
		Expect(Play->HudState().Placing == EPlacing::Ready && !IsBlocked(), TEXT("yard back on the ground: ") + State());
		Play->HandleKey(EKeys::H, false);
		PutFloor(Play->Current.Site.TransformPosition(FVector(Play->SizeOfSite().Depth * 100.0 - 1200.0, Play->SizeOfSite().Width * 100.0 + 1200.0, 600.0)));
	});
	Then(Settle, [this, Middle, IsBlocked, State, Built, Choose] {
		Expect(Play->HudState().Placing == EPlacing::Ready && IsBlocked(), TEXT("floor at the back of the yard: ") + State());
		const int32 Before = Built();
		ClickBuild(TEXT("factory without its yard"));
		Expect(Built() == Before, FString::Printf(TEXT("blocked yard built %d containers"), Built() - Before));
		Choose(Middle + FVector(-4000.0, 3000.0, 0.0));
	});
	Then(Settle, [this, IsBlocked, State, Built] {
		Expect(Play->HudState().Placing == EPlacing::Ready && !IsBlocked(), TEXT("second yard: ") + State());
		const int32 Before = Built();
		const int32 Wanted = static_cast<int32>(ContainersOf(Play->ChosenPlan()).size());
		ClickBuild(TEXT("factory with a yard"));
		Expect(Wanted > 2 && Built() - Before == Wanted, FString::Printf(TEXT("yard built %d of %d containers"), Built() - Before, Wanted));
		Play->OpenMenu();
		PlayInput::Actions().PickEntrance(0);
		Play->HandleKey(EKeys::Escape, false);
	});
}

void ACheckActor::CheckPlatform()
{
	using namespace PlayCheck;
	constexpr double Tile = TileMeters * 100.0;
	constexpr double Shelf = 250.0;
	constexpr double Top = Shelf + 40.0;
	const FVector Middle = Plate + FVector(0.0, -150000.0, 0.0);
	const auto CornerOf = [Middle](int32 Site) { return Middle + FVector(-5000.0, -12000.0 + Site * 8000.0, Top); };
	const auto Choose = [this](bool bBuilding) {
		Give(FullBag);
		Play->OpenMenu();
		PlayInput::Actions().SetBuilding(bBuilding);
		PlayInput::Actions().Place();
	};
	const auto Tiles = [this] { return FIntPoint(FMath::RoundToInt32(Play->SizeOfSite().Depth / TileMeters), FMath::RoundToInt32(Play->SizeOfSite().Width / TileMeters)); };
	const auto Lay = [this](const FVector& Corner, int32 Deep, int32 Wide) {
		for (int32 X = 0; X < Deep; ++X)
		{
			for (int32 Y = 0; Y < Wide; ++Y)
			{
				PutFloor(Corner + FVector((X + 0.5) * Tile, (Y + 0.5) * Tile, 0.0));
			}
		}
	};
	const auto FloorsIn = [](const Plan& Chosen) { return static_cast<int32>(std::count_if(Chosen.Placements.begin(), Chosen.Placements.end(), [](const Placement& One) { return One.Kind == Part::Floor && One.Position.Z == 0.0; })); };
	const auto LaidUnder = [this, Tiles](const FTransform& Site) {
		const FVector Corner = Site.GetLocation() / 100.0;
		int32 Count = 0;
		for (const LocalFloor& One : LocalFloors({Corner.X, Corner.Y, Site.Rotator().Yaw}, NearbyFloors(*GetWorld(), Site.GetLocation(), 10000.0)))
		{
			Count += One.X >= 0 && One.X < Tiles().X && One.Y >= 0 && One.Y < Tiles().Y && FMath::IsNearlyEqual(One.Top, Corner.Z, 0.05) ? 1 : 0;
		}
		return Count;
	};
	const auto State = [this] { return Play->HudState().Reason.ToString() + TEXT(" / ") + Play->HudState().Snap.ToString(); };
	const auto Stands = [this, State](const FString& Name) {
		Expect(Play->HudState().Placing == EPlacing::Ready && Play->Spot.Snap == APlayActor::ESnap::Floor && FMath::IsNearlyEqual(Play->Current.Site.GetLocation().Z, Plate.Z + Top, 1.0), FString::Printf(TEXT("%s: %s, %.0f cm off the floor"), *Name, *State(), Play->Current.Site.GetLocation().Z - Plate.Z - Top));
	};

	Then(0.0, [this, Middle, CornerOf, Choose] {
		Ground(Middle - FVector(0.0, 0.0, 100.0), FVector(30000.0, 40000.0, 200.0));
		Ground(Middle + FVector(-6500.0, 0.0, Shelf / 2.0), FVector(7000.0, 40000.0, Shelf));
		Play->OpenMenu();
		PlayInput::Actions().PickProduct(static_cast<int32>(Product::IronPlate));
		Choose(false);
		AimAt(CornerOf(0) + FVector(100.0, 1600.0, Shelf - Top));
	});
	Then(Settle, [this, CornerOf, Tiles, Lay] {
		Expect(Play->Current.Problem.Contains(TEXT("높이 차")) && Play->Current.Problem.Contains(TEXT("토대를 깔고")), TEXT("machines on uneven ground: ") + Play->Current.Problem);
		Lay(CornerOf(0) - FVector(0.0, Tile, 0.0), Tiles().X + 1, Tiles().Y + 2);
		AimAt(CornerOf(0) + FVector(100.0, Tiles().Y * Tile / 2.0 + 30.0, 0.0));
	});
	Then(Settle, [this, Stands] {
		Stands(TEXT("machines on a platform"));
		Play->HandleKey(EKeys::Up, false);
	});
	Then(Settle, [this, State] {
		Expect(Play->HudState().Placing == EPlacing::Ready, TEXT("machines 1 m along the platform: ") + State());
		ClickBuild(TEXT("machines on a platform"));
	});
	Snap(TEXT("machines on a platform"), [this, CornerOf] { AimAt(CornerOf(0) + FVector(1500.0, 1600.0, 0.0), 5000.0); });
	Then(0.0, [this, CornerOf, Choose, Tiles] {
		Choose(false);
		AimAt(CornerOf(0) + FVector(100.0, Tiles().Y * Tile / 2.0 + 30.0, 0.0));
	});
	Then(Settle, [this, CornerOf, Choose, Tiles, Lay] {
		Expect(Play->Current.Problem.Contains(TEXT("겹칩니다")), TEXT("machines already on the platform: ") + Play->Current.Problem);
		Play->HandleKey(EKeys::Escape, false);
		Choose(true);
		Lay(CornerOf(1), Tiles().X, Tiles().Y);
		AimAt(CornerOf(1) + FVector(100.0, Tiles().Y * Tile / 2.0 + 30.0, 0.0));
	});
	Then(Settle, [this, Stands, State, Tiles, FloorsIn] {
		Stands(TEXT("building on a platform"));
		const int32 Whole = FloorsIn(std::get<Plan>(Play->Result));
		Expect(Whole == Tiles().X * Tiles().Y && static_cast<int32>(Play->Current.CoveredFloors.size()) == Whole && FloorsIn(Play->ChosenPlan()) == 0 && Play->Current.Pillars.IsEmpty(), FString::Printf(TEXT("platform saves %d of %d floors, %d pillars"), static_cast<int32>(Play->Current.CoveredFloors.size()), Whole, Play->Current.Pillars.Num()));
		Play->HandleKey(EKeys::Up, false);
		Expect(Play->Current.Problem.Contains(TEXT("겹칩니다")), TEXT("building 1 m off the platform: ") + Play->Current.Problem);
		Play->HandleKey(EKeys::Down, false);
		Expect(Play->HudState().Placing == EPlacing::Ready, TEXT("building back on the platform: ") + State());
	});
	Then(Settle, [this, LaidUnder, Tiles] {
		const FTransform Site = Play->Current.Site;
		ClickBuild(TEXT("building on a platform"));
		Expect(LaidUnder(Site) == Tiles().X * Tiles().Y, FString::Printf(TEXT("%d floors under the building of %d"), LaidUnder(Site), Tiles().X * Tiles().Y));
	});
	Snap(TEXT("building on a platform"), [this, CornerOf] { AimAt(CornerOf(1) + FVector(1500.0, 1600.0, 0.0), 6000.0); });
	Then(0.0, [this, CornerOf, Choose, Tiles, Lay] {
		Choose(true);
		Lay(CornerOf(2), 2, Tiles().Y);
		AimAt(CornerOf(2) + FVector(100.0, Tiles().Y * Tile / 2.0 + 30.0, 0.0));
	});
	Then(Settle, [this, Stands, Tiles, FloorsIn, LaidUnder] {
		Stands(TEXT("building over a part of a platform"));
		const int32 Wanted = (Tiles().X - 2) * Tiles().Y;
		Expect(FloorsIn(Play->ChosenPlan()) == Wanted, FString::Printf(TEXT("lays %d of %d missing floors"), FloorsIn(Play->ChosenPlan()), Wanted));
		CheckPillars(TEXT("beside a platform"));
		const FTransform Site = Play->Current.Site;
		ClickBuild(TEXT("building over a part of a platform"));
		Expect(LaidUnder(Site) == Tiles().X * Tiles().Y, FString::Printf(TEXT("%d floors under the building of %d"), LaidUnder(Site), Tiles().X * Tiles().Y));
	});
	Snap(TEXT("building over a part of a platform"), [this, CornerOf] { AimAt(CornerOf(2) + FVector(1500.0, 1600.0, 0.0), 6000.0); });
	Then(0.0, [this, CornerOf] {
		Give(FullBag);
		Play->OpenMenu();
		PlayInput::Actions().PickPage(EMenuPage::Factory);
		PlayInput::Actions().PickProduct(static_cast<int32>(Product::IronPlate));
		PlayInput::Actions().SetDeck(true);
		PlayInput::Actions().PickStoreys(3);
		PlayInput::Actions().SetRate(Play->LineRate * 12.0);
		PlayInput::Actions().Place();
		AimAt(CornerOf(3) + FVector(100.0, 3200.0, Shelf - Top));
	});
	Then(Settle, [this, State, FloorsIn, LaidUnder, Tiles] {
		const Plan Chosen = Play->ChosenPlan();
		const auto Walls = std::count_if(Chosen.Placements.begin(), Chosen.Placements.end(), [](const Placement& One) { return One.Kind == Part::Wall || One.Kind == Part::FlatRoof || One.Kind == Part::CeilingLight; });
		Expect(Play->HudState().Placing == EPlacing::Ready && Chosen.Storeys == 3 && Walls == 0 && FloorsIn(Chosen) == Tiles().X * Tiles().Y, FString::Printf(TEXT("floors only on uneven ground: %s, %d storeys, %d walls"), *State(), Chosen.Storeys, static_cast<int32>(Walls)));
		CheckPillars(TEXT("floors only"));
		const FTransform Site = Play->Current.Site;
		ClickBuild(TEXT("floors only"));
		Expect(LaidUnder(Site) == Tiles().X * Tiles().Y, FString::Printf(TEXT("%d floors on the ground storey of %d"), LaidUnder(Site), Tiles().X * Tiles().Y));
	});
	SnapFrom(TEXT("floors only front"), CornerOf(3) + FVector(-3500.0, -2500.0, 3500.0), CornerOf(3) + FVector(2400.0, 3200.0, 1200.0));
	SnapFrom(TEXT("floors only back"), CornerOf(3) + FVector(8500.0, 7500.0, 3200.0), CornerOf(3) + FVector(2400.0, 3200.0, 1200.0));
	Then(0.0, [this] {
		Play->OpenMenu();
		PlayInput::Actions().PickStoreys(1);
		PlayInput::Actions().SetBuilding(true);
		PlayInput::Actions().SetRate(Play->LineRate * 2.0);
		Play->HandleKey(EKeys::Escape, false);
	});
}

void ACheckActor::CheckClearance()
{
	using namespace PlayCheck;
	constexpr double Tile = TileMeters * 100.0;
	const FVector Middle = Plate + FVector(-50000.0, -150000.0, 0.0);
	const FVector Corner = Middle + FVector(-5000.0, 4000.0, 40.0);
	const auto At = [this](double X, double Y, double Z) { return Play->Current.Site.TransformPosition(FVector(X, Y, Z)); };
	const auto InletY = [this] {
		const Plan& Chosen = std::get<Plan>(Play->Result);
		const auto Inlet = std::find_if(Chosen.Connections.begin(), Chosen.Connections.end(), [](const Connection& One) { return One.Kind == Part::Belt && !One.From.Placement; });
		return Inlet->From.Position.Y * 100.0;
	};
	const auto Judged = [this](const FString& Name, bool bReady, const TArray<FString>& Words) {
		const FHudState Hud = Play->HudState();
		const FString Told = Hud.Reason.ToString() + TEXT(" / ") + Hud.Advice.ToString();
		const bool bTold = Algo::AllOf(Words, [&](const FString& Word) { return Told.Contains(Word); });
		Expect((Hud.Placing == EPlacing::Ready) == bReady && bTold && (!bReady || !Words.IsEmpty() || !Told.Contains(TEXT("걸린 것"))), Name + TEXT(": ") + Told);
	};
	const auto Choose = [this](int32 Storeys) {
		Give(FullBag);
		Play->OpenMenu();
		PlayInput::Actions().PickPage(EMenuPage::Factory);
		PlayInput::Actions().PickProduct(static_cast<int32>(Product::IronPlate));
		PlayInput::Actions().SetBuilding(false);
		PlayInput::Actions().PickStoreys(Storeys);
		PlayInput::Actions().Place();
	};

	Then(0.0, [this, Middle, Choose] {
		Ground(Middle - FVector(0.0, 0.0, 100.0), FVector(20000.0, 20000.0, 200.0));
		Choose(1);
		AimAt(Middle + FVector(-5000.0, -6000.0, 0.0));
	});
	Then(Settle, [this, Judged, At] {
		Judged(TEXT("open ground"), true, {});
		Play->HandleKey(EKeys::H, false);
		const double High = OccupiedHeightMeters(std::get<Plan>(Play->Result)) * 100.0;
		PutBelt(At(-600.0, 800.0, High + 300.0), At(1800.0, 800.0, High + 300.0));
		PutFloor(At(400.0, 1200.0, High + 600.0));
	});
	Then(Settle, [this, Judged, At, InletY] {
		Judged(TEXT("belt and floor over the machines"), true, {});
		const UFGPowerConnectionComponent* Port = PutPole(At(-1500.0, InletY(), 0.0), 0.0, 0);
		UBoxComponent* Zone = NewObject<UBoxComponent>(Port->GetOwner());
		Zone->SetBoxExtent(FVector(300.0));
		Zone->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Zone->SetCollisionObjectType(ECC_WorldDynamic);
		Zone->SetCollisionResponseToAllChannels(ECR_Overlap);
		Zone->RegisterComponent();
		Zone->SetWorldLocation(At(600.0, 600.0, 400.0));
	});
	Then(Settle, [this, Judged, At, InletY] {
		Judged(TEXT("zone without a body"), true, {});
		PutPole(At(-100.0, InletY(), 0.0), 0.0, 0);
	});
	Then(Settle, [this, Judged, At, InletY] {
		Judged(TEXT("pole at the inlet"), true, {TEXT("앞쪽"), Play->Game.PartOf(Part::PowerPole).Name.ToString()});
		const double Back = Play->SizeOfSite().Depth * 100.0;
		PutBelt(At(Back + 120.0, -200.0, 100.0), At(Back + 120.0, Play->SizeOfSite().Width * 100.0 + 200.0, 100.0));
	});
	Then(Settle, [this, Judged, At] {
		Judged(TEXT("belt across the outlet"), true, {TEXT("앞쪽"), TEXT("뒤쪽"), Play->Game.BeltOf(0).Name.ToString()});
		PutBelt(At(500.0, -300.0, 200.0), At(500.0, Play->SizeOfSite().Width * 100.0 + 300.0, 200.0));
	});
	Then(Settle, [this, Judged] {
		Judged(TEXT("belt through the machines"), false, {TEXT("겹칩니다"), Play->Game.BeltOf(0).Name.ToString(), TEXT("본체")});
		Expect(Play->Current.Blocker.IsSet() && Play->Current.Blocker->Bounds.IsValid, TEXT("the belt in the way is marked"));
	});
	SnapFrom(TEXT("belt through the machines"), Middle + FVector(-7500.0, -9000.0, 1800.0), Middle + FVector(-4000.0, -5500.0, 200.0));
	Then(0.0, [this, Corner, Choose, Tile] {
		Play->HandleKey(EKeys::Escape, false);
		Choose(2);
		const FMenuState Menu = Play->MenuState();
		Expect(!Menu.bWithBuilding && !Menu.bDeck && Menu.Storeys == 2 && Menu.HeightMeters > Menu.StoreyMeters, FString::Printf(TEXT("machines only on %d storeys, %.0f m high"), Menu.Storeys, Menu.HeightMeters));
		for (int32 X = 0; X < Play->SizeOfSite().Depth / TileMeters + 1; ++X)
		{
			for (int32 Y = 0; Y < Play->SizeOfSite().Width / TileMeters + 2; ++Y)
			{
				PutFloor(Corner + FVector((X + 0.5) * Tile, (Y - 0.5) * Tile, 0.0));
			}
		}
		AimAt(Corner + FVector(100.0, Play->SizeOfSite().Width * 50.0 + 30.0, 0.0));
	});
	Then(Settle, [this] { Play->HandleKey(EKeys::Up, false); });
	Then(Settle, [this, Judged, Corner] {
		Judged(TEXT("two storeys 1 m along the platform"), true, {});
		const Plan Chosen = Play->ChosenPlan();
		const auto Floors = [&](bool bGround) { return std::count_if(Chosen.Placements.begin(), Chosen.Placements.end(), [&](const Placement& One) { return One.Kind == Part::Floor && (One.Position.Z == 0.0) == bGround; }); };
		Expect(Floors(true) == 0 && Floors(false) > 0 && FMath::IsNearlyEqual(Play->Current.Site.GetLocation().Z, Corner.Z, 1.0), FString::Printf(TEXT("lays %d floors on the ground and %d above"), static_cast<int32>(Floors(true)), static_cast<int32>(Floors(false))));
		ClickBuild(TEXT("machines only on two storeys"));
	});
	SnapFrom(TEXT("machines only on two storeys"), Corner + FVector(-3500.0, -2500.0, 2500.0), Corner + FVector(1600.0, 1600.0, 600.0));
	Then(0.0, [this] {
		Play->OpenMenu();
		PlayInput::Actions().PickStoreys(1);
		PlayInput::Actions().SetBuilding(true);
		PlayInput::Actions().SetRate(Play->LineRate * 2.0);
		Play->HandleKey(EKeys::Escape, false);
	});
}

void ACheckActor::CheckHeights()
{
	using namespace PlayCheck;
	const auto Look = [this](const FVector& Target) {
		return [this, Target] {
			if (Play->Mode != APlayActor::EMode::Preview)
			{
				Play->OpenMenu();
				PlayInput::Actions().Place();
			}
			AimAt(Target);
		};
	};
	constexpr double Side = 8000.0;
	const auto Shelf = [this](const FVector& Middle, double Height) { Ground(Middle + FVector(0.0, 0.0, Height / 2.0), FVector(Side, Side, Height)); };
	const FVector Low = Plate + FVector(-50000.0, 0.0, 0.0);
	const FVector High = Plate + FVector(-50000.0, 12000.0, 0.0);
	const FVector Slope = Plate + FVector(-50000.0, -14000.0, 0.0);
	const double LowTop = 1500.0;
	const double HighTop = 2500.0;
	Then(0.0, [this, Shelf, Low, High, Slope] {
		Give(FullBag);
		Ground(Plate + FVector(-50000.0, 0.0, -100.0), FVector(20000.0, PlateSize, 200.0));
		Shelf(Low, 1500.0);
		Shelf(High, 2500.0);
		Ground(Slope + FVector(0.0, 0.0, 1200.0), FVector(9000.0, 9000.0, 200.0), FRotator(12.0, 0.0, 0.0));
	});
	Then(0.5, Look(Low + FVector(Side / 2.0 - 800.0, 0.0, LowTop)));
	Then(Settle, [this] {
		Expect(Play->Current.Problem.IsEmpty() && Play->Current.Pillars.Num() > 0, FString::Printf(TEXT("15 m drop stands on %d pillars %s"), Play->Current.Pillars.Num(), *Play->Current.Problem));
		CheckPillars(TEXT("15 m drop"));
		PutFloor(Play->Current.Site.TransformPosition(FVector(Play->SizeOfSite().Depth * 100.0 - 600.0, 1200.0, -900.0)));
	});
	Then(Settle, [this] { Expect(Play->Current.Problem.Contains(TEXT("겹칩니다")), TEXT("building under the floor: ") + Play->Current.Problem); });
	Then(0.0, Look(High + FVector(Side / 2.0 - 800.0, 0.0, HighTop)));
	Then(Settle, [this] { Expect(Play->Current.Problem.Contains(TEXT("25.0m")) && Play->Current.Problem.Contains(TEXT("20m 까지")), TEXT("25 m drop: ") + Play->Current.Problem); });
	Then(0.0, Look(Low + FVector(-Side / 2.0 + 20.0, 0.0, LowTop)));
	Then(Settle, [this] { Expect(Play->Current.Problem.IsEmpty() && Play->HudState().Advice.ToString().Contains(TEXT("낮습니다")), TEXT("door over the edge: ") + Play->Current.Problem + Play->HudState().Advice.ToString()); });
	Then(0.0, Look(Slope + FVector(-1000.0, 0.0, 1200.0)));
	Then(Settle, [this] {
		CheckPillars(TEXT("slope"));
		ClickBuild(TEXT("slope"));
	});
	Then(0.0, Look(Plate + FVector(12000.0, -12000.0, 0.0)));
	Then(Settle, [this] {
		Play->HandleKey(EKeys::H, false);
		PutFloor(Play->Current.Site.TransformPosition(FVector(-400.0, CanopyY(static_cast<std::size_t>(Play->SizeOfSite().Width / TileMeters)) * 100.0, 800.0)));
	});
	Then(Settle, [this] {
		const FHudState Hud = Play->HudState();
		Expect(Hud.Placing == EPlacing::Ready && Hud.Advice.ToString().Contains(TEXT("자리가 막혀")) && Hud.Advice.ToString().Contains(TEXT("입구 지붕")), TEXT("building over the door: ") + Hud.Reason.ToString() + Hud.Advice.ToString());
		Play->HandleKey(EKeys::Escape, false);
		Play->OpenMenu();
		PlayInput::Actions().SetBuilding(false);
		PlayInput::Actions().Place();
		AimAt(Plate + FVector(12000.0, 5000.0, 0.0));
	});
	Then(Settle, [this] {
		Expect(Play->HudState().Placing == EPlacing::Ready, TEXT("machines only: ") + Play->HudState().Reason.ToString());
		Play->HandleKey(EKeys::H, false);
		PutFloor(Play->Current.Site.TransformPosition(FVector(800.0, 800.0, 600.0)));
	});
	Then(Settle, [this] {
		Expect(Play->Current.Problem.Contains(TEXT("겹칩니다")), TEXT("floor 6 m over the machines: ") + Play->Current.Problem);
		Play->HandleKey(EKeys::Escape, false);
		Play->OpenMenu();
		PlayInput::Actions().SetBuilding(true);
		PlayInput::Actions().PickProduct(static_cast<int32>(Product::CoalPower));
		PlayInput::Actions().SetRate(150.0);
		Give(5);
		Play->RefreshMenu();
		const FMenuState Menu = Play->MenuState();
		int32 Short = 0;
		for (const FMaterialRow& Row : Menu.Materials)
		{
			Short += Row.Owned < Row.Needed ? 1 : 0;
		}
		Expect(Menu.bPower && Menu.Blocked.IsEmpty() && Menu.Generators == 2 && Short > 0, FString::Printf(TEXT("power 150 MW: %d generators, %.0f MW, %d materials short %s"), Menu.Generators, Menu.MaxPerMinute, Short, *Menu.Blocked.ToString()));
		PlayInput::Actions().Place();
		AimAt(Plate + FVector(2000.0, -15000.0, 0.0));
	});
	Then(Settle, [this] {
		Expect(Play->HudState().Placing == EPlacing::Short && Play->HudState().Title.ToString().Contains(TEXT("MW")), TEXT("power without materials: ") + Play->HudState().Reason.ToString());
		Give(FullBag);
	});
	Then(Settle, [this] {
		ClickBuild(TEXT("power"));
		Expect(AFGRecipeManager::Get(GetWorld())->GetAllAvailableRecipes().Num() == KnownRecipes, TEXT("building unlocks nothing"));
		CheckBelts();
	});
	Then(Settle, [this] {
		ClickBuild(TEXT("faster belts"));
		const FString Name = Play->Game.BeltOf(1).Name.ToString();
		Expect(PlayCheck::LastNotice(*Play).Contains(Name), TEXT("notice names the belt: ") + PlayCheck::LastNotice(*Play));
		CheckRecipes();
	});
	Then(Settle, [this] {
		ClickBuild(TEXT("alternate recipe"));
		const FString Second = Play->Game.SecondRawNameOf(Play->Request).ToString();
		Expect(!Second.IsEmpty() && PlayCheck::LastNotice(*Play).Contains(Second), TEXT("notice names both ores: ") + PlayCheck::LastNotice(*Play));
		CheckBoosts();
	});
	Then(Settle, [this] {
		const int32 Shards = Play->ChosenPlan().Shards;
		ClickBuild(TEXT("boosted"));
		Expect(Shards == 2, FString::Printf(TEXT("boosted plan holds %d somersloops"), Shards));
		Play->OpenMenu();
		PlayInput::Actions().Place();
		AimAt(BoostPlate);
	});
	BreakBuild(TEXT("boosted factory"), false, EBreak::InShards);
	Then(0.0, [this] { GiveShards(1); });
	Then(0.0, [this] {
		Play->OpenMenu();
		PlayInput::Actions().Place();
		AimAt(BoostPlate);
	});
	Then(Settle, [this] {
		ClickBuild(TEXT("short of somersloops"));
		Expect(PlayCheck::LastNotice(*Play).Contains(Play->BoostItemName()), TEXT("notice says why it is not boosted: ") + PlayCheck::LastNotice(*Play));
		Expect(Play->GetCharacter()->GetInventory()->GetNumItems(Play->Game.Items[static_cast<int32>(Play->Game.Catalog.BoostItem)]) == 1, TEXT("the only somersloop stays in the bag"));
		Play->OpenMenu();
		PlayInput::Actions().PickProduct(static_cast<int32>(Product::AdaptiveControlUnit));
		PlayInput::Actions().PickStoreys(2);
		PlayInput::Actions().SetRate(Play->LineRate * 2.0);
		Give(FullBag);
		PlayInput::Actions().Place();
		AimAt(BoostPlate + FVector(0.0, 12000.0, 0.0));
	});
	Then(Settle, [this] {
		const FString Order = PlayCheck::OrderOf(PlayCheck::RawsFromGame(*Play), 2);
		const Plan Chosen = Play->ChosenPlan();
		const int32 Lights = static_cast<int32>(std::count_if(Chosen.Placements.begin(), Chosen.Placements.end(), [](const Placement& One) { return One.Kind == Part::CeilingLight; }));
		const FString Power = FString::Printf(TEXT("전력(%s MW)"), *FString::SanitizeFloat(110.0 + Lights * Play->Game.Catalog.LightMegawatts, 0));
		ClickBuild(TEXT("four raws"));
		const FString Told = PlayCheck::LastNotice(*Play);
		Expect(Told.Contains(TEXT("재료 넷의 벨트 2개씩")) && Lights > 0 && Told.Contains(Power) && Told.Contains(Order), TEXT("notice names four raws in order: ") + Told);
		Play->OpenMenu();
		CheckMixedRaws();
		Give(FullBag);
		PlayInput::Actions().Place();
		AimAt(BoostPlate - FVector(0.0, 12000.0, 0.0));
	});
	Then(Settle, [this] {
		const FString Order = PlayCheck::OrderOf(PlayCheck::InletsFromGame(*Play), 2);
		ClickBuild(TEXT("lanes with their own ores"));
		const FString Told = PlayCheck::LastNotice(*Play);
		Expect(Told.Contains(TEXT("재료 둘의 벨트 4개씩과")) && Told.Contains(Order), TEXT("notice names the raw of every inlet: ") + Told);
		Play->OpenMenu();
		CheckPipedRaws();
		Give(FullBag);
		Ground(PipedPlate - FVector(0.0, 0.0, 100.0), FVector(20000.0, 20000.0, 200.0));
		PlayInput::Actions().Place();
		AimAt(PipedPlate);
	});
	Then(Settle, [this] {
		const FString Order = PlayCheck::PipedFromGame(*Play).Order;
		const FString Power = FString::Printf(TEXT("전력(%s MW)"), *FString::SanitizeFloat(FMath::RoundToDouble(Play->ChosenPlan().MaxMegawatts * 10.0) / 10.0, 0));
		ClickBuild(TEXT("piped"));
		const FString Told = PlayCheck::LastNotice(*Play);
		Expect(Told.Contains(TEXT("재료 둘의 벨트 2개, 파이프 2개와")) && Told.Contains(Power) && Told.Contains(Order), TEXT("notice names belts and pipes: ") + Told);
		AFGRecipeManager::Get(GetWorld())->AddAvailableRecipe(Play->Game.Recipes[static_cast<std::size_t>(RecipeKind::CrudePlastic)]);
		Play->OpenMenu();
		const FMenuActions& Do = PlayInput::Actions();
		Do.PickProduct(static_cast<int32>(Product::Plastic));
		Do.PickRecipe(static_cast<int32>(RecipeKind::CrudePlastic));
		Do.SetRate(Play->LineRate * 2.0);
		const FMenuState Now = Play->MenuState();
		const PlayCheck::FPipedRaws Wanted = PlayCheck::PipedFromGame(*Play);
		Expect(Now.Blocked.IsEmpty() && Now.RawKinds == 1 && Now.FluidKinds == 1 && Now.Belts.Ore == 0 && Now.Belts.Water == 2 && Now.Belts.FluidOut == 2 && FMath::IsNearlyEqual(Now.FluidsPerMinute, Wanted.Fluids, 0.01), FString::Printf(TEXT("crude plastic takes %.1f m3 by %d pipes only %s"), Now.FluidsPerMinute, Now.Belts.Water, *Now.Blocked.ToString()));
		Give(FullBag);
		Do.Place();
		AimAt(PipedPlate + FVector(0.0, 7000.0, 0.0));
	});
	Then(Settle, [this] {
		const PlayCheck::FPipedRaws Wanted = PlayCheck::PipedFromGame(*Play);
		ClickBuild(TEXT("crude"));
		const FString Told = PlayCheck::LastNotice(*Play);
		Expect(!Told.Contains(TEXT("의 벨트")) && Told.Contains(TEXT("파이프 2개와 전력")) && Told.Contains(Wanted.Order) && Told.Contains(TEXT("뒤쪽 파이프 2개로 ") + Wanted.FluidOut), TEXT("notice names the fluid that comes out: ") + Told);
		Play->OpenMenu();
		CheckPlanning();
	});
	Then(Settle, [this] {
		ClickBuild(TEXT("planned"));
		CheckPlanned();
		CheckPlatform();
		CheckClearance();
	});
}

// 마지막 품목이 고른 채로 남는다.
void ACheckActor::CheckPipedRaws()
{
	const FMenuActions& Do = PlayInput::Actions();
	// 유체 제품은 파이프로 나오고 함께 나오는 고체가 벨트로 나온다.
	Do.PickProduct(static_cast<int32>(Product::LiquidFuel));
	Do.SetRate(Play->LineRate * 2.0);
	const FMenuState Fuel = Play->MenuState();
	Expect(Fuel.Blocked.IsEmpty() && Fuel.Belts.FluidOut == 2 && Fuel.Belts.Product == 2 && Fuel.Refineries == 2 && Fuel.Notes.ContainsByPredicate([](const FText& Note) { return Note.ToString().Contains(TEXT("뒤쪽 벨트 2개로 ")) && Note.ToString().Contains(TEXT("개)도 나옵니다")); }), FString::Printf(TEXT("fuel leaves by %d pipes and its solid by %d belts %s"), Fuel.Belts.FluidOut, Fuel.Belts.Product, *Fuel.Blocked.ToString()));
	Do.PickProduct(static_cast<int32>(Product::PhotonicMatter));
	Do.SetRate(Play->LineRate);
	const FMenuState Light = Play->MenuState();
	Expect(Light.Blocked.IsEmpty() && Light.RawKinds == 0 && Light.Raw.IsEmpty() && Light.Converters == 1 && Light.Belts.FluidOut == 1, FString::Printf(TEXT("photonic matter needs %d raws %s"), Light.RawKinds, *Light.Blocked.ToString()));
	struct FPiped
	{
		Product Item;
		int32 Kinds;
		int32 Fluids;
		int32 Lines;
	};
	const FPiped Items[] = {{Product::CoolingSystem, 4, 2, 1}, {Product::Battery, 3, 2, 1}, {Product::Rubber, 2, 1, 2}};
	for (const FPiped& One : Items)
	{
		Do.PickProduct(static_cast<int32>(One.Item));
		Do.SetRate(Play->LineRate * One.Lines);
		const FMenuState Now = Play->MenuState();
		const PlayCheck::FPipedRaws Wanted = PlayCheck::PipedFromGame(*Play);
		const bool bNoted = Now.Notes.ContainsByPredicate([&](const FText& Note) { return Note.ToString().Contains(Wanted.Order); }) && Now.Notes.ContainsByPredicate([&](const FText& Note) { return Note.ToString().Contains(TEXT("빼내지 않으면")) && Note.ToString().Contains(Wanted.FluidOut); }) == !Wanted.FluidOut.IsEmpty();
		const bool bCounts = Now.RawKinds == One.Kinds && Now.FluidKinds == One.Fluids && Now.Belts.Ore == One.Lines && Now.Belts.Water == One.Fluids * One.Lines && Now.Blenders + Now.Refineries == One.Lines;
		Expect(Now.Blocked.IsEmpty() && bCounts && FMath::IsNearlyEqual(Now.RawsPerMinute, Wanted.Solids, 0.01) && FMath::IsNearlyEqual(Now.FluidsPerMinute, Wanted.Fluids, 0.01) && bNoted,
			FString::Printf(TEXT("%s takes %d raws, %d of them piped, %.1f and %.1f m3 a minute: %s %s"), *Play->Game.NameOf(One.Item).ToString(), Now.RawKinds, Now.FluidKinds, Now.RawsPerMinute, Now.FluidsPerMinute, *Wanted.Order, *Now.Blocked.ToString()));
	}
}

// 해제한 대체 레시피만 고를 수 있고, 고르면 원료와 생산량이 따라간다.
void ACheckActor::CheckRecipes()
{
	using namespace PlayCheck;
	AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
	const FMenuActions& Do = PlayInput::Actions();
	Play->OpenMenu();
	CheckSupplies();
	CheckManyRaws();
	CheckParts();
	CheckFeeders();
	Do.PickProduct(static_cast<int32>(Product::IronPlate));
	Do.PickStoreys(1);
	Do.SetRate(Play->LineRate * 2.0);
	const FMenuState Base = Play->MenuState();
	Expect(Base.Recipes.IsEmpty() && Base.LockedRecipes > 0, FString::Printf(TEXT("no recipe to choose, %d locked"), Base.LockedRecipes));
	Do.PickRecipe(static_cast<int32>(RecipeKind::IronAlloyIngot));
	Expect(Play->Request.Recipes.empty() && Play->LineRate == Base.PerLine, TEXT("a locked recipe is not taken"));

	Manager->AddAvailableRecipe(Play->Game.Recipes[static_cast<std::size_t>(RecipeKind::IronAlloyIngot)]);
	Play->RefreshMenu();
	const FMenuState Open = Play->MenuState();
	Expect(Open.Recipes.Num() == 1 && Open.Recipes[0].Cards.Num() == 2 && Open.Recipes[0].Chosen == static_cast<int32>(RecipeKind::IronIngot) && Open.LockedRecipes == Base.LockedRecipes - 1 && Open.SecondRaw.IsEmpty(), FString::Printf(TEXT("one step has a choice, rows %d locked %d"), Open.Recipes.Num(), Open.LockedRecipes));
	for (const FRecipeRow& Row : Open.Recipes)
	{
		for (const FRecipeCard& Card : Row.Cards)
		{
			Report(FString::Printf(TEXT("  %s: %s | %s | %s"), *Row.Name.ToString(), *Card.Name.ToString(), *Card.Rate.ToString(), *Card.Raw.ToString()));
		}
	}

	Do.PickRecipe(static_cast<int32>(RecipeKind::IronAlloyIngot));
	const FMenuState Alloy = Play->MenuState();
	Expect(Alloy.Blocked.IsEmpty() && !Alloy.SecondRaw.IsEmpty() && Alloy.SecondOrePerMinute > 0.0 && Alloy.Lines == Base.Lines && Alloy.Foundries == Base.Smelters && Alloy.Smelters == 0, FString::Printf(TEXT("alloy ingots take %s and %s, lines %d -> %d, foundries %d"), *Alloy.Raw.ToString(), *Alloy.SecondRaw.ToString(), Base.Lines, Alloy.Lines, Alloy.Foundries));
	Do.PickRecipe(static_cast<int32>(RecipeKind::IronIngot));
	const FMenuState Back = Play->MenuState();
	Expect(Back.SecondRaw.IsEmpty() && Back.Lines == Base.Lines && Back.PerMinute == Base.PerMinute, TEXT("the basic recipe comes back"));

	Do.PickRecipe(static_cast<int32>(RecipeKind::IronAlloyIngot));
	Do.Place();
	AimAt(Plate + FVector(13000.0, 14000.0, 0.0));
}

// 게임에서 읽은 채굴 속도와 배율, 원료의 종류가 맞고, 해제한 채굴기로 광맥의 수가 나온다.
void ACheckActor::CheckSupplies()
{
	const FMenuActions& Do = PlayInput::Actions();
	const FGameParts& Parts = Play->Game;
	const std::vector<MinerGrade>& Miners = Parts.Catalog.Miners;
	Expect(Miners.size() == 3 && Miners[0].PerMinute == 60.0 && Miners[1].PerMinute == 120.0 && Miners[2].PerMinute == 240.0, FString::Printf(TEXT("%d miners"), static_cast<int32>(Miners.size())));
	Expect(Parts.Purities.Num() == 3 && Parts.Purities[0].Speed == 0.5 && Parts.Purities[1].Speed == 1.0 && Parts.Purities[2].Speed == 2.0 && Parts.Purities[0].Name.ToString() == TEXT("순도 낮음") && Parts.Purities[2].Name.ToString() == TEXT("순도 높음"), FString::Printf(TEXT("%d purities"), Parts.Purities.Num()));
	const auto Pick = [&](Product Item) {
		Do.PickProduct(static_cast<int32>(Item));
		Do.PickStoreys(1);
		Do.SetRate(Play->LineRate * 2.0);
		return Play->MenuState();
	};
	AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
	TArray<TSubclassOf<UFGRecipe>> MinerRecipes;
	for (const FPart& Miner : Parts.Miners)
	{
		MinerRecipes.Add(Miner.Recipe);
	}
	Manager->RemoveAvailableRecipes(MinerRecipes);
	Play->RefreshMenu();
	const FMenuState Early = Pick(Product::IronPlate);
	Expect(Early.Blocked.IsEmpty() && Early.Supplies.IsEmpty() && !Early.SupplyNote.IsEmpty(), TEXT("without miners: ") + Early.SupplyNote.ToString());

	Manager->AddAvailableRecipes(MinerRecipes);
	Play->RefreshMenu();
	// 광석이 아닌 원료와 물은 빠진다.
	const TPair<Product, int32> Mined[] = {{Product::IronPlate, 1}, {Product::Concrete, 1}, {Product::SteelBeam, 2}, {Product::CircuitBoard, 0}, {Product::SmartPlating, 0}, {Product::CoalPower, 1}};
	for (const TPair<Product, int32>& One : Mined)
	{
		const FMenuState Now = Pick(One.Key);
		FString Text;
		bool bFilled = Now.SupplyNote.IsEmpty() && Now.SupplyPurities.Num() == 3;
		for (const FSupplyRow& Row : Now.Supplies)
		{
			bFilled &= Row.Cells.Num() == 3;
			Text += TEXT(" | ") + Row.Raw.ToString();
			for (const FSupplyCell& Cell : Row.Cells)
			{
				Text += FString::Printf(TEXT(", %s %s"), *Cell.Nodes.ToString(), *Cell.Belt.ToString());
			}
		}
		Expect(Now.Blocked.IsEmpty() && bFilled && Now.Supplies.Num() == One.Value, FString::Printf(TEXT("%s takes %.1f and %.1f%s %s"), *Parts.NameOf(One.Key).ToString(), Now.OrePerMinute, Now.SecondOrePerMinute, *Text, *Now.Blocked.ToString()));
	}
}

// 재료가 셋이나 넷인 품목은 재료의 이름과 양이 이을 순서대로 안내에 나온다.
void ACheckActor::CheckManyRaws()
{
	const FMenuActions& Do = PlayInput::Actions();
	const TPair<Product, int32> Many[] = {{Product::HeavyFrame, 4}, {Product::Computer, 3}, {Product::ModularEngine, 3}, {Product::AdaptiveControlUnit, 4}};
	for (const TPair<Product, int32>& One : Many)
	{
		Do.PickProduct(static_cast<int32>(One.Key));
		Do.PickStoreys(2);
		Do.SetRate(Play->LineRate * 2.0);
		const FMenuState Now = Play->MenuState();
		const TArray<TPair<FString, double>> Wanted = PlayCheck::RawsFromGame(*Play);
		double Total = 0.0;
		for (const TPair<FString, double>& Raw : Wanted)
		{
			Total += Raw.Value;
		}
		const FString Order = PlayCheck::OrderOf(Wanted, 2);
		const bool bNoted = Now.Notes.ContainsByPredicate([&](const FText& Note) { return Note.ToString().Contains(Order); });
		Expect(Now.Blocked.IsEmpty() && Now.RawKinds == One.Value && Wanted.Num() == One.Value && Now.Manufacturers == 2 && Now.Assemblers == 0 && Now.Belts.Ore == 2 && FMath::IsNearlyEqual(Now.RawsPerMinute, Total, 0.01) && bNoted,
			FString::Printf(TEXT("%s takes %d raws, %.1f a minute, %d manufacturers: %s %s"), *Play->Game.NameOf(One.Key).ToString(), Now.RawKinds, Now.RawsPerMinute, Now.Manufacturers, *Order, *Now.Blocked.ToString()));
	}
}

// 레인마다 원료가 다르면 입구마다 재료를 안내하고, 양과 광맥은 같은 재료를 합친다.
void ACheckActor::CheckMixedRaws()
{
	const FMenuActions& Do = PlayInput::Actions();
	AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
	struct FMix
	{
		Product Item;
		TArray<RecipeKind> Recipes;
		int32 Kinds;
		// 한 층에 재료마다 드는 벨트. 재료마다 다르면 0 이고 뒤의 것이 합이다.
		int32 Each;
		int32 All;
		int32 Supplies;
	};
	// 마지막 것이 고른 채로 남는다.
	const FMix Mixes[] = {
		{Product::Rotor, {RecipeKind::AluminumRod, RecipeKind::CastScrew}, 2, 1, 0, 1},
		{Product::ReinforcedPlate, {RecipeKind::IronIngot, RecipeKind::SteelScrew}, 2, 0, 3, 2},
		{Product::ReinforcedPlate, {RecipeKind::Screw, RecipeKind::IronRod, RecipeKind::IronAlloyIngot}, 2, 2, 0, 2},
	};
	for (const FMix& Mix : Mixes)
	{
		Do.PickProduct(static_cast<int32>(Mix.Item));
		for (const RecipeKind Recipe : Mix.Recipes)
		{
			Manager->AddAvailableRecipe(Play->Game.Recipes[static_cast<std::size_t>(Recipe)]);
			Play->RefreshMenu();
			Do.PickRecipe(static_cast<int32>(Recipe));
		}
		Do.PickStoreys(2);
		Do.SetRate(Play->LineRate * 2.0);
		const FMenuState Now = Play->MenuState();
		const TArray<TPair<FString, double>> Inlets = PlayCheck::InletsFromGame(*Play);
		double Total = 0.0;
		TArray<FString> Names;
		for (const TPair<FString, double>& Inlet : Inlets)
		{
			Total += Inlet.Value;
			Names.Add(Inlet.Key + TEXT(" 2개"));
		}
		const FString Order = Inlets.Num() > 2 ? PlayCheck::OrderOf(Inlets, 2) : FString::Join(Names, TEXT(", "));
		const bool bNoted = Now.Notes.ContainsByPredicate([&](const FText& Note) { return Note.ToString().Contains(Order); });
		const bool bBelts = Now.UnevenBelts == Mix.All * 2 && (Mix.Each == 0 || Now.Belts.Ore == Mix.Each * 2);
		Expect(Now.Blocked.IsEmpty() && Now.RawKinds == Mix.Kinds && bBelts && Now.Supplies.Num() == Mix.Supplies && FMath::IsNearlyEqual(Now.RawsPerMinute, Total, 0.01) && bNoted,
			FString::Printf(TEXT("%s on %d lanes takes %d raws, %.2f a minute of %.2f, belts %d or %d, %d ores to mine: %s %s"), *Play->Game.NameOf(Mix.Item).ToString(), Now.Smelters + Now.Foundries, Now.RawKinds, Now.RawsPerMinute, Total, Now.Belts.Ore, Now.UnevenBelts, Now.Supplies.Num(), *Order, *Now.Blocked.ToString()));
	}
}

// 게임의 건설 총이 토대를 전체 격자에 맞추는 자리와 견준다.
void ACheckActor::CheckWorldGrid(const FVector& Aim)
{
	APawn* Pawn = Play->GetCharacter();
	const auto PlaceAt = [&](const FVector& At, bool bGrid) {
		FHitResult Hit;
		GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0.0, 0.0, 500.0), At - FVector(0.0, 0.0, 500.0), ECC_WorldStatic, FCollisionQueryParams(NAME_None, false, Pawn));
		AFGHologram* Hologram = AFGHologram::SpawnHologramFromRecipe(Play->Game.PartOf(Part::Floor).Recipe, Pawn, At, Pawn);
		Hologram->SetSnapToGuideLines(bGrid);
		Hologram->SetHologramLocationAndRotation(Hit);
		const FVector Where = Hologram->GetActorLocation();
		Hologram->Destroy();
		return Where;
	};
	const auto Whole = [](double Value) { return FMath::IsNearlyEqual(Value, FMath::RoundToDouble(Value), 0.001); };
	const FVector Free = PlaceAt(Aim, false);
	const FVector Snapped = PlaceAt(Aim, true);
	const FVector Other = PlaceAt(Aim + FVector(2730.0, 3190.0, 0.0), true);
	const FVector Step = (Other - Snapped) / 800.0;
	Report(FString::Printf(TEXT("  the game puts a foundation at %s, on the grid at %s and %s"), *Free.ToCompactString(), *Snapped.ToCompactString(), *Other.ToCompactString()));
	Expect(!Free.Equals(Snapped, 1.0) && Whole(Step.X) && Whole(Step.Y), TEXT("the game snaps foundations to one grid"));
	const Plan Chosen = Play->ChosenPlan();
	const auto Floor = std::find_if(Chosen.Placements.begin(), Chosen.Placements.end(), [](const Placement& One) { return One.Kind == Part::Floor; });
	const FVector Ours = Play->Current.Site.TransformPosition(FVector(Floor->Position.X, Floor->Position.Y, 0.0) * 100.0);
	const FVector Apart = (Ours - Snapped) / 800.0;
	Expect(Whole(Apart.X) && Whole(Apart.Y), FString::Printf(TEXT("our grid is the game's: %.3f %.3f tiles apart"), Apart.X, Apart.Y));
}

// 재료를 누르면 필요한 양을 만드는 그 재료의 공장이 골라지고, 한 단계씩 돌아온다.
void ACheckActor::CheckFeeders()
{
	const FMenuActions& Do = PlayInput::Actions();
	Do.PickProduct(static_cast<int32>(Product::IronPlate));
	Expect(Play->MenuState().Feeders.IsEmpty() && Play->MenuState().FeederOf.IsEmpty(), TEXT("ore has no feeder factory"));
	Do.PickProduct(static_cast<int32>(Product::ModularEngine));
	Do.PickStoreys(1);
	Do.SetRate(Play->LineRate * 2.0);
	const FMenuState Top = Play->MenuState();
	TArray<Product> Seen{Product::ModularEngine};
	FMenuState Now = Top;
	while (Seen.Num() < 4 && !Now.Feeders.IsEmpty())
	{
		// 첫 재료는 모터다.
		const FFeederRow Row = Now.Feeders[0];
		Do.PickFeeder(Row.Product);
		const FMenuState Next = Play->MenuState();
		const bool bEnough = Row.Factories == 1 ? Next.MaxPerMinute >= Row.PerMinute - 0.01 : Next.MaxPerMinute * Row.Factories >= Row.PerMinute - 0.01;
		Expect(Row.Factories > 0 && Next.Blocked.IsEmpty() && Next.Product == Row.Product && bEnough && Next.FeederOf.EqualTo(Play->Game.NameOf(Seen.Last())),
			FString::Printf(TEXT("%s for %s: %d factories of %.2f make %.2f %s"), *Row.Name.ToString(), *Next.FeederOf.ToString(), Row.Factories, Next.MaxPerMinute, Row.PerMinute, *Next.Blocked.ToString()));
		Seen.Add(static_cast<Product>(Row.Product));
		Now = Next;
	}
	Expect(Top.Feeders.Num() == 3 && Seen.Num() > 2, FString::Printf(TEXT("%d feeders, %d factories deep"), Top.Feeders.Num(), Seen.Num()));
	while (Seen.Num() > 1)
	{
		Seen.Pop();
		Do.LeaveFeeder();
		Expect(Play->Request.Item == Seen.Last(), TEXT("back to ") + Play->Game.NameOf(Seen.Last()).ToString());
	}
	const FMenuState Back = Play->MenuState();
	Expect(Back.FeederOf.IsEmpty() && Back.Lines == Top.Lines && Back.PerMinute == Top.PerMinute, TEXT("the first factory is as it was"));
	Do.PickFeeder(Top.Feeders[0].Product);
	Do.PickProduct(static_cast<int32>(Product::IronRod));
	Expect(Play->MenuState().FeederOf.IsEmpty(), TEXT("picking a product by hand ends the chain"));
}

// 담은 목표에서 원료까지의 공장이 나오고, 고른 것과 양을 바꾸면 바로 따라간다.
void ACheckActor::CheckPlanning()
{
	const FMenuActions& Do = PlayInput::Actions();
	APlayActor::SupplyWanted = SupplyRequest();
	const auto RowOf = [](const FMenuState& State, Product Item) { return State.Plan.Rows.FindByPredicate([&](const FPlanRow& Row) { return Row.Product == static_cast<int32>(Item); }); };
	Do.PickPage(EMenuPage::Plan);
	const FMenuState Empty = Play->MenuState();
	Expect(Empty.Plan.Goals.IsEmpty() && Empty.Plan.Rows.IsEmpty() && !Empty.Plan.Blocked.IsEmpty(), TEXT("nothing planned yet: ") + Empty.Plan.Blocked.ToString());

	Do.PickPage(EMenuPage::Factory);
	Do.PickProduct(static_cast<int32>(Product::ModularEngine));
	Do.PickStoreys(1);
	Do.SetRate(4.0);
	Expect(!Play->MenuState().Blocked.IsEmpty(), TEXT("one factory cannot make it: ") + Play->MenuState().Blocked.ToString());
	Do.AddToPlan();
	const FMenuState Planned = Play->MenuState();
	const FPlanMenu& Plan = Planned.Plan;
	FString Text;
	for (const FPlanRow& Row : Plan.Rows)
	{
		Text += FString::Printf(TEXT(" | %s x%d %.2f of %.2f"), *Row.Name.ToString(), Row.Factories, Row.Made, Row.Need);
	}
	for (const FPlanFlow& Flow : Plan.Outside)
	{
		Text += FString::Printf(TEXT(" | %s %s %s"), *Flow.Name.ToString(), *Flow.Amount.ToString(), *Flow.Detail.ToString());
	}
	bool bEnough = !Plan.Rows.IsEmpty();
	for (const FPlanRow& Row : Plan.Rows)
	{
		bEnough &= Row.Factories > 0 && Row.Made >= Row.Need - 0.01;
	}
	Expect(Planned.Page == EMenuPage::Plan && Plan.Goals.Num() == 1 && FMath::IsNearlyEqual(Plan.Goals[0].PerMinute, 4.0) && bEnough && RowOf(Planned, Product::Motor) != nullptr && RowOf(Planned, Product::Rotor) != nullptr && !Plan.Outside.IsEmpty() && !Plan.Materials.IsEmpty() && Plan.Blocked.IsEmpty(), TEXT("a plan down to the ores") + Text);
	if (Plan.Rows.IsEmpty())
	{
		return;
	}

	Do.SetGoal(static_cast<int32>(Product::ModularEngine), 8.0);
	const FMenuState Twice = Play->MenuState();
	Expect(RowOf(Twice, Product::Rotor) != nullptr && RowOf(Twice, Product::Rotor)->Need > RowOf(Planned, Product::Rotor)->Need, FString::Printf(TEXT("a larger goal needs more rotors, %.1f MW -> %.1f MW"), Plan.Megawatts, Twice.Plan.Megawatts));
	Do.SetStock(static_cast<int32>(Product::Motor), 10000.0);
	const FMenuState Stocked = Play->MenuState();
	Expect(RowOf(Stocked, Product::Motor) != nullptr && RowOf(Stocked, Product::Motor)->Factories == 0 && RowOf(Stocked, Product::Stator) == nullptr, TEXT("motors already made need no factory"));
	Do.SetStock(static_cast<int32>(Product::Motor), 0.0);

	for (const bool bSaves : {true, false})
	{
		const double Start = FPlatformTime::Seconds();
		Do.SetSavesRaw(bSaves);
		Expect(Play->MenuState().Plan.bSavesRaw == bSaves, FString::Printf(TEXT("saving raws %d takes %.1f ms"), bSaves ? 1 : 0, (FPlatformTime::Seconds() - Start) * 1000.0));
	}

	Do.SetGoal(static_cast<int32>(Product::AluminumScrap), 360.0);
	const FMenuState Reusing = Play->MenuState();
	Do.SetReuses(false);
	const FMenuState Apart = Play->MenuState();
	const auto WaterOf = [this](const TArray<FPlanFlow>& Flows) {
		const FPlanFlow* Found = Flows.FindByPredicate([this](const FPlanFlow& One) { return One.Name.EqualTo(Play->Game.NameOf(Product::Water)); });
		return Found != nullptr ? Found->Amount.ToString() + TEXT(" ") + Found->Detail.ToString() : FString();
	};
	const FString Kept = WaterOf(Reusing.Plan.Byproducts);
	const FString Drained = WaterOf(Apart.Plan.Byproducts);
	Expect(Reusing.Plan.bReuses && !Apart.Plan.bReuses && Kept.Contains(TEXT("재료로 다시 씀 120")) && Drained.EndsWith(TEXT("빼내기")) && !Drained.Contains(TEXT("다시 씀")) && WaterOf(Reusing.Plan.Outside) != WaterOf(Apart.Plan.Outside), FString::Printf(TEXT("water from scrap: %s, apart %s, outside %s -> %s"), *Kept, *Drained, *WaterOf(Apart.Plan.Outside), *WaterOf(Reusing.Plan.Outside)));
	Do.SetReuses(true);
	Do.SetGoal(static_cast<int32>(Product::AluminumScrap), 0.0);
	CheckPlannedPower();

	Do.PickPlanned(static_cast<int32>(Product::Rotor));
	const FMenuState Picked = Play->MenuState();
	Expect(Picked.Plan.Rows[Picked.Plan.Picked].Product == static_cast<int32>(Product::Rotor) && !Picked.Plan.bPinned && !Picked.Plan.Recipes.IsEmpty(), TEXT("the rotor factory: ") + Picked.Plan.PickedFacts.ToString());
	const FRecipeRow& Choice = Picked.Plan.Recipes[0];
	const FRecipeCard* Other = Choice.Cards.FindByPredicate([&](const FRecipeCard& Card) { return Card.Recipe != Choice.Chosen; });
	Do.PickPlanRecipe(Other->Recipe);
	const FMenuState Pinned = Play->MenuState();
	Expect(Pinned.Plan.bPinned && Pinned.Plan.Recipes.ContainsByPredicate([&](const FRecipeRow& Row) { return Row.Chosen == Other->Recipe; }), TEXT("a recipe picked in the plan: ") + Other->Name.ToString());
	Do.UnpinPlanned();
	Expect(!Play->MenuState().Plan.bPinned, TEXT("the picked recipe is forgotten"));

	// 메뉴를 닫지 않아도 저장돼 있고, 파일 이름에 쓸 수 없는 글자만 다른 세션과도 섞이지 않는다.
	Play->LoadSupply(TEXT("plan/one"));
	SetAmount(APlayActor::SupplyWanted.Goals, Product::Computer, 3.0);
	Play->SaveSupply();
	Play->LoadSupply(TEXT("plan:one"));
	const bool bOtherEmpty = APlayActor::SupplyWanted.Goals.empty();
	Play->LoadSupply(TEXT("plan/one"));
	const bool bFirstKept = AmountOf(APlayActor::SupplyWanted.Goals, Product::Computer) == 3.0;
	Play->LoadSupply(Play->SessionName());
	Expect(bOtherEmpty && bFirstKept && APlayActor::SupplyWanted.Goals.size() == 1 && AmountOf(APlayActor::SupplyWanted.Goals, Product::ModularEngine) == 8.0, TEXT("every session keeps its own plan in ") + APlayActor::SupplyPath);
	Do.PickPlanned(static_cast<int32>(Product::Rotor));

	Give(FullBag);
	Ground(PlayCheck::PlannedPlate - FVector(0.0, 0.0, 100.0), FVector(30000.0, 30000.0, 200.0));
	Do.Place();
	Expect(Play->Mode == APlayActor::EMode::Preview && Play->Request.Item == Product::Rotor, TEXT("the picked factory is placed"));
	AimAt(PlayCheck::PlannedPlate);
}

// 담은 발전소의 연료와 폐기물이 계획에 나오고, 목록에서 지으면 지은 MW 가 남는다.
void ACheckActor::CheckPlannedPower()
{
	const FMenuActions& Do = PlayInput::Actions();
	const auto RowOf = [](const FMenuState& State, Product Item) { return State.Plan.Rows.FindByPredicate([&](const FPlanRow& Row) { return Row.Product == static_cast<int32>(Item); }); };
	const auto FlowOf = [this](const TArray<FPlanFlow>& Flows, TSubclassOf<UFGItemDescriptor> Item) {
		const FPlanFlow* Found = Flows.FindByPredicate([&](const FPlanFlow& One) { return One.Name.EqualTo(UFGItemDescriptor::GetItemName(Item)); });
		return Found != nullptr ? Found->Amount.ToString() : FString();
	};
	const double Used = Play->MenuState().Plan.Megawatts;
	Do.PickPage(EMenuPage::Factory);
	Do.PickProduct(static_cast<int32>(Product::FuelPower));
	Do.SetRate(500.0);
	Do.AddToPlan();
	const FMenuState Fuel = Play->MenuState();
	const FPlanRow* Plant = RowOf(Fuel, Product::FuelPower);
	const FPlanRow* Refinery = RowOf(Fuel, Product::LiquidFuel);
	Expect(Fuel.Page == EMenuPage::Plan && Fuel.Plan.Goals.Num() == 2 && Plant != nullptr && Plant->Factories == 1 && Refinery != nullptr && Refinery->Need >= 40.0 && FMath::IsNearlyEqual(Fuel.Plan.Generated, 500.0) && Fuel.Plan.Megawatts > Used,
		FString::Printf(TEXT("a fuel plant in the plan: %.1f MW made, %.1f MW used, fuel %.1f"), Fuel.Plan.Generated, Fuel.Plan.Megawatts, Refinery != nullptr ? Refinery->Need : 0.0));
	Expect(Fuel.Plan.Picked != INDEX_NONE && Fuel.Plan.Rows[Fuel.Plan.Picked].Product == static_cast<int32>(Product::FuelPower) && Fuel.Plan.PickedFacts.ToString() == TEXT("한 채에 500 MW") && !Fuel.Plan.Recipes.IsEmpty(), TEXT("the plant is picked: ") + Fuel.Plan.PickedFacts.ToString());
	Do.PickPlanRecipe(static_cast<int32>(RecipeKind::TurboFuelPower));
	const FMenuState Turbo = Play->MenuState();
	Expect(RowOf(Turbo, Product::TurboFuel) != nullptr && FMath::IsNearlyEqual(Turbo.Plan.Generated, 500.0), TEXT("another fuel brings its own factory"));

	Do.Place();
	Expect(Play->Mode == APlayActor::EMode::Preview && Play->Request.Item == Product::FuelPower, TEXT("the picked plant is placed"));
	Play->CountBuilt(Play->ChosenPlan());
	Play->HandleKey(EKeys::Escape, false);
	Play->OpenMenu();
	Do.PickPage(EMenuPage::Plan);
	const FMenuState Counted = Play->MenuState();
	Expect(RowOf(Counted, Product::FuelPower) != nullptr && FMath::IsNearlyEqual(RowOf(Counted, Product::FuelPower)->Built, 500.0), TEXT("the plan counts the megawatts built"));
	Do.ForgetBuilt(static_cast<int32>(Product::FuelPower));
	Do.PickPlanned(static_cast<int32>(Product::FuelPower));
	Do.UnpinPlanned();
	Do.SetGoal(static_cast<int32>(Product::FuelPower), 0.0);

	Do.PickPage(EMenuPage::Factory);
	Do.PickProduct(static_cast<int32>(Product::NuclearPower));
	Do.SetRate(2500.0);
	Do.AddToPlan();
	const FMenuState Nuclear = Play->MenuState();
	Request Rod;
	Rod.Item = Product::NuclearPower;
	const FString Waste = FlowOf(Nuclear.Plan.Byproducts, Play->Game.WasteOf(Rod));
	Expect(RowOf(Nuclear, Product::UraniumRod) != nullptr && Waste == TEXT("분당 10개") && FMath::IsNearlyEqual(Nuclear.Plan.Generated, 2500.0), TEXT("a nuclear plant gives waste: ") + Waste);
	Do.SetGoal(static_cast<int32>(Product::NuclearPower), 0.0);
	Expect(Play->MenuState().Plan.Goals.Num() == 1 && Play->MenuState().Plan.Generated == 0.0, TEXT("the plants leave the plan"));

	Do.PickPlant(static_cast<int32>(Product::CoalPower));
	Do.SetMeetsPower(true);
	const FMenuState Coal = Play->MenuState();
	Expect(Coal.Plan.bMeetsPower && Coal.Plan.PowerNote.IsEmpty() && Coal.Plan.Goals.Num() == 1 && RowOf(Coal, Product::CoalPower) != nullptr && Coal.Plan.Generated >= Coal.Plan.Megawatts, FString::Printf(TEXT("coal meets the power: %.1f MW made, %.1f MW used"), Coal.Plan.Generated, Coal.Plan.Megawatts));
	Do.PickPlant(static_cast<int32>(Product::FuelPower));
	const FMenuState Met = Play->MenuState();
	Expect(RowOf(Met, Product::CoalPower) == nullptr && RowOf(Met, Product::FuelPower) != nullptr && RowOf(Met, Product::LiquidFuel) != nullptr && Met.Plan.Generated >= Met.Plan.Megawatts && Met.Plan.Megawatts > Coal.Plan.Megawatts, FString::Printf(TEXT("fuel meets the power of its refineries too: %.1f MW made, %.1f MW used"), Met.Plan.Generated, Met.Plan.Megawatts));
	Do.PickPlanRecipe(static_cast<int32>(RecipeKind::TurboFuelPower));
	const FMenuState Swapped = Play->MenuState();
	Expect(RowOf(Swapped, Product::TurboFuel) != nullptr && Swapped.Plan.Generated >= Swapped.Plan.Megawatts, FString::Printf(TEXT("another fuel meets it: %.1f MW made, %.1f MW used"), Swapped.Plan.Generated, Swapped.Plan.Megawatts));
	Do.UnpinPlanned();
	Do.SetMeetsPower(false);
	Expect(Play->MenuState().Plan.Generated == 0.0 && RowOf(Play->MenuState(), Product::FuelPower) == nullptr, TEXT("the plant leaves when the power is not met"));
}

// 지은 양이 목록에 남고, 파일에서 다시 읽어도 같다.
void ACheckActor::CheckPlanned()
{
	const FMenuActions& Do = PlayInput::Actions();
	const double Made = Play->ChosenPlan().MaxPerMinute;
	APlayActor::SupplyPath.Empty();
	APlayActor::SupplyWanted = SupplyRequest();
	Play->OpenMenu();
	const FMenuState Again = Play->MenuState();
	const FPlanRow* Row = Again.Plan.Rows.FindByPredicate([](const FPlanRow& One) { return One.Product == static_cast<int32>(Product::Rotor); });
	Expect(Again.Page == EMenuPage::Plan && Again.Plan.Goals.Num() == 1 && FMath::IsNearlyEqual(Again.Plan.Goals[0].PerMinute, 8.0) && Row != nullptr && Made > 0.0 && FMath::IsNearlyEqual(Row->Built, Made, 0.01), FString::Printf(TEXT("read back from the file: %.2f built of %.2f"), Row != nullptr ? Row->Built : -1.0, Row != nullptr ? Row->Need : -1.0));
	Do.ForgetBuilt(static_cast<int32>(Product::Rotor));
	const FMenuState Forgotten = Play->MenuState();
	Expect(!Forgotten.Plan.Rows.ContainsByPredicate([](const FPlanRow& One) { return One.Built > 0.0; }), TEXT("the built mark is gone"));
	Play->HandleKey(EKeys::Escape, false);
	Play->OpenMenu();
	Do.PickPage(EMenuPage::Factory);
	Play->HandleKey(EKeys::Escape, false);
}

// 두 부품을 밖에서 받거나 만드는 것을 고르면 원료와 생산량이 따라간다.
void ACheckActor::CheckParts()
{
	const FMenuActions& Do = PlayInput::Actions();
	Do.PickProduct(static_cast<int32>(Product::IronPlate));
	Expect(Play->MenuState().Parts.Cards.IsEmpty(), TEXT("iron plates have no parts to choose"));
	Do.PickProduct(static_cast<int32>(Product::Stator));
	Do.PickStoreys(2);
	Do.SetRate(Play->LineRate * 2.0);
	const FMenuState Outside = Play->MenuState();
	Expect(Outside.Parts.Cards.Num() == 2 && Outside.Parts.Chosen == 0 && Outside.Smelters + Outside.Foundries == 0, TEXT("parts come from outside at first"));
	Do.SetParts(true);
	const FMenuState Inside = Play->MenuState();
	const TArray<TPair<FString, double>> Inlets = PlayCheck::InletsFromGame(*Play);
	double Total = 0.0;
	for (const TPair<FString, double>& Inlet : Inlets)
	{
		Total += Inlet.Value;
	}
	const FString Order = PlayCheck::OrderOf(Inlets, 2);
	const bool bNoted = Inside.Notes.ContainsByPredicate([&](const FText& Note) { return Note.ToString().Contains(Order); });
	Expect(Inside.Blocked.IsEmpty() && Inside.Parts.Chosen == 1 && Inside.Lines == Outside.Lines && Inlets.Num() == 3 && Inside.RawKinds == 3 && FMath::IsNearlyEqual(Inside.RawsPerMinute, Total, 0.01) && bNoted,
		FString::Printf(TEXT("making the parts takes %.2f a minute of %.2f, lines %d -> %d: %s %s"), Inside.RawsPerMinute, Total, Outside.Lines, Inside.Lines, *Order, *Inside.Blocked.ToString()));
	for (const FRecipeCard& Card : Inside.Parts.Cards)
	{
		Report(FString::Printf(TEXT("  %s | %s | %s"), *Card.Name.ToString(), *Card.Rate.ToString(), *Card.Raw.ToString()));
	}
	Do.SetParts(false);
	const FMenuState Back = Play->MenuState();
	Expect(Back.Parts.Chosen == 0 && Back.Lines == Outside.Lines && Back.PerMinute == Outside.PerMinute, TEXT("the parts come from outside again"));
	Do.SetParts(true);
	Do.PickProduct(static_cast<int32>(Product::EncasedBeam));
	Expect(!Play->Request.MakesParts, TEXT("another product starts with parts from outside"));
}

void ACheckActor::GiveShards(int32 Count)
{
	UFGInventoryComponent* Bag = Play->GetCharacter()->GetInventory();
	const TSubclassOf<UFGItemDescriptor> Shard = Play->Game.Items[static_cast<int32>(Play->Game.Catalog.BoostItem)];
	Bag->Remove(Shard, Bag->GetNumItems(Shard));
	Bag->AddStack(FInventoryStack(Count, Shard), true);
}

// 연구하고 가진 만큼만 증폭하고, 못 하면 이유를 보인다.
void ACheckActor::CheckBoosts()
{
	using namespace PlayCheck;
	const FMenuActions& Do = PlayInput::Actions();
	const auto Noted = [](const FMenuState& Menu, const FString& Text) { return Menu.Notes.ContainsByPredicate([&](const FText& Note) { return Note.ToString().Contains(Text); }); };
	Play->OpenMenu();
	Do.PickProduct(static_cast<int32>(Product::IronPlate));
	Do.PickRecipe(static_cast<int32>(RecipeKind::IronIngot));
	Do.PickStoreys(1);
	Do.SetRate(80.0);
	const FMenuState Plain = Play->MenuState();
	Do.ToggleBoost(static_cast<int32>(RecipeKind::IronPlate));
	const FMenuState Locked = Play->MenuState();
	Expect(Plain.Lines == 4 && !Plain.Boosts.IsEmpty() && Locked.bBoostLocked && Locked.Lines == 4 && Noted(Locked, TEXT("연구")), FString::Printf(TEXT("not researched: lines %d -> %d"), Plain.Lines, Locked.Lines));

	UnlockBoost();
	Ground(BoostPlate - FVector(0.0, 0.0, 100.0), FVector(20000.0, 40000.0, 200.0));
	Give(FullBag);
	Play->RefreshMenu();
	const FMenuState On = Play->MenuState();
	Expect(!On.bBoostLocked && On.Boosts.Num() == 2 && On.Boosts[0].bOn && !On.Boosts[1].bOn && On.Lines == 2 && On.MaxPerMinute == 80.0 && On.OrePerMinute == 60.0, FString::Printf(TEXT("boosted: lines %d make %.0f from %.0f"), On.Lines, On.MaxPerMinute, On.OrePerMinute));
	for (const FBoostCard& Card : On.Boosts)
	{
		Report(FString::Printf(TEXT("  %s | %s | %s | %d"), *Card.Name.ToString(), *Card.Shards.ToString(), *Card.Effect.ToString(), Card.bOn));
	}
	GiveShards(1);
	Play->RefreshMenu();
	const FMenuState Short = Play->MenuState();
	Expect(Short.Lines == 4 && Noted(Short, TEXT("1개가 모자라")), FString::Printf(TEXT("one somersloop short: lines %d"), Short.Lines));
	Do.PickProduct(static_cast<int32>(Product::IronRod));
	Expect(Play->Request.Boosted.empty(), TEXT("another product starts without somersloops"));
	Do.PickProduct(static_cast<int32>(Product::IronPlate));
	Give(FullBag);
	Do.ToggleBoost(static_cast<int32>(RecipeKind::IronPlate));
	Do.SetRate(80.0);
	Do.Place();
	AimAt(Plate + FVector(-3000.0, 14000.0, 0.0));
}

// 벨트와 승강기를 모두 해제해야 빠른 등급을 쓴다.
void ACheckActor::CheckBelts()
{
	using namespace PlayCheck;
	AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
	const FFasterBelt& Faster = Play->Game.FasterBelts[0];
	const auto ExpectRate = [&](const TCHAR* Name, double Rate, bool bNamed) {
		Play->RefreshMenu();
		const FMenuState Menu = Play->MenuState();
		const bool bNoted = Menu.Notes.ContainsByPredicate([&](const FText& Note) { return Note.ToString().Contains(Faster.Belt.Name.ToString()); });
		Expect(FMath::IsNearlyEqual(Play->LineRate, Rate, 0.01) && bNoted == bNamed, FString::Printf(TEXT("%s: one line makes %.1f, belt named %d"), Name, Play->LineRate, bNoted));
	};
	Play->OpenMenu();
	PlayInput::Actions().PickProduct(static_cast<int32>(Product::AiLimiter));
	ExpectRate(TEXT("basic belts"), 3.0, false);
	Manager->AddAvailableRecipe(Faster.Belt.Recipe);
	ExpectRate(TEXT("faster belt without its lift"), 3.0, false);
	Manager->AddAvailableRecipe(Faster.Lift.Recipe);
	ExpectRate(TEXT("faster belt and lift"), 5.0, true);
	PlayInput::Actions().PickStoreys(2);
	PlayInput::Actions().SetRate(10.0);
	Play->RefreshMenu();
	PlayInput::Actions().Place();
	AimAt(Plate + FVector(14000.0, -15000.0, 0.0));
}

// 기둥 자리가 앞뒤와 옆으로 대칭이고, 줄마다 땅까지 이어지는지 본다.
void ACheckActor::CheckPillars(const FString& Name)
{
	const SiteSize Size = Play->SizeOfSite();
	const TArray<FVector>& Pillars = Play->Current.Pillars;
	const auto Lowest = [&](double X, double Y) {
		double Bottom = MAX_dbl;
		for (const FVector& One : Pillars)
		{
			Bottom = FMath::Abs(One.X - X) < 1.0 && FMath::Abs(One.Y - Y) < 1.0 ? FMath::Min(Bottom, One.Z - PillarMeters * 50.0) : Bottom;
		}
		return Bottom;
	};
	int32 Lopsided = 0;
	int32 Floating = 0;
	double Longest = 0.0;
	std::vector<double> Along = PillarOffsets(Size.Depth);
	for (const double X : Along)
	{
		const bool bMirrored = std::any_of(Along.begin(), Along.end(), [&](double Other) { return FMath::IsNearlyEqual(Other, Size.Depth - X, 0.01); });
		Lopsided += bMirrored ? 0 : 1;
	}
	for (const FVector& One : Pillars)
	{
		Lopsided += FMath::IsNearlyEqual(Lowest(One.X, One.Y), Lowest(One.X, Size.Width * 100.0 - One.Y), 1.0) ? 0 : 1;
		const double Bottom = Lowest(One.X, One.Y);
		const FVector Foot = Play->Current.Site.TransformPosition(FVector(One.X, One.Y, 0.0));
		FVector Hit;
		APlayActor::ESurface Surface = APlayActor::ESurface::Ground;
		const bool bGround = Play->TraceSurface(Foot, Foot - FVector(0.0, 0.0, 6000.0), Hit, Surface, true);
		Floating += bGround && Foot.Z + Bottom <= Hit.Z + 1.0 ? 0 : 1;
		Longest = FMath::Max(Longest, -Bottom);
	}
	Expect(Pillars.Num() > 0 && Lopsided == 0 && Floating == 0, FString::Printf(TEXT("%s pillars %d, longest %.1f m, lopsided %d, floating %d"), *Name, Pillars.Num(), Longest / 100.0, Lopsided, Floating));
}

// 배포용 모드의 조작 코드를 그대로 움직인다.
void ACheckActor::WhenFound(const TCHAR* Name, TFunction<void()> Run)
{
	struct FWatch
	{
		double Last = 0.0;
		double Longest = 0.0;
		int32 Frames = 0;
	};
	constexpr double Most = 30.0;
	const TSharedRef<FWatch> Watch = MakeShared<FWatch>();
	// 찾기는 실제 시간이 걸리는데, 화면을 그리지 않으면 게임 시간이 그보다 훨씬 빨리 흐른다.
	const double Started = FPlatformTime::Seconds();
	Until(Most * 120.0, [this, Watch, Started] {
		const double Now = FPlatformTime::Seconds();
		Watch->Longest = Watch->Last > 0.0 ? FMath::Max(Watch->Longest, Now - Watch->Last) : 0.0;
		Watch->Last = Now;
		++Watch->Frames;
		return !Play->bFinding || Now - Started > Most;
	}, [this, Watch, Name = FString(Name), Run = MoveTemp(Run)] {
		constexpr double Frozen = 0.5;
		Expect(!Play->bFinding && Watch->Longest < Frozen, FString::Printf(TEXT("%s: %d frames until the place is known, the longest %.0f ms"), *Name, Watch->Frames, Watch->Longest * 1000.0));
		Run();
	});
}

void ACheckActor::StartInsideMenu()
{
	using namespace PlayCheck;
	static int32 LowTiles = 0;
	static FVector At;
	At = Plate;
	Ground(Plate - FVector(0.0, 0.0, 100.0), FVector(PlateSize, PlateSize, 200.0));
	APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	Pawn->SetCanBeDamaged(false);
	Pawn->TeleportTo(Plate + FVector(-19000.0, 19000.0, 200.0), FRotator::ZeroRotator);
	Play = GetWorld()->SpawnActor<APlayActor>();
	Then(1.0, [this] {
		Play->OpenMenu();
		Expect(Play->Mode == APlayActor::EMode::Menu, TEXT("menu opens"));
		AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
		for (const FPart& One : Play->Game.Parts)
		{
			if (One.IsValid())
			{
				Manager->AddAvailableRecipe(One.Recipe);
			}
		}
		for (std::size_t Index = 0; Index < RecipeCount; ++Index)
		{
			if (Play->Game.Recipes[Index] && !IsAlternate(static_cast<RecipeKind>(Index)))
			{
				Manager->AddAvailableRecipe(Play->Game.Recipes[Index]);
			}
		}
		Play->RefreshMenu();
		const FMenuActions& Do = PlayInput::Actions();
		Do.PickProduct(static_cast<int32>(Product::Computer));
		Expect(Play->MenuState().Inside.Cards.IsEmpty(), TEXT("computers have no raw to choose"));
		Do.PickProduct(static_cast<int32>(Product::SmartPlating));
		Do.SetRate(3.0);
		const FMenuState Before = Play->MenuState();
		for (const FRecipeCard& Card : Before.Inside.Cards)
		{
			Report(FString::Printf(TEXT("  %s | %s | %s"), *Card.Name.ToString(), *Card.Rate.ToString(), *Card.Raw.ToString()));
		}
		Expect(Before.Inside.Cards.Num() == 5 && Before.Inside.Chosen == 0 && !Before.Parts.Cards.IsEmpty() == CanChooseParts(Play->Request), TEXT("five ways to bring the raw, the usual one first"));
		Do.SetInside(4);
		Expect(Play->bFinding && Play->MenuState().Blocked.ToString().Contains(TEXT("찾고")), TEXT("looking for the place: ") + Play->MenuState().Blocked.ToString());
	});
	WhenFound(TEXT("one storey"), [this] {
		const FMenuState Low = Play->MenuState();
		LowTiles = Low.WidthTiles * Low.DepthTiles;
		Expect(Low.Blocked.IsEmpty() && Low.Inside.Chosen == 4 && Low.Parts.Cards.IsEmpty() && Low.PerMinute == 3.0 && Low.MaxPerMinute >= 3.0 && Low.RawKinds == 1, FString::Printf(TEXT("from ore: %d tiles, %.2f a minute, %s %s"), LowTiles, Low.MaxPerMinute, *Low.Raw.ToString(), *Low.Blocked.ToString()));
		PlayInput::Actions().PickStoreys(3);
	});
	WhenFound(TEXT("three storeys"), [this] {
		const FMenuState High = Play->MenuState();
		const int32 Tiles = High.WidthTiles * High.DepthTiles;
		Expect(High.Blocked.IsEmpty() && High.PerMinute == 3.0 && Tiles < LowTiles, FString::Printf(TEXT("three storeys take %d tiles of %d, built %d storeys"), Tiles, LowTiles, High.BuiltStoreys));
		for (const FText& Note : High.Notes)
		{
			Report(TEXT("  ") + Note.ToString());
		}
		Give(FullBag);
		GetWorld()->GetFirstPlayerController()->SetControlRotation(FRotator::ZeroRotator);
		PlayInput::Actions().Place();
		AimAt(At);
	});
	Then(Settle, [this] {
		ClickBuild(TEXT("a factory from ore"));
		Play->Destroy();
		Play = nullptr;
	});
}

void ACheckActor::StartPlay()
{
	using namespace PlayCheck;
	Ground(Plate - FVector(0.0, 0.0, 100.0), FVector(PlateSize, PlateSize, 200.0));
	APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	Pawn->SetCanBeDamaged(false);
	Pawn->TeleportTo(Plate + FVector(-19000.0, 19000.0, 200.0), FRotator::ZeroRotator);
	Play = GetWorld()->SpawnActor<APlayActor>();
	Then(1.0, [this] {
		// 드라이버만 두면 소켓을 열지 않고 멀티플레이로 판정된다.
		UNetDriver* Driver = NewObject<UNetDriver>(GetWorld(), LoadClass<UNetDriver>(nullptr, TEXT("/Script/OnlineSubsystemUtils.IpNetDriver")));
		*FindFProperty<FNameProperty>(Driver->GetClass(), TEXT("NetDriverName"))->ContainerPtrToValuePtr<FName>(Driver) = NAME_GameNetDriver;
		GetWorld()->SetNetDriver(Driver);
		const bool bShared = Play->GetNetMode() != NM_Standalone;
		Play->OpenMenu();
		GetWorld()->SetNetDriver(nullptr);
		Expect(bShared && Play->Mode == APlayActor::EMode::Idle && LastNotice(*Play).Contains(TEXT("싱글플레이")), TEXT("multiplayer: ") + LastNotice(*Play));
		PlayInput::OtherGameVersion() = true;
		Play->OpenMenu();
		PlayInput::OtherGameVersion() = false;
		Expect(Play->Mode == APlayActor::EMode::Idle && LastNotice(*Play).Contains(TEXT("게임 버전")), TEXT("other game version: ") + LastNotice(*Play));
		Play->OpenMenu();
		Expect(Play->Mode == APlayActor::EMode::Menu && Play->Menu.IsValid(), TEXT("menu opens"));
		if (Play->Mode == APlayActor::EMode::Menu)
		{
			CheckLocks();
			CheckClicks();
			CheckMenu();
			CheckPlacing();
			CheckForecourt();
			CheckYard();
			CheckHeights();
			SnapFrom(TEXT("power built"), Plate + FVector(-3000.0, -21000.0, 4000.0), Plate + FVector(3000.0, -15000.0, 800.0));
			for (const EMenuPage Page : {EMenuPage::Factory, EMenuPage::Road, EMenuPage::Rail, EMenuPage::Dock, EMenuPage::Mine, EMenuPage::Plan})
			{
				Snap(FString::Printf(TEXT("menu %d"), static_cast<int32>(Page)), [this, Page] {
					Play->OpenMenu();
					PlayInput::Actions().PickPage(Page);
				});
				Then(0.0, [this] { Play->HandleKey(EKeys::Escape, false); });
			}
		}
	});
}
