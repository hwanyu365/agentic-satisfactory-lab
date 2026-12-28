#include "PlanChecks.h"
#include "ProductionBoost.h"
#include "RecipeChoice.h"
#include "TestRunner.h"

#include <cmath>
#include <initializer_list>
#include <tuple>
#include <variant>

using namespace FactoryArchitect;
using namespace PlanChecks;

namespace
{
constexpr ItemId Shard = 8;

Catalog BoostCatalog()
{
	Catalog catalog = FullCatalog();
	catalog.BoostUnlocked = true;
	catalog.BoostItem = Shard;
	catalog.Boosts[Index(Part::Smelter)] = {1, 2.0, 4.0};
	catalog.Boosts[Index(Part::Constructor)] = {1, 2.0, 4.0};
	catalog.Boosts[Index(Part::Assembler)] = {2, 2.0, 4.0};
	catalog.Boosts[Index(Part::Foundry)] = {2, 2.0, 4.0};
	catalog.Boosts[Index(Part::Manufacturer)] = {4, 2.0, 4.0};
	catalog.Boosts[Index(Part::ParticleAccelerator)] = {4, 2.0, 4.0};
	catalog.Boosts[Index(Part::Blender)] = {4, 2.0, 4.0};
	catalog.Boosts[Index(Part::OilRefinery)] = {2, 2.0, 4.0};
	catalog.Boosts[Index(Part::QuantumEncoder)] = {4, 2.0, 4.0};
	catalog.Boosts[Index(Part::Converter)] = {2, 2.0, 4.0};
	return catalog;
}

std::vector<ItemAmount> Having(std::int32_t shards)
{
	std::vector<ItemAmount> items = Plenty();
	items.push_back({Shard, shards});
	return items;
}

Request Boosting(Product product, double perMinute, std::initializer_list<RecipeKind> steps)
{
	Request request{product, perMinute};
	for (const RecipeKind step : steps)
	{
		request = WithBoost(request, step, true);
	}
	return request;
}

Plan Planned(const Request& request, const Catalog& catalog, std::int32_t shards = 1000)
{
	const PlanResult result = MakePlan(request, catalog, Having(shards));
	CHECK(std::holds_alternative<Plan>(result));
	return std::holds_alternative<Plan>(result) ? std::get<Plan>(result) : Plan();
}

std::int32_t Priced(const Plan& plan, const Catalog& catalog)
{
	std::int32_t amount = 0;
	for (const ItemAmount& item : TotalCost(plan, catalog, 0))
	{
		amount += item.Item == Shard ? item.Amount : 0;
	}
	return amount;
}

double PowerOf(const Placement& machine, const Catalog& catalog)
{
	switch (machine.Kind)
	{
	case Part::Smelter: return catalog.SmelterMegawatts;
	case Part::Constructor: return catalog.ConstructorMegawatts;
	case Part::Foundry: return catalog.FoundryMegawatts;
	case Part::Manufacturer: return catalog.ManufacturerMegawatts;
	case Part::Blender: return catalog.BlenderMegawatts;
	case Part::OilRefinery: return catalog.RefineryMegawatts;
	case Part::ParticleAccelerator:
	case Part::QuantumEncoder:
	case Part::Converter: return catalog.Recipes[Index(*machine.Recipe)]->Megawatts;
	default: return catalog.AssemblerMegawatts;
	}
}

bool SamePlan(const Plan& a, const Plan& b)
{
	return a.Lines == b.Lines && Near(a.MaxPerMinute, b.MaxPerMinute) && Near(a.OrePerMinute, b.OrePerMinute) && Near(a.SecondOrePerMinute, b.SecondOrePerMinute) && Near(a.MaxMegawatts, b.MaxMegawatts) && a.Placements.size() == b.Placements.size() && a.Connections.size() == b.Connections.size() && a.Shards == b.Shards;
}
}

TEST_CASE("TC#275 켠 단계의 기계에만 소머슬룹이 들어가고 원료당 제품이 두 배가 된다")
{
	const Catalog catalog = BoostCatalog();
	for (std::size_t item = 0; item < ProductCount; ++item)
	{
		const Product product = static_cast<Product>(item);
		if (MakesPower(product))
		{
			continue;
		}
		const Request plain{product, 0.001};
		const Production production = ProductionOf(plain);
		const Plan before = Planned(plain, catalog);
		const std::vector<RecipeKind> steps = BoostStepsOf(plain, catalog);
		CHECK(!steps.empty() && steps.front() == RecipeOf(plain));
		Request all = plain;
		std::vector<Request> requests;
		for (const RecipeKind step : steps)
		{
			requests.push_back(WithBoost(plain, step, true));
			all = WithBoost(all, step, true);
		}
		requests.push_back(all);
		for (const Request& request : requests)
		{
			const Plan plan = Planned(request, catalog);
			std::int32_t shards = 0;
			double megawatts = 0.0;
			for (const Placement& one : plan.Placements)
			{
				const bool isMachine = one.Recipe && one.Kind != Part::Sign;
				const bool isOn = isMachine && IsBoosted(request, *one.Recipe);
				CHECK(one.Shards == (isOn ? catalog.Boosts[Index(one.Kind)].Shards : 0));
				shards += one.Shards;
				megawatts += isMachine ? PowerOf(one, catalog) * (isOn ? 4.0 : 1.0) : 0.0;
			}
			CHECK(plan.Boost == BoostState::Applied && shards > 0 && plan.Shards == shards && plan.MissingShards == 0);
			CHECK(Near(plan.MaxMegawatts, megawatts));
			CHECK(plan.MaxPerMinute <= catalog.BeltPerMinute + 1e-9 && plan.MaxPerMinute >= before.MaxPerMinute - 1e-9);
			const double yield = (plan.MaxPerMinute / plan.OrePerMinute) / (before.MaxPerMinute / before.OrePerMinute);
			if (production.Assemblies.empty() || IsBoosted(request, RecipeOf(plain)))
			{
				const double least = &request == &requests.back() && production.Assemblies.empty() ? std::pow(2.0, static_cast<double>(steps.size())) : 2.0;
				CHECK(production.Assemblies.empty() ? Near(yield, least) : yield >= least - 1e-9);
			}
			else
			{
				CHECK(yield > 1.0);
			}
		}
	}

	const Plan last = Planned(Boosting(Product::IronPlate, 40.0, {RecipeKind::IronPlate}), catalog);
	CHECK(last.Lines == 1 && Near(last.MaxPerMinute, 40.0) && Near(last.OrePerMinute, 30.0) && last.Shards == 1 && Near(last.MaxMegawatts, 20.0));
	const Plan first = Planned(Boosting(Product::IronPlate, 20.0, {RecipeKind::IronIngot}), catalog);
	CHECK(first.Lines == 1 && Near(first.MaxPerMinute, 20.0) && Near(first.OrePerMinute, 15.0) && first.Shards == 1);
	const Plan capped = Planned(Boosting(Product::Screw, 1.0, {RecipeKind::Screw}), catalog);
	CHECK(Near(capped.MaxPerMinute, 60.0) && Near(capped.OrePerMinute, 7.5));
}

TEST_CASE("TC#276 줄 수와 재료가 증폭한 한 줄의 양을 따른다")
{
	const Catalog catalog = BoostCatalog();
	const std::tuple<Product, RecipeKind, std::int32_t> cases[] = {{Product::IronPlate, RecipeKind::IronPlate, 1}, {Product::Rotor, RecipeKind::Rotor, 2}, {Product::SteelBeam, RecipeKind::SteelIngot, 2}};
	for (const auto& [product, step, each] : cases)
	{
		Request request = Boosting(product, 0.001, {step});
		const double line = *LineRateOf(request, catalog);
		CHECK(Near(line, Planned(request, catalog).MaxPerMinute));
		for (std::int32_t storeys = 1; storeys <= MaxStoreys; ++storeys)
		{
			request.Storeys = storeys;
			for (std::int32_t lines = storeys; lines <= MaxLinesOf(request) * storeys; lines += storeys)
			{
				request.PerMinute = line * lines;
				const Plan plan = Planned(request, catalog);
				CHECK(plan.Lines == lines && plan.Storeys == storeys && Near(plan.MaxPerMinute, line * lines));
				CHECK(plan.Shards == lines * each && Priced(plan, catalog) == plan.Shards);
			}
			request.PerMinute = 1e9;
			CHECK(Near(LimitedRate(request, catalog), line * MaxLinesOf(request) * storeys));
			const PlanResult tooMuch = MakePlan(request, catalog, Having(1000));
			CHECK(std::holds_alternative<TooLarge>(tooMuch) && Near(std::get<TooLarge>(tooMuch).MaxPerMinute, line * MaxLinesOf(request) * storeys));
		}
	}
	CHECK(Near(*LineRateOf(Boosting(Product::IronPlate, 1.0, {RecipeKind::IronPlate}), catalog), 40.0));
	CHECK(Priced(Planned(Request{Product::IronPlate, 40.0}, catalog), catalog) == 0);
}

TEST_CASE("TC#277 소머슬룹이 모자라면 증폭 없이 계획하고 모자라는 수를 알린다")
{
	const Catalog catalog = BoostCatalog();
	const Request request = Boosting(Product::IronPlate, 80.0, {RecipeKind::IronPlate});
	const Plan plain = Planned(Request{Product::IronPlate, 80.0}, catalog);
	const Plan exact = Planned(request, catalog, 2);
	CHECK(exact.Boost == BoostState::Applied && exact.Lines == 2 && exact.Shards == 2);
	for (const std::int32_t have : {1, 0})
	{
		const Plan plan = Planned(request, catalog, have);
		CHECK(plan.Boost == BoostState::Short && plan.MissingShards == 2 - have);
		CHECK(SamePlan(plan, plain) && Priced(plan, catalog) == 0);
	}
	Request large = request;
	large.PerMinute = 320.0;
	CHECK(Planned(large, catalog, 8).Lines == 8);
	const Plan most = Planned(large, catalog, 7);
	CHECK(most.Boost == BoostState::Short && most.MissingShards == 1 && most.Lines == 8 && Near(most.MaxPerMinute, 160.0));
	const PlanResult without = MakePlan(request, catalog, EnoughShards(catalog));
	CHECK(std::holds_alternative<Plan>(without) && std::get<Plan>(without).Boost == BoostState::Applied);
	Request wrong = request;
	wrong.PerMinute = 0.0;
	CHECK(std::holds_alternative<InvalidRate>(MakePlan(wrong, catalog, Having(0))));
}

TEST_CASE("TC#278 증폭할 수 없으면 켜지 않은 것과 같은 계획이 나온다")
{
	Catalog locked = BoostCatalog();
	locked.BoostUnlocked = false;
	const Request request = Boosting(Product::IronPlate, 80.0, {RecipeKind::IronPlate});
	const Plan plain = Planned(Request{Product::IronPlate, 80.0}, locked);
	const Plan plan = Planned(request, locked);
	CHECK(plan.Boost == BoostState::Locked && plan.MissingShards == 0 && SamePlan(plan, plain));
	CHECK(Near(*LineRateOf(request, locked), 20.0));
	Request large = request;
	large.PerMinute = 320.0;
	CHECK(Near(Planned(large, locked).MaxPerMinute, 160.0));

	Catalog without = BoostCatalog();
	without.Boosts = {};
	const Plan none = Planned(request, without);
	CHECK(none.Boost == BoostState::Unused && SamePlan(none, plain) && BoostStepsOf(request, without).empty());

	const Catalog catalog = BoostCatalog();
	CHECK(Planned(Boosting(Product::CoalPower, 150.0, {RecipeKind::CoalPower}), catalog).Boost == BoostState::Unused);
	CHECK(BoostStepsOf({Product::CoalPower, 150.0}, catalog).empty());
	const Plan other = Planned(Boosting(Product::IronPlate, 80.0, {RecipeKind::Rotor}), catalog);
	CHECK(other.Boost == BoostState::Unused && SamePlan(other, plain));

	Catalog missing = BoostCatalog();
	missing.Recipes[Index(RecipeKind::IronPlate)].reset();
	CHECK(std::holds_alternative<Locked>(MakePlan(request, missing, Having(1000))));
}

TEST_CASE("TC#279 켠 단계만 남고 레시피를 바꿔도 켜져 있다")
{
	Catalog catalog = BoostCatalog();
	catalog.Recipes[Index(RecipeKind::CastScrew)] = ProductionRecipe{24.0, 5.0, 20.0};
	Request request{Product::Screw, 1.0};
	CHECK(request.Boosted.empty());
	const std::vector<RecipeKind> order = {RecipeKind::Screw, RecipeKind::IronRod, RecipeKind::IronIngot};
	CHECK(BoostStepsOf(request, catalog) == order);
	request = WithBoost(request, RecipeKind::Screw, true);
	request = WithBoost(request, RecipeKind::Screw, true);
	CHECK(request.Boosted.size() == 1 && IsBoosted(request, RecipeKind::Screw) && !IsBoosted(request, RecipeKind::IronRod));
	const Request cast = WithRecipe(request, RecipeKind::CastScrew);
	const std::vector<RecipeKind> shorter = {RecipeKind::CastScrew, RecipeKind::IronIngot};
	CHECK(BoostStepsOf(cast, catalog) == shorter && IsBoosted(cast, RecipeKind::CastScrew));
	CHECK(Near(Planned(cast, catalog).OrePerMinute / Planned(cast, catalog).MaxPerMinute, 5.0 / 40.0));
	const Request late = WithBoost(WithRecipe({Product::Screw, 1.0}, RecipeKind::CastScrew), RecipeKind::CastScrew, true);
	CHECK(IsBoosted(late, RecipeKind::CastScrew) && late.Boosted == cast.Boosted && Planned(late, catalog).Boost == BoostState::Applied);
	CHECK(WithBoost(cast, RecipeKind::CastScrew, false).Boosted.empty());
	CHECK(WithBoost(request, RecipeKind::IronRod, false).Boosted == request.Boosted);

	const Request frame = Boosting(Product::ModularFrame, 0.001, {RecipeKind::IronRod});
	const std::vector<RecipeKind> used = RecipesIn(ProductionOf(frame));
	const std::int32_t rods = static_cast<std::int32_t>(std::count(used.begin(), used.end(), RecipeKind::IronRod));
	CHECK(rods == 2 && Planned(frame, catalog).Shards == rods);
	const std::vector<RecipeKind> steps = BoostStepsOf(frame, catalog);
	CHECK(std::count(steps.begin(), steps.end(), RecipeKind::IronRod) == 1 && steps.front() == RecipeKind::ModularFrame);
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
