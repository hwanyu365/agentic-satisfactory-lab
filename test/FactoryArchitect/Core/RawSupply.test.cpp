#include "PlanChecks.h"
#include "RawSupply.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <variant>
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

double MostOf(const PlanResult& result)
{
	const Plan* plan = std::get_if<Plan>(&result);
	return plan != nullptr ? plan->MaxPerMinute : 0.0;
}

TEST_CASE("TC#385 a feeder is the smallest factory that makes enough")
{
	const Catalog catalog = FullCatalog();
	for (const Product item : AllFactoryProducts())
	{
		for (const bool building : {true, false})
		{
			Request user{Product::IronPlate, 60.0, building};
			user.Style = 1;
			user.Shape = 2;
			user.Storeys = 2;
			user.Boosted = {RecipeKind::IronPlate};
			const double line = LineRateOf({item}, catalog).value();
			const std::int32_t most = MaxLinesOf({item});
			const std::int32_t storeys = building ? MaxStoreysOf({item}) : 1;
			for (std::int32_t lines = 1; lines <= most * storeys; ++lines)
			{
				for (const double part : {1.0, 0.6})
				{
					const double need = line * (lines - 1 + part);
					const Feeder feeder = FeederFor(item, need, user, catalog);
					const Request& made = feeder.Wanted;
					CHECK(feeder.Factories == 1);
					CHECK(made.Item == item && made.WithBuilding == building && made.Style == 1 && made.Shape == 2);
					CHECK(made.Boosted.empty());
					const PlanResult result = MakePlan(made, catalog, {});
					CHECK(std::holds_alternative<Plan>(result));
					CHECK(MostOf(result) >= need - 1e-6);
					CHECK(std::abs(MostOf(result) - made.PerMinute) < 1e-6);
					Request less = made;
					less.PerMinute -= line * made.Storeys;
					CHECK(less.PerMinute < need - 1e-6);
					CHECK(made.Storeys == 1 || line * most * (made.Storeys - 1) < need - 1e-6);
				}
			}
		}
	}
	Request user{Product::Motor, 5.0};
	user.Recipes = {RecipeKind::CastScrew};
	CHECK(FeederFor(Product::Screw, 10.0, user, catalog).Wanted.Recipes == user.Recipes);
}

TEST_CASE("TC#386 a feeder says how many factories it takes")
{
	Catalog catalog = FullCatalog();
	const double line = LineRateOf({Product::Screw}, catalog).value();
	const double most = line * MaxLinesOf({Product::Screw}) * MaxStoreysOf({Product::Screw});
	const Request user{Product::Rotor, 5.0};
	CHECK(FeederFor(Product::Screw, most, user, catalog).Factories == 1);
	const Feeder three = FeederFor(Product::Screw, most * 2.1, user, catalog);
	CHECK(three.Factories == 3);
	CHECK(std::abs(three.Wanted.PerMinute - most) < 1e-6);
	CHECK(three.Wanted.Storeys == MaxStoreysOf({Product::Screw}));

	catalog.Recipes[static_cast<std::size_t>(RecipeKind::Screw)].reset();
	const Feeder locked = FeederFor(Product::Screw, 42.0, user, catalog);
	CHECK(locked.Factories == 0);
	CHECK(locked.Wanted.Item == Product::Screw && locked.Wanted.PerMinute == 42.0);
}
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }

TEST_CASE("TC#451 a dock sends what it holds, or the one thing the inlet can use")
{
	const auto sends = [](const std::vector<std::size_t>& held, const std::vector<std::size_t>& wanted, std::size_t item) {
		const auto sent = DockItem(held, wanted);
		const std::size_t* found = std::get_if<std::size_t>(&sent);
		return found != nullptr && *found == item;
	};
	const auto fails = [](const std::vector<std::size_t>& held, const std::vector<std::size_t>& wanted, DockProblem problem) {
		const auto sent = DockItem(held, wanted);
		const DockProblem* found = std::get_if<DockProblem>(&sent);
		return found != nullptr && *found == problem;
	};
	CHECK(sends({7}, {7}, 7));
	CHECK(sends({7}, {3, 7}, 7));
	CHECK(sends({7}, {}, 7));
	CHECK(sends({7}, {3}, 7));
	CHECK(sends({}, {3}, 3));
	CHECK(fails({7, 3}, {3}, DockProblem::Mixed));
	CHECK(fails({}, {3, 7}, DockProblem::SeveralWanted));
	CHECK(fails({}, {}, DockProblem::NothingWanted));
}

TEST_CASE("TC#452 the belt from a dock follows what the inlet needs")
{
	const LinkGrades slow = DockGrades(45.0, Unlocked(1, 4));
	CHECK(slow.Belt == 0);
	CHECK(std::abs(slow.PerMinute - 45.0) < 1e-6);
	CHECK(slow.Missing == 0.0);
	const LinkGrades middle = DockGrades(200.0, Unlocked(1, 4));
	CHECK(middle.Belt == 2);
	const LinkGrades over = DockGrades(500.0, Unlocked(1, 3));
	CHECK(over.Belt == 2);
	CHECK(std::abs(over.PerMinute - 270.0) < 1e-6);
	CHECK(std::abs(over.Missing - 230.0) < 1e-6);
	const LinkGrades unknown = DockGrades(std::nullopt, Unlocked(1, 3));
	CHECK(unknown.Belt == 2);
	CHECK(std::abs(unknown.PerMinute - 270.0) < 1e-6);
	CHECK(unknown.Missing == 0.0);
}
