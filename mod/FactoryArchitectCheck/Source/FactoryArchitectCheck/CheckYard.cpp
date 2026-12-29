#include "Buildables/FGBuildableDockingStation.h"
#include "Camera/CameraActor.h"
#include "CheckActor.h"
#include "Core/Facade.h"
#include "Core/StationPlan.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGFactoryConnectionComponent.h"
#include "FGInventoryComponent.h"
#include "FGPipeConnectionComponent.h"
#include "FGPowerConnectionComponent.h"
#include "Game/PipeFinder.h"
#include "WheeledVehicles/FGDockingStationIdentifier.h"
#include "WheeledVehicles/FGVehiclePathNode.h"
#include "WheeledVehicles/FGWheeledVehicle.h"

#include <algorithm>

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace YardCheck
{
const FVector RoadAt(-120000.0, -260000.0, 60000.0);
constexpr double Tall = 1250.0;
constexpr double SameSpot = 30.0;
constexpr double ArriveSeconds = 45.0;
constexpr double LoadSeconds = 25.0;
constexpr double LeaveSeconds = 40.0;

TArray<AFGBuildableDockingStation*> StopsOf(const TArray<FBuiltPart>& Built)
{
	TArray<AFGBuildableDockingStation*> Found;
	for (const FBuiltPart& Part : Built)
	{
		if (AFGBuildableDockingStation* One = Cast<AFGBuildableDockingStation>(Part.Actor.Get()))
		{
			Found.Add(One);
		}
	}
	return Found;
}

template <typename T>
int32 CountOf(UWorld& World)
{
	int32 Count = 0;
	for (TActorIterator<T> One(&World); One; ++One)
	{
		++Count;
	}
	return Count;
}
}

void ACheckActor::StartYards()
{
	using namespace YardCheck;
	KeepPlayer();
	Then(1.0, [this] {
		PathNodes = CountOf<AFGVehiclePathNode>(*GetWorld());
		StopNames = CountOf<AFGDockingStationIdentifier>(*GetWorld());
		PutYard(TEXT("lit-3"), {{2, false, false, true, 1}, 20, 37.0, 81.0, 14.0, 3});
		PutYard(TEXT("lit-1-left"), {{2, false, true, true, 1}, 16, 90.0, 66.0, 2.0, 1});
		PutYard(TEXT("narrow-1"), {{1, false, false, true, 0}, 12, 0.0, 50.0, 6.0, 1});
		PutYard(TEXT("far-end-3"), {{2, false, false, true, 0}, 16, 200.0, 127.0, 14.0, 3});
		PutYard(TEXT("glass"), {{2, false, false, true, 2}, 12, 0.0, 50.0, 6.0, 1, true});
		PutYard(TEXT("hall-2"), {{2, false, false, true, 1}, 20, 0.0, 64.0, 14.0, 2, false, {true, 1, 0, false, Facades().size() - 1}});
		PutYard(TEXT("shed-2"), {{2, false, false, true, 1}, 20, 0.0, 64.0, 14.0, 2, false, {true, 1, 6, true}});
		PutYard(TEXT("fluid-2"), {{2, false, false, true, 1}, 20, 0.0, 64.0, 14.0, 2, false, {}, true});
		PipeStops(6);
	});
	Then(3.0, [this] {
		for (const FYard& Yard : Yards)
		{
			CheckYard(Yard);
		}
	});
	Snap(TEXT("fluid yard"), [this] {
		const FTransform& Site = Yards[6].Site;
		const FVector Eye = Site.TransformPosition(FVector(6500.0, -1500.0, 2200.0));
		Camera->SetActorLocationAndRotation(Eye, (Site.TransformPosition(FVector(1800.0, 4000.0, 300.0)) - Eye).Rotation());
	});
	for (const bool bRoad : {false, true})
	{
		Snap(bRoad ? TEXT("faced yard road") : TEXT("faced yard"), [this, bRoad] {
			const FTransform& Site = Yards[4].Site;
			const FVector Eye = Site.TransformPosition(FVector(bRoad ? -3000.0 : 6500.0, -2500.0, 1400.0));
			Camera->SetActorLocationAndRotation(Eye, (Site.TransformPosition(FVector(1600.0, 3500.0, 900.0)) - Eye).Rotation());
		});
	}
	Snap(TEXT("shed yard"), [this] {
		const FTransform& Site = Yards[5].Site;
		const FVector Eye = Site.TransformPosition(FVector(-3000.0, -2500.0, 1400.0));
		Camera->SetActorLocationAndRotation(Eye, (Site.TransformPosition(FVector(1600.0, 3500.0, 700.0)) - Eye).Rotation());
	});
	const auto Trip = [this](int32 Yard, int32 Stop, bool bBack) {
		Then(1.0, [this, Yard, Stop, bBack] { DriveIn(Yard, Stop, bBack); });
		Then(ArriveSeconds, [this, Yard, Stop, bBack] { CheckArrived(Yard, Stop, bBack); });
		Then(LoadSeconds, [this, Yard, Stop, bBack] { DriveOut(Yard, Stop, bBack); });
		Then(LeaveSeconds, [this] { CheckDriven(TEXT("leaves the yard")); });
	};
	// 달리지 않고 정차점에 바로 세운다.
	Then(1.0, [this] { StandAt(2, 0); });
	Then(ArriveSeconds, [this] { CheckArrived(2, 0, false); });
	Then(LoadSeconds, [this] { DriveOut(2, 0, false); });
	Then(LeaveSeconds, [this] { CheckDriven(TEXT("leaves the yard after standing")); });
	for (const int32 Yard : {1, 2})
	{
		Trip(Yard, 0, false);
		Trip(Yard, 0, true);
	}
	Trip(0, 0, false);
	Trip(0, 2, true);
	Trip(4, 1, false);
	Trip(4, 0, true);
	Trip(5, 1, false);
	Trip(5, 0, true);
	Trip(6, 1, false);
	Trip(6, 0, true);
	Then(1.0, [this] {
		const TArray<AFGBuildableDockingStation*> Stops = YardCheck::StopsOf(Yards[6].Built);
		const int32 Came = Stops.IsValidIndex(1) ? Stops[1]->GetInventory()->GetNumItems(YardLoad(Yards[6]).Item.GetItemClass()) : 0;
		Expect(Came > 0, FString::Printf(TEXT("fluid unloaded at stop 0 reaches stop 1 through the pipe: %d"), Came));
	});
	// 앞 정류장에 트럭이 서 있어도 지나간다.
	Then(1.0, [this] { DriveIn(0, 0, false); });
	Then(ArriveSeconds, [this] {
		CheckArrived(0, 0, false);
		Parked = Car;
		if (Parked != nullptr)
		{
			Parked->DriverLeave();
		}
		Car = nullptr;
	});
	Trip(0, 1, false);
	Then(1.0, [this] {
		if (Parked != nullptr)
		{
			Parked->Destroy();
			Parked = nullptr;
		}
		for (const FYard& Yard : Yards)
		{
			Remove(*GetWorld(), Yard.Built);
		}
	});
	Then(3.0, [this] {
		int32 Left = 0;
		for (const FYard& Yard : Yards)
		{
			Left += CountRemaining(*GetWorld(), Yard.Built);
		}
		const int32 Nodes = CountOf<AFGVehiclePathNode>(*GetWorld()) - PathNodes;
		const int32 Names = CountOf<AFGDockingStationIdentifier>(*GetWorld()) - StopNames;
		Expect(Left == 0 && Nodes == 0 && Names == 0, FString::Printf(TEXT("removed yards leave %d parts %d path nodes %d stop names"), Left, Nodes, Names));
	});
}

void ACheckActor::PutYard(const FString& Name, const FYardAsk& Ask)
{
	using namespace YardCheck;
	FYard& Yard = Yards.AddDefaulted_GetRef();
	Yard.Name = Name;
	Yard.Ask = Ask;
	FRoad Road;
	Road.Place.Name = Name;
	Road.Place.Site = FTransform(FRotator(0.0, Ask.Yaw, 0.0), RoadAt + FVector(0.0, 30000.0 * Roads.Num(), 0.0));
	Road.Layout.WidthTiles = Ask.Road.WidthTiles;
	Road.Layout.Slices = RoadSlices(Ask.Slices * TileMeters, 0.0, Ask.Road.WidthTiles);
	Road.Layout.Levels.assign(Road.Layout.Slices.size() + 1, 0);
	Road.Place.Plan = std::get<Plan>(MakeRoad(Road.Layout, Ask.Road, Game.Catalog));
	Road.Place.Built = Build(*GetWorld(), Game, Road.Place.Plan, Road.Place.Site, {}).Built;
	Roads.Add(Road);

	const FVector Aim = Road.Place.Site.TransformPosition(FVector(Ask.Along, Ask.Across, 0.0) * 100.0);
	const std::vector<FloorTile> Floors = NearbyFloors(*GetWorld(), Aim, YardReach * 100.0);
	const std::optional<FloorTile> Floor = FloorUnder(Floors, Aim.X / 100.0, Aim.Y / 100.0, Aim.Z / 100.0);
	const std::vector<RoadMouth> Mouths = YardMouths(Ask.Stops);
	const auto SiteOf = [&](const SitePose& Pose) { return FTransform(FRotator(0.0, Pose.Yaw, 0.0), FVector(Pose.X, Pose.Y, Floor->Top) * 100.0); };
	const auto IsOpen = [&](const SitePose& Pose) { return std::none_of(Mouths.begin(), Mouths.end(), [&](const RoadMouth& Mouth) { return IsMouthBlocked(*GetWorld(), SiteOf(Pose), Mouth, YardMouthTiles); }); };
	const std::optional<YardSpot> Spot = Floor ? FindYard(Floors, *Floor, Aim.X / 100.0, Aim.Y / 100.0, Ask.Stops, false, IsOpen) : std::nullopt;
	const auto Made = MakeYard({Ask.Stops, Ask.Road.Asphalt, Ask.Hall, Ask.bFluid}, Game.Catalog);
	if (Ask.bShut)
	{
		Expect(Spot && !Spot->Open, FString::Printf(TEXT("%s has no open side"), *Name));
		Yards.Pop();
		return;
	}
	if (!Spot || !Spot->Open || std::holds_alternative<Locked>(Made))
	{
		Fail(FString::Printf(TEXT("%s floor %d spot %d open %d"), *Name, Floor.has_value(), Spot.has_value(), Spot && Spot->Open));
		return;
	}
	Yard.Site = SiteOf(Spot->Pose);
	Yard.Plan = std::get<Plan>(Made);
	TArray<FBuiltPart> Gates;
	for (const RoadMouth& Mouth : Mouths)
	{
		Gates.Append(BarriersIn(*GetWorld(), Game, Yard.Site, Mouth, YardMouthTiles));
	}
	const double Height = Yard.Plan.HeightMeters * 100.0;
	const bool bFree = !YardOverlaps(*GetWorld(), Yard.Site, YardLayout(Ask.Stops), Height);
	if (!bFree)
	{
		const RoadLayout Bed = YardLayout(Ask.Stops);
		const FVector Half(Bed.Slices.size() * TileMeters * 50.0, Bed.WidthTiles * TileMeters * 50.0, Tall / 2.0);
		TArray<FOverlapResult> Touching;
		FCollisionObjectQueryParams Objects(ECC_WorldStatic);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		GetWorld()->OverlapMultiByObjectType(Touching, Yard.Site.TransformPosition(Half), Yard.Site.GetRotation(), Objects, FCollisionShape::MakeBox(Half - FVector(30.0)));
		for (const FOverlapResult& One : Touching)
		{
			const FBox Bounds = One.GetComponent() != nullptr ? One.GetComponent()->CalcBounds(One.GetComponent()->GetComponentTransform() * Yard.Site.Inverse()).GetBox() : FBox(ForceInit);
			Report(FString::Printf(TEXT("  touches %s %s from %s to %s"), *GetNameSafe(One.GetActor()), *GetNameSafe(One.GetComponent()), *Bounds.Min.ToCompactString(), *Bounds.Max.ToCompactString()));
		}
	}
	const FBuildOutcome Outcome = Build(*GetWorld(), Game, Yard.Plan, Yard.Site, {}, Yard.Name);
	Yard.Built = Outcome.Built;
	Remove(*GetWorld(), Gates);
	const bool bShut = YardOverlaps(*GetWorld(), Yard.Site, YardLayout(Ask.Stops), Height);
	Expect(Outcome.bSucceeded && bFree && bShut && Gates.Num() == 8, FString::Printf(TEXT("%s built %d free before %d blocks a second one %d barriers opened %d"), *Name, Outcome.bSucceeded, bFree, bShut, Gates.Num()));
}

void ACheckActor::CheckYard(const FYard& Yard)
{
	using namespace YardCheck;
	int32 Shut = 0;
	for (const RoadMouth& Mouth : YardMouths(Yard.Ask.Stops))
	{
		Shut += BarriersIn(*GetWorld(), Game, Yard.Site, Mouth, YardMouthTiles).Num();
	}
	const std::int32_t Between = YardLayout(Yard.Ask.Stops).WidthTiles - 2 * YardMouthTiles;
	const RoadMouth Middle{{0.0, (Between / 2.0 + YardMouthTiles) * TileMeters, 0.0}, Direction::Front};
	const int32 Kept = BarriersIn(*GetWorld(), Game, Yard.Site, Middle, Between).Num();
	Expect(Shut == 0 && Kept == 2 * Between, FString::Printf(TEXT("%s barriers at the mouths %d, kept between %d of %d"), *Yard.Name, Shut, Kept, 2 * Between));
	const TArray<AFGBuildableDockingStation*> Stops = StopsOf(Yard.Built);
	const FArrayProperty* Fuels = FindFProperty<FArrayProperty>(AFGBuildableDockingStation::StaticClass(), TEXT("mFuelConnections"));
	int32 Matched = 0;
	int32 Wanted = 0;
	double Worst = 0.0;
	for (const Placement& Item : Yard.Plan.Placements)
	{
		for (const StationPort& Port : PortsOf(Item))
		{
			++Wanted;
			const FVector At = Yard.Site.TransformPosition(FVector(Port.At.X, Port.At.Y, Port.At.Z) * 100.0);
			double Nearest = MAX_dbl;
			for (AFGBuildableDockingStation* Stop : Stops)
			{
				if (Port.Kind == StationPort::Use::Power)
				{
					TInlineComponentArray<UFGPowerConnectionComponent*> Powers(Stop);
					for (const UFGPowerConnectionComponent* Power : Powers)
					{
						Nearest = FMath::Min(Nearest, FVector::Dist(Power->GetComponentLocation(), At));
					}
					continue;
				}
				for (const UFGPipeConnectionComponent* Pipe : TInlineComponentArray<UFGPipeConnectionComponent*>(Stop))
				{
					const EPipeConnectionType Way = Pipe->GetPipeConnectionType();
					if ((Port.Kind == StationPort::Use::PipeIn && Way == EPipeConnectionType::PCT_CONSUMER) || (Port.Kind == StationPort::Use::PipeOut && Way == EPipeConnectionType::PCT_PRODUCER))
					{
						Nearest = FMath::Min(Nearest, FVector::Dist(Pipe->GetConnectorLocation(), At));
					}
				}
				TArray<const UObject*> ForFuel;
				if (Fuels != nullptr)
				{
					FScriptArrayHelper List(Fuels, Fuels->ContainerPtrToValuePtr<void>(Stop));
					for (int32 Index = 0; Index < List.Num(); ++Index)
					{
						ForFuel.Add(CastFieldChecked<FObjectPropertyBase>(Fuels->Inner)->GetObjectPropertyValue(List.GetRawPtr(Index)));
					}
				}
				TInlineComponentArray<UFGFactoryConnectionComponent*> Belts(Stop);
				for (const UFGFactoryConnectionComponent* Belt : Belts)
				{
					const bool bOut = Belt->GetDirection() == EFactoryConnectionDirection::FCD_OUTPUT;
					const StationPort::Use Kind = bOut ? StationPort::Use::BeltOut : ForFuel.Contains(Belt) ? StationPort::Use::Fuel : StationPort::Use::BeltIn;
					Nearest = Kind == Port.Kind ? FMath::Min(Nearest, FVector::Dist(Belt->GetConnectorLocation(), At)) : Nearest;
				}
			}
			Worst = FMath::Max(Worst, Nearest);
			Matched += Nearest <= SameSpot ? 1 : 0;
		}
	}
	Expect(Stops.Num() == Yard.Ask.Stops && Matched == Wanted && Wanted == 6 * Stops.Num(), FString::Printf(TEXT("%s stops %d ports %d of %d worst %.0f cm"), *Yard.Name, Stops.Num(), Matched, Wanted, Worst));
	for (AFGBuildableDockingStation* Stop : Stops)
	{
		UFGPowerConnectionComponent* Socket = Stop->FindComponentByClass<UFGPowerConnectionComponent>();
		if (Socket == nullptr || !GivePower(*Socket))
		{
			Fail(Yard.Name + TEXT(" power"));
		}
	}
}

FInventoryStack ACheckActor::YardLoad(const FYard& Yard) const
{
	constexpr int32 FluidLitres = 200000;
	const TSubclassOf<UFGItemDescriptor> Load = Game.ProductOf(Yard.Ask.bFluid ? Product::LiquidFuel : Product::IronPlate);
	return FInventoryStack(Yard.Ask.bFluid ? FluidLitres : UFGItemDescriptor::GetStackSize(Load), Load);
}

// 첫 정류장에서 나온 유체를 파이프로 다음 정류장에 넣는다.
void ACheckActor::PipeStops(int32 Index)
{
	if (!Yards.IsValidIndex(Index))
	{
		Fail(TEXT("no fluid yard to pipe"));
		return;
	}
	FYard& Yard = Yards[Index];
	const TArray<AFGBuildableDockingStation*> Stops = YardCheck::StopsOf(Yard.Built);
	const auto MouthOf = [](const AFGBuildableDockingStation& Stop, EPipeConnectionType Way) {
		UFGPipeConnectionComponent* Lowest = nullptr;
		for (UFGPipeConnectionComponent* Port : TInlineComponentArray<UFGPipeConnectionComponent*>(&Stop))
		{
			Lowest = Port->GetPipeConnectionType() == Way && (Lowest == nullptr || Port->GetConnectorLocation().Z < Lowest->GetConnectorLocation().Z) ? Port : Lowest;
		}
		return Lowest;
	};
	UFGPipeConnectionComponent* Out = Stops.IsValidIndex(1) ? MouthOf(*Stops[0], EPipeConnectionType::PCT_PRODUCER) : nullptr;
	UFGPipeConnectionComponent* In = Stops.IsValidIndex(1) ? MouthOf(*Stops[1], EPipeConnectionType::PCT_CONSUMER) : nullptr;
	if (Out == nullptr || In == nullptr)
	{
		Fail(TEXT("fluid stops have no pipe mouths"));
		return;
	}
	const FVector At = In->GetConnectorLocation();
	const TOptional<FPipeNear> Near = PipeInletNear(*GetWorld(), At + In->GetConnectorNormal() * 500.0, At, 200.0, *Out);
	const FPipeNeed Need = NeedOf(SideOf(*In, Game.PipeLift), Game.ProductOf(Product::LiquidFuel));
	Expect(Near && Near->Port == In && !Need.bRefuses, FString::Printf(TEXT("link tab finds the inlet of a fluid stop %d, refuses fuel %d"), Near && Near->Port == In, Need.bRefuses));
	const auto Routed = RouteLink(OutletOf(*Out), TargetOf(*In));
	const LinkRoute* Route = std::get_if<LinkRoute>(&Routed);
	if (Route == nullptr)
	{
		Fail(TEXT("no pipe route between fluid stops"));
		return;
	}
	FPipeLink Link;
	Link.Outlet = Out;
	Link.Inlet = In;
	Link.Route = *Route;
	const FBuildOutcome Outcome = LinkPipe(*GetWorld(), Game, Link);
	Yard.Built.Append(Outcome.Built);
	Expect(Outcome.bSucceeded, FString::Printf(TEXT("piped fluid stops %s"), *Outcome.Problem));
}

void ACheckActor::StandAt(int32 Index, int32 Stop)
{
	const FYard& Yard = Yards[Index];
	const TArray<AFGBuildableDockingStation*> Stops = YardCheck::StopsOf(Yard.Built);
	if (!Stops.IsValidIndex(Stop))
	{
		Fail(Yard.Name + TEXT(" has no such stop"));
		return;
	}
	const double Along = Yard.Site.InverseTransformPosition(Stops[Stop]->GetActorLocation()).Y / 100.0;
	const auto At = [&](double Y) { return Yard.Site.TransformPosition(FVector(12.0, Y, 0.0) * 100.0); };
	Drive(*Yard.Name, {At(Along), At(Along + 1.0)});
	Stops[Stop]->SetIsInLoadMode(true);
	Stops[Stop]->GetInventory()->Empty();
	const TSubclassOf<UFGItemDescriptor> Load = Game.ProductOf(Product::IronPlate);
	Stops[Stop]->GetInventory()->AddStack(FInventoryStack(UFGItemDescriptor::GetStackSize(Load), Load), true);
}

// 도로를 달리다 앞쪽 드나드는 자리로 들어와 정류장 옆에 선다. bBack 이면 반대 방향에서 온다.
void ACheckActor::DriveIn(int32 Index, int32 Stop, bool bBack)
{
	const FYard& Yard = Yards[Index];
	const TArray<AFGBuildableDockingStation*> Stops = YardCheck::StopsOf(Yard.Built);
	if (!Stops.IsValidIndex(Stop))
	{
		Fail(Yard.Name + TEXT(" has no such stop"));
		return;
	}
	const double Length = YardLayout(Yard.Ask.Stops).WidthTiles * TileMeters;
	const double Lane = -Yard.Ask.Road.WidthTiles * TileMeters / 2.0;
	const double Along = Yard.Site.InverseTransformPosition(Stops[Stop]->GetActorLocation()).Y / 100.0;
	const double Way = bBack ? -1.0 : 1.0;
	const double Enter = bBack ? Length : 0.0;
	const auto At = [&](double Out, double Y) { return Yard.Site.TransformPosition(FVector(Out, Y, 0.0) * 100.0); };
	TArray<FVector> Turns = {At(Lane, Enter - Way * 14.0), At(Lane, Enter - Way * 2.0), At(4.0, Enter + Way * 12.0)};
	if (FMath::Abs(Along - Enter) > 40.0)
	{
		Turns.Add(At(4.0, Along - Way * 18.0));
	}
	// 시험 운전은 끝점보다 조금 앞에 선다. 유체 정류장은 그만큼 못 미친 트럭을 받지 않는다.
	Turns.Add(At(12.0, Along + (Yard.Ask.bFluid && !bBack ? 3.0 : 0.0)));
	Drive(*Yard.Name, Turns, Yard.Ask.bFluid);
	// 반대쪽에서 온 트럭은 실은 것을 내린다.
	const FInventoryStack Full = YardLoad(Yard);
	Stops[Stop]->SetIsInLoadMode(!bBack);
	Stops[Stop]->GetInventory()->Empty();
	UFGInventoryComponent* From = !bBack ? Stops[Stop]->GetInventory() : Car != nullptr ? Car->GetStorageInventory() : nullptr;
	if (From != nullptr)
	{
		From->AddStack(Full, true);
	}
}

void ACheckActor::CheckArrived(int32 Index, int32 Stop, bool bBack)
{
	const FYard& Yard = Yards[Index];
	const TArray<AFGBuildableDockingStation*> Stops = YardCheck::StopsOf(Yard.Built);
	if (Car == nullptr || !Stops.IsValidIndex(Stop))
	{
		return;
	}
	const FVector Where = Yard.Site.InverseTransformPosition(Car->GetActorLocation()) / 100.0;
	const double Turned = FRotator::NormalizeAxis(Car->GetActorRotation().Yaw - Yard.Site.Rotator().Yaw);
	const bool bTarget = Car->GetManualDockingTargetStation() == Stops[Stop];
	const bool bDocks = bTarget && Stops[Stop]->DockActor(Car);
	Expect(Turning.IsEmpty() && bDocks && Backed == 0, FString::Printf(TEXT("truck to %s stop %d back %d: turns left %d, backed %d, out %.1f m along %.1f m of %.1f, heading %.0f, can dock %d docks %d"), *Yard.Name, Stop, bBack, Turning.Num(), Backed, Where.X, Where.Y, Yard.Site.InverseTransformPosition(Stops[Stop]->GetActorLocation()).Y / 100.0, Turned, bTarget, bDocks));
}

void ACheckActor::DriveOut(int32 Index, int32 Stop, bool bBack)
{
	const FYard& Yard = Yards[Index];
	const TArray<AFGBuildableDockingStation*> Stops = YardCheck::StopsOf(Yard.Built);
	if (Car == nullptr || !Stops.IsValidIndex(Stop))
	{
		return;
	}
	const TSubclassOf<UFGItemDescriptor> Load = YardLoad(Yard).Item.GetItemClass();
	const int32 OnTruck = Car->GetStorageInventory() != nullptr ? Car->GetStorageInventory()->GetNumItems(Load) : 0;
	const int32 OnStop = Stops[Stop]->GetInventory()->GetNumItems(Load);
	Expect(bBack ? OnTruck == 0 && OnStop > 0 : OnTruck > 0 && OnStop == 0, FString::Printf(TEXT("truck at %s stop %d %s: truck %d station %d"), *Yard.Name, Stop, bBack ? TEXT("unloads") : TEXT("loads"), OnTruck, OnStop));
	Stops[Stop]->ForceUndockActor();
	const double Length = YardLayout(Yard.Ask.Stops).WidthTiles * TileMeters;
	const double Lane = -Yard.Ask.Road.WidthTiles * TileMeters / 2.0;
	const double Along = Yard.Site.InverseTransformPosition(Stops[Stop]->GetActorLocation()).Y / 100.0;
	const double Way = bBack ? -1.0 : 1.0;
	const double Leave = bBack ? 0.0 : Length;
	const auto At = [&](double Out, double Y) { return Yard.Site.TransformPosition(FVector(Out, Y, 0.0) * 100.0); };
	Turning.Reset();
	if (FMath::Abs(Along - Leave) > 40.0)
	{
		Turning.Add(At(4.0, Along + Way * 18.0));
	}
	Turning.Append({At(4.0, Leave - Way * 12.0), At(Lane, Leave + Way * 2.0), At(Lane, Leave + Way * 12.0)});
}
