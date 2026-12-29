#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableStorage.h"
#include "CheckActor.h"
#include "Core/SupplyPlan.h"
#include "EngineUtils.h"
#include "FGFactoryConnectionComponent.h"
#include "Game/MineFinder.h"
#include "FGRecipeManager.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Play/PlayActor.h"
#include "PlayInput.h"
#include "Ui/ArchitectHud.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace ChainCheck
{
const FVector SlabAt(-160000.0, -200000.0, 60000.0);
constexpr double SlabMeters = 700.0;
// 벨트가 건너가고 갈라질 자리.
constexpr double AheadMeters = 60.0;
constexpr double BesideMeters = 16.0;
constexpr double WarmSeconds = 3600.0;
constexpr double MeasureSeconds = 1800.0;
constexpr float SpeedUp = 4.0f;

struct FEnd
{
	TWeakObjectPtr<UFGFactoryConnectionComponent> Port;
	// 아직 보낼 곳이 없는 양이나 아직 채우지 못한 양.
	double Left = 0.0;
};

struct FEnds
{
	TArray<FEnd> Outlets;
	TArray<FEnd> Inlets;
};

// 두 입구가 나누어 쓰는 양의 반올림.
constexpr double Rounding = 0.01;
}

void ACheckActor::StartChain()
{
	using namespace ChainCheck;
	Ground(SlabAt - FVector(0.0, 0.0, 100.0), FVector(SlabMeters * 100.0, SlabMeters * 100.0, 200.0));
	APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	Pawn->SetCanBeDamaged(false);
	Pawn->TeleportTo(SlabAt + FVector(0.0, SlabMeters * 45.0, 200.0), FRotator::ZeroRotator);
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
		Play->HandleKey(EKeys::Escape, false);
		BuildChain();
	});
	Then(3.0, [this] { JoinChain(); });
}

void ACheckActor::BuildChain()
{
	using namespace ChainCheck;
	SupplyRequest Wanted;
	Wanted.Goals = {{Product::Motor, 5.0}};
	ChainGoal = Wanted.Goals[0].PerMinute;
	const SupplyPlan Supplies = PlanSupply(Wanted, Request(), Game.Catalog);
	for (const OutsideNeed& Need : Supplies.Outside)
	{
		OutsideItems.Add(Game.Items[static_cast<int32>(Need.Item)]);
		Report(FString::Printf(TEXT("  outside %s %.1f"), *UFGItemDescriptor::GetItemName(OutsideItems.Last()).ToString(), Need.PerMinute));
	}
	for (const SupplyFactory& One : Supplies.Factories)
	{
		for (int32 Copy = 0; Copy < One.Factories; ++Copy)
		{
			// 다른 공장의 물건을 받는 첫 공장만 앞마당을 둔다.
			Request Asked = One.Wanted;
			Asked.Entrance = Factories.IsEmpty() ? 1 : 0;
			Add(FString::Printf(TEXT("chain%d-item%02d"), Factories.Num(), static_cast<int32>(Asked.Item)), Asked);
		}
	}

	// 쓰는 공장이 앞에 온다 → 재료 공장은 자기를 쓰는 공장들보다 한 열 뒤에 선다.
	TArray<int32> Columns;
	for (const FFactory& Factory : Factories)
	{
		int32 Column = 0;
		for (int32 User = 0; User < Columns.Num(); ++User)
		{
			Column = Game.RawsOf(Factories[User].Request).Contains(Game.ProductOf(Factory.Request.Item)) ? FMath::Max(Column, Columns[User] + 1) : Column;
		}
		Columns.Add(Column);
	}
	double Front = 150.0;
	for (int32 Column = 0; Column <= FMath::Max(Columns); ++Column)
	{
		double Width = -BesideMeters;
		double Depth = 0.0;
		for (int32 Index = 0; Index < Factories.Num(); ++Index)
		{
			Width += Columns[Index] == Column ? Factories[Index].Plan.WidthTiles * TileMeters + BesideMeters : 0.0;
			Depth = Columns[Index] == Column ? FMath::Max(Depth, Factories[Index].Plan.DepthTiles * TileMeters) : Depth;
		}
		double Side = -Width / 2.0;
		for (int32 Index = 0; Index < Factories.Num(); ++Index)
		{
			FFactory& Factory = Factories[Index];
			if (Columns[Index] != Column)
			{
				continue;
			}
			Factory.Site = FTransform(SlabAt + FVector(Front - Factory.Plan.DepthTiles * TileMeters, Side, 0.1) * 100.0);
			Side += Factory.Plan.WidthTiles * TileMeters + BesideMeters;
			FBuildOutcome Outcome = Build(*GetWorld(), Game, Factory.Plan, Factory.Site, {});
			Factory.Built = MoveTemp(Outcome.Built);
			Expect(Outcome.bSucceeded, FString::Printf(TEXT("%s stands in column %d, makes %.1f %s"), *Factory.Name, Column, Factory.Plan.MaxPerMinute, *Outcome.Problem));
		}
		Front -= Depth + AheadMeters;
	}
}

void ACheckActor::JoinChain()
{
	using namespace ChainCheck;
	TMap<UClass*, FEnds> Items;
	for (const FFactory& Factory : Factories)
	{
		for (const FBuiltPart& Part : Factory.Built)
		{
			const AFGBuildableConveyorBelt* Belt = Cast<AFGBuildableConveyorBelt>(Part.Actor.Get());
			if (Belt != nullptr && !Belt->GetConnection0()->IsConnected())
			{
				const TSubclassOf<UFGItemDescriptor> Item = RawInto(Factory, *Belt);
				const int32 Raw = Game.RawsOf(Factory.Request).IndexOfByKey(Item);
				const int32 Same = Factory.Built.FilterByPredicate([&](const FBuiltPart& Other) {
					const AFGBuildableConveyorBelt* Beside = Cast<AFGBuildableConveyorBelt>(Other.Actor.Get());
					return Beside != nullptr && !Beside->GetConnection0()->IsConnected() && RawInto(Factory, *Beside) == Item;
				}).Num();
				Items.FindOrAdd(Item).Inlets.Add({Belt->GetConnection0(), Factory.Plan.Raws[Raw].PerMinute / Same});
			}
			if (Belt != nullptr && !Belt->GetConnection1()->IsConnected())
			{
				Items.FindOrAdd(Game.ProductOf(Factory.Request.Item)).Outlets.Add({Belt->GetConnection1(), FlowOf(*Belt->GetConnection1()).PerMinute});
			}
		}
	}
	int32 Links = 0;
	for (TPair<UClass*, FEnds>& One : Items)
	{
		FEnds& Ends = One.Value;
		if (Ends.Outlets.IsEmpty() || Ends.Inlets.IsEmpty())
		{
			continue;
		}
		const auto Across = [](const FEnd& A, const FEnd& B) { return A.Port->GetConnectorLocation().Y < B.Port->GetConnectorLocation().Y; };
		Ends.Outlets.Sort(Across);
		Ends.Inlets.Sort(Across);
		const FString Item = UFGItemDescriptor::GetItemName(One.Key).ToString();
		// 먼저 하나씩 짝짓고, 화면이 알려 주는 남는 양을 모자라는 입구에 보탠다.
		TArray<TPair<int32, int32>> Pairs;
		for (int32 Index = 0; Index < FMath::Min(Ends.Outlets.Num(), Ends.Inlets.Num()); ++Index)
		{
			Pairs.Add({Index, Index});
		}
		for (int32 Give = 0; Give < Ends.Outlets.Num(); ++Give)
		{
			for (int32 Take = 0; Take < Ends.Inlets.Num(); ++Take)
			{
				Pairs.AddUnique({Give, Take});
			}
		}
		for (const TPair<int32, int32>& Pair : Pairs)
		{
			FEnd& Source = Ends.Outlets[Pair.Key];
			FEnd& Target = Ends.Inlets[Pair.Value];
			if (Source.Left < Rounding || Target.Left < Rounding)
			{
				continue;
			}
			const TWeakObjectPtr<UFGFactoryConnectionComponent> Outlet = Source.Port;
			const TWeakObjectPtr<UFGFactoryConnectionComponent> Inlet = Target.Port;
			const double Sent = FMath::Min(Source.Left, Target.Left);
			Source.Left -= Sent;
			Target.Left -= Sent;
			const FVector From = Outlet->GetConnectorLocation();
			const FVector Into = Inlet->GetConnectorLocation();
			const FString Name = FString::Printf(TEXT("link %d %s"), ++Links, *Item);
			OpenWay(EMenuPage::Mine, 0.0, Name);
			Then(0.0, [this] { AimYaw = 180.0; });
			ClickWay(Name, From, false);
			Then(0.0, [this, Into] {
				AimYaw = 0.0;
				AimAt(Into);
			});
			Then(1.0, [this, Name, Outlet, Inlet] {
				const FHudState Hud = Play->HudState();
				const LinkRoute& Route = Play->MineCheck.Link.Route;
				double Top = 0.0;
				for (const Vector& Joint : Route.Joints)
				{
					Top = FMath::Max(Top, Joint.Z - Route.Joints.front().Z);
				}
				Expect(Hud.Placing == EPlacing::Ready, FString::Printf(TEXT("%s: %s, rises %.1f m, %s %s"), *Name, *Hud.Snap.ToString(), Top, *Hud.Reason.ToString(), *Hud.Advice.ToString()));
				Play->HandleMouse(EKeys::LeftMouseButton);
				Expect(!Play->RoadStart.IsSet() && Outlet.IsValid() && Inlet.IsValid() && SharesLine(*Outlet, *Inlet), Name + TEXT(" is joined"));
			});
			Then(1.0, [this, Name] { CheckChains(*Name); });
			CloseWay();
		}
	}
	Then(0.0, [this] {
		for (FFactory& Factory : Factories)
		{
			Supply(Factory);
			for (const FInlet& Inlet : Factory.Inlets)
			{
				Expect(OutsideItems.Contains(Inlet.Item), FString::Printf(TEXT("%s gets %s from outside"), *Factory.Name, *UFGItemDescriptor::GetItemName(Inlet.Item).ToString()));
			}
			Expect(&Factory == &Factories[0] ? !Factory.Outlets.IsEmpty() : Factory.Outlets.IsEmpty(), FString::Printf(TEXT("%s has %d open outlets"), *Factory.Name, Factory.Outlets.Num()));
		}
		// 조준하는 동안 되풀이하는 일이라, 큰 공장의 벨트 수로 늘려 셈해도 한 프레임의 몫을 넘지 않아야 한다.
		int32 Belts = 0;
		for (TActorIterator<AFGBuildableConveyorBelt> One(GetWorld()); One; ++One)
		{
			++Belts;
		}
		constexpr int32 Tries = 50;
		constexpr double ManyBelts = 3000.0;
		constexpr double FrameShare = 4.0;
		const TArray<FBeltBox> Long{{FTransform(SlabAt), FBox(FVector(-10000.0, -100.0, 300.0), FVector(10000.0, 100.0, 400.0))}};
		LinkRoute Through;
		const FVector Middle = SlabAt / 100.0;
		Through.Joints = {{Middle.X - 100.0, Middle.Y - 50.0, Middle.Z + 1.0}, {Middle.X + 100.0, Middle.Y + 50.0, Middle.Z + 1.0}};
		std::size_t Near = 0;
		const double Before = FPlatformTime::Seconds();
		int32 Hits = 0;
		for (int32 Try = 0; Try < Tries; ++Try)
		{
			Hits += HitsBelt(*GetWorld(), Long) ? 1 : 0;
			Near = HurdlesNear(*GetWorld(), Through, {}).size();
		}
		const double Milliseconds = (FPlatformTime::Seconds() - Before) * 1000.0 / Tries;
		const double Scaled = Milliseconds * FMath::Max(1.0, ManyBelts / FMath::Max(1, Belts));
		Expect(Near > 0 && Scaled < FrameShare, FString::Printf(TEXT("looking for crossed belts among %d takes %.3f ms, %.2f ms among %.0f, %d hits, %d spots"), Belts, Milliseconds, Scaled, ManyBelts, Hits, static_cast<int32>(Near)));
		SnapFrom(TEXT("chain"), SlabAt + FVector(6500.0, -6500.0, 2200.0), SlabAt + FVector(10300.0, -900.0, 200.0));
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), SpeedUp);
		Then(WarmSeconds, [this] {
			MeasuredFrom = GetWorld()->GetTimeSeconds();
			Factories[0].MadeBefore = MadeBy(Factories[0]);
		});
		Then(MeasureSeconds, [this] { MeasureChain(); });
	});
}

void ACheckActor::MeasureChain()
{
	const double Minutes = (GetWorld()->GetTimeSeconds() - MeasuredFrom) / 60.0;
	const double Rate = (MadeBy(Factories[0]) - Factories[0].MadeBefore) / Minutes;
	for (const FFactory& Factory : Factories)
	{
		int32 Machines = 0;
		int32 Idle = 0;
		double Busy = 0.0;
		for (const FBuiltPart& Part : Factory.Built)
		{
			if (const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Part.Actor.Get()))
			{
				++Machines;
				Busy += Machine->GetProductivity();
				Idle += Machine->GetProductivity() < 0.01f ? 1 : 0;
			}
		}
		Report(FString::Printf(TEXT("  %s: %d machines, %d idle, busy %.0f%%"), *Factory.Name, Machines, Idle, Busy * 100.0 / FMath::Max(1, Machines)));
	}
	Expect(FMath::Abs(Rate - ChainGoal) <= FMath::Max(ChainGoal * 0.03, 1.0 / Minutes), FString::Printf(TEXT("the last factory makes %.2f of %.2f from what the others give"), Rate, ChainGoal));
}
