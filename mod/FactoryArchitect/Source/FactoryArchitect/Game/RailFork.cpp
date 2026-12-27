#include "RailFork.h"

#include "Buildables/FGBuildableRailroadSwitchControl.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGBuildableSubsystem.h"
#include "FGRailroadTrackConnectionComponent.h"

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

TOptional<FPlace> ClosestRail(UWorld& World, const FVector& Near, double Radius, const TArray<FBuiltPart>& Ignored = {})
{
	TOptional<FPlace> Best;
	for (TActorIterator<AFGBuildableRailroadTrack> Track(&World); Track; ++Track)
	{
		if (Track->GetIsOwnedByPlatform() || Track->IsActorBeingDestroyed() || Ignored.ContainsByPredicate([&](const FBuiltPart& Part) { return Part.Actor.Get() == *Track; }))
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

FJoint JointAt(UWorld& World, const FVector& At, const FVector& Out, const TArray<FBuiltPart>& Ignored = {})
{
	FJoint Found;
	const TOptional<FPlace> Place = ClosestRail(World, At, Same, Ignored);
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
	UClass* Class = LoadClass<AFGBuildableRailroadSwitchControl>(nullptr, TEXT("/Game/FactoryGame/Buildable/Factory/Train/SwitchControl/Build_RailroadSwitchControl.Build_RailroadSwitchControl_C"));
	UClass* Recipe = LoadClass<UFGRecipe>(nullptr, TEXT("/Game/FactoryGame/Recipes/Buildings/Recipe_RailroadSwitchControl.Recipe_RailroadSwitchControl_C"));
	if (Class == nullptr || Recipe == nullptr || Class->GetPropertiesSize() < static_cast<int32>(sizeof(AFGBuildableRailroadSwitchControl)))
	{
		return Fail(TEXT("switch control class"));
	}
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
		Fork::FJoint Joint = Fork::JointAt(World, At, Out, Branch.Built);
		if (Joint.Problem.IsEmpty() && Joint.Behind == nullptr)
		{
			FVector Start;
			FVector Ahead;
			Joint.Track->GetWorldLocationAndDirectionAtDistance(Joint.Offset, Start, Ahead);
			const TArray<AFGBuildableRailroadTrack*> Halves = AFGBuildableRailroadTrack::Split(Joint.Track, Fork::ClearOfPoints(*Joint.Track, Joint.Offset), true);
			Joint.Behind = Halves.Num() != 2 ? nullptr : (Ahead | Out) > 0.0 ? Halves[0]->GetConnection(1) : Halves[1]->GetConnection(0);
		}
		if (!Joint.Problem.IsEmpty() || Joint.Behind == nullptr || !Joint.Behind->IsConnected())
		{
			return Fail(TEXT("split"));
		}
		AFGBuildableRailroadTrack* Straight = Joint.Behind->GetConnection()->GetTrack();
		Joint.Behind->AddConnection(Mine);
		const FTransform Beside(Out.Rotation(), Joint.Behind->GetConnectorLocation());
		AFGBuildableRailroadSwitchControl* Control = Cast<AFGBuildableRailroadSwitchControl>(AFGBuildableSubsystem::Get(&World)->BeginSpawnBuildable(Class, Beside));
		if (Control == nullptr)
		{
			return Fail(TEXT("switch control"));
		}
		Control->SetBuiltWithRecipe(Recipe);
		Control->AddControlledConnection(Joint.Behind);
		Control->FinishSpawning(Beside);
		// 게임은 나중에 왼쪽 선로부터 다시 세면서 번호는 그대로 둔다. 먼저 세지 않으면 왼쪽 가지로 열린다.
		Joint.Behind->SortConnections();
		Control->SetSwitchPosition(Joint.Behind->GetSwitchPositionForTrack(Straight));
		if (Joint.Behind->GetConnections().Num() != 2)
		{
			return Fail(TEXT("branch connection"));
		}
	}
	RenewSignalBlocks(World);
	return true;
}
}
