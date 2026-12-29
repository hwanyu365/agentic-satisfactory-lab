#include "Buildables/FGBuildableRailroadSwitchControl.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "CheckActor.h"
#include "Core/RailBranch.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGRailroadTrackConnectionComponent.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;

namespace ForkCheck
{
const FTransform Single(FRotator(0.0, 37.0, 0.0), FVector(-60000.0, -200000.0, 60000.0));
const FTransform Double(FRotator(0.0, 90.0, 0.0), FVector(-60000.0, -260000.0, 60000.0));
constexpr double Headroom = 700.0;
constexpr double StraightMeters = 240.0;

// 떠나는 방향으로 그 자리에 닿는 연결구.
UFGRailroadTrackConnectionComponent* Behind(UWorld& World, const FVector& At, const FVector& Out)
{
	for (TActorIterator<AFGBuildableRailroadTrack> Track(&World); Track; ++Track)
	{
		for (const int32 End : {0, 1})
		{
			UFGRailroadTrackConnectionComponent* One = Track->GetConnection(End);
			if (FVector::Dist(One->GetConnectorLocation(), At) < 20.0 && (One->GetConnectorNormal() | Out) > 0.99)
			{
				return One;
			}
		}
	}
	return nullptr;
}

// 기존 선로 위의 점에서 가장 가까운 선로까지의 거리와 방향이 어긋난 정도, 그 자리를 지나는 선로의 길이 합.
FString Straightness(UWorld& World, const FTransform& Site, double Side, const TSet<const AActor*>& Branches, bool& bGood)
{
	double Worst = 0.0;
	double Turned = 0.0;
	TSet<const AFGBuildableRailroadTrack*> Seen;
	double Length = 0.0;
	for (double Along = 0.5; Along < StraightMeters; Along += 0.5)
	{
		const FVector Wanted = Site.TransformPosition(FVector(Along, Side, 0.0) * 100.0);
		double Nearest = MAX_dbl;
		double Facing = 0.0;
		const AFGBuildableRailroadTrack* Closest = nullptr;
		for (TActorIterator<AFGBuildableRailroadTrack> Track(&World); Track; ++Track)
		{
			if (Branches.Contains(*Track))
			{
				continue;
			}
			FVector At;
			FVector Ahead;
			Track->GetWorldLocationAndDirectionAtDistance(Track->FindTrackPositionClosestToWorldLocation(Wanted).Offset, At, Ahead);
			const double Facing2 = FMath::Abs(Ahead | Site.GetUnitAxis(EAxis::X));
			if (FVector::Dist(At, Wanted) + (1.0 - Facing2) * 100.0 < Nearest)
			{
				Nearest = FVector::Dist(At, Wanted) + (1.0 - Facing2) * 100.0;
				Facing = Facing2;
				Closest = *Track;
			}
		}
		Worst = FMath::Max(Worst, Nearest);
		Turned = FMath::Max(Turned, 1.0 - Facing);
		if (Closest != nullptr && !Seen.Contains(Closest))
		{
			Seen.Add(Closest);
			Length += Closest->GetLength() / 100.0;
		}
	}
	bGood = Worst < 5.0 && Turned < 0.001 && FMath::Abs(Length - StraightMeters) < 0.3;
	return FString::Printf(TEXT("pieces %d length %.2f m worst %.1f cm turned %.4f"), Seen.Num(), Length, Worst, Turned);
}
}

void ACheckActor::StartForks()
{
	const auto Lay = [this](const FTransform& Site, bool bDouble, const FString& Name) {
		FRoad Road;
		Road.Place.Name = Name;
		Road.Place.Site = Site;
		Road.Layout.WidthTiles = bDouble ? 3 : 2;
		Road.Layout.Slices = RailSlices(ForkCheck::StraightMeters, 0.0, Road.Layout.WidthTiles);
		Road.Layout.Levels.assign(Road.Layout.Slices.size() + 1, 0);
		Road.Place.Plan = std::get<Plan>(MakeRail(Road.Layout, {bDouble}, Game.Catalog));
		BuildRail(Road);
		Roads.Add(Road);
		Forks.Add({});
	};
	Then(0.0, [Lay] {
		Lay(ForkCheck::Single, false, TEXT("single"));
		Lay(ForkCheck::Double, true, TEXT("double"));
	});
	const auto On = [](const FTransform& Site, double Along, double Side) { return Site.TransformPosition(FVector(Along, Side, 0.2) * 100.0); };
	const FTransform& One = ForkCheck::Single;
	const FTransform& Two = ForkCheck::Double;
	// 게임은 나눈 선로를 다음 순간에 치운다.
	Then(3.0, [this, On, One] { ForkFrom(On(One, 41.0, 8.5), 37.0, 70.0, false, TEXT("single-right")); });
	Then(0.5, [this, On, One] { ForkFrom(On(One, 98.0, 8.0), 50.0, -60.0, false, TEXT("single-left-at-seam")); });
	Then(0.5, [this, On, One] { ForkFrom(On(One, 201.0, 7.0), 37.0 + 180.0, 50.0, false, TEXT("single-backward")); });
	Then(0.5, [this, On, Two] { ForkFrom(On(Two, 60.0, 16.0), 90.0, 70.0, true, TEXT("double-right")); });
	Then(0.5, [this, On, Two] { ForkFrom(On(Two, 180.0, 8.5), -90.0, 60.0, true, TEXT("double-backward")); });
	Then(0.5, [this, On, Two] { ForkFrom(On(Two, 90.0, 8.0), 90.0, -70.0, false, TEXT("single-from-double")); });
	Then(3.0, [this, On, One] {
		const auto Refused = [this](const TCHAR* Name, const FVector& Aim, double Yaw, bool bDouble) {
			const TOptional<FRailFork> Fork = RailForkAt(*GetWorld(), Aim, 500.0, Yaw, bDouble);
			const FString Line = FString::Printf(TEXT("%s found %d: %s"), Name, Fork.IsSet(), Fork ? *Fork->Problem : TEXT(""));
			Fork && !Fork->Problem.IsEmpty() ? Report(TEXT("ok refused ") + Line) : Fail(Line);
		};
		Refused(TEXT("same place"), On(One, 41.0, 8.0), 37.0, false);
		Refused(TEXT("double on single"), On(One, 161.0, 8.0), 37.0, true);
		const TOptional<FRailFork> None = RailForkAt(*GetWorld(), On(One, 41.0, -30.0), 500.0, 37.0, false);
		None ? Fail(TEXT("fork away from rails")) : Report(TEXT("ok no fork away from rails"));
		for (int32 Index = 2; Index < Roads.Num(); ++Index)
		{
			CheckFork(Index);
		}
		TSet<const AActor*> Branches;
		for (int32 Index = 2; Index < Roads.Num(); ++Index)
		{
			for (const FBuiltPart& Part : Roads[Index].Place.Built)
			{
				Branches.Add(Part.Actor.Get());
			}
		}
		for (const auto& [Site, Side] : {std::pair(ForkCheck::Single, 8.0), std::pair(ForkCheck::Double, 8.0), std::pair(ForkCheck::Double, 16.0)})
		{
			bool bGood = false;
			const FString Line = TEXT("old rail ") + ForkCheck::Straightness(*GetWorld(), Site, Side, Branches, bGood);
			bGood ? Report(TEXT("ok ") + Line) : Fail(Line);
		}
	});
	Then(1.0, [this] {
		for (int32 Index = 2; Index < Roads.Num(); ++Index)
		{
			Remove(*GetWorld(), Roads[Index].Place.Built);
		}
	});
	Then(4.0, [this] {
		int32 Controls = 0;
		for (TActorIterator<AFGBuildableRailroadSwitchControl> Control(GetWorld()); Control; ++Control)
		{
			++Controls;
		}
		int32 Left = 0;
		int32 Broken = 0;
		for (int32 Index = 2; Index < Roads.Num(); ++Index)
		{
			Left += CountRemaining(*GetWorld(), Roads[Index].Place.Built);
			for (const FVector& At : Forks[Index].Joints)
			{
				const UFGRailroadTrackConnectionComponent* Old = ForkCheck::Behind(*GetWorld(), At, Forks[Index].At.GetUnitAxis(EAxis::X));
				Broken += Old == nullptr || Old->GetConnections().Num() != 1 ? 1 : 0;
			}
		}
		const FString Line = FString::Printf(TEXT("after removal controls %d branch parts %d broken old joints %d"), Controls, Left, Broken);
		Controls == 0 && Left == 0 && Broken == 0 ? Report(TEXT("ok ") + Line) : Fail(Line);
	});
	// 첫 선로를 가른 뒤 둘째 선로에서 실패한다.
	Then(0.0, [this, On, Two] {
		TOptional<FRailFork> Fork = RailForkAt(*GetWorld(), On(Two, 60.0, 16.0), 500.0, 90.0, true);
		if (!Fork || Fork->Joints.Num() != 2)
		{
			Fail(TEXT("no double fork to fail"));
			return;
		}
		const FVector From = Fork->At.GetLocation() / 100.0;
		const SitePose Pose = PoseFromFront(From.X, From.Y, Fork->At.Rotator().Yaw, {TileMeters, 3 * TileMeters});
		RoadLayout Layout;
		Layout.WidthTiles = 3;
		Layout.Slices = BranchSlices(70.0, 3);
		Layout.Levels.assign(Layout.Slices.size() + 1, 0);
		const std::vector<LocalFloor> Bed = LocalFloors(Pose, NearbyFloors(*GetWorld(), Fork->At.GetLocation(), 4000.0));
		const Plan Rest = WithoutLaid(std::get<Plan>(MakeRail(Layout, {true}, Game.Catalog)), Bed, From.Z);
		FBuildOutcome Outcome = Build(*GetWorld(), Game, Rest, FTransform(FRotator(0.0, Pose.Yaw, 0.0), FVector(Pose.X, Pose.Y, From.Z) * 100.0), {});
		Fork->Joints[1] += FVector(0.0, 0.0, 5000.0);
		const bool bJoined = JoinFork(*GetWorld(), *Fork, Outcome);
		int32 Controls = 0;
		for (TActorIterator<AFGBuildableRailroadSwitchControl> Control(GetWorld()); Control; ++Control)
		{
			++Controls;
		}
		const FString Line = FString::Printf(TEXT("fork stops halfway built %d joined %d controls %d: %s"), Outcome.bSucceeded, bJoined, Controls, *Outcome.Problem);
		Outcome.bSucceeded && !bJoined && Controls == 1 ? Report(TEXT("ok ") + Line) : Fail(Line);
		Loose = Outcome.Built;
		Remove(*GetWorld(), Loose);
	});
	Then(4.0, [this, On, Two] {
		int32 Controls = 0;
		for (TActorIterator<AFGBuildableRailroadSwitchControl> Control(GetWorld()); Control; ++Control)
		{
			++Controls;
		}
		const int32 Left = CountRemaining(*GetWorld(), Loose);
		bool bGood = false;
		const FString Old = ForkCheck::Straightness(*GetWorld(), Two, 16.0, {}, bGood);
		const FString Line = FString::Printf(TEXT("after a failed fork controls %d branch parts %d old rail %s"), Controls, Left, *Old);
		Controls == 0 && Left == 0 && bGood ? Report(TEXT("ok ") + Line) : Fail(Line);
	});
}

void ACheckActor::ForkFrom(const FVector& Aim, double Yaw, double Right, bool bDouble, const FString& Name, int32 SignalTiles, bool bBreak)
{
	const TOptional<FRailFork> Fork = RailForkAt(*GetWorld(), Aim, 500.0, Yaw, bDouble);
	if (!Fork || !Fork->Problem.IsEmpty())
	{
		Fail(Name + TEXT(" no fork: ") + (Fork ? Fork->Problem : FString()));
		return;
	}
	FRoad Road;
	Road.Place.Name = Name;
	Road.Layout.WidthTiles = bDouble ? 3 : 2;
	const FVector From = Fork->At.GetLocation() / 100.0;
	const SitePose Pose = PoseFromFront(From.X, From.Y, Fork->At.Rotator().Yaw, {TileMeters, Road.Layout.WidthTiles * TileMeters});
	Road.Place.Site = FTransform(FRotator(0.0, Pose.Yaw, 0.0), FVector(Pose.X, Pose.Y, From.Z) * 100.0);
	Road.Layout.Slices = BranchSlices(Right, Road.Layout.WidthTiles);
	Road.Layout.Levels.assign(Road.Layout.Slices.size() + 1, 0);
	const std::vector<LocalFloor> Bed = LocalFloors(Pose, NearbyFloors(*GetWorld(), Fork->At.GetLocation(), 4000.0));
	const std::size_t Laid = LaidSlices(Road.Layout, Bed, From.Z);
	const Plan Whole = std::get<Plan>(MakeRail(Road.Layout, {bDouble, false, 0, SignalTiles}, Game.Catalog, {}, true));
	Road.Place.Plan = WithoutLaid(Whole, Bed, From.Z);
	std::vector<SignalPost>& Posts = Road.Place.Plan.Signals;
	const FString Why = WhyUnsignalledFork(*GetWorld(), Road.Place.Site, Posts);
	Expect(Why.IsEmpty() && Posts.empty() == (SignalTiles == 0), FString::Printf(TEXT("%s plans %d signals %s"), *Name, static_cast<int32>(Posts.size()), *Why));
	if (bBreak && !Posts.empty())
	{
		Posts.back().At.Z += 50.0;
	}
	const bool bFree = !IsBranchBlocked(*GetWorld(), Road.Place.Site, Road.Layout, Road.Place.Plan.Tracks, Bed, Laid, ForkCheck::Headroom);
	FBuildOutcome Outcome = Build(*GetWorld(), Game, Road.Place.Plan, Road.Place.Site, {}, Name);
	const bool bJoined = Outcome.bSucceeded && JoinFork(*GetWorld(), *Fork, Outcome) && SignalFork(*GetWorld(), Game, Road.Place.Site, Posts, Outcome);
	if (bBreak)
	{
		Expect(!bJoined && Outcome.Problem == TEXT("fork signal"), Name + TEXT(" fails at its last signal: ") + Outcome.Problem);
		Remove(*GetWorld(), Outcome.Built);
		return;
	}
	const bool bTaken = IsBranchBlocked(*GetWorld(), Road.Place.Site, Road.Layout, Road.Place.Plan.Tracks, Bed, Laid, ForkCheck::Headroom);
	const int32 Skipped = static_cast<int32>(Whole.Placements.size() - Road.Place.Plan.Placements.size());
	const FString Line = FString::Printf(TEXT("%s free %d joined %d taken after %d old tiles %d laid slices %d %s"), *Name, bFree, bJoined, bTaken, Skipped, static_cast<int32>(Laid), *Outcome.Problem);
	bFree && bJoined && bTaken && Skipped > 0 ? Report(TEXT("ok ") + Line) : Fail(Line);
	Road.Place.Built = Outcome.Built;
	Roads.Add(Road);
	Forks.Add(*Fork);
}

void ACheckActor::CheckFork(int32 Index)
{
	const FRoad& Road = Roads[Index];
	const FRailFork& Fork = Forks[Index];
	for (const FVector& At : Fork.Joints)
	{
		UFGRailroadTrackConnectionComponent* Old = ForkCheck::Behind(*GetWorld(), At, Fork.At.GetUnitAxis(EAxis::X));
		AFGBuildableRailroadSwitchControl* Control = Old != nullptr ? Old->GetSwitchControl() : nullptr;
		if (Control == nullptr || Old->GetConnections().Num() != 2)
		{
			Fail(FString::Printf(TEXT("%s old %d ways %d control %d"), *Road.Place.Name, Old != nullptr, Old ? Old->GetConnections().Num() : 0, Control != nullptr));
			continue;
		}
		const AFGBuildableRailroadTrack* First = Old->GetConnection()->GetTrack();
		Control->ToggleSwitchPosition();
		const AFGBuildableRailroadTrack* Second = Old->GetConnection()->GetTrack();
		Control->ToggleSwitchPosition();
		const AFGBuildableRailroadTrack* Again = Old->GetConnection()->GetTrack();
		const bool bOnBranch = Road.Place.Built.ContainsByPredicate([&](const FBuiltPart& Part) { return Part.Actor.Get() == First || Part.Actor.Get() == Second; });
		const bool bStraightFirst = !Road.Place.Built.ContainsByPredicate([&](const FBuiltPart& Part) { return Part.Actor.Get() == First; });
		const double Gap = FMath::Max(FVector::Dist(Old->GetConnections()[0]->GetConnectorLocation(), Old->GetConnectorLocation()), FVector::Dist(Old->GetConnections()[1]->GetConnectorLocation(), Old->GetConnectorLocation()));
		const bool bSameGraph = First->GetTrackGraphID() == Second->GetTrackGraphID();
		const FString Line = FString::Printf(TEXT("%s switch changes %d back %d reaches branch %d straight first %d gap %.1f cm one network %d"), *Road.Place.Name, First != Second, First == Again, bOnBranch, bStraightFirst, Gap, bSameGraph);
		First != Second && First == Again && bOnBranch && bStraightFirst && Gap < 12.0 && bSameGraph ? Report(TEXT("ok ") + Line) : Fail(Line);
	}
}
