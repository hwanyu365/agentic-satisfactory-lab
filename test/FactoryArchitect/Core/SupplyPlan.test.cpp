#include "GameRecipes.h"
#include "RawSupply.h"
#include "SupplyPlan.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

using namespace FactoryArchitect;
using namespace PlanChecks;

namespace
{
Request Bare()
{
	Request look;
	look.WithBuilding = false;
	return look;
}

Catalog PowerCatalog()
{
	Catalog catalog = GameCatalog();
	catalog.Items[Index(RecipeKind::CoalPower)] = {{IdOf("Coal"), IdOf("Water"), NoItem, NoItem}, IdOf("GeneratorCoal"), NoItem};
	catalog.Items[Index(RecipeKind::CompactedCoalPower)] = {{IdOf("CompactedCoal"), IdOf("Water"), NoItem, NoItem}, IdOf("GeneratorCoal"), NoItem};
	catalog.Items[Index(RecipeKind::PetroleumCokePower)] = {{IdOf("PetroleumCoke"), IdOf("Water"), NoItem, NoItem}, IdOf("GeneratorCoal"), NoItem};
	catalog.Items[Index(RecipeKind::FuelPower)] = {{IdOf("LiquidFuel"), NoItem, NoItem, NoItem}, IdOf("GeneratorFuel"), NoItem};
	catalog.Items[Index(RecipeKind::TurboFuelPower)] = {{IdOf("LiquidTurboFuel"), NoItem, NoItem, NoItem}, IdOf("GeneratorFuel"), NoItem};
	catalog.Items[Index(RecipeKind::NuclearPower)] = {{IdOf("NuclearFuelRod"), IdOf("Water"), NoItem, NoItem}, IdOf("GeneratorNuclear"), IdOf("NuclearWaste")};
	catalog.Items[Index(RecipeKind::BiomassPower)] = {{IdOf("GenericBiomass"), NoItem, NoItem, NoItem}, IdOf("GeneratorBiomass"), NoItem};
	catalog.Items[Index(RecipeKind::SolidBiofuelPower)] = {{IdOf("Biofuel"), NoItem, NoItem, NoItem}, IdOf("GeneratorBiomass"), NoItem};
	catalog.Recipes[Index(RecipeKind::TurboFuelPower)] = ProductionRecipe{8.0, 1.0, 250.0};
	catalog.Recipes[Index(RecipeKind::NuclearPower)]->WastePerCycle = 50.0;
	return catalog;
}

SupplyRequest Goals(std::vector<SupplyAmount> goals) { return SupplyRequest{std::move(goals)}; }

const SupplyFactory* Find(const SupplyPlan& plan, Product item)
{
	const auto found = std::find_if(plan.Factories.begin(), plan.Factories.end(), [&](const SupplyFactory& one) { return one.Wanted.Item == item; });
	return found != plan.Factories.end() ? &*found : nullptr;
}

double OutsideOf(const SupplyPlan& plan, const char* name, std::optional<OutsideReason> why = std::nullopt)
{
	double total = 0.0;
	for (const OutsideNeed& need : plan.Outside)
	{
		total += need.Item == IdOf(name) && (!why || need.Why == *why) ? need.PerMinute : 0.0;
	}
	return total;
}

double RawTotal(const SupplyPlan& plan)
{
	double total = 0.0;
	for (const OutsideNeed& need : plan.Outside)
	{
		total += need.Why != OutsideReason::Water ? need.PerMinute : 0.0;
	}
	return total;
}

Plan PlanOf(const SupplyFactory& factory, const Catalog& catalog)
{
	const PlanResult result = MakePlan(factory.Wanted, catalog, {{Silica, 1000000}});
	CHECK(std::holds_alternative<Plan>(result));
	return std::holds_alternative<Plan>(result) ? std::get<Plan>(result) : Plan{};
}

// 공장마다의 원료를 품목별로 더해, 공급과 밖에서 구할 것이 맞는지 본다.
void CheckBalance(const SupplyPlan& plan, const SupplyRequest& wanted, const Catalog& catalog)
{
	std::map<ItemId, double> used;
	std::map<ItemId, std::size_t> lastUser;
	double megawatts = 0.0;
	for (std::size_t index = 0; index < plan.Factories.size(); ++index)
	{
		const SupplyFactory& factory = plan.Factories[index];
		if (factory.Factories == 0)
		{
			continue;
		}
		const Plan one = PlanOf(factory, catalog);
		for (const RawFlow& raw : one.Raws)
		{
			const ItemId item = catalog.Items[Index(raw.Recipe)].In[raw.Input];
			used[item] += raw.PerMinute * factory.Factories;
			lastUser[item] = index;
		}
		megawatts += one.MaxMegawatts * factory.Factories;
		CHECK(Near(factory.MaxPerMinute, one.MaxPerMinute * factory.Factories));
		CHECK(factory.MaxPerMinute + factory.StockPerMinute + factory.ReusedPerMinute >= factory.NeedPerMinute * (1.0 - 1e-9));
	}
	std::map<ItemId, double> supplied;
	for (std::size_t index = 0; index < plan.Factories.size(); ++index)
	{
		const SupplyFactory& factory = plan.Factories[index];
		const ItemId item = catalog.Items[Index(RecipeOf(factory.Wanted))].Out;
		supplied[item] += factory.MaxPerMinute + factory.StockPerMinute - AmountOf(wanted.Goals, factory.Wanted.Item);
		const bool loops = std::any_of(plan.Outside.begin(), plan.Outside.end(), [&](const OutsideNeed& need) { return need.Item == item && need.Why == OutsideReason::Loop; });
		const bool isRaw = item < catalog.Sources.size() && catalog.Sources[item] != ItemSource::Crafted;
		CHECK(loops || isRaw || !lastUser.contains(item) || lastUser[item] < index);
	}
	for (const ByproductAmount& one : plan.Byproducts)
	{
		supplied[one.Item] += one.ReusedPerMinute;
	}
	std::map<ItemId, double> outside;
	for (const OutsideNeed& need : plan.Outside)
	{
		outside[need.Item] += need.PerMinute;
		supplied[need.Item] += need.PerMinute;
	}
	for (const auto& [item, amount] : used)
	{
		CHECK(supplied[item] >= amount * (1.0 - 1e-6));
	}
	for (const auto& [item, amount] : outside)
	{
		CHECK(amount <= used[item] * (1.0 + 1e-6) + 1e-9);
	}
	CHECK(Near(plan.Megawatts, megawatts));
}

double ReusedOf(const SupplyPlan& plan, const char* name)
{
	const auto found = std::find_if(plan.Byproducts.begin(), plan.Byproducts.end(), [&](const ByproductAmount& one) { return one.Item == IdOf(name); });
	return found != plan.Byproducts.end() ? found->ReusedPerMinute : 0.0;
}

// 목표만큼만 만들 때 나오는 부산물이 다시 쓰는 양보다 적지 않은지 본다.
void CheckReuse(const SupplyPlan& plan, const SupplyRequest& wanted, const Catalog& catalog)
{
	std::map<ItemId, double> flows;
	std::map<ItemId, double> given;
	for (const SupplyAmount& goal : wanted.Goals)
	{
		flows[catalog.Items[Index(RecipeOf({goal.Item}))].Out] += goal.PerMinute;
	}
	for (const SupplyFactory& factory : plan.Factories)
	{
		const RecipeItems& items = catalog.Items[Index(RecipeOf(factory.Wanted))];
		const double share = std::max(0.0, flows[items.Out] - factory.ReusedPerMinute - factory.StockPerMinute);
		if (factory.Factories == 0)
		{
			CHECK(Near(share, 0.0));
			continue;
		}
		const Plan one = PlanOf(factory, catalog);
		for (const RawFlow& raw : one.Raws)
		{
			flows[catalog.Items[Index(raw.Recipe)].In[raw.Input]] += raw.PerMinute / one.MaxPerMinute * share;
		}
		given[items.Byproduct] += one.ByproductPerMinute / one.MaxPerMinute * share;
	}
	for (const ByproductAmount& one : plan.Byproducts)
	{
		CHECK(one.ReusedPerMinute >= 0.0 && one.ReusedPerMinute <= given[one.Item] * (1.0 + 1e-6) + 1e-9);
		CHECK(one.ReusedPerMinute <= one.PerMinute * (1.0 + 1e-6));
	}
	for (const SupplyFactory& factory : plan.Factories)
	{
		const ItemId item = catalog.Items[Index(RecipeOf(factory.Wanted))].Out;
		const auto found = std::find_if(plan.Byproducts.begin(), plan.Byproducts.end(), [&](const ByproductAmount& one) { return one.Item == item; });
		CHECK(factory.ReusedPerMinute <= (found != plan.Byproducts.end() ? found->ReusedPerMinute : 0.0) * (1.0 + 1e-6));
	}
}

TEST_CASE("TC#397 a motor plan lists every factory, and goals share their ingredients")
{
	const Catalog catalog = GameCatalog();
	const SupplyPlan plan = PlanSupply(Goals({{Product::Motor, 5.0}}), Bare(), catalog);
	CheckBalance(plan, Goals({{Product::Motor, 5.0}}), catalog);
	CHECK(plan.Factories.size() == 5);
	const SupplyFactory* motor = Find(plan, Product::Motor);
	const SupplyFactory* rotor = Find(plan, Product::Rotor);
	const SupplyFactory* stator = Find(plan, Product::Stator);
	const SupplyFactory* pipe = Find(plan, Product::SteelPipe);
	const SupplyFactory* wire = Find(plan, Product::Wire);
	CHECK(motor && rotor && stator && pipe && wire);
	if (motor && rotor && stator && pipe && wire)
	{
		CHECK(motor->Factories == 1 && Near(motor->MaxPerMinute, 5.0));
		CHECK(Near(rotor->NeedPerMinute, 10.0) && Near(stator->NeedPerMinute, 10.0));
		CHECK(Near(pipe->NeedPerMinute, stator->MaxPerMinute * 3.0));
		CHECK(Near(wire->NeedPerMinute, stator->MaxPerMinute * 8.0));
		// 로터 하나에 철 주괴 5 + 25 / 4, 강철 파이프 하나에 강철 주괴 1.5 가 든다.
		CHECK(Near(OutsideOf(plan, "OreIron"), rotor->MaxPerMinute * 11.25 + pipe->MaxPerMinute * 1.5));
		CHECK(Near(OutsideOf(plan, "Coal"), pipe->MaxPerMinute * 1.5));
		CHECK(Near(OutsideOf(plan, "OreCopper"), wire->MaxPerMinute * 0.5));
	}
	CHECK(plan.Outside.size() == 3);
	CHECK(std::all_of(plan.Outside.begin(), plan.Outside.end(), [](const OutsideNeed& need) { return need.Why == OutsideReason::Mined; }));

	const SupplyRequest two = Goals({{Product::Motor, 5.0}, {Product::AutomatedWiring, 2.5}, {Product::Wire, 30.0}});
	const SupplyPlan both = PlanSupply(two, Bare(), catalog);
	CheckBalance(both, two, catalog);
	const SupplyFactory* shared = Find(both, Product::Stator);
	const SupplyFactory* wiring = Find(both, Product::AutomatedWiring);
	const SupplyFactory* cable = Find(both, Product::Cable);
	const SupplyFactory* wires = Find(both, Product::Wire);
	CHECK(shared && wiring && cable && wires);
	if (shared && wiring && cable && wires)
	{
		CHECK(Near(shared->NeedPerMinute, 10.0 + wiring->MaxPerMinute));
		CHECK(Near(wires->NeedPerMinute, 30.0 + shared->MaxPerMinute * 8.0));
	}
	CHECK(std::count_if(both.Factories.begin(), both.Factories.end(), [](const SupplyFactory& one) { return one.Wanted.Item == Product::Stator; }) == 1);
	CHECK(PlanSupply({}, Bare(), catalog).Factories.empty());
	CHECK(PlanSupply(Goals({{Product::CoalPower, 75.0}}), Bare(), catalog).Factories.empty());
}

TEST_CASE("TC#398 every product balances down to what comes from outside")
{
	const Catalog catalog = GameCatalog();
	Request built = Bare();
	built.WithBuilding = true;
	for (std::size_t index = 0; index < ProductCount; ++index)
	{
		const Product item = static_cast<Product>(index);
		if (MakesPower(item))
		{
			continue;
		}
		for (const bool saves : {false, true})
		{
			for (const double rate : {0.7, 47.0})
			{
				SupplyRequest wanted = Goals({{item, rate}});
				wanted.SavesRaw = saves;
				const SupplyPlan plan = PlanSupply(wanted, rate < 1.0 ? built : Bare(), catalog);
				CHECK(!plan.Factories.empty() && plan.Factories.front().Wanted.Item == item && plan.Factories.front().Factories > 0);
				CHECK(!plan.Cost.empty() && (!plan.Outside.empty() || item == Product::PhotonicMatter));
				CheckBalance(plan, wanted, catalog);
				CheckReuse(plan, wanted, catalog);
			}
		}
	}
}

TEST_CASE("TC#413 byproducts feed other factories first, and only what is really given counts")
{
	const Catalog catalog = GameCatalog();
	SupplyRequest wanted = Goals({{Product::AluminumScrap, 360.0}});
	const SupplyPlan reused = PlanSupply(wanted, Bare(), catalog);
	wanted.ReusesByproducts = false;
	const SupplyPlan apart = PlanSupply(wanted, Bare(), catalog);
	// 알루미늄 조각 360개에서 물 120 m³ 가 나온다.
	CHECK(Near(ReusedOf(reused, "Water"), 120.0) && Near(ReusedOf(apart, "Water"), 0.0));
	CHECK(Near(OutsideOf(apart, "Water") - OutsideOf(reused, "Water"), 120.0));
	CHECK(apart.Factories.size() == reused.Factories.size() && apart.Factories.front().ReusedPerMinute == 0.0);

	// 플라스틱의 중유 잔여물이 석유 코크스 공장의 재료가 된다.
	SupplyRequest coke = Goals({{Product::Plastic, 200.0}, {Product::PetroleumCoke, 480.0}});
	PinRecipe(coke, Product::Plastic, RecipeKind::CrudePlastic);
	const SupplyPlan fed = PlanSupply(coke, Bare(), catalog);
	CheckBalance(fed, coke, catalog);
	CheckReuse(fed, coke, catalog);
	const SupplyFactory* residue = Find(fed, Product::HeavyOilResidue);
	CHECK(residue && Near(residue->ReusedPerMinute, 100.0) && Near(ReusedOf(fed, "HeavyOilResidue"), 100.0));
	coke.ReusesByproducts = false;
	CHECK(OutsideOf(fed, "LiquidOil") < OutsideOf(PlanSupply(coke, Bare(), catalog), "LiquidOil"));

	// 부산물만으로 넉넉하면 그 공장을 짓지 않는다.
	SupplyRequest plenty = Goals({{Product::Plastic, 200.0}, {Product::PetroleumCoke, 30.0}});
	PinRecipe(plenty, Product::Plastic, RecipeKind::CrudePlastic);
	const SupplyPlan full = PlanSupply(plenty, Bare(), catalog);
	CheckBalance(full, plenty, catalog);
	CheckReuse(full, plenty, catalog);
	const SupplyFactory* none = Find(full, Product::HeavyOilResidue);
	CHECK(none && none->Factories == 0 && Near(none->ReusedPerMinute, none->NeedPerMinute));

	// 부산물이 목표인 품목도 채운다.
	const SupplyRequest resin = Goals({{Product::LiquidFuel, 80.0}, {Product::PolymerResin, 50.0}});
	const SupplyPlan both = PlanSupply(resin, Bare(), catalog);
	CheckBalance(both, resin, catalog);
	CheckReuse(both, resin, catalog);
	const SupplyFactory* made = Find(both, Product::PolymerResin);
	CHECK(made && made->ReusedPerMinute > 0.0);

	// 서로의 부산물과 재료가 맞물려도 끝난다.
	SupplyRequest loop = Goals({{Product::Plastic, 40.0}, {Product::Rubber, 40.0}, {Product::PackagedRocketFuel, 60.0}, {Product::RocketFuel, 100.0}});
	PinRecipe(loop, Product::Plastic, RecipeKind::RecycledPlastic);
	PinRecipe(loop, Product::Rubber, RecipeKind::RecycledRubber);
	PinRecipe(loop, Product::RocketFuel, RecipeKind::UnpackedRocketFuel);
	const SupplyPlan round = PlanSupply(loop, Bare(), catalog);
	CheckBalance(round, loop, catalog);
	CHECK(!round.Factories.empty());
}

TEST_CASE("TC#399 what is already made is taken off")
{
	const Catalog catalog = GameCatalog();
	SupplyRequest wanted = Goals({{Product::Motor, 5.0}});
	wanted.Stock = {{Product::Rotor, 4.0}};
	const SupplyPlan part = PlanSupply(wanted, Bare(), catalog);
	CheckBalance(part, wanted, catalog);
	const SupplyFactory* rotor = Find(part, Product::Rotor);
	CHECK(rotor && Near(rotor->NeedPerMinute, 10.0) && Near(rotor->StockPerMinute, 4.0) && rotor->MaxPerMinute >= 6.0 && rotor->MaxPerMinute < 10.0);

	wanted.Stock = {{Product::Stator, 25.0}};
	const SupplyPlan all = PlanSupply(wanted, Bare(), catalog);
	CheckBalance(all, wanted, catalog);
	const SupplyFactory* stator = Find(all, Product::Stator);
	CHECK(stator && stator->Factories == 0 && Near(stator->StockPerMinute, 10.0) && Near(stator->MaxPerMinute, 0.0));
	CHECK(!Find(all, Product::SteelPipe) && !Find(all, Product::Wire));
	CHECK(Near(OutsideOf(all, "Coal"), 0.0) && Near(OutsideOf(all, "OreCopper"), 0.0));

	wanted.Stock = {{Product::Motor, 5.0}};
	const SupplyPlan none = PlanSupply(wanted, Bare(), catalog);
	CHECK(none.Outside.empty() && Near(none.Megawatts, 0.0) && none.Cost.empty());
}

TEST_CASE("TC#400 several factories share the amount evenly")
{
	const Catalog catalog = GameCatalog();
	for (const bool building : {false, true})
	{
		Request look = Bare();
		look.WithBuilding = building;
		look.Item = Product::IronPlate;
		const Feeder one = SizedFor(look, 1e6, catalog);
		const double most = one.Wanted.PerMinute;
		const SupplyPlan plan = PlanSupply(Goals({{Product::IronPlate, most * 1.1}}), look, catalog);
		const SupplyFactory* plates = Find(plan, Product::IronPlate);
		CHECK(plates && plates->Factories == 2);
		if (plates)
		{
			CHECK(plates->Wanted.PerMinute < most && plates->MaxPerMinute >= most * 1.1 && plates->MaxPerMinute < most * 1.7);
		}
	}
}

TEST_CASE("TC#401 what cannot be made is told apart, and loops end")
{
	Catalog catalog = GameCatalog();
	const SupplyPlan board = PlanSupply(Goals({{Product::CircuitBoard, 7.5}}), Bare(), catalog);
	CHECK(OutsideOf(board, "LiquidOil", OutsideReason::Fluid) > 0.0);
	CHECK(!board.Byproducts.empty() && board.Byproducts.front().Item == IdOf("HeavyOilResidue") && board.Byproducts.front().PerMinute > 0.0);
	const SupplyPlan wet = PlanSupply(Goals({{Product::AluminumScrap, 60.0}}), Bare(), catalog);
	CHECK(Find(wet, Product::AluminaSolution) && OutsideOf(wet, "Water", OutsideReason::Water) > 0.0);

	SupplyRequest loop = Goals({{Product::Plastic, 20.0}});
	PinRecipe(loop, Product::Plastic, RecipeKind::RecycledPlastic);
	PinRecipe(loop, Product::Rubber, RecipeKind::RecycledRubber);
	const SupplyPlan round = PlanSupply(loop, Bare(), catalog);
	CheckBalance(round, loop, catalog);
	CHECK(OutsideOf(round, "Plastic", OutsideReason::Loop) > 0.0);
	CHECK(round.Factories.size() == 3 && Find(round, Product::LiquidFuel));

	catalog.Recipes[Index(RecipeKind::Stator)].reset();
	const SupplyPlan locked = PlanSupply(Goals({{Product::Motor, 5.0}}), Bare(), catalog);
	CHECK(Near(OutsideOf(locked, "Stator", OutsideReason::Locked), 10.0));
	CHECK(!Find(locked, Product::Stator));
	const auto need = std::find_if(locked.Outside.begin(), locked.Outside.end(), [](const OutsideNeed& one) { return one.Why == OutsideReason::Locked; });
	CHECK(need != locked.Outside.end() && need->Maker == Product::Stator);
	catalog.Recipes[Index(RecipeKind::QuickwireStator)].reset();
	catalog.Recipes[Index(RecipeKind::Motor)].reset();
	catalog.Recipes[Index(RecipeKind::ElectricMotor)].reset();
	catalog.Recipes[Index(RecipeKind::RigorMotor)].reset();
	const SupplyPlan goal = PlanSupply(Goals({{Product::Motor, 5.0}}), Bare(), catalog);
	CHECK(goal.Factories.empty() && goal.Outside.size() == 1 && goal.Outside.front().Why == OutsideReason::Locked && Near(goal.Outside.front().PerMinute, 5.0));

	bool unmade = false;
	const Catalog full = GameCatalog();
	for (std::size_t index = 0; index < ProductCount; ++index)
	{
		const SupplyPlan plan = PlanSupply(Goals({{static_cast<Product>(index), 1.0}}), Bare(), full);
		unmade |= std::any_of(plan.Outside.begin(), plan.Outside.end(), [](const OutsideNeed& one) { return one.Why == OutsideReason::Unmade && !one.Maker; });
	}
	CHECK(unmade);
}

TEST_CASE("TC#402 saving raws never asks for something new, and picks stay")
{
	const Catalog catalog = GameCatalog();
	int saved = 0;
	for (std::size_t index = 0; index < ProductCount; ++index)
	{
		const Product item = static_cast<Product>(index);
		if (MakesPower(item))
		{
			continue;
		}
		// 줄 수를 올림한 차이가 묻히도록 많이 만든다.
		SupplyRequest wanted = Goals({{item, MaxSupplyPerMinute}});
		wanted.ReusesByproducts = false;
		const SupplyPlan plain = PlanSupply(wanted, Bare(), catalog);
		wanted.SavesRaw = true;
		const SupplyPlan least = PlanSupply(wanted, Bare(), catalog);
		CHECK(RawTotal(least) <= RawTotal(plain) * 1.02);
		SupplyRequest reusing = wanted;
		reusing.ReusesByproducts = true;
		const double reused = RawTotal(PlanSupply(reusing, Bare(), catalog));
		CHECK(reused <= RawTotal(least) * 1.02);
		saved += RawTotal(least) < RawTotal(plain) * 0.9 ? 1 : 0;
		for (const OutsideNeed& need : least.Outside)
		{
			CHECK(need.Why != OutsideReason::Loop);
			CHECK(need.Why == OutsideReason::Mined || need.Why == OutsideReason::Water || std::any_of(plain.Outside.begin(), plain.Outside.end(), [&](const OutsideNeed& one) { return one.Item == need.Item; }));
		}
	}
	CHECK(saved > 20);

	SupplyRequest wanted = Goals({{Product::IronPlate, 60.0}});
	wanted.SavesRaw = true;
	const SupplyPlan least = PlanSupply(wanted, Bare(), catalog);
	CHECK(!least.Factories.empty() && !least.Factories.front().Wanted.Recipes.empty());
	PinRecipe(wanted, Product::IronPlate, RecipeKind::IronIngot);
	PinRecipe(wanted, Product::IronPlate, RecipeKind::IronPlate);
	const SupplyPlan pinned = PlanSupply(wanted, Bare(), catalog);
	CHECK(!pinned.Factories.empty() && pinned.Factories.front().Wanted.Recipes.empty());
	CHECK(Near(OutsideOf(pinned, "OreIron"), 90.0));
	PinRecipe(wanted, Product::IronPlate, RecipeKind::PureIronIngot);
	const SupplyPlan pure = PlanSupply(wanted, Bare(), catalog);
	CHECK(!pure.Factories.empty() && pure.Factories.front().Wanted.Recipes == std::vector<RecipeKind>{RecipeKind::PureIronIngot});
	CHECK(OutsideOf(pure, "Water", OutsideReason::Water) > 0.0);

	Request factory = Bare();
	factory.Item = Product::Stator;
	factory.PerMinute = 5.0;
	factory.MakesParts = true;
	factory.Recipes = {RecipeKind::IronWire};
	SupplyRequest added;
	AddGoal(added, factory);
	AddGoal(added, factory);
	const SupplyPlan stator = PlanSupply(added, Bare(), catalog);
	CHECK(added.Goals.size() == 1 && Near(AmountOf(added.Goals, Product::Stator), 5.0));
	CHECK(stator.Factories.size() == 1 && stator.Factories.front().Wanted.MakesParts && stator.Factories.front().Wanted.Recipes == factory.Recipes);
	PinParts(added, Product::Stator, false);
	CHECK(PlanSupply(added, Bare(), catalog).Factories.size() == 3);
	Unpin(added, Product::Stator);
	CHECK(added.Pins.empty() && added.Goals.size() == 1);

	// 고른 뒤 다시 잠긴 레시피는 쓰지 않는다.
	Catalog without = catalog;
	without.Recipes[Index(RecipeKind::PureIronIngot)].reset();
	const SupplyPlan relocked = PlanSupply(wanted, Bare(), without);
	CHECK(!relocked.Factories.empty() && relocked.Factories.front().Factories > 0);
}

TEST_CASE("TC#411 made fluids and ingots get factories, and raws stay outside unless they are goals")
{
	const Catalog catalog = GameCatalog();
	const SupplyRequest frame = Goals({{Product::FusedFrame, 1.5}});
	const SupplyPlan plan = PlanSupply(frame, Bare(), catalog);
	CheckBalance(plan, frame, catalog);
	CHECK(OutsideOf(plan, "NitrogenGas", OutsideReason::Fluid) > 0.0 && !Find(plan, Product::NitrogenGas));

	const SupplyRequest fuel = Goals({{Product::PackagedRocketFuel, 60.0}, {Product::SteelBeam, 15.0}});
	const SupplyPlan chain = PlanSupply(fuel, Bare(), catalog);
	CheckBalance(chain, fuel, catalog);
	for (const Product item : {Product::RocketFuel, Product::TurboFuel, Product::LiquidFuel, Product::NitricAcid, Product::EmptyTank})
	{
		CHECK(Find(chain, item));
	}
	CHECK(OutsideOf(chain, "LiquidOil", OutsideReason::Fluid) > 0.0 && OutsideOf(chain, "Water", OutsideReason::Water) > 0.0);
	CHECK(OutsideOf(chain, "PolymerResin") == 0.0 && std::any_of(chain.Byproducts.begin(), chain.Byproducts.end(), [](const ByproductAmount& one) { return one.Item == IdOf("PolymerResin") && one.PerMinute > 0.0; }));

	const SupplyPlan ore = PlanSupply(Goals({{Product::IronOre, 120.0}, {Product::IronIngot, 30.0}}), Bare(), catalog);
	CHECK(Find(ore, Product::IronOre) && Find(ore, Product::IronIngot) && !Find(ore, Product::Limestone));
	CHECK(OutsideOf(ore, "Stone", OutsideReason::Mined) > 0.0 && Near(OutsideOf(ore, "OreIron", OutsideReason::Mined), 30.0));

	const SupplyPlan light = PlanSupply(Goals({{Product::PhotonicMatter, 200.0}}), Bare(), catalog);
	CHECK(light.Factories.size() == 1 && light.Outside.empty() && Near(light.Megawatts, 400.0));

	for (std::size_t index = 0; index < ProductCount; ++index)
	{
		const SupplyPlan usual = PlanSupply(Goals({{static_cast<Product>(index), 1.0}}), Bare(), catalog);
		CHECK(std::none_of(usual.Outside.begin(), usual.Outside.end(), [](const OutsideNeed& need) { return need.Why == OutsideReason::Loop; }));
	}
}

TEST_CASE("TC#403 a plan survives being written, and broken values drop out")
{
	SupplyRequest wanted = Goals({{Product::Motor, 5.0}, {Product::Cable, 62.5}});
	wanted.Stock = {{Product::Rotor, 4.25}};
	wanted.Built = {{Product::Motor, 5.0}, {Product::Stator, 10.0}};
	wanted.SavesRaw = true;
	wanted.ReusesByproducts = false;
	PinRecipe(wanted, Product::Cable, RecipeKind::IronWire);
	PinRecipe(wanted, Product::Cable, RecipeKind::Cable);
	PinParts(wanted, Product::Stator, true);
	const std::string text = WriteSupply(wanted);
	const SupplyRequest read = ReadSupply(text);
	CHECK(WriteSupply(read) == text);
	CHECK(read.SavesRaw && !read.ReusesByproducts && read.Goals.size() == 2 && read.Stock.size() == 1 && read.Built.size() == 2 && read.Pins.size() == 2);
	CHECK(Near(AmountOf(read.Goals, Product::Cable), 62.5) && Near(AmountOf(read.Stock, Product::Rotor), 4.25) && Near(AmountOf(read.Built, Product::Stator), 10.0));
	if (read.Pins.size() == 2)
	{
		CHECK(read.Pins[0].Item == Product::Cable && read.Pins[0].Recipes == (std::vector<RecipeKind>{RecipeKind::IronWire, RecipeKind::Cable}) && !read.Pins[0].MakesParts);
		CHECK(read.Pins[1].Item == Product::Stator && read.Pins[1].Recipes.empty() && read.Pins[1].MakesParts == true);
	}
	const SupplyRequest broken = ReadSupply("goal=99999,5\ngoal=1,-3\ngoal=1,nan\ngoal=x\ngoal=1\ngoal=\nstock=2,inf\npin=5,9,1\npin=99999,1,1\npin=3,,99999\nsaves=7\nother=1\n\ngoal=0,12.5\r\ngoal=0,20\ngoal=2,1e999");
	CHECK(!broken.SavesRaw && broken.Stock.empty() && broken.Goals.size() == 1 && Near(AmountOf(broken.Goals, Product::IronPlate), 20.0));
	CHECK(ReadSupply("").Goals.empty() && ReadSupply("saves=1\n").ReusesByproducts && ReadSupply("reuses=7").ReusesByproducts && !ReadSupply("reuses=0").ReusesByproducts);

	SetAmount(wanted.Stock, Product::Rotor, 1e9);
	CHECK(Near(AmountOf(wanted.Stock, Product::Rotor), MaxSupplyPerMinute));
	SetAmount(wanted.Goals, Product::Cable, 0.0);
	CHECK(wanted.Goals.size() == 1 && Near(AmountOf(wanted.Goals, Product::Cable), 0.0));
}

TEST_CASE("TC#454 a power plant goal brings its fuel down to what comes from outside")
{
	const Catalog catalog = PowerCatalog();
	SupplyRequest wanted;
	wanted.Power = {{Product::FuelPower, 500.0}};
	const SupplyPlan fuel = PlanSupply(wanted, Bare(), catalog);
	const SupplyFactory* plant = Find(fuel, Product::FuelPower);
	const SupplyFactory* refinery = Find(fuel, Product::LiquidFuel);
	CHECK(plant && refinery && fuel.Factories.size() == 2);
	if (plant && refinery)
	{
		CHECK(plant->Factories == 1 && Near(plant->MaxPerMinute, 500.0) && Near(plant->Megawatts, 0.0));
		CHECK(Near(refinery->NeedPerMinute, 40.0));
		CHECK(Near(OutsideOf(fuel, "LiquidOil", OutsideReason::Fluid), refinery->MaxPerMinute * 1.5));
		CHECK(Near(fuel.Megawatts, refinery->Megawatts) && Near(fuel.GeneratedMegawatts, 500.0));
	}
	CHECK(!fuel.Cost.empty());

	// 한 채의 최대를 넘으면 나누고, 원료는 지을 발전소가 모두 돌 때의 양이다.
	wanted.Power = {{Product::CoalPower, 450.0}};
	const SupplyPlan coal = PlanSupply(wanted, Bare(), catalog);
	const SupplyFactory* two = Find(coal, Product::CoalPower);
	CHECK(two && two->Factories == 2 && Near(two->MaxPerMinute, 450.0));
	CHECK(Near(OutsideOf(coal, "Coal", OutsideReason::Mined), 90.0) && Near(OutsideOf(coal, "Water", OutsideReason::Water), 270.0));

	// 이미 내는 전력은 빼고 짓지만 내는 전력에는 센다.
	wanted.Power = {{Product::FuelPower, 500.0}};
	wanted.Stock = {{Product::FuelPower, 250.0}};
	const SupplyPlan rest = PlanSupply(wanted, Bare(), catalog);
	const SupplyFactory* half = Find(rest, Product::FuelPower);
	CHECK(half && Near(half->MaxPerMinute, 250.0) && Near(rest.GeneratedMegawatts, 500.0));
	wanted.Stock = {{Product::FuelPower, 500.0}};
	const SupplyPlan full = PlanSupply(wanted, Bare(), catalog);
	CHECK(full.Factories.size() == 1 && full.Factories.front().Factories == 0 && Near(full.GeneratedMegawatts, 500.0));

	// 원료 절약은 고른 연료를 바꾸지 않는다.
	wanted.Stock.clear();
	wanted.SavesRaw = true;
	CHECK(Find(PlanSupply(wanted, Bare(), catalog), Product::LiquidFuel));
	PinRecipe(wanted, Product::FuelPower, RecipeKind::TurboFuelPower);
	const SupplyPlan turbo = PlanSupply(wanted, Bare(), catalog);
	const SupplyFactory* refined = Find(turbo, Product::TurboFuel);
	CHECK(refined && Near(refined->NeedPerMinute, 15.0));

	Catalog locked = catalog;
	locked.Unlocked[SlotOf(0, Part::FuelGenerator)] = false;
	const SupplyPlan blocked = PlanSupply(wanted, Bare(), locked);
	CHECK(blocked.Factories.empty() && blocked.Outside.size() == 1 && blocked.Outside.front().Why == OutsideReason::Locked && blocked.Outside.front().Maker == Product::FuelPower && Near(blocked.Outside.front().PerMinute, 500.0));
	CHECK(Near(blocked.GeneratedMegawatts, 0.0));
}

TEST_CASE("TC#485 a coal plant goal brings in the factory of the fuel that was picked")
{
	const Catalog catalog = PowerCatalog();
	const std::tuple<RecipeKind, Product, double> fuels[] = {{RecipeKind::CompactedCoalPower, Product::CompactedCoal, 200.0 / 7.0}, {RecipeKind::PetroleumCokePower, Product::PetroleumCoke, 100.0}};
	for (const auto& [fuel, maker, perMinute] : fuels)
	{
		SupplyRequest wanted;
		wanted.Power = {{Product::CoalPower, 300.0}};
		PinRecipe(wanted, Product::CoalPower, fuel);
		for (const bool saves : {false, true})
		{
			wanted.SavesRaw = saves;
			const SupplyPlan plan = PlanSupply(ReadSupply(WriteSupply(wanted)), Bare(), catalog);
			const SupplyFactory* plant = Find(plan, Product::CoalPower);
			const SupplyFactory* made = Find(plan, maker);
			CHECK(plant && plant->Factories == 1 && Near(plant->MaxPerMinute, 300.0) && Near(plan.GeneratedMegawatts, 300.0));
			CHECK(made && Near(made->NeedPerMinute, perMinute));
			CHECK(OutsideOf(plan, "Water", OutsideReason::Water) >= 180.0 - 1e-6);
		}
		Catalog locked = catalog;
		locked.Recipes[Index(fuel)].reset();
		const SupplyPlan coal = PlanSupply(wanted, Bare(), locked);
		CHECK(coal.Factories.size() == 1 && Near(OutsideOf(coal, "Coal", OutsideReason::Mined), 60.0));
	}
}

TEST_CASE("TC#511 a biomass plant goal goes down to what is gathered by hand")
{
	const Catalog catalog = PowerCatalog();
	SupplyRequest wanted;
	wanted.Power = {{Product::BiomassPower, 180.0}};
	for (const bool saves : {false, true})
	{
		wanted.SavesRaw = saves;
		const SupplyPlan plan = PlanSupply(ReadSupply(WriteSupply(wanted)), Bare(), catalog);
		const SupplyFactory* plant = Find(plan, Product::BiomassPower);
		const SupplyFactory* biomass = Find(plan, Product::Biomass);
		CHECK(plant && plant->Factories == 1 && Near(plant->MaxPerMinute, 180.0) && Near(plant->Megawatts, 0.0) && Near(plan.GeneratedMegawatts, 180.0));
		CHECK(biomass && Near(biomass->NeedPerMinute, 60.0) && plan.Factories.size() == 2 && Near(OutsideOf(plan, "Water"), 0.0));
		CHECK(saves || (biomass && Near(OutsideOf(plan, "Leaves", OutsideReason::Unmade), biomass->MaxPerMinute * 2.0)));
	}
	PinRecipe(wanted, Product::BiomassPower, RecipeKind::SolidBiofuelPower);
	for (const bool saves : {false, true})
	{
		wanted.SavesRaw = saves;
		const SupplyPlan plan = PlanSupply(ReadSupply(WriteSupply(wanted)), Bare(), catalog);
		const SupplyFactory* solid = Find(plan, Product::SolidBiofuel);
		const SupplyFactory* biomass = Find(plan, Product::Biomass);
		CHECK(Find(plan, Product::BiomassPower) && solid && Near(solid->NeedPerMinute, 24.0) && plan.Factories.size() == 3);
		CHECK(solid && biomass && Near(biomass->NeedPerMinute, solid->MaxPerMinute * 2.0));
	}
	Catalog locked = catalog;
	locked.Unlocked[SlotOf(0, Part::BiomassGenerator)] = false;
	const SupplyPlan blocked = PlanSupply(wanted, Bare(), locked);
	CHECK(blocked.Factories.empty() && blocked.Outside.size() == 1 && blocked.Outside.front().Why == OutsideReason::Locked && blocked.Outside.front().Maker == Product::BiomassPower);
}

TEST_CASE("TC#561 a biomass plant that makes its own fuel asks only for what is gathered by hand")
{
	const Catalog catalog = PowerCatalog();
	SupplyRequest wanted;
	wanted.Power = {{Product::BiomassPower, 180.0}};
	PinParts(wanted, Product::BiomassPower, true);
	PinRecipe(wanted, Product::BiomassPower, RecipeKind::WoodBiomass);
	for (const bool saves : {false, true})
	{
		wanted.SavesRaw = saves;
		const SupplyPlan plan = PlanSupply(ReadSupply(WriteSupply(wanted)), Bare(), catalog);
		const SupplyFactory* plant = Find(plan, Product::BiomassPower);
		CHECK(plant && plan.Factories.size() == 1 && plant->Wanted.MakesParts && Near(plant->MaxPerMinute, 180.0) && Near(plant->Megawatts, 4.0) && Near(plan.GeneratedMegawatts, 180.0));
		CHECK(Near(OutsideOf(plan, "Wood", OutsideReason::Unmade), 12.0));
	}
	Request made{Product::BiomassPower, 60.0};
	made.MakesParts = true;
	SupplyRequest added;
	AddGoal(added, made);
	const SupplyPlan plan = PlanSupply(added, Bare(), catalog);
	CHECK(plan.Factories.size() == 1 && Near(OutsideOf(plan, "Leaves", OutsideReason::Unmade), 40.0));
}

TEST_CASE("TC#455 nuclear waste is given, and feeds the factories that use it")
{
	const Catalog catalog = PowerCatalog();
	SupplyRequest wanted;
	wanted.Power = {{Product::NuclearPower, 2500.0}};
	const SupplyPlan alone = PlanSupply(wanted, Bare(), catalog);
	const auto wasteOf = [](const SupplyPlan& plan) {
		const auto found = std::find_if(plan.Byproducts.begin(), plan.Byproducts.end(), [](const ByproductAmount& one) { return one.Item == IdOf("NuclearWaste"); });
		return found != plan.Byproducts.end() ? *found : ByproductAmount{};
	};
	// 연료봉 하나가 5분 타고 폐기물 50개를 남긴다.
	const SupplyFactory* rods = Find(alone, Product::UraniumRod);
	CHECK(rods && Near(rods->NeedPerMinute, 0.2));
	CHECK(Near(wasteOf(alone).PerMinute, 10.0) && Near(wasteOf(alone).ReusedPerMinute, 0.0));

	wanted.Goals = {{Product::NonFissileUranium, 5.0}};
	const SupplyPlan fed = PlanSupply(wanted, Bare(), catalog);
	CHECK(wasteOf(fed).ReusedPerMinute > 0.0 && wasteOf(fed).ReusedPerMinute <= 10.0 * (1.0 + 1e-6));
}

TEST_CASE("TC#456 power goals are kept apart from amounts per minute")
{
	Request plant;
	plant.Item = Product::FuelPower;
	plant.PerMinute = 750.0;
	plant.Recipes = {RecipeKind::TurboFuelPower};
	SupplyRequest wanted;
	AddGoal(wanted, plant);
	AddGoal(wanted, {Product::Motor, 5.0});
	CHECK(wanted.Goals.size() == 1 && wanted.Power.size() == 1 && Near(AmountOf(wanted.Power, Product::FuelPower), 750.0));
	CHECK(std::any_of(wanted.Pins.begin(), wanted.Pins.end(), [](const SupplyPin& pin) { return pin.Item == Product::FuelPower && pin.Recipes == std::vector<RecipeKind>{RecipeKind::TurboFuelPower}; }));
	const std::string text = WriteSupply(wanted);
	const SupplyRequest read = ReadSupply(text);
	CHECK(WriteSupply(read) == text && Near(AmountOf(read.Power, Product::FuelPower), 750.0));

	SetGoal(wanted, Product::FuelPower, 0.0);
	SetGoal(wanted, Product::Motor, 7.0);
	CHECK(wanted.Power.empty() && Near(AmountOf(wanted.Goals, Product::Motor), 7.0));

	const std::string motor = std::to_string(static_cast<std::size_t>(Product::Motor));
	const std::string coal = std::to_string(static_cast<std::size_t>(Product::CoalPower));
	const SupplyRequest broken = ReadSupply("power=" + motor + ",5\npower=" + coal + ",-3\npower=" + coal + ",nan\npower=,\npower=" + coal + ",75\n");
	CHECK(broken.Goals.empty() && broken.Power.size() == 1 && Near(AmountOf(broken.Power, Product::CoalPower), 75.0));
}

TEST_CASE("TC#459 biomass in a plan goes down to what is gathered by hand")
{
	const Catalog catalog = GameCatalog();
	SupplyRequest wanted = Goals({{Product::SolidBiofuel, 60.0}});
	const auto given = [&](const char* name) { return OutsideOf(PlanSupply(wanted, Bare(), catalog), name, OutsideReason::Unmade); };
	const SupplyPlan leaves = PlanSupply(wanted, Bare(), catalog);
	const SupplyFactory* biomass = Find(leaves, Product::Biomass);
	CHECK(biomass && Near(biomass->NeedPerMinute, 120.0) && leaves.Factories.size() == 2);
	CHECK(biomass && Near(given("Leaves"), biomass->MaxPerMinute * 2.0));
	PinRecipe(wanted, Product::Biomass, RecipeKind::WoodBiomass);
	CHECK(given("Wood") > 0.0 && Near(given("Leaves"), 0.0));
	PinRecipe(wanted, Product::Biomass, RecipeKind::ProteinBiomass);
	const SupplyPlan protein = PlanSupply(wanted, Bare(), catalog);
	CHECK(Find(protein, Product::AlienProtein) && given("HogParts") > 0.0);
}

// 광자 물질 분당 200개는 재료 없이 400 MW 를 쓴다.
SupplyRequest Powered(Product plant)
{
	SupplyRequest wanted = Goals({{Product::PhotonicMatter, 200.0}});
	wanted.MeetsPower = true;
	wanted.Plant = plant;
	return wanted;
}

TEST_CASE("TC#470 a coal plant covers what the plan uses")
{
	const Catalog catalog = PowerCatalog();
	SupplyRequest wanted = Powered(Product::CoalPower);
	const SupplyPlan plan = PlanSupply(wanted, Bare(), catalog);
	const SupplyFactory* plant = Find(plan, Product::CoalPower);
	CHECK(plan.Matched == PowerMatch::Met && Find(plan, Product::PhotonicMatter));
	CHECK(plant && plant->Factories == 2 && Near(plant->MaxPerMinute, 450.0));
	CHECK(Near(plan.Megawatts, 400.0) && Near(plan.GeneratedMegawatts, 450.0));
	CHECK(Near(OutsideOf(plan, "Coal", OutsideReason::Mined), 90.0) && Near(OutsideOf(plan, "Water", OutsideReason::Water), 270.0));

	wanted.MeetsPower = false;
	const SupplyPlan off = PlanSupply(wanted, Bare(), catalog);
	CHECK(off.Matched == PowerMatch::Off && off.Factories.size() == 1 && off.Outside.empty() && Near(off.GeneratedMegawatts, 0.0));

	wanted.MeetsPower = true;
	wanted.Goals.clear();
	const SupplyPlan none = PlanSupply(wanted, Bare(), catalog);
	CHECK(none.Matched == PowerMatch::Met && none.Factories.empty() && none.Outside.empty());
}

TEST_CASE("TC#471 a fuel plant also covers the refineries of its own fuel, and nothing more")
{
	Catalog catalog = PowerCatalog();
	catalog.RefineryMegawatts = 30.0;
	const SupplyPlan small = PlanSupply(Powered(Product::FuelPower), Bare(), catalog);
	CHECK(small.Matched == PowerMatch::Met && Near(small.Megawatts, 430.0) && Near(small.GeneratedMegawatts, 500.0));

	// 정유기 한 대가 연료 40 m³ 로 500 MW 를 댄다 → 520 MW 가 들어 두 채가 된다.
	catalog.RefineryMegawatts = 120.0;
	const SupplyPlan large = PlanSupply(Powered(Product::FuelPower), Bare(), catalog);
	const SupplyFactory* plant = Find(large, Product::FuelPower);
	CHECK(large.Matched == PowerMatch::Met && Near(large.Megawatts, 640.0) && Near(large.GeneratedMegawatts, 1000.0));
	CHECK(plant && plant->Factories == 2);

	catalog.RefineryMegawatts = 30.0;
	SupplyRequest wanted = Goals({{Product::PhotonicMatter, 2000.0}, {Product::Motor, 25.0}});
	wanted.MeetsPower = true;
	wanted.Plant = Product::FuelPower;
	const SupplyPlan plan = PlanSupply(wanted, Bare(), catalog);
	const SupplyFactory* many = Find(plan, Product::FuelPower);
	CHECK(plan.Matched == PowerMatch::Met && plan.GeneratedMegawatts >= plan.Megawatts && many && many->Factories > 2);
	if (many)
	{
		SupplyRequest fewer = wanted;
		fewer.MeetsPower = false;
		fewer.Power = {{Product::FuelPower, many->MaxPerMinute - many->Factories * 250.0}};
		const SupplyPlan less = PlanSupply(fewer, Bare(), catalog);
		CHECK(less.GeneratedMegawatts < less.Megawatts);
		CHECK(many->NeedPerMinute <= plan.Megawatts * (1.0 + 1e-9));
	}
}

TEST_CASE("TC#472 power that is already there comes off first")
{
	const Catalog catalog = PowerCatalog();
	SupplyRequest wanted = Powered(Product::CoalPower);
	wanted.Power = {{Product::CoalPower, 600.0}};
	const SupplyPlan enough = PlanSupply(wanted, Bare(), catalog);
	CHECK(enough.Matched == PowerMatch::Met && Near(enough.GeneratedMegawatts, 600.0));

	wanted.Power = {{Product::CoalPower, 150.0}};
	const SupplyPlan part = PlanSupply(wanted, Bare(), catalog);
	const SupplyFactory* merged = Find(part, Product::CoalPower);
	CHECK(merged && Near(merged->NeedPerMinute, 400.0) && Near(part.GeneratedMegawatts, 450.0) && part.Factories.size() == 2);

	// 연료 발전 250 MW 를 빼면 150 MW 와 그 연료의 전력이 남는다.
	wanted.Power = {{Product::FuelPower, 250.0}};
	const SupplyPlan mixed = PlanSupply(wanted, Bare(), catalog);
	const SupplyFactory* coal = Find(mixed, Product::CoalPower);
	const SupplyFactory* fuel = Find(mixed, Product::FuelPower);
	CHECK(coal && fuel && Near(fuel->MaxPerMinute, 250.0) && Near(coal->NeedPerMinute, mixed.Megawatts - 250.0));
	CHECK(mixed.Matched == PowerMatch::Met && mixed.GeneratedMegawatts >= mixed.Megawatts);

	wanted.Power.clear();
	wanted.Stock = {{Product::CoalPower, 325.0}};
	const SupplyPlan stocked = PlanSupply(wanted, Bare(), catalog);
	const SupplyFactory* rest = Find(stocked, Product::CoalPower);
	CHECK(rest && Near(rest->StockPerMinute, 325.0) && Near(rest->MaxPerMinute, 75.0) && Near(stocked.GeneratedMegawatts, 400.0));
	wanted.Stock = {{Product::CoalPower, 5000.0}};
	const SupplyPlan full = PlanSupply(wanted, Bare(), catalog);
	const SupplyFactory* unbuilt = Find(full, Product::CoalPower);
	CHECK(full.Matched == PowerMatch::Met && unbuilt && unbuilt->Factories == 0 && Near(OutsideOf(full, "Coal"), 0.0));

	// 고르지 않은 발전소가 이미 내는 전력도 뺀다. 그 발전소가 목표여도 두 번 세지 않는다.
	SupplyRequest other = Powered(Product::FuelPower);
	other.Stock = {{Product::CoalPower, 150.0}};
	for (const double goal : {0.0, 100.0, 150.0})
	{
		SetGoal(other, Product::CoalPower, goal);
		const SupplyPlan plan = PlanSupply(other, Bare(), catalog);
		const SupplyFactory* kept = Find(plan, Product::CoalPower);
		const SupplyFactory* added = Find(plan, Product::FuelPower);
		CHECK(plan.Matched == PowerMatch::Met && kept && kept->Factories == 0 && Near(kept->StockPerMinute, 150.0));
		CHECK(added && Near(added->NeedPerMinute, plan.Megawatts - 150.0) && Near(plan.GeneratedMegawatts, added->MaxPerMinute + 150.0));
	}
	other.MeetsPower = false;
	SetGoal(other, Product::CoalPower, 0.0);
	CHECK(!Find(PlanSupply(other, Bare(), catalog), Product::CoalPower));
}

TEST_CASE("TC#512 power from a biomass plant comes off before another plant is added")
{
	const Catalog catalog = PowerCatalog();
	SupplyRequest wanted = Powered(Product::CoalPower);
	wanted.Power = {{Product::BiomassPower, 180.0}};
	const SupplyPlan part = PlanSupply(wanted, Bare(), catalog);
	const SupplyFactory* coal = Find(part, Product::CoalPower);
	const SupplyFactory* burners = Find(part, Product::BiomassPower);
	CHECK(part.Matched == PowerMatch::Met && burners && Near(burners->MaxPerMinute, 180.0) && part.Megawatts > 400.0);
	CHECK(coal && Near(coal->NeedPerMinute, part.Megawatts - 180.0) && part.GeneratedMegawatts >= part.Megawatts);

	wanted.Power = {{Product::BiomassPower, 900.0}};
	const SupplyPlan enough = PlanSupply(wanted, Bare(), catalog);
	const SupplyFactory* spare = Find(enough, Product::CoalPower);
	CHECK(enough.Matched == PowerMatch::Met && Near(enough.GeneratedMegawatts, 900.0) && (!spare || spare->Factories == 0));
}

TEST_CASE("TC#473 fuel that takes as much power as it gives is told, not chased")
{
	Catalog catalog = PowerCatalog();
	// 정유기 한 대의 연료가 500 MW 를 낸다.
	const auto givenAt = [&](double megawatts) {
		catalog.RefineryMegawatts = megawatts;
		const SupplyPlan plan = PlanSupply(Powered(Product::FuelPower), Bare(), catalog);
		CHECK(plan.Matched == PowerMatch::Met && plan.GeneratedMegawatts >= plan.Megawatts * (1.0 - 1e-9));
		return plan.GeneratedMegawatts;
	};
	// 400 MW 를 1 MW 마다 남는 비율로 나눈 값이다.
	CHECK(Near(givenAt(400.0), 2000.0) && Near(givenAt(490.0), 20000.0) && Near(givenAt(498.0), 100000.0));
	// 13333 MW 로는 정유기를 올림한 몫이 모자란다. 14000 MW 면 28대로 맞는다.
	CHECK(Near(givenAt(485.0), 14000.0));
	for (const double over : {500.0, 510.0, 5000.0, 1e7})
	{
		catalog.RefineryMegawatts = over;
		const SupplyPlan plan = PlanSupply(Powered(Product::FuelPower), Bare(), catalog);
		const SupplyFactory* plant = Find(plan, Product::FuelPower);
		CHECK(plan.Matched == PowerMatch::Endless && plan.GeneratedMegawatts < plan.Megawatts);
		CHECK(plant && Near(plant->NeedPerMinute, 400.0) && plant->Factories == 1);
		CHECK(Find(plan, Product::PhotonicMatter));
	}
	// 연료를 이미 만들고 있으면 같은 연료로도 맞는다.
	SupplyRequest stocked = Powered(Product::FuelPower);
	stocked.Stock = {{Product::LiquidFuel, 40.0}};
	CHECK(PlanSupply(stocked, Bare(), catalog).Matched == PowerMatch::Met);
}

TEST_CASE("TC#474 a locked plant is told apart")
{
	Catalog catalog = PowerCatalog();
	catalog.Unlocked[SlotOf(0, Part::FuelGenerator)] = false;
	SupplyRequest wanted = Powered(Product::FuelPower);
	const SupplyPlan plan = PlanSupply(wanted, Bare(), catalog);
	CHECK(plan.Matched == PowerMatch::Locked && !Find(plan, Product::FuelPower) && Find(plan, Product::PhotonicMatter));
	CHECK(plan.Outside.size() == 1 && plan.Outside.front().Why == OutsideReason::Locked && plan.Outside.front().Maker == Product::FuelPower && Near(plan.Outside.front().PerMinute, 400.0));
	wanted.Stock = {{Product::FuelPower, 500.0}};
	const SupplyPlan stocked = PlanSupply(wanted, Bare(), catalog);
	CHECK(stocked.Matched == PowerMatch::Met && stocked.Outside.empty() && Near(stocked.GeneratedMegawatts, 400.0));

	// 한 대는 지을 수 있어도 여러 대를 잇는 부품이 없다.
	Catalog single = PowerCatalog();
	single.Unlocked[SlotOf(0, Part::PipeJunction)] = false;
	CHECK(PlanSupply(Powered(Product::FuelPower), Bare(), single).Matched == PowerMatch::Locked);
}

TEST_CASE("TC#475 every product can be powered")
{
	const Catalog catalog = PowerCatalog();
	Request built = Bare();
	built.WithBuilding = true;
	for (std::size_t index = 0; index < ProductCount; ++index)
	{
		const Product item = static_cast<Product>(index);
		if (MakesPower(item))
		{
			continue;
		}
		for (const Product plant : {Product::CoalPower, Product::FuelPower, Product::NuclearPower})
		{
			for (const bool full : {false, true})
			{
				SupplyRequest wanted = Goals({{item, full ? 47.0 : 0.7}});
				wanted.MeetsPower = true;
				wanted.Plant = plant;
				wanted.SavesRaw = full;
				const SupplyPlan plan = PlanSupply(wanted, full ? built : Bare(), catalog);
				CHECK(plan.Matched == PowerMatch::Met && plan.Megawatts > 0.0 && plan.GeneratedMegawatts >= plan.Megawatts * (1.0 - 1e-9));
				const SupplyFactory* goal = Find(plan, item);
				// 연료의 공장에서 함께 나오는 것이 목표면 그것으로 채운다.
				CHECK(goal && (goal->Factories > 0 || Near(goal->ReusedPerMinute, goal->NeedPerMinute)));
			}
		}
	}
}

TEST_CASE("TC#476 meeting the power survives being written")
{
	SupplyRequest wanted = Powered(Product::NuclearPower);
	const std::string text = WriteSupply(wanted);
	const SupplyRequest read = ReadSupply(text);
	CHECK(WriteSupply(read) == text && read.MeetsPower && read.Plant == Product::NuclearPower);
	wanted.MeetsPower = false;
	const SupplyRequest off = ReadSupply(WriteSupply(wanted));
	CHECK(!off.MeetsPower && off.Plant == Product::NuclearPower);

	const SupplyRequest old = ReadSupply("saves=1\nreuses=0\ngoal=0,20\n");
	CHECK(!old.MeetsPower && old.Plant == Product::CoalPower && old.SavesRaw && old.Goals.size() == 1);
	const std::string motor = std::to_string(static_cast<std::size_t>(Product::Motor));
	for (const std::string& broken : {motor, std::string("99999"), std::string("-1"), std::string("x"), std::string()})
	{
		const SupplyRequest kept = ReadSupply("meets=1\nplant=" + broken + "\n");
		CHECK(kept.MeetsPower && kept.Plant == Product::CoalPower);
	}
	CHECK(!ReadSupply("meets=7\n").MeetsPower);
}
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }
