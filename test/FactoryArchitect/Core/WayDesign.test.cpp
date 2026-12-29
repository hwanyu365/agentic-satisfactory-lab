#include "WayDesign.h"
#include "RailPlan.h"
#include "TestRunner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <numeric>
#include <set>
#include <string>

using namespace FactoryArchitect;

namespace
{
constexpr std::size_t Lamps = 1;
constexpr std::size_t Glass = 2;

struct Way
{
	RoadLayout Layout;
	bool Rail = false;
};

std::vector<double> Hills(std::size_t count)
{
	std::vector<double> ground;
	for (std::size_t index = 0; index < count; ++index)
	{
		ground.push_back(index == 0 ? 0.0 : 5.0 * std::sin(0.4 * static_cast<double>(index)));
	}
	return ground;
}

Way RoadOf(double forward, double right, std::int32_t width, bool hilly)
{
	Way way;
	way.Layout.WidthTiles = width;
	way.Layout.Slices = RoadSlices(forward, right, width);
	way.Layout.Levels = RoadLevels(way.Layout.Slices, hilly ? Hills(way.Layout.Slices.size()) : std::vector<double>(way.Layout.Slices.size()), 2);
	return way;
}

Way RailOf(double forward, double right, bool isDouble, bool hilly)
{
	Way way;
	way.Rail = true;
	way.Layout.WidthTiles = isDouble ? 3 : 2;
	way.Layout.Slices = RailSlices(forward, right, way.Layout.WidthTiles);
	way.Layout.Levels = RoadLevels(way.Layout.Slices, hilly ? Hills(way.Layout.Slices.size()) : std::vector<double>(way.Layout.Slices.size()), 1);
	return way;
}

std::vector<Way> Ways()
{
	std::vector<Way> ways;
	for (const bool hilly : {false, true})
	{
		for (const auto& [forward, right] : {std::pair{40.0, 0.0}, std::pair{96.0, 0.0}, std::pair{480.0, 0.0}, std::pair{120.0, 100.0}, std::pair{76.0, -200.0}})
		{
			for (const std::int32_t width : {1, 2, 3})
			{
				ways.push_back(RoadOf(forward, right, width, hilly));
			}
			for (const bool isDouble : {false, true})
			{
				ways.push_back(RailOf(forward, right, isDouble, hilly));
			}
		}
	}
	return ways;
}

struct Local
{
	double Along = 0.0;
	double Across = 0.0;
};

Local InSlice(const RoadSlice& slice, const Vector& at)
{
	const double x = at.X - slice.X;
	const double y = at.Y - slice.Y;
	switch (slice.Travel)
	{
	case Direction::Back: return {x, y};
	case Direction::Right: return {y, -x};
	default: return {-y, x};
	}
}

std::optional<double> FloorUnder(const RoadLayout& layout, const Vector& at)
{
	for (std::size_t index = 0; index < layout.Slices.size(); ++index)
	{
		const Local local = InSlice(layout.Slices[index], at);
		if (std::abs(local.Along) <= TileMeters / 2.0 + 1e-6 && std::abs(local.Across) <= layout.WidthTiles * TileMeters / 2.0 + 1e-6)
		{
			return std::lerp(static_cast<double>(layout.Levels[index]), static_cast<double>(layout.Levels[index + 1]), local.Along / TileMeters + 0.5);
		}
	}
	return {};
}

// 부품을 점으로 바꿔 자리를 본다. 지붕은 바닥을 덮는 것이 맞는지 따로 본다.
std::vector<Vector> PointsOf(const WayFrame& frame)
{
	std::vector<Vector> points;
	for (const BeamLine& beam : frame.Beams)
	{
		constexpr int Steps = 64;
		for (int step = 0; step <= Steps; ++step)
		{
			const double t = static_cast<double>(step) / Steps;
			points.push_back({std::lerp(beam.From.X, beam.To.X, t), std::lerp(beam.From.Y, beam.To.Y, t), std::lerp(beam.From.Z, beam.To.Z, t)});
		}
	}
	for (const Placement& placement : frame.Placements)
	{
		if (placement.Kind == Part::StreetLight)
		{
			constexpr double LampMeters = 10.9;
			points.push_back(placement.Position);
			points.push_back({placement.Position.X, placement.Position.Y, placement.Position.Z + LampMeters});
		}
	}
	return points;
}

Catalog Everything()
{
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	for (std::size_t slot = 0; slot < catalog.Cost.size(); ++slot)
	{
		catalog.Cost[slot] = {{static_cast<ItemId>(slot), 1}};
	}
	catalog.BeamMetersPerCost = 4.0;
	catalog.PowerLineMetersPerCost = 25.0;
	catalog.RailMetersPerCost = 12.0;
	return catalog;
}

Plan RoadWith(const Way& way, std::size_t design, const Catalog& catalog)
{
	RoadRequest request;
	request.WidthTiles = way.Layout.WidthTiles;
	request.Design = design;
	return std::get<Plan>(MakeRoad(way.Layout, request, catalog));
}

std::int32_t AmountOf(const std::vector<ItemAmount>& items, std::size_t slot)
{
	const auto found = std::find_if(items.begin(), items.end(), [&](const ItemAmount& item) { return item.Item == slot; });
	return found == items.end() ? 0 : found->Amount;
}

Vector Ahead(const Placement& placement, double meters)
{
	Vector at = placement.Position;
	(placement.Facing == Direction::Back || placement.Facing == Direction::Front ? at.X : at.Y) += placement.Facing == Direction::Back || placement.Facing == Direction::Right ? meters : -meters;
	return at;
}

struct Square
{
	double X = 0.0;
	double Y = 0.0;
	double Half = 0.0;
	double Level = 0.0;
	// 안쪽 모서리가 있는 쪽.
	double InnerX = 0.0;
	double InnerY = 0.0;

	bool Holds(const Vector& at) const { return std::abs(at.X - X) < Half && std::abs(at.Y - Y) < Half; }
};

std::optional<Square> TurnOf(const RoadLayout& layout)
{
	const auto& slices = layout.Slices;
	const auto after = std::find_if(slices.begin(), slices.end(), [&](const RoadSlice& slice) { return slice.Travel != slices.front().Travel; });
	if (after == slices.end())
	{
		return {};
	}
	const double half = layout.WidthTiles * TileMeters / 2.0;
	const double way = after->Travel == Direction::Right ? 1.0 : -1.0;
	return Square{after->X, slices.front().Y, half, static_cast<double>(layout.Levels[static_cast<std::size_t>(after - slices.begin())]), after->X - half, slices.front().Y + way * half};
}

double DistanceToTracks(const std::vector<RailTrack>& tracks, const Vector& at)
{
	double nearest = 1e9;
	for (const RailTrack& track : tracks)
	{
		for (std::size_t index = 0; index + 1 < track.Points.size(); ++index)
		{
			const RailPoint& a = track.Points[index];
			const RailPoint& b = track.Points[index + 1];
			constexpr int Steps = 24;
			for (int step = 0; step <= Steps; ++step)
			{
				const double t = static_cast<double>(step) / Steps;
				const auto mix = [&](double Vector::*axis) {
					const double t2 = t * t;
					const double t3 = t2 * t;
					return (2.0 * t3 - 3.0 * t2 + 1.0) * a.At.*axis + (t3 - 2.0 * t2 + t) * a.Leave.*axis + (3.0 * t2 - 2.0 * t3) * b.At.*axis + (t3 - t2) * b.Arrive.*axis;
				};
				nearest = std::min(nearest, std::hypot(mix(&Vector::X) - at.X, mix(&Vector::Y) - at.Y));
			}
		}
	}
	return nearest;
}

bool IsGlass(const Placement& placement) { return placement.Kind == Part::FlatRoof || placement.Kind == Part::GentleRoof || placement.Kind == Part::SlopedRoof; }
}

TEST_CASE("TC#196 구조물이 길 안에 서고 바닥에 닿는다")
{
	for (const Way& way : Ways())
	{
		const RoadSlice& first = way.Layout.Slices.front();
		const RoadSlice& last = way.Layout.Slices.back();
		for (std::size_t design = 1; design < WayDesigns().size(); ++design)
		{
			const WayFrame frame = FrameOf(way.Layout, design);
			const std::vector<Vector> points = PointsOf(frame);
			CHECK(!points.empty());
			bool isInside = true;
			double lowest = 1e9;
			for (const Vector& at : points)
			{
				const auto floor = FloorUnder(way.Layout, at);
				isInside = isInside && floor && at.Z >= *floor - 1e-6;
				isInside = isInside && at.Z <= floor.value_or(0.0) + WayDesigns()[design].Height + 1e-6;
				lowest = floor ? std::min(lowest, at.Z - *floor) : lowest;
				const Local start = InSlice(first, at);
				const Local end = InSlice(last, at);
				const double half = way.Layout.WidthTiles * TileMeters / 2.0;
				if (std::abs(start.Across) <= half && std::abs(start.Along) <= TileMeters / 2.0)
				{
					isInside = isInside && start.Along >= -TileMeters / 2.0 + 0.6 - 1e-6;
				}
				if (std::abs(end.Across) <= half && std::abs(end.Along) <= TileMeters / 2.0)
				{
					isInside = isInside && end.Along <= TileMeters / 2.0 - 0.6 + 1e-6;
				}
			}
			CHECK(isInside);
			CHECK(std::abs(lowest) < 1e-6);
			CHECK(std::all_of(frame.Beams.begin(), frame.Beams.end(), [](const BeamLine& beam) {
				const double length = std::hypot(beam.To.X - beam.From.X, beam.To.Y - beam.From.Y, beam.To.Z - beam.From.Z);
				return length > 0.5 && length <= 40.0;
			}));
		}
	}
}

TEST_CASE("TC#197 차와 기차가 지나는 자리는 비어 있다")
{
	constexpr double HalfBeam = 0.5;
	constexpr double Spare = 0.1;
	for (const Way& way : Ways())
	{
		std::vector<double> centers{0.0};
		double side = 3.0;
		double tall = 7.0;
		if (way.Rail)
		{
			centers = way.Layout.WidthTiles == 3 ? std::vector{-4.0, 4.0} : std::vector{0.0};
		}
		else
		{
			side = way.Layout.WidthTiles == 1 ? 2.0 : way.Layout.WidthTiles * TileMeters / 2.0 - 1.5;
			tall = 5.0;
		}
		for (std::size_t design = 1; design < WayDesigns().size(); ++design)
		{
			bool isClear = true;
			for (const Vector& at : PointsOf(FrameOf(way.Layout, design)))
			{
				const auto floor = FloorUnder(way.Layout, at);
				if (!floor || at.Z - HalfBeam >= *floor + tall)
				{
					continue;
				}
				for (const RoadSlice& slice : way.Layout.Slices)
				{
					const Local local = InSlice(slice, at);
					if (std::abs(local.Along) > TileMeters / 2.0 || std::abs(local.Across) > way.Layout.WidthTiles * TileMeters / 2.0)
					{
						continue;
					}
					isClear = isClear && std::none_of(centers.begin(), centers.end(), [&](double center) { return std::abs(local.Across - center) < side + HalfBeam + Spare - 1e-6; });
				}
			}
			CHECK(isClear);
		}
	}
}

TEST_CASE("TC#436 굽이의 모서리와 바깥쪽 변에 구조물이 선다")
{
	for (std::size_t design = 1; design < WayDesigns().size(); ++design)
	{
		const std::int32_t least = WayDesigns()[design].MinTiles;
		for (const std::int32_t width : {1, 2, 3})
		{
			for (const double way : {1.0, -1.0})
			{
				const double half = width * TileMeters / 2.0;
				const auto bend = [&](std::int32_t before, std::int32_t after) { return RoadOf(before * TileMeters + half, way * (after * TileMeters + half), width, false); };
				std::vector<Way> ways{bend(std::max(least, width + 1) + 3, least)};
				if (width > 1)
				{
					ways.push_back(RailOf(120.0, way * 120.0, width == 3, false));
				}
				for (const Way& one : ways)
				{
					const auto turn = TurnOf(one.Layout);
					CHECK(turn.has_value());
					if (!turn)
					{
						continue;
					}
					const WayFrame frame = FrameOf(one.Layout, design);
					const std::vector<RailTrack> tracks = one.Rail ? RailTracks(one.Layout) : std::vector<RailTrack>();
					int standing = 0;
					double tallest = 0.0;
					bool isAside = true;
					for (const Vector& at : PointsOf(frame))
					{
						if (!turn->Holds(at))
						{
							continue;
						}
						tallest = std::max(tallest, at.Z - turn->Level);
						standing += at.Z - turn->Level < 1e-6 ? 1 : 0;
						isAside = isAside && (at.Z - turn->Level >= 7.5 || DistanceToTracks(tracks, at) >= 3.6);
						if (at.Z - turn->Level < 5.0)
						{
							// 바깥쪽 변의 가운데는 크게 돌아 나가는 트럭의 앞이 닿는 자리다.
							const double alongX = half - std::abs(at.X - turn->X);
							const double alongY = half - std::abs(at.Y - turn->Y);
							isAside = isAside && std::max(alongX, alongY) < half / 2.0 + 1.0 && std::min(alongX, alongY) < 1.0;
						}
					}
					CHECK(standing > 0 && isAside);
					CHECK(tallest > 7.5);
				}
				if (least > 1)
				{
					const Way shorter = bend(least + width + 1, least - 1);
					const auto turn = TurnOf(shorter.Layout);
					const std::vector<Vector> points = PointsOf(FrameOf(shorter.Layout, design));
					CHECK(turn && !points.empty());
					CHECK(std::none_of(points.begin(), points.end(), [&](const Vector& at) { return turn->Holds(at); }));
				}
			}
		}
	}
}

TEST_CASE("TC#442 아치 길은 길 양옆을 따라 건너는 아치와 바닥을 매단 줄로 선다")
{
	std::size_t design = 0;
	while (std::wstring(WayDesigns()[design].Name) != L"아치 길")
	{
		++design;
	}
	for (const std::int32_t width : {1, 2, 3})
	{
		for (std::int32_t tiles = WayDesigns()[design].MinTiles; tiles <= 30; ++tiles)
		{
			const Way way = RoadOf(tiles * TileMeters, 0.0, width, false);
			const double edge = width * TileMeters / 2.0 - 1.0;
			const double middle = way.Layout.Slices.front().Y;
			std::map<int, std::map<long, double>> ribs;
			int hangers = 0;
			int braces = 0;
			bool isShaped = true;
			for (const BeamLine& beam : FrameOf(way.Layout, design).Beams)
			{
				const double from = beam.From.Y - middle;
				const double to = beam.To.Y - middle;
				if (beam.From.X == beam.To.X && from != to)
				{
					++braces;
					isShaped = isShaped && std::abs(from + to) < 1e-6 && std::abs(from) > edge && beam.From.Z == beam.To.Z && beam.From.Z >= 7.5;
					continue;
				}
				isShaped = isShaped && from == to && std::abs(from) > edge;
				if (beam.From.X == beam.To.X)
				{
					++hangers;
					isShaped = isShaped && std::abs(std::min(beam.From.Z, beam.To.Z)) < 1e-6;
					continue;
				}
				std::map<long, double>& rib = ribs[from > 0.0 ? 1 : -1];
				rib[std::lround(beam.From.X * 100.0)] = beam.From.Z;
				rib[std::lround(beam.To.X * 100.0)] = beam.To.Z;
			}
			CHECK(isShaped && hangers > 0 && braces > 0);
			CHECK(ribs.size() == 2 && ribs[1] == ribs[-1]);
			std::vector<double> heights;
			std::vector<double> feet;
			for (const auto& [along, up] : ribs[1])
			{
				heights.push_back(up);
				if (up < 1e-6)
				{
					feet.push_back(along / 100.0);
				}
			}
			CHECK(heights.front() < 1e-6 && heights.back() < 1e-6 && feet.size() >= 2);
			int crowns = 0;
			for (std::size_t joint = 1; joint + 1 < heights.size(); ++joint)
			{
				crowns += heights[joint] > heights[joint - 1] && heights[joint] > heights[joint + 1] ? 1 : 0;
			}
			CHECK(crowns + 1 == static_cast<int>(feet.size()));
			for (std::size_t foot = 1; foot < feet.size(); ++foot)
			{
				CHECK(feet[foot] - feet[foot - 1] >= 20.0 && feet[foot] - feet[foot - 1] <= 96.0);
			}
			CHECK(*std::max_element(heights.begin(), heights.end()) >= 8.0);
		}
	}
}

TEST_CASE("TC#443 가장자리의 구조물은 난간의 줄에 서고 굽이에 닿은 트러스는 위에서 이어진다")
{
	for (std::size_t design = 1; design < WayDesigns().size(); ++design)
	{
		const bool isTruss = std::wstring(WayDesigns()[design].Name) == L"트러스 다리";
		for (const std::int32_t width : {1, 2, 3})
		{
			for (const double way : {1.0, -1.0})
			{
				const double half = width * TileMeters / 2.0;
				const Way bent = RoadOf(8.0 * TileMeters + half, way * (8.0 * TileMeters + half), width, false);
				const auto turn = TurnOf(bent.Layout);
				CHECK(turn.has_value());
				const WayFrame frame = FrameOf(bent.Layout, design);
				bool isAside = true;
				bool isOpen = true;
				for (const Vector& at : PointsOf(frame))
				{
					if (turn->Holds(at) || at.Z >= 5.0)
					{
						continue;
					}
					const bool isIn = std::abs(at.Y - turn->Y) <= half;
					isAside = isAside && std::abs(isIn ? at.Y - turn->Y : at.X - turn->X) >= half - 0.5 - 1e-6;
					isOpen = isOpen && std::abs(isIn ? at.X - turn->X : at.Y - turn->Y) > half + 5.0;
				}
				CHECK(isAside);
				if (!isTruss)
				{
					continue;
				}
				CHECK(isOpen);
				int joined = 0;
				for (const BeamLine& beam : frame.Beams)
				{
					const bool isChord = std::abs(beam.From.Z - 8.0) < 1e-6 && std::abs(beam.To.Z - 8.0) < 1e-6;
					const bool isHeld = turn->Holds(beam.From) != turn->Holds(beam.To);
					joined += isChord && isHeld ? 1 : 0;
				}
				CHECK(joined == 4);
			}
		}
	}
}

TEST_CASE("TC#198 짧은 구간에는 서지 않고 모두 짧으면 알린다")
{
	const Catalog catalog = Everything();
	for (std::size_t design = 1; design < WayDesigns().size(); ++design)
	{
		const std::int32_t least = WayDesigns()[design].MinTiles;
		const Plan enough = RoadWith(RoadOf(least * TileMeters, 0.0, 2, false), design, catalog);
		CHECK(!enough.DesignTooShort && !enough.DesignLocked);
		const std::size_t bare = RoadWith(RoadOf(least * TileMeters, 0.0, 2, false), 0, catalog).Placements.size();
		CHECK(enough.Placements.size() + enough.Beams.size() > bare);
		if (least > 1)
		{
			const Plan tooShort = RoadWith(RoadOf((least - 1) * TileMeters, 0.0, 2, false), design, catalog);
			CHECK(tooShort.DesignTooShort && tooShort.Beams.empty() && !tooShort.Placements.empty());
			const Way bent = RoadOf(least * TileMeters + 8.0, 8.0 + TileMeters * (least - 1), 2, false);
			const auto runs = RunsOf(bent.Layout);
			CHECK(runs.size() == 2 && runs[0].Tiles == least && runs[1].Tiles == least - 1);
			CHECK(!RoadWith(bent, design, catalog).DesignTooShort);
			for (const BeamLine& beam : FrameOf(bent.Layout, design).Beams)
			{
				CHECK(beam.From.X <= least * TileMeters && beam.To.X <= least * TileMeters);
			}
		}
	}
	CHECK(!RoadWith(RoadOf(8.0, 0.0, 2, false), 0, catalog).DesignTooShort);
}

TEST_CASE("TC#199 가로등은 고른 간격으로 한 전력망에 이어진다")
{
	for (const Way& way : Ways())
	{
		const WayFrame frame = FrameOf(way.Layout, Lamps);
		const std::size_t count = frame.Placements.size();
		CHECK(count > 0);
		CHECK(std::all_of(frame.Placements.begin(), frame.Placements.end(), [](const Placement& p) { return p.Kind == Part::StreetLight; }));
		CHECK(std::all_of(frame.Placements.begin(), frame.Placements.end(), [&](const Placement& p) {
			const Vector arm = Ahead(p, 0.5);
			return std::any_of(way.Layout.Slices.begin(), way.Layout.Slices.end(), [&](const RoadSlice& slice) {
				const Local foot = InSlice(slice, p.Position);
				return std::abs(foot.Along) <= TileMeters / 2.0 && std::abs(foot.Across) <= way.Layout.WidthTiles * TileMeters / 2.0 && std::abs(InSlice(slice, arm).Across) < std::abs(foot.Across);
			});
		}));
		const Plan lit = RoadWith(way, Lamps, Everything());
		const auto first = static_cast<std::size_t>(std::find_if(lit.Placements.begin(), lit.Placements.end(), [](const Placement& p) { return p.Kind == Part::StreetLight; }) - lit.Placements.begin());
		CHECK(std::all_of(lit.LightWires.begin(), lit.LightWires.end(), [&](const Connection& wire) {
			return std::ranges::all_of(std::array{wire.From, wire.To}, [&](const Endpoint& end) {
				Vector port = Ahead(frame.Placements[*end.Placement - first], -1.73);
				port.Z += 9.49;
				return std::hypot(end.Position.X - port.X, end.Position.Y - port.Y, end.Position.Z - port.Z) < 0.01;
			});
		}));
		std::vector<std::size_t> group(count);
		std::iota(group.begin(), group.end(), std::size_t{0});
		std::vector<int> links(count);
		for (const auto& [from, to] : frame.Wires)
		{
			++links[from];
			++links[to];
			const std::size_t old = group[from];
			std::replace(group.begin(), group.end(), old, group[to]);
			const Vector a = frame.Placements[from].Position;
			const Vector b = frame.Placements[to].Position;
			CHECK(std::hypot(a.X - b.X, a.Y - b.Y, a.Z - b.Z) < 90.0);
		}
		CHECK(std::set<std::size_t>(group.begin(), group.end()).size() == 1);
		CHECK(*std::max_element(links.begin(), links.end()) <= 2);
		CHECK(count == 1 || std::count(links.begin(), links.end(), 1) == 2);
		for (const WayRun& run : RunsOf(way.Layout))
		{
			for (const double side : way.Layout.WidthTiles == 3 ? std::vector{-1.0, 1.0} : std::vector{1.0})
			{
				double before = 0.0;
				for (double along = 0.0; along <= run.Meters(); along += 1.0)
				{
					const bool isLit = std::any_of(frame.Placements.begin(), frame.Placements.end(), [&](const Placement& p) {
						const Vector center = run.At(along, 0.0, 0.0);
						const Vector edge = run.At(along, side, 0.0);
						const double dx = p.Position.X - center.X;
						const double dy = p.Position.Y - center.Y;
						const double across = dx * (edge.X - center.X) + dy * (edge.Y - center.Y);
						return across > 0.0 && across < run.Half() && std::abs(std::hypot(dx, dy) - across) < 1e-3;
					});
					if (isLit)
					{
						CHECK(along - before <= 32.0 + 1e-6);
						before = along;
					}
				}
				CHECK(run.Meters() - before <= 32.0 && before > 0.0);
			}
		}
	}
}

TEST_CASE("TC#200 드는 부품을 해제하지 않으면 디자인 전체를 뺀다")
{
	const Way way = RoadOf(120.0, 100.0, 2, true);
	const Plan bare = RoadWith(way, 0, Everything());
	for (std::size_t design = 1; design < WayDesigns().size(); ++design)
	{
		const WayFrame frame = FrameOf(way.Layout, design);
		std::set<std::size_t> used;
		std::for_each(frame.Placements.begin(), frame.Placements.end(), [&](const Placement& p) { used.insert(SlotOf(p.Style, p.Kind)); });
		std::for_each(frame.Beams.begin(), frame.Beams.end(), [&](const BeamLine& b) { used.insert(SlotOf(0, b.Kind)); });
		if (!frame.Wires.empty())
		{
			used.insert(SlotOf(0, Part::PowerLine));
		}
		CHECK(!used.empty());
		for (const std::size_t slot : used)
		{
			Catalog catalog = Everything();
			catalog.Unlocked[slot] = false;
			const Plan plan = RoadWith(way, design, catalog);
			CHECK(plan.DesignLocked && *plan.DesignLocked == slot);
			CHECK(plan.Placements.size() == bare.Placements.size() && plan.Beams.empty() && plan.LightWires.empty() && !plan.DesignTooShort);
		}
		Catalog other = Everything();
		for (std::size_t slot = 0; slot < other.Unlocked.size(); ++slot)
		{
			const std::size_t part = slot % PartCount;
			const bool isWay = part >= static_cast<std::size_t>(Part::Floor) && IsRoad(static_cast<Part>(part)) && part < static_cast<std::size_t>(Part::StreetLight);
			other.Unlocked[slot] = used.contains(slot) || isWay || part == static_cast<std::size_t>(Part::Floor);
		}
		CHECK(!RoadWith(way, design, other).DesignLocked);
	}
	Catalog flatOnly = Everything();
	flatOnly.Unlocked[SlotOf(2, Part::GentleRoof)] = false;
	CHECK(!RoadWith(RoadOf(96.0, 0.0, 2, false), Glass, flatOnly).DesignLocked);
}

TEST_CASE("TC#201 재료는 놓은 부품과 빔의 길이와 전력선의 합이다")
{
	const Catalog catalog = Everything();
	for (const Way& way : {RoadOf(96.0, 0.0, 2, false), RoadOf(120.0, 100.0, 3, true)})
	{
		const auto bare = TotalCost(RoadWith(way, 0, catalog), catalog, 0);
		for (std::size_t design = 1; design < WayDesigns().size(); ++design)
		{
			const Plan plan = RoadWith(way, design, catalog);
			const auto total = TotalCost(plan, catalog, 0);
			std::map<std::size_t, std::int32_t> wanted;
			std::for_each(bare.begin(), bare.end(), [&](const ItemAmount& item) { wanted[item.Item] += item.Amount; });
			for (const Placement& p : FrameOf(way.Layout, design).Placements)
			{
				++wanted[SlotOf(p.Style, p.Kind)];
			}
			for (const BeamLine& b : plan.Beams)
			{
				wanted[SlotOf(0, b.Kind)] += BeamUnits(std::hypot(b.To.X - b.From.X, b.To.Y - b.From.Y, b.To.Z - b.From.Z), 4.0);
			}
			std::int32_t least = 0;
			for (const Connection& wire : plan.LightWires)
			{
				const Vector a = wire.From.Position;
				const Vector b = wire.To.Position;
				wanted[SlotOf(0, Part::PowerLine)] += RoundedUnits(std::hypot(a.X - b.X, a.Y - b.Y, a.Z - b.Z), 25.0);
				++least;
			}
			CHECK(wanted[SlotOf(0, Part::PowerLine)] >= least);
			CHECK(std::all_of(wanted.begin(), wanted.end(), [&](const auto& item) { return AmountOf(total, item.first) == item.second; }));
			CHECK(total.size() > bare.size());
		}
	}
	for (const auto& [meters, units] : {std::pair{0.5, 1}, std::pair{4.01, 1}, std::pair{4.1, 1}, std::pair{4.11, 2}, std::pair{5.99, 2}, std::pair{8.0, 2}, std::pair{10.0, 3}, std::pair{11.31, 3}, std::pair{20.2018, 6}, std::pair{24.0, 6}, std::pair{24.3333, 7}})
	{
		CHECK(BeamUnits(meters, 4.0) == units);
	}
	const Way rail = RailOf(96.0, 0.0, false, false);
	const Plan plan = std::get<Plan>(MakeRail(rail.Layout, {false, false, 3}, catalog));
	CHECK(!plan.Beams.empty() && !plan.Tracks.empty());
}

TEST_CASE("TC#202 유리 지붕은 모든 칸을 한 번씩 덮고 경사를 따른다")
{
	for (const Way& way : Ways())
	{
		std::map<std::pair<int, int>, int> covered;
		bool isLevel = true;
		int slopes = 0;
		for (const Placement& roof : FrameOf(way.Layout, Glass).Placements)
		{
			CHECK(IsGlass(roof));
			++covered[{static_cast<int>(std::floor(roof.Position.X / TileMeters)), static_cast<int>(std::floor(roof.Position.Y / TileMeters))}];
			const auto floor = FloorUnder(way.Layout, roof.Position);
			isLevel = isLevel && floor && std::abs(roof.Position.Z - *floor - 8.0) < 1e-6;
			const auto ahead = [&](double step) {
				Vector at = roof.Position;
				(roof.Facing == Direction::Back || roof.Facing == Direction::Front ? at.X : at.Y) += roof.Facing == Direction::Back || roof.Facing == Direction::Right ? step : -step;
				return FloorUnder(way.Layout, at).value_or(-100.0);
			};
			if (roof.Kind != Part::FlatRoof)
			{
				++slopes;
				isLevel = isLevel && std::abs(ahead(3.0) - ahead(-3.0) - (roof.Kind == Part::GentleRoof ? 0.75 : 1.5)) < 1e-6;
			}
		}
		int tilted = 0;
		for (std::size_t index = 0; index < way.Layout.Slices.size(); ++index)
		{
			tilted += way.Layout.Levels[index] != way.Layout.Levels[index + 1] ? way.Layout.WidthTiles : 0;
		}
		CHECK(isLevel);
		CHECK(slopes == tilted);
		CHECK(covered.size() == way.Layout.Slices.size() * static_cast<std::size_t>(way.Layout.WidthTiles));
		CHECK(std::all_of(covered.begin(), covered.end(), [](const auto& tile) { return tile.second == 1; }));
	}
}

TEST_CASE("TC#203 목록의 모든 디자인에 이름과 설명이 있고 목록만으로 계획된다")
{
	std::set<std::wstring> names;
	std::set<std::wstring> details;
	for (std::size_t design = 0; design < WayDesigns().size(); ++design)
	{
		names.insert(WayDesigns()[design].Name);
		details.insert(WayDesigns()[design].Detail);
		const Plan plan = RoadWith(RoadOf(96.0, 0.0, 2, false), design, Everything());
		CHECK(!plan.Placements.empty());
		CHECK((design == 0) == (plan.Beams.empty() && plan.LightWires.empty()));
	}
	CHECK(WayDesigns().size() == 6);
	CHECK(names.size() == WayDesigns().size() && !names.contains(L""));
	CHECK(details.size() == WayDesigns().size() && !details.contains(L""));
	const std::size_t beyond = WayDesigns().size() + 3;
	CHECK(RoadWith(RoadOf(96.0, 0.0, 2, false), beyond, Everything()).Beams.empty());
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
