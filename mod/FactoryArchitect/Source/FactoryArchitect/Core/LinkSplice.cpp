#include "LinkSplice.h"

#include "LinkShare.h"

#include <algorithm>
#include <cmath>

namespace FactoryArchitect
{
namespace
{
constexpr double SpliceRounding = 1e-6;

std::variant<LinkRoute, LinkProblem> RouteFrom(const LinkSource& from, const LinkTarget& to)
{
	return std::visit([&](const auto& source) { return RouteLink(source, to); }, from);
}
}

std::vector<double> SpliceOffsets(double meters)
{
	std::vector<double> offsets;
	for (double offset = SpliceMargin; offset <= meters - SpliceMargin + SpliceRounding; offset += SpliceSpacing)
	{
		offsets.push_back(offset);
	}
	return offsets;
}

LinkOutlet SideOutlet(const LinkOutlet& line, double side)
{
	const double x = side > 0.0 ? -line.OutY : line.OutY;
	const double y = side > 0.0 ? line.OutX : -line.OutX;
	return {{line.At.X + x * SplitterPort, line.At.Y + y * SplitterPort, line.At.Z}, x, y};
}

LinkTarget SideInlet(const LinkOutlet& line, double side)
{
	const LinkOutlet port = SideOutlet(line, side);
	return {port.At, -port.OutX, -port.OutY};
}

std::vector<std::pair<std::size_t, std::size_t>> RankSplices(const std::vector<LinkSource>& from, const std::vector<LinkTarget>& to, std::size_t most)
{
	struct Pair
	{
		std::pair<std::size_t, std::size_t> Ends;
		double Meters = 0.0;
	};
	std::vector<Pair> pairs;
	for (std::size_t source = 0; source < from.size(); ++source)
	{
		for (std::size_t target = 0; target < to.size(); ++target)
		{
			const std::variant<LinkRoute, LinkProblem> routed = RouteFrom(from[source], to[target]);
			if (const LinkRoute* route = std::get_if<LinkRoute>(&routed))
			{
				double meters = 0.0;
				for (std::size_t joint = 1; joint < route->Joints.size(); ++joint)
				{
					meters += std::hypot(route->Joints[joint].X - route->Joints[joint - 1].X, route->Joints[joint].Y - route->Joints[joint - 1].Y);
				}
				pairs.push_back({{source, target}, meters});
			}
		}
	}
	std::stable_sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.Meters < b.Meters; });
	std::vector<std::pair<std::size_t, std::size_t>> ranked;
	for (std::size_t index = 0; index < std::min(most, pairs.size()); ++index)
	{
		ranked.push_back(pairs[index].Ends);
	}
	return ranked;
}

SpliceFlow FlowThrough(const SpliceLoad& load)
{
	const double reach = std::min(load.Made, load.FromRate);
	const double left = std::max(0.0, reach - load.Used);
	SpliceFlow flow;
	if (!load.Need)
	{
		flow.PerMinute = left > 0.0 ? left : reach;
		return flow;
	}
	const double comes = load.Had + left;
	flow.PerMinute = std::min(reach, std::max(0.0, std::min(*load.Need, load.IntoRate) - load.Had));
	flow.Missing = std::max(0.0, *load.Need - std::min(load.IntoRate, comes));
	flow.IsIntoSlow = flow.Missing > SpliceRounding && load.IntoRate < comes;
	flow.IsFromSlow = flow.Missing > SpliceRounding && !flow.IsIntoSlow && load.FromRate < load.Made;
	return flow;
}

std::int32_t SpliceUnits(double meters, double offset, double metersPerCost)
{
	const std::int32_t parts = RoundedUnits(offset - SpliceGap / 2.0, metersPerCost) + RoundedUnits(meters - offset - SpliceGap / 2.0, metersPerCost);
	return std::max(0, parts - RoundedUnits(meters, metersPerCost));
}
}
