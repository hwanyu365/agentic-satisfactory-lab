#include "Buildables/FGBuildableConveyorBelt.h"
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
constexpr double Heading = 180.0;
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
	One.PerMinute = LineRateOf(One, Known).value_or(0.0);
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
		Port->ClearConnection();
		One.Box->Destroy();
	}
	Expect(Factory.Inlets.Num() == 1 && MineInlet.IsValid(), TEXT("one empty inlet"));
	Factory.Inlets.Reset();
}

void ACheckActor::PutBarrier(const FVector& Center)
{
	Plan One;
	Placement Floor;
	Floor.Kind = Part::Floor;
	One.Placements.push_back(Floor);
	Loose = Build(*GetWorld(), Game, One, FTransform(Center - FVector(400.0, 400.0, 0.0)), {}).Built;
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
		PutBarrier(MineMiddle + FVector(0.0, 0.0, 50.0));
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
	Then(0.0, [this] { Expect(!NodeAt(*GetWorld(), IronAt)->IsOccupied() && !MineInlet->IsConnected(), TEXT("node and inlet are free after a broken build")); });

	OpenWay(EMenuPage::Mine, 0.0, TEXT("mine again"));
	ClickWay(TEXT("iron"), IronAt, false);
	Then(0.0, [this, Inlet] { AimAt(Inlet); });
	Then(1.0, [this] {
		const FHudState Hud = Play->HudState();
		Expect(Hud.Snap.ToString() == TEXT("분당 30개") && Hud.Title.ToString().Contains(TEXT("Mk.1")), FString::Printf(TEXT("shows %s, %s, %s"), *Hud.Title.ToString(), *Hud.Snap.ToString(), *Hud.Advice.ToString()));
		Expect(Play->MineCheck.Link.Poles.Num() > 0, FString::Printf(TEXT("%d belt poles, %d joints"), Play->MineCheck.Link.Poles.Num(), static_cast<int32>(Play->MineCheck.Link.Route.Joints.size())));
		const LinkRoute& Route = Play->MineCheck.Link.Route;
		const double Turn = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Route.OutX * Route.IntoX + Route.OutY * Route.IntoY, -1.0, 1.0)));
		Expect(Turn > 30.0, FString::Printf(TEXT("belt bends %.0f degrees"), Turn));
		const std::optional<double>& Need = Play->MineCheck.Need;
		Expect(Need && FMath::IsNearlyEqual(*Need, 30.0, 0.01) && Play->MineCheck.Most == 60.0 && Hud.Advice.ToString().Contains(TEXT("30개가 남습니다")), FString::Printf(TEXT("inlet needs %.2f of %.0f"), Need.value_or(-1.0), Play->MineCheck.Most));
		MineCost = Play->RoadCheck.Cost;
		StoodParts = TSet<AFGBuildable*>(AFGBuildableSubsystem::Get(GetWorld())->GetAllBuildablesRef());
	});
	ClickWay(TEXT("mine"), Inlet, true);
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
		Expect(NodeAt(*GetWorld(), IronAt)->IsOccupied() && MineInlet->IsConnected(), TEXT("node is taken and the inlet is joined"));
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
		Reattach(Factories[0]);
		for (TActorIterator<AFGBuildableStorage> Box(GetWorld()); Box; ++Box)
		{
			Factories[0].Outlets.AddUnique(*Box);
		}
		Expect(Factories[0].Outlets.Num() == 1, FString::Printf(TEXT("%d boxes take the plates"), Factories[0].Outlets.Num()));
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
