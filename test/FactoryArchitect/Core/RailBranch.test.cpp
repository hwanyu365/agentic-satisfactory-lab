#include "RailBranch.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

using namespace FactoryArchitect;

namespace
{
Catalog Everything()
{
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	return catalog;
}

RoadLayout Branch(double right, std::int32_t width)
{
	RoadLayout layout;
	layout.WidthTiles = width;
	layout.Slices = BranchSlices(right, width);
	layout.Levels.assign(layout.Slices.size() + 1, 0);
	return layout;
}

// 가지의 시작 칸을 지나는 곧은 노반. left 는 가지의 왼쪽 끝보다 왼쪽에 있는 칸 수다.
std::vector<LocalFloor> OldBed(std::int32_t left, std::int32_t width, double top)
{
	std::vector<LocalFloor> floors;
	for (std::int32_t x = -6; x < 12; ++x)
	{
		for (std::int32_t y = -left; y < width - left; ++y)
		{
			floors.push_back({x, y, top});
		}
	}
	return floors;
}

using Tile = std::pair<std::int32_t, std::int32_t>;

Tile TileAt(double x, double y) { return {static_cast<std::int32_t>(std::floor(x / TileMeters)), static_cast<std::int32_t>(std::floor(y / TileMeters))}; }

struct Case
{
	std::int32_t Width;
	std::int32_t OldWidth;
	std::int32_t Left;
};

// 단선에서 단선, 복선의 두 선로에서 단선, 복선에서 복선.
const Case Cases[] = {{2, 2, 0}, {2, 3, 0}, {2, 3, 1}, {3, 3, 0}};
}

TEST_CASE("TC#216 기존 선로를 따라 떠나 바로 옆으로 꺾는다")
{
	for (const std::int32_t width : {2, 3})
	{
		for (const double side : {-1.0, 1.0})
		{
			const double nearest = (width / 2.0 + 0.5) * TileMeters;
			CHECK(BranchSlices(side * (nearest - 0.1), width).empty() && BranchSlices(0.0, width).empty());
			for (const double right : {nearest + 0.1, 40.0, 61.0, 200.0})
			{
				const RoadLayout layout = Branch(side * right, width);
				CHECK(layout.Slices.size() >= static_cast<std::size_t>(width) + 2);
				if (layout.Slices.empty())
				{
					continue;
				}
				const RoadSlice& last = layout.Slices.back();
				CHECK(last.Travel == (side > 0.0 ? Direction::Right : Direction::Left));
				const double end = last.Y - width * TileMeters / 2.0 + side * TileMeters / 2.0;
				CHECK(std::abs(end - side * right) <= TileMeters / 2.0 + 1e-6);
				CHECK(std::all_of(layout.Slices.begin(), layout.Slices.end(), [&](const RoadSlice& slice) { return slice.X < (width + 2) * TileMeters; }));
				std::int32_t line = -1;
				for (const RailTrack& track : RailTracks(layout))
				{
					// 긴 선로의 뒤 토막은 앞 토막의 끝에서 시작한다.
					if (track.Line == std::exchange(line, track.Line))
					{
						continue;
					}
					const RailPoint& first = track.Points.front();
					CHECK(std::abs(first.At.X) < 1e-6);
					CHECK(std::abs(first.Leave.Y) < 1e-6);
					CHECK(first.Leave.X > 0.0);
				}
			}
		}
	}
}

TEST_CASE("TC#217 기존 노반의 칸은 다시 깔지 않고 나머지만 깐다")
{
	const Catalog all = Everything();
	for (const Case& one : Cases)
	{
		for (const double right : {-70.0, 70.0})
		{
			for (const double base : {0.0, 12.5})
			{
				const RoadLayout layout = Branch(right, one.Width);
				const Plan whole = std::get<Plan>(MakeRail(layout, {one.Width == 3}, all));
				std::map<Tile, int> wanted;
				for (const Placement& part : whole.Placements)
				{
					CHECK(part.Kind == Part::Floor);
					++wanted[TileAt(part.Position.X, part.Position.Y)];
				}
				CHECK(!wanted.empty());
				const std::vector<LocalFloor> old = OldBed(one.Left, one.OldWidth, base);
				const Plan rest = WithoutLaid(whole, old, base);
				std::map<Tile, int> covered;
				for (const LocalFloor& floor : old)
				{
					++covered[{floor.X, floor.Y}];
				}
				for (const Placement& part : rest.Placements)
				{
					++covered[TileAt(part.Position.X, part.Position.Y)];
				}
				CHECK(std::all_of(covered.begin(), covered.end(), [](const auto& tile) { return tile.second == 1; }));
				CHECK(std::all_of(wanted.begin(), wanted.end(), [&](const auto& tile) { return covered.count(tile.first) == 1; }));
				CHECK(rest.Placements.size() < whole.Placements.size());
				CHECK(rest.Tracks.size() == whole.Tracks.size());
				const std::vector<LocalFloor> fresh = NewTiles(layout, old, base);
				CHECK(fresh.size() == rest.Placements.size());
				CHECK(std::all_of(fresh.begin(), fresh.end(), [&](const LocalFloor& tile) { return wanted.count({tile.X, tile.Y}) == 1 && std::none_of(old.begin(), old.end(), [&](const LocalFloor& floor) { return floor.X == tile.X && floor.Y == tile.Y; }); }));
				// 높이가 다른 바닥은 그 자리에 깐 것이 아니다.
				const std::vector<LocalFloor> low = OldBed(one.Left, one.OldWidth, base - 1.0);
				CHECK(WithoutLaid(whole, low, base).Placements.size() == whole.Placements.size());
				CHECK(NewTiles(layout, low, base).size() == whole.Placements.size());
				CHECK(LaidSlices(layout, low, base) == 0);
				const std::size_t laid = LaidSlices(layout, old, base);
				CHECK(laid > static_cast<std::size_t>(one.Width) && laid < layout.Slices.size());
				for (std::size_t slice = 0; slice < layout.Slices.size(); ++slice)
				{
					const RoadLayout alone{one.Width, {layout.Slices[slice]}, {0, 0}};
					const std::size_t added = NewTiles(alone, old, base).size();
					CHECK(slice < laid || added == static_cast<std::size_t>(one.Width));
					CHECK(slice + 1 != laid || added < static_cast<std::size_t>(one.Width));
				}
			}
		}
	}
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
