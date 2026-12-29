#include "RailPlan.h"
#include "RoadDeck.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <numbers>

using namespace FactoryArchitect;

namespace
{
constexpr double HalfBeam = 0.5;
constexpr double TrainHalf = 2.0;

Catalog Everything()
{
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	return catalog;
}

struct Spot
{
	Vector At;
	// 진행 방향의 오른쪽. 길이가 1 이다.
	Vector Right;
};

Vector Beside(const Spot& spot, double across) { return {spot.At.X + spot.Right.X * across, spot.At.Y + spot.Right.Y * across, spot.At.Z}; }

std::vector<Spot> SpotsOf(const std::vector<RailTrack>& tracks)
{
	std::vector<Spot> spots;
	for (const RailTrack& track : tracks)
	{
		for (std::size_t index = 0; index + 1 < track.Points.size(); ++index)
		{
			const RailPoint& a = track.Points[index];
			const RailPoint& b = track.Points[index + 1];
			for (int step = 0; step <= 8; ++step)
			{
				const double t = step / 8.0;
				const auto at = [&](double Vector::* axis) { return a.At.*axis * (2 * t * t * t - 3 * t * t + 1) + a.Leave.*axis * (t * t * t - 2 * t * t + t) + b.At.*axis * (3 * t * t - 2 * t * t * t) + b.Arrive.*axis * (t * t * t - t * t); };
				const auto way = [&](double Vector::* axis) { return a.At.*axis * (6 * t * t - 6 * t) + a.Leave.*axis * (3 * t * t - 4 * t + 1) + b.At.*axis * (6 * t - 6 * t * t) + b.Arrive.*axis * (3 * t * t - 2 * t); };
				const double x = way(&Vector::X);
				const double y = way(&Vector::Y);
				const double size = std::hypot(x, y);
				spots.push_back({{at(&Vector::X), at(&Vector::Y), at(&Vector::Z)}, {-y / size, x / size, 0.0}});
			}
		}
	}
	return spots;
}

struct Nearest
{
	double Away = 1e9;
	double Height = 0.0;
};

Nearest NearestOf(const BeamLine& beam, const Vector& at)
{
	const double x = beam.To.X - beam.From.X;
	const double y = beam.To.Y - beam.From.Y;
	const double part = std::clamp(((at.X - beam.From.X) * x + (at.Y - beam.From.Y) * y) / (x * x + y * y), 0.0, 1.0);
	return {std::hypot(at.X - beam.From.X - x * part, at.Y - beam.From.Y - y * part), beam.From.Z + (beam.To.Z - beam.From.Z) * part};
}

// 그 자리를 덮는 노반과 턱의 가장 높은 윗면. 없으면 비운다.
std::optional<double> TopAt(const std::vector<BeamLine>& beams, const Vector& at)
{
	std::optional<double> top;
	for (const BeamLine& beam : beams)
	{
		const Nearest near = NearestOf(beam, at);
		if (beam.Kind == Part::Kerb && near.Away <= HalfBeam)
		{
			top = std::max(top.value_or(-1e9), near.Height + HalfBeam);
		}
	}
	return top;
}

struct Case
{
	RoadLayout Layout;
	bool Double = false;
	bool Hilly = false;
};

RailRequest Raised(bool isDouble)
{
	RailRequest request;
	request.Double = isDouble;
	request.Raised = true;
	return request;
}

void ForEveryRail(const std::function<void(const Case&)>& check)
{
	for (const bool isDouble : {false, true})
	{
		const int width = BedOf(Raised(isDouble)).WidthTiles;
		for (const double forward : {0.0, 40.0, 96.0})
		{
			for (const double right : {-150.0, -28.0, 0.0, 28.0, 90.0})
			{
				for (const bool hilly : {false, true})
				{
					RoadLayout layout{width, RailSlices(forward, right, width), {}};
					RoundCorner(layout);
					std::vector<double> ground;
					for (std::size_t index = 0; index < layout.Slices.size(); ++index)
					{
						ground.push_back(hilly ? 5.0 * std::sin(0.6 * static_cast<double>(index)) : 0.0);
					}
					layout.Levels = RoadLevels(layout.Slices, ground, 1);
					layout.Raised.assign(layout.Slices.size(), false);
					CHECK(!layout.Slices.empty());
					if (!layout.Slices.empty())
					{
						check({layout, isDouble, hilly});
					}
				}
			}
		}
	}
}

Plan Made(const RoadLayout& layout, const RailRequest& request, const Catalog& catalog = Everything(), bool isFork = false) { return std::get<Plan>(MakeRail(layout, request, catalog, {}, isFork)); }

bool Same(const std::vector<RailTrack>& a, const std::vector<RailTrack>& b)
{
	return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const RailTrack& one, const RailTrack& other) {
		return one.Line == other.Line && one.Length == other.Length && one.Points.size() == other.Points.size() && std::equal(one.Points.begin(), one.Points.end(), other.Points.begin(), [](const RailPoint& p, const RailPoint& q) { return p.At.X == q.At.X && p.At.Y == q.At.Y && p.At.Z == q.At.Z; });
	});
}
}

TEST_CASE("TC#544 선로 양옆에 돋운 노반이 따라가고 기차가 지나는 자리는 비어 있다")
{
	int rounded = 0;
	int squared = 0;
	ForEveryRail([&](const Case& one) {
		rounded += one.Layout.Round ? 1 : 0;
		squared += HasBend(one.Layout) && !one.Layout.Round ? 1 : 0;
		const Plan plan = Made(one.Layout, Raised(one.Double));
		int missing = 0;
		int blocked = 0;
		for (const Spot& spot : SpotsOf(plan.Tracks))
		{
			for (const double side : {-1.0, 1.0})
			{
				const std::optional<double> top = TopAt(plan.Beams, Beside(spot, side * 2.7));
				missing += top && std::abs(*top - spot.At.Z - 0.25) <= (one.Hilly ? 0.3 : 0.01) ? 0 : 1;
			}
			blocked += std::any_of(plan.Beams.begin(), plan.Beams.end(), [&](const BeamLine& beam) { return beam.Kind == Part::Kerb && NearestOf(beam, spot.At).Away < TrainHalf + HalfBeam; }) ? 1 : 0;
		}
		CHECK(missing == 0);
		CHECK(blocked == 0);
		if (one.Double)
		{
			std::vector<RailTrack> left;
			std::copy_if(plan.Tracks.begin(), plan.Tracks.end(), std::back_inserter(left), [](const RailTrack& track) { return track.Line == 0; });
			int filled = 0;
			for (const Spot& spot : SpotsOf(left))
			{
				for (const double across : {3.5, 4.0, 4.5})
				{
					filled += TopAt(plan.Beams, Beside(spot, across)) ? 1 : 0;
				}
			}
			CHECK(filled == 0);
		}
	});
	CHECK(rounded > 0 && squared > 0);
}

TEST_CASE("TC#545 길의 양쪽 가장자리를 낮은 턱이 끝까지 두른다")
{
	ForEveryRail([](const Case& one) {
		const std::vector<BeamLine> beams = Made(one.Layout, Raised(one.Double)).Beams;
		const std::vector<DeckPoint> line = DeckLine(one.Layout);
		const double edge = one.Layout.WidthTiles * TileMeters / 2.0;
		int missing = 0;
		for (std::size_t index = 0; index + 1 < line.size(); ++index)
		{
			for (const double part : {0.0, 0.5, 1.0})
			{
				for (const double side : {-1.0, 1.0})
				{
					const auto at = [&](const DeckPoint& point) { return Vector{point.At.X + point.Right.X * side * (edge - 0.1), point.At.Y + point.Right.Y * side * (edge - 0.1), point.At.Z}; };
					const Vector a = at(line[index]);
					const Vector b = at(line[index + 1]);
					const Vector spot{std::lerp(a.X, b.X, part), std::lerp(a.Y, b.Y, part), std::lerp(a.Z, b.Z, part)};
					const std::optional<double> top = TopAt(beams, spot);
					missing += top && std::abs(*top - spot.Z - 0.4) < 0.01 ? 0 : 1;
				}
			}
		}
		CHECK(missing == 0);
	});
}

TEST_CASE("TC#546 둥근 바닥이 선로와 턱까지 덮고 선로와 신호는 기본과 같다")
{
	ForEveryRail([](const Case& one) {
		RailRequest raised = Raised(one.Double);
		raised.SignalTiles = 12;
		RailRequest plain = raised;
		plain.Raised = false;
		RoadLayout square = one.Layout;
		square.Round = false;
		const Plan plan = Made(one.Layout, raised);
		const Plan old = Made(square, plain);
		CHECK(Same(plan.Tracks, old.Tracks));
		CHECK(plan.Signals.size() == old.Signals.size() && std::equal(plan.Signals.begin(), plan.Signals.end(), old.Signals.begin(), [](const SignalPost& a, const SignalPost& b) { return a.At.X == b.At.X && a.At.Y == b.At.Y && a.Ahead == b.Ahead; }));
		CHECK(std::any_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& tile) { return tile.Turn != 0.0; }) == one.Layout.Round);
		const auto covered = [&](const Vector& at) {
			return std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& tile) {
				const double yaw = ((tile.Facing == Direction::Back ? 0.0 : tile.Facing == Direction::Right ? 90.0 : tile.Facing == Direction::Front ? 180.0 : -90.0) + tile.Turn) * std::numbers::pi / 180.0;
				const double x = at.X - tile.Position.X;
				const double y = at.Y - tile.Position.Y;
				return std::abs(x * std::cos(yaw) + y * std::sin(yaw)) <= TileMeters / 2.0 + 1e-6 && std::abs(y * std::cos(yaw) - x * std::sin(yaw)) <= TileMeters / 2.0 + 1e-6;
			});
		};
		int holes = 0;
		for (const Spot& spot : SpotsOf(plan.Tracks))
		{
			for (const double across : {-3.2, -2.0, 0.0, 2.0, 3.2})
			{
				holes += covered(Beside(spot, across)) ? 0 : 1;
			}
		}
		CHECK(holes == 0);
	});
}

TEST_CASE("TC#547 기본과 갈라지는 가지에는 노반이 없고 해제하지 않은 것만 빠진다")
{
	ForEveryRail([](const Case& one) {
		RailRequest plain = Raised(one.Double);
		plain.Raised = false;
		RoadLayout square = one.Layout;
		square.Round = false;
		square.Raised.assign(square.Slices.size(), true);
		const auto isBare = [](const Plan& plan) { return plan.Beams.empty() && !plan.DeckLocked && std::none_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& tile) { return tile.Turn != 0.0; }); };
		CHECK(!RailRequest().Raised);
		CHECK(isBare(Made(square, plain)));
		CHECK(isBare(Made(square, Raised(one.Double), Everything(), true)));
		for (const Part kind : {Part::Kerb, Part::Girder})
		{
			Catalog catalog = Everything();
			catalog.Unlocked[SlotOf(0, kind)] = false;
			const Plan plan = Made(square, Raised(one.Double), catalog);
			CHECK(plan.DeckLocked == kind);
			CHECK(!plan.Beams.empty() && std::none_of(plan.Beams.begin(), plan.Beams.end(), [&](const BeamLine& beam) { return beam.Kind == kind; }));
			CHECK(Same(plan.Tracks, Made(square, plain).Tracks));
		}
	});
}

TEST_CASE("TC#548 뜬 구간에만 거더가 지난다")
{
	for (const bool isDouble : {false, true})
	{
		const int width = BedOf(Raised(isDouble)).WidthTiles;
		RoadLayout layout{width, RailSlices(96.0, 0.0, width), {}};
		layout.Levels.assign(layout.Slices.size() + 1, 0);
		layout.Raised.assign(layout.Slices.size(), false);
		const auto girders = [&] {
			std::vector<BeamLine> beams = Made(layout, Raised(isDouble)).Beams;
			std::erase_if(beams, [](const BeamLine& beam) { return beam.Kind != Part::Girder; });
			return beams;
		};
		CHECK(girders().empty());
		std::fill(layout.Raised.begin() + 4, layout.Raised.begin() + 8, true);
		const std::vector<BeamLine> found = girders();
		CHECK(found.size() == static_cast<std::size_t>(width) + 1);
		for (const BeamLine& beam : found)
		{
			CHECK(std::min(beam.From.X, beam.To.X) == 32.0 && std::max(beam.From.X, beam.To.X) == 64.0);
			CHECK(beam.From.Z + HalfBeam <= -1.0 && std::abs(beam.From.Y - width * TileMeters / 2.0) < width * TileMeters / 2.0);
		}
	}
}

TEST_CASE("TC#550 돋움을 고르면 아스팔트가 되고 콘크리트를 고르면 기본으로 돌아간다")
{
	RailRequest rail;
	rail.Double = true;
	rail.SignalTiles = 12;
	const auto is = [&](bool raised, bool asphalt) { return rail.Raised == raised && rail.Asphalt == asphalt && rail.Double && rail.SignalTiles == 12; };
	CHECK(is(false, false));
	ChooseShape(rail, true);
	CHECK(is(true, true));
	ChooseFloor(rail, true);
	CHECK(is(true, true));
	ChooseFloor(rail, false);
	CHECK(is(false, false));
	ChooseFloor(rail, true);
	CHECK(is(false, true));
	ChooseShape(rail, true);
	ChooseShape(rail, false);
	CHECK(is(false, true));
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
