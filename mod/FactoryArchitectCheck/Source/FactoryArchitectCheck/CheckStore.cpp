#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableStorage.h"
#include "CheckActor.h"
#include "FGBuildableSubsystem.h"
#include "FGFactoryConnectionComponent.h"
#include "FGInventoryComponent.h"
#include "FGRecipeManager.h"
#include "Game/MineFinder.h"
#include "GameFramework/PlayerController.h"
#include "Play/PlayActor.h"
#include "PlayInput.h"
#include "Ui/ArchitectHud.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace StoreCheck
{
const FVector SlabAt(-160000.0, -200000.0, 60000.0);
constexpr double SlabWide = 80000.0;
constexpr double AheadMeters = 40.0;
constexpr double BesideMeters = 40.0;
constexpr double FlowSeconds = 300.0;
constexpr double ClearSeconds = 5.0;
constexpr int32 LinkedLine = 1;
constexpr int32 Each = 100;

UFGFactoryConnectionComponent* PortOf(const AActor& Building, EFactoryConnectionDirection Way, bool bJoined)
{
	for (UFGFactoryConnectionComponent* Port : TInlineComponentArray<UFGFactoryConnectionComponent*>(&Building))
	{
		if (Port->GetDirection() == Way && Port->IsConnected() == bJoined)
		{
			return Port;
		}
	}
	return nullptr;
}

// 벨트와 승강기를 지나 처음 만나는 건물. 끝이 비어 있으면 Open 에 그 끝을 담는다.
AFGBuildable* Downstream(AFGBuildableConveyorBase* Line, UFGFactoryConnectionComponent*& Open)
{
	while (Line != nullptr)
	{
		UFGFactoryConnectionComponent* End = Line->GetConnection1();
		if (!End->IsConnected())
		{
			Open = End;
			return nullptr;
		}
		AFGBuildable* Next = Cast<AFGBuildable>(End->GetConnection()->GetOwner());
		Line = Cast<AFGBuildableConveyorBase>(Next);
		if (Line == nullptr)
		{
			return Next;
		}
	}
	return nullptr;
}

int32 Held(const TWeakObjectPtr<AFGBuildableStorage>& Box, TSubclassOf<UFGItemDescriptor> Item) { return Box.IsValid() ? Box->GetStorageInventory()->GetNumItems(Item) : 0; }
}

// 앞벽의 입구마다 보관함과 뒷벽의 출구를 벨트를 따라가 찾는다.
void ACheckActor::FindStoreLines(const FFactory& Factory)
{
	using namespace StoreCheck;
	TArray<FStoreLine> Found;
	TSet<AFGBuildableStorage*> Seen;
	for (const FBuiltPart& One : Factory.Built)
	{
		AFGBuildableConveyorBase* Belt = Cast<AFGBuildableConveyorBase>(One.Actor.Get());
		if (Belt == nullptr || Belt->GetConnection0()->IsConnected())
		{
			continue;
		}
		FStoreLine Line;
		Line.Factory = Factory.Name;
		Line.Inlet = Belt->GetConnection0();
		UFGFactoryConnectionComponent* Open = nullptr;
		AFGBuildableStorage* Box = Cast<AFGBuildableStorage>(Downstream(Belt, Open));
		UFGFactoryConnectionComponent* Leaving = Box != nullptr ? PortOf(*Box, EFactoryConnectionDirection::FCD_OUTPUT, true) : nullptr;
		AFGBuildable* After = Leaving != nullptr ? Downstream(Cast<AFGBuildableConveyorBase>(Leaving->GetConnection()->GetOwner()), Open) : nullptr;
		Line.Box = Box;
		Line.Outlet = Open;
		if (Box == nullptr || Leaving == nullptr || After != nullptr || Open == nullptr || Seen.Contains(Box))
		{
			Fail(FString::Printf(TEXT("%s has a line that does not run from the front through one box to the back"), *Factory.Name));
			continue;
		}
		Seen.Add(Box);
		Found.Add(Line);
	}
	const auto Beside = [&Factory](const FStoreLine& A, const FStoreLine& B) {
		const FVector Left = Factory.Site.InverseTransformPosition(A.Inlet->GetConnectorLocation());
		const FVector Right = Factory.Site.InverseTransformPosition(B.Inlet->GetConnectorLocation());
		return Left.Y < Right.Y;
	};
	Found.Sort(Beside);
	const int32 Slots = Game.SlotsOf(Factory.Request.Item);
	const bool bSized = Slots > 0 && !Found.ContainsByPredicate([&](const FStoreLine& Line) { return Line.Box->GetStorageInventory()->GetSizeLinear() != Slots; });
	Expect(Found.Num() == Factory.Plan.Lines && bSized, FString::Printf(TEXT("%s has %d lines of %d, %d slots each"), *Factory.Name, Found.Num(), Factory.Plan.Lines, Slots));
	StoreLines.Append(Found);
}

void ACheckActor::StartStore()
{
	using namespace StoreCheck;
	Ground(SlabAt - FVector(0.0, 0.0, 100.0), FVector(SlabWide, SlabWide, 200.0));
	APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	Pawn->SetCanBeDamaged(false);
	Pawn->TeleportTo(SlabAt + FVector(0.0, SlabWide * 0.45, 200.0), FRotator::ZeroRotator);
	Play = GetWorld()->SpawnActor<APlayActor>();
	Then(1.0, [this] {
		Play->OpenMenu();
		AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
		TArray<FPart> Wanted = Play->Game.Parts;
		Wanted.Add(Play->Game.Miners[0]);
		Wanted.Add(Play->Game.BeltPole);
		for (const FPart& One : Wanted)
		{
			if (One.IsValid() && !Manager->IsRecipeAvailable(One.Recipe))
			{
				Manager->AddAvailableRecipe(One.Recipe);
			}
		}
		Give(FullBag);
		for (const Product Item : {Product::SmallStorage, Product::LargeStorage})
		{
			PlayInput::Actions().PickProduct(static_cast<int32>(Item));
			PlayInput::Actions().SetRate(2.4);
			const FMenuState Menu = Play->MenuState();
			Expect(Menu.bStore && !Menu.bCanPlan && !Menu.CardOf(Menu.Product).bLocked && Menu.Blocked.IsEmpty() && Menu.Lines == 3 && Menu.Belts.Ore == 3 && Menu.Belts.Product == 3 && Menu.Slots == 3 * Game.SlotsOf(Item), FString::Printf(TEXT("menu shows %s, %d lines, %d slots %s"), *Menu.CardOf(Menu.Product).Name.ToString(), Menu.Lines, Menu.Slots, *Menu.Blocked.ToString()));
		}
		Play->HandleKey(EKeys::Escape, false);

		Request Small;
		Small.Item = Product::SmallStorage;
		Small.PerMinute = 3.0;
		Request Large;
		Large.Item = Product::LargeStorage;
		Large.PerMinute = 4.0;
		Large.Storeys = 2;
		Large.Style = 1;
		Request Plates;
		Plates.Item = Product::IronPlate;
		Plates.PerMinute = LineRateOf(Plates, Game.Catalog).value_or(0.0);
		Add(TEXT("store-small"), Small);
		Add(TEXT("store-large"), Large);
		Add(TEXT("store-source"), Plates);
		if (Factories.Num() != 3)
		{
			return;
		}
		Factories[0].Site = FTransform(SlabAt + FVector(0.0, 0.0, 10.0));
		Factories[1].Site = FTransform(SlabAt + FVector(0.0, (Factories[0].Plan.WidthTiles * TileMeters + BesideMeters) * 100.0, 10.0));
		Factories[2].Site = FTransform(SlabAt + FVector(-(Factories[2].Plan.DepthTiles * TileMeters + AheadMeters) * 100.0, 0.0, 10.0));
		for (FFactory& Factory : Factories)
		{
			FBuildOutcome Outcome = Build(*GetWorld(), Game, Factory.Plan, Factory.Site, {}, Factory.Name);
			Factory.Built = MoveTemp(Outcome.Built);
			Expect(Outcome.bSucceeded, FString::Printf(TEXT("%s stands, belt grade %d %s"), *Factory.Name, static_cast<int32>(Factory.Plan.BeltGrade), *Outcome.Problem));
		}
		Then(ClearSeconds, [this] { LinkStore(); });
	});
}

void ACheckActor::LinkStore()
{
	using namespace StoreCheck;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		FindStoreLines(Factories[Index]);
		CheckBundle(Factories[Index].Name, TEXT("built"), Factories[Index].Built.Num());
	}
	TWeakObjectPtr<UFGFactoryConnectionComponent> Source;
	for (const FBuiltPart& One : Factories[2].Built)
	{
		const AFGBuildableConveyorBelt* Belt = Cast<AFGBuildableConveyorBelt>(One.Actor.Get());
		if (Belt != nullptr && !Belt->GetConnection1()->IsConnected())
		{
			Source = Belt->GetConnection1();
		}
	}
	if (StoreLines.Num() != Factories[0].Plan.Lines + Factories[1].Plan.Lines || !Source.IsValid())
	{
		Fail(TEXT("no lines to join"));
		return;
	}
	const TWeakObjectPtr<UFGFactoryConnectionComponent> Inlet = StoreLines[LinkedLine].Inlet;
	const FVector From = Source->GetConnectorLocation();
	const FVector Into = Inlet->GetConnectorLocation();
	OpenWay(EMenuPage::Mine, 0.0, TEXT("factory to store"));
	Then(0.0, [this] { AimYaw = 180.0; });
	ClickWay(TEXT("factory to store"), From, false);
	Then(0.0, [this, Into] {
		AimYaw = 0.0;
		AimAt(Into);
	});
	Then(1.0, [this, Source, Inlet] {
		const FHudState Hud = Play->HudState();
		Expect(Hud.Placing == EPlacing::Ready, FString::Printf(TEXT("factory to store: %s %s %s"), *Hud.Snap.ToString(), *Hud.Reason.ToString(), *Hud.Advice.ToString()));
		Play->HandleMouse(EKeys::LeftMouseButton);
		int32 Joined = 0;
		for (int32 Line = 0; Line < Factories[0].Plan.Lines; ++Line)
		{
			Joined += StoreLines[Line].Inlet->IsConnected() ? 1 : 0;
		}
		Expect(Source.IsValid() && Inlet.IsValid() && SharesLine(*Source, *Inlet) && Joined == 1, FString::Printf(TEXT("the factory feeds one line of the store, %d joined"), Joined));
	});
	CloseWay();
	const FVector Leaving = StoreLines[0].Outlet->GetConnectorLocation();
	OpenWay(EMenuPage::Mine, 0.0, TEXT("store outlet"));
	Then(0.0, [this] { AimYaw = 180.0; });
	RefuseWay(TEXT("store outlet"), Leaving, TEXT("알 수 없는 출구"));
	CloseWay();
	Then(0.0, [this] { FeedStore(); });
}

void ACheckActor::FeedStore()
{
	using namespace StoreCheck;
	const Product Things[] = {Product::IronRod, Product::IronPlate, Product::Screw, Product::CopperSheet, Product::Wire, Product::Cable, Product::Concrete};
	const auto Put = [this](const FVector& At) {
		const FTransform Where(At);
		AFGBuildableStorage* Box = Cast<AFGBuildableStorage>(AFGBuildableSubsystem::Get(GetWorld())->BeginSpawnBuildable(Game.PartOf(Part::SmallStorage).Class, Where));
		Box->FinishSpawning(Where);
		return Box;
	};
	const FVector Hidden = SlabAt - FVector(0.0, 0.0, 6000.0);
	Supply(Factories[2]);
	PowerUp(Factories[0]);
	PowerUp(Factories[1]);
	for (int32 Index = 0; Index < StoreLines.Num(); ++Index)
	{
		FStoreLine& Line = StoreLines[Index];
		Line.Item = Game.ProductOf(Things[Index % UE_ARRAY_COUNT(Things)]);
		if (Index != LinkedLine)
		{
			AFGBuildableStorage* Feeder = Put(Hidden + FVector(Index * 1200.0, 0.0, 0.0));
			Feeder->GetStorageInventory()->AddStack(FInventoryStack(Each, Line.Item), true);
			PortOf(*Feeder, EFactoryConnectionDirection::FCD_OUTPUT, false)->SetConnection(Line.Inlet.Get());
		}
	}
	const auto Pure = [this](TWeakObjectPtr<AFGBuildableStorage> FStoreLine::*Which, const TCHAR* What) {
		for (int32 Index = 0; Index < StoreLines.Num(); ++Index)
		{
			const FStoreLine& Line = StoreLines[Index];
			const int32 Own = Held(Line.*Which, Line.Item);
			const int32 All = Held(Line.*Which, nullptr);
			Expect(Own > 0 && Own == All, FString::Printf(TEXT("%s line %d %s %d %s of %d items"), *Line.Factory, Index, What, Own, *UFGItemDescriptor::GetItemName(Line.Item).ToString(), All));
		}
	};
	Until(FlowSeconds, [this] { return !StoreLines.ContainsByPredicate([](const FStoreLine& Line) { return Held(Line.Box, Line.Item) == 0; }); }, [this, Pure, Put, Hidden] {
		Pure(&FStoreLine::Box, TEXT("piles up"));
		for (int32 Index = 0; Index < StoreLines.Num(); ++Index)
		{
			AFGBuildableStorage* Sink = Put(Hidden + FVector(Index * 1200.0, 2400.0, 0.0));
			StoreLines[Index].Sink = Sink;
			StoreLines[Index].Outlet->SetConnection(PortOf(*Sink, EFactoryConnectionDirection::FCD_INPUT, false));
		}
	});
	Until(FlowSeconds, [this] { return !StoreLines.ContainsByPredicate([](const FStoreLine& Line) { return Held(Line.Sink, Line.Item) == 0; }); }, [this, Pure] {
		Pure(&FStoreLine::Sink, TEXT("lets out"));
		for (int32 Index = 0; Index < 2; ++Index)
		{
			CheckPower(Factories[Index]);
			CheckUnits(Factories[Index]);
			CheckSign(Factories[Index]);
		}
	});
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const Plan& Made = Factories[Index].Plan;
		const double Width = Made.WidthTiles * TileMeters;
		const double Depth = Made.DepthTiles * TileMeters;
		Look(Factories[Index], TEXT("front"), FVector(-Width * 0.7 - 8.0, -Width * 0.25, Made.HeightMeters + 6.0), FVector(Depth * 0.3, Width * 0.5, Made.HeightMeters * 0.4));
		Look(Factories[Index], TEXT("inside"), FVector(Depth - 3.0, 3.0, 2.5), FVector(4.0, Width - 4.0, 3.0));
	}
	Then(0.0, [this] { TakeStoreDown(); });
}

void ACheckActor::TakeStoreDown()
{
	using namespace StoreCheck;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		CheckRefunds(Factories[Index]);
		int32 Paid = 0;
		for (const ItemAmount& One : Game.Catalog.Cost[SlotOf(0, FactsOf(RecipeOf(Factories[Index].Request)).Machine)])
		{
			Paid += One.Amount;
		}
		int32 Wrong = 0;
		for (const FStoreLine& Line : StoreLines)
		{
			if (Line.Factory != Factories[Index].Name)
			{
				continue;
			}
			// 안에 든 물건도 함께 돌려주므로 비워야 건물의 재료만 남는다.
			Line.Box->GetStorageInventory()->Empty();
			TArray<FInventoryStack> Stacks;
			IFGDismantleInterface::Execute_GetDismantleRefund(Line.Box.Get(), Stacks, false);
			int32 Back = 0;
			for (const FInventoryStack& Stack : Stacks)
			{
				Back += Stack.NumItems;
			}
			Wrong += Back == Paid ? 0 : 1;
		}
		Expect(Paid > 0 && Wrong == 0, FString::Printf(TEXT("%s empty boxes return %d items each, %d off"), *Factories[Index].Name, Paid, Wrong));
		Remove(*GetWorld(), Factories[Index].Built);
	}
	Then(ClearSeconds, [this] {
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const int32 Left = CountRemaining(*GetWorld(), Factories[Index].Built);
			Expect(Left == 0, FString::Printf(TEXT("%s dismantled %d parts, left %d"), *Factories[Index].Name, Factories[Index].Built.Num(), Left));
		}
	});
}
