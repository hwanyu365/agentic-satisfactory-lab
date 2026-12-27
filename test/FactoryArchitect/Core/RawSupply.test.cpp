#include "PlanChecks.h"
#include "RawSupply.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

using namespace FactoryArchitect;
using namespace PlanChecks;

namespace
{
constexpr double Impure = 0.5;
constexpr double Normal = 1.0;
constexpr double Pure = 2.0;

const std::vector<double> MinerRates{60.0, 120.0, 240.0};
const std::vector<double> BeltRates{60.0, 120.0, 270.0, 480.0, 780.0, 1200.0};

Catalog Unlocked(std::size_t miners, std::size_t belts)
{
	Catalog catalog = FullCatalog();
	catalog.BeltPerMinute = BeltRates.front();
	catalog.FasterBelts.clear();
	for (std::size_t grade = 1; grade < BeltRates.size(); ++grade)
	{
		catalog.FasterBelts.push_back({grade < belts, BeltRates[grade], {}, {}});
	}
	catalog.Miners.clear();
	for (std::size_t grade = 0; grade < MinerRates.size(); ++grade)
	{
		catalog.Miners.push_back({grade < miners, MinerRates[grade]});
	}
	return catalog;
}

void Expect(const std::optional<NodeSupply>& supply, std::int32_t nodes, std::size_t miner, std::size_t belt)
{
	CHECK(supply.has_value());
	if (supply)
	{
		CHECK(supply->Nodes == nodes);
		CHECK(supply->Miner == miner);
		CHECK(supply->Belt == belt);
	}
}

TEST_CASE("TC#283 supply takes the fewest nodes and the slowest grades")
{
	Expect(SupplyFrom(200.0, Normal, Unlocked(2, 2)), 2, 1, 1);
	Expect(SupplyFrom(300.0, Pure, Unlocked(3, 3)), 2, 1, 2);
	Expect(SupplyFrom(30.0, Normal, Unlocked(3, 6)), 1, 0, 0);
	Expect(SupplyFrom(60.0, Normal, Unlocked(1, 1)), 1, 0, 0);
	Expect(SupplyFrom(60.0, Impure, Unlocked(1, 1)), 2, 0, 0);
	Expect(SupplyFrom(60.5, Normal, Unlocked(1, 1)), 2, 0, 0);
	Expect(SupplyFrom(480.0, Pure, Unlocked(3, 6)), 1, 2, 3);
	Expect(SupplyFrom(90.0, Impure, Unlocked(3, 6)), 1, 2, 1);
	// 셋으로 나눈 양을 다시 더하면 정확히 떨어지지 않는다.
	Expect(SupplyFrom(0.1 * 3.0 * 200.0, Normal, Unlocked(1, 1)), 1, 0, 0);
}

TEST_CASE("TC#284 one node fewer or one grade slower falls short")
{
	for (std::size_t miners = 1; miners <= MinerRates.size(); ++miners)
	{
		for (std::size_t belts = 1; belts <= BeltRates.size(); ++belts)
		{
			const Catalog catalog = Unlocked(miners, belts);
			for (const double purity : {Impure, Normal, Pure})
			{
				const double most = std::min(MinerRates[miners - 1] * purity, BeltRates[belts - 1]);
				for (double perMinute = 7.5; perMinute < 2000.0; perMinute += 7.5)
				{
					const std::optional<NodeSupply> supply = SupplyFrom(perMinute, purity, catalog);
					CHECK(supply.has_value());
					if (!supply)
					{
						return;
					}
					CHECK(supply->Miner < miners);
					CHECK(supply->Belt < belts);
					const double each = perMinute / supply->Nodes;
					CHECK(MinerRates[supply->Miner] * purity >= each - 1e-6);
					CHECK(BeltRates[supply->Belt] >= each - 1e-6);
					CHECK(most * (supply->Nodes - 1) < perMinute);
					CHECK(supply->Miner == 0 || MinerRates[supply->Miner - 1] * purity < each);
					CHECK(supply->Belt == 0 || BeltRates[supply->Belt - 1] < each);
				}
			}
		}
	}
}

TEST_CASE("TC#285 supply needs an unlocked miner")
{
	CHECK(!SupplyFrom(100.0, Normal, Unlocked(0, 6)).has_value());
	Catalog none = Unlocked(0, 1);
	none.Miners.clear();
	CHECK(!SupplyFrom(100.0, Normal, none).has_value());
	CHECK(!SupplyFrom(0.0, Normal, Unlocked(3, 6)).has_value());
	CHECK(!SupplyFrom(100.0, 0.0, Unlocked(3, 6)).has_value());

	// 가운데 등급만 비어 있어도 건너뛴다.
	Catalog gap = Unlocked(3, 6);
	gap.Miners[1].Unlocked = false;
	gap.FasterBelts[0].Unlocked = false;
	Expect(SupplyFrom(100.0, Normal, gap), 1, 2, 2);
}
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }
