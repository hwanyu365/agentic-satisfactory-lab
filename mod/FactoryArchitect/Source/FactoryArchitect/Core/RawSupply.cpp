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

double RateOf(const std::vector<Grade>& grades, std::size_t index)
{
	return std::find_if(grades.begin(), grades.end(), [&](const Grade& grade) { return grade.Index == index; })->PerMinute;
}

std::vector<Grade> MinersAt(double purity, const Catalog& catalog)
{
	std::vector<Grade> miners;
	for (std::size_t index = 0; index < catalog.Miners.size(); ++index)
	{
		if (catalog.Miners[index].Unlocked)
		{
			miners.push_back({index, catalog.Miners[index].PerMinute * purity});
		}
	}
	return miners;
}

std::vector<Grade> BeltsIn(const Catalog& catalog)
{
	std::vector<Grade> belts{{0, catalog.BeltPerMinute}};
	for (std::size_t index = 0; index < catalog.FasterBelts.size(); ++index)
	{
		if (catalog.FasterBelts[index].Unlocked)
		{
			belts.push_back({index + 1, catalog.FasterBelts[index].PerMinute});
		}
	}
	return belts;
}
}

std::optional<NodeSupply> SupplyFrom(double perMinute, double purity, const Catalog& catalog)
{
	const std::vector<Grade> miners = MinersAt(purity, catalog);
	if (perMinute <= 0.0 || purity <= 0.0 || miners.empty())
	{
		return std::nullopt;
	}
	const std::vector<Grade> belts = BeltsIn(catalog);
	const double most = std::min(miners.back().PerMinute, belts.back().PerMinute);
	const std::int32_t nodes = std::max(1, static_cast<std::int32_t>(std::ceil(perMinute / most * (1.0 - Rounding))));
	const double each = perMinute / nodes;
	return NodeSupply{nodes, SlowestFor(miners, each), SlowestFor(belts, each)};
}

std::size_t SlowestBelt(double perMinute, const Catalog& catalog) { return SlowestFor(BeltsIn(catalog), perMinute); }

std::optional<LinkGrades> GradesFor(std::optional<double> need, double purity, const Catalog& catalog)
{
	const std::vector<Grade> miners = MinersAt(purity, catalog);
	if (purity <= 0.0 || miners.empty())
	{
		return std::nullopt;
	}
	const std::vector<Grade> belts = BeltsIn(catalog);
	const double most = std::min(miners.back().PerMinute, belts.back().PerMinute);
	const double wanted = std::min(need.value_or(most), most);
	const std::size_t miner = SlowestFor(miners, wanted);
	const std::size_t belt = SlowestFor(belts, wanted);
	const double sent = std::min(RateOf(miners, miner), RateOf(belts, belt));
	return LinkGrades{miner, belt, sent, std::max(0.0, need.value_or(0.0) - sent)};
}

Feeder FeederFor(Product item, double perMinute, const Request& user, const Catalog& catalog)
{
	Request made = user;
	made.Item = item;
	made.Boosted.clear();
	made.MakesParts = false;
	made.InsideSteps = 0;
	return SizedFor(made, perMinute, catalog);
}

Feeder SizedFor(const Request& wanted, double perMinute, const Catalog& catalog)
{
	Feeder feeder{wanted};
	Request& made = feeder.Wanted;
	made.Storeys = 1;
	made.PerMinute = perMinute;
	const std::optional<double> line = LineRateOf(made, catalog);
	if (!line)
	{
		return feeder;
	}
	const auto timesOf = [](double need, double each) { return std::max(1, static_cast<std::int32_t>(std::ceil(need / each * (1.0 - Rounding)))); };
	const double storey = *line * MaxLinesOf(made);
	const std::int32_t storeys = HasStoreys(made) ? MaxStoreysOf(made) : 1;
	feeder.Factories = timesOf(perMinute, storey * storeys);
	const double each = std::min(perMinute, storey * storeys);
	made.Storeys = std::min(storeys, timesOf(each, storey));
	made.PerMinute = *line * made.Storeys * std::min(MaxLinesOf(made), timesOf(each, *line * made.Storeys));
	return feeder;
}

LinkGrades GradesFrom(double made, std::optional<double> need, const Catalog& catalog)
{
	const std::vector<Grade> belts = BeltsIn(catalog);
	const std::size_t belt = SlowestFor(belts, made);
	const double sent = std::min(made, RateOf(belts, belt));
	return {0, belt, sent, std::max(0.0, need.value_or(0.0) - sent)};
}

std::variant<std::size_t, DockProblem> DockItem(const std::vector<std::size_t>& held, const std::vector<std::size_t>& wanted)
{
	if (held.size() > 1)
	{
		return DockProblem::Mixed;
	}
	const std::vector<std::size_t>& known = held.empty() ? wanted : held;
	if (known.empty())
	{
		return DockProblem::NothingWanted;
	}
	if (known.size() > 1)
	{
		return DockProblem::SeveralWanted;
	}
	return known.front();
}

LinkGrades DockGrades(std::optional<double> need, const Catalog& catalog) { return GradesFrom(need.value_or(BeltsIn(catalog).back().PerMinute), need, catalog); }
}
