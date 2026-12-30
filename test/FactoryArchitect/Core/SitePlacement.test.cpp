#include "SitePlacement.h"
#include "TestRunner.h"

#include <cmath>

using namespace FactoryArchitect;

namespace
{
constexpr SiteSize Size{40.0, 24.0};

bool Close(double actual, double expected) { return std::abs(actual - expected) < 1e-6; }

bool SamePose(const SitePose& actual, double x, double y, double yaw)
{
	return Close(actual.X, x) && Close(actual.Y, y) && Close(std::remainder(actual.Yaw - yaw, 360.0), 0.0);
}

std::vector<FloorTile> Square(int tiles)
{
	std::vector<FloorTile> floors;
	for (int x = 0; x < tiles; ++x)
	{
		for (int y = 0; y < tiles; ++y)
		{
			floors.push_back({x * 8.0, y * 8.0, 5.0, 0.0});
		}
	}
	return floors;
}
}

TEST_CASE("TC#60 토대의 네 옆면에 붙는다")
{
	const std::vector<FloorTile> one = {{0.0, 0.0, 5.0, 0.0}};
	const auto back = SnapToFloors({5.5, -11.0, 0.0}, 4.0, Size, one);
	CHECK(back && SamePose(back->Pose, 4.0, -12.0, 0.0) && Close(back->Top, 5.0));
	const auto front = SnapToFloors({-45.0, -5.0, 0.0}, 4.0, Size, one);
	CHECK(front && SamePose(front->Pose, -44.0, -4.0, 0.0));
	const auto right = SnapToFloors({-5.0, 2.5, 0.0}, 4.0, Size, one);
	CHECK(right && SamePose(right->Pose, -4.0, 4.0, 0.0));
	const auto left = SnapToFloors({-5.0, -29.0, 0.0}, 4.0, Size, one);
	CHECK(left && SamePose(left->Pose, -4.0, -28.0, 0.0));
}

TEST_CASE("TC#61 기울어진 토대에는 방향도 맞춘다")
{
	const std::vector<FloorTile> one = {{100.0, 200.0, 5.0, 30.0}};
	const double angle = 30.0 * 3.14159265358979323846 / 180.0;
	const auto snapped = SnapToFloors(PoseFromFront(100.0 + 4.5 * std::cos(angle), 200.0 + 4.5 * std::sin(angle), 20.0, Size), 5.0, Size, one);
	CHECK(snapped.has_value());
	CHECK(snapped && Close(std::remainder(snapped->Pose.Yaw - 30.0, 90.0), 0.0));
	if (snapped)
	{
		const double dx = snapped->Pose.X - 100.0;
		const double dy = snapped->Pose.Y - 200.0;
		CHECK(Close(dx * std::cos(angle) + dy * std::sin(angle), 4.0));
		CHECK(Close(std::remainder(-dx * std::sin(angle) + dy * std::cos(angle) - 4.0, 8.0), 0.0));
	}
}

TEST_CASE("TC#62 멀거나 높이가 다르거나 겹치면 붙지 않는다")
{
	const std::vector<FloorTile> one = {{0.0, 0.0, 5.0, 0.0}};
	CHECK(!SnapToFloors({6.5, -12.0, 0.0}, 5.0, Size, one));
	CHECK(!SnapToFloors({5.0, -12.0, 0.0}, 9.5, Size, one));
	CHECK(!SnapToFloors({5.0, 5.0, 0.0}, 5.0, Size, {}));
	CHECK(!SnapToFloors({4.0, 4.0, 0.0}, 5.0, Size, Square(12)));
	const auto edge = SnapToFloors({21.0, -4.0, 0.0}, 5.0, Size, Square(3));
	CHECK(edge && SamePose(edge->Pose, 20.0, -4.0, 0.0));
}

TEST_CASE("TC#63 전체 격자에 맞추면 칸이 8 m 배수로 어긋남 없이 놓인다")
{
	const SitePose first = SnapToGrid({101.0, 203.0, 12.0});
	const SitePose second = SnapToGrid({-977.0, 3141.0, 95.0});
	CHECK(Close(std::remainder(first.X - second.X, 8.0), 0.0));
	CHECK(Close(std::remainder(first.Y - second.Y, 8.0), 0.0));
	CHECK(Close(first.Yaw, 0.0) && Close(second.Yaw, 90.0));
	CHECK(std::abs(first.X - 101.0) <= 4.0 && std::abs(first.Y - 203.0) <= 4.0);
	CHECK(Close(std::remainder(first.X - 4.0, 8.0), 0.0));
}

TEST_CASE("TC#64 방향키는 바라보는 쪽의 축을 따라 옮긴다")
{
	const SitePose pose{10.0, 20.0, 0.0};
	CHECK(SamePose(Nudge(pose, 10.0, 1.0, 0.0), 11.0, 20.0, 0.0));
	CHECK(SamePose(Nudge(pose, 80.0, 1.0, 0.0), 10.0, 21.0, 0.0));
	CHECK(SamePose(Nudge(pose, 10.0, 0.0, 8.0), 10.0, 28.0, 0.0));
	CHECK(SamePose(Nudge(pose, 185.0, 1.0, 0.0), 9.0, 20.0, 0.0));
	const SitePose tilted = Nudge({0.0, 0.0, 30.0}, 35.0, 1.0, 0.0);
	CHECK(Close(tilted.X, std::sqrt(3.0) / 2.0) && Close(tilted.Y, 0.5));
}

TEST_CASE("TC#129 높이는 처음 자리에서 올리고 내린 만큼 달라진다")
{
	const FloorHeight up = Raise({}, 12.4, 1.0);
	CHECK(up.Fixed && Close(*up.Fixed, 13.4) && Close(up.Raised, 1.0));
	const FloorHeight higher = Raise(up, 99.0, 4.0);
	CHECK(higher.Fixed && Close(*higher.Fixed, 17.4) && Close(higher.Raised, 5.0));
	const FloorHeight back = Raise(Raise(higher, 99.0, -4.0), 99.0, -1.0);
	CHECK(back.Fixed && Close(*back.Fixed, 12.4) && Close(back.Raised, 0.0));
	const FloorHeight snapped = Raise({30.0, 0.0}, 12.4, -1.0);
	CHECK(snapped.Fixed && Close(*snapped.Fixed, 29.0) && Close(snapped.Raised, -1.0));
}

TEST_CASE("TC#65 앞면 가운데로 자리를 정한다")
{
	CHECK(SamePose(PoseFromFront(100.0, 50.0, 0.0, Size), 100.0, 38.0, 0.0));
	CHECK(SamePose(PoseFromFront(100.0, 50.0, 90.0, Size), 112.0, 50.0, 90.0));
}

TEST_CASE("TC#66 뺀 부품은 배치와 연결에서 어긋나지 않는다")
{
	Plan plan;
	plan.Placements = {{Part::Wall}, {Part::Smelter}, {Part::Wall}, {Part::Constructor}, {Part::PowerPole}};
	plan.Connections = {{Part::Belt, {1, {}}, {3, {}}}, {Part::Belt, {std::nullopt, {}}, {1, {}}}};
	plan.ExternalPowerPole = 4;
	const Plan rest = WithoutPlacements(plan, {0, 2});
	CHECK(rest.Placements.size() == 3 && rest.Placements[0].Kind == Part::Smelter && rest.Placements[1].Kind == Part::Constructor);
	CHECK(rest.Connections.size() == 2 && rest.Connections[0].From.Placement == 0u && rest.Connections[0].To.Placement == 1u);
	CHECK(!rest.Connections[1].From.Placement && rest.Connections[1].To.Placement == 0u);
	CHECK(rest.ExternalPowerPole == 2);
}

TEST_CASE("TC#68 제자리에서 돌려도 맞춰 둔 칸이 어긋나지 않는다")
{
	for (const double width : {16.0, 24.0, 72.0})
	{
		const SitePose start{4.0, 12.0, 0.0};
		SitePose pose = start;
		for (int turn = 0; turn < 4; ++turn)
		{
			pose = TurnInPlace(pose, 1, {40.0, width});
			CHECK(Close(std::remainder(pose.X - start.X, 8.0), 0.0) && Close(std::remainder(pose.Y - start.Y, 8.0), 0.0));
		}
		CHECK(SamePose(pose, start.X, start.Y, start.Yaw));
	}
	const SitePose tilted = TurnInPlace({0.0, 0.0, 30.0}, 1, Size);
	const double along = tilted.X * std::sqrt(3.0) / 2.0 + tilted.Y * 0.5;
	CHECK(Close(std::remainder(along, 8.0), 0.0) && Close(tilted.Yaw, 120.0));
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}

TEST_CASE("TC#69 받칠 수 있는 만큼만 높이 차를 허용한다")
{
	CHECK(Close(MaxDropMeters(true, true), 20.0));
	CHECK(Close(MaxDropMeters(true, false), 4.0));
	CHECK(Close(MaxDropMeters(false, true), 1.0));
	CHECK(Close(MaxDropMeters(false, false), 1.0));
}

TEST_CASE("TC#70 기둥은 땅에 닿을 때까지 쌓는다")
{
	CHECK(PillarLevels(-1.0) == 0);
	CHECK(PillarLevels(0.0) == 0);
	CHECK(PillarLevels(0.1) == 1);
	CHECK(PillarLevels(4.0) == 1);
	CHECK(PillarLevels(4.1) == 2);
	CHECK(PillarLevels(19.4) == 5);
}

TEST_CASE("TC#132 받침 기둥은 양 끝 사이에 고르게 놓인다")
{
	for (const auto& [length, count] : {std::pair{24.0, 3}, std::pair{32.0, 3}, std::pair{40.0, 4}, std::pair{56.0, 5}, std::pair{88.0, 7}})
	{
		const std::vector<double> spots = PillarOffsets(length);
		CHECK(spots.size() == static_cast<std::size_t>(count));
		if (spots.size() < 2)
		{
			continue;
		}
		CHECK(Close(spots.front(), 2.0) && Close(spots.back(), length - 2.0));
		const double gap = spots[1] - spots[0];
		CHECK(gap > 4.0 && gap <= 16.0);
		for (std::size_t index = 1; index < spots.size(); ++index)
		{
			CHECK(Close(spots[index] - spots[index - 1], gap));
		}
	}
	const std::vector<double> narrow = PillarOffsets(24.0);
	CHECK(narrow.size() == 3 && Close(narrow[1], 12.0));
}

TEST_CASE("TC#71 입구가 걸어 오르기 어렵게 높을 때만 계단이 필요하다")
{
	CHECK(!NeedsSteps(10.0, 9.0));
	CHECK(NeedsSteps(10.0, 8.9));
	CHECK(!NeedsSteps(10.0, 12.0));
	CHECK(NeedsSteps(10.0, std::nullopt));
}

TEST_CASE("TC#554 조준한 토대의 위에 맞춘다")
{
	const std::vector<FloorTile> floors = Square(6);
	const auto on = StandOnFloor(PoseFromFront(1.0, 17.0, 0.0, Size), Size, floors, {1.0, 17.0, 5.0});
	CHECK(on && SamePose(on->Pose, 4.0, 4.0, 0.0) && Close(on->Top, 5.0));
	const auto turned = StandOnFloor(PoseFromFront(17.0, 1.0, 80.0, Size), Size, floors, {17.0, 1.0, 5.0});
	CHECK(turned && Close(turned->Pose.Yaw, 90.0) && LocalFloors(turned->Pose, floors).size() == floors.size());
	CHECK(!StandOnFloor(PoseFromFront(-4.0, 17.0, 0.0, Size), Size, floors, {-4.0, 17.0, 4.5}));
	CHECK(!StandOnFloor(PoseFromFront(1.0, 17.0, 0.0, Size), Size, floors, {1.0, 17.0, 6.0}));
	CHECK(!StandOnFloor(PoseFromFront(-6.0, 17.0, 0.0, Size), Size, floors, {-6.0, 17.0, 5.0}));

	const std::vector<FloorTile> slanted = {{100.0, 200.0, 5.0, 30.0}};
	const auto found = StandOnFloor(PoseFromFront(100.0, 200.0, 20.0, Size), Size, slanted, {100.0, 200.0, 5.0});
	CHECK(found && Close(found->Pose.Yaw, 30.0) && LocalFloors(found->Pose, slanted).size() == 1);

	CHECK(IsCovered(slanted, 100.0, 200.0) && !IsCovered(slanted, 105.0, 200.0) && !IsCovered({}, 0.0, 0.0));
	CHECK(IsCovered(floors, 4.0, 4.0) && IsCovered({floors.front()}, 4.0 + 1e-9, 0.0) && !IsCovered({floors.front()}, 4.2, 0.0));

	const std::vector<FloorTile> stacked = {{0.0, 0.0, 4.0, 0.0}, {0.0, 0.0, 5.0, 0.0}};
	const auto upper = StandOnFloor(PoseFromFront(0.0, 0.0, 0.0, Size), Size, stacked, {0.0, 0.0, 5.0});
	CHECK(upper && Close(upper->Top, 5.0));
}

TEST_CASE("TC#555 이미 깔린 1층 토대만 빠진다")
{
	const auto tile = [](double x, double y, double z, Part kind = Part::Floor) {
		Placement one;
		one.Kind = kind;
		one.Position = {x, y, z};
		return one;
	};
	Plan plan;
	plan.Placements = {tile(4.0, 4.0, 0.0), tile(4.0, 4.0, 0.0, Part::Constructor), tile(12.0, 4.0, 0.0), tile(4.0, 4.0, 12.0), tile(-4.0, 4.0, 0.0, Part::ForecourtFloor)};
	const auto covered = [&](const std::vector<LocalFloor>& floors) { return CoveredFloors(plan, floors, 5.0); };
	CHECK(covered({}).empty());
	CHECK((covered({{0, 0, 5.0}}) == std::vector<std::size_t>{0}));
	CHECK((covered({{0, 0, 5.0}, {1, 0, 5.0}, {-1, 0, 5.0}, {7, 7, 5.0}}) == std::vector<std::size_t>{0, 2, 4}));
	CHECK(covered({{0, 0, 4.0}, {1, 0, 5.2}}).empty());
	CHECK((covered({{0, 0, 17.0}}).empty()));
	CHECK(covered(LocalFloors({0.0, 0.0, 0.0}, {{5.0, 4.0, 5.0, 0.0}})).empty());
}
