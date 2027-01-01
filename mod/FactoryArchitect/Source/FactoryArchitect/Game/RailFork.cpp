#include "RailFork.h"
#include "../Core/RailSignal.h"

#include "Buildables/FGBuildableRailroadSignal.h"
#include "Buildables/FGBuildableRailroadSwitchControl.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGBuildableSubsystem.h"
#include "FGRailroadTrackConnectionComponent.h"

#include <algorithm>
#include <iterator>

using namespace FactoryArchitect;

namespace ArchitectGame
{
namespace Fork
{
constexpr double Tile = TileMeters * 100.0;
constexpr double Lane = 800.0;
constexpr double Same = 20.0;
constexpr double Parallel = 0.999;
// 이보다 짧은 토막을 남기지 않는다.
constexpr double Shortest = 200.0;
constexpr double FloorRange = 3000.0;

struct FJoint
{
	AFGBuildableRailroadTrack* Track = nullptr;
	double Offset = 0.0;
	// 이미 이음매면 떠나는 방향을 보는 연결구다.
	UFGRailroadTrackConnectionComponent* Behind = nullptr;
	FString Problem;
};

struct FPlace
{
	AFGBuildableRailroadTrack* Track = nullptr;
	double Offset = 0.0;
	FVector At = FVector::ZeroVector;
	FVector Ahead = FVector::ForwardVector;
};

TOptional<FPlace> ClosestRail(UWorld& World, const FVector& Near, double Radius, const FBuildOutcome* Branch = nullptr)
{
	TOptional<FPlace> Best;
	const auto IsPassed = [&](const AFGBuildableRailroadTrack* Track) { return Branch != nullptr && (Branch->Divided.Contains(Track) || Branch->Built.ContainsByPredicate([&](const FBuiltPart& Part) { return Part.Actor.Get() == Track; })); };
	for (TActorIterator<AFGBuildableRailroadTrack> Track(&World); Track; ++Track)
	{
		if (Track->GetIsOwnedByPlatform() || Track->IsActorBeingDestroyed() || IsPassed(*Track))
		{
			continue;
		}
		FPlace One{*Track, Track->FindTrackPositionClosestToWorldLocation(Near).Offset};
		Track->GetWorldLocationAndDirectionAtDistance(One.Offset, One.At, One.Ahead);
		if (FVector::Dist(One.At, Near) <= Radius && (!Best || FVector::DistSquared(One.At, Near) < FVector::DistSquared(Best->At, Near)))
		{
			Best = One;
		}
	}
	return Best;
}

FJoint JointAt(UWorld& World, const FVector& At, const FVector& Out, const FBuildOutcome* Branch = nullptr)
{
	FJoint Found;
	const TOptional<FPlace> Place = ClosestRail(World, At, Same, Branch);
	if (!Place || FMath::Abs(Place->Ahead | Out) < Parallel)
	{
		Found.Problem = TEXT("평평한 노반 위의 곧은 선로에서만 갈라질 수 있습니다.");
		return Found;
	}
	Found.Track = Place->Track;
	Found.Offset = Place->Offset;
	for (const int32 End : {0, 1})
	{
		UFGRailroadTrackConnectionComponent* Mine = Place->Track->GetConnection(End);
		if (Mine == nullptr || FVector::Dist(Mine->GetConnectorLocation(), At) > Same)
		{
			continue;
		}
		if (!Mine->IsConnected() || Mine->GetConnections().Num() > 1 || Mine->GetConnection()->GetConnections().Num() > 1)
		{
			Found.Problem = Mine->IsConnected() ? TEXT("이 자리에서는 이미 갈라졌습니다. 선로를 따라 옮겨 주세요.") : TEXT("선로 끝에서는 갈라질 수 없습니다. 선로를 따라 옮겨 주세요.");
			return Found;
		}
		if (Mine->GetFacingSignal() != nullptr || Mine->GetTrailingSignal() != nullptr)
		{
			Found.Problem = TEXT("신호가 선 자리에서는 갈라질 수 없습니다. 선로를 따라 옮겨 주세요.");
			return Found;
		}
		Found.Behind = (End == 1 ? Place->Ahead | Out : -(Place->Ahead | Out)) > 0.0 ? Mine : Mine->GetConnection();
		return Found;
	}
	if (Found.Offset < Shortest || Place->Track->GetLength() - Found.Offset < Shortest)
	{
		Found.Problem = TEXT("선로의 이음매와 너무 가깝습니다. 선로를 따라 옮겨 주세요.");
	}
	return Found;
}

// 게임은 선로의 점과 같은 자리에서 나누면 뒤 토막의 첫 구간을 꼬아 놓는다.
double ClearOfPoints(const AFGBuildableRailroadTrack& Track, double Offset)
{
	constexpr double Beside = 2.0;
	FVector At;
	FVector Ahead;
	Track.GetWorldLocationAndDirectionAtDistance(Offset, At, Ahead);
	const FVector Local = Track.GetActorTransform().InverseTransformPosition(At);
	const bool bOnPoint = Track.GetSplinePointData().ContainsByPredicate([&](const FSplinePointData& Point) { return FVector::Dist(Point.Location, Local) < Beside / 2.0; });
	return bOnPoint ? Offset + Beside : Offset;
}

AFGBuildableRailroadSwitchControl* PlaceSwitch(UWorld& World, UFGRailroadTrackConnectionComponent& Stem, const FVector& Out)
{
	UClass* Class = LoadClass<AFGBuildableRailroadSwitchControl>(nullptr, TEXT("/Game/FactoryGame/Buildable/Factory/Train/SwitchControl/Build_RailroadSwitchControl.Build_RailroadSwitchControl_C"));
	UClass* Recipe = LoadClass<UFGRecipe>(nullptr, TEXT("/Game/FactoryGame/Recipes/Buildings/Recipe_RailroadSwitchControl.Recipe_RailroadSwitchControl_C"));
	if (Class == nullptr || Recipe == nullptr || Class->GetPropertiesSize() < static_cast<int32>(sizeof(AFGBuildableRailroadSwitchControl)))
	{
		return nullptr;
	}
	const FTransform Beside(Out.Rotation(), Stem.GetConnectorLocation());
	AFGBuildableRailroadSwitchControl* Control = Cast<AFGBuildableRailroadSwitchControl>(AFGBuildableSubsystem::Get(&World)->BeginSpawnBuildable(Class, Beside));
	if (Control != nullptr)
	{
		Control->SetBuiltWithRecipe(Recipe);
		Control->AddControlledConnection(&Stem);
		Control->FinishSpawning(Beside);
	}
	return Control;
}

// 나눌 선로의 끝에 닿은 분기. Stem 이나 Open 이 없으면 나눈 토막이 그 자리를 잇는다.
struct FSwitchState
{
	FVector At;
	FVector Out;
	UFGRailroadTrackConnectionComponent* Stem = nullptr;
	AFGBuildableRailroadTrack* Open = nullptr;
};

TArray<FSwitchState> SwitchesOf(const AFGBuildableRailroadTrack& Track)
{
	TArray<FSwitchState> Found;
	const auto Add = [&](UFGRailroadTrackConnectionComponent& Stem) {
		const UFGRailroadTrackConnectionComponent* Open = Stem.GetConnectionAtSwitchPosition();
		if (Stem.GetConnections().Num() > 1 && Open != nullptr)
		{
			Found.Add({Stem.GetConnectorLocation(), Stem.GetConnectorNormal(), Stem.GetTrack() == &Track ? nullptr : &Stem, Open->GetTrack() == &Track ? nullptr : Open->GetTrack()});
		}
	};
	for (const int32 End : {0, 1})
	{
		UFGRailroadTrackConnectionComponent& Mine = *Track.GetConnection(End);
		Add(Mine);
		for (UFGRailroadTrackConnectionComponent* Other : Mine.GetConnections())
		{
			Add(*Other);
		}
	}
	return Found;
}

// 선로를 나누면 게임은 끝을 다시 이으면서 분기가 열린 쪽을 잊는다.
bool RestoreSwitch(const FSwitchState& Was, const TArray<AFGBuildableRailroadTrack*>& Halves)
{
	UFGRailroadTrackConnectionComponent* Stem = Was.Stem;
	for (const AFGBuildableRailroadTrack* Half : Halves)
	{
		for (const int32 End : {0, 1})
		{
			UFGRailroadTrackConnectionComponent* One = Half->GetConnection(End);
			Stem = Was.Stem == nullptr && One->GetConnections().Num() > 1 && FVector::Dist(One->GetConnectorLocation(), Was.At) < Same ? One : Stem;
		}
	}
	if (Stem == nullptr)
	{
		return false;
	}
	Stem->SortConnections();
	const TArray<UFGRailroadTrackConnectionComponent*> Ways = Stem->GetConnections();
	UFGRailroadTrackConnectionComponent* const* Open = Ways.FindByPredicate([&](const UFGRailroadTrackConnectionComponent* Way) { return Was.Open != nullptr ? Way->GetTrack() == Was.Open : Halves.Contains(Way->GetTrack()); });
	AFGBuildableRailroadSwitchControl* Control = Stem->GetSwitchControl() != nullptr ? Stem->GetSwitchControl() : PlaceSwitch(*Stem->GetWorld(), *Stem, Was.Out);
	if (Open == nullptr || Control == nullptr)
	{
		return false;
	}
	Control->SetSwitchPosition(Stem->GetSwitchPositionForTrack((*Open)->GetTrack()));
	return true;
}

// 이음매가 아니면 선로를 나눈다. Out 쪽으로 나가는 연결구를 돌려준다.
UFGRailroadTrackConnectionComponent* OpenJoint(const FJoint& Joint, const FVector& Out, FBuildOutcome& Branch)
{
	if (!Joint.Problem.IsEmpty() || Joint.Behind != nullptr)
	{
		return Joint.Problem.IsEmpty() ? Joint.Behind : nullptr;
	}
	FVector Start;
	FVector Ahead;
	Joint.Track->GetWorldLocationAndDirectionAtDistance(Joint.Offset, Start, Ahead);
	const TArray<FSwitchState> Switches = SwitchesOf(*Joint.Track);
	// 나눈 선로는 이 프레임이 끝날 때까지 남아 있어, 다음 자리를 찾을 때 다시 잡힌다.
	Branch.Divided.Add(Joint.Track);
	AFGBlueprintProxy* Owner = Joint.Track->GetBlueprintProxy();
	const TArray<AFGBuildableRailroadTrack*> Halves = AFGBuildableRailroadTrack::Split(Joint.Track, ClearOfPoints(*Joint.Track, Joint.Offset), true);
	for (AFGBuildableRailroadTrack* Half : Halves)
	{
		Rebundle(Owner, Half);
	}
	for (const FSwitchState& Switch : Switches)
	{
		if (!RestoreSwitch(Switch, Halves))
		{
			return nullptr;
		}
	}
	UFGRailroadTrackConnectionComponent* Behind = Halves.Num() != 2 ? nullptr : (Ahead | Out) > 0.0 ? Halves[0]->GetConnection(1) : Halves[1]->GetConnection(0);
	return Behind != nullptr && Behind->IsConnected() ? Behind : nullptr;
}

FVector FacingOf(const FTransform& Site, const SignalPost& Post) { return Site.TransformVectorNoScale(Post.Facing == Direction::Back ? FVector::ForwardVector : FVector::BackwardVector); }

FVector PlaceOf(const FTransform& Site, const Vector& Local) { return Site.TransformPosition(FVector(Local.X, Local.Y, Local.Z) * 100.0); }

// 두 본선 밖의 선로가 본선에 겹치도록 가까이 지난다.
bool IsCrossed(UWorld& World, const FTransform& Site, const FBox& Window)
{
	constexpr double Step = 200.0;
	// 게임은 이만큼 가까운 선로를 한 구간으로 묶는다.
	constexpr double Overlap = 600.0;
	const FBox Reach = Window.ExpandBy(FVector(0.0, Overlap, Overlap));
	const FVector Center = Site.TransformPosition(Window.GetCenter());
	for (TActorIterator<AFGBuildableRailroadTrack> Track(&World); Track; ++Track)
	{
		if (Track->IsActorBeingDestroyed() || FVector::Dist(Track->GetActorLocation(), Center) > Track->GetLength() + Reach.GetSize().Size())
		{
			continue;
		}
		for (double Along = 0.0; Along <= Track->GetLength(); Along += Step)
		{
			FVector At;
			FVector Ahead;
			Track->GetWorldLocationAndDirectionAtDistance(Along, At, Ahead);
			At = Site.InverseTransformPosition(At);
			const double Beside = FMath::Min(FMath::Abs(At.Y - Window.Min.Y), FMath::Abs(At.Y - Window.Max.Y));
			if (Reach.IsInside(At) && Beside > 2.0 * Same)
			{
				return true;
			}
		}
	}
	return false;
}

// Outward 로 선로를 따라가 처음 만나는 신호가 bTravelsOutward 로 달리는 기차를 막는다. 분기 너머는 어느 쪽으로 이어질지 정해지지 않아 보지 않는다.
bool IsAgainstSignals(const FJoint& From, const FVector& Outward, bool bTravelsOutward)
{
	constexpr int32 MostTracks = 256;
	const auto Along = [&](int32 End) { return From.Track->GetConnection(End)->GetConnectorLocation() | Outward; };
	UFGRailroadTrackConnectionComponent* Far = From.Track->GetConnection(Along(1) > Along(0) ? 1 : 0);
	for (int32 Step = 0; Step < MostTracks && Far != nullptr && Far->GetConnections().Num() == 1; ++Step)
	{
		UFGRailroadTrackConnectionComponent* Next = Far->GetConnection();
		bool bFound = false;
		bool bLets = false;
		for (const AFGBuildableRailroadSignal* Signal : {Far->GetFacingSignal(), Far->GetTrailingSignal()})
		{
			bFound |= Signal != nullptr;
			bLets |= Signal != nullptr && Signal->GetGuardedConnections().Contains(bTravelsOutward ? Far : Next);
		}
		if (bFound || Next->GetConnections().Num() != 1)
		{
			return bFound && !bLets;
		}
		Far = Next->GetOpposite();
	}
	return false;
}
}

TOptional<FRailFork> RailForkAt(UWorld& World, const FVector& Near, double Radius, double Yaw, bool bDouble)
{
	using namespace Fork;
	const TOptional<FPlace> Aimed = ClosestRail(World, Near, Radius);
	if (!Aimed)
	{
		return {};
	}
	FRailFork Found;
	const FVector Flat = Aimed->Ahead.GetSafeNormal2D();
	const FVector Out = Flat * ((Flat | FRotator(0.0, Yaw, 0.0).Vector()) < 0.0 ? -1.0 : 1.0);
	const FVector Right(-Out.Y, Out.X, 0.0);
	const FVector Beside = (Aimed->At + Right * Tile / 4.0) / 100.0;
	const std::optional<FloorTile> Bed = FloorUnder(NearbyFloors(World, Aimed->At, FloorRange), Beside.X, Beside.Y, Beside.Z);
	const FVector Center = Bed ? FVector(Bed->X, Bed->Y, Bed->Top) * 100.0 : Aimed->At;
	// 선로는 두 칸의 경계 위에 놓여 있다.
	const double Aside = FMath::Abs((Aimed->At - Center) | Right);
	const double Turned = Bed ? FMath::Abs(FRotator::NormalizeAxis(4.0 * (Bed->Yaw - Out.Rotation().Yaw))) / 4.0 : 90.0;
	const bool bOnGrid = Turned < 1.0 && FMath::Abs(Aside - Tile / 2.0) < Same && FMath::Abs(Aimed->Ahead.Z) < 0.02;
	if (!bOnGrid)
	{
		Found.Problem = TEXT("평평한 노반 위의 곧은 선로에서만 갈라질 수 있습니다.");
		return Found;
	}
	const double Along = (Aimed->At - Center) | Out;
	const FVector First = Aimed->At + Out * (FMath::GridSnap(Along - Tile / 2.0, Tile) + Tile / 2.0 - Along);
	const FJoint Mine = JointAt(World, First, Out);
	Found.Problem = Mine.Problem;
	Found.Joints.Add(First);
	Found.At = FTransform(Out.Rotation(), First);
	if (!bDouble || !Found.Problem.IsEmpty())
	{
		return Found;
	}
	for (const double Side : {1.0, -1.0})
	{
		const FVector Second = First + Right * Side * Lane;
		if (!ClosestRail(World, Second, Same))
		{
			continue;
		}
		Found.Problem = JointAt(World, Second, Out).Problem;
		Found.Joints.Add(Second);
		Found.At.SetLocation((First + Second) / 2.0);
		return Found;
	}
	Found.Problem = TEXT("복선은 나란한 두 선로에서만 갈라질 수 있습니다. 단선을 골라 주세요.");
	return Found;
}

TOptional<double> SinceSignal(UWorld& World, const FTransform& Join, double Limit)
{
	const auto Walk = [&](UFGRailroadTrackConnectionComponent* End) {
		double Meters = 0.0;
		while (true)
		{
			Meters += End->GetTrack()->GetLength() / 100.0;
			UFGRailroadTrackConnectionComponent* Far = End->GetOpposite();
			// 토막의 길이는 곡선을 잘게 나눠 재므로 조금 다르다.
			if (Meters + 0.5 >= Limit || Far == nullptr || Far->GetConnections().Num() != 1 || Far->GetConnection()->GetConnections().Num() != 1)
			{
				return Limit;
			}
			if (Far->GetFacingSignal() != nullptr || Far->GetTrailingSignal() != nullptr)
			{
				return FMath::RoundToDouble(Meters);
			}
			End = Far->GetConnection();
		}
	};
	TOptional<double> Farthest;
	int32 Found = 0;
	for (TActorIterator<AFGBuildableRailroadTrack> Track(&World); Track; ++Track)
	{
		for (const int32 End : {0, 1})
		{
			UFGRailroadTrackConnectionComponent* One = Track->GetConnection(End);
			const auto bAt = [&](double Side) { return FVector::Dist(One->GetConnectorLocation(), Join.TransformPosition(FVector(0.0, Side * Fork::Lane / 2.0, 0.0))) < Fork::Same; };
			if (One != nullptr && !One->IsConnected() && !Track->IsActorBeingDestroyed() && (bAt(1.0) || bAt(-1.0)))
			{
				++Found;
				Farthest = FMath::Max(Farthest.Get(0.0), Walk(One));
			}
		}
	}
	return Found == 2 ? Farthest : TOptional<double>();
}

bool IsBranchBlocked(UWorld& World, const FTransform& Site, const RoadLayout& Layout, const std::vector<RailTrack>& Tracks, const std::vector<LocalFloor>& Floors, std::size_t Laid, double Headroom)
{
	using namespace Fork;
	const auto Part = [&](std::size_t First, std::size_t End) {
		RoadLayout Some;
		Some.WidthTiles = Layout.WidthTiles;
		Some.Slices.assign(Layout.Slices.begin() + First, Layout.Slices.begin() + End);
		Some.Levels.assign(Layout.Levels.begin() + First, Layout.Levels.begin() + End + 1);
		return Some;
	};
	if (RoadOverlaps(World, Site, Part(Laid, Layout.Slices.size()), Headroom))
	{
		return true;
	}
	const double Base = Site.GetLocation().Z / 100.0;
	for (const LocalFloor& Fresh : NewTiles(Part(0, Laid), Floors, Base))
	{
		const FVector Low(Fresh.X * Tile, Fresh.Y * Tile, (Fresh.Top - Base - 1.0) * 100.0);
		if (OverlapsBuilding(World, Site, FBox(Low, Low + FVector(Tile, Tile, 100.0 + Headroom))))
		{
			return true;
		}
	}
	// 기존 노반 위에서는 기차가 지나는 자리만 비어 있으면 된다.
	constexpr double Bottom = 100.0;
	constexpr double HalfTrain = 250.0;
	constexpr int32 Pieces = 8;
	const FCollisionShape Shape = FCollisionShape::MakeBox(FVector(80.0, HalfTrain, (Headroom - Bottom) / 2.0));
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	const auto Local = [](const Vector& At) { return FVector(At.X, At.Y, At.Z) * 100.0; };
	for (const RailTrack& Track : Tracks)
	{
		for (std::size_t Index = 0; Index + 1 < Track.Points.size(); ++Index)
		{
			const RailPoint& A = Track.Points[Index];
			const RailPoint& B = Track.Points[Index + 1];
			for (int32 Piece = 0; Piece < Pieces; ++Piece)
			{
				const double Share = (Piece + 0.5) / Pieces;
				const FVector At = FMath::CubicInterp(Local(A.At), Local(A.Leave), Local(B.At), Local(B.Arrive), Share);
				const FVector Ahead = FMath::CubicInterpDerivative(Local(A.At), Local(A.Leave), Local(B.At), Local(B.Arrive), Share);
				TArray<FOverlapResult> Overlaps;
				World.OverlapMultiByObjectType(Overlaps, Site.TransformPosition(At + FVector(0, 0, (Bottom + Headroom) / 2.0)), Site.GetRotation() * FRotator(0.0, Ahead.Rotation().Yaw, 0.0).Quaternion(), Objects, Shape, FCollisionQueryParams(FName(TEXT("FactoryArchitect")), false));
				if (Overlaps.ContainsByPredicate([](const FOverlapResult& One) { return IsBuilding(One.GetActor()) && !One.GetActor()->IsA<AFGBuildableRailroadTrack>(); }))
				{
					return true;
				}
			}
		}
	}
	return false;
}

bool JoinFork(UWorld& World, const FRailFork& Plan, FBuildOutcome& Branch)
{
	const auto Fail = [&](const TCHAR* Why) {
		Branch.Problem = Why;
		Step(FString(TEXT("fork failed: ")) + Why);
		return false;
	};
	const FVector Out = Plan.At.GetUnitAxis(EAxis::X);
	for (const FVector& At : Plan.Joints)
	{
		UFGRailroadTrackConnectionComponent* Mine = nullptr;
		for (const FBuiltPart& Part : Branch.Built)
		{
			const AFGBuildableRailroadTrack* Track = Cast<AFGBuildableRailroadTrack>(Part.Actor.Get());
			UFGRailroadTrackConnectionComponent* Start = Track != nullptr ? Track->GetConnection(0) : nullptr;
			Mine = Start != nullptr && !Start->IsConnected() && FVector::Dist(Start->GetConnectorLocation(), At) < Fork::Same ? Start : Mine;
		}
		if (Mine == nullptr)
		{
			return Fail(TEXT("branch start"));
		}
		// 새 가지도 같은 자리에서 시작한다.
		UFGRailroadTrackConnectionComponent* Behind = Fork::OpenJoint(Fork::JointAt(World, At, Out, &Branch), Out, Branch);
		if (Behind == nullptr)
		{
			return Fail(TEXT("split"));
		}
		AFGBuildableRailroadTrack* Straight = Behind->GetConnection()->GetTrack();
		Behind->AddConnection(Mine);
		AFGBuildableRailroadSwitchControl* Control = Fork::PlaceSwitch(World, *Behind, Out);
		if (Control == nullptr)
		{
			return Fail(TEXT("switch control"));
		}
		// 게임은 나중에 왼쪽 선로부터 다시 세면서 번호는 그대로 둔다. 먼저 세지 않으면 왼쪽 가지로 열린다.
		Behind->SortConnections();
		Control->SetSwitchPosition(Behind->GetSwitchPositionForTrack(Straight));
		if (Behind->GetConnections().Num() != 2)
		{
			return Fail(TEXT("branch connection"));
		}
	}
	RenewSignalBlocks(World);
	return true;
}

FString WhyUnsignalledFork(UWorld& World, const FTransform& Site, const std::vector<SignalPost>& Posts)
{
	using namespace Fork;
	std::vector<SignalPost> Main;
	std::copy_if(Posts.begin(), Posts.end(), std::back_inserter(Main), [](const SignalPost& One) { return One.OnMain; });
	if (Main.empty())
	{
		return FString();
	}
	FBox Window(ForceInit);
	for (const SignalPost& Post : Main)
	{
		Window += FVector(Post.At.X, Post.At.Y, Post.At.Z) * 100.0;
	}
	Window = Window.ExpandBy(Same);
	for (TActorIterator<AFGBuildableRailroadTrack> Track(&World); Track; ++Track)
	{
		for (const int32 End : {0, 1})
		{
			const UFGRailroadTrackConnectionComponent* One = Track->GetConnection(End);
			if (One == nullptr || Track->IsActorBeingDestroyed() || !Window.IsInsideOrOn(Site.InverseTransformPosition(One->GetConnectorLocation())))
			{
				continue;
			}
			if (One->GetFacingSignal() != nullptr || One->GetTrailingSignal() != nullptr)
			{
				return TEXT("기존 신호가 분기에 너무 가까워 신호 없이 짓습니다. 선로를 따라 옮기면 세울 수 있습니다.");
			}
			if (One->GetConnections().Num() > 1)
			{
				return TEXT("다른 분기가 너무 가까워 신호 없이 짓습니다. 선로를 따라 옮기면 세울 수 있습니다.");
			}
		}
	}
	const double Middle = Window.GetCenter().X / 100.0;
	for (const SignalPost& Post : Main)
	{
		const FVector Way = FacingOf(Site, Post);
		const FJoint Joint = JointAt(World, PlaceOf(Site, Post.At), Way);
		bool bStraight = Joint.Problem.IsEmpty();
		for (double X = Window.Min.X + Same; bStraight && X < Window.Max.X; X += Tile)
		{
			const TOptional<FPlace> Place = ClosestRail(World, Site.TransformPosition(FVector(X, Post.At.Y * 100.0, 0.0)), Same);
			bStraight = Place && FMath::Abs(Place->Ahead | Way) > Parallel;
		}
		if (!bStraight)
		{
			return TEXT("갈라지는 곳 앞뒤에 신호를 세울 곧고 평평한 자리가 모자라 신호 없이 짓습니다. 선로를 따라 옮기면 세울 수 있습니다.");
		}
		const bool bAfter = Post.At.X > Middle;
		const FVector Outward = Site.TransformVectorNoScale(bAfter ? FVector::ForwardVector : FVector::BackwardVector);
		if (IsAgainstSignals(Joint, Outward, (Way | Outward) > 0.0))
		{
			return TEXT("기존 신호가 왼쪽 선로로 달리는 방향이라 신호 없이 짓습니다.");
		}
	}
	if (IsCrossed(World, Site, Window))
	{
		return TEXT("다른 선로가 분기의 앞뒤를 가까이 지나 신호 없이 짓습니다. 선로를 따라 옮기면 세울 수 있습니다.");
	}
	for (const SignalPost& Post : Main)
	{
		constexpr double HalfDepth = 120.0;
		constexpr double Bottom = 50.0;
		const double Side = Post.Foot.Y > Post.At.Y ? 1.0 : -1.0;
		const FVector Stand(Post.At.X * 100.0, Post.At.Y * 100.0, 0.0);
		FBox Body(ForceInit);
		Body += Stand + FVector(-HalfDepth, Side * 90.0, Bottom);
		Body += Stand + FVector(HalfDepth, Side * 500.0, SignalMeters * 100.0);
		if (OverlapsBuilding(World, Site, Body, false))
		{
			return TEXT("기존 철도의 구조물이나 다른 건물에 막혀 신호 없이 짓습니다.");
		}
	}
	return FString();
}

bool SignalFork(UWorld& World, const FGameParts& Game, const FTransform& Site, const std::vector<SignalPost>& Posts, FBuildOutcome& Branch)
{
	using namespace Fork;
	for (const SignalPost& Post : Posts)
	{
		if (!Post.OnMain)
		{
			continue;
		}
		const FVector At = PlaceOf(Site, Post.At);
		const FVector Way = FacingOf(Site, Post);
		UFGRailroadTrackConnectionComponent* Before = OpenJoint(JointAt(World, At, Way, &Branch), Way, Branch);
		if (Before == nullptr || !PlaceSignal(World, Game, Post.Path, FTransform(Way.Rotation(), At), *Before, *Before->GetConnection(), Branch.Bundle.Get(), Branch.Built))
		{
			Branch.Problem = TEXT("fork signal");
			Step(TEXT("fork failed: signal"));
			return false;
		}
	}
	return true;
}
}
