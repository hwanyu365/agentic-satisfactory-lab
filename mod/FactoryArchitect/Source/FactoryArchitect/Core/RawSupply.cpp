#include "RawSupply.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace FactoryArchitect
{
namespace
{
constexpr double Rounding = 1e-9;

struct Grade
{
	std::size_t Index = 0;
	double PerMinute = 0.0;
};

std::size_t SlowestFor(const std::vector<Grade>& grades, double perMinute)
{
	const auto found = std::find_if(grades.begin(), grades.end(), [&](const Grade& grade) { return grade.PerMinute >= perMinute * (1.0 - Rounding); });
	return found != grades.end() ? found->Index : grades.back().Index;
}
}

std::optional<NodeSupply> SupplyFrom(double perMinute, double purity, const Catalog& catalog)
{
	std::vector<Grade> miners;
	for (std::size_t index = 0; index < catalog.Miners.size(); ++index)
	{
		if (catalog.Miners[index].Unlocked)
		{
			miners.push_back({index, catalog.Miners[index].PerMinute * purity});
		}
	}
	if (perMinute <= 0.0 || purity <= 0.0 || miners.empty())
	{
		return std::nullopt;
	}
	std::vector<Grade> belts{{0, catalog.BeltPerMinute}};
	for (std::size_t index = 0; index < catalog.FasterBelts.size(); ++index)
	{
		if (catalog.FasterBelts[index].Unlocked)
		{
			belts.push_back({index + 1, catalog.FasterBelts[index].PerMinute});
		}
	}
	const double most = std::min(miners.back().PerMinute, belts.back().PerMinute);
	const std::int32_t nodes = std::max(1, static_cast<std::int32_t>(std::ceil(perMinute / most * (1.0 - Rounding))));
	const double each = perMinute / nodes;
	return NodeSupply{nodes, SlowestFor(miners, each), SlowestFor(belts, each)};
}
}
