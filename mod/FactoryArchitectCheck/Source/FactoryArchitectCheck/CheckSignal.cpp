#include "Buildables/FGBuildableRailroadSignal.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "CheckActor.h"
#include "Core/RailPlan.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGBuildableSubsystem.h"
#include "FGRailroadTrackConnectionComponent.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace SignalCheck
{
constexpr double SettleSeconds = 4.0;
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

// 두 선로 끝을 잇는 토막. 신호의 판정만 보므로 모양은 상관없다.
void Turn(UWorld& World, const FPart& What, UFGRailroadTrackConnectionComponent& From, UFGRailroadTrackConnectionComponent& To, TArray<FBuiltPart>& Into)
{
	const FTransform At(From.GetConnectorLocation());
	const FVector Span = To.GetConnectorLocation() - From.GetConnectorLocation();
	const FVector Out = From.GetConnectorNormal() * 1500.0;
	AFGBuildableRailroadTrack* Track = Cast<AFGBuildableRailroadTrack>(AFGBuildableSubsystem::Get(&World)->BeginSpawnBuildable(What.Class, At));
	Track->SetBuiltWithRecipe(What.Recipe);
	*Track->GetMutableSplinePointData() = {FSplinePointData(FVector::ZeroVector, Out), FSplinePointData(Span / 2.0 + Out, Span), FSplinePointData(Span, -Out)};
	Track->FinishSpawning(At);
	Track->GetConnection(0)->AddConnection(&From);
	Track->GetConnection(1)->AddConnection(&To);
	Into.Add({Track, What.Class, What.Recipe, At});
}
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
		const TArray<AFGBuildableRailroadSignal*> Signals = SignalsIn(*GetWorld());
		for (const AFGBuildableRailroadSignal* One : Signals)
		{
			const bool bBad = One->GetBlockValidation() != ERailroadBlockValidation::RBV_Valid || One->IsBiDirectional();
			Bad += bBad ? 1 : 0;
			Loose += One->GetGuardedConnections().Num() != 1 || One->GetObservedConnections().Num() != 1 ? 1 : 0;
			if (bBad)
			{
				Report(FString::Printf(TEXT("  %s at %s validation %d aspect %d two-way %d"), *When, *One->GetActorLocation().ToCompactString(), static_cast<int32>(One->GetBlockValidation()), static_cast<int32>(One->GetAspect()), One->IsBiDirectional()));
			}
		}
		Expect(Bad == Wrong && Loose == 0, FString::Printf(TEXT("%s: %d signals, %d in error of %d expected, %d loose"), *When, Signals.Num(), Bad, Wrong, Loose));
	};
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
	Then(0.0, [this] {
		const auto Ends = [](const FRoad& Road, int32 End) {
			TArray<UFGRailroadTrackConnectionComponent*> Open;
			for (AFGBuildableRailroadTrack* Track : PartsOf<AFGBuildableRailroadTrack>(Road.Place.Built))
			{
				if (!Track->GetConnection(End)->IsConnected())
				{
					Open.Add(Track->GetConnection(End));
				}
			}
			return Open;
		};
		const TArray<UFGRailroadTrackConnectionComponent*> Near = Ends(Roads[0], 0);
		const TArray<UFGRailroadTrackConnectionComponent*> Far = Ends(Roads[1], 1);
		Expect(Near.Num() == 2 && Far.Num() == 2, TEXT("two open rails at both ends"));
		if (Near.Num() == 2 && Far.Num() == 2)
		{
			Turn(*GetWorld(), Game.PartOf(Part::RailTrack), *Near[0], *Near[1], Loose);
			Turn(*GetWorld(), Game.PartOf(Part::RailTrack), *Far[0], *Far[1], Loose);
		}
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
		TArray<FBuiltPart> All = Roads[0].Place.Built;
		All.Append(Roads[1].Place.Built);
		All.Append(Loose);
		All.Append(Roads.Last().Place.Built);
		Loose = All;
		Remove(*GetWorld(), All);
	});
	Then(5.0, [this] {
		const int32 Left = SignalsIn(*GetWorld()).Num();
		Expect(Left == 0, FString::Printf(TEXT("removed, %d signals left"), Left));
	});
}
