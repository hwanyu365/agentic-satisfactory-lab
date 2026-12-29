#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildableStorage.h"
#include "CheckActor.h"
#include "Core/SupplyPlan.h"
#include "EngineUtils.h"
#include "FGInventoryComponent.h"
#include "FGPipeConnectionComponent.h"
#include "FGRecipeManager.h"
#include "FGWaterVolume.h"
#include "Game/PipeFinder.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Play/PlayActor.h"
#include "Ui/ArchitectHud.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace ReuseCheck
{
// 물이 있는 바다의 위쪽.
const FVector SlabAt(-51134.0, 292406.0, 60000.0);
constexpr double SlabMeters = 400.0;
constexpr double GapMeters = 32.0;
constexpr double ScrapPerMinute = 360.0;
// 추출기 두 대가 내는 양.
constexpr double NewWaterPerMinute = 240.0;
constexpr double LoadSeconds = 1800.0;
constexpr double WarmSeconds = 1800.0;
constexpr double MeasureSeconds = 1800.0;
constexpr double LookSeconds = 300.0;
constexpr double BlockSeconds = 900.0;
constexpr double PumpAside = 1500.0;
constexpr double PumpApart = 3000.0;
constexpr double Rounding = 0.01;
constexpr float SpeedUp = 4.0f;

struct FEnd
{
	TWeakObjectPtr<UFGPipeConnectionComponent> Port;
	double Left = 0.0;
};
}

void ACheckActor::StartReuse()
{
	using namespace ReuseCheck;
	Ground(SlabAt - FVector(0.0, 0.0, 100.0), FVector(SlabMeters * 100.0, SlabMeters * 100.0, 200.0));
	APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	Pawn->SetCanBeDamaged(false);
	Pawn->TeleportTo(SlabAt + FVector(0.0, SlabMeters * 45.0, 200.0), FRotator::ZeroRotator);
	Play = GetWorld()->SpawnActor<APlayActor>();
	Until(LoadSeconds, [this] { return static_cast<bool>(TActorIterator<AFGWaterVolume>(GetWorld())); }, [this] {
		Play->OpenMenu();
		AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
		TArray<FPart> Wanted = Play->Game.Parts;
		Wanted.Add(Play->Game.Miners[0]);
		Wanted.Add(Play->Game.PipePole);
		for (const FPart& One : Wanted)
		{
			if (One.IsValid() && !Manager->IsRecipeAvailable(One.Recipe))
			{
				Manager->AddAvailableRecipe(One.Recipe);
			}
		}
		Give(FullBag);
		Play->HandleKey(EKeys::Escape, false);
		BuildReuse();
	});
	Then(3.0, [this] { JoinReuse(); });
}

void ACheckActor::BuildReuse()
{
	using namespace ReuseCheck;
	SupplyRequest Wanted;
	Wanted.Goals = {{Product::AluminumScrap, ScrapPerMinute}};
	const SupplyPlan Supplies = PlanSupply(Wanted, Request(), Game.Catalog);
	for (const OutsideNeed& Need : Supplies.Outside)
	{
		const TSubclassOf<UFGItemDescriptor> Item = Game.Items[static_cast<int32>(Need.Item)];
		Report(FString::Printf(TEXT("  outside %s %.1f"), *UFGItemDescriptor::GetItemName(Item).ToString(), Need.PerMinute));
		Expect(Item != Game.ProductOf(Product::Water) || FMath::IsNearlyEqual(Need.PerMinute, NewWaterPerMinute, 0.1), TEXT("two pumps give the new water"));
	}
	for (const Product Item : {Product::AluminumScrap, Product::AluminaSolution})
	{
		for (const SupplyFactory& One : Supplies.Factories)
		{
			if (One.Wanted.Item == Item && One.Factories == 1)
			{
				Add(Item == Product::AluminumScrap ? TEXT("scrap") : TEXT("solution"), One.Wanted);
			}
		}
	}
	if (Factories.Num() != 2)
	{
		Fail(FString::Printf(TEXT("the plan has %d of the two factories"), Factories.Num()));
		return;
	}
	FFactory& Scrap = Factories[0];
	FFactory& Solution = Factories[1];
	const double Depth = Solution.Plan.DepthTiles * TileMeters;
	const double Width = Solution.Plan.WidthTiles * TileMeters;
	// 서로 반대로 나란히 놓아야 물이 돌아갈 길이 있다.
	Solution.Site = FTransform(SlabAt + FVector(0.0, 0.0, 10.0));
	Scrap.Site = FTransform(FRotator(0.0, 180.0, 0.0), SlabAt + FVector(Depth * 100.0, (Width + GapMeters + Scrap.Plan.WidthTiles * TileMeters) * 100.0, 10.0));
	BuildAll();
}

void ACheckActor::JoinReuse()
{
	using namespace ReuseCheck;
	if (Factories.Num() != 2)
	{
		return;
	}
	const auto EndsOf = [this](TArray<FPipeInlet>& Pipes, bool bNearFirst) {
		TArray<FEnd> Ends;
		for (const FPipeInlet& One : Pipes)
		{
			Ends.Add({One.Port, One.PerMinute});
			Report(FString::Printf(TEXT("  pipe %s %.1f"), *UFGItemDescriptor::GetItemName(One.Item).ToString(), One.PerMinute));
		}
		// 시험이 유체를 붓고 빼지 않는다.
		Pipes.Reset();
		// 안쪽부터 짝지어야 돌아가는 길이 겹치지 않는다.
		Ends.Sort([bNearFirst](const FEnd& A, const FEnd& B) { return (A.Port->GetConnectorLocation().Y < B.Port->GetConnectorLocation().Y) == bNearFirst; });
		return Ends;
	};
	TArray<FEnd> SolutionOut = EndsOf(Factories[1].Drains, false);
	TArray<FEnd> SolutionIn = EndsOf(Factories[0].Pipes, true);
	TArray<FEnd> WaterOut = EndsOf(Factories[0].Drains, true);
	TArray<FEnd> WaterIn = EndsOf(Factories[1].Pipes, false);
	if (SolutionOut.IsEmpty() || SolutionIn.IsEmpty() || WaterOut.IsEmpty() || WaterIn.IsEmpty())
	{
		Fail(TEXT("a factory has no pipe to join"));
		return;
	}
	int32 Links = 0;
	const auto Join = [this, &Links](const FString& Item, const FVector& From, const FVector& Normal, const FVector& Into, const FVector& IntoNormal, const FString& Advice) {
		const FString Name = FString::Printf(TEXT("pipe %d %s"), ++Links, *Item);
		OpenWay(EMenuPage::Mine, 0.0, Name);
		Then(0.0, [this, Normal] { AimYaw = (-Normal).Rotation().Yaw; });
		ClickWay(Name, From, false);
		Then(0.0, [this, IntoNormal] { AimYaw = (-IntoNormal).Rotation().Yaw; });
		SplicePipe(Name, Into, TEXT("분당"), Advice);
		CloseWay();
	};
	const auto JoinAll = [&Join](const TCHAR* Item, TArray<FEnd>& Outlets, TArray<FEnd>& Inlets) {
		TArray<TPair<int32, int32>> Pairs;
		for (int32 Index = 0; Index < FMath::Min(Outlets.Num(), Inlets.Num()); ++Index)
		{
			Pairs.Add({Index, Index});
		}
		for (int32 Give = 0; Give < Outlets.Num(); ++Give)
		{
			for (int32 Take = 0; Take < Inlets.Num(); ++Take)
			{
				Pairs.AddUnique({Give, Take});
			}
		}
		for (const TPair<int32, int32>& Pair : Pairs)
		{
			FEnd& Source = Outlets[Pair.Key];
			FEnd& Target = Inlets[Pair.Value];
			const double Sent = FMath::Min(Source.Left, Target.Left);
			if (Sent < Rounding)
			{
				continue;
			}
			Source.Left -= Sent;
			Target.Left -= Sent;
			Join(Item, Source.Port->GetConnectorLocation(), Source.Port->GetConnectorNormal(), Target.Port->GetConnectorLocation(), Target.Port->GetConnectorNormal(), TEXT(""));
		}
	};
	JoinAll(TEXT("solution"), SolutionOut, SolutionIn);
	JoinAll(TEXT("used water"), WaterOut, WaterIn);

	const UFGPipeConnectionComponent& Last = *WaterIn.Last().Port;
	// 돌아오는 물의 반대쪽으로 늘어놓아야 파이프가 서로 가로지르지 않는다.
	const double Apart = FVector::CrossProduct(FVector::UpVector, Last.GetConnectorNormal()).Y < 0.0 ? 1.0 : -1.0;
	UFGPipeConnectionComponent* Pump = PumpBelow(Last, 0.0, PumpAside * Apart);
	UFGPipeConnectionComponent* Second = PumpBelow(Last, 0.0, (PumpAside + PumpApart) * Apart);
	UFGPipeConnectionComponent* Third = PumpBelow(Last, 0.0, (PumpAside + PumpApart * 2.0) * Apart);
	if (Pump == nullptr || Second == nullptr || Third == nullptr)
	{
		return;
	}
	const FVector PumpAt = Pump->GetConnectorLocation();
	const FVector PumpNormal = Pump->GetConnectorNormal();
	for (int32 Index = WaterIn.Num() - 1; Index >= 0; --Index)
	{
		const UFGPipeConnectionComponent& Port = *WaterIn[Index].Port;
		Join(TEXT("new water"), PumpAt, PumpNormal, Port.GetConnectorLocation(), Port.GetConnectorNormal(), TEXT(""));
	}
	const FVector LastAt = Last.GetConnectorLocation();
	const FVector LastNormal = Last.GetConnectorNormal();
	Join(TEXT("second water"), Second->GetConnectorLocation(), Second->GetConnectorNormal(), LastAt, LastNormal, TEXT(""));
	OpenWay(EMenuPage::Mine, 0.0, TEXT("spare water"));
	Then(0.0, [this, PumpNormal] { AimYaw = (-PumpNormal).Rotation().Yaw; });
	ClickWay(TEXT("spare water"), Third->GetConnectorLocation(), false);
	Then(0.0, [this, LastNormal] { AimYaw = (-LastNormal).Rotation().Yaw; });
	Then(0.0, [this, LastAt] { AimAt(LastAt); });
	Then(1.0, [this] {
		const FHudState Hud = Play->HudState();
		Expect(Hud.Placing == EPlacing::Ready && Hud.Advice.ToString().Contains(TEXT("공장이 멈출 수 있습니다")), FString::Printf(TEXT("spare water shows %s, %s"), *Hud.Advice.ToString(), *Hud.Reason.ToString()));
	});
	CloseWay();
	const TWeakObjectPtr<UFGPipeConnectionComponent> Mouth = Pump;
	Then(0.0, [this, Mouth] {
		const FPipeSide Side = SideOf(*Mouth, Play->Game.PipeLift);
		const FPipeSupply Supply = SupplyOf(Side);
		Expect(Supply.Items.Num() == 1 && FMath::IsNearlyEqual(Supply.Made, Supply.Used, 0.1), FString::Printf(TEXT("%d outlets give %.1f, %d inlets use %.1f"), Side.Makers.Num(), Supply.Made, Side.Takers.Num(), Supply.Used));
	});
	SnapFrom(TEXT("reuse"), SlabAt + FVector(-9000.0, 4000.0, 6000.0), SlabAt + FVector(1000.0, 4000.0, 0.0));
	const auto Watch = [this](double Seconds) {
		for (double At = 0.0; At < Seconds; At += LookSeconds)
		{
			Then(LookSeconds, [this] { EmptyBoxes(); });
		}
	};
	const auto Measure = [this, Watch](const TCHAR* When) {
		Then(0.0, [this] {
			EmptyBoxes();
			Carried = 0.0;
			MeasuredFrom = GetWorld()->GetTimeSeconds();
		});
		Watch(MeasureSeconds);
		Then(0.0, [this, When] {
			ReportStocks();
			const double Rate = Carried * 60.0 / (GetWorld()->GetTimeSeconds() - MeasuredFrom);
			Expect(FMath::Abs(Rate - ScrapPerMinute) <= ScrapPerMinute * 0.03, FString::Printf(TEXT("scrap runs at %.1f of %.1f %s"), Rate, ScrapPerMinute, When));
		});
	};
	Then(0.0, [this] { UGameplayStatics::SetGlobalTimeDilation(GetWorld(), SpeedUp); });
	Watch(WarmSeconds);
	Measure(TEXT("on its own water"));
	Then(0.0, [this] {
		for (const TWeakObjectPtr<AFGBuildableStorage>& Box : Factories[0].Outlets)
		{
			UFGInventoryComponent* Held = Box->GetStorageInventory();
			for (int32 Slot = 0; Slot < Held->GetSizeLinear(); ++Slot)
			{
				Held->AddStackToIndex(Slot, FInventoryStack(UFGItemDescriptor::GetStackSize(Game.ProductOf(Product::AluminumScrap)), Game.ProductOf(Product::AluminumScrap)), true);
			}
		}
	});
	Then(BlockSeconds, [this] {
		const bool bRuns = Factories[0].Built.ContainsByPredicate([](const FBuiltPart& Part) {
			const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Part.Actor.Get());
			return Machine != nullptr && Machine->IsProducing();
		});
		Expect(!bRuns, TEXT("scrap stands while its box is full"));
		EmptyBoxes();
	});
	Watch(LookSeconds);
	Measure(TEXT("after its box was full"));
}

void ACheckActor::EmptyBoxes()
{
	for (int32 Index = 0; Index < Factories.Num(); ++Index)
	{
		Carried += Index == 0 ? MadeBy(Factories[Index]) : 0;
		for (const TWeakObjectPtr<AFGBuildableStorage>& Box : Factories[Index].Outlets)
		{
			Box->GetStorageInventory()->Empty();
		}
	}
}

void ACheckActor::ReportStocks()
{
	for (const FFactory& Factory : Factories)
	{
		for (const FBuiltPart& Part : Factory.Built)
		{
			const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Part.Actor.Get());
			if (Machine == nullptr)
			{
				continue;
			}
			FString Line = FString::Printf(TEXT("  %.0f s %s running %d power %d in"), GetWorld()->GetTimeSeconds(), *Factory.Name, Machine->IsProducing(), Machine->HasPower());
			for (const UFGInventoryComponent* Stock : {Machine->GetInputInventory(), Machine->GetOutputInventory()})
			{
				TArray<FInventoryStack> Stacks;
				Stock->GetInventoryStacks(Stacks);
				for (const FInventoryStack& One : Stacks)
				{
					Line += FString::Printf(TEXT(" %s %d"), *UFGItemDescriptor::GetItemName(One.Item.GetItemClass()).ToString(), One.NumItems);
				}
				Line += Stock == Machine->GetInputInventory() ? TEXT(" out") : TEXT("");
			}
			Report(Line);
		}
	}
}
