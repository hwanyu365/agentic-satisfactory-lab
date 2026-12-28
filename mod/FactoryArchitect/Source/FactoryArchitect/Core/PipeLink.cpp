#include "PipeLink.h"

#include <algorithm>

namespace FactoryArchitect
{
double LiftShort(const std::vector<PipeSource>& sources, const LinkRoute& route, double top)
{
	if (sources.empty())
	{
		return 0.0;
	}
	double reach = sources.front().Z + sources.front().Lift;
	for (const PipeSource& source : sources)
	{
		reach = std::max(reach, source.Z + source.Lift);
	}
	for (const Vector& joint : route.Joints)
	{
		top = std::max(top, joint.Z);
	}
	return std::max(0.0, top - reach);
}

PipeFlow FlowThrough(double given, std::optional<double> need, double limit)
{
	const double sent = std::min(given, limit);
	const double wanted = need.value_or(sent);
	return {sent, std::max(0.0, wanted - sent), std::max(0.0, sent - wanted)};
}

std::vector<ItemAmount> PipeCost(const LinkRoute& route, std::int32_t poles, const Catalog& catalog)
{
	std::int32_t units = 0;
	for (const LinkBelt& pipe : BeltsOf(route))
	{
		units += RoundedUnits(pipe.Meters, catalog.PipeMetersPerCost);
	}
	std::vector<ItemAmount> total;
	AddCost(total, catalog.Cost[SlotOf(0, Part::Pipe)], units);
	AddCost(total, catalog.PipePoleCost, poles);
	return total;
}
}
