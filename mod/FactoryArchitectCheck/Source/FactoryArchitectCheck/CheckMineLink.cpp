#include "Algo/AnyOf.h"
#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableConveyorLift.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildablePole.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "Buildables/FGBuildableStorage.h"
#include "Buildables/FGBuildablePowerPole.h"
#include "Buildables/FGBuildableWire.h"
#include "CheckActor.h"
#include "EngineUtils.h"
#include "FGBuildableSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGFactoryConnectionComponent.h"
#include "FGInventoryComponent.h"
#include "FGPowerConnectionComponent.h"
#include "FGRecipeManager.h"
#include "FGSaveSession.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Play/PlayActor.h"
#include "PlayInput.h"
#include "Resources/FGResourceNode.h"
#include "Ui/ArchitectHud.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace MineCheck
{
const FVector IronAt(-47534.0, 289606.0, -2526.0);
const FVector OtherIronAt(-50101.0, 284478.0, -2614.0);
const FVector StoneAt(-41301.0, 288558.0, -2545.0);
// 광맥의 이쪽 둘레가 평평하다.
constexpr double Heading = 195.0;
// 옆으로 비켜 있어야 벨트가 굽는다.
const FVector InletFrom = IronAt + FVector(-3600.0, 2800.0, 0.0);
constexpr double WarmSeconds = 200.0;
constexpr double MeasureSeconds = 240.0;
// 화면을 그리지 않는 게임은 시간이 빨리 가서, 땅을 불러오는 데 게임 시간이 더 든다.
constexpr double LoadSeconds = 1800.0;
const FVector WaitAt = IronAt + FVector(0.0, -1500.0, 500.0);
const TCHAR* const SiteFile = TEXT("mine-site.txt");

AFGResourceNode* NodeAt(UWorld& World, const FVector& At) { return NodeNear(World, At, 500.0); }

UFGFactoryConnectionComponent* PortOf(const AActor& Building, EFactoryConnectionDirection Way, int32 Skip = 0)
{
	TInlineComponentArray<UFGFactoryConnectionComponent*> Ports(&Building);
	for (UFGFactoryConnectionComponent* Port : Ports)
	{
		if (Port->GetDirection() == Way && Skip-- == 0)
		{
			return Port;
		}
	}
	return nullptr;
}

bool HasGround(const UWorld& World)
{
	for (const FVector& At : {IronAt, OtherIronAt, StoneAt, IronAt + FVector(-9000.0, 0.0, 0.0)})
	{
		FHitResult Hit;
		if (!World.LineTraceSingleByObjectType(Hit, At + FVector(300.0, 300.0, 1500.0), At + FVector(300.0, 300.0, -500.0), FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			return false;
		}
	}
	return true;
}

Request IronPlates(const Catalog& Known)
{
	Request One;
	One.Item = Product::IronPlate;
	One.Storeys = 2;
	One.PerMinute = 2.0 * LineRateOf(One, Known).value_or(0.0);
	return One;
}
}

// 광맥 옆 땅에 공장을 짓고, 시험용 상자가 물고 있는 입구를 비운다.
void ACheckActor::BuildAtMine()
{
	using namespace MineCheck;
	Add(TEXT("mined-plates"), IronPlates(Game.Catalog));
	FFactory& Factory = Factories[0];
	const Connection* Inlet = nullptr;
	for (const Connection& Link : Factory.Plan.Connections)
	{
		Inlet = Link.Kind == Part::Belt && !Link.From.Placement ? &Link : Inlet;
	}
	if (Inlet == nullptr)
	{
		Fail(TEXT("no inlet in the plan"));
		return;
	}
	const FRotator Turn(0.0, Heading, 0.0);
	const FVector Local(Inlet->From.Position.X * 100.0, Inlet->From.Position.Y * 100.0, 0.0);
	FVector Corner = InletFrom - Turn.RotateVector(Local);
	double Top = -MAX_dbl;
	for (double X = 0.0; X <= Factory.Plan.DepthTiles * TileMeters; X += TileMeters / 2.0)
	{
		for (double Y = 0.0; Y <= Factory.Plan.WidthTiles * TileMeters; Y += TileMeters / 2.0)
		{
			const FVector Point = Corner + Turn.RotateVector(FVector(X, Y, 0.0) * 100.0);
			FHitResult Hit;
			if (GetWorld()->LineTraceSingleByObjectType(Hit, Point + FVector(0, 0, 4000), Point - FVector(0, 0, 4000), FCollisionObjectQueryParams(ECC_WorldStatic)))
			{
				Top = FMath::Max(Top, Hit.Location.Z);
			}
		}
	}
	Corner.Z = Top;
	Expect(FMath::Abs(Top - IronAt.Z) < 1000.0, FString::Printf(TEXT("factory stands %.1f m above the node"), (Top - IronAt.Z) / 100.0));
	Factory.Site = FTransform(Turn, Corner);
	FFileHelper::SaveStringToFile(Corner.ToString(), *(Folder / SiteFile));
	BuildAll();
	for (const FInlet& One : Factory.Inlets)
	{
		UFGFactoryConnectionComponent* Port = PortOf(*One.Box, EFactoryConnectionDirection::FCD_OUTPUT);
		MineInlet = Port->IsConnected() ? Port->GetConnection() : nullptr;
		MineInlets.Add(MineInlet);
		Port->ClearConnection();
		One.Box->Destroy();
	}
	Expect(Factory.Inlets.Num() == 2 && MineInlet.IsValid(), FString::Printf(TEXT("%d empty inlets"), Factory.Inlets.Num()));
	Factory.Inlets.Reset();
}

bool ACheckActor::AreJoined(int32 Wanted) const
{
	int32 Joined = 0;
	for (const TWeakObjectPtr<UFGFactoryConnectionComponent>& One : MineInlets)
	{
		Joined += One.IsValid() && One->IsConnected() ? 1 : 0;
	}
	return Joined == Wanted;
}

void ACheckActor::PutBarrier(const FVector& Center)
{
	Plan One;
	Placement Floor;
	Floor.Kind = Part::Floor;
	One.Placements.push_back(Floor);
	Loose = Build(*GetWorld(), Game, One, FTransform(FRotator(0.0, MineCheck::Heading, 0.0), Center), {}).Built;
	Expect(Loose.Num() == 1, TEXT("barrier stands"));
}

void ACheckActor::StartMine()
{
	using namespace MineCheck;
	AimYaw = Heading;
	APawn* Pawn = GetWorld()->GetFirstPlayerController()->GetPawn();
	Pawn->SetCanBeDamaged(false);
	Pawn->TeleportTo(WaitAt, FRotator::ZeroRotator);
	Play = GetWorld()->SpawnActor<APlayActor>();
	Until(LoadSeconds, [this] {
		// 땅이 없는 동안에는 떨어진다.
		GetWorld()->GetFirstPlayerController()->GetPawn()->TeleportTo(WaitAt, FRotator::ZeroRotator);
		return HasGround(*GetWorld());
	}, [this] {
		Expect(HasGround(*GetWorld()), TEXT("ground is loaded"));
		Play->OpenMenu();
		PlayInput::Actions().PickPage(EMenuPage::Mine);
		if (!Play->Game.Catalog.Miners[0].Unlocked)
		{
			const FMenuState Menu = Play->MenuState();
			const FString Told = (Menu.RoadBlocked.IsEmpty() ? Menu.DesignNote : Menu.RoadBlocked).ToString();
			Expect(Told.Contains(Menu.RoadBlocked.IsEmpty() ? TEXT("채굴기") : TEXT("벨트")), TEXT("locked miner: ") + Told);
		}
		AFGRecipeManager* Manager = AFGRecipeManager::Get(GetWorld());
		TArray<FPart> Wanted = Play->Game.Parts;
		Wanted.Add(Play->Game.Miners[0]);
		Wanted.Add(Play->Game.Miners[1]);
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
		BuildAtMine();
	});
	Then(3.0, [this] { CheckLinking(); });
}

void ACheckActor::CheckLinking()
{
	using namespace MineCheck;
	if (!MineInlet.IsValid())
	{
		return;
	}
	const FVector Inlet = MineInlet->GetConnectorLocation();
	OpenWay(EMenuPage::Mine, 0.0, TEXT("mine"));
	RefuseWay(TEXT("no node here"), IronAt + FVector(0.0, -2500.0, 0.0), TEXT(""));
	ClickWay(TEXT("stone"), StoneAt, false);
	RefuseWay(TEXT("stone into a smelter"), Inlet, TEXT("쓰지 않는 재료"));
	Then(0.0, [this] {
		Play->HandleMouse(EKeys::RightMouseButton);
		Expect(!Play->RoadStart.IsSet() && Play->Mode == APlayActor::EMode::Road, TEXT("right click picks the node again"));
	});
	ClickWay(TEXT("iron"), IronAt, false);
	RefuseWay(TEXT("no inlet here"), IronAt + FVector(0.0, -2500.0, 0.0), TEXT(""));
	Then(0.0, [this] { Give(0); });
	RefuseWay(TEXT("mine without materials"), Inlet, TEXT("개"));
	Then(0.0, [this] {
		Give(FullBag);
		// 땅을 재는 자리와 겹치지 않는 첫 벨트의 한가운데 근처.
		constexpr double Share = 0.56;
		const std::vector<LinkBelt> Belts = BeltsOf(Play->MineCheck.Link.Route);
		if (Belts.empty())
		{
			Fail(TEXT("no belts are planned"));
			return;
		}
		MineMiddle = PointOn(Belts.front(), Share);
		// 낮은 배선과 승강기가 모두 지나는 입구 바로 앞.
		PutBarrier(MineInlet->GetConnectorLocation() + MineInlet->GetConnectorNormal() * 550.0 + FVector(0.0, 0.0, 50.0));
	});
	RefuseWay(TEXT("belt in the way"), Inlet, TEXT("벨트가 지나는 자리"));
	Then(0.0, [this] { Remove(*GetWorld(), Loose); });
	// 땅을 재는 자리 사이에 들어가는 얇은 벽.
	Then(4.0, [this] { Cliff = Ground(MineMiddle, FVector(20.0, 3000.0, 3000.0)); });
	RefuseWay(TEXT("rock in the way"), Inlet, TEXT("바위나 절벽"));
	Then(0.0, [this] {
		Cliff->Destroy();
		PutBarrier(IronAt + FVector(0.0, 0.0, 700.0));
	});
	RefuseWay(TEXT("miner in the way"), Inlet, TEXT("채굴기가 놓일 자리"));
	Then(0.0, [this] { Remove(*GetWorld(), Loose); });
	Then(4.0, [this, Inlet] { AimAt(Inlet); });
	BreakBuild(TEXT("mine"), false);
	Then(0.0, [this] { Expect(!NodeAt(*GetWorld(), IronAt)->IsOccupied() && AreJoined(0), TEXT("node and inlets are free after a broken build")); });

	// 어느 옆으로 놓아도 낮은 배선이 굽는 자리를 막는다. 승강기의 자리는 비워 둔다.
	OpenWay(EMenuPage::Mine, 0.0, TEXT("raised mine"));
	ClickWay(TEXT("iron"), IronAt, false);
	Then(0.0, [this, Inlet] { AimAt(Inlet); });
	Then(1.0, [this] {
		const LinkShare& Share = Play->MineCheck.Link.Share;
		if (Share.Branches.size() != 2 || !Share.Branches.front().Splitter)
		{
			Fail(TEXT("mine is not shared"));
			return;
		}
		Expect(Share.Rise == 0.0, TEXT("low wiring comes first"));
		ReportPlanning();
		// 분배기를 해제하지 않은 상태.
		auto bSplitter = Play->Game.Catalog.Unlocked[SlotOf(0, Part::Splitter)];
		bSplitter = false;
		Play->PlanMine();
		Expect(Play->MineCheck.Link.Inlets.Num() == 1 && Play->MineCheck.Need && FMath::IsNearlyEqual(*Play->MineCheck.Need, 30.0, 0.01), TEXT("one inlet without splitters"));
		bSplitter = true;
		Play->PlanMine();
		PutBarrier(MineInlet->GetConnectorLocation() + MineInlet->GetConnectorNormal() * 950.0 + FVector(0.0, 0.0, 50.0));
	});
	Then(1.0, [this, Inlet] { AimAt(Inlet); });
	Then(1.0, [this] {
		const LinkShare& Share = Play->MineCheck.Link.Share;
		Expect(Play->HudState().Placing == EPlacing::Ready && Share.Branches.size() == 2 && Share.Rise == ShareRise, FString::Printf(TEXT("raised wiring passes the barrier, %d inlets, rise %.0f: %s"), static_cast<int32>(Share.Branches.size()), Share.Rise, *Play->HudState().Reason.ToString()));
		// 후보를 하나씩 나누어 보아도 같은 배선에 닿고, 그동안에는 앞에서 찾은 것을 보인다.
		const Vector Entry = Share.Entry.At;
		int32 Turns = 0;
		int32 Hidden = 0;
		do
		{
			Play->PlanMine(0.0);
			++Turns;
			Hidden += Play->HudState().Placing == EPlacing::Ready && Play->MineCheck.Link.Share.Rise == ShareRise ? 0 : 1;
		} while (Play->MineSearch.Next > 0 && Turns < 100);
		const Vector& Again = Play->MineCheck.Link.Share.Entry.At;
		Expect(Turns > 1 && Play->MineSearch.Next == 0 && Hidden == 0 && Again.X == Entry.X && Again.Y == Entry.Y && Again.Z == Entry.Z, FString::Printf(TEXT("sliced search ends alike after %d turns, hidden %d"), Turns, Hidden));
		Play->MineCheck = {};
		Play->PlanMine(0.0);
		Expect(!Play->MineCheck.Inlet.IsValid() && Play->MineSearch.Next > 0 && Play->HudState().Placing != EPlacing::Blocked, TEXT("unfinished search shows no wiring"));
		StoodParts = TSet<AFGBuildable*>(AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef());
		Play->HandleMouse(EKeys::LeftMouseButton);
		Expect(AreJoined(2), TEXT("raised wiring joins both inlets"));
		int32 Lifts = 0;
		int32 Joints = 0;
		int32 Askew = 0;
		for (AFGBuildable* One : AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef())
		{
			if (!StoodParts.Contains(One))
			{
				Lifts += One->IsA<AFGBuildableConveyorLift>() ? 1 : 0;
				TInlineComponentArray<UFGFactoryConnectionComponent*> Ports(One);
				for (const UFGFactoryConnectionComponent* Port : Ports)
				{
					if (const UFGFactoryConnectionComponent* Other = Port->GetConnection())
					{
						++Joints;
						Askew += FVector::DotProduct(Port->GetConnectorNormal().GetSafeNormal2D(), Other->GetConnectorNormal().GetSafeNormal2D()) > -0.99 ? 1 : 0;
					}
				}
				Loose.Add({One, One->GetClass(), One->GetBuiltWithRecipe(), One->GetActorTransform()});
			}
		}
		Expect(Lifts == 2, FString::Printf(TEXT("%d lifts come down"), Lifts));
		Expect(Joints > 0 && Askew == 0, FString::Printf(TEXT("raised wiring has %d joints, %d askew"), Joints, Askew));
	});
	Then(1.0, [this] {
		CheckChains(TEXT("raised"));
		Remove(*GetWorld(), Loose);
	});
	Then(4.0, [this] { Expect(AreJoined(0) && !NodeAt(*GetWorld(), IronAt)->IsOccupied(), TEXT("raised wiring is removed")); });
	// 건물은 없고 땅만 낮은 배선에 닿을 만큼 높은 자리.
	ClickWay(TEXT("iron"), IronAt, false);
	Then(0.0, [this, Inlet] {
		Cliff = Ground(MineInlet->GetConnectorLocation() + MineInlet->GetConnectorNormal() * 950.0 - FVector(0.0, 0.0, 80.0), FVector(400.0, 400.0, 100.0));
		AimAt(Inlet);
	});
	Then(1.0, [this] {
		const LinkShare& Share = Play->MineCheck.Link.Share;
		Expect(Play->HudState().Placing == EPlacing::Ready && Share.Branches.size() == 2 && Share.Rise == ShareRise, FString::Printf(TEXT("raised wiring passes high ground, %d inlets, rise %.0f"), static_cast<int32>(Share.Branches.size()), Share.Rise));
		Cliff->Destroy();
	});
	CloseWay();

	OpenWay(EMenuPage::Mine, 0.0, TEXT("mine again"));
	Snap(TEXT("mine node"), [this] { AimAt(IronAt, 2500.0); });
	ClickWay(TEXT("iron"), IronAt, false);
	Snap(TEXT("mine far preview"), [this, Inlet] { AimAt(Inlet, 6000.0); });
	Then(0.0, [this, Inlet] { AimAt(Inlet); });
	Then(1.0, [this] {
		const FHudState Hud = Play->HudState();
		Expect(Hud.Snap.ToString() == TEXT("분당 60개 · 입구 2곳") && Hud.Title.ToString().Contains(TEXT("Mk.2")), FString::Printf(TEXT("shows %s, %s, %s"), *Hud.Title.ToString(), *Hud.Snap.ToString(), *Hud.Advice.ToString()));
		Expect(Play->MineCheck.Link.Poles.Num() > 0, FString::Printf(TEXT("%d belt poles, %d joints"), Play->MineCheck.Link.Poles.Num(), static_cast<int32>(Play->MineCheck.Link.Route.Joints.size())));
		const LinkRoute& Route = Play->MineCheck.Link.Route;
		const double Turn = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Route.OutX * Route.IntoX + Route.OutY * Route.IntoY, -1.0, 1.0)));
		Expect(Turn > 30.0, FString::Printf(TEXT("belt bends %.0f degrees"), Turn));
		const std::optional<double>& Need = Play->MineCheck.Need;
		Expect(Need && FMath::IsNearlyEqual(*Need, 60.0, 0.01) && Play->MineCheck.Most == 60.0 && Hud.Advice.ToString().Contains(TEXT("입구에는 분당 60개가 듭니다")), FString::Printf(TEXT("inlets need %.2f of %.0f"), Need.value_or(-1.0), Play->MineCheck.Most));
		MineCost = Play->RoadCheck.Cost;
		StoodParts = TSet<AFGBuildable*>(AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef());
	});
	ClickWay(TEXT("mine"), Inlet, true);
	const FVector Middle = (IronAt + Inlet) / 2.0;
	const FVector Side = FVector::CrossProduct((Inlet - IronAt).GetSafeNormal2D(), FVector::UpVector);
	SnapFrom(TEXT("mine left"), Middle + Side * 2500.0 + FVector(0.0, 0.0, 700.0), Middle);
	SnapFrom(TEXT("mine right"), Middle - Side * 2500.0 + FVector(0.0, 0.0, 700.0), Middle);
	SnapFrom(TEXT("mine above"), Middle + Side * 300.0 + FVector(0.0, 0.0, 4500.0), Middle);
	SnapFrom(TEXT("mine inlets"), Inlet + MineInlet->GetConnectorNormal() * 1500.0 + Side * 900.0 + FVector(0.0, 0.0, 500.0), Inlet);
	Then(1.0, [this] {
		CheckReturned(TEXT("mine"));
		AFGBuildableResourceExtractor* Miner = nullptr;
		for (AFGBuildable* One : AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef())
		{
			Miner = Miner != nullptr || StoodParts.Contains(One) ? Miner : Cast<AFGBuildableResourceExtractor>(One);
		}
		Expect(NodeAt(*GetWorld(), IronAt)->IsOccupied() && AreJoined(2), TEXT("node is taken and both inlets are joined"));
		CheckChains(TEXT("mined"));
		UFGPowerConnectionComponent* Socket = Miner != nullptr ? Miner->FindComponentByClass<UFGPowerConnectionComponent>() : nullptr;
		Expect(Socket != nullptr && GivePower(*Socket), TEXT("miner has power"));
	});
	ClickWay(TEXT("second node"), OtherIronAt, false);
	Then(0.0, [this, Inlet] { AimAt(Inlet); });
	Then(1.0, [this] {
		ReportSplice(TEXT("node join"));
		const TOptional<FSplice>& Join = Play->MineCheck.Link.Join;
		Expect(Join && Play->HudState().Snap.ToString().Contains(TEXT("병합기")), TEXT("second node comes through a merger"));
	});
	BreakBuild(TEXT("node join"), false);
	Then(0.0, [this] {
		Expect(AreJoined(2) && !NodeAt(*GetWorld(), OtherIronAt)->IsOccupied(), TEXT("first node still feeds both inlets"));
		CheckChains(TEXT("undone node join"));
	});
	OpenWay(EMenuPage::Mine, 0.0, TEXT("mine after a broken join"));
	RefuseWay(TEXT("taken node"), IronAt + FVector(500.0, 0.0, 0.0), TEXT("이미 쓰고 있는"));

	// 다른 광맥의 철이 한쪽으로 들어오는 주조소.
	Then(0.0, [this] {
		Plan One;
		Placement Furnace;
		Furnace.Kind = Part::Foundry;
		Furnace.Recipe = RecipeKind::SteelIngot;
		One.Placements.push_back(Furnace);
		Loose = Build(*GetWorld(), Game, One, FTransform(OtherIronAt + FVector(3500.0, 0.0, 200.0)), {}).Built;
		AFGResourceNode* Far = nullptr;
		for (TActorIterator<AFGResourceNode> Node(GetWorld()); Node && Far == nullptr; ++Node)
		{
			const bool bOurs = FVector::Dist(Node->GetActorLocation(), OtherIronAt) < 1000.0;
			Far = Node->GetResourceNodeType() == EResourceNodeType::Node && Node->GetResourceClass() == NodeAt(*GetWorld(), OtherIronAt)->GetResourceClass() && !Node->IsOccupied() && !bOurs ? *Node : nullptr;
		}
		if (Loose.Num() != 1 || Far == nullptr)
		{
			Fail(TEXT("foundry with a miner"));
			return;
		}
		const FTransform At(Far->GetActorLocation());
		AFGBuildableResourceExtractor* Miner = Cast<AFGBuildableResourceExtractor>(AFGBuildableSubsystem::Get(GetWorld())->BeginSpawnBuildable(Game.Miners[0].Class, At));
		Miner->SetExtractableResource(Far);
		Miner->FinishSpawning(At);
		Loose.Add({Miner, Game.Miners[0].Class, Game.Miners[0].Recipe, At});
		FedPort = PortOf(*Loose[0].Actor, EFactoryConnectionDirection::FCD_INPUT);
		FreePortOfFed = PortOf(*Loose[0].Actor, EFactoryConnectionDirection::FCD_INPUT, 1);
		PortOf(*Miner, EFactoryConnectionDirection::FCD_OUTPUT)->SetConnection(FedPort.Get());
		AimYaw = 0.0;
	});
	ClickWay(TEXT("other iron"), OtherIronAt, false);
	Then(0.5, [this] {
		if (FreePortOfFed.IsValid())
		{
			AimAt(FreePortOfFed->GetConnectorLocation());
		}
	});
	Then(1.0, [this] {
		const FHudState Hud = Play->HudState();
		Expect(Hud.Placing == EPlacing::Blocked && Hud.Reason.ToString().Contains(TEXT("이미 들어옵니다")), TEXT("same ore twice refused: ") + Hud.Reason.ToString());
		FedPort->ClearConnection();
	});
	Then(1.0, [this] {
		const FHudState Hud = Play->HudState();
		Expect(Hud.Placing == EPlacing::Ready, TEXT("accepted once the other belt is gone: ") + Hud.Reason.ToString());
		StoodParts = TSet<AFGBuildable*>(AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef());
		Play->HandleMouse(EKeys::LeftMouseButton);
		for (AFGBuildable* One : AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef())
		{
			if (!StoodParts.Contains(One))
			{
				Loose.Add({One, One->GetClass(), One->GetBuiltWithRecipe(), One->GetActorTransform()});
			}
		}
		Expect(Loose.Num() > 5 && FreePortOfFed->IsConnected(), FString::Printf(TEXT("machine port is joined, %d parts"), Loose.Num() - 2));
		Remove(*GetWorld(), Loose);
	});
	Then(5.0, [this] { CheckBurner(); });
	CloseWay();
	Then(WarmSeconds, [this] {
		Factories[0].MadeBefore = MadeBy(Factories[0]);
		MeasuredFrom = GetWorld()->GetTimeSeconds();
	});
	Then(MeasureSeconds, [this] {
		MeasureRates();
		CheckOutlet();
	});
}

// StoodParts 뒤에 지은 것을 모두 해체하면 돌려받을 재료가 MineCost 와 같은지 본다.
void ACheckActor::CheckReturned(const TCHAR* Name)
{
	TMap<UClass*, int32> Back;
	for (AFGBuildable* One : AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef())
	{
		if (StoodParts.Contains(One))
		{
			continue;
		}
		const auto Count = [&](AFGBuildable& Building, int32 Sign) {
			TArray<FInventoryStack> Stacks;
			IFGDismantleInterface::Execute_GetDismantleRefund(&Building, Stacks, false);
			for (const FInventoryStack& Stack : Stacks)
			{
				Back.FindOrAdd(Stack.Item.GetItemClass()) += Sign * Stack.NumItems;
			}
		};
		Count(*One, 1);
		// 전봇대가 돌려주는 것에는 걸린 전력선의 것이 들어 있다. 전력선도 따로 센다.
		if (const AFGBuildablePowerPole* Pole = Cast<AFGBuildablePowerPole>(One))
		{
			for (const UFGPowerConnectionComponent* Port : Pole->GetPowerConnections())
			{
				TArray<AFGBuildableWire*> Wires;
				Port->GetWires(Wires);
				for (AFGBuildableWire* Wire : Wires)
				{
					Count(*Wire, -1);
				}
			}
		}
	}
	int32 Off = 0;
	for (const ItemAmount& One : MineCost)
	{
		const int32 Got = Back.FindRef(Play->Game.Items[static_cast<int32>(One.Item)]);
		Off += Got == One.Amount ? 0 : 1;
		Report(FString::Printf(TEXT("  %s paid %d returns %d"), *GetNameSafe(Play->Game.Items[static_cast<int32>(One.Item)]), One.Amount, Got));
	}
	Expect(Off == 0 && Back.Num() == static_cast<int32>(MineCost.size()), FString::Printf(TEXT("%s returns what it cost, %d kinds off"), Name, Off));
}

int32 ACheckActor::PlatesEaten() const
{
	constexpr int32 PlatesEach = 6;
	int32 Eaten = 0;
	for (const TWeakObjectPtr<AFGBuildableManufacturer>& One : {Eater, Twin})
	{
		if (One.IsValid())
		{
			Eaten += PlatesEach * One->GetOutputInventory()->GetNumItems(Game.ProductOf(Product::ReinforcedPlate)) + One->GetInputInventory()->GetNumItems(Game.ProductOf(Product::IronPlate));
		}
	}
	return Eaten;
}

// 시험하는 재료가 아닌 나사는 손으로 채운다.
void ACheckActor::FeedEater()
{
	for (const TWeakObjectPtr<AFGBuildableManufacturer>& Machine : {Eater, Twin})
	{
		if (!Machine.IsValid())
		{
			continue;
		}
		UFGInventoryComponent* Input = Machine->GetInputInventory();
		for (const FItemAmount& One : UFGRecipe::GetIngredients(GetWorld(), Machine->GetCurrentRecipe()))
		{
			if (One.ItemClass != Game.ProductOf(Product::IronPlate))
			{
				Input->AddStack(FInventoryStack(UFGItemDescriptor::GetStackSize(One.ItemClass) - Input->GetNumItems(One.ItemClass), One.ItemClass), true);
			}
		}
	}
}

// 공장의 출구 하나를 철판을 쓰는 기계에 잇고, 이은 채로 저장한다.
void ACheckActor::CheckOutlet()
{
	using namespace MineCheck;
	TArray<UFGFactoryConnectionComponent*> Leaving;
	for (const FBuiltPart& One : Factories[0].Built)
	{
		const AFGBuildableConveyorBelt* Belt = Cast<AFGBuildableConveyorBelt>(One.Actor.Get());
		UFGFactoryConnectionComponent* End = Belt != nullptr ? Belt->GetConnection1() : nullptr;
		if (End != nullptr && End->IsConnected() && End->GetConnection()->GetOwner()->IsA<AFGBuildableStorage>())
		{
			Leaving.Add(End);
		}
	}
	Leaving.Sort([](const UFGFactoryConnectionComponent& A, const UFGFactoryConnectionComponent& B) { return A.GetConnectorLocation().Z < B.GetConnectorLocation().Z; });
	if (Leaving.Num() != 2)
	{
		Fail(TEXT("factory has no outlet"));
		return;
	}
	UFGFactoryConnectionComponent* Port = Leaving[0];
	const FVector From = Port->GetConnectorLocation();
	const FVector Out = Port->GetConnectorNormal().GetSafeNormal2D();
	const FVector Beside = FVector::CrossProduct(FVector::UpVector, Out);
	const auto Put = [&](Part Kind, RecipeKind Recipe, double Side) {
		constexpr double Ahead = 4000.0;
		// 공장 뒤의 땅은 절벽이라 출구와 같은 높이에 띄운다.
		const FVector At = From + Out * Ahead + Beside * Side - FVector(0.0, 0.0, 100.0);
		Plan One;
		Placement Machine;
		Machine.Kind = Kind;
		Machine.Recipe = Recipe;
		One.Placements.push_back(Machine);
		const TArray<FBuiltPart> Built = Build(*GetWorld(), Game, One, FTransform(Out.Rotation(), At), {}).Built;
		return Built.Num() == 1 ? Cast<AFGBuildableManufacturer>(Built[0].Actor.Get()) : nullptr;
	};
	Eater = Put(Part::Assembler, RecipeKind::ReinforcedPlate, 1200.0);
	Twin = Put(Part::Assembler, RecipeKind::ReinforcedPlate, 3000.0);
	const AFGBuildableManufacturer* Other = Put(Part::Assembler, RecipeKind::Rotor, -1600.0);
	UFGPowerConnectionComponent* Socket = Eater.IsValid() ? Eater->FindComponentByClass<UFGPowerConnectionComponent>() : nullptr;
	UFGPowerConnectionComponent* Second = Twin.IsValid() ? Twin->FindComponentByClass<UFGPowerConnectionComponent>() : nullptr;
	if (Other == nullptr || Socket == nullptr || Second == nullptr || !GivePower(*Socket) || !GivePower(*Second))
	{
		Fail(TEXT("no consumers for the outlet"));
		return;
	}
	FeedEater();
	const TWeakObjectPtr<UFGFactoryConnectionComponent> Outlet = Port;
	const TWeakObjectPtr<UFGFactoryConnectionComponent> Inlet = PortOf(*Eater, EFactoryConnectionDirection::FCD_INPUT);
	const TWeakObjectPtr<AFGBuildable> Box = Cast<AFGBuildable>(Port->GetConnection()->GetOwner());
	const FVector Into = Inlet->GetConnectorLocation();
	const FVector Wrong = PortOf(*Other, EFactoryConnectionDirection::FCD_INPUT)->GetConnectorLocation();
	Expect(FVector::DotProduct(-Inlet->GetConnectorNormal(), Out) > 0.99, TEXT("consumer faces the outlet"));
	Port->ClearConnection();
	const auto Face = [this](const FVector& Way) { Then(0.0, [this, Way] { AimYaw = Way.Rotation().Yaw; }); };
	const auto Pick = [this, Face, From, Out] {
		Face(-Out);
		ClickWay(TEXT("outlet"), From, false);
		Face(Out);
	};

	OpenWay(EMenuPage::Mine, 0.0, TEXT("outlet"));
	Then(0.0, [this, Box, Out] {
		const UFGFactoryConnectionComponent* Gives = PortOf(*Box, EFactoryConnectionDirection::FCD_OUTPUT);
		const FOutletFlow Flow = FlowOf(*Gives);
		Expect(Flow.bUnknown && Flow.Items.IsEmpty() && Play->AimAtOutlet(*PortOf(*Box, EFactoryConnectionDirection::FCD_OUTPUT)).Contains(TEXT("알 수 없는 출구")), TEXT("container gives something unknown"));
	});
	Pick();
	Then(0.0, [this, Outlet] {
		const double Half = Factories[0].Plan.MaxPerMinute / 2.0;
		Expect(Play->MineOutlet == Outlet && FMath::IsNearlyEqual(FlowOf(*Outlet).PerMinute, Half, 0.01), FString::Printf(TEXT("outlet gives %.2f of %.2f"), FlowOf(*Outlet).PerMinute, Half));
	});
	RefuseWay(TEXT("plates into a rotor machine"), Wrong, TEXT("쓰지 않는 재료"));
	Then(0.0, [this] { Give(0); });
	RefuseWay(TEXT("outlet without materials"), Into, TEXT("개"));
	Then(0.0, [this, From, Out] {
		Give(FullBag);
		// 낮은 길과 승강기로 내려오는 높은 길이 모두 지나는 출구 바로 앞.
		PutBarrier(From + Out * 550.0 + FVector(0.0, 0.0, 50.0));
	});
	RefuseWay(TEXT("belt from the outlet in the way"), Into, TEXT("다른 건물"));
	Then(0.0, [this] { Remove(*GetWorld(), Loose); });
	Then(4.0, [this, Into] { AimAt(Into); });
	BreakBuild(TEXT("outlet"), false);
	Then(0.0, [this, Outlet, Inlet] {
		Expect(!Outlet->IsConnected() && !Inlet->IsConnected(), TEXT("outlet and inlet are free after a broken build"));
		CheckChains(TEXT("undone outlet"));
	});

	OpenWay(EMenuPage::Mine, 0.0, TEXT("outlet again"));
	Pick();
	Then(0.0, [this, Into] { AimAt(Into); });
	Then(1.0, [this] {
		const FHudState Hud = Play->HudState();
		const FString Shown = FString::Printf(TEXT("%s, %s, %s"), *Hud.Title.ToString(), *Hud.Snap.ToString(), *Hud.Advice.ToString());
		const int32 Half = FMath::RoundToInt32(Factories[0].Plan.MaxPerMinute / 2.0);
		Expect(Hud.Title.ToString().StartsWith(TEXT("철판 · ")) && Hud.Snap.ToString() == FString::Printf(TEXT("분당 %d개"), Half) && Hud.Advice.ToString().Contains(FString::Printf(TEXT("분당 30개가 들어 %d개가 모자랍니다"), 30 - Half)), TEXT("outlet shows ") + Shown);
		MineCost = Play->RoadCheck.Cost;
		StoodParts = TSet<AFGBuildable*>(AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef());
	});
	// 철판이 벨트에 오르면 돌려받는 재료에 섞인다 → 지은 그 프레임에 센다.
	Then(0.0, [this] {
		const std::vector<ItemAmount> Before = Play->Game.Owned(*Play->GetCharacter());
		Play->HandleMouse(EKeys::LeftMouseButton);
		const std::vector<ItemAmount> After = Play->Game.Owned(*Play->GetCharacter());
		const auto Off = std::count_if(MineCost.begin(), MineCost.end(), [&](const ItemAmount& One) { return Before[One.Item].Amount - After[One.Item].Amount != One.Amount; });
		Expect(Off == 0 && !MineCost.empty(), TEXT("outlet spends what it shows"));
		CheckReturned(TEXT("outlet"));
	});
	Then(1.0, [this, Outlet, Inlet] {
		Expect(Outlet->IsConnected() && Inlet->IsConnected() && !Play->RoadStart.IsSet(), TEXT("outlet and inlet are joined"));
		CheckChains(TEXT("outlet"));
	});
	CloseWay();
	Until(200.0, [this] { return Eater->GetOutputInventory()->GetNumItems(Game.ProductOf(Product::ReinforcedPlate)) >= 3; }, [this] {
		Expect(PlatesEaten() >= 18, FString::Printf(TEXT("%d plates went from the outlet into the machine"), PlatesEaten()));
		FeedEater();
	});
	CheckSplices(*Port, *Leaving[1]);
	Then(0.0, [this] {
		FeedEater();
		UFGSaveSession::Get(GetWorld())->SaveGame(TEXT("fa_autotest_reload"), FOnSaveGameComplete::CreateWeakLambda(this, [this](bool bSaved, const FText&, void*) { bWasSaved = bSaved; }), nullptr);
	});
	Then(10.0, [this] { Expect(bWasSaved, TEXT("game saved")); });
}

void ACheckActor::ReportSplice(const TCHAR* Name)
{
	constexpr int32 Times = 20;
	const FHudState Hud = Play->HudState();
	const double Start = FPlatformTime::Seconds();
	for (int32 Index = 0; Index < Times; ++Index)
	{
		Play->MineSearch = {};
		Play->PlanMine(0.0);
	}
	const double Each = (FPlatformTime::Seconds() - Start) * 1000.0 / Times;
	Play->PlanMine();
	Report(FString::Printf(TEXT("%s: one frame %.2f ms among %d buildings, shows %s, %s, %s, %s"), Name, Each, AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef().Num(), *Hud.Title.ToString(), *Hud.Snap.ToString(), *Hud.Advice.ToString(), *Hud.Reason.ToString()));
}

void ACheckActor::CheckSplices(UFGFactoryConnectionComponent& Joined, UFGFactoryConnectionComponent& Other)
{
	using namespace MineCheck;
	const TWeakObjectPtr<UFGFactoryConnectionComponent> First = &Joined;
	const TWeakObjectPtr<UFGFactoryConnectionComponent> Upper = &Other;
	const TWeakObjectPtr<UFGFactoryConnectionComponent> Inlet = PortOf(*Eater, EFactoryConnectionDirection::FCD_INPUT);
	const TWeakObjectPtr<UFGFactoryConnectionComponent> Free = PortOf(*Twin, EFactoryConnectionDirection::FCD_INPUT);
	const FVector Out = Joined.GetConnectorNormal().GetSafeNormal2D();
	const FVector Into = Inlet->GetConnectorLocation();
	const FVector Second = Free->GetConnectorLocation();
	const auto Pick = [this, Out](const TCHAR* Name, const FVector& At) {
		OpenWay(EMenuPage::Mine, 0.0, Name);
		Then(0.0, [this, Out] { AimYaw = (-Out).Rotation().Yaw; });
		ClickWay(Name, At, false);
		Then(0.0, [this, Out] { AimYaw = Out.Rotation().Yaw; });
	};
	const auto Splice = [this](const TCHAR* Name, const FVector& At, const TCHAR* Told) {
		Then(0.0, [this, At] { AimAt(At); });
		Then(1.0, [this, Name, Told] {
			ReportSplice(Name);
			const FHudState Hud = Play->HudState();
			Expect(Hud.Placing == EPlacing::Ready && Hud.Snap.ToString().Contains(Told), FString::Printf(TEXT("%s shows %s"), Name, *Hud.Snap.ToString()));
			const std::vector<ItemAmount> Cost = Play->RoadCheck.Cost;
			const std::vector<ItemAmount> Before = Play->Game.Owned(*Play->GetCharacter());
			Play->HandleMouse(EKeys::LeftMouseButton);
			const std::vector<ItemAmount> After = Play->Game.Owned(*Play->GetCharacter());
			const auto Off = std::count_if(Cost.begin(), Cost.end(), [&](const ItemAmount& One) { return Before[One.Item].Amount - After[One.Item].Amount != One.Amount; });
			Expect(Off == 0 && !Cost.empty(), FString::Printf(TEXT("%s spends what it shows"), Name));
		});
		Then(1.0, [this, Name] {
			Expect(!Play->RoadStart.IsSet(), FString::Printf(TEXT("%s is built"), Name));
			CheckChains(Name);
		});
		CloseWay();
	};

	Then(0.0, [Upper] { Upper->ClearConnection(); });
	Pick(TEXT("upper outlet"), Other.GetConnectorLocation());
	Splice(TEXT("join"), Into, TEXT("병합기"));
	Then(0.0, [this, First, Upper, Inlet] {
		Expect(First.IsValid() && Upper.IsValid() && SharesLine(*First, *Inlet) && SharesLine(*Upper, *Inlet), TEXT("two outlets feed one machine"));
		FeedEater();
	});

	Pick(TEXT("joined outlet"), Joined.GetConnectorLocation());
	RefuseWay(TEXT("outlet into its own belt"), Into, TEXT("이미 이어진 벨트"));
	Then(4.0, [this, Second] { AimAt(Second); });
	BreakBuild(TEXT("fork"), false);
	Then(0.0, [this, First, Inlet, Free] {
		Expect(First.IsValid() && First->IsConnected() && Inlet->IsConnected() && !Free->IsConnected() && SharesLine(*First, *Inlet), TEXT("belt is whole again after a broken fork"));
		CheckChains(TEXT("undone fork"));
	});
	Pick(TEXT("joined outlet again"), Joined.GetConnectorLocation());
	Splice(TEXT("fork"), Second, TEXT("분배기"));
	Then(0.0, [this, First, Inlet, Free] {
		Expect(First.IsValid() && SharesLine(*First, *Inlet) && SharesLine(*First, *Free), TEXT("one outlet feeds two machines"));
	});
	Until(200.0, [this] { return Twin->GetOutputInventory()->GetNumItems(Game.ProductOf(Product::ReinforcedPlate)) >= 2; }, [this] {
		Expect(Twin->GetOutputInventory()->GetNumItems(Game.ProductOf(Product::ReinforcedPlate)) >= 2, TEXT("second machine runs on the split belt"));
	});
}

// 돌지 않는 석탄 발전기도 가득 돌 때의 석탄을 요구한다.
void ACheckActor::CheckBurner()
{
	Expect(!MineCheck::NodeAt(*GetWorld(), MineCheck::OtherIronAt)->IsOccupied(), TEXT("removed miner frees the node"));
	Plan One;
	Placement Burner;
	Burner.Kind = Part::CoalGenerator;
	One.Placements.push_back(Burner);
	const TArray<FBuiltPart> Built = Build(*GetWorld(), Game, One, FTransform(MineCheck::OtherIronAt + FVector(3500.0, 0.0, 3000.0)), {}).Built;
	const UFGFactoryConnectionComponent* Port = Built.Num() == 1 ? MineCheck::PortOf(*Built[0].Actor, EFactoryConnectionDirection::FCD_INPUT) : nullptr;
	if (Port == nullptr)
	{
		Fail(TEXT("generator has no belt port"));
		return;
	}
	const FInletUse Coal = UseOf(*Port, Game.Used[static_cast<std::size_t>(RecipeKind::CoalPower)]);
	const FInletUse Iron = UseOf(*Port, Game.Used[static_cast<std::size_t>(RecipeKind::IronIngot)]);
	Expect(!Coal.bRefuses && Coal.PerMinute && FMath::IsNearlyEqual(*Coal.PerMinute, 15.0, 0.01) && Iron.bRefuses, FString::Printf(TEXT("generator burns %.2f coal, refuses iron %d"), Coal.PerMinute.value_or(-1.0), Iron.bRefuses));
	Remove(*GetWorld(), Built);
	CheckSlots();
}

// 원료가 둘인 기계가 나란히 있으면 고른 투입구와 같은 쪽만 나눈다.
void ACheckActor::CheckSlots()
{
	Plan Two;
	for (const double Y : {0.0, 12.0})
	{
		Placement Furnace;
		Furnace.Kind = Part::Foundry;
		Furnace.Recipe = RecipeKind::SteelIngot;
		Furnace.Position.Y = Y;
		Two.Placements.push_back(Furnace);
	}
	const TArray<FBuiltPart> Built = Build(*GetWorld(), Game, Two, FTransform(FRotator(0.0, 30.0, 0.0), MineCheck::OtherIronAt + FVector(3500.0, 0.0, 3000.0)), {}).Built;
	if (Built.Num() != 2)
	{
		Fail(TEXT("two foundries"));
		return;
	}
	AFGResourceNode* Node = MineCheck::NodeAt(*GetWorld(), MineCheck::OtherIronAt);
	Play->MineCheck.Item = Node->GetResourceClass();
	Play->MineCheck.Most = 1000.0;
	for (int32 Slot = 0; Slot < 2; ++Slot)
	{
		UFGFactoryConnectionComponent* Port = MineCheck::PortOf(*Built[0].Actor, EFactoryConnectionDirection::FCD_INPUT, Slot);
		const FVector At = Port->GetConnectorLocation() / 100.0;
		const FVector Into = -Port->GetConnectorNormal();
		const FMineInlet Aimed{Port, {{At.X, At.Y, At.Z}, Into.X, Into.Y}};
		const auto Shared = Play->SharedInlets(Aimed, UseOf(*Port, Node->GetResourceClass()));
		const UFGFactoryConnectionComponent* Other = Shared.Num() == 2 ? Shared[1].Inlet.Port.Get() : nullptr;
		Expect(InletsBeside(*GetWorld(), Aimed).Num() == 3 && Other != nullptr && Other->GetOwner() == Built[1].Actor && Other->GetFName() == Port->GetFName(), FString::Printf(TEXT("slot %s is shared with %s, %d inlets"), *Port->GetName(), *GetNameSafe(Other), Shared.Num()));
	}
	Remove(*GetWorld(), Built);
	CheckCrossing();
}

// 원료가 둘인 여러 층 공장에서 한 원료를 낮게 이은 뒤에도 다른 원료를 그 위로 이을 자리가 있다.
void ACheckActor::CheckCrossing()
{
	using namespace MineCheck;
	std::vector<ItemAmount> Plenty;
	for (int32 Index = 0; Index < Game.Items.Num(); ++Index)
	{
		Plenty.push_back({static_cast<ItemId>(Index), MAX_int32 / 2});
	}
	// 두 원료의 입구가 가장 가까운 공장을 고른다. 원료는 왼쪽부터 층수만큼씩 번갈아 온다.
	std::optional<Plan> Factory;
	const Connection* First = nullptr;
	double Closest = MAX_dbl;
	FString Name;
	for (std::size_t Item = 0; Item < ProductCount; ++Item)
	{
		for (std::int32_t Storeys = 1; Storeys <= MaxStoreys; ++Storeys)
		{
			Request One;
			One.Item = static_cast<Product>(Item);
			One.Storeys = Storeys;
			One.PerMinute = 2.0 * Storeys * LineRateOf(One, Game.Catalog).value_or(0.0);
			const PlanResult Result = MakePlan(One, Game.Catalog, Plenty);
			const Plan* Made = std::get_if<Plan>(&Result);
			std::vector<double> Along;
			for (const Connection& Link : Made != nullptr ? Made->Connections : std::vector<Connection>())
			{
				if (Link.Kind == Part::Belt && !Link.From.Placement)
				{
					Along.push_back(Link.From.Position.Y);
				}
			}
			std::sort(Along.begin(), Along.end());
			double Gap = MAX_dbl;
			for (std::size_t Index = static_cast<std::size_t>(Storeys); Index < Along.size(); Index += static_cast<std::size_t>(Storeys))
			{
				Gap = FMath::Min(Gap, Along[Index] - Along[Index - 1]);
			}
			if (Along.size() >= 4 && Made->SecondOrePerMinute > 0.0 && Gap < Closest)
			{
				Closest = Gap;
				Factory = *Made;
				Name = FString::Printf(TEXT("product %d on %d storeys, %d inlets"), static_cast<int32>(Item), Storeys, static_cast<int32>(Along.size()));
			}
		}
	}
	if (Factory)
	{
		for (const Connection& Link : Factory->Connections)
		{
			First = First == nullptr && Link.Kind == Part::Belt && !Link.From.Placement ? &Link : First;
		}
	}
	if (First == nullptr)
	{
		Fail(TEXT("no factory with four inlets"));
		return;
	}
	AFGResourceNode* Node = NodeAt(*GetWorld(), OtherIronAt);
	const FRotator Turn(0.0, 30.0, 0.0);
	const FVector Corner = Node->GetActorLocation() + FVector(0.0, 0.0, 3000.0) + Turn.RotateVector(FVector(6000.0 - First->From.Position.X * 100.0, -First->From.Position.Y * 100.0, 0.0));
	TArray<FBuiltPart> Built = Build(*GetWorld(), Game, *Factory, FTransform(Turn, Corner), {}).Built;
	TArray<UFGFactoryConnectionComponent*> Lower;
	TArray<UFGFactoryConnectionComponent*> Upper;
	FName LowSlot;
	for (const FBuiltPart& One : Built)
	{
		const AFGBuildableConveyorBelt* Belt = Cast<AFGBuildableConveyorBelt>(One.Actor.Get());
		if (Belt != nullptr && !Belt->GetConnection0()->IsConnected())
		{
			const FName Slot = UseOf(*Belt->GetConnection0(), Node->GetResourceClass()).Slot;
			LowSlot = LowSlot.IsNone() ? Slot : LowSlot;
			(Slot == LowSlot ? Lower : Upper).Add(Belt->GetConnection0());
		}
	}
	double Beside = MAX_dbl;
	for (const UFGFactoryConnectionComponent* A : Lower)
	{
		for (const UFGFactoryConnectionComponent* B : Upper)
		{
			Beside = FMath::Min(Beside, FVector::Dist(A->GetConnectorLocation(), B->GetConnectorLocation()));
		}
	}
	const auto LinkTo = [&](const TArray<UFGFactoryConnectionComponent*>& Ports, double Side, double Rise) {
		FMineLink Link;
		Link.Node = Node;
		std::vector<ShareTarget> Targets;
		for (UFGFactoryConnectionComponent* Port : Ports)
		{
			const FVector At = Port->GetConnectorLocation() / 100.0;
			const FVector Into = -Port->GetConnectorNormal();
			Link.Inlets.Add(Port);
			Targets.push_back({{{At.X, At.Y, At.Z}, Into.X, Into.Y}, 45.0});
		}
		Link.Share = ShareInlets(Targets, Side, Rise, Game.Catalog);
		return Link;
	};
	const auto Blocked = [&](const FMineLink& Link) {
		int32 Boxes = 0;
		for (const FBeltBox& One : ShareBoxes(Link))
		{
			Boxes += OverlapsBuilding(*GetWorld(), One.Site, One.Local, true, One.Joined) ? 1 : 0;
		}
		return Boxes;
	};
	if (Lower.Num() < 2 || Upper.Num() < 2)
	{
		Fail(FString::Printf(TEXT("%s: slots take %d and %d"), *Name, Lower.Num(), Upper.Num()));
		Remove(*GetWorld(), Built);
		return;
	}
	FMineLink Low = LinkTo(Lower, 1.0, 0.0);
	const FVector From = Node->GetPlacementLocation(Node->GetActorLocation()) / 100.0;
	const auto Routed = RouteLink(Vector{From.X, From.Y, From.Z}, Low.Share.Entry);
	if (!std::holds_alternative<LinkRoute>(Routed))
	{
		Fail(TEXT("no route to the crossing factory"));
		Remove(*GetWorld(), Built);
		return;
	}
	Low.Route = std::get<LinkRoute>(Routed);
	const int32 Before = Blocked(Low);
	const FBuildOutcome Outcome = ArchitectGame::LinkMine(*GetWorld(), Game, Low);
	Expect(Before == 0 && Outcome.bSucceeded, FString::Printf(TEXT("%s: one ore goes low into %d, the other %d are %.2f m beside"), *Name, Lower.Num(), Upper.Num(), Beside / 100.0));
	for (const double Side : {1.0, -1.0})
	{
		const int32 High = Blocked(LinkTo(Upper, Side, ShareRise));
		const int32 Flat = Blocked(LinkTo(Upper, Side, 0.0));
		Expect(High == 0 && Flat > 0, FString::Printf(TEXT("the other passes over it on side %.0f, %d boxes blocked, %d when low"), Side, High, Flat));
	}
	Built.Append(Outcome.Built);
	Remove(*GetWorld(), Built);
}

// 후보 하나를 끝까지 보는 시간. 컴퓨터의 부하에 따라 달라지므로 판정하지 않는다.
void ACheckActor::ReportPlanning()
{
	constexpr int32 Times = 20;
	const FMineInlet Aimed{Play->MineCheck.Inlet, Play->MineCheck.Link.Share.Entry};
	double Meters = 0.0;
	for (const LinkBelt& Belt : BeltsOf(Play->MineCheck.Link.Route))
	{
		Meters += Belt.Meters;
	}
	const auto Measure = [&](const TFunction<void()>& Run) {
		const double Start = FPlatformTime::Seconds();
		for (int32 Index = 0; Index < Times; ++Index)
		{
			Run();
		}
		return (FPlatformTime::Seconds() - Start) * 1000.0 / Times;
	};
	const double Fit = Measure([&] { Play->FitMine(); });
	const double Beside = Measure([&] { InletsBeside(*GetWorld(), Aimed); });
	const double Use = Measure([&] { UseOf(*Aimed.Port, Play->MineCheck.Item); });
	const double Whole = Measure([&] { Play->PlanMine(); });
	Report(FString::Printf(TEXT("planning: one wiring %.2f ms over %.0f m, inlets beside %.2f ms among %d buildings, use of one inlet %.2f ms, whole plan %.2f ms"), Fit, Meters, Beside, AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef().Num(), Use, Whole));
}

void ACheckActor::StartMineReloaded()
{
	using namespace MineCheck;
	Then(5.0, [this] {
		FString Text;
		FVector Corner = FVector::ZeroVector;
		if (!FFileHelper::LoadFileToString(Text, *(Folder / SiteFile)) || !Corner.InitFromString(Text))
		{
			Fail(TEXT("factory site is unknown"));
			return;
		}
		Add(TEXT("mined-plates"), IronPlates(Game.Catalog));
		Factories[0].Site = FTransform(FRotator(0.0, Heading, 0.0), Corner);
		CheckChains(TEXT("reloaded"));
		Reattach(Factories[0], false);
		// 출구에 이은 벨트는 공장의 것이 아니다.
		Factories[0].Built.RemoveAll([this](const FBuiltPart& One) {
			return One.Actor.IsValid() && One.Actor->IsA<AFGBuildableConveyorBelt>() && Algo::AnyOf(Factories[0].Plan.Connections, [&](const Connection& Link) { return Link.Kind == Part::Belt && !Link.To.Placement && Factories[0].Site.InverseTransformPosition(One.Actor->GetActorLocation()).X > Link.To.Position.X * 100.0 - 10.0; });
		});
		for (TActorIterator<AFGBuildableStorage> Box(GetWorld()); Box; ++Box)
		{
			Factories[0].Outlets.AddUnique(*Box);
		}
		for (TActorIterator<AFGBuildableManufacturer> One(GetWorld()); One; ++One)
		{
			if (One->GetCurrentRecipe() == Game.Recipes[static_cast<std::size_t>(RecipeKind::ReinforcedPlate)])
			{
				(Eater.IsValid() ? Twin : Eater) = *One;
			}
		}
		Expect(Factories[0].Outlets.Num() == 2 && Eater.IsValid() && Twin.IsValid() && PortOf(*Eater, EFactoryConnectionDirection::FCD_INPUT)->IsConnected() && PortOf(*Twin, EFactoryConnectionDirection::FCD_INPUT)->IsConnected(), FString::Printf(TEXT("%d boxes and two machines take the plates"), Factories[0].Outlets.Num()));
	});
	Then(20.0, [this] {
		if (Eater.IsValid())
		{
			FeedEater();
		}
		EatenBefore = PlatesEaten();
		Factories[0].MadeBefore = MadeBy(Factories[0]);
		MeasuredFrom = GetWorld()->GetTimeSeconds();
	});
	Then(MeasureSeconds, [this] {
		MeasureRates();
		const int32 Eaten = PlatesEaten() - EatenBefore;
		const double Whole = Factories[0].Plan.MaxPerMinute * MeasureSeconds / 60.0;
		Expect(FMath::Abs(Eaten - Whole) <= Whole * 0.1, FString::Printf(TEXT("two machines got %d plates of %.0f after loading"), Eaten, Whole));
		AFGResourceNode* Node = NodeAt(*GetWorld(), IronAt);
		Expect(Node->IsOccupied(), TEXT("node is still taken"));
		int32 Miners = 0;
		for (TActorIterator<AFGBuildableResourceExtractor> One(GetWorld()); One; ++One)
		{
			++Miners;
			IFGDismantleInterface::Execute_Dismantle(*One);
		}
		Expect(Miners == 1, FString::Printf(TEXT("%d miners"), Miners));
	});
	Then(5.0, [this] { Expect(!NodeAt(*GetWorld(), IronAt)->IsOccupied(), TEXT("dismantled miner frees the node")); });
}
