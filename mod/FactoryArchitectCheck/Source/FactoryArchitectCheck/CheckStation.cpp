#include "Buildables/FGBuildableRailroadTrack.h"
#include "Buildables/FGBuildableTrainPlatform.h"
#include "Camera/CameraActor.h"
#include "CheckActor.h"
#include "Core/RailPlan.h"
#include "Core/StationPlan.h"
#include "Engine/World.h"
#include "FGFactoryConnectionComponent.h"
#include "FGPipeConnectionComponent.h"
#include "FGPowerConnectionComponent.h"
#include "FGRailroadTrackConnectionComponent.h"
#include "FGTrainPlatformConnection.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace StationCheck
{
const FVector FirstRail(-140000.0, -200000.0, 60000.0);
constexpr double RailMeters = 80.0;
constexpr double SameSpot = 30.0;
constexpr double Tall = 2100.0;
constexpr double RideSeconds = 180.0;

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

FVector EndOf(const TArray<FBuiltPart>& Rail)
{
	return Of<AFGBuildableRailroadTrack>(Rail).Last()->GetConnection(1)->GetConnectorLocation();
}

FTransform SiteAt(const FTransform& End, bool bRight, bool bHall)
{
	return FTransform(End.GetRotation(), End.TransformPosition(FVector(0.0, -StationRail(bRight, bHall) * 100.0, 0.0)));
}
}

void ACheckActor::StartStations()
{
	using namespace StationCheck;
	for (const bool bRight : {false, true})
	{
		FStation& Station = Stations.AddDefaulted_GetRef();
		Station.Name = bRight ? TEXT("station-right") : TEXT("station-left");
		Station.bRight = bRight;
		Station.Cars = bRight ? 4 : 1;
		Station.RailSite = FTransform(FRotator(0.0, bRight ? 90.0 : 37.0, 0.0), FirstRail + FVector(0.0, bRight ? 40000.0 : 0.0, 0.0));
	}
	FStation& Covered = Stations.AddDefaulted_GetRef();
	Covered.Name = TEXT("station-hall");
	Covered.Cars = 2;
	Covered.Hall = {true, 1, Shapes().size() - 1};
	Covered.RailSite = FTransform(FRotator(0.0, 180.0, 0.0), FirstRail + FVector(0.0, 90000.0, 0.0));
	FStation& Shed = Stations.AddDefaulted_GetRef();
	Shed.Name = TEXT("station-shed");
	Shed.Cars = 2;
	Shed.Hall = {true, 1, 6, true};
	Shed.RailSite = FTransform(FRotator(0.0, 0.0, 0.0), FirstRail + FVector(0.0, 130000.0, 0.0));
	for (const bool bRight : {false, true})
	{
		FStation& Fluid = Stations.AddDefaulted_GetRef();
		Fluid.Name = bRight ? TEXT("station-fluid-right") : TEXT("station-fluid-left");
		Fluid.bRight = bRight;
		Fluid.bFluid = true;
		Fluid.Cars = 1;
		Fluid.RailSite = FTransform(FRotator(0.0, 0.0, 0.0), FirstRail + FVector(0.0, bRight ? 210000.0 : 170000.0, 0.0));
	}
	Then(1.0, [this] {
		for (FStation& Station : Stations)
		{
			Station.Rail = LayRail(Station.Name + TEXT("-rail"), Station.RailSite);
		}
	});
	Then(2.0, [this] {
		for (FStation& Station : Stations)
		{
			BuildStation(Station);
		}
	});
	Then(3.0, [this] {
		for (FStation& Station : Stations)
		{
			CheckStation(Station);
			const FVector Far = Of<AFGBuildableTrainPlatform>(Station.Built).Last()->GetActorLocation();
			const TOptional<FTransform> Open = OpenRailEnd(*GetWorld(), Far, 1000.0, false);
			if (!Open)
			{
				Fail(Station.Name + TEXT(" has no open far end"));
				continue;
			}
			Station.Next = LayRail(Station.Name + TEXT("-next"), FTransform(Open->GetRotation(), Open->TransformPosition(FVector(0.0, -800.0, 0.0))));
		}
	});
	Snap(TEXT("shed station"), [this] {
		const FTransform& Site = Stations[3].Site;
		const FVector Eye = Site.TransformPosition(FVector(-3500.0, -4500.0, 1800.0));
		Camera->SetActorLocationAndRotation(Eye, (Site.TransformPosition(FVector(2400.0, 2400.0, 1200.0)) - Eye).Rotation());
	});
	Snap(TEXT("fluid station"), [this] {
		const FTransform& Site = Stations.Last().Site;
		const FVector Eye = Site.TransformPosition(FVector(-1000.0, 9000.0, 2600.0));
		Camera->SetActorLocationAndRotation(Eye, (Site.TransformPosition(FVector(2400.0, 2000.0, 600.0)) - Eye).Rotation());
	});
	Snap(TEXT("shed station platform"), [this] {
		const FTransform& Site = Stations[3].Site;
		const FVector Eye = Site.TransformPosition(FVector(-1500.0, 2400.0, 500.0));
		Camera->SetActorLocationAndRotation(Eye, (Site.TransformPosition(FVector(2400.0, 2400.0, 1600.0)) - Eye).Rotation());
	});
	Then(3.0, [this] {
		for (const FStation& Station : Stations)
		{
			CheckNetwork(Station, TEXT("with next rail"));
			Remove(*GetWorld(), Station.Built);
		}
	});
	Then(3.0, [this] {
		for (const FStation& Station : Stations)
		{
			const int32 Left = CountRemaining(*GetWorld(), Station.Built);
			const int32 Rails = Of<AFGBuildableRailroadTrack>(Station.Rail).Num();
			const TOptional<FTransform> Open = OpenRailEnd(*GetWorld(), EndOf(Station.Rail), 1000.0, false);
			const bool bOpen = Open && FVector::Dist(Open->GetLocation(), EndOf(Station.Rail)) < SameSpot;
			const FString Line = FString::Printf(TEXT("%s after removal parts %d old rails %d open again %d"), *Station.Name, Left, Rails, bOpen);
			Left == 0 && Rails > 0 && bOpen ? Report(TEXT("ok ") + Line) : Fail(Line);
		}
		const FStation& First = Stations[0];
		const auto Made = MakeStation({1, false}, false, Game.Catalog);
		const FTransform Away(First.RailSite.GetRotation(), First.RailSite.GetLocation() - FVector(0.0, 40000.0, 0.0));
		const FBuildOutcome Outcome = Build(*GetWorld(), Game, std::get<Plan>(Made), Away, {});
		Loose = Outcome.Built;
		const FString Line = FString::Printf(TEXT("station away from rails built %d parts to undo %d: %s"), Outcome.bSucceeded, Loose.Num(), *Outcome.Problem);
		!Outcome.bSucceeded && !Loose.IsEmpty() ? Report(TEXT("ok ") + Line) : Fail(Line);
	});
	Then(1.0, [this] { Remove(*GetWorld(), Loose); });
	Then(2.0, [this] {
		const int32 Left = CountRemaining(*GetWorld(), Loose);
		Left == 0 ? Report(TEXT("ok undone station leaves nothing")) : Fail(FString::Printf(TEXT("undone station leaves %d"), Left));
		for (const int32 Index : {4, 5})
		{
			BuildStation(Stations[Index]);
			PowerStation(Stations[Index]);
		}
	});
	for (const bool bLoads : {true, false})
	{
		const int32 Index = bLoads ? 4 : 5;
		Then(2.0, [this, Index, bLoads] { SendTrain(Stations[Index], bLoads); });
		Until(RideSeconds, [this, Index, bLoads] { return HasDocked(Stations[Index], bLoads); }, [this, Index, bLoads] { CheckTrain(Stations[Index], bLoads); });
	}
}

TArray<FBuiltPart> ACheckActor::LayRail(const FString& Name, const FTransform& Site)
{
	RoadLayout Layout;
	Layout.WidthTiles = 2;
	Layout.Slices = RailSlices(StationCheck::RailMeters, 0.0, 2);
	Layout.Levels.assign(Layout.Slices.size() + 1, 0);
	const FBuildOutcome Outcome = Build(*GetWorld(), Game, std::get<Plan>(MakeRail(Layout, {}, Game.Catalog)), Site, {});
	Outcome.bSucceeded ? Report(TEXT("built ") + Name) : Fail(Name + TEXT(" build: ") + Outcome.Problem);
	return Outcome.Built;
}

void ACheckActor::BuildStation(FStation& Station)
{
	using namespace StationCheck;
	const TOptional<FTransform> Open = OpenRailEnd(*GetWorld(), EndOf(Station.Rail) + FVector(200.0, 300.0, 0.0), 1000.0, false);
	const auto Made = MakeStation({Station.Cars, Station.bRight, Station.Hall, Station.bFluid}, Station.bRight, Game.Catalog);
	if (!Open || std::holds_alternative<Locked>(Made))
	{
		Fail(Station.Name + (Open ? TEXT(" is locked") : TEXT(" found no rail end")));
		return;
	}
	Station.Plan = std::get<Plan>(Made);
	Station.Site = SiteAt(*Open, Station.bRight, Station.Hall.Built);
	const RoadLayout Bed = StationLayout(Station.Cars, Station.Hall.Built);
	const double Height = FMath::Max(Tall, Station.Plan.HeightMeters * 100.0);
	if (RoadOverlaps(*GetWorld(), Station.Site, Bed, Height))
	{
		Fail(Station.Name + TEXT(" overlaps its own rail"));
	}
	const FBuildOutcome Outcome = Build(*GetWorld(), Game, Station.Plan, Station.Site, {}, Station.Name);
	Station.Built = Outcome.Built;
	Outcome.bSucceeded ? Report(TEXT("built ") + Station.Name) : Fail(Station.Name + TEXT(" build: ") + Outcome.Problem);
	RoadOverlaps(*GetWorld(), Station.Site, Bed, Height) ? Report(TEXT("ok ") + Station.Name + TEXT(" blocks a second one")) : Fail(Station.Name + TEXT(" does not block a second one"));
}

void ACheckActor::CheckStation(const FStation& Station)
{
	using namespace StationCheck;
	const TArray<AFGBuildableTrainPlatform*> Platforms = Of<AFGBuildableTrainPlatform>(Station.Built);
	int32 Linked = 0;
	for (int32 Index = 1; Index < Platforms.Num(); ++Index)
	{
		TInlineComponentArray<UFGTrainPlatformConnection*> Ends(Platforms[Index]);
		for (const UFGTrainPlatformConnection* End : Ends)
		{
			const UFGTrainPlatformConnection* Other = End->GetConnectedTo();
			Linked += Other != nullptr && Other->GetOwner() == Platforms[Index - 1] && Other->GetConnectedTo() == End ? 1 : 0;
		}
	}
	const FString Chain = FString::Printf(TEXT("%s platforms %d linked %d"), *Station.Name, Platforms.Num(), Linked);
	Platforms.Num() == Station.Cars + 1 && Linked == Station.Cars ? Report(TEXT("ok ") + Chain) : Fail(Chain);

	int32 Matched = 0;
	int32 Wanted = 0;
	double Worst = 0.0;
	for (const Placement& Item : Station.Plan.Placements)
	{
		for (const StationPort& Port : PortsOf(Item))
		{
			++Wanted;
			const FVector At = Station.Site.TransformPosition(FVector(Port.At.X, Port.At.Y, Port.At.Z) * 100.0);
			double Nearest = MAX_dbl;
			for (const AFGBuildableTrainPlatform* Platform : Platforms)
			{
				if (Port.Kind == StationPort::Use::Power)
				{
					TInlineComponentArray<UFGPowerConnectionComponent*> Powers(Platform);
					for (const UFGPowerConnectionComponent* Power : Powers)
					{
						Nearest = FMath::Min(Nearest, FVector::Dist(Power->GetComponentLocation(), At));
					}
					continue;
				}
				for (const UFGPipeConnectionComponent* Pipe : TInlineComponentArray<UFGPipeConnectionComponent*>(Platform))
				{
					const EPipeConnectionType Way = Pipe->GetPipeConnectionType();
					if ((Port.Kind == StationPort::Use::PipeIn && Way == EPipeConnectionType::PCT_CONSUMER) || (Port.Kind == StationPort::Use::PipeOut && Way == EPipeConnectionType::PCT_PRODUCER))
					{
						Nearest = FMath::Min(Nearest, FVector::Dist(Pipe->GetConnectorLocation(), At));
					}
				}
				TInlineComponentArray<UFGFactoryConnectionComponent*> Belts(Platform);
				for (const UFGFactoryConnectionComponent* Belt : Belts)
				{
					const EFactoryConnectionDirection Way = Belt->GetDirection();
					if ((Port.Kind == StationPort::Use::BeltIn && Way == EFactoryConnectionDirection::FCD_INPUT) || (Port.Kind == StationPort::Use::BeltOut && Way == EFactoryConnectionDirection::FCD_OUTPUT))
					{
						Nearest = FMath::Min(Nearest, FVector::Dist(Belt->GetConnectorLocation(), At));
					}
				}
			}
			Worst = FMath::Max(Worst, Nearest);
			Matched += Nearest <= SameSpot ? 1 : 0;
		}
	}
	const FString Ports = FString::Printf(TEXT("%s ports %d of %d worst %.0f cm"), *Station.Name, Matched, Wanted, Worst);
	Matched == Wanted && Wanted > 0 ? Report(TEXT("ok ") + Ports) : Fail(Ports);
	CheckNetwork(Station, TEXT("alone"));
}

void ACheckActor::CheckNetwork(const FStation& Station, const TCHAR* When)
{
	using namespace StationCheck;
	TSet<int32> Graphs;
	int32 Tracks = 0;
	for (const TArray<FBuiltPart>* Built : {&Station.Rail, &Station.Built, &Station.Next})
	{
		for (const AFGBuildableRailroadTrack* Track : Of<AFGBuildableRailroadTrack>(*Built))
		{
			Graphs.Add(Track->GetTrackGraphID());
			++Tracks;
		}
	}
	const FString Line = FString::Printf(TEXT("%s %s tracks %d networks %d"), *Station.Name, When, Tracks, Graphs.Num());
	Graphs.Num() == 1 && !Graphs.Contains(INDEX_NONE) ? Report(TEXT("ok ") + Line) : Fail(Line);
}
