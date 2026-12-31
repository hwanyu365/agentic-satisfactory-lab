#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableRailroadSignal.h"
#include "Buildables/FGBuildableRailroadSwitchControl.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "Camera/CameraActor.h"
#include "CheckActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Equipment/FGBuildGun.h"
#include "Equipment/FGBuildGunDismantle.h"
#include "FGBlueprintProxy.h"
#include "FGBuildableSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGFactoryConnectionComponent.h"
#include "FGLightweightBuildableSubsystem.h"
#include "FGSaveSession.h"
#include "Game/MineFinder.h"
#include "FGUnlockSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Play/PlayActor.h"
#include "PlayInput.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace BundleCheck
{
const TCHAR* const SaveName = TEXT("fa_autotest_reload");
constexpr double HoldSeconds = 3.0;
constexpr double SettleSeconds = 5.0;
const FTransform RailAt(FRotator::ZeroRotator, FVector(-140000.0, -170000.0, 60000.0));
const FTransform RoadAt(FRotator::ZeroRotator, FVector(-140000.0, -190000.0, 60000.0));

AFGBlueprintProxy* Find(UWorld& World, const FString& Name)
{
	for (TActorIterator<AFGBlueprintProxy> One(&World); One; ++One)
	{
		if (One->GetBlueprintName().ToString() == Name && !One->IsActorBeingDestroyed())
		{
			return *One;
		}
	}
	return nullptr;
}

int32 CountIn(const AFGBlueprintProxy& Bundle)
{
	int32 Parts = Bundle.GetBuildables().Num();
	for (const FBuildableClassLightweightIndices& One : Bundle.GetLightweightClassAndIndices())
	{
		Parts += One.Indices.Num();
	}
	return Parts;
}

TMap<UClass*, int32> Standing(UWorld& World)
{
	TMap<UClass*, int32> Parts;
	for (const AFGBuildable* One : AFGBuildableSubsystem::Get(&World)->GetAllBuildablesRef())
	{
		// 게임이 정류장마다 저절로 세우고 치운다.
		if (IsValid(One) && !One->IsActorBeingDestroyed() && !One->GetClass()->GetName().Contains(TEXT("VehiclePathNode")))
		{
			++Parts.FindOrAdd(One->GetClass());
		}
	}
	for (const auto& Entry : AFGLightweightBuildableSubsystem::Get(&World)->GetAllLightweightBuildableInstances())
	{
		for (const FRuntimeBuildableInstanceData& One : Entry.Value)
		{
			Parts.FindOrAdd(Entry.Key) += One.IsValid() ? 1 : 0;
		}
	}
	return Parts;
}

int32 CountTracks(UWorld& World)
{
	int32 Tracks = 0;
	for (TActorIterator<AFGBuildableRailroadTrack> Track(&World); Track; ++Track)
	{
		Tracks += Track->IsActorBeingDestroyed() ? 0 : 1;
	}
	return Tracks;
}

AFGCharacterPlayer* Pioneer(UWorld& World) { return Cast<AFGCharacterPlayer>(World.GetFirstPlayerController()->GetPawn()); }

TMap<UClass*, int32> KindsIn(const AFGBlueprintProxy& Bundle)
{
	TMap<UClass*, int32> Parts;
	for (const AFGBuildable* One : Bundle.GetBuildables())
	{
		++Parts.FindOrAdd(One->GetClass());
	}
	for (const FBuildableClassLightweightIndices& One : Bundle.GetLightweightClassAndIndices())
	{
		Parts.FindOrAdd(One.BuildableClass) += One.Indices.Num();
	}
	return Parts;
}

TMap<UClass*, int32> Sum(const TArray<FInventoryStack>& Stacks)
{
	TMap<UClass*, int32> Items;
	for (const FInventoryStack& One : Stacks)
	{
		if (One.HasItems())
		{
			Items.FindOrAdd(One.Item.GetItemClass()) += One.NumItems;
		}
	}
	return Items;
}
}

int32 ACheckActor::CheckBundle(const FString& Name, const TCHAR* When, int32 Wanted)
{
	const AFGBlueprintProxy* Bundle = BundleCheck::Find(*GetWorld(), Name);
	const int32 Parts = Bundle != nullptr ? BundleCheck::CountIn(*Bundle) : -1;
	Expect(Parts == Wanted, FString::Printf(TEXT("%s %s: bundle holds %d parts of %d"), *Name, When, Parts, Wanted));
	return Parts;
}

// 건물 안의 벨트에 분배기를 끼워 옆으로 잇는다.
FBuildOutcome ACheckActor::CutBeltOf(const FString& Name)
{
	constexpr double Meters = 100.0;
	constexpr double Reach = 2.0;
	const auto Splice = [&]() -> TOptional<FSplice> {
		for (TActorIterator<AFGBuildableConveyorBelt> Belt(GetWorld()); Belt; ++Belt)
		{
			const AFGBlueprintProxy* Owner = Belt->GetBlueprintProxy();
			if (Owner == nullptr || Owner != BundleCheck::Find(*GetWorld(), Name) || Belt->IsActorBeingDestroyed())
			{
				continue;
			}
			for (const FSplice& One : LineAt(*Belt->GetConnection1()).Splices)
			{
				if (One.Belt.IsValid() && One.Belt->GetBlueprintProxy() == Owner)
				{
					return One;
				}
			}
		}
		return {};
	};
	FBuildOutcome Outcome;
	const TOptional<FSplice> Found = Splice();
	if (!Found)
	{
		Fail(FString::Printf(TEXT("%s: no belt of the building to cut"), *Name));
		return Outcome;
	}
	const LinkOutlet Out = Found->Outlet();
	const FVector Way(Out.OutX, Out.OutY, 0.0);
	const FVector From(Out.At.X, Out.At.Y, Out.At.Z);
	const FVector To = From + Way * Reach;
	const FTransform Site(Way.Rotation(), (To + Way * 2.0) * Meters);
	AFGBuildable* Taker = AFGBuildableSubsystem::Get(GetWorld())->BeginSpawnBuildable(Game.PartOf(Part::Splitter).Class, Site);
	Taker->FinishSpawning(Site);
	FMineLink Mine;
	TInlineComponentArray<UFGFactoryConnectionComponent*> Ports(Taker);
	for (UFGFactoryConnectionComponent* Port : Ports)
	{
		if (Port->GetDirection() == EFactoryConnectionDirection::FCD_INPUT)
		{
			Mine.Inlets.Add(Port);
		}
	}
	Mine.Fork = Found;
	Mine.Route.OutX = Mine.Route.IntoX = Way.X;
	Mine.Route.OutY = Mine.Route.IntoY = Way.Y;
	Mine.Route.Joints = {{From.X, From.Y, From.Z}, {To.X, To.Y, To.Z}};
	// 굽이가 없는 길.
	Mine.Route.Bend = Mine.Route.Joints.size();
	Mine.Share.Branches.emplace_back();
	Outcome = LinkMine(*GetWorld(), Game, Mine);
	const bool bKept = Outcome.Cuts.Num() == 1 && Outcome.Cuts[0].Before.IsValid() && Outcome.Cuts[0].After.IsValid() && Outcome.Cuts[0].Before->GetBlueprintProxy() != nullptr && Outcome.Cuts[0].Before->GetBlueprintProxy() == Outcome.Cuts[0].After->GetBlueprintProxy();
	Expect(Outcome.bSucceeded && bKept, FString::Printf(TEXT("%s: both halves of the cut belt stay in the bundle %s"), *Name, *Outcome.Problem));
	return Outcome;
}

void ACheckActor::StartBundles()
{
	const auto Ask = [this](const TCHAR* Name, Product Item, int32 LineCount, std::size_t Style, std::size_t Facade, int32 Storeys, std::initializer_list<RecipeKind> Boosted) {
		Request One;
		One.Item = Item;
		for (const RecipeKind Step : Boosted)
		{
			One = WithBoost(One, Step, true);
		}
		One.PerMinute = LineRateOf(One, Game.Catalog).value_or(0.0) * LineCount;
		One.Style = Style;
		One.Storeys = Storeys;
		One.Facade = Facade;
		Add(Name, One);
	};
	UnlockBoost();
	Ask(TEXT("bundle-storeys"), Product::Rotor, 2, 2, 4, 2, {RecipeKind::Rotor});
	Ask(TEXT("bundle-pipes"), Product::CoalPower, 2, 3, 2, 1, {});
	Ask(TEXT("bundle-pieces"), Product::IronPlate, 2, 0, 0, 1, {});
	Ask(TEXT("bundle-undone"), Product::IronPlate, 2, 0, 0, 1, {});
	Request Machines;
	Machines.WithBuilding = false;
	Machines.PerMinute = LineRateOf(Machines, Game.Catalog).value_or(0.0) * 2;
	Add(TEXT("bundle-machines"), Machines);
	Ask(TEXT("bundle-kept"), Product::IronPlate, 2, 0, 0, 1, {});
	FStation& Station = Stations.AddDefaulted_GetRef();
	Station.Name = TEXT("bundle-station");
	Station.Cars = 2;
	Station.Hall = {true, 1, 0, false, 2};
	Station.RailSite = FTransform(FRotator::ZeroRotator, FVector(-140000.0, -110000.0, 60000.0));
	Then(0.0, [this] {
		for (FFactory& Factory : Factories)
		{
			FBuildOutcome Outcome = Build(*GetWorld(), Game, Factory.Plan, Factory.Site, {}, Factory.Name);
			Factory.Built = MoveTemp(Outcome.Built);
			Expect(Outcome.bSucceeded, Factory.Name + TEXT(" built ") + Outcome.Problem);
		}
		// 설비 아래에 플레이어가 먼저 깔아 둔 토대.
		Plan Slab;
		for (int32 X = 0; X < Factories[4].Plan.DepthTiles; ++X)
		{
			for (int32 Y = 0; Y < Factories[4].Plan.WidthTiles; ++Y)
			{
				Slab.Placements.push_back({Part::Floor, {(X + 0.5) * TileMeters, (Y + 0.5) * TileMeters, 0.0}, Direction::Back});
			}
		}
		Expect(Build(*GetWorld(), Game, Slab, Factories[4].Site, {}).bSucceeded, TEXT("floor under the machines is built"));
		Stations[0].Rail = LayRail(Stations[0].Name + TEXT("-rail"), Stations[0].RailSite);
		PutYard(TEXT("bundle-yard"), {{2, false, false, true, 1}, 20, 0.0, 64.0, 14.0, 2, false, {true, 1, 0, false, 2}});
		AFGCharacterPlayer* Pioneer = BundleCheck::Pioneer(*GetWorld());
		Pioneer->SetCanBeDamaged(false);
		Pioneer->TeleportTo(Factories[0].Site.TransformPosition(FVector(300.0, 300.0, 250.0)), FRotator::ZeroRotator);
	});
	Then(0.0, [this] {
		const auto Lay = [this](const TCHAR* Name, const FTransform& Site, double Meters, int32 Tiles, bool bRail) {
			FRoad Way;
			Way.Place.Name = Name;
			Way.Place.Site = Site;
			Way.Layout.WidthTiles = Tiles;
			Way.Layout.Slices = RailSlices(Meters, 0.0, Tiles);
			Way.Layout.Levels.assign(Way.Layout.Slices.size() + 1, 0);
			Way.Place.Plan = std::get<Plan>(bRail ? MakeRail(Way.Layout, {true, false, 0, 12}, Game.Catalog) : MakeRoad(Way.Layout, {Tiles, false, false, true, 1}, Game.Catalog));
			const FBuildOutcome Outcome = Build(*GetWorld(), Game, Way.Place.Plan, Site, {}, Name);
			Way.Place.Built = Outcome.Built;
			Expect(Outcome.bSucceeded, Way.Place.Name + TEXT(" built ") + Outcome.Problem);
			Roads.Add(Way);
		};
		Lay(TEXT("bundle-road"), BundleCheck::RoadAt, 120.0, 2, false);
		Lay(TEXT("bundle-rail"), BundleCheck::RailAt, 240.0, 3, true);
	});
	Then(BundleCheck::SettleSeconds, [this] {
		BuildStation(Stations[0]);
		SplitTracks = -BundleCheck::CountTracks(*GetWorld());
		ForkFrom(BundleCheck::RailAt.TransformPosition(FVector(12800.0, 1600.0, 20.0)), 0.0, 90.0, true, TEXT("bundle-fork"), 12);
	});
	// 나뉜 원래 선로는 나눈 프레임이 끝나야 사라진다.
	Then(BundleCheck::SettleSeconds, [this] {
		if (Roads.Num() == 4)
		{
			SplitTracks += BundleCheck::CountTracks(*GetWorld());
			for (const FBuiltPart& Part : Roads[3].Place.Built)
			{
				SplitTracks -= Cast<AFGBuildableRailroadTrack>(Part.Actor.Get()) != nullptr ? 1 : 0;
			}
		}
		Expect(SplitTracks > 0, FString::Printf(TEXT("the branch splits %d tracks of the rail"), SplitTracks));
		for (const FFactory& Factory : Factories)
		{
			CheckBundle(Factory.Name, TEXT("built"), Factory.Built.Num());
		}
		// 플랫폼마다 딸린 선로 하나는 묶음 밖에 있다.
		CheckBundle(Stations[0].Name, TEXT("built"), Stations[0].Built.Num() - Stations[0].Cars - 1);
		CheckBundle(Yards[0].Name, TEXT("built"), Yards[0].Built.Num());
		Expect(Roads.Num() == 4, FString::Printf(TEXT("%d ways are built"), Roads.Num()));
		if (Roads.Num() == 4)
		{
			CheckBundle(Roads[1].Place.Name, TEXT("built"), Roads[1].Place.Built.Num());
			CheckBundle(Roads[2].Place.Name, TEXT("divided"), Roads[2].Place.Built.Num() + SplitTracks);
			CheckBundle(Roads[3].Place.Name, TEXT("built"), Roads[3].Place.Built.Num());
		}
		Remove(*GetWorld(), Factories[3].Built);
		CutLink = CutBeltOf(Factories[2].Name);
	});
	Then(BundleCheck::SettleSeconds, [this] {
		CheckBundle(Factories[2].Name, TEXT("cut"), Factories[2].Built.Num() + 1);
		Remove(*GetWorld(), CutLink.Built);
		Expect(RejoinBelts(*GetWorld(), Game, CutLink) == 0, TEXT("cut belt is joined again"));
	});
	Then(BundleCheck::SettleSeconds, [this] {
		CheckBundle(Factories[2].Name, TEXT("joined again"), Factories[2].Built.Num());
		CutBeltOf(Factories[2].Name);
	});
	Then(BundleCheck::SettleSeconds, [this] {
		const TArray<FBuiltPart>& Pieces = Factories[2].Built;
		const FBuiltPart* Wall = Pieces.FindByPredicate([](const FBuiltPart& One) { return !One.Actor.IsValid() && One.Class->GetName().Contains(TEXT("Wall")); });
		const FBuiltPart* Belt = Pieces.FindByPredicate([](const FBuiltPart& One) { return Cast<AFGBuildableConveyorBelt>(One.Actor.Get()) != nullptr; });
		Expect(Wall != nullptr && Belt != nullptr, TEXT("found two pieces to take away"));
		if (Wall != nullptr && Belt != nullptr)
		{
			Remove(*GetWorld(), {*Wall, *Belt});
		}
	});
	Then(BundleCheck::SettleSeconds, [this] {
		Expect(BundleCheck::Find(*GetWorld(), Factories[3].Name) == nullptr, TEXT("undone factory leaves no bundle"));
		// 둘을 치우고 하나를 둘로 나눴다.
		const int32 Left = CheckBundle(Factories[2].Name, TEXT("without two pieces"), Factories[2].Built.Num() - 1);
		const auto Note = [this](const FString& Name, const FTransform& Site, int32 Parts, const Plan* Paid) {
			const FVector At = Site.TransformPosition(FVector(300.0, 300.0, 250.0));
			Report(FString::Printf(TEXT("bundle %s %d %.0f %.0f %.0f"), *Name, Parts, At.X, At.Y, At.Z));
			for (const ItemAmount& One : Paid != nullptr ? TotalCost(*Paid, Game.Catalog, 0) : std::vector<ItemAmount>())
			{
				Report(FString::Printf(TEXT("paid %s %s %d"), *Name, *Game.Items[static_cast<int32>(One.Item)]->GetName(), One.Amount));
			}
		};
		for (int32 Index = 0; Index < 2; ++Index)
		{
			Note(Factories[Index].Name, Factories[Index].Site, Factories[Index].Built.Num(), &Factories[Index].Plan);
		}
		Note(Factories[2].Name, Factories[2].Site, Left, nullptr);
		const auto NoteAs = [this](const TCHAR* Word, const FFactory& One) {
			const FVector At = One.Site.TransformPosition(FVector(300.0, 300.0, 250.0));
			Report(FString::Printf(TEXT("%s %s %d %.0f %.0f %.0f"), Word, *One.Name, One.Built.Num(), At.X, At.Y, At.Z));
		};
		NoteAs(TEXT("kept"), Factories[5]);
		NoteAs(TEXT("machines"), Factories[4]);
		for (const ItemAmount& One : TotalCost(Factories[4].Plan, Game.Catalog, 0))
		{
			Report(FString::Printf(TEXT("paid %s %s %d"), *Factories[4].Name, *Game.Items[static_cast<int32>(One.Item)]->GetName(), One.Amount));
		}
		Note(Stations[0].Name, Stations[0].Site, Stations[0].Built.Num() - Stations[0].Cars - 1, &Stations[0].Plan);
		Note(Yards[0].Name, Yards[0].Site, Yards[0].Built.Num(), &Yards[0].Plan);
		const auto NoteWay = [this](const FRoad& Way, int32 Parts) {
			const RoadSlice& Last = Way.Layout.Slices.back();
			const FVector At = Way.Place.Site.TransformPosition(FVector(Last.X * 100.0, Last.Y * 100.0, 250.0));
			Report(FString::Printf(TEXT("way %s %d %.0f %.0f %.0f"), *Way.Place.Name, Parts, At.X, At.Y, At.Z));
			// 게임은 토막마다 반올림해 돌려주므로, 분기가 나눈 뒤의 토막으로 센다.
			Plan Standing = Way.Place.Plan;
			Standing.Tracks.clear();
			const AFGBlueprintProxy* Bundle = BundleCheck::Find(*GetWorld(), Way.Place.Name);
			for (TActorIterator<AFGBuildableRailroadTrack> Track(GetWorld()); Track; ++Track)
			{
				if (Bundle != nullptr && Track->GetBlueprintProxy() == Bundle)
				{
					Standing.Tracks.emplace_back().Length = Track->GetLength() / 100.0;
				}
			}
			for (const ItemAmount& One : TotalCost(Standing, Game.Catalog, 0))
			{
				Report(FString::Printf(TEXT("paid %s %s %d"), *Way.Place.Name, *Game.Items[static_cast<int32>(One.Item)]->GetName(), One.Amount));
			}
		};
		if (Roads.Num() == 4)
		{
			NoteWay(Roads[1], Roads[1].Place.Built.Num());
			NoteWay(Roads[3], Roads[3].Place.Built.Num());
			NoteWay(Roads[2], Roads[2].Place.Built.Num() + SplitTracks);
		}
		UFGSaveSession::Get(GetWorld())->SaveGame(BundleCheck::SaveName, FOnSaveGameComplete::CreateWeakLambda(this, [this](bool bSaved, const FText& Why, void*) { bWasSaved = bSaved; }), nullptr);
	});
	Then(10.0, [this] { Expect(bWasSaved, TEXT("game saved")); });
}

void ACheckActor::PickDismantle(const FString& Name)
{
	Then(0.0, [this] {
		const AFGBuildGun* Gun = BundleCheck::Pioneer(*GetWorld())->GetBuildGun();
		Report(FString::Printf(TEXT("  before the button: tool out %d, mode %s"), BundleCheck::Pioneer(*GetWorld())->IsBuildGunEquipped(), *GetNameSafe(Gun->GetCurrentBuildGunMode())));
		Play->OpenMenu();
		PlayInput::Actions().Dismantle();
	});
	Then(8.0, [this, Name] {
		AFGBuildGun* Gun = BundleCheck::Pioneer(*GetWorld())->GetBuildGun();
		const UFGBuildGunStateDismantle* State = Cast<UFGBuildGunStateDismantle>(Gun->GetCurrentState());
		const FClassProperty* Mode = FindFProperty<FClassProperty>(UFGBuildGunStateDismantle::StaticClass(), TEXT("mBlueprintDismantleMode"));
		const FClassProperty* Usual = FindFProperty<FClassProperty>(UFGBuildGunStateDismantle::StaticClass(), TEXT("mDefaultDismantleMode"));
		Expect(State != nullptr && Mode != nullptr, TEXT("dismantle tool is out"));
		if (State == nullptr || Mode == nullptr || Usual == nullptr)
		{
			return;
		}
		FirstMode = Cast<UClass>(Usual->GetObjectPropertyValue_InContainer(State));
		TArray<TSubclassOf<UFGBuildGunModeDescriptor>> Modes;
		State->GetSupportedBuildModes(Modes);
		for (const TSubclassOf<UFGBuildGunModeDescriptor>& One : Modes)
		{
			Report(TEXT("  dismantle mode ") + GetNameSafe(One));
		}
		Expect(Gun->GetCurrentBuildGunMode() == Mode->GetObjectPropertyValue_InContainer(State), FString::Printf(TEXT("%s: the button picks %s"), *Name, *GetNameSafe(Gun->GetCurrentBuildGunMode())));
	});
}

void ACheckActor::StartBundlesReloaded()
{
	struct FBundled
	{
		FString Name;
		int32 Parts = 0;
		FVector Stand = FVector::ZeroVector;
		TMap<FString, int32> Paid;
	};
	TArray<FBundled> Bundles;
	TArray<FBundled> Ways;
	TArray<FBundled> Bare;
	TArray<FBundled> Kept;
	const auto Read = [](const FString& Line, const TCHAR* Word, TArray<FBundled>& Found) {
		TArray<FString> Words;
		Line.ParseIntoArray(Words, TEXT(" "));
		if (Words.Num() == 6 && Words[0] == Word)
		{
			Found.Add({Words[1], FCString::Atoi(*Words[2]), FVector(FCString::Atod(*Words[3]), FCString::Atod(*Words[4]), FCString::Atod(*Words[5]))});
		}
		else if (Words.Num() == 4 && Words[0] == TEXT("paid") && !Found.IsEmpty() && Found.Last().Name == Words[1])
		{
			Found.Last().Paid.Add(Words[2], FCString::Atoi(*Words[3]));
		}
	};
	for (const FString& Line : Lines)
	{
		Read(Line, TEXT("bundle"), Bundles);
		Read(Line, TEXT("way"), Ways);
		Read(Line, TEXT("machines"), Bare);
		Read(Line, TEXT("kept"), Kept);
	}
	Expect(Bundles.Num() == 5, FString::Printf(TEXT("%d bundles were saved"), Bundles.Num()));
	Expect(Ways.Num() == 3, FString::Printf(TEXT("%d ways were saved"), Ways.Num()));
	Expect(Bare.Num() == 1 && Kept.Num() == 1, TEXT("the machines without a building and the last factory were saved"));
	Bundles.Append(Ways);
	Bundles.Append(Bare);
	Then(BundleCheck::SettleSeconds, [this, Bundles] {
		const AFGUnlockSubsystem* Unlocks = AFGUnlockSubsystem::Get(GetWorld());
		Expect(Unlocks != nullptr && !Unlocks->GetIsBlueprintsUnlocked(), TEXT("blueprints are still locked"));
		Play = GetWorld()->SpawnActor<APlayActor>();
		for (const FBundled& One : Bundles)
		{
			CheckBundle(One.Name, TEXT("reloaded"), One.Parts);
		}
	});
	for (const FBundled& One : Bundles)
	{
		Then(0.0, [this, One] {
			AFGCharacterPlayer* Pioneer = BundleCheck::Pioneer(*GetWorld());
			// 겨누는 동안에는 게임이 가벼운 부품의 임시 사본도 묶음에 넣는다.
			PartsBefore = BundleCheck::Standing(*GetWorld());
			if (const AFGBlueprintProxy* Bundle = BundleCheck::Find(*GetWorld(), One.Name))
			{
				for (const TPair<UClass*, int32>& Part : BundleCheck::KindsIn(*Bundle))
				{
					PartsBefore.FindOrAdd(Part.Key) -= Part.Value;
				}
				if (One.Name == TEXT("bundle-station"))
				{
					PartsBefore.FindOrAdd(Game.PlatformTrack.Class) = 0;
				}
				// 분기 제어기는 게임이 가지와 함께 치운다.
				for (TPair<UClass*, int32>& Part : PartsBefore)
				{
					Part.Value = One.Name == TEXT("bundle-fork") && Part.Key->IsChildOf<AFGBuildableRailroadSwitchControl>() ? 0 : Part.Value;
				}
			}
			Pioneer->SetCanBeDamaged(false);
			Pioneer->GetInventory()->Empty();
			Pioneer->GetInventory()->Resize(1000);
			Pioneer->TeleportTo(One.Stand, FRotator::ZeroRotator);
			Pioneer->GetController()->SetControlRotation(FRotator(-70.0, 45.0, 0.0));
			const AFGBlueprintProxy* Bundle = BundleCheck::Find(*GetWorld(), One.Name);
			if (One.Name == TEXT("bundle-machines") && Bundle != nullptr)
			{
				for (const AFGBuildable* Machine : Bundle->GetBuildables())
				{
					if (Machine->IsA<AFGBuildableManufacturer>())
					{
						const FVector At = Machine->GetActorLocation() + FVector(0.0, 0.0, 200.0);
						Pioneer->GetController()->SetControlRotation((At - Pioneer->GetActorLocation() - FVector(0.0, 0.0, 60.0)).Rotation());
						break;
					}
				}
			}
		});
		Then(2.0, [this] {
			AFGCharacterPlayer* Pioneer = BundleCheck::Pioneer(*GetWorld());
			// 해체 도구는 화면의 시점에서 겨눈다.
			Camera->SetActorLocationAndRotation(Pioneer->GetActorLocation() + FVector(0.0, 0.0, 60.0), Pioneer->GetControlRotation());
		});
		PickDismantle(One.Name);
		Then(0.0, [this, One] {
			AFGBuildGun* Gun = BundleCheck::Pioneer(*GetWorld())->GetBuildGun();
			const UFGBuildGunStateDismantle* State = Cast<UFGBuildGunStateDismantle>(Gun->GetCurrentState());
			const AActor* Aimed = State != nullptr ? State->GetSelectedActor() : nullptr;
			Expect(Aimed != nullptr && Aimed == BundleCheck::Find(*GetWorld(), One.Name), FString::Printf(TEXT("%s: %s selects %s through %s"), *One.Name, *GetNameSafe(Gun->GetCurrentBuildGunMode()), *GetNameSafe(Aimed), *GetNameSafe(Gun->GetHitResult().GetActor())));
			Gun->OnPrimaryFirePressed();
		});
		Then(BundleCheck::HoldSeconds, [this] { BundleCheck::Pioneer(*GetWorld())->GetBuildGun()->OnPrimaryFireReleased(); });
		Then(BundleCheck::SettleSeconds, [this, One] {
			const TMap<UClass*, int32> After = BundleCheck::Standing(*GetWorld());
			int32 Wrong = 0;
			for (const TPair<UClass*, int32>& Part : PartsBefore)
			{
				if (After.FindRef(Part.Key) != Part.Value)
				{
					Report(FString::Printf(TEXT("  %s leaves %d, wanted %d"), *Part.Key->GetName(), After.FindRef(Part.Key), Part.Value));
					++Wrong;
				}
			}
			Expect(Wrong == 0 && BundleCheck::Find(*GetWorld(), One.Name) == nullptr, FString::Printf(TEXT("%s: one click takes away exactly the building, %d kinds off"), *One.Name, Wrong));
			int32 Blind = 0;
			for (TActorIterator<AFGBuildableRailroadSignal> Signal(GetWorld()); Signal; ++Signal)
			{
				Blind += !Signal->IsActorBeingDestroyed() && !Signal->GetObservedBlock().IsValid() ? 1 : 0;
			}
			Expect(Blind == 0, FString::Printf(TEXT("%s: %d signals see no block"), *One.Name, Blind));
			TArray<FInventoryStack> Bag;
			BundleCheck::Pioneer(*GetWorld())->GetInventory()->GetInventoryStacks(Bag);
			const TMap<UClass*, int32> Got = BundleCheck::Sum(Bag);
			int32 Off = 0;
			for (const TPair<FString, int32>& Paid : One.Paid)
			{
				int32 Back = 0;
				for (const TPair<UClass*, int32>& Item : Got)
				{
					Back += Item.Key->GetName() == Paid.Key ? Item.Value : 0;
				}
				Off += Back != Paid.Value ? 1 : 0;
				if (Back != Paid.Value)
				{
					Report(FString::Printf(TEXT("  %s returns %d of %d"), *Paid.Key, Back, Paid.Value));
				}
			}
			Expect(Off == 0 && !Got.IsEmpty() && (One.Paid.IsEmpty() || Got.Num() == One.Paid.Num()), FString::Printf(TEXT("%s: bag got %d kinds of %d, %d differ"), *One.Name, Got.Num(), One.Paid.Num(), Off));
		});
	}
	// 도구를 넣었다가 다시 꺼내면 한 조각씩 해체하는 처음 방식이다.
	Then(0.0, [this, Kept] {
		AFGCharacterPlayer* Pioneer = BundleCheck::Pioneer(*GetWorld());
		Pioneer->ToggleBuildGun();
		if (!Kept.IsEmpty())
		{
			Pioneer->TeleportTo(Kept[0].Stand, FRotator::ZeroRotator);
			Pioneer->GetController()->SetControlRotation(FRotator(-70.0, 45.0, 0.0));
		}
	});
	Then(3.0, [this] {
		AFGCharacterPlayer* Pioneer = BundleCheck::Pioneer(*GetWorld());
		Camera->SetActorLocationAndRotation(Pioneer->GetActorLocation() + FVector(0.0, 0.0, 60.0), Pioneer->GetControlRotation());
		Expect(!Pioneer->IsBuildGunEquipped(), TEXT("dismantle tool is put away"));
		Pioneer->ToggleBuildGun();
	});
	Then(3.0, [this] { BundleCheck::Pioneer(*GetWorld())->GetBuildGun()->GotoDismantleState(); });
	Then(2.0, [this] {
		AFGBuildGun* Gun = BundleCheck::Pioneer(*GetWorld())->GetBuildGun();
		Expect(Gun->IsInState(EBuildGunState::BGS_DISMANTLE) && Gun->GetCurrentBuildGunMode() == FirstMode.Get(), FString::Printf(TEXT("dismantle tool comes back as %s, first %s"), *GetNameSafe(Gun->GetCurrentBuildGunMode()), *GetNameSafe(FirstMode.Get())));
		Gun->OnPrimaryFirePressed();
	});
	Then(BundleCheck::HoldSeconds, [this] { BundleCheck::Pioneer(*GetWorld())->GetBuildGun()->OnPrimaryFireReleased(); });
	Then(0.0, [this] { BundleCheck::Pioneer(*GetWorld())->ToggleBuildGun(); });
	Then(BundleCheck::SettleSeconds, [this, Kept] {
		if (!Kept.IsEmpty())
		{
			CheckBundle(Kept[0].Name, TEXT("one piece dismantled"), Kept[0].Parts - 1);
		}
	});
}
