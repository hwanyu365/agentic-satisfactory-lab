#pragma once

#include "FactoryPlan.h"

namespace FactoryArchitect
{
struct RoadRequest
{
	std::int32_t WidthTiles = 2;
	bool Steep = false;
	bool Asphalt = false;
	bool Barriers = true;
	std::size_t Design = 0;
	// 차선, 거더, 둥근 굽이.
	bool Lanes = false;
};

// 진행 방향으로 한 칸(8 m)씩 자른 조각. 위치는 조각의 가운데다.
struct RoadSlice
{
	double X = 0.0;
	double Y = 0.0;
	Direction Travel = Direction::Back;
	// 굽이는 두 방향의 길이 만나므로 평평해야 한다.
	bool Flat = false;
};

// 시작하는 변의 왼쪽 끝이 원점이고 축은 Plan 과 같다.
struct RoadLayout
{
	std::int32_t WidthTiles = 2;
	std::vector<RoadSlice> Slices;
	// 조각의 앞뒤 경계마다 윗면 높이(m). 시작하는 바닥이 0 이고 조각보다 하나 많다.
	std::vector<std::int32_t> Levels;
	// 굽이를 호로 깐다. RoundCorner 가 정한다.
	bool Round = false;
	// 조각마다 바닥 밑에 거더가 지날 만큼 떠 있는지. 비어 있으면 모두 땅에 붙은 것이다.
	std::vector<bool> Raised;
};

struct RoadPost
{
	double X = 0.0;
	double Y = 0.0;
	// 기둥이 받칠 밑면의 높이.
	double Top = 0.0;
};

// 한 칸을 함께 받치는 기둥들. 기둥이 하나면 길의 가운데에, 둘이면 가운데에서 Reach 만큼 떨어진 양쪽에 선다.
struct RoadSupport
{
	std::vector<RoadPost> Posts;
	Direction Travel = Direction::Back;
	double Reach = 0.0;
	// Travel 에서 오른쪽으로 더 돌린 각도(도).
	double Turn = 0.0;
};

struct SupportFrame
{
	// 한 토막(4 m)의 가운데.
	std::vector<Vector> Pillars;
	std::vector<BeamLine> Beams;
};

// 차가 올라설 수 있게 도로를 땅에 붙이되 풀에 묻히지 않게 둔다.
constexpr double RoadClearance = 0.2;
constexpr std::int32_t MaxRoadWidth = 3;
constexpr std::int32_t MaxRoadSlices = 60;

// 시작점에서 어느 쪽으로 먼저 갈지 90 도 단위로 정한다. 보통은 먼 축이 먼저다.
std::int32_t RoadTurns(double forward, double right, std::int32_t widthTiles, bool otherWay);

// 끝점은 시작하는 변의 가운데에서 잰다.
std::vector<RoadSlice> RoadSlices(double forward, double right, std::int32_t widthTiles);

// 한 번에 지을 수 있는 길이보다 길면 그 길이까지 자르고 true 를 낸다.
bool TrimRoad(RoadLayout& layout);

// ground 는 조각마다 도로 윗면이 넘어야 하는 높이다. 기울기를 지키는 가장 낮은 도로를 낸다.
// fromFloor 면 첫 경계가 0 보다, end 가 있으면 마지막 경계가 그보다 낮지 않다.
std::vector<std::int32_t> RoadLevels(const std::vector<RoadSlice>& slices, const std::vector<double>& ground, std::int32_t maxStep, bool fromFloor = false, std::optional<std::int32_t> end = {});

std::variant<Plan, Locked> MakeRoad(const RoadLayout& layout, const RoadRequest& request, const Catalog& catalog);

std::vector<RoadSupport> RoadSupports(const RoadLayout& layout);

std::vector<RoadPost> RoadPosts(const RoadLayout& layout);

// 받침에 쓸 빔. 해제한 것이 없으면 비운다.
std::optional<Part> SupportBeam(const Catalog& catalog);

// drops 는 기둥마다 밑면에서 땅까지의 높이고, 설 수 없는 자리는 비운다. beam 이 없으면 곧은 기둥만 세운다.
SupportFrame RaiseSupport(const RoadSupport& support, const std::vector<std::optional<double>>& drops, std::optional<Part> beam);
}
