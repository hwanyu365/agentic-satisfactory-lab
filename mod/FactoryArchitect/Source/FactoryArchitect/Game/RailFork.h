#pragma once

#include "../Core/RailBranch.h"
#include "FactorySpawner.h"

namespace ArchitectGame
{
struct FRailFork
{
	// 새 노반이 시작하는 변의 가운데와 떠나는 방향.
	FTransform At;
	// 기존 선로마다 갈라지는 점.
	TArray<FVector> Joints;
	// 갈라질 수 없으면 그 이유다.
	FString Problem;
};

// 조준한 선로에서 노반의 칸 경계에 맞는 자리를 찾는다. Radius 안에 선로가 없으면 비어 있다.
TOptional<FRailFork> RailForkAt(UWorld& World, const FVector& Near, double Radius, double Yaw, bool bDouble);

// Join 에서 떠나는 복선이 이을 두 선로를 거꾸로 따라가 처음 만나는 신호까지의 거리(m) 가운데 먼 쪽. Limit 보다 멀거나 분기를 만나면 Limit 이고, 이을 선로가 둘이 아니면 비어 있다.
TOptional<double> SinceSignal(UWorld& World, const FTransform& Join, double Limit);

// Laid 는 기존 노반에 걸친 앞쪽 조각의 수다. 단위는 cm 다.
bool IsBranchBlocked(UWorld& World, const FTransform& Site, const FactoryArchitect::RoadLayout& Layout, const std::vector<FactoryArchitect::RailTrack>& Tracks, const std::vector<FactoryArchitect::LocalFloor>& Floors, std::size_t Laid, double Headroom);

// 지은 가지를 기존 선로에 잇고 조작대를 세운다. 실패하면 이유를 Branch.Problem 에 적는다.
bool JoinFork(UWorld& World, const FRailFork& Plan, FBuildOutcome& Branch);

// 분기를 둘러싸는 신호를 이미 지은 선로에 세울 수 없으면 그 이유다. Posts 는 Site 의 좌표이고 OnMain 인 것만 본다.
FString WhyUnsignalledFork(UWorld& World, const FTransform& Site, const std::vector<FactoryArchitect::SignalPost>& Posts);

// 이미 지은 선로에 설 신호를 세운다. 실패하면 이유를 Branch.Problem 에 적는다.
bool SignalFork(UWorld& World, const FGameParts& Game, const FTransform& Site, const std::vector<FactoryArchitect::SignalPost>& Posts, FBuildOutcome& Branch);
}
