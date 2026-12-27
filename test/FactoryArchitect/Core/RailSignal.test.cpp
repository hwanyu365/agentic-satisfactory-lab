#include "RailSignal.h"
#include "TestRunner.h"
#include "WayDesign.h"

#include <algorithm>
#include <cmath>
#include <string_view>

using namespace FactoryArchitect;

namespace
{
constexpr std::int32_t Width = 3;
constexpr double LineOffset = 4.0;
constexpr ItemId Pipe = 77;

Catalog Everything()
{
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	catalog.Cost[SlotOf(0, Part::RailSignal)] = {{Pipe, 2}};
	return catalog;
}

RoadLayout LayoutOf(double forward, double right, bool isHilly = false)
{
	RoadLayout layout{Width, RailSlices(forward, right, Width), {}};
	std::vector<double> ground;
	for (std::size_t index = 0; index < layout.Slices.size(); ++index)
	{
		ground.push_back(isHilly ? 5.0 * std::sin(0.6 * static_cast<double>(index)) : 0.0);
	}
	layout.Levels = RoadLevels(layout.Slices, ground, 1);
	return layout;
}

Plan PlanOf(const RoadLayout& layout, std::int32_t tiles, std::optional<double> since = {}, std::size_t design = 0, const Catalog& catalog = Everything())
{
	const auto made = MakeRail(layout, {layout.WidthTiles == Width, false, design, tiles}, catalog, since);
	CHECK(std::holds_alternative<Plan>(made));
	return std::holds_alternative<Plan>(made) ? std::get<Plan>(made) : Plan();
}

Vector Ahead(Direction direction)
{
	switch (direction)
	{
	case Direction::Back: return {1.0, 0.0, 0.0};
	case Direction::Front: return {-1.0, 0.0, 0.0};
	case Direction::Right: return {0.0, 1.0, 0.0};
	default: return {0.0, -1.0, 0.0};
	}
}

bool IsNear(const Vector& a, const Vector& b) { return std::abs(a.X - b.X) < 1e-6 && std::abs(a.Y - b.Y) < 1e-6 && std::abs(a.Z - b.Z) < 1e-6; }

// 칸 경계의 가운데.
Vector BoundAt(const RoadLayout& layout, std::size_t bound)
{
	const RoadSlice& slice = layout.Slices[std::min(bound, layout.Slices.size() - 1)];
	const Vector way = Ahead(slice.Travel);
	const double along = bound < layout.Slices.size() ? -TileMeters / 2.0 : TileMeters / 2.0;
	return {slice.X + way.X * along, slice.Y + way.Y * along, static_cast<double>(layout.Levels[bound])};
}

// 신호마다 선 칸 경계. 두 선로의 신호가 짝이 맞지 않으면 실패한다.
std::vector<std::size_t> BoundsOf(const RoadLayout& layout, const Plan& plan)
{
	std::vector<std::size_t> right;
	std::vector<std::size_t> left;
	for (const SignalPost& post : plan.Signals)
	{
		for (std::size_t bound = 0; bound < layout.Slices.size(); ++bound)
		{
			const Vector middle = BoundAt(layout, bound);
			const Vector way = Ahead(layout.Slices[bound].Travel);
			for (const double side : {-LineOffset, LineOffset})
			{
				if (IsNear(post.At, {middle.X - way.Y * side, middle.Y + way.X * side, middle.Z}))
				{
					(side > 0.0 ? right : left).push_back(bound);
				}
			}
		}
	}
	std::sort(right.begin(), right.end());
	std::sort(left.begin(), left.end());
	CHECK(right == left);
	CHECK(right.size() + left.size() == plan.Signals.size());
	return right;
}

// 굽이와 그에 닿은 경계.
bool IsBend(const RoadLayout& layout, std::size_t bound)
{
	for (std::size_t slice = 1; slice < layout.Slices.size(); ++slice)
	{
		if (layout.Slices[slice].Travel != layout.Slices[slice - 1].Travel)
		{
			return bound + Width + 1 >= slice && bound <= slice + 1;
		}
	}
	return false;
}
}

TEST_CASE("TC#248 신호는 두 선로의 이음매에 마주 서고 달리는 방향을 향한다")
{
	for (const std::int32_t tiles : {12, 24})
	{
		for (const double forward : {40.0, 96.0, 104.0, 200.0, 300.0, 480.0})
		{
			for (const double right : {-150.0, 0.0, 150.0})
			{
				for (const bool isHilly : {false, true})
				{
					const RoadLayout layout = LayoutOf(forward, right, isHilly);
					const Plan plan = PlanOf(layout, tiles);
					const std::vector<std::size_t> bounds = BoundsOf(layout, plan);
					if (right == 0.0)
					{
						CHECK(bounds.size() == (layout.Slices.size() - 1) / static_cast<std::size_t>(tiles));
						for (std::size_t index = 0; index < bounds.size(); ++index)
						{
							CHECK(bounds[index] == (index + 1) * static_cast<std::size_t>(tiles));
						}
					}
					for (const SignalPost& post : plan.Signals)
					{
						CHECK(post.Track > 0 && post.Track < plan.Tracks.size());
						if (post.Track == 0 || post.Track >= plan.Tracks.size())
						{
							continue;
						}
						const RailTrack& after = plan.Tracks[post.Track];
						const RailTrack& before = plan.Tracks[post.Track - 1];
						CHECK(after.Line == before.Line && post.Ahead == (after.Line == 1));
						CHECK(IsNear(after.Points.front().At, post.At) && IsNear(before.Points.back().At, post.At));
						const Vector way = Ahead(post.Facing);
						CHECK(IsNear(post.Foot, {post.At.X - way.Y * 4.5, post.At.Y + way.X * 4.5, post.At.Z}));
						const Vector& leave = after.Points.front().Leave;
						CHECK((way.X * leave.X + way.Y * leave.Y > 0.0) == post.Ahead);
						CHECK(std::abs(way.X * leave.Y - way.Y * leave.X) < 1e-6);
					}
				}
			}
		}
	}
}

TEST_CASE("TC#249 굽이에 걸리면 그 앞의 곧은 자리에, 없으면 그다음 곧은 자리에 세운다")
{
	int moved = 0;
	int late = 0;
	for (const std::size_t tiles : {std::size_t{4}, std::size_t{12}})
	{
		for (double forward = 24.0; forward <= 240.0; forward += 8.0)
		{
			for (const double right : {-200.0, 200.0})
			{
				const RoadLayout layout = LayoutOf(forward, right);
				const std::vector<std::size_t> bounds = BoundsOf(layout, PlanOf(layout, static_cast<std::int32_t>(tiles)));
				std::size_t last = 0;
				for (const std::size_t bound : bounds)
				{
					CHECK(!IsBend(layout, bound));
					late += bound > last + tiles ? 1 : 0;
					for (std::size_t skipped = last + 1; skipped < bound && bound > last + tiles; ++skipped)
					{
						CHECK(IsBend(layout, skipped));
					}
					for (std::size_t skipped = bound + 1; skipped <= last + tiles; ++skipped)
					{
						CHECK(IsBend(layout, skipped));
						++moved;
					}
					last = bound;
				}
				CHECK(layout.Slices.size() <= last + tiles + 1 || IsBend(layout, last + tiles));
			}
		}
	}
	CHECK(moved > 0 && late > 0);
}

TEST_CASE("TC#250 이어 지으면 앞 구간의 마지막 신호부터 간격을 센다")
{
	const RoadLayout layout = LayoutOf(400.0, 0.0);
	const auto first = [&](std::optional<double> since) {
		const std::vector<std::size_t> bounds = BoundsOf(layout, PlanOf(layout, 12, since));
		for (std::size_t index = 1; index < bounds.size(); ++index)
		{
			CHECK(bounds[index] == bounds[index - 1] + 12);
		}
		CHECK(!bounds.empty());
		return bounds.empty() ? std::size_t{1000} : bounds.front();
	};
	CHECK(first(std::nullopt) == 12);
	CHECK(first(0.0) == 12);
	CHECK(first(8.0) == 11);
	CHECK(first(40.0) == 7);
	CHECK(first(44.0) == 6);
	CHECK(first(88.0) == 1);
	CHECK(first(96.0) == 0);
	CHECK(first(500.0) == 0);
	const Plan plan = PlanOf(layout, 12, 96.0);
	CHECK(std::count_if(plan.Signals.begin(), plan.Signals.end(), [&](const SignalPost& post) { return post.Track == 0 || plan.Tracks[post.Track].Line != plan.Tracks[post.Track - 1].Line; }) == 2);
	const RoadLayout brief = LayoutOf(40.0, 0.0);
	CHECK(PlanOf(brief, 12, 40.0).Signals.empty());
	CHECK(PlanOf(brief, 12, 96.0).Signals.size() == 2);
}

TEST_CASE("TC#251 신호를 고르지 않았거나 단선이면 선로와 재료가 그대로다")
{
	Catalog catalog = Everything();
	catalog.Cost[SlotOf(0, Part::RailTrack)] = {{5, 1}};
	const auto isSame = [&](const Plan& a, const Plan& b) {
		const auto points = [](const Plan& plan) {
			std::vector<Vector> all;
			for (const RailTrack& track : plan.Tracks)
			{
				all.push_back({static_cast<double>(track.Line), track.Length, 0.0});
				for (const RailPoint& point : track.Points)
				{
					all.insert(all.end(), {point.At, point.Arrive, point.Leave});
				}
			}
			return all;
		};
		const std::vector<Vector> left = points(a);
		const std::vector<Vector> right = points(b);
		const std::vector<ItemAmount> costA = TotalCost(a, catalog, 0);
		const std::vector<ItemAmount> costB = TotalCost(b, catalog, 0);
		return std::equal(left.begin(), left.end(), right.begin(), right.end(), IsNear) && std::equal(costA.begin(), costA.end(), costB.begin(), costB.end(), [](const ItemAmount& x, const ItemAmount& y) { return x.Item == y.Item && x.Amount == y.Amount; });
	};
	const RoadLayout pair = LayoutOf(300.0, 100.0);
	const Plan bare = PlanOf(pair, 0, 96.0, 0, catalog);
	Plan old = bare;
	old.Tracks = RailTracks(pair);
	CHECK(bare.Signals.empty() && !bare.SignalLocked && !bare.SignalBlocked && isSame(bare, old));
	RoadLayout single{2, RailSlices(300.0, 0.0, 2), {}};
	single.Levels.assign(single.Slices.size() + 1, 0);
	const Plan one = PlanOf(single, 12, 96.0, 0, catalog);
	CHECK(one.Signals.empty() && !one.SignalLocked && !one.SignalBlocked && isSame(one, PlanOf(single, 0, {}, 0, catalog)));
	CHECK(!isSame(bare, PlanOf(pair, 12, 96.0, 0, catalog)));
}

TEST_CASE("TC#252 신호가 차지하는 자리에 구조물이 없다")
{
	constexpr double Near = 0.9;
	constexpr double Far = 5.0;
	constexpr double HalfDepth = 1.2;
	for (std::size_t design = 0; design < WayDesigns().size(); ++design)
	{
		for (const double forward : {40.0, 104.0, 248.0, 400.0})
		{
			for (const double right : {0.0, 160.0})
			{
				const RoadLayout layout = LayoutOf(forward, right, true);
				const Plan plan = PlanOf(layout, 12, 96.0, design);
				CHECK(plan.SignalBlocked == plan.Signals.empty());
				for (const SignalPost& post : plan.Signals)
				{
					const Vector way = Ahead(post.Facing);
					const auto isInside = [&](const Vector& at) {
						const Vector gap{at.X - post.At.X, at.Y - post.At.Y, at.Z - post.At.Z};
						const double along = gap.X * way.X + gap.Y * way.Y;
						const double across = -gap.X * way.Y + gap.Y * way.X;
						return std::abs(along) < HalfDepth && across > Near && across < Far && gap.Z < SignalMeters;
					};
					for (const BeamLine& beam : plan.Beams)
					{
						for (int step = 0; step <= 200; ++step)
						{
							const double part = step / 200.0;
							CHECK(!isInside({std::lerp(beam.From.X, beam.To.X, part), std::lerp(beam.From.Y, beam.To.Y, part), std::lerp(beam.From.Z, beam.To.Z, part)}));
						}
					}
					const WayFrame frame = FrameOf(layout, design);
					for (const Placement& one : frame.Placements)
					{
						const bool isLamp = one.Kind == Part::StreetLight;
						const double along = std::abs((one.Position.X - post.At.X) * way.X + (one.Position.Y - post.At.Y) * way.Y);
						const double across = std::abs(-(one.Position.X - post.At.X) * way.Y + (one.Position.Y - post.At.Y) * way.X);
						CHECK(along > (isLamp ? 1.5 : TileMeters / 2.0) || across > TileMeters);
					}
				}
			}
		}
	}
	const RoadLayout layout = LayoutOf(400.0, 0.0);
	const auto count = [&](const wchar_t* name) {
		const auto found = std::find_if(WayDesigns().begin(), WayDesigns().end(), [&](const WayDesign& one) { return std::wstring_view(one.Name) == name; });
		return PlanOf(layout, 12, 96.0, static_cast<std::size_t>(found - WayDesigns().begin())).Signals.size();
	};
	CHECK(count(L"기본") == 10);
	CHECK(count(L"가로등 길") >= 10);
	CHECK(count(L"유리 지붕 길") == 0);
	CHECK(count(L"트러스 다리") == 2);
	CHECK(count(L"아치 길") >= 10);
	CHECK(count(L"사장교") >= 10);
}

TEST_CASE("TC#253 신호의 재료를 더하고 해제하지 않았으면 신호 없이 짓는다")
{
	const RoadLayout layout = LayoutOf(300.0, 0.0);
	Catalog catalog = Everything();
	const auto pipes = [&](const Plan& plan) {
		const std::vector<ItemAmount> cost = TotalCost(plan, catalog, 0);
		const auto found = std::find_if(cost.begin(), cost.end(), [](const ItemAmount& item) { return item.Item == Pipe; });
		return found == cost.end() ? 0 : found->Amount;
	};
	const Plan lit = PlanOf(layout, 12, {}, 0, catalog);
	CHECK(lit.Signals.size() == 6 && pipes(lit) == 12 && !lit.SignalLocked && !lit.SignalBlocked);
	for (const std::int32_t tiles : {12, 24})
	{
		CHECK(pipes(PlanOf(LayoutOf(96.0, 0.0), tiles, tiles * TileMeters, 0, catalog)) == 4);
	}
	catalog.Unlocked[SlotOf(0, Part::RailSignal)] = false;
	const Plan locked = PlanOf(layout, 12, {}, 0, catalog);
	CHECK(locked.Signals.empty() && pipes(locked) == 0 && locked.SignalLocked && !locked.SignalBlocked);
	CHECK(locked.Tracks.size() == PlanOf(layout, 0, {}, 0, catalog).Tracks.size());
	CHECK(!PlanOf(LayoutOf(40.0, 0.0), 12).SignalBlocked);
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }
