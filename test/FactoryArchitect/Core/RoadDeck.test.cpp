#include "RoadDeck.h"
#include "RoadJunction.h"
#include "SitePlacement.h"
#include "TestRunner.h"
#include "WayDesign.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <numbers>

using namespace FactoryArchitect;

namespace
{
constexpr double Half = TileMeters / 2.0;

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

double YawOf(Direction way) { return way == Direction::Back ? 0.0 : way == Direction::Right ? 90.0 : way == Direction::Front ? 180.0 : -90.0; }

double Radians(double degrees) { return degrees * std::numbers::pi / 180.0; }

double Apart(const Vector& a, const Vector& b) { return std::hypot(a.X - b.X, a.Y - b.Y, a.Z - b.Z); }

RoadLayout Laid(double forward, double right, int width, bool raised = false)
{
	RoadLayout layout{width, RoadSlices(forward, right, width), {}};
	RoundCorner(layout);
	layout.Levels.assign(layout.Slices.size() + 1, 0);
	layout.Raised.assign(layout.Slices.size(), raised);
	return layout;
}

// 굽이의 앞뒤에 곧은 칸이 before, after 만큼 있는 길.
RoadLayout Bent(int width, int before, int after, bool left, bool raised = false)
{
	const double half = width * Half;
	const double side = half + after * TileMeters;
	return Laid(before * TileMeters + half, left ? -side : side, width, raised);
}

void ForEveryArc(const std::function<void(const RoadLayout&, int width, double sign)>& check)
{
	for (int width = 1; width <= MaxRoadWidth; ++width)
	{
		for (const bool left : {false, true})
		{
			for (const int before : {2, 3, 6})
			{
				check(Bent(width, before, 9 - before, left), width, left ? -1.0 : 1.0);
			}
		}
	}
}

// 호의 가운데 점과 안쪽 반지름을 칸의 수로만 구한다.
struct Circle
{
	double X = 0.0;
	double Y = 0.0;
	double Outer = 0.0;
	double From = 0.0;
};

Circle CircleOf(const RoadLayout& layout, int width, double sign)
{
	const auto turn = std::find_if(layout.Slices.begin(), layout.Slices.end(), [](const RoadSlice& slice) { return slice.Travel != Direction::Back; });
	const double corner = (static_cast<double>(turn - layout.Slices.begin()) - width) * TileMeters;
	const double wide = width * TileMeters;
	return {corner - TileMeters, sign > 0.0 ? wide + TileMeters : -TileMeters, wide + TileMeters, corner - TileMeters};
}

bool Covers(const Placement& tile, double x, double y)
{
	const double yaw = Radians(YawOf(tile.Facing) + tile.Turn);
	const double dx = x - tile.Position.X;
	const double dy = y - tile.Position.Y;
	return std::abs(dx * std::cos(yaw) + dy * std::sin(yaw)) <= Half + 1e-9 && std::abs(dy * std::cos(yaw) - dx * std::sin(yaw)) <= Half + 1e-9;
}

std::vector<BeamLine> Only(const std::vector<BeamLine>& beams, Part kind)
{
	std::vector<BeamLine> found;
	std::copy_if(beams.begin(), beams.end(), std::back_inserter(found), [&](const BeamLine& beam) { return beam.Kind == kind; });
	return found;
}

Plan Made(const RoadLayout& layout, bool lanes, const Catalog& catalog, std::size_t design = 0)
{
	RoadRequest request;
	request.WidthTiles = layout.WidthTiles;
	request.Lanes = lanes;
	request.Design = design;
	return std::get<Plan>(MakeRoad(layout, request, catalog));
}

double FromLine(const BeamLine& beam, const Vector& at)
{
	const Vector way{beam.To.X - beam.From.X, beam.To.Y - beam.From.Y, 0.0};
	const double long2 = way.X * way.X + way.Y * way.Y;
	const double part = std::clamp(((at.X - beam.From.X) * way.X + (at.Y - beam.From.Y) * way.Y) / long2, 0.0, 1.0);
	return std::hypot(at.X - beam.From.X - way.X * part, at.Y - beam.From.Y - way.Y * part);
}
}

TEST_CASE("TC#534 앞뒤로 두 칸이 있으면 둥글게 굽고 짧으면 직각으로 꺾인다")
{
	for (int width = 1; width <= MaxRoadWidth; ++width)
	{
		for (const bool left : {false, true})
		{
			for (int before = 0; before <= 4; ++before)
			{
				for (int after = 1; after <= 4; ++after)
				{
					const RoadLayout layout = Bent(width, before, after, left);
					const RoadLayout plain{width, RoadSlices(before * TileMeters + width * Half, (left ? -1.0 : 1.0) * (width * Half + after * TileMeters), width), {}};
					const bool fits = before >= 2 && after >= 2;
					CHECK(HasBend(layout));
					CHECK(layout.Round == fits && ArcOf(layout).has_value() == fits && InnerCorner(layout).has_value() == fits);
					CHECK(layout.Slices.size() == plain.Slices.size());
					for (std::size_t index = 0; index < plain.Slices.size(); ++index)
					{
						const int slice = static_cast<int>(index);
						const bool isCorner = slice >= before && slice < before + width;
						const bool isBeside = slice >= before - 2 && slice < before + width + 2;
						CHECK(layout.Slices[index].X == plain.Slices[index].X && layout.Slices[index].Y == plain.Slices[index].Y && layout.Slices[index].Travel == plain.Slices[index].Travel);
						CHECK(layout.Slices[index].Flat == (isCorner || (fits && isBeside)));
					}
				}
			}
		}
		CHECK(!Laid(96.0, 0.0, width).Round && !HasBend(Laid(96.0, 0.0, width)));
	}
}

TEST_CASE("TC#535 둥근 굽이의 바닥에는 빈틈이 없다")
{
	ForEveryArc([](const RoadLayout& layout, int width, double sign) {
		const Plan plan = Made(layout, true, Everything());
		std::vector<Placement> floors;
		std::copy_if(plan.Placements.begin(), plan.Placements.end(), std::back_inserter(floors), [](const Placement& one) { return one.Kind == Part::Floor; });
		CHECK(std::any_of(floors.begin(), floors.end(), [](const Placement& one) { return one.Turn != 0.0; }));
		const Circle circle = CircleOf(layout, width, sign);
		int holes = 0;
		for (double x = 0.0; x <= circle.Outer; x += 0.25)
		{
			for (double y = 0.0; y <= circle.Outer; y += 0.25)
			{
				const double out = std::hypot(x, y);
				// 안쪽과 바깥쪽 가장자리는 곧은 변으로 깎인다.
				if (out < TileMeters || out > circle.Outer * std::cos(Radians(9.0)))
				{
					continue;
				}
				holes += std::none_of(floors.begin(), floors.end(), [&](const Placement& tile) { return Covers(tile, circle.X + x, circle.Y - sign * y); }) ? 1 : 0;
			}
		}
		CHECK(holes == 0);
		const RoadSlice& last = layout.Slices.back();
		const double end = std::abs(last.Y - width * Half) + Half;
		for (const Placement& tile : floors)
		{
			const double yaw = Radians(YawOf(tile.Facing) + tile.Turn);
			for (const auto& [along, across] : {std::pair{-Half, -Half}, std::pair{-Half, Half}, std::pair{Half, -Half}, std::pair{Half, Half}})
			{
				const double x = tile.Position.X + along * std::cos(yaw) - across * std::sin(yaw);
				const double y = tile.Position.Y + along * std::sin(yaw) + across * std::cos(yaw);
				CHECK(x >= -1e-6 && sign * (y - width * Half) <= end + 1e-6);
				CHECK(tile.Turn == 0.0 || std::hypot(x - circle.X, y - circle.Y) <= circle.Outer + 0.35);
			}
			for (const Placement& other : floors)
			{
				const bool isSame = &other == &tile;
				const bool isOver = !isSame && Covers(tile, other.Position.X, other.Position.Y);
				CHECK(!isOver || std::abs(std::abs(tile.Position.Z - other.Position.Z) - 0.01) < 1e-9);
			}
			CHECK(tile.Position.Z <= 0.0 && tile.Position.Z >= -0.01 - 1e-9);
		}
	});
}

TEST_CASE("TC#536 차선과 테두리가 길을 따라 이어진다")
{
	const auto follows = [](const RoadLayout& layout, double top) {
		const double edge = layout.WidthTiles * Half;
		const std::vector<BeamLine> beams = DeckBeams(layout);
		const std::vector<DeckPoint> line = DeckLine(layout);
		CHECK(line.size() >= 2);
		for (const auto& [across, kind] : {std::pair{edge - 1.4, Part::WhiteLine}, std::pair{1.4 - edge, Part::WhiteLine}, std::pair{edge - 0.25, Part::YellowLine}, std::pair{0.25 - edge, Part::YellowLine}})
		{
			const std::vector<BeamLine> chosen = Only(beams, kind);
			CHECK(!chosen.empty());
			for (std::size_t index = 0; index + 1 < line.size(); ++index)
			{
				for (const double part : {0.0, 0.25, 0.5, 0.75, 1.0})
				{
					const auto at = [&](const DeckPoint& point) { return Vector{point.At.X + point.Right.X * across, point.At.Y + point.Right.Y * across, 0.0}; };
					const Vector a = at(line[index]);
					const Vector b = at(line[index + 1]);
					const Vector spot{std::lerp(a.X, b.X, part), std::lerp(a.Y, b.Y, part), 0.0};
					CHECK(std::any_of(chosen.begin(), chosen.end(), [&](const BeamLine& beam) { return FromLine(beam, spot) < 1e-6; }));
				}
			}
		}
		for (const BeamLine& beam : beams)
		{
			CHECK(Apart(beam.From, beam.To) <= 40.0 && Apart(beam.From, beam.To) > 0.1);
			CHECK(std::max(beam.From.Z, beam.To.Z) <= top);
		}
	};
	for (int width = 1; width <= MaxRoadWidth; ++width)
	{
		const RoadLayout straight = Laid(200.0, 0.0, width);
		follows(straight, 0.0);
		const std::vector<BeamLine> beams = DeckBeams(straight);
		std::vector<BeamLine> dashes = Only(beams, Part::YellowLine);
		std::erase_if(dashes, [&](const BeamLine& beam) { return std::abs(beam.From.Y - width * Half) > width * Half - 0.3; });
		CHECK(dashes.size() == static_cast<std::size_t>(width - 1) * straight.Slices.size());
		for (const BeamLine& dash : dashes)
		{
			CHECK(std::abs(dash.To.X - dash.From.X - 4.0) < 1e-6 && std::abs(std::remainder(dash.From.X - 2.0, 8.0)) < 1e-6);
			CHECK(std::abs(std::abs(dash.From.Y - width * Half) - (width == 3 ? 4.0 : 0.0)) < 1e-6);
		}
		follows(Bent(width, 1, 4, false), 0.0);
		follows(Bent(width, 0, 4, true), 0.0);
		RoadLayout hill = straight;
		for (std::size_t level = 0; level < hill.Levels.size(); ++level)
		{
			hill.Levels[level] = level < 4 ? 0 : std::min(static_cast<int>(level) - 4, 6);
		}
		follows(hill, 6.0);
		for (const BeamLine& beam : DeckBeams(hill))
		{
			for (const Vector& at : {beam.From, beam.To})
			{
				const double height = std::clamp(at.X / TileMeters - 4.0, 0.0, 6.0);
				CHECK(std::abs(at.Z - height) < 0.6);
			}
		}
	}
	ForEveryArc([&](const RoadLayout& layout, int width, double sign) {
		follows(layout, 0.0);
		const Circle circle = CircleOf(layout, width, sign);
		for (const DeckPoint& point : DeckLine(layout))
		{
			const double x = point.At.X - circle.X;
			const double y = (circle.Y - point.At.Y) * sign;
			CHECK(x < 1e-6 || y < 1e-6 || std::abs(std::hypot(x, y) - (width + 2) * Half) < 1e-6);
		}
	});
}

TEST_CASE("TC#537 뜬 구간에만 거더가 있다")
{
	for (int width = 1; width <= MaxRoadWidth; ++width)
	{
		CHECK(Only(DeckBeams(Laid(96.0, 0.0, width)), Part::Girder).empty());
		RoadLayout partly = Laid(96.0, 0.0, width);
		for (std::size_t slice = 4; slice < 8; ++slice)
		{
			partly.Raised[slice] = true;
		}
		const std::vector<BeamLine> girders = Only(DeckBeams(partly), Part::Girder);
		CHECK(girders.size() == static_cast<std::size_t>(width + 1));
		for (const BeamLine& girder : girders)
		{
			CHECK(std::abs(girder.From.X - 32.0) < 1e-6 && std::abs(girder.To.X - 64.0) < 1e-6);
			CHECK(std::abs(girder.From.Z + 1.5) < 1e-6 && std::abs(girder.From.Y - width * Half) <= width * Half - 1.0);
		}
		const auto everywhere = Only(DeckBeams(Bent(width, 3, 3, false, true)), Part::Girder);
		CHECK(std::any_of(everywhere.begin(), everywhere.end(), [](const BeamLine& beam) { return std::abs(beam.To.X - beam.From.X) > 0.1 && std::abs(beam.To.Y - beam.From.Y) > 0.1; }));
		RoadLayout hump = Bent(width, 3, 3, false, true);
		std::fill(hump.Raised.begin(), hump.Raised.begin() + 3, false);
		const auto after = Only(DeckBeams(hump), Part::Girder);
		CHECK(!after.empty() && std::all_of(after.begin(), after.end(), [&](const BeamLine& beam) { return beam.From.Y >= (width + 1) * TileMeters - 1e-6; }));
	}
	for (const Obstacle& below : {Obstacle{0.0, 1.2, false}, Obstacle{0.0, 0.6, true}})
	{
		CHECK(std::abs(DeckOver(below, GirderMeters).value_or(0.0) - DeckOver(below).value_or(0.0) - 1.0) < 1e-9);
	}
}

TEST_CASE("TC#538 기본 도로는 그대로이고 해제하지 않은 것만 빠진다")
{
	const Catalog all = Everything();
	for (int width = 1; width <= MaxRoadWidth; ++width)
	{
		RoadLayout layout{width, RoadSlices(88.0, 88.0, width), {}};
		layout.Levels.assign(layout.Slices.size() + 1, 0);
		const Plan plain = Made(layout, false, all);
		CHECK(plain.Beams.empty() && !plain.DeckLocked);
		CHECK(std::all_of(plain.Placements.begin(), plain.Placements.end(), [](const Placement& one) { return one.Turn == 0.0; }));

		const RoadLayout round = Bent(width, 4, 4, true, true);
		CHECK(!Made(round, true, all).DeckLocked);
		for (const Part lost : {Part::WhiteLine, Part::YellowLine, Part::Girder})
		{
			Catalog catalog = all;
			catalog.Unlocked[SlotOf(0, lost)] = false;
			const Plan plan = Made(round, true, catalog);
			CHECK(plan.DeckLocked == lost);
			for (const Part kind : {Part::WhiteLine, Part::YellowLine, Part::Girder})
			{
				CHECK(Only(plan.Beams, kind).empty() == (kind == lost));
			}
		}
		Catalog low = all;
		low.Unlocked[SlotOf(0, Part::Girder)] = false;
		CHECK(!Made(Bent(width, 4, 4, true), true, low).DeckLocked);
	}
}

TEST_CASE("TC#539 난간, 받침, 가로등이 호를 따라간다")
{
	ForEveryArc([](const RoadLayout& layout, int width, double sign) {
		const Catalog all = Everything();
		const Circle circle = CircleOf(layout, width, sign);
		const auto polar = [&](const Vector& at) { return std::pair{std::hypot(at.X - circle.X, at.Y - circle.Y), std::atan2(at.X - circle.X, (circle.Y - at.Y) * sign) * 180.0 / std::numbers::pi}; };
		const Plan plan = Made(layout, true, all, 1);
		for (const bool isOuter : {false, true})
		{
			const double edge = isOuter ? circle.Outer - 0.3 : TileMeters + 0.3;
			for (double angle = 1.0; angle < 90.0; angle += 1.0)
			{
				const Vector spot{circle.X + edge * std::sin(Radians(angle)), circle.Y - sign * edge * std::cos(Radians(angle)), 0.0};
				CHECK(std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& one) {
					const double yaw = Radians(YawOf(one.Facing) + one.Turn);
					const double dx = spot.X - one.Position.X;
					const double dy = spot.Y - one.Position.Y;
					return one.Kind == Part::Barrier && std::abs(dx * std::cos(yaw) + dy * std::sin(yaw)) < 0.35 && std::abs(dy * std::cos(yaw) - dx * std::sin(yaw)) <= 2.0;
				}));
			}
		}
		const double middle = (width + 2) * Half;
		const double clear = MouthHalfWidth(width);
		for (const Placement& one : plan.Placements)
		{
			const auto [out, angle] = polar(one.Position);
			if (one.Kind == Part::Barrier && angle > 0.0 && angle < 90.0 && out < circle.Outer + 1.0)
			{
				CHECK(std::abs(out - middle) >= clear && std::abs(out - middle) <= width * Half);
			}
		}
		int arcs = 0;
		for (const RoadSupport& support : RoadSupports(layout))
		{
			arcs += support.Turn != 0.0 ? 1 : 0;
			for (const RoadPost& post : support.Posts)
			{
				const auto [out, angle] = polar({post.X, post.Y, 0.0});
				CHECK(support.Turn == 0.0 || (std::abs(out - middle) <= width * Half - 2.0 + 1e-6 && angle > 0.0 && angle < 90.0));
			}
			const SupportFrame frame = RaiseSupport(support, std::vector<std::optional<double>>(support.Posts.size(), 14.0), Part::ConcreteBeam);
			for (const BeamLine& beam : frame.Beams)
			{
				const auto [out, angle] = polar(beam.From);
				CHECK(support.Turn == 0.0 || std::abs(out - middle) <= width * Half + 0.3);
			}
		}
		CHECK(arcs == (width == 1 ? 1 : 2));
		CHECK(std::count_if(plan.Placements.begin(), plan.Placements.end(), [](const Placement& one) { return one.Kind == Part::StreetLight && one.Turn != 0.0; }) == (width == 3 ? 2 : 1));
		const auto lamps = std::count_if(plan.Placements.begin(), plan.Placements.end(), [](const Placement& one) { return one.Kind == Part::StreetLight; });
		CHECK(static_cast<std::ptrdiff_t>(plan.LightWires.size()) == lamps - 1);
		for (std::size_t design = 2; design < WayDesigns().size(); ++design)
		{
			for (const BeamLine& beam : FrameOf(layout, design).Beams)
			{
				const auto [out, angle] = polar(beam.From);
				CHECK(angle <= 1.0 || angle >= 89.0 || out > circle.Outer + 1.0);
			}
		}
	});
}

TEST_CASE("TC#540 돌린 칸은 이을 바닥으로 세지 않는다")
{
	ForEveryArc([](const RoadLayout& layout, int, double) {
		for (const double turned : {0.0, 37.0})
		{
			std::vector<FloorTile> floors;
			std::size_t straight = 0;
			for (const Placement& one : Made(layout, true, Everything()).Placements)
			{
				if (one.Kind == Part::Floor)
				{
					const double yaw = Radians(turned);
					floors.push_back({one.Position.X * std::cos(yaw) - one.Position.Y * std::sin(yaw), one.Position.X * std::sin(yaw) + one.Position.Y * std::cos(yaw), one.Position.Z + 3.0, YawOf(one.Facing) + one.Turn + turned});
					straight += one.Turn == 0.0 ? 1 : 0;
				}
			}
			const std::vector<FloorTile> left = WithoutTurned(floors);
			CHECK(left.size() == straight && straight < floors.size());
			CHECK(std::all_of(left.begin(), left.end(), [&](const FloorTile& one) { return std::abs(std::remainder(one.Yaw - turned, 90.0)) < 1e-6; }));
		}
	});
}

TEST_CASE("TC#542 둥근 굽이의 바닥 모서리가 테두리 밖으로 나오지 않는다")
{
	ForEveryArc([](const RoadLayout& layout, int width, double sign) {
		const Circle circle = CircleOf(layout, width, sign);
		const Plan plan = Made(layout, true, Everything());
		const std::vector<BeamLine> trims = Only(plan.Beams, Part::YellowLine);
		for (const Placement& tile : plan.Placements)
		{
			if (tile.Kind != Part::Floor || tile.Turn == 0.0)
			{
				continue;
			}
			const double yaw = Radians(YawOf(tile.Facing) + tile.Turn);
			for (const double along : {-Half, Half})
			{
				for (const double across : {-Half, Half})
				{
					const Vector corner{tile.Position.X + along * std::cos(yaw) - across * std::sin(yaw), tile.Position.Y + along * std::sin(yaw) + across * std::cos(yaw), 0.0};
					const bool isOut = std::hypot(corner.X - circle.X, corner.Y - circle.Y) > circle.Outer;
					CHECK(!isOut || std::any_of(trims.begin(), trims.end(), [&](const BeamLine& beam) { return FromLine(beam, corner) <= 0.5; }));
				}
			}
		}
	});
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
