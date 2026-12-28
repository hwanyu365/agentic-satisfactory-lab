#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableConveyorLift.h"
#include "Buildables/FGBuildablePole.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "Buildables/FGBuildableStorage.h"
#include "CheckActor.h"
#include "EngineUtils.h"
#include "FGBuildableSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGFactoryConnectionComponent.h"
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
			Expect(Play->MenuState().RoadBlocked.ToString().Contains(TEXT("채굴기를 해제")), TEXT("locked miner: ") + Play->MenuState().RoadBlocked.ToString());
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
	RefuseWay(TEXT("stone into a smelter"), Inlet, TEXT("쓰지 않는 원료"));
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
		TMap<UClass*, int32> Back;
		AFGBuildableResourceExtractor* Miner = nullptr;
		for (AFGBuildable* One : AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef())
		{
			if (StoodParts.Contains(One))
			{
				continue;
			}
			Miner = Miner != nullptr ? Miner : Cast<AFGBuildableResourceExtractor>(One);
			TArray<FInventoryStack> Stacks;
			IFGDismantleInterface::Execute_GetDismantleRefund(One, Stacks, false);
			for (const FInventoryStack& Stack : Stacks)
			{
				Back.FindOrAdd(Stack.Item.GetItemClass()) += Stack.NumItems;
			}
		}
		int32 Off = 0;
		for (const ItemAmount& One : MineCost)
		{
			const int32 Got = Back.FindRef(Play->Game.Items[static_cast<int32>(One.Item)]);
			Off += Got == One.Amount ? 0 : 1;
			Report(FString::Printf(TEXT("  %s paid %d returns %d"), *GetNameSafe(Play->Game.Items[static_cast<int32>(One.Item)]), One.Amount, Got));
		}
		Expect(Off == 0 && Back.Num() == static_cast<int32>(MineCost.size()), FString::Printf(TEXT("mine returns what it cost, %d kinds off"), Off));
		Expect(NodeAt(*GetWorld(), IronAt)->IsOccupied() && AreJoined(2), TEXT("node is taken and both inlets are joined"));
		CheckChains(TEXT("mined"));
		UFGPowerConnectionComponent* Socket = Miner != nullptr ? Miner->FindComponentByClass<UFGPowerConnectionComponent>() : nullptr;
		Expect(Socket != nullptr && GivePower(*Socket), TEXT("miner has power"));
	});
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
		UFGSaveSession::Get(GetWorld())->SaveGame(TEXT("fa_autotest_reload"), FOnSaveGameComplete::CreateWeakLambda(this, [this](bool bSaved, const FText&, void*) { bWasSaved = bSaved; }), nullptr);
	});
	Then(10.0, [this] { Expect(bWasSaved, TEXT("game saved")); });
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
	Play->MineCheck.Link.Node = Node;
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
	const auto Routed = RouteLink({From.X, From.Y, From.Z}, Low.Share.Entry);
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
	AFGResourceNode* Node = Play->MineCheck.Link.Node.Get();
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
	const double Fit = Measure([&] { Play->FitMine(*Node); });
	const double Beside = Measure([&] { InletsBeside(*GetWorld(), Aimed); });
	const double Use = Measure([&] { UseOf(*Aimed.Port, Node->GetResourceClass()); });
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
		for (TActorIterator<AFGBuildableStorage> Box(GetWorld()); Box; ++Box)
		{
			Factories[0].Outlets.AddUnique(*Box);
		}
		Expect(Factories[0].Outlets.Num() == 2, FString::Printf(TEXT("%d boxes take the plates"), Factories[0].Outlets.Num()));
	});
	Then(20.0, [this] {
		Factories[0].MadeBefore = MadeBy(Factories[0]);
		MeasuredFrom = GetWorld()->GetTimeSeconds();
	});
	Then(MeasureSeconds, [this] {
		MeasureRates();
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
