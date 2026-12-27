#include "RailPlan.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <functional>

using namespace FactoryArchitect;

namespace
{
constexpr double TrackHalfWidth = 2.0;
constexpr double LongestTrack = 100.0;
constexpr double TightestBend = 15.0;
constexpr double SteepestGrade = 0.25;

double Distance(const Vector& a, const Vector& b) { return std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z)); }

Vector Heading(Direction direction)
{
	switch (direction)
	{
	case Direction::Back: return {1.0, 0.0, 0.0};
	case Direction::Front: return {-1.0, 0.0, 0.0};
	case Direction::Right: return {0.0, 1.0, 0.0};
	default: return {0.0, -1.0, 0.0};
	}
}

struct Sample
{
	Vector At;
	Vector First;
	Vector Second;
};

std::vector<Sample> Samples(const RailTrack& track)
{
	std::vector<Sample> samples;
	for (std::size_t index = 0; index + 1 < track.Points.size(); ++index)
	{
		const RailPoint& a = track.Points[index];
		const RailPoint& b = track.Points[index + 1];
		for (int step = 0; step <= 16; ++step)
		{
			const double t = step / 16.0;
			const auto mix = [&](double h0, double m0, double h1, double m1) {
				return Vector{a.At.X * h0 + a.Leave.X * m0 + b.At.X * h1 + b.Arrive.X * m1, a.At.Y * h0 + a.Leave.Y * m0 + b.At.Y * h1 + b.Arrive.Y * m1, a.At.Z * h0 + a.Leave.Z * m0 + b.At.Z * h1 + b.Arrive.Z * m1};
			};
			samples.push_back({mix(2 * t * t * t - 3 * t * t + 1, t * t * t - 2 * t * t + t, 3 * t * t - 2 * t * t * t, t * t * t - t * t), mix(6 * t * t - 6 * t, 3 * t * t - 4 * t + 1, 6 * t - 6 * t * t, 3 * t * t - 2 * t),
				mix(12 * t - 6, 6 * t - 4, 6 - 12 * t, 6 * t - 2)});
		}
	}
	return samples;
}

std::optional<double> SurfaceAt(const RoadLayout& layout, double x, double y)
{
	for (std::size_t index = 0; index < layout.Slices.size(); ++index)
	{
		const RoadSlice& slice = layout.Slices[index];
		const Vector ahead = Heading(slice.Travel);
		const double along = (x - slice.X) * ahead.X + (y - slice.Y) * ahead.Y;
		const double across = -(x - slice.X) * ahead.Y + (y - slice.Y) * ahead.X;
		if (std::abs(along) <= TileMeters / 2.0 + 1e-6 && std::abs(across) <= layout.WidthTiles * TileMeters / 2.0 + 1e-6)
		{
			return layout.Levels[index] + (layout.Levels[index + 1] - layout.Levels[index]) * (along / TileMeters + 0.5);
		}
	}
	return std::nullopt;
}

void ForEveryRail(const std::function<void(const RoadLayout&)>& check)
{
	for (const bool isDouble : {false, true})
	{
		const int width = BedOf({isDouble, false}).WidthTiles;
		for (const double forward : {0.0, 30.0, 90.0, 240.0})
		{
			for (const double right : {-150.0, -40.0, 0.0, 9.0, 60.0, 230.0})
			{
				for (int seed = 0; seed < 4; ++seed)
				{
					RoadLayout layout{width, RailSlices(forward, right, width), {}};
					std::vector<double> ground;
					for (std::size_t index = 0; index < layout.Slices.size(); ++index)
					{
						ground.push_back(seed == 0 ? 0.0 : 5.0 * std::sin(0.6 * static_cast<double>(index) + seed));
					}
					layout.Levels = RoadLevels(layout.Slices, ground, 1);
					CHECK(!layout.Slices.empty());
					if (!layout.Slices.empty())
					{
						check(layout);
					}
				}
			}
		}
	}
}

std::vector<std::vector<RailTrack>> LinesOf(const RoadLayout& layout)
{
	const std::vector<RailTrack> tracks = RailTracks(layout);
	const std::size_t lines = layout.WidthTiles == BedOf({true, false}).WidthTiles ? 2 : 1;
	std::vector<std::vector<RailTrack>> result(lines);
	for (const RailTrack& track : tracks)
	{
		CHECK(track.Line >= 0 && track.Line < static_cast<int>(lines));
		if (track.Line >= 0 && track.Line < static_cast<int>(lines))
		{
			result[static_cast<std::size_t>(track.Line)].push_back(track);
		}
	}
	CHECK(std::none_of(result.begin(), result.end(), [](const std::vector<RailTrack>& line) { return line.empty(); }));
	return result;
}
}

TEST_CASE("TC#166 노반은 양 끝과 굽이의 앞뒤가 평평하고 굽이 앞뒤에 곧은 칸이 있다")
{
	ForEveryRail([](const RoadLayout& layout) {
		const std::vector<RoadSlice>& slices = layout.Slices;
		CHECK(slices.front().Travel == Direction::Back && slices.front().X == TileMeters / 2.0);
		const auto isFlat = [&](std::size_t index) { return layout.Levels[index] == layout.Levels[index + 1]; };
		CHECK(isFlat(0) && isFlat(slices.size() - 1));
		for (std::size_t index = 1; index < slices.size(); ++index)
		{
			if (slices[index].Travel == slices[index - 1].Travel)
			{
				continue;
			}
			const std::size_t width = static_cast<std::size_t>(layout.WidthTiles);
			CHECK(index > width);
			for (std::size_t near = index - width - 1; near <= index; ++near)
			{
				CHECK(isFlat(near));
			}
		}
	});
	CHECK(RailSlices(90.0, 60.0, 2).back().Travel == Direction::Right);
	CHECK(RailSlices(90.0, -60.0, 2).back().Travel == Direction::Left);
	CHECK(RailSlices(0.0, 60.0, 2).back().Travel == Direction::Right);
	CHECK(RailSlices(90.0, 5.0, 2).size() == 11);
}

TEST_CASE("TC#167 선로는 노반의 처음부터 끝까지 같은 자리와 방향으로 이어진다")
{
	ForEveryRail([](const RoadLayout& layout) {
		const std::vector<std::vector<RailTrack>> lines = LinesOf(layout);
		for (std::size_t line = 0; line < lines.size(); ++line)
		{
			if (lines[line].empty())
			{
				return;
			}
			const double offset = lines.size() == 1 ? 0.0 : (line == 0 ? -4.0 : 4.0);
			const double half = layout.WidthTiles * TileMeters / 2.0;
			const RoadSlice& last = layout.Slices.back();
			const Vector ahead = Heading(last.Travel);
			CHECK(Distance(lines[line].front().Points.front().At, {0.0, half + offset, static_cast<double>(layout.Levels.front())}) < 1e-6);
			CHECK(Distance(lines[line].back().Points.back().At, {last.X + ahead.X * 4.0 - ahead.Y * offset, last.Y + ahead.Y * 4.0 + ahead.X * offset, static_cast<double>(layout.Levels.back())}) < 1e-6);
			for (std::size_t index = 0; index < lines[line].size(); ++index)
			{
				const RailTrack& track = lines[line][index];
				CHECK(track.Points.size() >= 2 && track.Length > 0.0 && track.Length <= LongestTrack);
				const std::vector<Sample> samples = Samples(track);
				double length = 0.0;
				for (std::size_t step = 1; step < samples.size(); ++step)
				{
					length += Distance(samples[step - 1].At, samples[step].At);
				}
				CHECK(std::abs(length - track.Length) < 0.2);
				if (index > 0)
				{
					const RailPoint& before = lines[line][index - 1].Points.back();
					const RailPoint& after = track.Points.front();
					CHECK(Distance(before.At, after.At) < 1e-6);
					const double sizes = Distance(before.Arrive, {}) * Distance(after.Leave, {});
					CHECK(std::abs((before.Arrive.X * after.Leave.X + before.Arrive.Y * after.Leave.Y + before.Arrive.Z * after.Leave.Z) / sizes - 1.0) < 1e-6);
				}
			}
		}
	});
}

TEST_CASE("TC#168 선로는 노반 위에 놓이고 게임이 허락하는 굽이와 기울기를 지킨다")
{
	ForEveryRail([](const RoadLayout& layout) {
		for (const RailTrack& track : RailTracks(layout))
		{
			for (const Sample& sample : Samples(track))
			{
				const double flat = std::hypot(sample.First.X, sample.First.Y);
				CHECK(std::abs(sample.First.Z) / flat <= SteepestGrade);
				const double turn = std::abs(sample.First.X * sample.Second.Y - sample.First.Y * sample.Second.X);
				CHECK(turn < 1e-9 || flat * flat * flat / turn >= TightestBend);
				const auto surface = SurfaceAt(layout, sample.At.X, sample.At.Y);
				CHECK(surface.has_value() && std::abs(*surface - sample.At.Z) <= 0.2);
				for (const double side : {-TrackHalfWidth, TrackHalfWidth})
				{
					CHECK(SurfaceAt(layout, sample.At.X - sample.First.Y / flat * side, sample.At.Y + sample.First.X / flat * side).has_value());
				}
			}
		}
	});
}

TEST_CASE("TC#169 복선의 두 선로는 8 m 떨어져 나란히 간다")
{
	ForEveryRail([](const RoadLayout& layout) {
		const std::vector<std::vector<RailTrack>> lines = LinesOf(layout);
		if (lines.size() < 2)
		{
			return;
		}
		std::vector<Sample> others;
		for (const RailTrack& track : lines[1])
		{
			const std::vector<Sample> samples = Samples(track);
			others.insert(others.end(), samples.begin(), samples.end());
		}
		for (const RailTrack& track : lines[0])
		{
			for (const Sample& sample : Samples(track))
			{
				double nearest = 1e9;
				for (const Sample& other : others)
				{
					nearest = std::min(nearest, std::hypot(sample.At.X - other.At.X, sample.At.Y - other.At.Y));
				}
				CHECK(nearest >= 7.9);
			}
		}
	});
}

TEST_CASE("TC#170 철도의 재료는 노반과 토막마다 길이를 반올림한 선로의 합이다")
{
	constexpr ItemId Rail = 900;
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	catalog.Cost[SlotOf(0, Part::Floor)] = {{1, 5}};
	catalog.Cost[SlotOf(0, Part::RailTrack)] = {{Rail, 2}};
	catalog.RailMetersPerCost = 12.0;
	const auto costOf = [&](double forward, bool isDouble) {
		const int width = BedOf({isDouble, false}).WidthTiles;
		RoadLayout layout{width, RailSlices(forward, 0.0, width), {}};
		layout.Levels.assign(layout.Slices.size() + 1, 0);
		const auto made = MakeRail(layout, {isDouble, false}, catalog);
		CHECK(std::holds_alternative<Plan>(made));
		return std::holds_alternative<Plan>(made) ? TotalCost(std::get<Plan>(made), catalog, 0) : std::vector<ItemAmount>();
	};
	const auto amount = [](const std::vector<ItemAmount>& cost, ItemId item) {
		const auto found = std::find_if(cost.begin(), cost.end(), [&](const ItemAmount& one) { return one.Item == item; });
		return found == cost.end() ? 0 : found->Amount;
	};
	CHECK(amount(costOf(8.0, false), 1) == 2 * 5 && amount(costOf(8.0, false), Rail) == 1 * 2);
	CHECK(amount(costOf(40.0, false), Rail) == 3 * 2);
	CHECK(amount(costOf(80.0, false), Rail) == 7 * 2);
	CHECK(amount(costOf(96.0, false), Rail) == 8 * 2);
	CHECK(amount(costOf(104.0, false), Rail) == 9 * 2);
	CHECK(amount(costOf(96.0, true), 1) == 12 * 3 * 5 && amount(costOf(96.0, true), Rail) == 16 * 2);
}

TEST_CASE("TC#171 선로나 노반 부품을 해제하지 않았으면 해제할 부품을 알린다")
{
	RoadLayout layout{2, RailSlices(40.0, 0.0, 2), {0, 0, 1, 1, 1, 1}};
	for (const auto& [part, asphalt] : {std::pair{Part::RailTrack, false}, std::pair{Part::Floor, false}, std::pair{Part::RoadRamp, false}, std::pair{Part::AsphaltFloor, true}, std::pair{Part::AsphaltRamp, true}})
	{
		Catalog catalog;
		std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
		CHECK(std::holds_alternative<Plan>(MakeRail(layout, {false, asphalt}, catalog)));
		catalog.Unlocked[SlotOf(0, part)] = false;
		const auto made = MakeRail(layout, {false, asphalt}, catalog);
		CHECK(std::holds_alternative<Locked>(made) && std::get<Locked>(made).Missing == decltype(Locked::Missing)(part));
	}
}

TEST_CASE("TC#194 기존 선로를 이으면 첫 오르막까지는 노반이 땅에 0.3 m 까지 묻혀도 높이를 맞춘다")
{
	const auto start = [](double forward, double right, const std::vector<double>& ground) {
		const std::vector<RoadSlice> slices = RailSlices(forward, right, 2);
		std::vector<double> all(slices.size(), 0.0);
		std::copy(ground.begin(), ground.end(), all.begin());
		std::vector<double> least = GroundFromRail(slices, all);
		return RoadLevels(slices, least, 1, true).front();
	};
	CHECK(start(40.0, 0.0, {0.3, 0.3}) == 0 && start(40.0, 0.0, {0.15, 0.15}) == 0);
	CHECK(start(40.0, 0.0, {0.31}) == 1 && start(40.0, 0.0, {0.0, 0.31}) == 1);
	CHECK(start(40.0, 0.0, {0.0, 0.0, 0.7}) == 0);

	const std::vector<RoadSlice> bend = RailSlices(24.0, 40.0, 2);
	const auto flat = std::find_if(bend.begin(), bend.end(), [](const RoadSlice& slice) { return !slice.Flat; });
	CHECK(flat - bend.begin() >= 3);
	CHECK(start(24.0, 40.0, std::vector<double>(bend.size(), 0.0)) == 0);
	CHECK(start(24.0, 40.0, std::vector<double>(bend.size(), 0.3)) == 0);
	CHECK(start(24.0, 40.0, {0.0, 0.0, 0.31}) == 1);

	const std::vector<double> kept = GroundFromRail(RailSlices(40.0, 0.0, 2), std::vector<double>(5, 0.1));
	CHECK(std::abs(kept.back() - 0.3) < 1e-9);
	CHECK(std::abs(GroundFromRail(RailSlices(40.0, 0.0, 2), std::vector<double>(5, -2.0)).front() + 1.8) < 1e-9);
}

TEST_CASE("TC#255 고리는 오른쪽 선로의 끝에서 떠나 왼쪽 선로의 끝으로 돌아온다")
{
	const RoadLayout layout = LoopLayout();
	const std::vector<RailTrack> tracks = LoopTracks();
	CHECK(layout.Slices.size() == 6 && layout.WidthTiles == 5);
	CHECK(tracks.size() == 2);
	if (tracks.empty())
	{
		return;
	}
	const double middle = layout.WidthTiles * TileMeters / 2.0;
	const RailPoint& start = tracks.front().Points.front();
	const RailPoint& end = tracks.back().Points.back();
	CHECK(Distance(start.At, {0.0, middle + 4.0, 0.0}) < 1e-6);
	CHECK(Distance(end.At, {0.0, middle - 4.0, 0.0}) < 1e-6);
	CHECK(start.Leave.X > 0.0 && std::abs(start.Leave.Y) < 1e-6);
	CHECK(end.Arrive.X < 0.0 && std::abs(end.Arrive.Y) < 1e-6);
	for (std::size_t index = 0; index + 1 < tracks.size(); ++index)
	{
		const RailPoint& last = tracks[index].Points.back();
		const RailPoint& first = tracks[index + 1].Points.front();
		CHECK(Distance(last.At, first.At) < 1e-6);
		CHECK((last.Arrive.X * first.Leave.X + last.Arrive.Y * first.Leave.Y) / (std::hypot(last.Arrive.X, last.Arrive.Y) * std::hypot(first.Leave.X, first.Leave.Y)) > 0.9999);
	}
}

TEST_CASE("TC#255 고리의 굽이는 게임이 허락하는 반지름이고 노반 안에 있다")
{
	constexpr double Inset = 2.5;
	const RoadLayout layout = LoopLayout();
	CHECK(!LoopTracks().empty());
	for (const RailTrack& track : LoopTracks())
	{
		CHECK(track.Length > 0.0 && track.Length <= LongestTrack);
		double walked = 0.0;
		const std::vector<Sample> samples = Samples(track);
		for (std::size_t index = 0; index < samples.size(); ++index)
		{
			const Sample& sample = samples[index];
			walked += index > 0 ? Distance(samples[index - 1].At, sample.At) : 0.0;
			const double flat = std::hypot(sample.First.X, sample.First.Y);
			const double turn = std::abs(sample.First.X * sample.Second.Y - sample.First.Y * sample.Second.X);
			CHECK(turn > 0.0 && flat * flat * flat / turn >= TightestBend);
			CHECK(sample.At.Z == 0.0 && sample.First.Z == 0.0);
			for (const double side : {-Inset, Inset})
			{
				CHECK(SurfaceAt(layout, sample.At.X - sample.First.Y / flat * side, sample.At.Y + sample.First.X / flat * side) == 0.0);
			}
		}
		CHECK(std::abs(walked - track.Length) < 0.1);
	}
}

TEST_CASE("TC#256 고리의 재료는 바닥 30칸과 선로의 합이다")
{
	constexpr ItemId Slab = 91;
	constexpr ItemId Rail = 92;
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	catalog.Cost[SlotOf(0, Part::Floor)] = {{Slab, 1}};
	catalog.Cost[SlotOf(0, Part::RailTrack)] = {{Rail, 1}};
	catalog.RailMetersPerCost = 1.0;
	RailRequest request;
	request.Loop = true;
	request.Double = true;
	request.Design = 1;
	request.SignalTiles = 12;
	const auto made = MakeLoop(request, catalog);
	CHECK(std::holds_alternative<Plan>(made));
	const Plan& plan = std::get<Plan>(made);
	CHECK(plan.Placements.size() == 30);
	CHECK(plan.Signals.empty() && plan.Beams.empty());
	double length = 0.0;
	for (const RailTrack& track : plan.Tracks)
	{
		length += track.Length;
	}
	int slabs = 0;
	int rails = 0;
	for (const auto& [item, amount] : TotalCost(plan, catalog, 0))
	{
		slabs += item == Slab ? static_cast<int>(amount) : 0;
		rails += item == Rail ? static_cast<int>(amount) : 0;
	}
	CHECK(slabs == 30);
	CHECK(length > 100.0 && std::abs(rails - length) <= 2.0);
}

TEST_CASE("TC#256 고리에 쓸 부품을 해제하지 않았으면 그 부품을 알린다")
{
	for (const Part part : {Part::RailTrack, Part::Floor, Part::AsphaltFloor})
	{
		Catalog catalog;
		std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
		catalog.Unlocked[SlotOf(0, part)] = false;
		RailRequest request;
		request.Loop = true;
		request.Asphalt = part == Part::AsphaltFloor;
		const auto made = MakeLoop(request, catalog);
		CHECK(std::holds_alternative<Locked>(made) && std::get<Part>(std::get<Locked>(made).Missing) == part);
	}
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
