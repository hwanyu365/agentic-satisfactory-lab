#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildablePipeline.h"
#include "Buildables/FGBuildableRailroadStation.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "Buildables/FGBuildableWaterPump.h"
#include "CheckActor.h"
#include "Core/RoadDeck.h"
#include "Core/WayDesign.h"
#include "Core/RailPlan.h"
#include "Core/StationPlan.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGCharacterPlayer.h"
#include "FGFreightWagon.h"
#include "FGInventoryComponent.h"
#include "FGLocomotive.h"
#include "FGPipeConnectionComponent.h"
#include "FGPowerConnectionComponent.h"
#include "FGRailroadSubsystem.h"
#include "FGRailroadTimeTable.h"
#include "FGRailroadTrackConnectionComponent.h"
#include "FGTrain.h"
#include "FGWaterVolume.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "WheeledVehicles/FGWheeledVehicle.h"
#include "WheeledVehicles/FGWheeledVehicleMovementComponent.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace DriveCheck
{
const FVector RailAt(-60000.0, -330000.0, 60000.0);
// 가로등 길의 옆. 멀리 떨어진 자리에서는 차가 깨어나지 않고 떠 있다.
const FVector BesideLit(0.0, 15000.0, 0.0);
constexpr double RideSeconds = 90.0;
constexpr double DriveSeconds = 60.0;
constexpr double PumpSeconds = 300.0;
constexpr double WetSeconds = 90.0;
constexpr double Standing = 5.0;
constexpr double WagonGap = 1700.0;
constexpr double TurnWithin = 700.0;
constexpr double StopWithin = 500.0;
constexpr float Throttle = 0.35f;
// 핸들을 꺾은 채 서 있으면 살살 밟아서는 움직이지 않는다.
constexpr float StartThrottle = 1.0f;
constexpr double Rolling = 4.0;
constexpr double Cruise = 25.0;
constexpr double Crawl = 9.0;
constexpr float StillSpeed = 50.0f;
constexpr double BrakeSeconds = 4.0;
constexpr double FellOff = 150.0;
constexpr double SharpTurn = 0.3;
constexpr double SlowWithin = 2500.0;
constexpr double StuckSeconds = 3.0;
constexpr double BackSeconds = 2.5;
constexpr int32 Cargo = 400;
constexpr int32 FluidCargo = 400000;
constexpr double Litres = 1000.0;

template <typename T>
TArray<T*> Of(const TArray<FBuiltPart>& Built)
{
	TArray<T*> Found;
	for (const FBuiltPart& Part : Built)
	{
		if (T* One = Cast<T>(Part.Actor.Get()))
		{
			Found.Add(One);
		}
	}
	return Found;
}

template <typename T>
T* PutOnRail(UWorld& World, const TCHAR* Path, AFGBuildableRailroadTrack& Track, double Offset)
{
	UClass* Class = LoadClass<T>(nullptr, Path);
	FVector At;
	FVector Ahead;
	Track.GetWorldLocationAndDirectionAtDistance(Offset, At, Ahead);
	const FTransform Where(Ahead.Rotation(), At);
	T* One = Class != nullptr ? World.SpawnActorDeferred<T>(Class, Where, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn) : nullptr;
	if (One != nullptr)
	{
		One->SetTrackPosition(FRailroadTrackPosition(&Track, Offset, 1.0f));
		One->FinishSpawning(Where);
	}
	return One;
}

UFGPowerConnectionComponent* PowerOf(const AActor& Building)
{
	TInlineComponentArray<UFGPowerConnectionComponent*> Sockets(&Building);
	for (UFGPowerConnectionComponent* Socket : Sockets)
	{
		if (!Socket->IsHidden())
		{
			return Socket;
		}
	}
	return nullptr;
}
}

// 재는 동안 떨어져 죽으면 운전할 사람이 없다.
void ACheckActor::KeepPlayer()
{
	Then(0.0, [this] {
		AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(GetWorld()->GetFirstPlayerController()->GetPawn());
		if (Player == nullptr)
		{
			Fail(FString::Printf(TEXT("the player is %s"), *GetNameSafe(GetWorld()->GetFirstPlayerController()->GetPawn())));
			return;
		}
		Player->SetCanBeDamaged(false);
		Player->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	});
}

void ACheckActor::StartDrive()
{
	using namespace DriveCheck;
	KeepPlayer();
	StartCrossing();
	const auto Lane = [this](const TCHAR* Name, double Along) {
		const FRoad* Road = Roads.FindByPredicate([&](const FRoad& One) { return One.Place.Name == Name; });
		return Road == nullptr ? FVector::ZeroVector : Road->Place.Site.TransformPosition(FVector(Along, Road->Layout.WidthTiles * TileMeters / 2.0, 0.0) * 100.0);
	};
	const auto Length = [this](const TCHAR* Name) {
		const FRoad* Road = Roads.FindByPredicate([&](const FRoad& One) { return One.Place.Name == Name; });
		return Road == nullptr ? 0.0 : Road->Layout.Slices.size() * TileMeters;
	};
	Then(1.0, [this, Lane, Length] { Drive(TEXT("turns into a junction"), {Lane(TEXT("old"), 6.0), Lane(TEXT("from-old"), -8.0), Lane(TEXT("from-old"), Length(TEXT("from-old")) - 8.0)}); });
	Then(DriveSeconds, [this] { CheckDriven(TEXT("turns into a junction")); });
	for (const TCHAR* Name : {TEXT("over-under"), TEXT("over-under-rail"), TEXT("lit")})
	{
		Then(1.0, [this, Name, Lane, Length] { Drive(Name, {Lane(Name, 6.0), Lane(Name, Length(Name) / 2.0), Lane(Name, Length(Name) - 8.0)}); });
		Then(DriveSeconds, [this, Name] { CheckDriven(Name); });
	}
	Then(1.0, [this] { BuildBend(TEXT("truss-bend"), 3); });
	Then(3.0, [this] {
		// 바깥쪽에서 들어가 굽이 앞에서 꺾기 시작한다.
		DriveBend(TEXT("truss-bend"), {{6.0, -2.0}, {-12.0, -2.0}, {-2.0, 6.0}});
	});
	Then(DriveSeconds, [this] { CheckDriven(TEXT("truss-bend")); });
	Then(1.0, [this] {
		Remove(*GetWorld(), Roads.Last().Place.Built);
		Roads.Pop();
		BuildRound(TEXT("round-bend"));
	});
	Then(3.0, [this] { DriveRound(TEXT("round-bend")); });
	Then(DriveSeconds, [this] {
		const int32 Stuck = Backed;
		CheckDriven(TEXT("round-bend"));
		Expect(Stuck == 0, FString::Printf(TEXT("round-bend passed without backing up (%d)"), Stuck));
	});
	for (std::size_t Design = 0; Design < WayDesigns().size(); ++Design)
	{
		// 가로등은 32 m 마다 하나뿐이라 디자인이 없는 길과 같다.
		if (Design == 1)
		{
			continue;
		}
		const FString Name = FString::Printf(TEXT("late-bend%d"), static_cast<int32>(Design));
		Then(1.0, [this, Name, Design] {
			Remove(*GetWorld(), Roads.Last().Place.Built);
			Roads.Pop();
			BuildBend(*Name, Design);
		});
		Then(3.0, [this, Name] { DriveBend(*Name, {{6.0, 0.0}, {0.0, 0.0}}); });
		Then(DriveSeconds, [this, Name] {
			const int32 Stuck = Backed;
			CheckDriven(*Name);
			Expect(Stuck == 0, FString::Printf(TEXT("%s passed without backing up (%d)"), *Name, Stuck));
		});
	}
	Then(1.0, [this] { BuildRailTrip(); });
	Then(3.0, [this] {
		if (Stations.IsEmpty())
		{
			Finish();
		}
	});
	Then(0.0, [this] { ForkFrom(Stations[0].RailSite.TransformPosition(FVector(4100.0, 850.0, 20.0)), Stations[0].RailSite.Rotator().Yaw, 70.0, false, TEXT("branch")); });
	Then(3.0, [this] {
		Stations.Last().Rail = Roads.Last().Place.Built;
		BuildStation(Stations.Last());
	});
	Then(3.0, [this] {
		for (const FStation& Station : Stations)
		{
			PowerStation(Station);
		}
		SendTrain(Stations[0], true);
	});
	Until(RideSeconds, [this] { return HasDocked(Stations[0], true); }, [this] { CheckTrain(Stations[0], true); });
	Then(1.0, [this] { SendTrain(Stations[1], false); });
	Until(RideSeconds, [this] { return HasDocked(Stations[1], false); }, [this] { CheckTrain(Stations[1], false); });
	Then(0.0, [this] { BuildAtWater(); });
	Until(PumpSeconds, [this] { return HasWater(); }, [this] { MeasureWater(); });
}

// 가로등 길의 옆에 디자인을 얹은 꺾인 도로를 짓는다.
void ACheckActor::BuildBend(const TCHAR* Name, std::size_t Design)
{
	const FRoad* Lit = Roads.FindByPredicate([](const FRoad& One) { return One.Place.Name == TEXT("lit"); });
	if (Lit == nullptr)
	{
		Fail(FString::Printf(TEXT("%s has no lit road beside it"), Name));
		return;
	}
	FRoad Bent;
	Bent.Place.Name = Name;
	Bent.Place.Site = FTransform(Lit->Place.Site.GetRotation(), Lit->Place.Site.TransformPosition(DriveCheck::BesideLit));
	Bent.Layout.WidthTiles = 2;
	Bent.Layout.Slices = RoadSlices(72.0, 72.0, 2);
	Bent.Layout.Levels.assign(Bent.Layout.Slices.size() + 1, 0);
	Bent.Place.Plan = std::get<Plan>(MakeRoad(Bent.Layout, {2, false, false, true, Design}, Game.Catalog));
	const FBuildOutcome Outcome = Build(*GetWorld(), Game, Bent.Place.Plan, Bent.Place.Site, {});
	Bent.Place.Built = Outcome.Built;
	Roads.Add(Bent);
	if (!Outcome.bSucceeded || !BendOf(Bent.Layout))
	{
		Fail(FString::Printf(TEXT("%s build: "), Name) + Outcome.Problem);
		return;
	}
	CheckDesign(Bent);
}

// 가로등 길의 옆에 둥글게 굽는 도로를 짓는다.
void ACheckActor::BuildRound(const TCHAR* Name)
{
	const FRoad* Lit = Roads.FindByPredicate([](const FRoad& One) { return One.Place.Name == TEXT("lit"); });
	if (Lit == nullptr)
	{
		Fail(FString::Printf(TEXT("%s has no lit road beside it"), Name));
		return;
	}
	FRoad Bent;
	Bent.Place.Name = Name;
	Bent.Place.Site = FTransform(Lit->Place.Site.GetRotation(), Lit->Place.Site.TransformPosition(DriveCheck::BesideLit));
	Bent.Layout.WidthTiles = 2;
	Bent.Layout.Slices = RoadSlices(72.0, 72.0, 2);
	const bool bRound = RoundCorner(Bent.Layout);
	Bent.Layout.Levels.assign(Bent.Layout.Slices.size() + 1, 0);
	Bent.Place.Plan = std::get<Plan>(MakeRoad(Bent.Layout, {2, false, true, true, 1, true}, Game.Catalog));
	const FBuildOutcome Outcome = Build(*GetWorld(), Game, Bent.Place.Plan, Bent.Place.Site, {});
	Bent.Place.Built = Outcome.Built;
	Roads.Add(Bent);
	if (!Outcome.bSucceeded || !bRound)
	{
		Fail(FString::Printf(TEXT("%s build: "), Name) + Outcome.Problem);
		return;
	}
	CheckDesign(Bent);
}

// 오른쪽 차로의 가운데를 따라 굽이를 돈다.
void ACheckActor::DriveRound(const TCHAR* Name)
{
	constexpr double Lane = 3.0;
	const FRoad* Bent = Roads.FindByPredicate([&](const FRoad& One) { return One.Place.Name == Name; });
	if (Bent == nullptr)
	{
		return;
	}
	const std::vector<DeckPoint> Points = DeckLine(Bent->Layout);
	TArray<FVector> Trip;
	for (std::size_t Index = 1; Index + 1 < Points.size(); ++Index)
	{
		const DeckPoint& One = Points[Index];
		Trip.Add(Bent->Place.Site.TransformPosition(FVector(One.At.X + One.Right.X * Lane, One.At.Y + One.Right.Y * Lane, 0.0) * 100.0));
	}
	Drive(Name, Trip);
}

// 첫 자리는 길의 시작에서, 나머지는 굽이의 가운데에서 잰다. 그다음에는 나가는 길의 가운데를 따라 끝까지 간다.
void ACheckActor::DriveBend(const TCHAR* Name, TArray<FVector2D> Turns)
{
	const FRoad* Bent = Roads.FindByPredicate([&](const FRoad& One) { return One.Place.Name == Name; });
	if (Bent == nullptr)
	{
		return;
	}
	const WayTurn Turn = *BendOf(Bent->Layout);
	const RoadSlice& Last = Bent->Layout.Slices.back();
	const auto At = [&](double X, double Y) { return Bent->Place.Site.TransformPosition(FVector(X, Y, 0.0) * 100.0); };
	TArray<FVector> Trip{At(Turns[0].X, Turn.Center.Y + Turns[0].Y)};
	for (int32 Index = 1; Index < Turns.Num(); ++Index)
	{
		Trip.Add(At(Turn.Center.X + Turns[Index].X, Turn.Center.Y + Turns[Index].Y));
	}
	Trip.Add(At(Last.X, Turn.Center.Y + 20.0));
	Trip.Add(At(Last.X, Last.Y - 4.0));
	Drive(Name, Trip);
}

// 굽이와 비탈을 지나 곧은 선로로 이어지는 선로와, 그 끝의 역.
void ACheckActor::BuildRailTrip()
{
	using namespace DriveCheck;
	FRoad Bend;
	Bend.Place.Name = TEXT("bend");
	Bend.Place.Site = FTransform(RailAt);
	Bend.Layout.WidthTiles = 2;
	Bend.Layout.Slices = RailSlices(120.0, 64.0, 2);
	RoundCorner(Bend.Layout);
	Bend.Layout.Raised.assign(Bend.Layout.Slices.size(), true);
	const std::vector<double> Ground(Bend.Layout.Slices.size(), 0.0);
	std::vector<double> Hill = Ground;
	for (std::size_t Slice = 3; Slice < 6; ++Slice)
	{
		Hill[Slice] = 3.0;
	}
	Bend.Layout.Levels = RoadLevels(Bend.Layout.Slices, Hill, 1, true);
	Bend.Place.Plan = std::get<Plan>(MakeRail(Bend.Layout, {false, true, 4, 0, false, true}, Game.Catalog));
	BuildRail(Bend);
	Roads.Add(Bend);
	CheckDesign(Bend);

	const TArray<AFGBuildableRailroadTrack*> Tracks = Of<AFGBuildableRailroadTrack>(Bend.Place.Built);
	const TOptional<FTransform> Open = Tracks.IsEmpty() ? TOptional<FTransform>() : OpenRailEnd(*GetWorld(), Tracks.Last()->GetConnection(1)->GetConnectorLocation(), 1000.0, false);
	if (!Open)
	{
		Fail(TEXT("bend has no open end"));
		return;
	}
	Stations.SetNum(2);
	Stations[0].Name = TEXT("ahead");
	Stations[1].Name = TEXT("branch-end");
	for (FStation& Station : Stations)
	{
		Station.Cars = 1;
		Station.Hall.Built = true;
	}
	Stations[1].Hall.Open = true;
	const FTransform Straight(Open->GetRotation(), Open->TransformPosition(FVector(0.0, -800.0, 0.0)));
	Stations[0].RailSite = Straight;
	Stations[0].Rail = LayRail(TEXT("straight"), Straight);
	BuildStation(Stations[0]);
}

void ACheckActor::PowerStation(const FStation& Station)
{
	using namespace DriveCheck;
	for (AFGBuildableRailroadStation* One : Of<AFGBuildableRailroadStation>(Station.Built))
	{
		UFGPowerConnectionComponent* Socket = PowerOf(*One);
		if (Socket == nullptr || !GivePower(*Socket))
		{
			Fail(Station.Name + TEXT(" power"));
		}
	}
}

// 첫 기차는 역에서 싣고, 다음 기차는 실은 것을 내린다.
void ACheckActor::SendTrain(const FStation& Station, bool bLoads)
{
	using namespace DriveCheck;
	const FRoad* Bend = Roads.FindByPredicate([](const FRoad& Road) { return Road.Place.Name == TEXT("bend"); });
	const TArray<AFGBuildableRailroadTrack*> Tracks = Of<AFGBuildableRailroadTrack>(Bend != nullptr ? Bend->Place.Built : Station.Rail);
	const TArray<AFGBuildableRailroadStation*> Stops = Of<AFGBuildableRailroadStation>(Station.Built);
	const TArray<AFGBuildableTrainPlatformCargo*> Docks = Of<AFGBuildableTrainPlatformCargo>(Station.Built);
	AFGBuildableRailroadTrack* Start = Tracks.IsEmpty() ? nullptr : Tracks[0];
	if (Start == nullptr || Stops.Num() != 1 || Docks.Num() != 1 || Start->GetLength() < WagonGap + 850.0)
	{
		Fail(FString::Printf(TEXT("%s no trip: tracks %d first %.0f cm stations %d platforms %d"), *Station.Name, Tracks.Num(), Start != nullptr ? Start->GetLength() : 0.0f, Stops.Num(), Docks.Num()));
		return;
	}
	Engine = PutOnRail<AFGLocomotive>(*GetWorld(), TEXT("/Game/FactoryGame/Buildable/Vehicle/Train/Locomotive/BP_Locomotive.BP_Locomotive_C"), *Start, WagonGap + 850.0);
	Wagon = PutOnRail<AFGFreightWagon>(*GetWorld(), TEXT("/Game/FactoryGame/Buildable/Vehicle/Train/Wagon/BP_FreightWagon.BP_FreightWagon_C"), *Start, 850.0);
	if (Engine == nullptr || Wagon == nullptr)
	{
		Fail(Station.Name + TEXT(" no train"));
		return;
	}
	AFGRailroadSubsystem::Get(GetWorld())->CoupleTrains(Engine, Wagon);
	const TSubclassOf<UFGItemDescriptor> Load = TrainLoad(Station);
	Docks[0]->SetIsInLoadMode(bLoads);
	(bLoads ? Docks[0]->GetInventory() : Wagon->GetFreightInventory())->AddStack(FInventoryStack(Station.bFluid ? FluidCargo : FMath::Min(Cargo, UFGItemDescriptor::GetStackSize(Load)), Load), true);
	AFGTrain* Train = Engine->GetTrain();
	AFGRailroadTimeTable* Table = Train != nullptr ? Train->NewTimeTable() : nullptr;
	if (Table == nullptr)
	{
		Fail(Station.Name + TEXT(" no time table"));
		return;
	}
	FTimeTableStop Stop;
	Stop.Station = Stops[0]->GetStationIdentifier();
	Table->AddStop(0, Stop);
	Train->SetSelfDrivingEnabled(true);
	bDocked = false;
}

TSubclassOf<UFGItemDescriptor> ACheckActor::TrainLoad(const FStation& Station) const { return Game.ProductOf(Station.bFluid ? Product::LiquidFuel : Product::IronPlate); }

bool ACheckActor::HasRidden() const { return Engine == nullptr || (Riding.IsEmpty() && Engine->GetVelocity().Size() < DriveCheck::Standing); }

bool ACheckActor::HasDocked(const FStation& Station, bool bLoads) const
{
	const TArray<AFGBuildableTrainPlatformCargo*> Docks = DriveCheck::Of<AFGBuildableTrainPlatformCargo>(Station.Built);
	if (Engine == nullptr || Wagon == nullptr || Docks.IsEmpty())
	{
		return true;
	}
	const TSubclassOf<UFGItemDescriptor> Load = TrainLoad(Station);
	const int32 OnWagon = Wagon->GetFreightInventory()->GetNumItems(Load);
	const int32 OnDock = Docks[0]->GetInventory()->GetNumItems(Load);
	return bDocked && (bLoads ? OnWagon > 0 && OnDock == 0 : OnWagon == 0 && OnDock > 0);
}

// 처음 고인 물이 떨어진 뒤에도 돌아야 하므로 얼마 동안 이어지는지 본다.
bool ACheckActor::HasWater()
{
	const TArray<AFGBuildableGeneratorFuel*> Burners = DriveCheck::Of<AFGBuildableGeneratorFuel>(Factories.Last().Built);
	const double Now = GetWorld()->GetTimeSeconds();
	if (Burners.IsEmpty() || Burners.ContainsByPredicate([](const AFGBuildableGeneratorFuel* One) { return !One->IsProducing(); }))
	{
		WetSince = -1.0;
		return false;
	}
	WetSince = WetSince < 0.0 ? Now : WetSince;
	return Now - WetSince > DriveCheck::WetSeconds;
}

void ACheckActor::CheckTrain(const FStation& Station, bool bLoads)
{
	using namespace DriveCheck;
	const TArray<AFGBuildableTrainPlatformCargo*> Docks = Of<AFGBuildableTrainPlatformCargo>(Station.Built);
	if (Engine == nullptr || Wagon == nullptr || Engine->GetTrain() == nullptr || Docks.IsEmpty())
	{
		Fail(Station.Name + TEXT(" lost its train"));
		return;
	}
	const TSubclassOf<UFGItemDescriptor> Load = TrainLoad(Station);
	const int32 OnWagon = Wagon->GetFreightInventory()->GetNumItems(Load);
	const int32 OnDock = Docks[0]->GetInventory()->GetNumItems(Load);
	const double Away = FVector::Dist(Engine->GetActorLocation(), Of<AFGBuildableRailroadStation>(Station.Built)[0]->GetActorLocation()) / 100.0;
	const bool bMoved = bLoads ? OnWagon > 0 && OnDock == 0 : OnWagon == 0 && OnDock > 0;
	Expect(bDocked && bMoved && Away < 15.0 && !Engine->IsDerailed() && !Wagon->IsDerailed(), FString::Printf(TEXT("train to %s docked %d %s wagon %d platform %d, %.0f m from the station, derailed %d, error %d"), *Station.Name, bDocked, bLoads ? TEXT("loading") : TEXT("unloading"), OnWagon, OnDock, Away, Engine->IsDerailed(), static_cast<int32>(Engine->GetTrain()->GetSelfDrivingError())));
	// 정차해 있는 기차를 치우면 게임이 멈춘다.
	Engine = nullptr;
	Wagon = nullptr;
}

// 자율 주행은 신호를 따르고 전환기를 스스로 돌린다. 역에 서면 치울 수 없으므로 마지막 자리를 지나면 끈다.
void ACheckActor::Ride(AFGBuildableRailroadTrack& Start, const FStation& Station, const TArray<FVector>& Through)
{
	using namespace DriveCheck;
	const TArray<AFGBuildableRailroadStation*> Stops = Of<AFGBuildableRailroadStation>(Station.Built);
	PowerStation(Station);
	Engine = PutOnRail<AFGLocomotive>(*GetWorld(), TEXT("/Game/FactoryGame/Buildable/Vehicle/Train/Locomotive/BP_Locomotive.BP_Locomotive_C"), Start, Start.GetLength() / 2.0);
	AFGTrain* Train = Engine != nullptr ? Engine->GetTrain() : nullptr;
	AFGRailroadTimeTable* Table = Train != nullptr && Stops.Num() == 1 ? Train->NewTimeTable() : nullptr;
	if (Table == nullptr)
	{
		Fail(FString::Printf(TEXT("no ride: engine %d train %d stations %d"), Engine != nullptr, Train != nullptr, Stops.Num()));
		return;
	}
	FTimeTableStop Stop;
	Stop.Station = Stops[0]->GetStationIdentifier();
	Table->AddStop(0, Stop);
	Train->SetSelfDrivingEnabled(true);
	Riding = Through;
	Rode = GetWorld()->GetTimeSeconds();
}

void ACheckActor::CheckRide()
{
	if (Engine == nullptr)
	{
		Fail(TEXT("the ride lost its train"));
		return;
	}
	Expect(Riding.IsEmpty() && !Engine->IsDerailed(), FString::Printf(TEXT("ride went round in %.0f s, %d places left, at %s, speed %.0f, power %d, derailed %d, error %d"), Rode, Riding.Num(), *Engine->GetActorLocation().ToCompactString(), Engine->GetVelocity().Size() / 100.0, Engine->HasPower(), Engine->IsDerailed(), Engine->GetTrain() != nullptr ? static_cast<int32>(Engine->GetTrain()->GetSelfDrivingError()) : -1));
	Riding.Empty();
	Engine->Destroy();
	Engine = nullptr;
}

void ACheckActor::Drive(const TCHAR* Name, const TArray<FVector>& Turns, bool bTanker)
{
	using namespace DriveCheck;
	if (Turns.Contains(FVector::ZeroVector))
	{
		Fail(FString::Printf(TEXT("%s has no road"), Name));
		return;
	}
	AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(GetWorld()->GetFirstPlayerController()->GetPawn());
	UClass* Class = LoadClass<AFGWheeledVehicle>(nullptr, bTanker ? TEXT("/Game/FactoryGame/Buildable/Vehicle/Truck/BP_FluidTruck.BP_FluidTruck_C") : TEXT("/Game/FactoryGame/Buildable/Vehicle/Truck/BP_Truck.BP_Truck_C"));
	const FTransform Where((Turns[1] - Turns[0]).Rotation(), Turns[0] + FVector(0.0, 0.0, 250.0));
	if (Player == nullptr || Class == nullptr)
	{
		Fail(FString::Printf(TEXT("%s no driver (%s) or truck %d"), Name, *GetNameSafe(GetWorld()->GetFirstPlayerController()->GetPawn()), Class == nullptr));
		return;
	}
	Player->TeleportTo(Turns[0] + FVector(0.0, 0.0, 600.0), Where.Rotator());
	FActorSpawnParameters Always;
	Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Car = GetWorld()->SpawnActor<AFGWheeledVehicle>(Class, Where, Always);
	const TSubclassOf<UFGItemDescriptor> Coal = Game.Used[static_cast<std::size_t>(RecipeKind::CoalPower)];
	if (Car == nullptr || Car->GetFuelInventory() == nullptr)
	{
		Fail(FString::Printf(TEXT("%s no truck"), Name));
		if (Car != nullptr)
		{
			Car->Destroy();
			Car = nullptr;
		}
		return;
	}
	Car->GetFuelInventory()->AddStack(FInventoryStack(UFGItemDescriptor::GetStackSize(Coal), Coal), true);
	if (!Car->DriverEnter(Player))
	{
		Fail(FString::Printf(TEXT("%s cannot enter the truck"), Name));
		Car->Destroy();
		Car = nullptr;
		return;
	}
	RoadFloor = Turns[0].Z;
	for (const FVector& Turn : Turns)
	{
		RoadFloor = FMath::Min(RoadFloor, Turn.Z);
	}
	Turning = Turns;
	Turning.RemoveAt(0);
	Backed = 0;
	BackUntil = 0.0;
	LastMoved = GetWorld()->GetTimeSeconds() + StuckSeconds;
	CarFloor = Car->GetActorLocation().Z;
}

void ACheckActor::Steer()
{
	using namespace DriveCheck;
	if (Engine != nullptr && Engine->GetTrain() != nullptr)
	{
		bDocked |= Engine->GetTrain()->IsDocked();
	}
	if (Engine != nullptr && !Riding.IsEmpty())
	{
		constexpr double Passing = 1500.0;
		if (FVector::Dist(Engine->GetActorLocation(), Riding[0]) < Passing)
		{
			Riding.RemoveAt(0);
			if (Riding.IsEmpty())
			{
				Rode = GetWorld()->GetTimeSeconds() - Rode;
				Engine->GetTrain()->SetSelfDrivingEnabled(false);
			}
		}
	}
	if (Car == nullptr)
	{
		return;
	}
	CarFloor = FMath::Min(CarFloor, Car->GetActorLocation().Z);
	UFGWheeledVehicleMovementComponent* Wheels = Car->GetVehicleMovementComponent();
	const double Now = GetWorld()->GetTimeSeconds();
	if (Turning.IsEmpty())
	{
		LastMoved = Now;
		// 멈춘 차에 브레이크를 밟으면 뒤로 간다.
		Wheels->SetThrottleInput(0.0f);
		Wheels->SetBrakeInput(Wheels->GetForwardSpeed() > StillSpeed ? 1.0f : 0.0f);
		Wheels->SetHandbrakeInput(true);
		return;
	}
	Wheels->SetHandbrakeInput(false);
	const FVector Way = Car->GetActorTransform().InverseTransformPosition(Turning[0]);
	if (Way.Size2D() < (Turning.Num() > 1 ? TurnWithin : StopWithin))
	{
		Turning.RemoveAt(0);
		// 도착하면 멈출 시간만 두고 다음 단계로 간다.
		Due = Turning.IsEmpty() ? FMath::Min(Due, Now + BrakeSeconds) : Due;
		return;
	}
	const double Speed = FMath::Abs(Car->GetSpeedInKMH());
	const double Angle = FMath::Atan2(Way.Y, Way.X);
	const float Turned = static_cast<float>(FMath::Clamp(Angle * 1.5, -1.0, 1.0));
	LastMoved = Speed > 1.0 ? Now : LastMoved;
	if (Now > BackUntil && Now - LastMoved > StuckSeconds)
	{
		++Backed;
		ReportTouching();
		BackUntil = Now + BackSeconds;
		LastMoved = BackUntil;
	}
	if (Now < BackUntil)
	{
		Wheels->SetThrottleInput(0.0f);
		Wheels->SetBrakeInput(Speed < Rolling ? StartThrottle : Throttle);
		Wheels->SetSteeringInput(-Turned);
		return;
	}
	const bool bTurnsNext = Turning.Num() > 1 && ((Turning[0] - Car->GetActorLocation()).GetSafeNormal2D() | (Turning[1] - Turning[0]).GetSafeNormal2D()) < FMath::Cos(SharpTurn);
	const double Limit = FMath::Abs(Angle) > SharpTurn || (bTurnsNext && Way.Size2D() < SlowWithin) ? Crawl : Cruise;
	Wheels->SetThrottleInput(Speed < Rolling ? StartThrottle : Speed < Limit ? Throttle : 0.0f);
	Wheels->SetBrakeInput(Speed > Limit + 3.0 ? Throttle : 0.0f);
	Wheels->SetSteeringInput(Turned);
}

// 멈춘 차에 무엇이 닿아 있는지 남긴다.
void ACheckActor::ReportTouching()
{
	const FBox Shape = Car->CalculateComponentsBoundingBoxInLocalSpace(false);
	TArray<FOverlapResult> Touching;
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Skip;
	Skip.AddIgnoredActor(Car);
	GetWorld()->OverlapMultiByObjectType(Touching, Car->GetActorTransform().TransformPosition(Shape.GetCenter()), Car->GetActorQuat(), Objects, FCollisionShape::MakeBox(Shape.GetExtent() + FVector(20.0)), Skip);
	TSet<FString> Names;
	for (const FOverlapResult& One : Touching)
	{
		if (One.GetComponent() != nullptr && One.GetComponent()->GetCollisionResponseToChannel(ECC_Vehicle) == ECR_Block)
		{
			Names.Add(GetNameSafe(One.GetActor()) + TEXT("/") + GetNameSafe(One.GetComponent()));
		}
	}
	UFGWheeledVehicleMovementComponent* Wheels = Car->GetVehicleMovementComponent();
	Report(FString::Printf(TEXT("  truck stuck at %s heading %.0f speed %.0f throttle %.2f hand %d gear %d rpm %.0f fuel %d (%d) docked %s driven %d, touching %s"), *Car->GetActorLocation().ToCompactString(), Car->GetActorRotation().Yaw, Wheels->GetForwardSpeed(), Wheels->GetThrottleInput(), Wheels->GetHandbrakeInput(), Wheels->GetCurrentGear(), Wheels->GetEngineRotationSpeed(), Car->GetFuelInventory()->GetNumItems(nullptr), Car->HasFuel(), *GetNameSafe(Car->GetCurrentlyDockingStationActor()), Car->GetController() != nullptr, *FString::Join(Names.Array(), TEXT(", "))));
}

void ACheckActor::CheckDriven(const TCHAR* Name)
{
	if (Car == nullptr)
	{
		Fail(FString::Printf(TEXT("truck %s was not driven"), Name));
		return;
	}
	const FString Line = FString::Printf(TEXT("truck %s: turns left %d, backed %d, at %s, lowest %.0f over %.0f"), Name, Turning.Num(), Backed, *Car->GetActorLocation().ToCompactString(), CarFloor, RoadFloor);
	Expect(Turning.IsEmpty() && CarFloor > RoadFloor - DriveCheck::FellOff, Line);
	Turning.Empty();
	Car->DriverLeave();
	Car->Destroy();
	Car = nullptr;
}

void ACheckActor::BuildAtWater()
{
	Request One;
	One.Item = Product::CoalPower;
	One.PerMinute = LineRateOf(One, Game.Catalog).value_or(0.0) * 2;
	One.Style = 3;
	Add(TEXT("at-water"), One);
	Factories.Last().Site.AddToTranslation(FVector(80000.0, 0.0, 0.0));
	BuildAll();
	FFactory& Factory = Factories.Last();
	AFGWaterVolume* Water = nullptr;
	for (TActorIterator<AFGWaterVolume> Volume(GetWorld()); Volume && Water == nullptr; ++Volume)
	{
		Water = *Volume;
	}
	UClass* Class = LoadClass<AFGBuildableWaterPump>(nullptr, TEXT("/Game/FactoryGame/Buildable/Factory/WaterPump/Build_WaterPump.Build_WaterPump_C"));
	const FTransform Where(Factory.Site.GetLocation() - FVector(5000.0, 0.0, 300.0));
	AFGBuildableWaterPump* Pump = Class != nullptr ? Cast<AFGBuildableWaterPump>(AFGBuildableSubsystem::Get(GetWorld())->BeginSpawnBuildable(Class, Where)) : nullptr;
	if (Water == nullptr || Pump == nullptr || Factory.Pipes.IsEmpty())
	{
		Fail(FString::Printf(TEXT("water %d pump %d inlet %d"), Water != nullptr, Pump != nullptr, Factory.Pipes.Num()));
		return;
	}
	Pump->SetExtractableResource(Water);
	Pump->FinishSpawning(Where);
	UFGPipeConnectionComponent* Mouth = Pump->FindComponentByClass<UFGPipeConnectionComponent>();
	UFGPowerConnectionComponent* Socket = DriveCheck::PowerOf(*Pump);
	if (Mouth == nullptr || Socket == nullptr || !GivePower(*Socket))
	{
		Fail(FString::Printf(TEXT("pump mouth %d socket %d"), Mouth != nullptr, Socket != nullptr));
		return;
	}
	Mouth->SetConnection(Factory.Pipes[0].Port.Get());
	Factory.Pipes.Reset();
}

void ACheckActor::MeasureWater()
{
	const FFactory& Factory = Factories.Last();
	int32 Running = 0;
	int32 Burners = 0;
	double Megawatts = 0.0;
	for (const AFGBuildableGeneratorFuel* Burner : DriveCheck::Of<AFGBuildableGeneratorFuel>(Factory.Built))
	{
		++Burners;
		Running += Burner->IsProducing() ? 1 : 0;
		Megawatts += Burner->IsProducing() ? Burner->GetPowerProductionCapacity() : 0.0;
	}
	Expect(Burners == Factory.Plan.Lines && Running == Burners && FMath::IsNearlyEqual(Megawatts, Factory.Plan.MaxPerMinute, 0.1), FString::Printf(TEXT("water pump feeds %d of %d generators, %.0f of %.0f MW"), Running, Burners, Megawatts, Factory.Plan.MaxPerMinute));
	DescribeFlow(Factory);
}
