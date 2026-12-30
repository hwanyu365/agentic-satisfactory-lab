#pragma once

#include "FactoryPlan.h"

namespace FactoryArchitect
{
// 창고 앞면 왼쪽 바닥의 월드 위치(m)와 뒤쪽을 향하는 각도(도).
struct SitePose
{
	double X = 0.0;
	double Y = 0.0;
	double Yaw = 0.0;
};

struct SiteSize
{
	double Depth = 0.0;
	double Width = 0.0;
};

// 가운데 위치와 윗면 높이.
struct FloorTile
{
	double X = 0.0;
	double Y = 0.0;
	double Top = 0.0;
	double Yaw = 0.0;
};

struct FloorSnap
{
	SitePose Pose;
	double Top = 0.0;
};

constexpr double SnapRangeMeters = 2.0;
constexpr double SnapHeightMeters = 4.0;
constexpr double PillarMeters = 4.0;
constexpr double PillarInsetMeters = 2.0;

SitePose PoseFromFront(double frontX, double frontY, double yaw, const SiteSize& size);

std::optional<FloorSnap> SnapToFloors(const SitePose& pose, double height, const SiteSize& size, const std::vector<FloorTile>& floors);

// 부지의 칸으로 센 기존 바닥의 자리. 앞면 왼쪽이 0 번 칸의 모서리다.
struct LocalFloor
{
	std::int32_t X = 0;
	std::int32_t Y = 0;
	double Top = 0.0;
};

// 높이가 이보다 덜 다르면 이어진 바닥으로 본다.
constexpr double JoinTolerance = 0.05;

// 가리킨 자리를 덮는 바닥.
std::optional<FloorTile> FloorUnder(const std::vector<FloorTile>& floors, double x, double y, double z);

// 앞면 가운데에서 가장 가까운 바닥의 칸과 방향에 맞춘다.
SitePose AlignToFloor(const SitePose& pose, const SiteSize& size, const FloorTile& floor);

// 토대의 윗면을 가리켰을 때만 그 칸과 높이에 맞춘다.
std::optional<FloorSnap> StandOnFloor(const SitePose& pose, const SiteSize& size, const std::vector<FloorTile>& floors, const Vector& aim);

// 칸의 경계도 덮은 것으로 본다. 높이는 보지 않는다.
bool IsCovered(const std::vector<FloorTile>& floors, double x, double y);

SitePose MoveAhead(const SitePose& pose, double meters);

// 칸이나 방향이 어긋난 바닥은 뺀다.
// 둥근 굽이에 돌려 겹쳐 깐 칸을 뺀다.
std::vector<FloorTile> WithoutTurned(const std::vector<FloorTile>& floors);

std::vector<LocalFloor> LocalFloors(const SitePose& pose, const std::vector<FloorTile>& floors);

SitePose SnapToGrid(const SitePose& pose);

// 바라보는 방향에 가장 가까운 공장의 축을 따라 옮긴다.
SitePose Nudge(const SitePose& pose, double viewYaw, double forward, double right);

// 단위는 m. Fixed 가 없으면 바닥 높이가 땅을 따라간다.
struct FloorHeight
{
	std::optional<double> Fixed;
	double Raised = 0.0;
};

FloorHeight Raise(const FloorHeight& height, double current, double meters);

// 앞면 가운데에 가까운 칸 모서리를 축으로 돌려야 맞춰 둔 칸이 어긋나지 않는다.
SitePose TurnInPlace(const SitePose& pose, std::int32_t quarters, const SiteSize& size);

// 바닥이 가장 낮은 땅에서 떨어져도 되는 높이.
double MaxDropMeters(bool hasFloor, bool hasPillar);

std::int32_t PillarLevels(double gap);

// 토대 한 변을 받치는 기둥의 가운데 자리.
std::vector<double> PillarOffsets(double length);

// 땅을 찾지 못하면 ground 가 없다.
bool NeedsSteps(double floor, std::optional<double> ground);

// 이미 깔린 바닥과 자리와 높이가 같은 1층 바닥. level 은 1층 바닥 윗면의 높이다.
std::vector<std::size_t> CoveredFloors(const Plan& plan, const std::vector<LocalFloor>& floors, double level);

Plan WithoutPlacements(const Plan& plan, const std::vector<std::size_t>& dropped);
}
