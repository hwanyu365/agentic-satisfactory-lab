#include "RailPlan.h"
#include "RoadPlan.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>

using namespace FactoryArchitect;

namespace
{
using Tile = std::pair<int, int>;

bool Close(double actual, double expected) { return std::abs(actual - expected) < 1e-6; }

Vector Step(Direction direction)
{
	switch (direction)
	{
	case Direction::Back: return {1.0, 0.0, 0.0};
	case Direction::Front: return {-1.0, 0.0, 0.0};
	case Direction::Right: return {0.0, 1.0, 0.0};
	default: return {0.0, -1.0, 0.0};
	}
}

Tile TileAt(double x, double y) { return {static_cast<int>(std::floor(x / TileMeters)), static_cast<int>(std::floor(y / TileMeters))}; }

std::vector<Tile> TilesOf(const RoadSlice& slice, int width)
{
	const Vector ahead = Step(slice.Travel);
	std::vector<Tile> tiles;
	for (int across = 0; across < width; ++across)
	{
		const double offset = (across + 0.5) * TileMeters - width * TileMeters / 2.0;
		tiles.push_back(TileAt(slice.X - ahead.Y * offset, slice.Y + ahead.X * offset));
	}
	return tiles;
}

Catalog Everything()
{
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	for (std::size_t slot = 0; slot < catalog.Cost.size(); ++slot)
	{
		catalog.Cost[slot] = {{static_cast<ItemId>(slot), 1}};
	}
	return catalog;
}

// 자리마다 정해진 울퉁불퉁한 땅.
std::vector<double> Hills(std::size_t count, int seed)
{
	std::vector<double> ground;
	for (std::size_t index = 0; index < count; ++index)
	{
		ground.push_back(index == 0 ? 0.0 : 6.0 * std::sin(0.7 * static_cast<double>(index) + seed) + ((index * 7 + static_cast<std::size_t>(seed)) % 5) * 0.8);
	}
	return ground;
}

void ForEveryRoad(const std::function<void(const RoadLayout&, int maxStep, const std::vector<double>& ground)>& check)
{
	for (int width = 1; width <= MaxRoadWidth; ++width)
	{
		for (const double forward : {8.0, 60.0, 200.0})
		{
			for (const double right : {-90.0, -31.0, 0.0, 5.0, 70.0})
			{
				for (const int maxStep : {1, 2})
				{
					for (int seed = 0; seed < 4; ++seed)
					{
						RoadLayout layout{width, RoadSlices(forward, right, width), {}};
						const std::vector<double> ground = Hills(layout.Slices.size(), seed);
						layout.Levels = RoadLevels(layout.Slices, ground, maxStep);
						CHECK(!layout.Slices.empty() && layout.Levels.size() == layout.Slices.size() + 1);
						if (!layout.Slices.empty() && layout.Levels.size() == layout.Slices.size() + 1)
						{
							check(layout, maxStep, ground);
						}
					}
				}
			}
		}
	}
}

bool IsFlat(Part part) { return part == Part::Floor || part == Part::AsphaltFloor; }

bool IsRamp(Part part) { return part == Part::RoadRamp || part == Part::SteepRoadRamp || part == Part::AsphaltRamp || part == Part::SteepAsphaltRamp; }

double RiseOf(Part part) { return part == Part::RoadRamp || part == Part::AsphaltRamp ? 1.0 : 2.0; }
}

TEST_CASE("TC#158 도로는 시작점에서 끝점까지 끊김과 겹침 없이 이어진다")
{
	for (int width = 1; width <= MaxRoadWidth; ++width)
	{
		for (double forward = 0.0; forward <= 200.0; forward += 13.0)
		{
			for (double right = -200.0; right <= 200.0; right += 11.0)
			{
				const std::vector<RoadSlice> slices = RoadSlices(forward, right, width);
				CHECK(!slices.empty());
				if (slices.empty())
				{
					return;
				}
				std::set<Tile> used;
				for (std::size_t index = 0; index < slices.size(); ++index)
				{
					for (const Tile& tile : TilesOf(slices[index], width))
					{
						CHECK(used.insert(tile).second);
					}
					if (index > 0)
					{
						const Vector ahead = Step(slices[index].Travel);
						std::set<Tile> behind;
						for (const Tile& tile : TilesOf(slices[index], width))
						{
							behind.insert({tile.first - static_cast<int>(ahead.X), tile.second - static_cast<int>(ahead.Y)});
						}
						CHECK(std::all_of(behind.begin(), behind.end(), [&](const Tile& tile) { return used.count(tile) == 1; }));
					}
				}
				for (const Tile& tile : TilesOf(slices.front(), width))
				{
					CHECK(tile.first == 0 && tile.second >= 0 && tile.second < width);
				}
				const double half = width * TileMeters / 2.0;
				const Vector ahead = Step(slices.back().Travel);
				const double endX = slices.back().X + ahead.X * 4.0;
				const double endY = slices.back().Y + ahead.Y * 4.0 - half;
				const bool turns = std::any_of(slices.begin(), slices.end(), [](const RoadSlice& slice) { return slice.Flat; });
				if (forward >= half && (turns ? true : forward >= TileMeters))
				{
					CHECK(std::abs(endX - forward) <= 4.0 + 1e-6);
					CHECK(std::abs(endY - right) <= (turns ? 4.0 : half + 4.0) + 1e-6);
				}
				CHECK(std::count_if(slices.begin(), slices.end(), [](const RoadSlice& slice) { return slice.Flat; }) == (turns ? width : 0));
			}
		}
	}
}

TEST_CASE("TC#158 먼 축으로 먼저 가고 바꾸면 다른 축으로 먼저 간다")
{
	CHECK(RoadTurns(100.0, 30.0, 2, false) == 0);
	CHECK(RoadTurns(-100.0, 30.0, 2, false) == 2);
	CHECK(RoadTurns(30.0, 100.0, 2, false) == 1);
	CHECK(RoadTurns(30.0, -100.0, 2, false) == 3);
	CHECK(RoadTurns(100.0, 30.0, 2, true) == 1);
	CHECK(RoadTurns(-30.0, 100.0, 2, true) == 2);
	// 옆으로 거의 벗어나지 않은 끝점은 곧은 길 하나뿐이다.
	CHECK(RoadTurns(100.0, 5.0, 2, true) == 0);
}

TEST_CASE("TC#158 한 번에 480 m 까지 짓고 더 길면 거기까지 자른다")
{
	for (const double right : {0.0, 100.0})
	{
		const auto layoutTo = [&](double forward) {
			RoadLayout layout;
			layout.Slices = RoadSlices(forward, right, layout.WidthTiles);
			layout.Levels.assign(layout.Slices.size() + 1, 0);
			return layout;
		};
		double forward = 480.0;
		while (layoutTo(forward).Slices.size() * 8.0 > 480.0)
		{
			forward -= 8.0;
		}
		RoadLayout longest = layoutTo(forward);
		CHECK(longest.Slices.size() == 60);
		CHECK(!TrimRoad(longest));
		CHECK(longest.Slices.size() == 60);

		RoadLayout over = layoutTo(forward + 8.0);
		CHECK(over.Slices.size() == 61);
		CHECK(TrimRoad(over));
		CHECK(over.Slices.size() == 60);
		CHECK(over.Levels.size() == 61);
	}
}

TEST_CASE("TC#159 도로는 땅을 뚫지 않고 기울기를 지키는 가장 낮은 높이로 간다")
{
	ForEveryRoad([](const RoadLayout& layout, int maxStep, const std::vector<double>& ground) {
		const auto valid = [&](const std::vector<std::int32_t>& levels) {
			for (std::size_t slice = 0; slice < layout.Slices.size(); ++slice)
			{
				const int rise = std::abs(levels[slice + 1] - levels[slice]);
				if (rise > (layout.Slices[slice].Flat ? 0 : maxStep) || std::min(levels[slice], levels[slice + 1]) < ground[slice] - 1e-6)
				{
					return false;
				}
			}
			return true;
		};
		CHECK(valid(layout.Levels));
		// 어느 경계도 혼자서는, 굽이는 통째로도 더 낮출 수 없다.
		for (std::size_t first = 0; first < layout.Levels.size(); ++first)
		{
			std::vector<std::int32_t> lower = layout.Levels;
			std::size_t last = first;
			while (last < layout.Slices.size() && layout.Slices[last].Flat)
			{
				++last;
			}
			for (std::size_t index = first; index <= last; ++index)
			{
				--lower[index];
			}
			CHECK(!valid(lower));
		}
	});
	const std::vector<RoadSlice> five = RoadSlices(40.0, 0.0, 1);
	CHECK(RoadLevels(five, {0.0, 0.0, 3.0, 0.0, 0.0}, 1) == std::vector<std::int32_t>({1, 2, 3, 3, 2, 1}));
	CHECK(RoadLevels(five, {0.0, 0.0, 3.0, 0.0, 0.0}, 2) == std::vector<std::int32_t>({0, 1, 3, 3, 1, 0}));
	CHECK(RoadLevels(five, {0.0, -9.0, -9.0, -9.0, 0.0}, 1) == std::vector<std::int32_t>({0, 0, -1, -1, 0, 0}));
}

TEST_CASE("TC#159 이어 붙인 바닥보다 땅이 낮으면 바닥 높이에서 내려간다")
{
	const std::vector<RoadSlice> five = RoadSlices(40.0, 0.0, 1);
	CHECK(RoadLevels(five, {-4.0, -4.0, -4.0, -4.0, -4.0}, 1, true) == std::vector<std::int32_t>({0, -1, -2, -3, -4, -4}));
	CHECK(RoadLevels(five, {-4.0, -4.0, -4.0, -4.0, -4.0}, 2, true) == std::vector<std::int32_t>({0, -2, -4, -4, -4, -4}));
	// 땅이 바닥보다 높으면 그 높이를 그대로 알려 지을 수 없게 한다.
	CHECK(RoadLevels(five, {2.0, 0.0, 0.0, 0.0, 0.0}, 1, true).front() == 2);
}

TEST_CASE("TC#160 토대와 경사로의 윗면이 경계마다 같은 높이로 만난다")
{
	const Catalog catalog = Everything();
	ForEveryRoad([&](const RoadLayout& layout, int maxStep, const std::vector<double>&) {
		for (const bool asphalt : {false, true})
		{
			const auto result = MakeRoad(layout, {layout.WidthTiles, maxStep == 2, asphalt, false}, catalog);
			CHECK(std::holds_alternative<Plan>(result));
			const Plan& plan = std::get<Plan>(result);
			CHECK(plan.Placements.size() == layout.Slices.size() * static_cast<std::size_t>(layout.WidthTiles));
			std::map<Tile, const Placement*> at;
			for (const Placement& item : plan.Placements)
			{
				CHECK(at.insert({TileAt(item.Position.X, item.Position.Y), &item}).second);
				CHECK(asphalt == (item.Kind == Part::AsphaltFloor || item.Kind == Part::AsphaltRamp || item.Kind == Part::SteepAsphaltRamp));
			}
			for (std::size_t index = 0; index < layout.Slices.size(); ++index)
			{
				const RoadSlice& slice = layout.Slices[index];
				const int from = layout.Levels[index];
				const int to = layout.Levels[index + 1];
				for (const Tile& tile : TilesOf(slice, layout.WidthTiles))
				{
					CHECK(at.count(tile) == 1);
					if (at.count(tile) == 0)
					{
						return;
					}
					const Placement& item = *at[tile];
					if (from == to)
					{
						CHECK(IsFlat(item.Kind) && Close(item.Position.Z, from));
						continue;
					}
					CHECK(IsRamp(item.Kind) && Close(RiseOf(item.Kind), std::abs(to - from)) && Close(item.Position.Z, (from + to) / 2.0));
					const Vector high = Step(item.Facing);
					const Vector ahead = Step(slice.Travel);
					CHECK(Close(high.X * ahead.X + high.Y * ahead.Y, to > from ? 1.0 : -1.0));
				}
			}
		}
	});
}

TEST_CASE("TC#160 재료는 놓은 부품만큼 세고 해제하지 않은 부품은 알린다")
{
	RoadLayout layout{2, RoadSlices(32.0, 0.0, 2), {0, 0, 1, 1, 1}};
	Catalog catalog = Everything();
	const auto result = MakeRoad(layout, {2, false, false, false}, catalog);
	CHECK(std::holds_alternative<Plan>(result));
	const std::vector<ItemAmount> cost = TotalCost(std::get<Plan>(result), catalog, 3);
	const auto amount = [&](Part part) {
		const auto found = std::find_if(cost.begin(), cost.end(), [&](const ItemAmount& one) { return one.Item == SlotOf(0, part); });
		return found == cost.end() ? 0 : found->Amount;
	};
	CHECK(amount(Part::Floor) == 6);
	CHECK(amount(Part::RoadRamp) == 2);
	CHECK(amount(Part::Pillar) == 3);
	catalog.Unlocked[SlotOf(0, Part::AsphaltRamp)] = false;
	const auto locked = MakeRoad(layout, {2, false, true, false}, catalog);
	CHECK(std::holds_alternative<Locked>(locked) && std::get<Part>(std::get<Locked>(locked).Missing) == Part::AsphaltRamp);
	CHECK(std::holds_alternative<Plan>(MakeRoad(layout, {2, false, false, false}, catalog)));
}

TEST_CASE("TC#161 난간은 길의 바깥 가장자리에만 서고 양 끝은 열려 있다")
{
	Catalog catalog = Everything();
	ForEveryRoad([&](const RoadLayout& layout, int maxStep, const std::vector<double>&) {
		const auto result = MakeRoad(layout, {layout.WidthTiles, maxStep == 2, false, true}, catalog);
		const Plan& plan = std::get<Plan>(result);
		std::set<Tile> road;
		for (const RoadSlice& slice : layout.Slices)
		{
			for (const Tile& tile : TilesOf(slice, layout.WidthTiles))
			{
				road.insert(tile);
			}
		}
		std::set<std::pair<Tile, int>> expected;
		for (const Tile& tile : road)
		{
			for (const Direction side : {Direction::Front, Direction::Back, Direction::Left, Direction::Right})
			{
				const Vector out = Step(side);
				if (road.count({tile.first + static_cast<int>(out.X), tile.second + static_cast<int>(out.Y)}) == 0)
				{
					expected.insert({tile, static_cast<int>(side)});
				}
			}
		}
		for (const Tile& tile : TilesOf(layout.Slices.front(), layout.WidthTiles))
		{
			expected.erase({tile, static_cast<int>(Direction::Front)});
		}
		for (const Tile& tile : TilesOf(layout.Slices.back(), layout.WidthTiles))
		{
			expected.erase({tile, static_cast<int>(layout.Slices.back().Travel)});
		}
		std::map<std::pair<Tile, int>, int> found;
		for (const Placement& item : plan.Placements)
		{
			if (item.Kind == Part::Barrier)
			{
				const Tile tile = TileAt(item.Position.X, item.Position.Y);
				++found[{tile, static_cast<int>(item.Facing)}];
				const Vector out = Step(item.Facing);
				const double fromCenter = (item.Position.X - (tile.first + 0.5) * TileMeters) * out.X + (item.Position.Y - (tile.second + 0.5) * TileMeters) * out.Y;
				CHECK(fromCenter > 3.0 && fromCenter < 4.0);
			}
		}
		CHECK(found.size() == expected.size());
		for (const auto& [edge, count] : found)
		{
			CHECK(count == 2 && expected.count(edge) == 1);
		}
	});
	catalog.Unlocked[SlotOf(0, Part::Barrier)] = false;
	RoadLayout layout{1, RoadSlices(24.0, 0.0, 1), {0, 0, 0, 0}};
	const auto locked = MakeRoad(layout, {1, false, false, true}, catalog);
	CHECK(std::holds_alternative<Plan>(locked) && std::get<Plan>(locked).Placements.size() == 3);
}

namespace
{
double PillarFoot(const std::vector<Vector>& pillars, const RoadPost& post)
{
	double lowest = 1e9;
	for (const Vector& at : pillars)
	{
		lowest = std::abs(at.X - post.X) < 0.01 && std::abs(at.Y - post.Y) < 0.01 ? std::min(lowest, at.Z - 2.0) : lowest;
	}
	return lowest;
}
}

TEST_CASE("TC#437 높은 자리의 받침은 폭에 따라 Y 자나 문 모양이다")
{
	const auto check = [](const RoadLayout& layout) {
		for (const RoadSupport& support : RoadSupports(layout))
		{
			const double half = layout.WidthTiles * TileMeters / 2.0;
			const bool isWide = layout.WidthTiles > 1;
			CHECK(support.Posts.size() == (isWide ? 2u : 1u));
			for (const double drop : {8.0, 9.3, 14.0, 20.0})
			{
				const std::vector<std::optional<double>> drops(support.Posts.size(), drop);
				const SupportFrame frame = RaiseSupport(support, drops, Part::ConcreteBeam);
				const double top = support.Posts.front().Top;
				CHECK(!frame.Beams.empty() && !frame.Pillars.empty());
				for (const RoadPost& post : support.Posts)
				{
					const double foot = PillarFoot(frame.Pillars, post);
					CHECK(foot <= top - drop + 1e-6 && foot > top - drop - 4.0);
				}
				const double middleX = isWide ? (support.Posts[0].X + support.Posts[1].X) / 2.0 : support.Posts[0].X;
				const double middleY = isWide ? (support.Posts[0].Y + support.Posts[1].Y) / 2.0 : support.Posts[0].Y;
				double highest = -1e9;
				double left = 0.0;
				double right = 0.0;
				for (const Vector& at : frame.Pillars)
				{
					CHECK(at.Z + 2.0 <= top + 1e-6);
					highest = std::max(highest, at.Z + 2.0);
				}
				CHECK(Close(highest, isWide ? top : top - 4.0));
				bool isInside = true;
				bool touches = false;
				for (const BeamLine& beam : frame.Beams)
				{
					for (const Vector& at : {beam.From, beam.To})
					{
						const bool isAlongX = support.Travel == Direction::Back || support.Travel == Direction::Front;
						const double along = isAlongX ? at.X - middleX : at.Y - middleY;
						const double across = isAlongX ? at.Y - middleY : at.X - middleX;
						left = std::min(left, across);
						right = std::max(right, across);
						isInside = isInside && std::abs(along) <= 2.0 && std::abs(across) <= half - 0.4 && at.Z <= top - 0.5 + 1e-6 && at.Z >= top - 5.0;
						touches = touches || std::any_of(frame.Pillars.begin(), frame.Pillars.end(), [&](const Vector& pillar) { return std::abs(pillar.X - at.X) <= 2.0 && std::abs(pillar.Y - at.Y) <= 2.0 && std::abs(pillar.Z - at.Z) <= 2.0; });
					}
				}
				CHECK(isInside && touches);
				CHECK(Close(left, -right) && right > (isWide ? support.Reach - 2.0 : 3.0) - 1e-6);
			}
		}
	};
	ForEveryRoad([&](const RoadLayout& layout, int, const std::vector<double>&) { check(layout); });
	check(LoopLayout());
}

TEST_CASE("TC#438 빔이 없거나 낮거나 한쪽이 서지 못하면 곧은 기둥만 선다")
{
	for (const std::int32_t width : {1, 3})
	{
		const RoadLayout layout{width, RoadSlices(24.0, 0.0, width), {0, 0, 0, 0}};
		const RoadSupport support = RoadSupports(layout).front();
		const std::size_t posts = support.Posts.size();
		const auto raise = [&](std::vector<std::optional<double>> drops, std::optional<Part> beam) {
			drops.resize(posts, drops.front());
			return RaiseSupport(support, drops, beam);
		};
		const SupportFrame locked = raise({12.0}, {});
		CHECK(locked.Beams.empty() && locked.Pillars.size() == 3 * posts);
		const SupportFrame low = raise({4.5}, Part::ConcreteBeam);
		CHECK(low.Beams.empty() && low.Pillars.size() == 2 * posts);
		const SupportFrame none = raise({-0.5}, Part::ConcreteBeam);
		CHECK(none.Beams.empty() && none.Pillars.empty());
		const SupportFrame steel = raise({12.0}, Part::Beam);
		CHECK(!steel.Beams.empty() && std::all_of(steel.Beams.begin(), steel.Beams.end(), [](const BeamLine& beam) { return beam.Kind == Part::Beam; }));
		if (posts == 2)
		{
			const SupportFrame lame = RaiseSupport(support, {std::optional<double>(), 12.0}, Part::ConcreteBeam);
			CHECK(lame.Beams.empty() && lame.Pillars.size() == 3);
			CHECK(std::all_of(lame.Pillars.begin(), lame.Pillars.end(), [&](const Vector& at) { return Close(at.Y, support.Posts[1].Y); }));
		}
	}
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	CHECK(SupportBeam(catalog) == Part::ConcreteBeam);
	catalog.Unlocked[SlotOf(0, Part::ConcreteBeam)] = false;
	CHECK(SupportBeam(catalog) == Part::Beam);
	catalog.Unlocked[SlotOf(0, Part::Beam)] = false;
	CHECK(!SupportBeam(catalog));
}

TEST_CASE("TC#441 비탈의 난간은 길과 나란하고 이웃한 난간과 층이 지지 않는다")
{
	ForEveryRoad([](const RoadLayout& layout, int, const std::vector<double>&) {
		const auto made = MakeRoad(layout, {layout.WidthTiles, true, false, true}, Everything());
		CHECK(std::holds_alternative<Plan>(made));
		std::map<std::pair<long, long>, double> ends;
		for (const Placement& item : std::get<Plan>(made).Placements)
		{
			if (item.Kind != Part::Barrier)
			{
				continue;
			}
			const bool isAlongY = item.Facing == Direction::Back || item.Facing == Direction::Front;
			const double right = item.Facing == Direction::Back || item.Facing == Direction::Left ? 1.0 : -1.0;
			for (const double end : {-2.0, 2.0})
			{
				const double x = item.Position.X + (isAlongY ? 0.0 : end * right);
				const double y = item.Position.Y + (isAlongY ? end * right : 0.0);
				const double z = item.Position.Z + item.Rise * end / 4.0;
				double nearest = 1e9;
				for (std::size_t index = 0; index < layout.Slices.size(); ++index)
				{
					const RoadSlice& slice = layout.Slices[index];
					const bool isAhead = slice.Travel == Direction::Back;
					const double along = isAhead ? x - slice.X : slice.Travel == Direction::Right ? y - slice.Y : slice.Y - y;
					const double across = isAhead ? y - slice.Y : x - slice.X;
					if (std::abs(along) <= 4.0 + 1e-6 && std::abs(across) <= layout.WidthTiles * 4.0 + 1e-6)
					{
						nearest = std::min(nearest, std::abs(std::lerp(static_cast<double>(layout.Levels[index]), static_cast<double>(layout.Levels[index + 1]), along / 8.0 + 0.5) - z));
					}
				}
				CHECK(nearest < 1e-6);
				const auto [found, isNew] = ends.try_emplace({std::lround(x * 10.0), std::lround(y * 10.0)}, z);
				CHECK(isNew || Close(found->second, z));
			}
		}
		CHECK(!ends.empty());
	});
}

TEST_CASE("TC#162 기둥은 도로 밑면에 닿고 두 칸을 넘게 비우지 않는다")
{
	ForEveryRoad([](const RoadLayout& layout, int, const std::vector<double>&) {
		const std::vector<RoadPost> posts = RoadPosts(layout);
		std::size_t lastSupported = 0;
		bool any = false;
		for (std::size_t index = 0; index < layout.Slices.size(); ++index)
		{
			const RoadSlice& slice = layout.Slices[index];
			const std::vector<Tile> tiles = TilesOf(slice, layout.WidthTiles);
			const int low = std::min(layout.Levels[index], layout.Levels[index + 1]);
			const double under = layout.Levels[index] == layout.Levels[index + 1] ? low - 1.0 : low;
			int here = 0;
			for (const RoadPost& post : posts)
			{
				if (std::find(tiles.begin(), tiles.end(), TileAt(post.X, post.Y)) != tiles.end())
				{
					++here;
					CHECK(Close(post.Top, under));
					const Tile tile = TileAt(post.X, post.Y);
					CHECK(post.X - tile.first * TileMeters >= 2.0 && post.X - tile.first * TileMeters <= 6.0);
					CHECK(post.Y - tile.second * TileMeters >= 2.0 && post.Y - tile.second * TileMeters <= 6.0);
				}
			}
			if (here > 0)
			{
				CHECK(here == (layout.WidthTiles == 1 ? 1 : 2));
				CHECK(!any || index - lastSupported <= 2);
				lastSupported = index;
				any = true;
			}
		}
		CHECK(any && layout.Slices.size() - 1 - lastSupported <= 1);
	});
}


int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
