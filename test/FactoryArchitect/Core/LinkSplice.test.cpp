#include "LinkShare.h"
#include "LinkSplice.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

using namespace FactoryArchitect;

namespace
{
bool Near(double a, double b) { return std::abs(a - b) < 1e-6; }

double LengthOf(const LinkSource& from, const LinkTarget& to)
{
	const auto routed = std::holds_alternative<Vector>(from) ? RouteLink(std::get<Vector>(from), to) : RouteLink(std::get<LinkOutlet>(from), to);
	const LinkRoute* route = std::get_if<LinkRoute>(&routed);
	double sum = 0.0;
	for (std::size_t joint = 1; route != nullptr && joint < route->Joints.size(); ++joint)
	{
		sum += std::hypot(route->Joints[joint].X - route->Joints[joint - 1].X, route->Joints[joint].Y - route->Joints[joint - 1].Y);
	}
	return route != nullptr ? sum : -1.0;
}
}

TEST_CASE("TC#415 a splitter fits only where the belt leaves room on both sides")
{
	CHECK(SpliceOffsets(5.9).empty());
	CHECK(SpliceOffsets(0.0).empty());
	for (const double meters : {6.0, 7.5, 24.0, 56.0})
	{
		const std::vector<double> offsets = SpliceOffsets(meters);
		CHECK(!offsets.empty());
		for (std::size_t index = 0; index < offsets.size(); ++index)
		{
			CHECK(offsets[index] >= SpliceMargin - 1e-9 && offsets[index] <= meters - SpliceMargin + 1e-9);
			CHECK(index == 0 || Near(offsets[index] - offsets[index - 1], SpliceSpacing));
		}
	}
	CHECK(SpliceOffsets(24.0).size() == 10);
}

TEST_CASE("TC#416 the side ports stand one meter off the belt")
{
	const LinkOutlet line{{10.0, 20.0, 3.0}, 1.0, 0.0};
	const LinkOutlet left = SideOutlet(line, 1.0);
	CHECK(Near(left.At.X, 10.0) && Near(left.At.Y, 20.0 + SplitterPort) && Near(left.At.Z, 3.0) && Near(left.OutX, 0.0) && Near(left.OutY, 1.0));
	const LinkOutlet right = SideOutlet(line, -1.0);
	CHECK(Near(right.At.Y, 20.0 - SplitterPort) && Near(right.OutY, -1.0));
	const LinkTarget into = SideInlet(line, 1.0);
	CHECK(Near(into.At.Y, 20.0 + SplitterPort) && Near(into.IntoX, 0.0) && Near(into.IntoY, -1.0));
}

TEST_CASE("TC#417 the shortest reachable pair comes first")
{
	const LinkOutlet line{{0.0, 0.0, 1.0}, 1.0, 0.0};
	const LinkOutlet later{{20.0, 0.0, 1.0}, 1.0, 0.0};
	const std::vector<LinkSource> from{SideOutlet(line, 1.0), SideOutlet(line, -1.0), SideOutlet(later, 1.0), SideOutlet(later, -1.0)};
	const std::vector<LinkTarget> to{{{45.0, 30.0, 1.0}, 1.0, 0.0}, {{45.0, 900.0, 1.0}, 1.0, 0.0}};
	const auto ranked = RankSplices(from, to, 100);
	CHECK(!ranked.empty() && ranked.front().first == 2);
	double last = 0.0;
	std::size_t reachable = 0;
	for (const LinkSource& one : from)
	{
		reachable += LengthOf(one, to[0]) > 0.0 ? 1 : 0;
	}
	CHECK(ranked.size() == reachable);
	for (const auto& [source, target] : ranked)
	{
		const double meters = LengthOf(from[source], to[target]);
		CHECK(target == 0 && meters >= last);
		last = meters;
	}
	CHECK(RankSplices(from, to, 1).size() == 1);
	CHECK(RankSplices({Vector{0.0, 0.0, 0.0}}, to, 100).size() == 1);
	CHECK(RankSplices({}, to, 100).empty());
}

TEST_CASE("TC#418 what is already joined counts against the new belt")
{
	SpliceLoad load{60.0, 20.0, 0.0, 30.0};
	SpliceFlow flow = FlowThrough(load);
	CHECK(Near(flow.PerMinute, 30.0) && Near(flow.Missing, 0.0));

	load.Used = 45.0;
	flow = FlowThrough(load);
	CHECK(Near(flow.PerMinute, 30.0) && Near(flow.Missing, 15.0) && !flow.IsFromSlow);

	load = {200.0, 50.0, 0.0, 30.0, 60.0};
	flow = FlowThrough(load);
	CHECK(Near(flow.Missing, 20.0) && flow.IsFromSlow && !flow.IsIntoSlow);

	load = {40.0, 0.0, 25.0, 50.0};
	flow = FlowThrough(load);
	CHECK(Near(flow.PerMinute, 25.0) && Near(flow.Missing, 0.0));

	load = {100.0, 0.0, 25.0, 90.0};
	load.IntoRate = 60.0;
	flow = FlowThrough(load);
	CHECK(Near(flow.PerMinute, 35.0) && Near(flow.Missing, 30.0) && flow.IsIntoSlow && !flow.IsFromSlow);

	load = {100.0, 30.0, 0.0, std::nullopt};
	flow = FlowThrough(load);
	CHECK(Near(flow.PerMinute, 70.0) && Near(flow.Missing, 0.0));
}

TEST_CASE("TC#419 cutting a belt never returns more than was paid")
{
	for (double meters = 6.0; meters <= 56.0; meters += 0.37)
	{
		for (const double offset : SpliceOffsets(meters))
		{
			const std::int32_t whole = RoundedUnits(meters, 2.0);
			const std::int32_t parts = RoundedUnits(offset - SpliceGap / 2.0, 2.0) + RoundedUnits(meters - offset - SpliceGap / 2.0, 2.0);
			const std::int32_t extra = SpliceUnits(meters, offset, 2.0);
			CHECK(extra >= 0 && whole + extra >= parts && extra <= 1);
		}
	}
}

TEST_CASE("TC#420 the next outlet joins a slanted belt from the side")
{
	const double alongX = 0.844;
	const double alongY = 0.5364;
	const LinkOutlet next{{0.0, -2.0, 0.0}, 1.0, 0.0};
	const LinkOutlet line{{22.0, 10.2, -1.4}, alongX, alongY};
	const auto routed = RouteLink(next, SideInlet(line, -1.0));
	const LinkRoute* route = std::get_if<LinkRoute>(&routed);
	CHECK(route != nullptr);
	if (route != nullptr)
	{
		CHECK(Near(route->Joints.front().X, 0.0) && Near(route->Joints.front().Y, -2.0));
		CHECK(Near(route->IntoX, -alongY) && Near(route->IntoY, alongX));
	}
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }
