#include "RoadJunction.h"
#include "TestRunner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <set>

using namespace FactoryArchitect;

namespace
{
constexpr double Half = TileMeters / 2.0;

struct Spot
{
	double X = 0.0;
	double Y = 0.0;
};

Spot ToWorld(const SitePose& pose, double x, double y)
{
	const double turn = pose.Yaw * std::numbers::pi / 180.0;
	return {pose.X + x * std::cos(turn) - y * std::sin(turn), pose.Y + x * std::sin(turn) + y * std::cos(turn)};
}

Spot ToLocal(const SitePose& pose, double x, double y)
{
	const double turn = -pose.Yaw * std::numbers::pi / 180.0;
	return {(x - pose.X) * std::cos(turn) - (y - pose.Y) * std::sin(turn), (x - pose.X) * std::sin(turn) + (y - pose.Y) * std::cos(turn)};
}

Catalog Everything()
{
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	return catalog;
}

RoadLayout Flat(double forward, double right, std::int32_t width)
{
	RoadLayout layout;
	layout.WidthTiles = width;
	layout.Slices = RoadSlices(forward, right, width);
	layout.Levels.assign(layout.Slices.size() + 1, 0);
	return layout;
}

struct Existing
{
	SitePose Site;
	double Top = 0.0;
	std::int32_t Width = 2;
	std::vector<FloorTile> Floors;
	// 월드 위치.
	std::vector<Vector> Barriers;

	bool Covers(const Spot& at) const
	{
		return std::any_of(Floors.begin(), Floors.end(), [&](const FloorTile& floor) {
			const Spot local = ToLocal({floor.X, floor.Y, floor.Yaw}, at.X, at.Y);
			return std::abs(local.X) < Half - 0.01 && std::abs(local.Y) < Half - 0.01;
		});
	}
};

constexpr std::int32_t OldTiles = 9;

Existing OldRoad(const SitePose& site, double top, std::int32_t width)
{
	Existing road{site, top, width, {}, {}};
	const auto plan = std::get<Plan>(MakeRoad(Flat(OldTiles * TileMeters, 0.0, width), {width, false, false, true, 0}, Everything()));
	for (const Placement& one : plan.Placements)
	{
		const Spot at = ToWorld(site, one.Position.X, one.Position.Y);
		if (one.Kind == Part::Barrier)
		{
			road.Barriers.push_back({at.X, at.Y, top + one.Position.Z});
		}
		else
		{
			road.Floors.push_back({at.X, at.Y, top + one.Position.Z, site.Yaw});
		}
	}
	return road;
}

std::vector<Existing> OldRoads()
{
	std::vector<Existing> roads;
	for (const std::int32_t width : {1, 2, 3})
	{
		roads.push_back(OldRoad({40.0, -24.0, 0.0}, 12.0, width));
		roads.push_back(OldRoad({-313.4, 127.9, 37.0}, 3.7, width));
		roads.push_back(OldRoad({5.5, 9.25, -127.0}, -8.35, width));
	}
	return roads;
}

std::vector<Spot> TilesOf(const RoadLayout& layout, const SitePose& pose)
{
	std::vector<Spot> tiles;
	for (const RoadSlice& slice : layout.Slices)
	{
		for (std::int32_t index = 0; index < layout.WidthTiles; ++index)
		{
			const double across = (index + 0.5 - layout.WidthTiles / 2.0) * TileMeters;
			const bool isAlong = slice.Travel == Direction::Back;
			tiles.push_back(ToWorld(pose, slice.X + (isAlong ? 0.0 : across), slice.Y + (isAlong ? across : 0.0)));
		}
	}
	return tiles;
}

bool IsApart(const RoadLayout& layout, const SitePose& pose, const Existing& road)
{
	const auto tiles = TilesOf(layout, pose);
	return std::none_of(tiles.begin(), tiles.end(), [&](const Spot& tile) { return road.Covers(tile); });
}

// 끝나는 변 바로 너머의 칸.
std::vector<Spot> Beyond(const RoadLayout& layout, const SitePose& pose, bool isEnd)
{
	RoadLayout one{layout.WidthTiles, {isEnd ? layout.Slices.back() : layout.Slices.front()}, {0, 0}};
	const double step = isEnd ? TileMeters : -TileMeters;
	RoadSlice& slice = one.Slices.front();
	(slice.Travel == Direction::Back ? slice.X : slice.Y) += slice.Travel == Direction::Left ? -step : step;
	return TilesOf(one, pose);
}

std::vector<double> SlopeDown(std::size_t count, double from, double each)
{
	std::vector<double> ground;
	for (std::size_t index = 0; index < count; ++index)
	{
		ground.push_back(from - each * static_cast<double>(index));
	}
	return ground;
}
}

TEST_CASE("TC#207 시작점을 기존 도로의 가장자리로 옮긴다")
{
	for (const Existing& road : OldRoads())
	{
		for (const std::int32_t width : {1, 2, 3})
		{
			for (std::int32_t turn = 0; turn < 4; ++turn)
			{
				for (const auto& [along, across] : {std::pair{36.0, 1.0}, std::pair{30.5, road.Width * TileMeters - 1.0}, std::pair{45.0, road.Width * Half}})
				{
					const Spot aim = ToWorld(road.Site, along, across);
					const auto floor = FloorUnder(road.Floors, aim.X, aim.Y, road.Top + 0.3);
					CHECK(floor.has_value());
					if (!floor)
					{
						continue;
					}
					const SiteSize mouth{TileMeters, width * TileMeters};
					SitePose pose = AlignToFloor(PoseFromFront(aim.X, aim.Y, 90.0 * turn, mouth), mouth, *floor);
					CHECK(std::abs(std::remainder(pose.Yaw - 90.0 * turn, 360.0)) <= 45.0 + 1e-9);
					const Spot middle = ToWorld(pose, 0.0, width * Half);
					CHECK(std::hypot(middle.X - aim.X, middle.Y - aim.Y) <= std::numbers::sqrt2 * Half + 1e-6);
					const auto tiles = TilesToEdge(LocalFloors(pose, road.Floors), width, road.Top);
					CHECK(tiles.has_value());
					pose = MoveAhead(pose, tiles.value_or(0) * TileMeters);
					const RoadLayout one = Flat(TileMeters, 0.0, width);
					CHECK(IsApart(one, pose, road));
					const auto behind = Beyond(one, pose, false);
					CHECK(std::any_of(behind.begin(), behind.end(), [&](const Spot& tile) { return road.Covers(tile); }));
				}
			}
		}
		const Spot outside = ToWorld(road.Site, 36.0, -6.0);
		CHECK(!FloorUnder(road.Floors, outside.X, outside.Y, road.Top));
		const Spot inside = ToWorld(road.Site, 36.0, 4.0);
		CHECK(!FloorUnder(road.Floors, inside.X, inside.Y, road.Top + 4.0));
	}
	CHECK(!TilesToEdge(LocalFloors({}, OldRoad({}, 0.0, 1).Floors), 1, 0.0));
}

TEST_CASE("TC#208 끝점이 기존 도로 위면 가까운 가장자리에서 끝난다")
{
	for (const Existing& road : OldRoads())
	{
		for (const std::int32_t width : {1, 2, 3})
		{
			// 기존 도로의 왼쪽 옆에서 다가간다.
			for (const auto& [start, isBent] : {std::pair{Spot{36.0, -52.0}, false}, std::pair{Spot{-60.0, -44.0}, true}, std::pair{Spot{124.0, -44.0}, true}})
			{
				for (const double across : {0.5, 5.0, road.Width * TileMeters - 0.5})
				{
					const Spot from = ToWorld(road.Site, start.X, start.Y);
					const Spot aim = ToWorld(road.Site, 36.0, across);
					const auto floor = FloorUnder(road.Floors, aim.X, aim.Y, road.Top);
					CHECK(floor.has_value());
					if (!floor)
					{
						continue;
					}
					const SiteSize mouth{TileMeters, width * TileMeters};
					const double yaw = road.Site.Yaw + (!isBent ? 90.0 : start.X < 0.0 ? 0.0 : 180.0);
					const SitePose pose = AlignToFloor(PoseFromFront(from.X, from.Y, yaw, mouth), mouth, *floor);
					const Spot toward = ToLocal(pose, aim.X, aim.Y);
					RoadLayout layout = Flat(toward.X, toward.Y - width * Half, width);
					CHECK((layout.Slices.front().Travel != layout.Slices.back().Travel) == isBent);
					const auto floors = LocalFloors(pose, road.Floors);
					CHECK(floors.size() == road.Floors.size());
					CHECK(StopAtFloor(layout, floors, road.Top));
					CHECK(EndsAtFloor(layout, floors, road.Top));
					CHECK(!EndsAtFloor(layout, floors, road.Top + 1.0));
					CHECK(layout.Levels.size() == layout.Slices.size() + 1);
					CHECK(IsApart(layout, pose, road));
					const auto next = Beyond(layout, pose, true);
					CHECK(std::all_of(next.begin(), next.end(), [&](const Spot& tile) { return road.Covers(tile); }));
				}
			}
		}
		// 굽이가 기존 도로 위에 놓인다.
		const SitePose along{road.Site.X, road.Site.Y, road.Site.Yaw};
		RoadLayout corner = Flat(40.0, 20.0, 1);
		corner.Slices.resize(corner.Slices.size() - 2);
		corner.Levels.resize(corner.Slices.size() + 1);
		CHECK(!StopAtFloor(corner, LocalFloors(MoveAhead(along, -16.0), road.Floors), road.Top));
		CHECK(corner.Slices.size() + 2 == Flat(40.0, 20.0, 1).Slices.size() && corner.Levels.size() == corner.Slices.size() + 1);
		SitePose off = road.Site;
		off.X += 0.3;
		CHECK(LocalFloors(off, road.Floors).empty());
		off = road.Site;
		off.Yaw += 1.0;
		CHECK(LocalFloors(off, road.Floors).empty());
	}
}

TEST_CASE("TC#209 정해진 높이에서 끝난다")
{
	const auto slices = RoadSlices(96.0, 0.0, 2);
	const auto check = [&](const std::vector<double>& ground, std::int32_t step, std::int32_t end) {
		const auto levels = RoadLevels(slices, ground, step, false, end);
		bool isGood = levels.back() >= end;
		for (std::size_t index = 0; index < slices.size(); ++index)
		{
			isGood = isGood && std::abs(levels[index + 1] - levels[index]) <= step && levels[index] >= ground[index] && levels[index + 1] >= ground[index];
		}
		CHECK(isGood);
		return levels;
	};
	const std::vector<double> flat(slices.size(), 0.0);
	const auto up = check(flat, 1, 5);
	CHECK(up.back() == 5 && up[slices.size() - 5] == 0 && up.front() == 0);
	CHECK(check(flat, 2, 5).back() == 5);
	CHECK(check(flat, 1, 0) == RoadLevels(slices, flat, 1));
	std::vector<double> hill = flat;
	hill[5] = 3.0;
	CHECK(check(hill, 1, 0).back() == 0);
	hill[5] = 0.0;
	hill[10] = 3.0;
	CHECK(check(hill, 1, 0).back() == 2);
	CHECK(check(hill, 2, 0).back() == 1);
	const auto down = SlopeDown(slices.size(), 0.0, 1.0);
	CHECK(check(down, 1, -6).back() == -6);
	CHECK(check(down, 1, -12).back() == -11);
}

TEST_CASE("TC#210 이어지는 폭의 난간만 고른다")
{
	for (const Existing& road : OldRoads())
	{
		for (const std::int32_t width : {1, 2, 3})
		{
			for (const bool isEnd : {false, true})
			{
				const SiteSize mouth{TileMeters, width * TileMeters};
				const Spot aim = ToWorld(road.Site, 36.0, 2.0);
				const auto floor = FloorUnder(road.Floors, aim.X, aim.Y, road.Top);
				CHECK(floor.has_value());
				if (!floor)
				{
					continue;
				}
				const Spot from = isEnd ? ToWorld(road.Site, 36.0, -40.0) : aim;
				SitePose pose = AlignToFloor(PoseFromFront(from.X, from.Y, road.Site.Yaw + (isEnd ? 90.0 : -90.0), mouth), mouth, *floor);
				if (!isEnd)
				{
					pose = MoveAhead(pose, TilesToEdge(LocalFloors(pose, road.Floors), width, road.Top).value_or(0) * TileMeters);
				}
				RoadLayout layout = Flat(40.0, 0.0, width);
				const auto floors = LocalFloors(pose, road.Floors);
				if (isEnd)
				{
					StopAtFloor(layout, floors, road.Top);
				}
				const auto mouths = MouthsOf(layout, floors, road.Top);
				CHECK(mouths.size() == 1);
				const auto tiles = TilesOf(layout, pose);
				int cleared = 0;
				bool isRight = true;
				for (const Vector& barrier : road.Barriers)
				{
					const Spot local = ToLocal(pose, barrier.X, barrier.Y);
					const Vector at{local.X, local.Y, barrier.Z - road.Top};
					const bool isOpened = std::any_of(mouths.begin(), mouths.end(), [&](const RoadMouth& one) { return InMouth(one, width, at); });
					const bool isTouching = std::any_of(tiles.begin(), tiles.end(), [&](const Spot& tile) { return std::hypot(tile.X - barrier.X, tile.Y - barrier.Y) < std::hypot(Half + 0.5, Half / 2.0); });
					isRight = isRight && isOpened == isTouching;
					cleared += isOpened ? 1 : 0;
				}
				CHECK(cleared == 2 * width);
				CHECK(isRight);
				CHECK(MouthsOf(layout, floors, road.Top + 1.0).empty());
				layout.Levels.assign(layout.Levels.size(), 1);
				CHECK(MouthsOf(layout, floors, road.Top).empty());
				CHECK(MouthsOf(layout, floors, road.Top - 1.0).size() == 1);
				CHECK(!InMouth(mouths.empty() ? RoadMouth{} : mouths.front(), width, {mouths.empty() ? 99.0 : mouths.front().At.X, mouths.empty() ? 0.0 : mouths.front().At.Y, 2.0}));
			}
		}
		// 기존 도로의 끝에서 곧게 잇는다. 끝은 이미 열려 있다.
		const SitePose next = MoveAhead(road.Site, OldTiles * TileMeters);
		const RoadLayout layout = Flat(40.0, 0.0, road.Width);
		const auto mouths = MouthsOf(layout, LocalFloors(next, road.Floors), road.Top);
		CHECK(mouths.size() == 1);
		CHECK(std::none_of(road.Barriers.begin(), road.Barriers.end(), [&](const Vector& barrier) {
			const Spot local = ToLocal(next, barrier.X, barrier.Y);
			return std::any_of(mouths.begin(), mouths.end(), [&](const RoadMouth& one) { return InMouth(one, road.Width, {local.X, local.Y, barrier.Z - road.Top}); });
		}));
	}
	const auto same = [](const std::vector<ItemAmount>& a, const std::vector<ItemAmount>& b) { return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const ItemAmount& one, const ItemAmount& other) { return one.Item == other.Item && one.Amount == other.Amount; }); };
	CHECK(same(WithRefund({{1, 50}, {2, 7}}, {{1, 2}}, 4), {{1, 42}, {2, 7}}));
	CHECK(same(WithRefund({{1, 5}, {2, 7}}, {{1, 2}, {3, 1}}, 4), {{2, 7}}));
	CHECK(same(WithRefund({{1, 5}}, {{1, 2}}, 0), {{1, 5}}));
	CHECK(MouthHalfWidth(1) == 2.0 && MouthHalfWidth(2) == 6.5 && MouthHalfWidth(3) == 10.5);
}

TEST_CASE("TC#213 아래 길에 차나 기차가 지날 높이를 두고 건넌다")
{
	constexpr double Slab = 1.0;
	CHECK(!DeckOver({-3.0, 9.5, false}) && !DeckOver({0.0, 12.1, true}));
	for (const auto& [below, clear] : {std::pair{Obstacle{0.0, 1.2, false}, 5.0}, std::pair{Obstacle{0.0, 0.6, true}, 7.0}, std::pair{Obstacle{-4.0, 8.0, false}, 5.0}})
	{
		const auto deck = DeckOver(below);
		CHECK(deck.has_value());
		CHECK(std::abs(deck.value_or(0.0) - Slab - clear - below.Top) < 1e-6);
		for (const std::int32_t step : {1, 2})
		{
			for (const std::int32_t width : {1, 2, 3})
			{
				const auto slices = RoadSlices(240.0, 0.0, width);
				std::vector<double> ground(slices.size(), 0.0);
				for (const std::size_t over : {std::size_t{14}, std::size_t{15}})
				{
					ground[over] = deck.value_or(0.0);
				}
				const auto levels = RoadLevels(slices, ground, step);
				CHECK(levels[14] - Slab >= below.Top + clear && levels[15] - Slab >= below.Top + clear && levels[16] - Slab >= below.Top + clear);
				CHECK(levels.front() <= std::max(0.0, std::ceil(deck.value_or(0.0)) - 14.0 * step) && levels[15] < deck.value_or(0.0) + 1.0);
			}
		}
	}
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
