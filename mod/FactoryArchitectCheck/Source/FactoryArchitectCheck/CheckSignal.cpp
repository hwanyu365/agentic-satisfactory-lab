#include "Buildables/FGBuildableRailroadSignal.h"
#include "Buildables/FGBuildableRailroadSwitchControl.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "CheckActor.h"
#include "Core/RailBranch.h"
#include "Core/RailPlan.h"
#include "Core/WayDesign.h"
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

void ACheckActor::TellSignals(const FString& When, int32 Wrong)
{
	using namespace SignalCheck;
	int32 Bad = 0;
	int32 Stray = 0;
	int32 Blind = 0;
	const TArray<AFGBuildableRailroadSignal*> Signals = SignalsIn(*GetWorld());
	for (AFGBuildableRailroadSignal* One : Signals)
	{
		Blind += One->GetObservedBlock().IsValid() ? 0 : 1;
		const bool bBad = One->GetBlockValidation() != ERailroadBlockValidation::RBV_Valid || One->IsBiDirectional();
		Bad += bBad ? 1 : 0;
		Stray += One->GetGuardedConnections().Num() != 1 || One->GetObservedConnections().Num() != 1 ? 1 : 0;
		if (bBad)
		{
			Report(FString::Printf(TEXT("  %s at %s validation %d aspect %d two-way %d"), *When, *One->GetActorLocation().ToCompactString(), static_cast<int32>(One->GetBlockValidation()), static_cast<int32>(One->GetAspect()), One->IsBiDirectional()));
		}
	}
	if (Bad != Wrong)
	{
		// 신호가 가른 두 구간이 합쳐졌으면 어느 선로가 겹친 것으로 세어졌는지 본다.
		const FArrayProperty* Overlapping = FindFProperty<FArrayProperty>(AFGBuildableRailroadTrack::StaticClass(), TEXT("mOverlappingTracks"));
		const auto Ends = [](const AFGBuildableRailroadTrack& Track) { return Track.GetConnection(0)->GetConnectorLocation().ToCompactString() + TEXT("~") + Track.GetConnection(1)->GetConnectorLocation().ToCompactString(); };
		for (TActorIterator<AFGBuildableRailroadTrack> Track(GetWorld()); Track; ++Track)
		{
			const TSharedPtr<FFGRailroadSignalBlock> Block = Track->GetSignalBlock().Pin();
			Report(FString::Printf(TEXT("  track %s block %d"), *Ends(**Track), Block.IsValid() ? Block->ID : -1));
			if (Overlapping != nullptr)
			{
				for (const TObjectPtr<AFGBuildableRailroadTrack>& Other : *Overlapping->ContainerPtrToValuePtr<TArray<TObjectPtr<AFGBuildableRailroadTrack>>>(*Track))
				{
					Report(TEXT("    overlaps ") + (Other != nullptr ? Ends(*Other) : FString(TEXT("nothing"))));
				}
			}
		}
	}
	// 구간을 잃은 신호는 판정이 정상으로 남아도 기차를 세우거나 그냥 보낸다.
	Expect(Blind == 0, FString::Printf(TEXT("%s: %d signals of %d watch no block"), *When, Blind, Signals.Num()));
	// 한 자리에 선로가 두 벌이면 신호 구간이 합쳐지고 해체해도 한 벌이 남는다.
	int32 Twins = 0;
	for (TActorIterator<AFGBuildableRailroadTrack> One(GetWorld()); One; ++One)
	{
		FVector Middle;
		FVector Ahead;
		One->GetWorldLocationAndDirectionAtDistance(One->GetLength() / 2.0, Middle, Ahead);
		for (TActorIterator<AFGBuildableRailroadTrack> Other(GetWorld()); Other; ++Other)
		{
			FVector Near;
			FVector Way;
			Other->GetWorldLocationAndDirectionAtDistance(Other->FindTrackPositionClosestToWorldLocation(Middle).Offset, Near, Way);
			Twins += *One != *Other && FVector::Dist(Near, Middle) < 1.0 ? 1 : 0;
		}
	}
	Expect(Twins == 0, FString::Printf(TEXT("%s: %d rails lie on another"), *When, Twins));
	Expect(Bad == Wrong && Stray == 0, FString::Printf(TEXT("%s: %d signals, %d in error of %d expected, %d loose"), *When, Signals.Num(), Bad, Wrong, Stray));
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
	const auto Tell = [this](const FString& When, int32 Wrong) { TellSignals(When, Wrong); };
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
	Until(RideSeconds, [this] { return HasRidden(); }, [this] { CheckRide(); });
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

FString ACheckActor::WhyNoForkSignals(const FVector& Aim, bool bAgainst)
{
	const TOptional<FRailFork> Fork = RailForkAt(*GetWorld(), Aim, 500.0, 0.0, true);
	if (!Fork)
	{
		return TEXT("no fork");
	}
	const RoadLayout Layout{3, BranchSlices(90.0, 3), std::vector<std::int32_t>(BranchSlices(90.0, 3).size() + 1)};
	const FVector From = Fork->At.GetLocation() / 100.0;
	const SitePose Pose = PoseFromFront(From.X, From.Y, Fork->At.Rotator().Yaw, {TileMeters, 3 * TileMeters});
	std::vector<SignalPost> Posts = std::get<Plan>(MakeRail(Layout, {true, false, 0, SignalCheck::Spacing}, Game.Catalog, {}, true)).Signals;
	for (SignalPost& Post : Posts)
	{
		Post.Facing = !bAgainst ? Post.Facing : Post.Facing == Direction::Back ? Direction::Front : Direction::Back;
	}
	return WhyUnsignalledFork(*GetWorld(), FTransform(FRotator(0.0, Pose.Yaw, 0.0), FVector(Pose.X, Pose.Y, From.Z) * 100.0), Posts);
}

// 기차가 기다리는 까닭은 앞 신호와 그 너머 구간의 상태에 있다.
void ACheckActor::TellAspects()
{
	if (Engine != nullptr)
	{
		Report(FString::Printf(TEXT("  train heads %.0f"), Engine->GetActorRotation().Yaw));
	}
	for (AFGBuildableRailroadSignal* One : SignalCheck::SignalsIn(*GetWorld()))
	{
		const TSharedPtr<FFGRailroadSignalBlock> Block = One->GetObservedBlock().Pin();
		Report(FString::Printf(TEXT("  signal at %s yaw %.0f path %d aspect %d watches block %d occupied %d path %d"), *One->GetActorLocation().ToCompactString(), One->GetActorRotation().Yaw, One->IsPathSignal(), static_cast<int32>(One->GetAspect()), Block.IsValid() ? Block->ID : -1, Block.IsValid() && Block->IsOccupied(), Block.IsValid() && Block->IsPathBlock()));
	}
}

void ACheckActor::SweepRails(TFunctionRef<bool(const FVector&)> Wanted)
{
	TArray<AFGBuildableRailroadTrack*> Swept;
	for (TActorIterator<AFGBuildableRailroadTrack> Track(GetWorld()); Track; ++Track)
	{
		if (!Track->IsActorBeingDestroyed() && !Track->GetIsOwnedByPlatform() && Wanted((Track->GetConnection(0)->GetConnectorLocation() + Track->GetConnection(1)->GetConnectorLocation()) / 2.0))
		{
			Swept.Add(*Track);
		}
	}
	for (AFGBuildableRailroadTrack* Track : Swept)
	{
		IFGDismantleInterface::Execute_Dismantle(Track);
	}
}

void ACheckActor::StartForkSignals()
{
	using namespace SignalCheck;
	KeepPlayer();
	const FTransform Trunk(FVector(-160000.0, -270000.0, 60000.0));
	const auto On = [Trunk](double Along) { return Trunk.TransformPosition(FVector(Along * 100.0, 1600.0, 20.0)); };
	const auto Lay = [this](const FTransform& Site, double Forward, std::size_t Design, std::int32_t Tiles) {
		FRoad Road;
		Road.Place.Name = FString::Printf(TEXT("trunk of design %d"), static_cast<int32>(Design));
		Road.Place.Site = Site;
		Road.Layout = {3, RailSlices(Forward, 0.0, 3), {}};
		Road.Layout.Levels.assign(Road.Layout.Slices.size() + 1, 0);
		Road.Place.Plan = std::get<Plan>(MakeRail(Road.Layout, {true, false, Design, Tiles}, Game.Catalog));
		BuildRail(Road);
		Roads.Add(Road);
		Forks.Add({});
	};
	const auto LoopAt = [this](int32 Index, const TCHAR* Name) {
		const FRoad Leg = Roads[Index];
		const RoadSlice& Last = Leg.Layout.Slices.back();
		AddLoop(Leg.Place.Site.TransformPosition(FVector(Last.X, Last.Y, 0.0) * 100.0), Name);
	};
	const auto ClearAll = [this] {
		for (const FRoad& Road : Roads)
		{
			Remove(*GetWorld(), Road.Place.Built);
		}
		SweepRails([](const FVector&) { return true; });
	};
	Then(1.0, [this, Trunk, Lay, LoopAt] {
		Expect(Game.Catalog.Unlocked[SlotOf(0, Part::PathSignal)] && Game.PartOf(Part::PathSignal).IsValid(), TEXT("path signal is usable"));
		Roads.Reset();
		Forks.Reset();
		Lay(Trunk, 480.0, 0, Spacing);
		LoopAt(0, TEXT("trunk-far-loop"));
		AddLoop(Trunk.TransformPosition(FVector(0.0, 1200.0, 0.0)), TEXT("trunk-near-loop"));
	});
	Then(SettleSeconds, [this, On] {
		TellSignals(TEXT("trunk"), 0);
		const auto Refused = [this](const TCHAR* Name, const FString& Why, const TCHAR* Wanted) { Expect(Why.Contains(Wanted), FString::Printf(TEXT("%s gets no signals: %s"), Name, *Why)); };
		Refused(TEXT("fork by a signal"), WhyNoForkSignals(On(200.0)), TEXT("기존 신호가 분기에"));
		Refused(TEXT("fork before a bend"), WhyNoForkSignals(On(456.0)), TEXT("곧고 평평한"));
		Refused(TEXT("fork against the signals"), WhyNoForkSignals(On(224.0), true), TEXT("왼쪽 선로"));
		const FString Clear = WhyNoForkSignals(On(224.0));
		Expect(Clear.IsEmpty(), TEXT("fork between signals is clear ") + Clear);
		ForkFrom(On(224.0), 0.0, -90.0, true, TEXT("broken"), Spacing, true);
	});
	Then(SettleSeconds, [this] {
		Expect(SignalsIn(*GetWorld()).Num() == 8, TEXT("a failed fork leaves the old signals"));
		TellSignals(TEXT("after a failed fork"), 0);
	});
	Then(0.0, [this, On] { ForkFrom(On(128.0), 0.0, 90.0, true, TEXT("signalled-right"), Spacing); });
	Then(0.5, [this, On] { ForkFrom(On(224.0), 0.0, -90.0, true, TEXT("signalled-left"), Spacing); });
	Then(0.5, [this, On] { ForkFrom(On(344.0), 180.0, 200.0, true, TEXT("signalled-backward"), Spacing); });
	Then(1.0, [this, Lay, LoopAt] {
		if (Roads.Num() != 6)
		{
			Fail(TEXT("signalled forks are missing"));
			return;
		}
		int32 Paths = 0;
		int32 Wanted = 8;
		for (const int32 Index : {3, 4, 5})
		{
			Wanted += static_cast<int32>(Roads[Index].Place.Plan.Signals.size());
			for (const FBuiltPart& Part : Roads[Index].Place.Built)
			{
				Paths += Part.Class == Game.PartOf(Part::PathSignal).Class ? 1 : 0;
			}
			CheckFork(Index);
		}
		const int32 Stood = SignalsIn(*GetWorld()).Num();
		Expect(Paths == 9 && Stood == Wanted, FString::Printf(TEXT("forks stand %d path signals of 9, %d signals of %d"), Paths, Stood, Wanted));
		const RoadSlice Last = Roads[3].Layout.Slices.back();
		const TOptional<FTransform> End = OpenRailEnd(*GetWorld(), Roads[3].Place.Site.TransformPosition(FVector(Last.X, Last.Y, 0.0) * 100.0), 1000.0, true);
		if (!End)
		{
			Fail(TEXT("the right fork has no open end"));
			return;
		}
		Lay(FTransform(End->GetRotation(), End->TransformPosition(FVector(0.0, -1200.0, 0.0))), 104.0, 0, 0);
		LoopAt(6, TEXT("right-loop"));
		LoopAt(4, TEXT("left-loop"));
		LoopAt(5, TEXT("backward-loop"));
	});
	Then(SettleSeconds, [this] {
		TellSignals(TEXT("three signalled forks"), 0);
		int32 Controls = 0;
		for (TActorIterator<AFGBuildableRailroadSwitchControl> Control(GetWorld()); Control; ++Control)
		{
			++Controls;
		}
		Expect(Controls == 6, FString::Printf(TEXT("three double forks have %d switches of 6"), Controls));
	});
	Then(0.0, [this] {
		if (Roads.Num() == 10)
		{
			const FTransform Site = Roads[6].Place.Site;
			ForkFrom(Site.TransformPosition(FVector(4000.0, 1600.0, 20.0)), Site.Rotator().Yaw, 90.0, false, TEXT("station-leg"));
		}
	});
	Then(SettleSeconds, [this] { TellSignals(TEXT("after the station leg"), 0); });
	Then(1.0, [this] {
		FStation Leg;
		Leg.Name = TEXT("leg-end");
		Leg.Cars = 1;
		Leg.Rail = Roads.Last().Place.Built;
		BuildStation(Leg);
		Stations.Add(Leg);
	});
	Then(SettleSeconds, [this] {
		TellSignals(TEXT("with a station"), 0);
	});
	Then(0.0, [this] {
		if (Roads.Num() != 11 || Stations.Num() != 1)
		{
			Fail(TEXT("no way to ride"));
			return;
		}
		// 왼쪽 가지에서 나가 고리를 돌고, 본선에 합쳐 분기를 곧게 지나고, 다시 돌아와 오른쪽 가지로 갈라진다.
		const auto Farthest = [this](int32 Index) { return Roads[Index].Place.Site.TransformPosition(FVector(4370.0, 2000.0, 0.0)); };
		const FVector LegEnd = PartsOf<AFGBuildableRailroadTrack>(Roads[10].Place.Built).Last()->GetConnection(1)->GetConnectorLocation();
		for (AFGBuildableRailroadTrack* Track : PartsOf<AFGBuildableRailroadTrack>(Roads[8].Place.Built))
		{
			for (UFGRailroadTrackConnectionComponent* Out : Track->GetConnection(0)->GetConnections())
			{
				if (Out->GetTrack() != nullptr && PartsOf<AFGBuildableRailroadTrack>(Roads[4].Place.Built).Contains(Out->GetTrack()))
				{
					Ride(*Out->GetTrack(), Stations[0], {Farthest(8), Farthest(2), LegEnd});
					return;
				}
			}
		}
		Fail(TEXT("no track to ride on"));
	});
	Until(RideSeconds, [this] { return HasRidden(); }, [this, Trunk] {
		if (!Riding.IsEmpty())
		{
			TellAspects();
		}
		CheckRide();
		for (const FStation& Station : Stations)
		{
			Remove(*GetWorld(), Station.Built);
		}
		for (int32 Index = Roads.Num() - 1; Index > 2; --Index)
		{
			Remove(*GetWorld(), Roads[Index].Place.Built);
		}
		// 본선 밖에서 갈라지려고 나눈 토막은 지은 목록에 없다.
		SweepRails([Trunk](const FVector& Middle) { return FMath::Abs(Trunk.InverseTransformPosition(Middle).Y) > 6000.0; });
	});
	Then(5.0, [this, ClearAll] {
		Expect(SignalsIn(*GetWorld()).Num() == 8, TEXT("removed forks leave the old signals"));
		TellSignals(TEXT("after removing the forks"), 0);
		ClearAll();
	});
	// 신호가 없는 본선.
	Then(5.0, [this, Trunk, On] {
		Roads.Reset();
		Forks.Reset();
		FRoad Bare;
		Bare.Place.Name = TEXT("bare trunk");
		Bare.Place.Site = Trunk;
		Bare.Layout = {3, RailSlices(280.0, 0.0, 3), {}};
		for (std::size_t Bound = 0; Bound <= Bare.Layout.Slices.size(); ++Bound)
		{
			Bare.Layout.Levels.push_back(std::clamp(static_cast<std::int32_t>(Bound) - 20, 0, 3));
		}
		Bare.Place.Plan = std::get<Plan>(MakeRail(Bare.Layout, {true}, Game.Catalog));
		BuildRail(Bare);
		Roads.Add(Bare);
		Forks.Add({});
		ForkFrom(On(56.0), 0.0, -90.0, true, TEXT("unsignalled-left"));
		for (const double Along : {64.0, 72.0, 80.0})
		{
			const FString Why = WhyNoForkSignals(On(Along));
			Expect(Why.Contains(TEXT("다른 ")), FString::Printf(TEXT("fork %.0f m past another gets no signals: %s"), Along - 56.0, *Why));
		}
		const FString AtHill = WhyNoForkSignals(On(136.0));
		Expect(AtHill.Contains(TEXT("평평한")), TEXT("fork before a slope gets no signals: ") + AtHill);
		const FString AtEnd = WhyNoForkSignals(On(256.0));
		Expect(AtEnd.Contains(TEXT("평평한")), TEXT("fork before the end gets no signals: ") + AtEnd);
	});
	Then(0.5, [this, On] { ForkFrom(On(120.0), 0.0, 90.0, true, TEXT("signalled-by-a-slope"), Spacing); });
	Then(0.5, [this, On] { ForkFrom(On(16.0), 0.0, 90.0, true, TEXT("before-the-others")); });
	Then(0.5, [this, Trunk] {
		if (Roads.Num() != 4)
		{
			Fail(TEXT("bare trunk has no signalled fork"));
			return;
		}
		for (const int32 Index : {1, 2, 3})
		{
			CheckFork(Index);
		}
		AddLoop(Trunk.TransformPosition(FVector(28000.0, 1200.0, 300.0)), TEXT("bare-far-loop"));
		AddLoop(Trunk.TransformPosition(FVector(0.0, 1200.0, 0.0)), TEXT("bare-near-loop"));
		const FRoad Leg = Roads[2];
		const RoadSlice& Last = Leg.Layout.Slices.back();
		AddLoop(Leg.Place.Site.TransformPosition(FVector(Last.X, Last.Y, 0.0) * 100.0), TEXT("bare-leg-loop"));
	});
	Then(SettleSeconds, [this, ClearAll] {
		Expect(SignalsIn(*GetWorld()).Num() == 6, TEXT("only the fork has signals"));
		TellSignals(TEXT("signalled fork from a bare trunk"), 0);
		ClearAll();
	});
	Then(5.0, [this, Trunk, Lay] {
		Roads.Reset();
		Forks.Reset();
		for (std::size_t Design = 0; Design < WayDesigns().size(); ++Design)
		{
			const FTransform Site(Trunk.TransformPosition(FVector(0.0, Design * 5000.0 - 12000.0, 0.0)));
			Lay(Site, 104.0, Design, 0);
			const FString Why = WhyNoForkSignals(Site.TransformPosition(FVector(4000.0, 1600.0, 20.0)));
			const bool bGlass = FStringView(WayDesigns()[Design].Name) == TEXTVIEW("유리 지붕 길");
			const FString Line = FString::Printf(TEXT("fork from %s: %s"), WayDesigns()[Design].Name, *Why);
			Design == 0 || bGlass ? Expect(Why.Contains(TEXT("구조물")) == bGlass && Why.IsEmpty() != bGlass, Line) : Report(Line);
		}
		for (const FRoad& Road : Roads)
		{
			Remove(*GetWorld(), Road.Place.Built);
		}
	});
}
