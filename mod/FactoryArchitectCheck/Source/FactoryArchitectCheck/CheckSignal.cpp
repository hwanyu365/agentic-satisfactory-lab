#include "Buildables/FGBuildableRailroadSignal.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "CheckActor.h"
#include "Core/RailPlan.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGBuildableSubsystem.h"
#include "FGLocomotive.h"
#include "FGRailroadTrackConnectionComponent.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace SignalCheck
{
constexpr double SettleSeconds = 4.0;
constexpr double RideSeconds = 150.0;
constexpr std::int32_t Spacing = 12;

template <typename T>
TArray<T*> PartsOf(const TArray<FBuiltPart>& Built)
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

TArray<AFGBuildableRailroadSignal*> SignalsIn(UWorld& World)
{
	TArray<AFGBuildableRailroadSignal*> Found;
	for (TActorIterator<AFGBuildableRailroadSignal> One(&World); One; ++One)
	{
		Found.Add(*One);
	}
	return Found;
}
}

bool ACheckActor::AddLoop(const FVector& Near, const FString& Name)
{
	const TOptional<FTransform> End = OpenRailEnd(*GetWorld(), Near, 1000.0, true);
	if (!End)
	{
		Fail(Name + TEXT(" has no open end"));
		return false;
	}
	FRoad Loop;
	Loop.Place.Name = Name;
	Loop.Layout = LoopLayout();
	Loop.Place.Site = FTransform(End->GetRotation(), End->TransformPosition(FVector(0.0, -Loop.Layout.WidthTiles * TileMeters * 50.0, 0.0)));
	Loop.Place.Plan = std::get<Plan>(MakeLoop({}, Game.Catalog));
	BuildRail(Loop);
	int32 Joined = 0;
	for (const AFGBuildableRailroadTrack* Track : SignalCheck::PartsOf<AFGBuildableRailroadTrack>(Loop.Place.Built))
	{
		Joined += Track->GetConnection(0)->IsConnected() && Track->GetConnection(1)->IsConnected() ? 1 : 0;
	}
	Expect(Joined == 2, FString::Printf(TEXT("%s joined %d tracks of 2"), *Name, Joined));
	Roads.Add(Loop);
	Forks.Add({});
	return true;
}

void ACheckActor::StartSignals()
{
	using namespace SignalCheck;
	const FTransform First(FVector(-160000.0, -330000.0, 60000.0));
	const auto Lay = [this](const FString& Name, const FTransform& Site, double Forward, double Right, std::size_t Design, bool bHill) {
		FRoad Road;
		Road.Place.Name = Name;
		Road.Place.Site = Site;
		Road.Layout.WidthTiles = 3;
		Road.Layout.Slices = RailSlices(Forward, Right, 3);
		std::vector<double> Ground(Road.Layout.Slices.size(), 0.0);
		for (std::size_t Slice = 4; bHill && Slice < 7; ++Slice)
		{
			Ground[Slice] = 3.0;
		}
		Road.Layout.Levels = RoadLevels(Road.Layout.Slices, Ground, 1, true);
		const TOptional<double> Since = SinceSignal(*GetWorld(), FTransform(Site.GetRotation(), Site.TransformPosition(FVector(0.0, 1200.0, 0.0))), Spacing * TileMeters);
		Road.Place.Plan = std::get<Plan>(MakeRail(Road.Layout, {true, false, Design, Spacing}, Game.Catalog, Since ? std::optional<double>(*Since) : std::nullopt));
		BuildRail(Road);
		const int32 Wanted = static_cast<int32>(Road.Place.Plan.Signals.size());
		const int32 Stood = PartsOf<AFGBuildableRailroadSignal>(Road.Place.Built).Num();
		Expect(Wanted > 0 && Stood == Wanted, FString::Printf(TEXT("%s signals %d of %d, since the last %.0f m"), *Name, Stood, Wanted, Since.Get(-1.0)));
		Roads.Add(Road);
		Forks.Add({});
		return Since;
	};
	const auto Tell = [this](const FString& When, int32 Wrong) {
		int32 Bad = 0;
		int32 Loose = 0;
		int32 Blind = 0;
		const TArray<AFGBuildableRailroadSignal*> Signals = SignalsIn(*GetWorld());
		for (AFGBuildableRailroadSignal* One : Signals)
		{
			Blind += One->GetObservedBlock().IsValid() ? 0 : 1;
			const bool bBad = One->GetBlockValidation() != ERailroadBlockValidation::RBV_Valid || One->IsBiDirectional();
			Bad += bBad ? 1 : 0;
			Loose += One->GetGuardedConnections().Num() != 1 || One->GetObservedConnections().Num() != 1 ? 1 : 0;
			if (bBad)
			{
				Report(FString::Printf(TEXT("  %s at %s validation %d aspect %d two-way %d"), *When, *One->GetActorLocation().ToCompactString(), static_cast<int32>(One->GetBlockValidation()), static_cast<int32>(One->GetAspect()), One->IsBiDirectional()));
			}
		}
		// 구간을 잃은 신호는 판정이 정상으로 남은 채 기차를 막지 못한다.
		Expect(Blind == 0, FString::Printf(TEXT("%s: %d signals of %d watch no block"), *When, Blind, Signals.Num()));
		Expect(Bad == Wrong && Loose == 0, FString::Printf(TEXT("%s: %d signals, %d in error of %d expected, %d loose"), *When, Signals.Num(), Bad, Wrong, Loose));
	};
	KeepPlayer();
	Then(1.0, [this, Lay, First] {
		Expect(Game.Catalog.Unlocked[SlotOf(0, Part::RailSignal)] && Game.PartOf(Part::RailSignal).IsValid(), TEXT("signal is usable"));
		Lay(TEXT("first"), First, 232.0, 0.0, 1, false);
	});
	// 마지막 신호는 나갈 신호가 없다.
	Then(SettleSeconds, [Tell] { Tell(TEXT("open ends"), 2); });
	Then(0.0, [this, Lay, First] {
		const TOptional<FTransform> End = OpenRailEnd(*GetWorld(), First.TransformPosition(FVector(23200.0, 1200.0, 0.0)), 1000.0, true);
		if (!End)
		{
			Fail(TEXT("first has no open end"));
			return;
		}
		const TOptional<double> Since = Lay(TEXT("second"), FTransform(End->GetRotation(), End->TransformPosition(FVector(0.0, -1200.0, 0.0))), 260.0, 140.0, 5, true);
		Expect(Since && FMath::IsNearlyEqual(*Since, 40.0), TEXT("spacing goes on from the last signal"));
		CheckJoined(Roads[0], Roads[1]);
	});
	Then(SettleSeconds, [Tell] { Tell(TEXT("extended"), 2); });
	Then(0.0, [this, First] {
		const FRoad Far = Roads[1];
		const RoadSlice& Last = Far.Layout.Slices.back();
		AddLoop(Far.Place.Site.TransformPosition(FVector(Last.X, Last.Y, Far.Layout.Levels.back()) * 100.0), TEXT("far-loop"));
		AddLoop(First.TransformPosition(FVector(0.0, 1200.0, 0.0)), TEXT("near-loop"));
	});
	Then(SettleSeconds, [Tell] { Tell(TEXT("turned back at both ends"), 0); });
	Then(0.0, [this, First] {
		const FVector Joint = First.TransformPosition(FVector(9600.0, 800.0, 20.0));
		const TOptional<FRailFork> Fork = RailForkAt(*GetWorld(), Joint, 500.0, 0.0, false);
		Expect(Fork && Fork->Problem.Contains(TEXT("신호가 선 자리")), TEXT("fork refused at a signal: ") + (Fork ? Fork->Problem : FString()));
		const int32 Before = SignalsIn(*GetWorld()).Num();
		ForkFrom(First.TransformPosition(FVector(12900.0, 1600.0, 20.0)), 0.0, 90.0, false, TEXT("leg"));
		Expect(SignalsIn(*GetWorld()).Num() == Before, TEXT("signals stay when a rail forks"));
	});
	Then(SettleSeconds, [Tell] { Tell(TEXT("forked between signals"), 0); });
	Then(0.0, [this] {
		FStation Leg;
		Leg.Name = TEXT("leg-end");
		Leg.Cars = 1;
		Leg.Rail = Roads.Last().Place.Built;
		BuildStation(Leg);
		Stations.Add(Leg);
	});
	Then(SettleSeconds, [Tell] { Tell(TEXT("with a station"), 0); });
	Then(3.0, [this, First] {
		if (Roads.Num() != 5)
		{
			Fail(TEXT("no leg to ride to"));
			return;
		}
		// 갈라지는 자리를 막 지난 오른쪽 선로에서 떠나면 두 고리를 모두 돌아야 가지로 들어간다.
		const auto Farthest = [this](int32 Index) { return Roads[Index].Place.Site.TransformPosition(FVector(4370.0, 2000.0, 0.0)); };
		const FVector LegEnd = PartsOf<AFGBuildableRailroadTrack>(Roads[4].Place.Built).Last()->GetConnection(1)->GetConnectorLocation();
		for (TActorIterator<AFGBuildableRailroadTrack> Track(GetWorld()); Track; ++Track)
		{
			FVector Middle;
			FVector Ahead;
			Track->GetWorldLocationAndDirectionAtDistance(Track->GetLength() / 2.0, Middle, Ahead);
			Middle = First.InverseTransformPosition(Middle);
			if (FMath::Abs(Middle.Y - 1600.0) < 100.0 && Middle.X > 14000.0 && Middle.X < 18000.0)
			{
				Ride(**Track, Stations[0], {Farthest(2), Farthest(3), LegEnd});
				return;
			}
		}
		Fail(TEXT("no track to ride on"));
	});
	Then(RideSeconds, [this] { CheckRide(); });
	Then(1.0, [this] {
		for (const FStation& Station : Stations)
		{
			Remove(*GetWorld(), Station.Built);
		}
		Stations.Empty();
	});
	Then(SettleSeconds, [Tell] { Tell(TEXT("without the station"), 0); });
	Then(0.0, [this] { Remove(*GetWorld(), Roads[3].Place.Built); });
	Then(SettleSeconds, [Tell] { Tell(TEXT("without the near loop"), 1); });
	Then(0.0, [this] {
		TArray<FBuiltPart> All = Roads[0].Place.Built;
		for (int32 Index = 1; Index < Roads.Num(); ++Index)
		{
			All.Append(Roads[Index].Place.Built);
		}
		// 갈라지려고 나눈 선로의 두 토막은 지은 목록에 없다.
		TArray<AFGBuildableRailroadTrack*> Halves;
		for (TActorIterator<AFGBuildableRailroadTrack> One(GetWorld()); One; ++One)
		{
			if (!One->IsActorBeingDestroyed() && !One->GetIsOwnedByPlatform() && !All.ContainsByPredicate([&](const FBuiltPart& Part) { return Part.Actor.Get() == *One; }))
			{
				Halves.Add(*One);
			}
		}
		Expect(Halves.Num() == 2, FString::Printf(TEXT("the leg split one rail into %d"), Halves.Num()));
		Remove(*GetWorld(), All);
		for (AFGBuildableRailroadTrack* Half : Halves)
		{
			IFGDismantleInterface::Execute_Dismantle(Half);
		}
	});
	Then(5.0, [this] {
		const int32 Left = SignalsIn(*GetWorld()).Num();
		Expect(Left == 0, FString::Printf(TEXT("removed, %d signals left"), Left));
		int32 Rails = 0;
		for (TActorIterator<AFGBuildableRailroadTrack> One(GetWorld()); One; ++One)
		{
			++Rails;
		}
		Expect(Rails == 0, FString::Printf(TEXT("removed, %d rails left"), Rails));
	});
}
