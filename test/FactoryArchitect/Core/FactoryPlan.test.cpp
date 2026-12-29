#include "FactoryPlan.h"
#include "GameRecipes.h"
#include "PlanChecks.h"
#include "ProductionBoost.h"
#include "RecipeChoice.h"
#include "TestRunner.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <string>
#include <numeric>
#include <set>
#include <tuple>

using namespace FactoryArchitect;
using namespace PlanChecks;

namespace
{
constexpr ItemId Usual = 50;
constexpr ItemId Quick = 51;
constexpr ItemId Faster = 52;
constexpr ItemId Fastest = 53;

const std::vector<Product> Products = AllFactoryProducts();

int LanesPerLine(Product product)
{
	switch (product)
	{
	case Product::Diamond:
	case Product::DarkMatterCrystal:
	case Product::PlutoniumPellet:
	case Product::NuclearPasta: return 5;
	case Product::ModularFrame:
	case Product::BiochemicalSculptor:
	case Product::FusedFrame:
	case Product::CoolingSystem:
	case Product::Battery:
	case Product::UraniumCell:
	case Product::NonFissileUranium:
	case Product::TurboAmmo:
	case Product::PowerShard:
	case Product::AlienPowerMatrix:
	case Product::FicsoniumRod:
	case Product::TimeCrystal:
	case Product::FicsiteIngot:
	case Product::SuperpositionOscillator:
	case Product::NeuralProcessor:
	case Product::AiExpansionServer: return 3;
	case Product::HeavyFrame:
	case Product::Computer:
	case Product::ModularEngine:
	case Product::AdaptiveControlUnit:
	case Product::ThermalRocket:
	case Product::HighSpeedConnector:
	case Product::Supercomputer:
	case Product::RadioControlUnit:
	case Product::TurboMotor:
	case Product::CrystalOscillator:
	case Product::SamFluctuator:
	case Product::SingularityCell:
	case Product::BallisticWarpDrive:
	case Product::UraniumRod:
	case Product::GasFilter:
	case Product::HazmatFilter:
	case Product::ExplosiveRebar:
	case Product::NukeNobelisk:
	case Product::PlutoniumRod: return 4;
	case Product::ReinforcedPlate:
	case Product::Rotor:
	case Product::SteelBeam:
	case Product::SteelPipe:
	case Product::Stator:
	case Product::Motor:
	case Product::SmartPlating:
	case Product::VersatileFramework:
	case Product::AutomatedWiring:
	case Product::EncasedBeam:
	case Product::CircuitBoard:
	case Product::AiLimiter:
	case Product::AssemblyDirector:
	case Product::MagneticFieldGenerator:
	case Product::ElectromagneticControlRod:
	case Product::AluminumIngot:
	case Product::AluminumCasing:
	case Product::AlcladSheet:
	case Product::HeatSink:
	case Product::BlackPowder:
	case Product::PressureCube:
	case Product::PlutoniumCell:
	case Product::Rubber:
	case Product::Plastic:
	case Product::PetroleumCoke:
	case Product::PolymerResin:
	case Product::SmokelessPowder:
	case Product::CompactedCoal:
	case Product::Fabric:
	case Product::RifleAmmo:
	case Product::HomingAmmo:
	case Product::StunRebar:
	case Product::ShatterRebar:
	case Product::Nobelisk:
	case Product::GasNobelisk:
	case Product::PulseNobelisk:
	case Product::ClusterNobelisk:
	case Product::SteelIngot:
	case Product::AluminumScrap: return 2;
	default: return 1;
	}
}

bool IsConverted(Product product) { return product == Product::TimeCrystal || product == Product::FicsiteIngot; }

bool IsPiped(Product product) { return IsConverted(product) || (product >= Product::BiochemicalSculptor && product <= Product::AiExpansionServer) || (product >= Product::PetroleumCoke && product <= Product::FicsoniumRod); }

bool IsBlended(Product product) { return (product >= Product::BiochemicalSculptor && product <= Product::CoolingSystem) || (product >= Product::Battery && product <= Product::NonFissileUranium) || product == Product::TurboAmmo; }

bool IsEncoded(Product product) { return (product >= Product::SuperpositionOscillator && product <= Product::AiExpansionServer) || (product >= Product::PowerShard && product <= Product::FicsoniumRod); }

bool NeedsMerger(Product product) { return LanesPerLine(product) > 1 && !IsPiped(product); }

bool JoinsTwoParts(Product product) { return (product >= Product::Stator && product <= Product::AutomatedWiring) || (product >= Product::EncasedBeam && product <= Product::AiLimiter) || product == Product::AssemblyDirector || product == Product::MagneticFieldGenerator || product == Product::ElectromagneticControlRod || product == Product::AlcladSheet || product == Product::HeatSink || product == Product::BlackPowder || product == Product::PressureCube || product == Product::PlutoniumCell || (product >= Product::CompactedCoal && product <= Product::ClusterNobelisk); }

bool IsAccelerated(Product product) { return product == Product::NuclearPasta || (product >= Product::Diamond && product <= Product::PlutoniumPellet); }

bool IsManufactured(Product product) { return (product >= Product::HeavyFrame && product <= Product::AdaptiveControlUnit) || product == Product::ThermalRocket || (product >= Product::HighSpeedConnector && product <= Product::TurboMotor) || product == Product::CrystalOscillator || product == Product::SamFluctuator || product == Product::SingularityCell || product == Product::BallisticWarpDrive || product == Product::UraniumRod || product == Product::PlutoniumRod || (product >= Product::GasFilter && product <= Product::NukeNobelisk); }

bool TakesTwoOres(Product product) { return product == Product::SteelBeam || product == Product::SteelPipe || product == Product::AluminumIngot || product == Product::AluminumCasing || product == Product::SteelIngot || product == Product::NuclearPasta || product == Product::PlutoniumPellet || JoinsTwoParts(product); }

bool IsAssembled(Product product) { return LanesPerLine(product) > 1 && !TakesTwoOres(product) && !IsManufactured(product) && !IsPiped(product) && !IsAccelerated(product); }

bool StartsAtConstructor(Product product) { return product == Product::Concrete || product == Product::QuartzCrystal || product == Product::Silica || product == Product::EmptyCanister || product == Product::EmptyTank || product == Product::ReanimatedSam || product == Product::FicsiteTrigon || product == Product::SolidBiofuel || product == Product::IronRebar; }

double LineRate(Product product)
{
	switch (product)
	{
	case Product::IronPlate: return 20.0;
	case Product::Screw: return 40.0;
	case Product::CopperSheet: return 10.0;
	case Product::Wire: return 30.0;
	case Product::ReinforcedPlate: return 10.0 / 3.0;
	case Product::Rotor: return 1.6;
	case Product::Quickwire: return 60.0;
	case Product::QuartzCrystal: return 22.5;
	case Product::Silica: return 37.5;
	case Product::ModularFrame: return 2.0;
	case Product::SteelBeam: return 11.25;
	case Product::SteelPipe: return 20.0;
	case Product::Stator:
	case Product::Motor:
	case Product::VersatileFramework: return 5.0;
	case Product::SmartPlating: return 2.0;
	case Product::AutomatedWiring: return 2.5;
	case Product::EncasedBeam: return 6.0;
	case Product::CircuitBoard: return 7.5;
	case Product::AiLimiter: return 3.0;
	case Product::HeavyFrame: return 0.5;
	case Product::Computer: return 2.5;
	case Product::AssemblyDirector: return 0.75;
	case Product::ElectromagneticControlRod: return 4.0;
	case Product::HighSpeedConnector: return 60.0 / 56.0;
	case Product::Supercomputer:
	case Product::TurboMotor: return 1.875;
	case Product::RadioControlUnit: return 2.5;
	case Product::ModularEngine:
	case Product::AdaptiveControlUnit:
	case Product::MagneticFieldGenerator:
	case Product::ThermalRocket:
	case Product::CrystalOscillator:
	case Product::PressureCube:
	case Product::BallisticWarpDrive: return 1.0;
	case Product::CopperPowder:
	case Product::PlutoniumCell: return 5.0;
	case Product::AluminumIngot: return 40.0;
	case Product::AluminumCasing: return 80.0 / 3.0;
	case Product::AlcladSheet:
	case Product::BlackPowder:
	case Product::FicsiteTrigon: return 30.0;
	case Product::HeatSink: return 7.5;
	case Product::EmptyCanister:
	case Product::EmptyTank: return 60.0;
	case Product::SamFluctuator: return 10.0;
	case Product::SingularityCell: return 3.0;
	case Product::UraniumRod: return 0.4;
	case Product::PlutoniumRod: return 0.25;
	case Product::NuclearPasta: return 0.3;
	case Product::Diamond: return 3.0;
	case Product::DarkMatterCrystal: return 30.0;
	case Product::PlutoniumPellet: return 18.0;
	case Product::BiochemicalSculptor: return 2.0;
	case Product::FusedFrame: return 1.2;
	case Product::CoolingSystem: return 6.0;
	case Product::Rubber:
	case Product::Plastic:
	case Product::Battery: return 20.0;
	case Product::AluminumScrap: return 60.0;
	case Product::UraniumCell: return 25.0;
	case Product::NonFissileUranium: return 50.0;
	case Product::SuperpositionOscillator: return 5.0;
	case Product::NeuralProcessor: return 3.0;
	case Product::AiExpansionServer: return 4.0;
	case Product::TimeCrystal: return 6.0;
	case Product::FicsiteIngot: return 2.5;
	case Product::PetroleumCoke: return 60.0;
	case Product::PolymerResin: return 60.0;
	case Product::SmokelessPowder: return 20.0;
	case Product::TurboAmmo: return 60.0;
	case Product::PowerShard: return 5.0;
	case Product::AlienPowerMatrix: return 2.5;
	case Product::FicsoniumRod: return 1.5;
	case Product::CompactedCoal: return 25.0;
	case Product::Fabric: return 12.0;
	case Product::RifleAmmo: return 60.0;
	case Product::HomingAmmo: return 25.0;
	case Product::StunRebar: return 10.0;
	case Product::ShatterRebar: return 5.0;
	case Product::Nobelisk: return 10.0;
	case Product::GasNobelisk: return 5.0;
	case Product::PulseNobelisk: return 5.0;
	case Product::ClusterNobelisk: return 2.5;
	case Product::GasFilter: return 7.5;
	case Product::HazmatFilter: return 3.75;
	case Product::ExplosiveRebar: return 5.0;
	case Product::NukeNobelisk: return 0.5;
	case Product::IronIngot:
	case Product::CopperIngot: return 30.0;
	case Product::SteelIngot: return 45.0;
	case Product::SolidBiofuel: return 30.0;
	default: return 15.0;
	}
}

Catalog Without(std::initializer_list<Part> parts)
{
	Catalog catalog = FullCatalog();
	for (const Part part : parts)
	{
		catalog.Unlocked[Index(part)] = false;
	}
	return catalog;
}

Plan Make(Product product, double rate, const Catalog& catalog = FullCatalog(), bool withBuilding = true)
{
	const PlanResult result = MakePlan({product, rate, withBuilding}, catalog, Plenty());
	CHECK(std::holds_alternative<Plan>(result));
	return std::holds_alternative<Plan>(result) ? std::get<Plan>(result) : Plan{};
}

int Count(const Plan& plan, Part part)
{
	return static_cast<int>(std::count_if(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == part; }));
}

int Triangles(const Plan& plan) { return Count(plan, Part::TriangleHighLeft) + Count(plan, Part::TriangleHighRight); }

int UpperWalls(const Plan& plan)
{
	return static_cast<int>(std::count_if(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return p.Kind == Part::Wall && p.Position.Z >= 12.0; }));
}

int LowerWalls(const Plan& plan) { return Count(plan, Part::Wall) - UpperWalls(plan); }

int Inlets(const Plan& plan)
{
	return static_cast<int>(std::count_if(plan.Connections.begin(), plan.Connections.end(), [](const Connection& c) { return c.Kind == Part::Belt && !c.From.Placement; }));
}

int Outlets(const Plan& plan)
{
	return static_cast<int>(std::count_if(plan.Connections.begin(), plan.Connections.end(), [](const Connection& c) { return c.Kind == Part::Belt && !c.To.Placement; }));
}

int AmountOf(const std::vector<ItemAmount>& items, ItemId item)
{
	int total = 0;
	for (const ItemAmount& amount : items)
	{
		total += amount.Item == item ? amount.Amount : 0;
	}
	return total;
}

void ForEveryPlan(const std::function<void(const Plan&, Product, int)>& check)
{
	for (const Catalog& catalog : {FullCatalog(), Without({Part::Splitter}), Without({Part::Merger}), Without({Part::Splitter, Part::Merger})})
	{
		for (const Product product : Products)
		{
			if (NeedsMerger(product) && !catalog.Unlocked[Index(Part::Merger)])
			{
				continue;
			}
			for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
			{
				check(Make(product, LineRate(product) * lines, catalog), product, lines);
			}
		}
	}
}

Plan MakeStoreys(Product product, int linesPerStorey, int storeys, const Catalog& catalog = FullCatalog())
{
	Request request{product, LineRate(product) * linesPerStorey * storeys, true};
	request.Storeys = storeys;
	const PlanResult result = MakePlan(request, catalog, Plenty());
	CHECK(std::holds_alternative<Plan>(result));
	return std::holds_alternative<Plan>(result) ? std::get<Plan>(result) : Plan{};
}

void ForEveryStoreyPlan(const std::function<void(const Plan&, Product, int lines, int storeys)>& check)
{
	for (const Catalog& catalog : {FullCatalog(), Without({Part::Splitter}), Without({Part::Merger})})
	{
		for (const Product product : Products)
		{
			if (MaxStoreysOf({product}) == 1 || (NeedsMerger(product) && !catalog.Unlocked[Index(Part::Merger)]))
			{
				continue;
			}
			for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
			{
				for (const int storeys : {2, 3})
				{
					check(MakeStoreys(product, lines, storeys, catalog), product, lines, storeys);
				}
			}
		}
	}
}

double StoreyHeight(Product product) { return product == Product::NuclearPower ? 40.0 : IsAccelerated(product) ? 36.0 : IsConverted(product) ? 20.0 : IsBlended(product) || IsEncoded(product) ? 16.0 : IsPiped(product) ? 24.0 : IsManufactured(product) ? 20.0 : IsAssembled(product) || JoinsTwoParts(product) ? 16.0 : 12.0; }

}

TEST_CASE("TC#23 품목별 한 줄의 생산량과 철광석")
{
	const double ore[] = {30.0, 15.0, 10.0};
	const double megawatts[] = {8.0, 8.0, 12.0};
	for (std::size_t i = 0; i < 3; ++i)
	{
		const Plan plan = Make(Products[i], 1.0);
		CHECK(plan.Lines == 1);
		CHECK(Near(plan.MaxPerMinute, LineRate(Products[i])));
		CHECK(Near(plan.OrePerMinute, ore[i]));
		CHECK(Near(plan.MaxMegawatts, megawatts[i]));
	}

	Catalog doubled = FullCatalog();
	doubled.Recipes[Index(RecipeKind::IronPlate)] = ProductionRecipe{6.0, 6.0, 2.0};
	const Plan expensive = Make(Product::IronPlate, 1.0, doubled);
	CHECK(Near(expensive.MaxPerMinute, 10.0));
	CHECK(Near(expensive.OrePerMinute, 30.0));
}

TEST_CASE("TC#98 구리와 콘크리트 품목 한 줄의 생산량과 원료")
{
	const std::tuple<Product, double, double, double> expected[] = {{Product::CopperSheet, 10.0, 20.0, 8.0}, {Product::Wire, 30.0, 15.0, 8.0}, {Product::Cable, 15.0, 15.0, 12.0}, {Product::Concrete, 15.0, 45.0, 4.0}};
	for (const auto& [product, made, raw, megawatts] : expected)
	{
		const Plan plan = Make(product, 1.0);
		CHECK(plan.Lines == 1);
		CHECK(Near(plan.MaxPerMinute, made));
		CHECK(Near(plan.OrePerMinute, raw));
		CHECK(Near(plan.MaxMegawatts, megawatts));
	}
}

TEST_CASE("TC#99 콘크리트는 제련기 없이 제작기만 놓는다")
{
	for (int lines = 1; lines <= MaxLinesOf({Product::Concrete}); ++lines)
	{
		const Plan plan = Make(Product::Concrete, 15.0 * lines);
		CHECK(Count(plan, Part::Smelter) == 0);
		CHECK(Count(plan, Part::Constructor) == lines);
		CHECK(plan.DepthTiles == 4);
	}
}

TEST_CASE("TC#100 줄에 드는 것만 해제하면 된다")
{
	CHECK(std::holds_alternative<Plan>(MakePlan({Product::Concrete, 15.0, true}, Without({Part::Smelter}), Plenty())));
	for (const RecipeKind recipe : {RecipeKind::CopperIngot, RecipeKind::Wire, RecipeKind::Cable})
	{
		Catalog catalog = FullCatalog();
		catalog.Recipes[Index(recipe)].reset();
		const PlanResult result = MakePlan({Product::Cable, 15.0, true}, catalog, Plenty());
		CHECK(std::holds_alternative<Locked>(result) && std::get<Locked>(result).Missing == decltype(Locked::Missing){recipe});
	}
	const PlanResult noSmelter = MakePlan({Product::Cable, 15.0, true}, Without({Part::Smelter}), Plenty());
	CHECK(std::holds_alternative<Locked>(noSmelter) && std::get<Locked>(noSmelter).Missing == decltype(Locked::Missing){Part::Smelter});
}

TEST_CASE("TC#137 카테리움과 석영 품목 한 줄의 생산량과 원료")
{
	const std::tuple<Product, double, double, double> expected[] = {{Product::Quickwire, 60.0, 36.0, 8.0}, {Product::QuartzCrystal, 22.5, 37.5, 4.0}, {Product::Silica, 37.5, 22.5, 4.0}};
	for (const auto& [product, made, raw, megawatts] : expected)
	{
		const Plan plan = Make(product, 1.0);
		CHECK(plan.Lines == 1);
		CHECK(Near(plan.MaxPerMinute, made));
		CHECK(Near(plan.OrePerMinute, raw));
		CHECK(Near(plan.MaxMegawatts, megawatts));
		CHECK(Count(plan, Part::Smelter) == (product == Product::Quickwire ? 1 : 0));
		CHECK(Count(plan, Part::Constructor) == 1);
		CHECK(plan.DepthTiles == (product == Product::Quickwire ? 5 : 4));

		const PlanResult noSmelter = MakePlan({product, 1.0, true}, Without({Part::Smelter}), Plenty());
		CHECK(std::holds_alternative<Plan>(noSmelter) == (product != Product::Quickwire));
	}

	const std::pair<Product, RecipeKind> needed[] = {{Product::Quickwire, RecipeKind::CateriumIngot}, {Product::Quickwire, RecipeKind::Quickwire}, {Product::QuartzCrystal, RecipeKind::QuartzCrystal}, {Product::Silica, RecipeKind::Silica}};
	for (const auto& [product, recipe] : needed)
	{
		Catalog catalog = FullCatalog();
		catalog.Recipes[Index(recipe)].reset();
		const PlanResult result = MakePlan({product, 1.0, true}, catalog, Plenty());
		CHECK(std::holds_alternative<Locked>(result) && std::get<Locked>(result).Missing == decltype(Locked::Missing){recipe});
	}
}

TEST_CASE("TC#138 한 줄이 벨트 하나를 다 쓰는 품목은 줄마다 벨트가 나간다")
{
	const auto check = [](const Plan& plan, std::int32_t ore, std::int32_t product) {
		const OutsideBelts belts = OutsideBeltsOf(plan);
		CHECK(belts.Ore == ore);
		CHECK(belts.Product == product);
	};
	const Plan full = Make(Product::Quickwire, 480.0);
	check(full, 8, 8);
	CHECK(Count(full, Part::Splitter) == 0 && Count(full, Part::Merger) == 0);
	check(MakeStoreys(Product::Quickwire, 2, 3), 6, 6);
	check(Make(Product::QuartzCrystal, 180.0), 8, 4);
	check(Make(Product::Silica, 300.0), 4, 8);

	const PlanResult over = MakePlan({Product::Quickwire, 481.0, true}, FullCatalog(), Plenty());
	CHECK(std::holds_alternative<TooLarge>(over) && Near(std::get<TooLarge>(over).MaxPerMinute, 480.0));
}

TEST_CASE("TC#103 조립기 품목은 레인 둘과 조립기 한 대가 한 줄이다")
{
	const std::tuple<Product, double, double> expected[] = {{Product::ReinforcedPlate, 10.0 / 3.0, 40.0}, {Product::Rotor, 1.6, 18.0}};
	for (const auto& [product, made, ore] : expected)
	{
		CHECK(MaxLinesOf({product}) == 4);
		for (int lines = 1; lines <= 4; ++lines)
		{
			const Plan plan = Make(product, made * lines);
			CHECK(plan.Lines == lines);
			CHECK(Near(plan.MaxPerMinute, made * lines));
			CHECK(Near(plan.OrePerMinute, ore * lines));
			CHECK(Near(plan.MaxMegawatts, 35.0 * lines));
			CHECK(Count(plan, Part::Smelter) == 2 * lines);
			CHECK(Count(plan, Part::Constructor) == 3 * lines);
			CHECK(Count(plan, Part::Assembler) == lines);
			CHECK(plan.WidthTiles == 2 * lines + 1);
			CHECK(plan.DepthTiles == 9);
		}
	}

	Catalog slow = FullCatalog();
	slow.Recipes[Index(RecipeKind::ReinforcedPlate)] = ProductionRecipe{30.0, 6.0, 1.0, 12.0};
	const Plan limited = Make(Product::ReinforcedPlate, 1.0, slow);
	CHECK(Near(limited.MaxPerMinute, 2.0));
	CHECK(Near(limited.OrePerMinute, 24.0));
}

TEST_CASE("TC#104 조립기의 두 투입구에 서로 다른 재료가 하나씩 들어간다")
{
	for (const auto& [product, first] : {std::pair{Product::ReinforcedPlate, RecipeKind::IronPlate}, std::pair{Product::Rotor, RecipeKind::IronRod}})
	{
		for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
		{
			const Plan plan = Make(product, LineRate(product) * lines);
			const auto feeders = [&](std::size_t target) {
				std::vector<std::size_t> from;
				for (const Connection& belt : plan.Connections)
				{
					if (belt.Kind == Part::Belt && belt.To.Placement == target && belt.From.Placement)
					{
						from.push_back(*belt.From.Placement);
					}
				}
				return from;
			};
			std::set<std::size_t> used;
			int assemblers = 0;
			for (std::size_t i = 0; i < plan.Placements.size(); ++i)
			{
				if (plan.Placements[i].Kind != Part::Assembler)
				{
					continue;
				}
				++assemblers;
				std::multiset<RecipeKind> made;
				const std::vector<std::size_t> inputs = feeders(i);
				CHECK(inputs.size() == 2);
				for (std::size_t at : inputs)
				{
					while (plan.Placements[at].Kind == Part::Merger)
					{
						const std::vector<std::size_t> before = feeders(at);
						CHECK(before.size() == 1);
						if (before.size() != 1)
						{
							break;
						}
						at = before[0];
					}
					CHECK(plan.Placements[at].Kind == Part::Constructor && plan.Placements[at].Recipe);
					CHECK(used.insert(at).second);
					made.insert(plan.Placements[at].Recipe.value_or(RecipeKind::Count));
				}
				CHECK((made == std::multiset<RecipeKind>{first, RecipeKind::Screw}));
			}
			CHECK(assemblers == lines);
		}
	}
}

TEST_CASE("TC#146 모듈식 프레임은 레인 셋과 조립기 두 대가 한 줄이다")
{
	CHECK(MaxLinesOf({Product::ModularFrame}) == 2);
	for (int lines = 1; lines <= 2; ++lines)
	{
		const Plan plan = Make(Product::ModularFrame, 2.0 * lines);
		CHECK(plan.Lines == lines);
		CHECK(Near(plan.MaxPerMinute, 2.0 * lines));
		CHECK(Near(plan.OrePerMinute, 48.0 * lines));
		CHECK(Near(plan.MaxMegawatts, 58.0 * lines));
		CHECK(Count(plan, Part::Smelter) == 3 * lines);
		CHECK(Count(plan, Part::Constructor) == 4 * lines);
		CHECK(Count(plan, Part::Assembler) == 2 * lines);
		CHECK(plan.WidthTiles == 3 * lines + 1);
		CHECK(plan.DepthTiles == 12);
	}

	Catalog slow = FullCatalog();
	slow.Recipes[Index(RecipeKind::ReinforcedPlate)] = ProductionRecipe{40.0, 6.0, 1.0, 12.0};
	const Plan limited = Make(Product::ModularFrame, 1.0, slow);
	CHECK(Near(limited.MaxPerMinute, 1.0));
	CHECK(Near(limited.OrePerMinute, 24.0));

	const PlanResult over = MakePlan({Product::ModularFrame, 4.1, true}, FullCatalog(), Plenty());
	CHECK(std::holds_alternative<TooLarge>(over) && Near(std::get<TooLarge>(over).MaxPerMinute, 4.0));
	for (const RecipeKind recipe : {RecipeKind::ModularFrame, RecipeKind::ReinforcedPlate, RecipeKind::Screw, RecipeKind::IronRod, RecipeKind::IronPlate, RecipeKind::IronIngot})
	{
		Catalog catalog = FullCatalog();
		catalog.Recipes[Index(recipe)].reset();
		const PlanResult result = MakePlan({Product::ModularFrame, 1.0, true}, catalog, Plenty());
		CHECK(std::holds_alternative<Locked>(result) && std::get<Locked>(result).Missing == decltype(Locked::Missing){recipe});
	}
	Catalog noFrame = FullCatalog();
	noFrame.Recipes[Index(RecipeKind::ModularFrame)].reset();
	CHECK(std::holds_alternative<Plan>(MakePlan({Product::ReinforcedPlate, 1.0, true}, noFrame, Plenty())));
}

TEST_CASE("TC#147 둘째 조립기는 첫 조립기의 강화 철판과 셋째 레인의 철 막대를 받는다")
{
	for (int lines = 1; lines <= MaxLinesOf({Product::ModularFrame}); ++lines)
	{
		const Plan plan = Make(Product::ModularFrame, 2.0 * lines);
		const auto isJunction = [&](std::size_t at) { return plan.Placements[at].Kind == Part::Merger || plan.Placements[at].Kind == Part::Splitter; };
		const auto madeInto = [&](std::size_t target) {
			std::multiset<RecipeKind> made;
			std::vector<std::size_t> open = {target};
			while (!open.empty())
			{
				const std::size_t to = open.back();
				open.pop_back();
				for (const Connection& belt : plan.Connections)
				{
					if (belt.Kind != Part::Belt || belt.To.Placement != to || !belt.From.Placement)
					{
						continue;
					}
					const std::size_t from = *belt.From.Placement;
					if (isJunction(from))
					{
						open.push_back(from);
					}
					else
					{
						made.insert(plan.Placements[from].Recipe.value_or(RecipeKind::Count));
					}
				}
			}
			return made;
		};
		int plates = 0;
		int frames = 0;
		for (std::size_t i = 0; i < plan.Placements.size(); ++i)
		{
			if (plan.Placements[i].Kind != Part::Assembler)
			{
				continue;
			}
			const bool isFrame = plan.Placements[i].Recipe == RecipeKind::ModularFrame;
			(isFrame ? frames : plates) += 1;
			CHECK((madeInto(i) == (isFrame ? std::multiset<RecipeKind>{RecipeKind::ReinforcedPlate, RecipeKind::IronRod} : std::multiset<RecipeKind>{RecipeKind::IronPlate, RecipeKind::Screw})));
		}
		CHECK(plates == lines && frames == lines);
	}
}

TEST_CASE("TC#149 강철 품목은 주조소와 제작기가 한 줄이고 두 원료를 따로 센다")
{
	const std::tuple<Product, RecipeKind, double, double> expected[] = {{Product::SteelBeam, RecipeKind::SteelBeam, 11.25, 45.0}, {Product::SteelPipe, RecipeKind::SteelPipe, 20.0, 30.0}};
	for (const auto& [product, last, made, ore] : expected)
	{
		CHECK(MaxLinesOf({product}) == 4);
		for (int lines = 1; lines <= 4; ++lines)
		{
			const Plan plan = Make(product, made * lines);
			CHECK(plan.Lines == lines);
			CHECK(Near(plan.MaxPerMinute, made * lines));
			CHECK(Near(plan.OrePerMinute, ore * lines));
			CHECK(Near(plan.SecondOrePerMinute, ore * lines));
			CHECK(Near(plan.MaxMegawatts, 20.0 * lines));
			CHECK(Count(plan, Part::Foundry) == lines);
			CHECK(Count(plan, Part::Constructor) == lines);
			CHECK(Count(plan, Part::Smelter) + Count(plan, Part::Assembler) == 0);
			CHECK(plan.WidthTiles == 2 * lines + 1);
			CHECK(plan.DepthTiles == 5);
		}
		CHECK(std::get<Locked>(MakePlan({product, 1.0, true}, Without({Part::Foundry}), Plenty())).Missing == decltype(Locked::Missing){Part::Foundry});
		CHECK(std::get<Locked>(MakePlan({product, 1.0, true}, Without({Part::Merger}), Plenty())).Missing == decltype(Locked::Missing){Part::Merger});
		CHECK(std::holds_alternative<Plan>(MakePlan({product, 1.0, true}, Without({Part::Smelter, Part::Assembler}), Plenty())));
		for (const RecipeKind recipe : {RecipeKind::SteelIngot, last})
		{
			Catalog catalog = FullCatalog();
			catalog.Recipes[Index(recipe)].reset();
			const PlanResult result = MakePlan({product, 1.0, true}, catalog, Plenty());
			CHECK(std::holds_alternative<Locked>(result) && std::get<Locked>(result).Missing == decltype(Locked::Missing){recipe});
		}
	}
	CHECK(std::holds_alternative<Plan>(MakePlan({Product::IronPlate, 1.0, true}, Without({Part::Foundry}), Plenty())));
	CHECK(Near(Make(Product::ReinforcedPlate, 1.0).SecondOrePerMinute, 0.0));

	Catalog uneven = FullCatalog();
	uneven.Recipes[Index(RecipeKind::SteelIngot)] = ProductionRecipe{4.0, 2.0, 3.0, 4.0};
	const Plan plan = Make(Product::SteelPipe, 20.0, uneven);
	CHECK(Near(plan.MaxPerMinute, 20.0));
	CHECK(Near(plan.OrePerMinute, 20.0));
	CHECK(Near(plan.SecondOrePerMinute, 40.0));

	Catalog hungry = FullCatalog();
	hungry.Recipes[Index(RecipeKind::SteelIngot)] = ProductionRecipe{4.0, 3.0, 3.0, 6.0};
	CHECK(Near(Make(Product::SteelBeam, 1.0, hungry).SecondOrePerMinute, 60.0));
	CHECK(Near(Make(Product::SteelBeam, 1.0, hungry).MaxPerMinute, 7.5));
}

TEST_CASE("TC#175 부품 둘을 받는 품목은 조립기 한 대가 한 줄이고 두 부품을 따로 센다")
{
	const std::tuple<Product, RecipeKind, double, double, double> expected[] = {{Product::Stator, RecipeKind::Stator, 5.0, 15.0, 40.0}, {Product::Motor, RecipeKind::Motor, 5.0, 10.0, 10.0}, {Product::SmartPlating, RecipeKind::SmartPlating, 2.0, 2.0, 2.0},
		{Product::VersatileFramework, RecipeKind::VersatileFramework, 5.0, 2.5, 30.0}, {Product::AutomatedWiring, RecipeKind::AutomatedWiring, 2.5, 2.5, 50.0},
		{Product::EncasedBeam, RecipeKind::EncasedBeam, 6.0, 18.0, 36.0}, {Product::CircuitBoard, RecipeKind::CircuitBoard, 7.5, 15.0, 30.0}, {Product::AiLimiter, RecipeKind::AiLimiter, 3.0, 15.0, 60.0},
		{Product::AssemblyDirector, RecipeKind::AssemblyDirector, 0.75, 1.5, 0.75}, {Product::MagneticFieldGenerator, RecipeKind::MagneticFieldGenerator, 1.0, 2.5, 1.0},
		{Product::ElectromagneticControlRod, RecipeKind::ElectromagneticControlRod, 4.0, 6.0, 4.0}};
	for (const auto& [product, recipe, made, first, second] : expected)
	{
		CHECK(MaxLinesOf({product}) == 4);
		for (int lines = 1; lines <= 4; ++lines)
		{
			const Plan plan = Make(product, made * lines);
			CHECK(plan.Lines == lines);
			CHECK(Near(plan.MaxPerMinute, made * lines));
			CHECK(Near(plan.OrePerMinute, first * lines));
			CHECK(Near(plan.SecondOrePerMinute, second * lines));
			CHECK(Near(plan.MaxMegawatts, 15.0 * lines));
			CHECK(Count(plan, Part::Assembler) == lines);
			CHECK(Count(plan, Part::Smelter) + Count(plan, Part::Constructor) + Count(plan, Part::Foundry) + Count(plan, Part::Splitter) == 0);
			CHECK(plan.WidthTiles == 2 * lines + 1);
			CHECK(plan.DepthTiles == 4);
		}
		for (const Part part : {Part::Assembler, Part::Merger})
		{
			CHECK(std::get<Locked>(MakePlan({product, 1.0, true}, Without({part}), Plenty())).Missing == decltype(Locked::Missing){part});
		}
		CHECK(std::holds_alternative<Plan>(MakePlan({product, 1.0, true}, Without({Part::Smelter, Part::Constructor, Part::Foundry}), Plenty())));
		Catalog catalog = FullCatalog();
		catalog.Recipes[Index(recipe)].reset();
		const PlanResult result = MakePlan({product, 1.0, true}, catalog, Plenty());
		CHECK(std::holds_alternative<Locked>(result) && std::get<Locked>(result).Missing == decltype(Locked::Missing){recipe});
	}

	Catalog hungry = FullCatalog();
	hungry.Recipes[Index(RecipeKind::Stator)] = ProductionRecipe{12.0, 3.0, 1.0, 24.0};
	CHECK(Near(Make(Product::Stator, 1.0, hungry).SecondOrePerMinute, 60.0));
	CHECK(Near(Make(Product::Stator, 1.0, hungry).MaxPerMinute, 2.5));
}

Catalog WithFasterBelts(std::initializer_list<std::size_t> unlocked)
{
	Catalog catalog = FullCatalog();
	catalog.FasterBelts = {{false, 120.0, {{Quick, 1}}, {{Quick, 2}}}, {false, 270.0, {{Faster, 1}}, {{Faster, 2}}}, {false, 480.0, {{Fastest, 1}}, {{Fastest, 2}}}};
	for (const std::size_t grade : unlocked)
	{
		catalog.FasterBelts[grade - 1].Unlocked = true;
	}
	return catalog;
}

TEST_CASE("TC#301 제조기 품목은 제조기 한 대가 한 줄이고 재료마다 양을 따로 센다")
{
	struct Expected
	{
		Product Item;
		RecipeKind Recipe;
		double Made;
		std::vector<double> Raws;
	};
	const Expected expected[] = {{Product::HeavyFrame, RecipeKind::HeavyFrame, 0.5, {2.5, 10.0, 2.5, 60.0}}, {Product::Computer, RecipeKind::Computer, 2.5, {10.0, 20.0, 40.0}}, {Product::ModularEngine, RecipeKind::ModularEngine, 1.0, {2.0, 15.0, 2.0}}, {Product::AdaptiveControlUnit, RecipeKind::AdaptiveControlUnit, 1.0, {5.0, 5.0, 1.0, 2.0}},
		{Product::ThermalRocket, RecipeKind::ThermalRocket, 1.0, {2.5, 1.0, 3.0, 1.0}}, {Product::HighSpeedConnector, RecipeKind::HighSpeedConnector, 60.0 / 56.0, {60.0, 600.0 / 56.0, 60.0 / 56.0}}, {Product::Supercomputer, RecipeKind::Supercomputer, 1.875, {7.5, 3.75, 5.625, 52.5}},
		{Product::RadioControlUnit, RecipeKind::RadioControlUnit, 2.5, {40.0, 1.25, 2.5}}, {Product::TurboMotor, RecipeKind::TurboMotor, 1.875, {7.5, 3.75, 7.5, 45.0}}};
	for (const auto& [product, recipe, made, raws] : expected)
	{
		CHECK(MaxLinesOf({product}) == 2);
		for (int lines = 1; lines <= 2; ++lines)
		{
			const Plan plan = Make(product, made * lines);
			CHECK(plan.Lines == lines);
			CHECK(Near(plan.MaxPerMinute, made * lines));
			const std::vector<double> planned = RawsPerMinute(plan);
			CHECK(planned.size() == raws.size());
			for (std::size_t raw = 0; raw < planned.size(); ++raw)
			{
				CHECK(Near(planned[raw], raws.at(raw) * lines));
			}
			CHECK(Near(plan.MaxMegawatts, 55.0 * lines));
			CHECK(Count(plan, Part::Manufacturer) == lines);
			CHECK(Count(plan, Part::Smelter) + Count(plan, Part::Constructor) + Count(plan, Part::Assembler) + Count(plan, Part::Foundry) + Count(plan, Part::Splitter) == 0);
			CHECK(plan.WidthTiles == 4 * lines + 1);
			CHECK(plan.DepthTiles == 5);
		}
		for (const Part part : {Part::Manufacturer, Part::Merger})
		{
			CHECK(std::get<Locked>(MakePlan({product, 0.1, true}, Without({part}), Plenty())).Missing == decltype(Locked::Missing){part});
		}
		CHECK(std::holds_alternative<Plan>(MakePlan({product, 0.1, true}, Without({Part::Smelter, Part::Constructor, Part::Assembler, Part::Foundry}), Plenty())));
		Catalog catalog = FullCatalog();
		catalog.Recipes[Index(recipe)].reset();
		const PlanResult result = MakePlan({product, 0.1, true}, catalog, Plenty());
		CHECK(std::holds_alternative<Locked>(result) && std::get<Locked>(result).Missing == decltype(Locked::Missing){recipe});
	}
	CHECK(std::holds_alternative<Plan>(MakePlan({Product::Stator, 1.0, true}, Without({Part::Manufacturer}), Plenty())));

	for (const std::size_t more : {std::size_t{0}, std::size_t{1}})
	{
		Catalog hungry = FullCatalog();
		hungry.Recipes[Index(RecipeKind::AdaptiveControlUnit)]->MoreInputsPerCycle[more] = 120.0;
		const Plan plan = Make(Product::AdaptiveControlUnit, 0.1, hungry);
		CHECK(Near(plan.MaxPerMinute, 0.5) && Near(RawsPerMinute(plan)[2 + more], 60.0) && Near(plan.OrePerMinute, 2.5));
	}
	CHECK(RawsPerMinute(Make(Product::IronPlate, 20.0)) == std::vector<double>{30.0});
	CHECK(RawsPerMinute(Make(Product::Motor, 5.0)).size() == 2);
}

TEST_CASE("TC#318 우주 엘리베이터 4단계 부품은 화면에 보이는 한 줄의 생산량으로 한 줄을 짓는다")
{
	for (const auto& [product, shown, made] : std::initializer_list<std::tuple<Product, double, double>>{{Product::AssemblyDirector, 0.8, 0.75}, {Product::MagneticFieldGenerator, 1.0, 1.0}, {Product::ThermalRocket, 1.0, 1.0}})
	{
		const Plan plan = Make(product, shown);
		CHECK(plan.Lines == 1 && Near(plan.MaxPerMinute, made));
		CHECK(Near(*LineRateOf({product}, FullCatalog()), made));
		CHECK(RecipeStepsOf({product}, FullCatalog()).size() == 1);
	}
}

TEST_CASE("TC#320 우주 엘리베이터 4단계 부품의 재료는 화면에 보이는 한 줄의 생산량으로 한 줄을 짓고 빠른 벨트에서 기계의 속도까지 만든다")
{
	for (const auto& [product, shown, made, most] : std::initializer_list<std::tuple<Product, double, double, double>>{{Product::ElectromagneticControlRod, 4.0, 4.0, 4.0}, {Product::HighSpeedConnector, 1.1, 60.0 / 56.0, 3.75}, {Product::Supercomputer, 1.9, 1.875, 1.875}, {Product::RadioControlUnit, 2.5, 2.5, 2.5}, {Product::TurboMotor, 1.9, 1.875, 1.875}})
	{
		const Plan plan = Make(product, shown);
		CHECK(plan.Lines == 1 && Near(plan.MaxPerMinute, made));
		CHECK(Near(Make(product, 0.1, WithFasterBelts({1, 2, 3})).MaxPerMinute, most));
	}
}

TEST_CASE("TC#328 우주 엘리베이터 5단계 부품과 고체 재료는 정한 기계로 한 줄을 짓고 빠른 벨트에서 기계의 속도까지 만든다")
{
	struct Expected
	{
		Product Item;
		double Made;
		double Most;
		const char* Machines;
		std::vector<double> Raws;
	};
	const std::pair<char, Part> machines[] = {{'S', Part::Smelter}, {'F', Part::Foundry}, {'C', Part::Constructor}, {'A', Part::Assembler}, {'M', Part::Manufacturer}};
	const Expected expected[] = {
		{Product::CopperPowder, 5.0, 5.0, "SC", {30.0}},
		{Product::AluminumIngot, 40.0, 60.0, "F", {60.0, 50.0}},
		{Product::AluminumCasing, 80.0 / 3.0, 40.0, "FC", {60.0, 50.0}},
		{Product::AlcladSheet, 30.0, 30.0, "A", {30.0, 10.0}},
		{Product::HeatSink, 7.5, 7.5, "A", {37.5, 22.5}},
		{Product::EmptyCanister, 60.0, 60.0, "C", {30.0}},
		{Product::EmptyTank, 60.0, 60.0, "C", {60.0}},
		{Product::BlackPowder, 30.0, 30.0, "A", {15.0, 15.0}},
		{Product::CrystalOscillator, 1.0, 1.0, "M", {18.0, 14.0, 2.5}},
		{Product::PressureCube, 1.0, 1.0, "A", {1.0, 2.0}},
		{Product::ReanimatedSam, 15.0, 30.0, "C", {60.0}},
		{Product::SamFluctuator, 10.0, 10.0, "M", {60.0, 50.0, 30.0}},
		{Product::FicsiteTrigon, 30.0, 30.0, "C", {10.0}},
		{Product::SingularityCell, 3.0, 10.0, "M", {0.3, 6.0, 30.0, 60.0}},
		{Product::BallisticWarpDrive, 1.0, 1.0, "M", {1.0, 5.0, 2.0, 40.0}},
		{Product::UraniumRod, 0.4, 0.4, "M", {20.0, 1.2, 2.0}},
		{Product::PlutoniumCell, 5.0, 5.0, "A", {10.0, 20.0}},
		{Product::PlutoniumRod, 0.25, 0.25, "M", {7.5, 4.5, 1.5, 2.5}}};
	for (const auto& [product, made, most, used, raws] : expected)
	{
		const std::string machine = used;
		// 화면은 소수 한 자리까지 올려 보인다.
		const Plan plan = Make(product, std::round(made * 10.0) / 10.0);
		CHECK(plan.Lines == 1 && Near(plan.MaxPerMinute, made));
		CHECK(Near(Make(product, 0.1, WithFasterBelts({1, 2, 3})).MaxPerMinute, most));
		const std::vector<double> planned = RawsPerMinute(plan);
		CHECK(planned.size() == raws.size());
		for (std::size_t raw = 0; raw < planned.size(); ++raw)
		{
			CHECK(Near(planned[raw], raws.at(raw)));
		}
		for (const auto& [letter, part] : machines)
		{
			CHECK(Count(plan, part) == (machine.find(letter) != std::string::npos ? 1 : 0));
		}
	}
}

TEST_CASE("TC#362 중간 재료와 소모품은 기계 한 대로 한 줄을 짓고 표의 양을 쓴다")
{
	Catalog catalog = FullCatalog();
	catalog.Recipes[Index(RecipeKind::PolyesterFabric)] = ProductionRecipe{2.0, 1.0, 1.0, 1.0};
	Catalog quick = catalog;
	quick.FasterBelts = WithFasterBelts({1, 2, 3}).FasterBelts;
	struct Expected
	{
		Product Item;
		RecipeKind Recipe;
		Part Machine;
		double Made;
		double Most;
		std::vector<double> Raws;
		double FluidOut;
	};
	const Expected expected[] = {
		{Product::PetroleumCoke, RecipeKind::PetroleumCoke, Part::OilRefinery, 60.0, 120.0, {20.0}, 0.0},
		{Product::PolymerResin, RecipeKind::PolymerResin, Part::OilRefinery, 60.0, 130.0, {360.0 / 13.0}, 120.0 / 13.0},
		{Product::SmokelessPowder, RecipeKind::SmokelessPowder, Part::OilRefinery, 20.0, 20.0, {20.0, 10.0}, 0.0},
		{Product::TurboAmmo, RecipeKind::TurboAmmo, Part::Blender, 60.0, 250.0, {30.0, 3.6, 3.6}, 0.0},
		{Product::PowerShard, RecipeKind::PowerShard, Part::QuantumEncoder, 5.0, 5.0, {10.0, 10.0, 60.0, 60.0}, 60.0},
		{Product::AlienPowerMatrix, RecipeKind::AlienPowerMatrix, Part::QuantumEncoder, 2.5, 2.5, {12.5, 7.5, 7.5, 60.0}, 60.0},
		{Product::FicsoniumRod, RecipeKind::FicsoniumRod, Part::QuantumEncoder, 1.5, 2.5, {3.0, 3.0, 60.0, 30.0}, 30.0},
		{Product::CompactedCoal, RecipeKind::CompactedCoal, Part::Assembler, 25.0, 25.0, {25.0, 25.0}, 0.0},
		{Product::Fabric, RecipeKind::Fabric, Part::Assembler, 12.0, 15.0, {12.0, 60.0}, 0.0},
		{Product::RifleAmmo, RecipeKind::RifleAmmo, Part::Assembler, 60.0, 75.0, {12.0, 8.0}, 0.0},
		{Product::HomingAmmo, RecipeKind::HomingAmmo, Part::Assembler, 25.0, 25.0, {50.0, 2.5}, 0.0},
		{Product::StunRebar, RecipeKind::StunRebar, Part::Assembler, 10.0, 10.0, {10.0, 50.0}, 0.0},
		{Product::ShatterRebar, RecipeKind::ShatterRebar, Part::Assembler, 5.0, 5.0, {10.0, 15.0}, 0.0},
		{Product::Nobelisk, RecipeKind::Nobelisk, Part::Assembler, 10.0, 10.0, {20.0, 20.0}, 0.0},
		{Product::GasNobelisk, RecipeKind::GasNobelisk, Part::Assembler, 5.0, 5.0, {5.0, 50.0}, 0.0},
		{Product::PulseNobelisk, RecipeKind::PulseNobelisk, Part::Assembler, 5.0, 5.0, {5.0, 1.0}, 0.0},
		{Product::ClusterNobelisk, RecipeKind::ClusterNobelisk, Part::Assembler, 2.5, 2.5, {7.5, 10.0}, 0.0},
		{Product::GasFilter, RecipeKind::GasFilter, Part::Manufacturer, 7.5, 7.5, {15.0, 30.0, 15.0}, 0.0},
		{Product::HazmatFilter, RecipeKind::HazmatFilter, Part::Manufacturer, 3.75, 3.75, {3.75, 30.0, 3.75}, 0.0},
		{Product::ExplosiveRebar, RecipeKind::ExplosiveRebar, Part::Manufacturer, 5.0, 5.0, {10.0, 10.0, 10.0}, 0.0},
		{Product::NukeNobelisk, RecipeKind::NukeNobelisk, Part::Manufacturer, 0.5, 0.5, {2.5, 10.0, 5.0, 3.0}, 0.0},
		{Product::SolidBiofuel, RecipeKind::SolidBiofuel, Part::Constructor, 30.0, 60.0, {60.0}, 0.0},
		{Product::IronRebar, RecipeKind::IronRebar, Part::Constructor, 15.0, 15.0, {15.0}, 0.0},
		{Product::Fabric, RecipeKind::PolyesterFabric, Part::OilRefinery, 30.0, 30.0, {30.0, 30.0}, 0.0}};
	for (const Expected& one : expected)
	{
		const Request request = WithRecipe({one.Item, 0.1}, one.Recipe);
		const Plan plan = std::get<Plan>(MakePlan(request, catalog, Plenty()));
		CHECK(plan.Lines == 1 && Near(plan.MaxPerMinute, one.Made) && Near(plan.ByproductPerMinute, one.FluidOut));
		const std::vector<double> raws = RawsPerMinute(plan);
		CHECK(std::equal(raws.begin(), raws.end(), one.Raws.begin(), one.Raws.end(), Near));
		CHECK(Near(LineRateOf(request, quick).value_or(0.0), one.Most));
		CHECK(Count(plan, one.Machine) == 1 && std::count_if(plan.Placements.begin(), plan.Placements.end(), [](const Placement& part) { return IsMachine(part.Kind); }) == 1);
		CHECK(RecipeStepsOf(request, catalog).size() == 1 && RecipeStepsOf(request, catalog)[0].Choices.size() == (one.Item == Product::Fabric ? 2 : 1));
		Catalog locked = catalog;
		locked.Unlocked[Index(one.Machine)] = false;
		const PlanResult result = MakePlan(request, locked, Plenty());
		CHECK(std::holds_alternative<Locked>(result) && std::get<Locked>(result).Missing == decltype(Locked::Missing){one.Machine});
	}
}

TEST_CASE("TC#365 변환기 한 대가 한 줄이고 레시피의 양과 최대 전력을 따르며 벨트가 재료의 순서대로 닿는다")
{
	Catalog catalog = FullCatalog();
	catalog.Recipes[Index(RecipeKind::AluminumFicsiteIngot)] = ProductionRecipe{2.0, 2.0, 1.0, 4.0, {}, false, 0.0, 400.0};
	catalog.Recipes[Index(RecipeKind::CateriumFicsiteIngot)] = ProductionRecipe{4.0, 3.0, 1.0, 4.0, {}, false, 0.0, 400.0};
	catalog.Recipes[Index(RecipeKind::PinkDiamond)] = ProductionRecipe{4.0, 8.0, 1.0, 3.0, {}, false, 0.0, 400.0};
	Catalog quick = catalog;
	quick.FasterBelts = WithFasterBelts({1, 2, 3}).FasterBelts;
	struct Expected
	{
		Product Item;
		RecipeKind Recipe;
		double Made;
		double Most;
		std::vector<double> Raws;
	};
	const Expected expected[] = {
		{Product::TimeCrystal, RecipeKind::TimeCrystal, 6.0, 6.0, {12.0}},
		{Product::FicsiteIngot, RecipeKind::FicsiteIngot, 2.5, 10.0, {10.0, 60.0}},
		{Product::FicsiteIngot, RecipeKind::AluminumFicsiteIngot, 15.0, 30.0, {30.0, 60.0}},
		{Product::FicsiteIngot, RecipeKind::CateriumFicsiteIngot, 15.0, 15.0, {45.0, 60.0}},
		{Product::Diamond, RecipeKind::PinkDiamond, 7.5, 15.0, {60.0, 22.5}}};
	for (const Expected& one : expected)
	{
		Request request = WithRecipe({one.Item, one.Made * 2.0}, one.Recipe);
		CHECK(MaxLinesOf(request) == 2 && MaxStoreysOf(request) == 1);
		CHECK(Near(LineRateOf(request, quick).value_or(0.0), one.Most));
		request.Storeys = 3;
		const Plan plan = std::get<Plan>(MakePlan(request, catalog, Plenty()));
		CHECK(plan.Lines == 2 && plan.Storeys == 1 && plan.WidthTiles == 7 && plan.DepthTiles == 4 && Near(plan.TopMeters, 20.0));
		CHECK(Near(plan.MaxPerMinute, one.Made * 2.0) && Near(plan.MaxMegawatts, 800.0) && Near(plan.ByproductPerMinute, 0.0));
		CHECK(Count(plan, Part::Converter) == 2 && OccupiedHeightMeters(plan) >= 20.0);
		Request bare = request;
		bare.WithBuilding = false;
		CHECK(Near(OccupiedHeightMeters(std::get<Plan>(MakePlan(bare, catalog, Plenty()))), 18.0));
		const std::vector<double> raws = RawsPerMinute(plan);
		CHECK(std::equal(raws.begin(), raws.end(), one.Raws.begin(), one.Raws.end(), [](double all, double line) { return Near(all, line * 2.0); }));
		const OutsideBelts belts = OutsideBeltsOf(plan);
		CHECK(belts.Water == 0 && belts.FluidOut == 0 && Count(plan, Part::PipeWallHole) == 0);
		std::vector<Connection> inlets;
		std::copy_if(plan.Connections.begin(), plan.Connections.end(), std::back_inserter(inlets), [](const Connection& c) { return c.Kind == Part::Belt && !c.From.Placement; });
		std::sort(inlets.begin(), inlets.end(), [](const Connection& a, const Connection& b) { return a.From.Position.Y < b.From.Position.Y; });
		CHECK(inlets.size() == one.Raws.size() * 2);
		for (std::size_t order = 0; order < inlets.size(); ++order)
		{
			const Placement& machine = plan.Placements[*inlets[order].To.Placement];
			const Vector& port = inlets[order].To.Position;
			CHECK(machine.Kind == Part::Converter && Near(port.X - machine.Position.X, -6.8) && Near(port.Y - machine.Position.Y, order % one.Raws.size() == 0 ? -2.0 : 2.0));
			CHECK(Near(inlets[order].From.Position.Y, port.Y) && Near(port.Z, 1.0));
		}
		Catalog locked = catalog;
		locked.Unlocked[Index(Part::Converter)] = false;
		CHECK(std::get<Locked>(MakePlan(request, locked, Plenty())).Missing == decltype(Locked::Missing){Part::Converter});
		locked = catalog;
		for (const Part part : {Part::Pipe, Part::PipeWallHole, Part::Splitter, Part::Merger, Part::ParticleAccelerator})
		{
			locked.Unlocked[Index(part)] = false;
		}
		CHECK(std::holds_alternative<Plan>(MakePlan(request, locked, Plenty())));
	}
}

TEST_CASE("TC#330 핵 파스타는 입자 가속기 한 대가 건물 하나를 쓴다")
{
	const Request request{Product::NuclearPasta, 0.3, true};
	CHECK(MaxLinesOf(request) == 1 && MaxStoreysOf({Product::NuclearPasta}) == 1);
	const Plan plan = Make(Product::NuclearPasta, 0.3);
	CHECK(plan.Lines == 1 && plan.Storeys == 1 && plan.BeltGrade == 0);
	CHECK(Near(plan.MaxPerMinute, 0.3) && Near(plan.MaxMegawatts, 1500.0));
	CHECK(plan.WidthTiles == 6 && plan.DepthTiles == 5 && Near(plan.TopMeters, 36.0));
	CHECK(plan.Raws.size() == 2 && Near(plan.Raws[0].PerMinute, 60.0) && Near(plan.Raws[1].PerMinute, 0.3));
	const Plan quick = Make(Product::NuclearPasta, 0.5, WithFasterBelts({1, 2, 3}));
	CHECK(quick.BeltGrade == 1 && Near(quick.MaxPerMinute, 0.5) && Near(quick.Raws[0].PerMinute, 100.0));
	Request tall = request;
	tall.Storeys = 3;
	CHECK(std::get<Plan>(MakePlan(tall, FullCatalog(), Plenty())).Storeys == 1);
	CHECK(std::holds_alternative<TooLarge>(MakePlan({Product::NuclearPasta, 0.4, true}, FullCatalog(), Plenty())));
	for (const Part part : {Part::ParticleAccelerator, Part::Merger})
	{
		CHECK(std::get<Locked>(MakePlan(request, Without({part}), Plenty())).Missing == decltype(Locked::Missing){part});
	}

	// 왼쪽 벨트가 첫 재료이고, 앞의 두 투입구로 하나씩 들어간다.
	std::map<double, double> ports;
	for (const Connection& belt : plan.Connections)
	{
		if (belt.Kind != Part::Belt || belt.From.Placement)
		{
			continue;
		}
		Endpoint end = belt.To;
		for (int step = 0; step < 4 && plan.Placements[*end.Placement].Kind != Part::ParticleAccelerator; ++step)
		{
			end = std::find_if(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& c) { return c.Kind == Part::Belt && c.From.Placement == end.Placement; })->To;
		}
		ports[belt.From.Position.Y] = end.Position.Y;
	}
	const std::map<double, double> wantedPorts = {{4.0, 4.0}, {12.0, 8.0}};
	CHECK(ports == wantedPorts);

	std::set<double> windows;
	for (const Placement& p : plan.Placements)
	{
		if (p.Kind == Part::WindowWall && p.Position.Z < plan.TopMeters)
		{
			windows.insert(p.Position.Z);
		}
	}
	const std::set<double> wantedWindows = {8.0, 20.0, 32.0};
	CHECK(windows == wantedWindows);
}

TEST_CASE("TC#334 유체는 파이프의 한도를 따르고 혼합기와 정제소 한 대가 한 줄이다")
{
	Catalog catalog = WithFasterBelts({1, 2, 3});
	catalog.Recipes[Index(RecipeKind::CoolingDevice)] = ProductionRecipe{24.0, 4.0, 2.0, 1.0, {24.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::HeatFusedFrame)] = ProductionRecipe{20.0, 1.0, 1.0, 50.0, {8.0, 10.0}};
	catalog.Recipes[Index(RecipeKind::RecycledPlastic)] = ProductionRecipe{12.0, 6.0, 12.0, 6.0};
	catalog.Recipes[Index(RecipeKind::RecycledRubber)] = ProductionRecipe{12.0, 6.0, 12.0, 6.0};
	struct Case
	{
		Product Item;
		RecipeKind Recipe;
		Part Machine;
		double Slow;
		double Rate;
		std::size_t Grade;
		std::vector<double> Raws;
		double Megawatts;
	};
	const Case cases[] = {
		{Product::BiochemicalSculptor, RecipeKind::BiochemicalSculptor, Part::Blender, 2.0, 2.0, 0, {0.5, 40.0, 10.0}, 75.0},
		{Product::FusedFrame, RecipeKind::FusedFrame, Part::Blender, 1.2, 1.5, 1, {1.5, 75.0, 37.5}, 75.0},
		{Product::CoolingSystem, RecipeKind::CoolingSystem, Part::Blender, 6.0, 6.0, 0, {12.0, 12.0, 30.0, 150.0}, 75.0},
		{Product::Rubber, RecipeKind::Rubber, Part::OilRefinery, 20.0, 20.0, 0, {40.0, 40.0}, 30.0},
		{Product::Plastic, RecipeKind::Plastic, Part::OilRefinery, 20.0, 20.0, 0, {60.0, 20.0}, 30.0},
		{Product::CoolingSystem, RecipeKind::CoolingDevice, Part::Blender, 5.0, 5.0, 0, {10.0, 2.5, 60.0}, 75.0},
		{Product::FusedFrame, RecipeKind::HeatFusedFrame, Part::Blender, 1.2, 3.0, 2, {3.0, 150.0, 24.0, 30.0}, 75.0},
		{Product::Plastic, RecipeKind::RecycledPlastic, Part::OilRefinery, 60.0, 60.0, 0, {30.0, 30.0}, 30.0},
		{Product::Rubber, RecipeKind::RecycledRubber, Part::OilRefinery, 60.0, 60.0, 0, {30.0, 30.0}, 30.0},
	};
	for (const Case& one : cases)
	{
		const Request request = WithRecipe({one.Item, one.Rate}, one.Recipe);
		const Plan plan = std::get<Plan>(MakePlan(request, catalog, Plenty()));
		CHECK(plan.Lines == 1 && plan.BeltGrade == one.Grade && Near(plan.MaxPerMinute, one.Rate) && Near(plan.MaxMegawatts, one.Megawatts));
		CHECK(Count(plan, one.Machine) == 1);
		const std::vector<double> raws = RawsPerMinute(plan);
		CHECK(std::equal(raws.begin(), raws.end(), one.Raws.begin(), one.Raws.end(), Near));
		Catalog slow = catalog;
		std::for_each(slow.FasterBelts.begin(), slow.FasterBelts.end(), [](FasterBelt& belt) { belt.Unlocked = false; });
		CHECK(Near(LineRateOf(request, slow).value_or(0.0), one.Slow));
		const OutsideBelts belts = OutsideBeltsOf(plan);
		const int fluids = FactsOf(one.Recipe).Fluids;
		CHECK(belts.Water == fluids && belts.Ore == 1 && belts.Product == 1 && belts.SecondOre == (one.Raws.size() - fluids > 1 ? 1 : 0));
	}

	Catalog dear = FullCatalog();
	dear.Recipes[Index(RecipeKind::CoolingSystem)]->MoreInputsPerCycle = {15.0, 75.0};
	CHECK(Near(LineRateOf({Product::CoolingSystem}, dear).value_or(0.0), 4.0));

	for (const auto& [product, most, machine] : {std::tuple(Product::CoolingSystem, 2, Part::Blender), std::tuple(Product::Rubber, 4, Part::OilRefinery)})
	{
		Request request{product, LineRate(product) * most};
		CHECK(MaxLinesOf(request) == most && MaxStoreysOf({product}) == 1);
		request.Storeys = 3;
		const Plan plan = std::get<Plan>(MakePlan(request, FullCatalog(), Plenty()));
		CHECK(plan.Storeys == 1 && plan.Lines == most && Count(plan, machine) == most);
		CHECK(plan.WidthTiles == most * LanesPerLine(product) + 1 && plan.DepthTiles == (IsBlended(product) ? 4 : 5) && Near(plan.TopMeters, StoreyHeight(product)));
		CHECK(OccupiedHeightMeters(plan) >= (IsBlended(product) ? 15.0 : 31.0));
		request.PerMinute += 1.0;
		CHECK(std::get<TooLarge>(MakePlan(request, FullCatalog(), Plenty())).MaxPerMinute == LineRate(product) * most);
		request.PerMinute = LineRate(product);
		for (const Part part : {machine, Part::Pipe})
		{
			CHECK(std::get<Locked>(MakePlan(request, Without({part}), Plenty())).Missing == decltype(Locked::Missing){part});
		}
		CHECK(std::holds_alternative<Plan>(MakePlan(request, Without({Part::Merger, Part::Splitter, Part::PipeJunction}), Plenty())));
	}
	CHECK(std::holds_alternative<Plan>(MakePlan({Product::IronPlate, 20.0}, Without({Part::Blender, Part::OilRefinery, Part::Pipe}), Plenty())));
}

namespace
{
double Nearest(const Connection& a, const Connection& b)
{
	const auto at = [](const Connection& c, double share) { return Vector{c.From.Position.X + (c.To.Position.X - c.From.Position.X) * share, c.From.Position.Y + (c.To.Position.Y - c.From.Position.Y) * share, c.From.Position.Z + (c.To.Position.Z - c.From.Position.Z) * share}; };
	double nearest = 1e9;
	for (int i = 0; i <= 40; ++i)
	{
		for (int j = 0; j <= 40; ++j)
		{
			const Vector p = at(a, i / 40.0);
			const Vector q = at(b, j / 40.0);
			nearest = std::min(nearest, std::hypot(p.X - q.X, p.Y - q.Y, p.Z - q.Z));
		}
	}
	return nearest;
}
}

TEST_CASE("TC#335 벨트와 파이프가 재료의 순서대로 기계의 연결구에 닿고 서로 떨어져 있다")
{
	for (const Product product : {Product::BiochemicalSculptor, Product::FusedFrame, Product::CoolingSystem, Product::Rubber, Product::Plastic})
	{
		const std::size_t fluids = product == Product::CoolingSystem ? 2 : 1;
		const std::size_t solids = IsBlended(product) ? 2 : 1;
		const std::vector<double> beltPorts = IsBlended(product) ? std::vector{-6.0, -2.0} : std::vector{2.0};
		const std::vector<double> pipePorts = IsBlended(product) ? std::vector{2.0, 6.0} : std::vector{-2.0};
		for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
		{
			const Plan plan = Make(product, LineRate(product) * lines);
			for (const auto& [kind, ports, each, height, deep] : {std::tuple(Part::Belt, beltPorts, solids, 1.0, 1.0), std::tuple(Part::Pipe, pipePorts, fluids, 3.0, 1.75)})
			{
				std::vector<Connection> inlets;
				std::copy_if(plan.Connections.begin(), plan.Connections.end(), std::back_inserter(inlets), [&](const Connection& c) { return c.Kind == kind && !c.From.Placement; });
				std::sort(inlets.begin(), inlets.end(), [](const Connection& a, const Connection& b) { return a.From.Position.Y < b.From.Position.Y; });
				CHECK(inlets.size() == each * static_cast<std::size_t>(lines));
				for (std::size_t order = 0; order < inlets.size(); ++order)
				{
					const Placement& machine = plan.Placements[*inlets[order].To.Placement];
					const Vector& port = inlets[order].To.Position;
					CHECK(machine.Kind == (IsBlended(product) ? Part::Blender : Part::OilRefinery));
					CHECK(Near(port.Y - machine.Position.Y, ports[order % each]) && Near(port.X - machine.Position.X, IsBlended(product) ? -7.0 : -9.0) && Near(port.Z, deep));
					CHECK(Near(inlets[order].From.Position.Z, height));
				}
			}
			for (const Connection& pipe : plan.Connections)
			{
				if (pipe.Kind != Part::Pipe)
				{
					continue;
				}
				CHECK(std::none_of(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& other) { return &other != &pipe && other.Kind != Part::PowerLine && Nearest(pipe, other) < 2.0; }));
				const auto hole = [&](const Placement& p) { return p.Kind == Part::PipeWallHole && Near(p.Position.X, 0.0) && Near(p.Position.Y, pipe.From.Position.Y) && Near(p.Position.Z, 3.0); };
				CHECK(std::count_if(plan.Placements.begin(), plan.Placements.end(), hole) == 1);
				// 구멍은 벽 한 장 안에 있고 벨트 구멍이 난 벽에는 뚫지 않는다.
				const double inTile = std::fmod(pipe.From.Position.Y, TileMeters);
				CHECK(inTile >= 1.5 && inTile <= TileMeters - 1.5);
				CHECK(std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::Wall && Near(p.Position.X, 0.0) && Near(p.Position.Z, 0.0) && std::abs(p.Position.Y - pipe.From.Position.Y) < TileMeters / 2.0; }));
			}
		}
	}
}

TEST_CASE("TC#340 함께 나오는 유체를 재료와 따로 세고 파이프의 한도를 따른다")
{
	Catalog catalog = WithFasterBelts({1, 2, 3});
	catalog.Recipes[Index(RecipeKind::CrudePlastic)] = ProductionRecipe{6.0, 3.0, 2.0, 0.0, {}, false, 1.0};
	catalog.Recipes[Index(RecipeKind::CrudeRubber)] = ProductionRecipe{6.0, 3.0, 2.0, 0.0, {}, false, 2.0};
	catalog.Recipes[Index(RecipeKind::ElectrodeScrap)] = ProductionRecipe{4.0, 4.0, 20.0, 12.0, {}, false, 7.0};
	catalog.Recipes[Index(RecipeKind::InstantScrap)] = ProductionRecipe{6.0, 15.0, 30.0, 10.0, {5.0, 6.0}, false, 5.0};
	catalog.Recipes[Index(RecipeKind::FertileUranium)] = ProductionRecipe{12.0, 5.0, 20.0, 5.0, {3.0, 5.0}, false, 8.0};
	struct Case
	{
		Product Item;
		RecipeKind Recipe;
		Part Machine;
		double Slow;
		double Rate;
		std::size_t Grade;
		std::vector<double> Raws;
		double FluidOut;
		double Megawatts;
	};
	const Case cases[] = {
		{Product::AluminumScrap, RecipeKind::AluminumScrap, Part::OilRefinery, 60.0, 360.0, 3, {120.0, 240.0}, 120.0, 30.0},
		{Product::Battery, RecipeKind::Battery, Part::Blender, 20.0, 20.0, 0, {20.0, 50.0, 40.0}, 30.0, 75.0},
		{Product::UraniumCell, RecipeKind::UraniumCell, Part::Blender, 25.0, 25.0, 0, {50.0, 15.0, 40.0}, 10.0, 75.0},
		{Product::NonFissileUranium, RecipeKind::NonFissileUranium, Part::Blender, 50.0, 50.0, 0, {37.5, 25.0, 15.0, 15.0}, 15.0, 75.0},
		{Product::SuperpositionOscillator, RecipeKind::SuperpositionOscillator, Part::QuantumEncoder, 5.0, 5.0, 0, {30.0, 5.0, 45.0, 125.0}, 125.0, 2000.0},
		{Product::NeuralProcessor, RecipeKind::NeuralProcessor, Part::QuantumEncoder, 3.0, 3.0, 0, {15.0, 3.0, 45.0, 75.0}, 75.0, 2000.0},
		{Product::AiExpansionServer, RecipeKind::AiExpansionServer, Part::QuantumEncoder, 4.0, 4.0, 0, {4.0, 4.0, 4.0, 100.0}, 100.0, 2000.0},
		{Product::Plastic, RecipeKind::CrudePlastic, Part::OilRefinery, 20.0, 20.0, 0, {30.0}, 10.0, 30.0},
		{Product::Rubber, RecipeKind::CrudeRubber, Part::OilRefinery, 20.0, 20.0, 0, {30.0}, 20.0, 30.0},
		{Product::AluminumScrap, RecipeKind::ElectrodeScrap, Part::OilRefinery, 60.0, 300.0, 3, {60.0, 180.0}, 105.0, 30.0},
		{Product::AluminumScrap, RecipeKind::InstantScrap, Part::Blender, 60.0, 300.0, 3, {150.0, 100.0, 50.0, 60.0}, 50.0, 75.0},
		{Product::NonFissileUranium, RecipeKind::FertileUranium, Part::Blender, 60.0, 100.0, 1, {25.0, 25.0, 15.0, 25.0}, 40.0, 75.0},
	};
	for (const Case& one : cases)
	{
		const Request request = WithRecipe({one.Item, one.Rate}, one.Recipe);
		const Plan plan = std::get<Plan>(MakePlan(request, catalog, Plenty()));
		CHECK(plan.Lines == 1 && plan.Storeys == 1 && plan.BeltGrade == one.Grade && Near(plan.MaxPerMinute, one.Rate) && Near(plan.MaxMegawatts, one.Megawatts));
		CHECK(Count(plan, one.Machine) == 1 && Near(plan.ByproductPerMinute, one.FluidOut));
		const std::vector<double> raws = RawsPerMinute(plan);
		CHECK(std::equal(raws.begin(), raws.end(), one.Raws.begin(), one.Raws.end(), Near));
		Catalog slow = catalog;
		std::for_each(slow.FasterBelts.begin(), slow.FasterBelts.end(), [](FasterBelt& belt) { belt.Unlocked = false; });
		CHECK(Near(LineRateOf(request, slow).value_or(0.0), one.Slow));
		const OutsideBelts belts = OutsideBeltsOf(plan);
		const int fluids = FactsOf(one.Recipe).Fluids;
		CHECK(belts.Water == fluids && belts.Ore == (static_cast<int>(raws.size()) > fluids ? 1 : 0) && belts.Product == 1 && belts.FluidOut == 1);
	}
	const Plan pair = Make(Product::AiExpansionServer, 8.0);
	CHECK(pair.Lines == 2 && Near(pair.ByproductPerMinute, 200.0) && OutsideBeltsOf(pair).FluidOut == 2 && OutsideBeltsOf(pair).Product == 2 && OutsideBeltsOf(pair).Ore == 2);
	CHECK(Near(Make(Product::Rubber, 20.0).ByproductPerMinute, 0.0) && OutsideBeltsOf(Make(Product::Rubber, 20.0)).FluidOut == 0);

	// 원유는 벨트의 한도가 아니라 파이프의 한도를 따른다.
	Catalog thirsty = catalog;
	thirsty.Recipes[Index(RecipeKind::CrudePlastic)]->InputPerCycle = 20.0;
	const Plan oil = std::get<Plan>(MakePlan(WithRecipe({Product::Plastic, 20.0}, RecipeKind::CrudePlastic), thirsty, Plenty()));
	CHECK(Near(oil.MaxPerMinute, 20.0) && Near(oil.Raws[0].PerMinute, 200.0));
	thirsty.Recipes[Index(RecipeKind::CrudePlastic)]->InputPerCycle = 60.0;
	CHECK(Near(LineRateOf(WithRecipe({Product::Plastic}, RecipeKind::CrudePlastic), thirsty).value_or(0.0), 10.0));

	Catalog flooding = FullCatalog();
	flooding.Recipes[Index(RecipeKind::Battery)]->ByproductPerCycle = 30.0;
	const Plan flooded = Make(Product::Battery, 10.0, flooding);
	CHECK(Near(flooded.MaxPerMinute, 10.0) && Near(flooded.ByproductPerMinute, 300.0) && Near(flooded.Raws[0].PerMinute, 10.0));

	Catalog boosting = FullCatalog();
	boosting.BoostUnlocked = true;
	boosting.BoostItem = Rod;
	boosting.Boosts[Index(Part::QuantumEncoder)] = {4, 2.0, 4.0};
	const Request boosted = WithBoost({Product::AiExpansionServer, 8.0}, RecipeKind::AiExpansionServer, true);
	const Plan doubled = std::get<Plan>(MakePlan(boosted, boosting, Plenty()));
	CHECK(doubled.Lines == 1 && Near(doubled.MaxPerMinute, 8.0) && Near(doubled.ByproductPerMinute, 200.0) && Near(doubled.Raws[3].PerMinute, 100.0) && Near(doubled.MaxMegawatts, 8000.0) && doubled.Shards == 4);

	for (const auto& [product, most, machine, depth] : {std::tuple(Product::AiExpansionServer, 2, Part::QuantumEncoder, 7), std::tuple(Product::Battery, 2, Part::Blender, 4), std::tuple(Product::AluminumScrap, 4, Part::OilRefinery, 5)})
	{
		const Request request{product, LineRate(product) * most};
		CHECK(MaxLinesOf(request) == most && MaxStoreysOf({product}) == 1);
		const Plan plan = std::get<Plan>(MakePlan(request, FullCatalog(), Plenty()));
		CHECK(Count(plan, machine) == most && plan.WidthTiles == most * LanesPerLine(product) + 1 && plan.DepthTiles == depth && Near(plan.TopMeters, StoreyHeight(product)));
		CHECK(OccupiedHeightMeters(plan) >= (machine == Part::OilRefinery ? 31.0 : 15.0));
		for (const Part part : {machine, Part::Pipe})
		{
			CHECK(std::get<Locked>(MakePlan(request, Without({part}), Plenty())).Missing == decltype(Locked::Missing){part});
		}
		CHECK(std::holds_alternative<Plan>(MakePlan(request, Without({Part::Merger, Part::Splitter, Part::PipeJunction}), Plenty())));
	}
}

namespace
{
Product MadeBy(RecipeKind recipe)
{
	for (std::size_t index = 0; index < ProductCount; ++index)
	{
		if (RecipeOf({static_cast<Product>(index)}) == FactsOf(recipe).Base)
		{
			return static_cast<Product>(index);
		}
	}
	return Product::Count;
}

void CheckPipedLinks(RecipeKind recipe, const Catalog& catalog)
{
	struct Port
	{
		double Along;
		double Side;
	};
	struct Layout
	{
		std::vector<Port> Belts;
		std::vector<Port> Pipes;
		Port Made;
		Port FluidOut;
		double PipeHeight = 1.75;
	};
	const std::map<Part, Layout> layouts = {
		{Part::Blender, {{{-7.0, -6.0}, {-7.0, -2.0}}, {{-7.0, 2.0}, {-7.0, 6.0}}, {7.0, 2.0}, {7.4, 6.0}}},
		{Part::OilRefinery, {{{-9.0, 2.0}}, {{-9.0, -2.0}}, {9.0, 2.0}, {9.0, -2.0}}},
		{Part::QuantumEncoder, {{{-24.6, -2.0}, {-24.6, 2.0}, {-21.0, 6.0}}, {{-20.9, -6.0}}, {21.0, 2.0}, {21.6, -2.0}}},
		{Part::Converter, {{{-6.8, -2.0}, {-6.8, 2.0}}, {}, {6.6, -2.0}, {7.0, 2.0}}},
		{Part::Packager, {{{-3.0, 0.0}}, {{-3.8, 0.0}}, {3.0, 0.0}, {3.5, 0.0}, 3.75}},
	};
	const RecipeFacts& facts = FactsOf(recipe);
	const Product item = MadeBy(recipe);
	const Layout& layout = layouts.at(facts.Machine);
	const auto solids = static_cast<std::size_t>(facts.OutsideInputs - facts.Fluids);
	const Request one = WithRecipe({item, 1.0}, recipe);
	for (int lines = 1; lines <= MaxLinesOf(one); ++lines)
	{
		Request request = one;
		request.PerMinute = LineRateOf(one, catalog).value_or(0.0) * lines;
		const Plan plan = std::get<Plan>(MakePlan(request, catalog, Plenty()));
		const double back = plan.DepthTiles * TileMeters;
		CHECK(plan.Lines == lines);
		const auto matches = [&](Part kind, bool leaves, const std::vector<Port>& ports, std::size_t each, double height, double deep) {
			std::vector<std::pair<Endpoint, Endpoint>> links;
			for (const Connection& link : plan.Connections)
			{
				const Endpoint& outside = leaves ? link.To : link.From;
				if (link.Kind == kind && !outside.Placement)
				{
					links.push_back({outside, leaves ? link.From : link.To});
				}
			}
			std::sort(links.begin(), links.end(), [](const auto& a, const auto& b) { return a.first.Position.Y < b.first.Position.Y; });
			CHECK(links.size() == each * static_cast<std::size_t>(lines));
			for (std::size_t order = 0; order < links.size() && each > 0; ++order)
			{
				const auto& [outside, inside] = links[order];
				const Placement& machine = plan.Placements[*inside.Placement];
				CHECK(machine.Kind == facts.Machine && Near(outside.Position.X, leaves ? back + 2.0 : -2.0) && Near(outside.Position.Z, height));
				CHECK(Near(inside.Position.X - machine.Position.X, ports[order % each].Along) && Near(inside.Position.Y - machine.Position.Y, ports[order % each].Side) && Near(inside.Position.Z, deep));
			}
		};
		matches(Part::Belt, false, layout.Belts, solids, 1.0, 1.0);
		matches(Part::Pipe, false, layout.Pipes, static_cast<std::size_t>(facts.Fluids), 3.0, layout.PipeHeight);
		if (OutsideBeltsOf(plan).FluidOut > 0 || lines == 1)
		{
			matches(Part::Belt, true, {layout.Made}, facts.MakesFluid && !facts.GivesByproduct ? 0 : 1, 1.0, 1.0);
		}
		matches(Part::Pipe, true, {layout.FluidOut}, facts.MakesFluid || facts.GivesByproduct ? 1 : 0, 3.0, layout.PipeHeight);
		for (const Connection& pipe : plan.Connections)
		{
			if (pipe.Kind != Part::Pipe)
			{
				continue;
			}
			CHECK(std::none_of(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& other) { return &other != &pipe && other.Kind != Part::PowerLine && Nearest(pipe, other) < 2.0; }));
			CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::PowerPole && Nearest(pipe, {Part::PowerLine, {std::nullopt, p.Position}, {std::nullopt, {p.Position.X, p.Position.Y, p.Position.Z + 7.6}}}) < 1.2; }));
			const std::size_t own = pipe.From.Placement ? *pipe.From.Placement : *pipe.To.Placement;
			for (std::size_t index = 0; index < plan.Placements.size(); ++index)
			{
				const std::optional<Solid> solid = IsMachine(plan.Placements[index].Kind) && index != own ? SolidOf(plan.Placements[index]) : std::nullopt;
				CHECK(!solid || std::max(pipe.From.Position.Y, pipe.To.Position.Y) + 0.7 <= solid->MinY || std::min(pipe.From.Position.Y, pipe.To.Position.Y) - 0.7 >= solid->MaxY);
			}
			const bool leaves = !pipe.To.Placement;
			const Vector& outside = leaves ? pipe.To.Position : pipe.From.Position;
			const double wall = leaves ? back : 0.0;
			const auto hole = [&](const Placement& p) { return p.Kind == Part::PipeWallHole && Near(p.Position.X, wall) && Near(p.Position.Y, outside.Y) && Near(p.Position.Z, 3.0); };
			CHECK(std::count_if(plan.Placements.begin(), plan.Placements.end(), hole) == 1);
			const double inTile = std::fmod(outside.Y, TileMeters);
			CHECK(inTile >= 1.5 && inTile <= TileMeters - 1.5);
			CHECK(std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::Wall && Near(p.Position.X, wall) && Near(p.Position.Z, 0.0) && std::abs(p.Position.Y - outside.Y) < TileMeters / 2.0; }));
		}
	}
}
}

TEST_CASE("TC#341 함께 나오는 유체의 파이프가 줄마다 뒤쪽 벽 밖까지 나가고 다른 것과 떨어져 있다")
{
	Catalog catalog = FullCatalog();
	catalog.Recipes[Index(RecipeKind::CrudePlastic)] = ProductionRecipe{6.0, 3.0, 2.0, 0.0, {}, false, 1.0};
	for (const RecipeKind recipe : {RecipeKind::AluminumScrap, RecipeKind::Battery, RecipeKind::UraniumCell, RecipeKind::NonFissileUranium, RecipeKind::SuperpositionOscillator, RecipeKind::NeuralProcessor, RecipeKind::AiExpansionServer, RecipeKind::CrudePlastic})
	{
		CheckPipedLinks(recipe, catalog);
	}
}

TEST_CASE("TC#346 입자 가속기는 레시피마다 다른 전력을 쓰고 유체가 드는 것만 파이프를 쓴다")
{
	Catalog catalog = FullCatalog();
	catalog.Recipes[Index(RecipeKind::TurboDiamond)] = ProductionRecipe{3.0, 30.0, 3.0, 2.0, {}, false, 0.0, 750.0};
	catalog.Recipes[Index(RecipeKind::PetroleumDiamond)] = ProductionRecipe{2.0, 24.0, 1.0, 0.0, {}, false, 0.0, 750.0};
	catalog.Recipes[Index(RecipeKind::OilDiamond)] = ProductionRecipe{3.0, 10.0, 2.0, 0.0, {}, false, 0.0, 750.0};
	catalog.Recipes[Index(RecipeKind::CloudyDiamond)] = ProductionRecipe{3.0, 12.0, 1.0, 24.0, {}, false, 0.0, 750.0};
	catalog.Recipes[Index(RecipeKind::DarkMatterTrap)] = ProductionRecipe{2.0, 1.0, 2.0, 5.0, {}, false, 0.0, 1500.0};
	catalog.Recipes[Index(RecipeKind::DarkMatterCrystallization)] = ProductionRecipe{3.0, 10.0, 1.0, 0.0, {}, false, 0.0, 1500.0};
	Catalog quick = catalog;
	quick.FasterBelts = WithFasterBelts({1, 2, 3}).FasterBelts;
	struct Case
	{
		Product Item;
		RecipeKind Recipe;
		double Slow;
		double Most;
		std::vector<double> Raws;
		int Belts;
		int Pipes;
		double Megawatts;
	};
	const Case cases[] = {
		{Product::Diamond, RecipeKind::Diamond, 3.0, 24.0, {60.0}, 1, 0, 750.0},
		{Product::DarkMatterCrystal, RecipeKind::DarkMatterCrystal, 30.0, 30.0, {30.0, 150.0}, 1, 1, 1500.0},
		{Product::PlutoniumPellet, RecipeKind::PlutoniumPellet, 18.0, 30.0, {60.0, 15.0}, 2, 0, 750.0},
		{Product::Diamond, RecipeKind::TurboDiamond, 6.0, 48.0, {60.0, 4.0}, 2, 0, 750.0},
		{Product::Diamond, RecipeKind::PetroleumDiamond, 2.5, 20.0, {60.0}, 1, 0, 750.0},
		{Product::Diamond, RecipeKind::OilDiamond, 40.0, 40.0, {200.0}, 0, 1, 750.0},
		{Product::Diamond, RecipeKind::CloudyDiamond, 2.5, 20.0, {30.0, 60.0}, 2, 0, 750.0},
		{Product::DarkMatterCrystal, RecipeKind::DarkMatterTrap, 60.0, 60.0, {30.0, 150.0}, 1, 1, 1500.0},
		{Product::DarkMatterCrystal, RecipeKind::DarkMatterCrystallization, 20.0, 20.0, {200.0}, 0, 1, 1500.0},
	};
	for (const Case& one : cases)
	{
		const Request request = WithRecipe({one.Item, one.Slow}, one.Recipe);
		const Plan plan = std::get<Plan>(MakePlan(request, catalog, Plenty()));
		CHECK(MaxLinesOf(request) == 1 && MaxStoreysOf({one.Item}) == 1 && plan.Lines == 1 && plan.Storeys == 1);
		CHECK(Count(plan, Part::ParticleAccelerator) == 1 && plan.WidthTiles == 6 && plan.DepthTiles == 5 && Near(plan.TopMeters, 36.0));
		CHECK(Near(plan.MaxPerMinute, one.Slow) && Near(plan.MaxMegawatts, one.Megawatts));
		const std::vector<double> raws = RawsPerMinute(plan);
		CHECK(std::equal(raws.begin(), raws.end(), one.Raws.begin(), one.Raws.end(), Near));
		const OutsideBelts belts = OutsideBeltsOf(plan);
		CHECK(Inlets(plan) == one.Belts && belts.Water == one.Pipes && belts.Product == 1 && belts.FluidOut == 0);
		CHECK(Near(LineRateOf(request, quick).value_or(0.0), one.Most));
		const auto missing = [&](Part part) {
			Catalog locked = catalog;
			locked.Unlocked[Index(part)] = false;
			const PlanResult result = MakePlan(request, locked, Plenty());
			const Locked* why = std::get_if<Locked>(&result);
			return why != nullptr && why->Missing == decltype(Locked::Missing){part};
		};
		CHECK(missing(Part::ParticleAccelerator) && missing(Part::Merger) && missing(Part::Pipe) == (one.Pipes > 0) && !missing(Part::Splitter));
	}
}

TEST_CASE("TC#347 입자 가속기의 파이프가 빈 벨트 자리로 곧게 들어가고 다른 것과 떨어져 있다")
{
	Catalog catalog = FullCatalog();
	catalog.Recipes[Index(RecipeKind::DarkMatterCrystallization)] = ProductionRecipe{3.0, 10.0, 1.0, 0.0, {}, false, 0.0, 1500.0};
	for (const RecipeKind recipe : {RecipeKind::DarkMatterCrystal, RecipeKind::DarkMatterCrystallization})
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			Request request = WithRecipe({Product::DarkMatterCrystal, 1.0}, recipe);
			request.Shape = shape;
			const Plan plan = std::get<Plan>(MakePlan(request, catalog, Plenty()));
			CHECK(Count(plan, Part::Merger) == 2);
			int pipes = 0;
			for (const Connection& link : plan.Connections)
			{
				if (link.From.Placement || (link.Kind != Part::Pipe && link.Kind != Part::Belt))
				{
					continue;
				}
				const Placement& machine = plan.Placements[*link.To.Placement];
				const double along = link.To.Position.X - machine.Position.X;
				const double side = link.To.Position.Y - machine.Position.Y;
				CHECK(machine.Kind == Part::ParticleAccelerator && Near(link.From.Position.X, -2.0) && Near(link.From.Position.Y, link.To.Position.Y));
				if (link.Kind == Part::Belt)
				{
					CHECK(Near(along, -11.0) && Near(side, -16.0));
					continue;
				}
				++pipes;
				CHECK(Near(along, -11.9) && Near(side, -8.0) && Near(link.To.Position.Z, 1.75) && Near(link.From.Position.Z, 3.0));
				CHECK(std::count_if(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::PipeWallHole && Near(p.Position.X, 0.0) && Near(p.Position.Y, link.From.Position.Y) && Near(p.Position.Z, 3.0); }) == 1);
				CHECK(std::none_of(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& other) { return &other != &link && other.Kind != Part::PowerLine && Nearest(link, other) < 2.0; }));
				CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::PowerPole && Nearest(link, {Part::PowerLine, {std::nullopt, p.Position}, {std::nullopt, {p.Position.X, p.Position.Y, p.Position.Z + 7.6}}}) < 1.2; }));
			}
			CHECK(pipes == 1 && Count(plan, Part::PipeWallHole) == 1);
		}
	}
}

TEST_CASE("TC#302 제조기마다 재료의 순서대로 벨트가 하나씩 들어가고 왼쪽부터 층수만큼씩 번갈아 놓인다")
{
	for (const Product product : {Product::HeavyFrame, Product::Computer, Product::ModularEngine, Product::AdaptiveControlUnit, Product::ThermalRocket, Product::HighSpeedConnector, Product::Supercomputer, Product::RadioControlUnit, Product::TurboMotor})
	{
		const int raws = product == Product::Computer || product == Product::ModularEngine || product == Product::HighSpeedConnector || product == Product::RadioControlUnit ? 3 : 4;
		for (int lines = 1; lines <= 2; ++lines)
		{
			for (int storeys = 1; storeys <= MaxStoreys; ++storeys)
			{
				const Plan plan = storeys == 1 ? Make(product, LineRate(product) * lines) : MakeStoreys(product, lines, storeys);
				std::map<double, int> inlets;
				std::map<std::size_t, std::set<int>> fed;
				for (const Connection& belt : plan.Connections)
				{
					if (belt.Kind != Part::Belt || belt.From.Placement)
					{
						continue;
					}
					Endpoint end = belt.To;
					for (int step = 0; step < 6 && plan.Placements[*end.Placement].Kind != Part::Manufacturer; ++step)
					{
						const auto next = std::find_if(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& c) { return c.Kind == Part::Belt && c.From.Placement == end.Placement; });
						CHECK(next != plan.Connections.end() && next->To.Placement);
						end = next->To;
					}
					const Placement& machine = plan.Placements[*end.Placement];
					CHECK(machine.Kind == Part::Manufacturer);
					const int port = static_cast<int>(std::lround((end.Position.Y - machine.Position.Y + 6.0) / 4.0));
					const int raw = port - (4 - raws);
					CHECK(raw >= 0 && raw < raws);
					inlets[belt.From.Position.Y] = raw;
					CHECK(fed[*end.Placement].insert(raw).second);
				}
				CHECK(inlets.size() == static_cast<std::size_t>(raws * lines * storeys));
				CHECK(fed.size() == static_cast<std::size_t>(lines * storeys));
				CHECK(std::all_of(fed.begin(), fed.end(), [&](const auto& each) { return each.second.size() == static_cast<std::size_t>(raws); }));
				int index = 0;
				for (const auto& [y, raw] : inlets)
				{
					CHECK(raw == index / storeys % raws);
					++index;
				}
				CHECK(OutsideBeltsOf(plan).Ore == lines * storeys);
				CHECK(OutsideBeltsOf(plan).Product == 1 * storeys);
			}
		}
	}
}

TEST_CASE("TC#264 기계가 쉬지 않는 가장 느린 등급의 벨트를 쓴다")
{
	const auto limiter = [](std::initializer_list<std::size_t> unlocked) { return Make(Product::AiLimiter, 1.0, WithFasterBelts(unlocked)); };
	CHECK(limiter({}).BeltGrade == 0 && Near(limiter({}).MaxPerMinute, 3.0));
	CHECK(limiter({1}).BeltGrade == 1 && Near(limiter({1}).MaxPerMinute, 5.0));
	CHECK(limiter({2}).BeltGrade == 2 && Near(limiter({2}).MaxPerMinute, 5.0));
	CHECK(limiter({1, 2, 3}).BeltGrade == 1);
	CHECK(limiter({2, 3}).BeltGrade == 2);
	CHECK(Near(limiter({1}).OrePerMinute, 25.0) && Near(limiter({1}).SecondOrePerMinute, 100.0));
	CHECK(Near(*LineRateOf({Product::AiLimiter}, WithFasterBelts({1})), 5.0));

	Catalog hungry = WithFasterBelts({1, 2, 3});
	hungry.Recipes[Index(RecipeKind::AiLimiter)]->SecondInputPerCycle = 60.0;
	CHECK(Make(Product::AiLimiter, 1.0, hungry).BeltGrade == 3 && Near(Make(Product::AiLimiter, 1.0, hungry).MaxPerMinute, 5.0));
	hungry.FasterBelts[2].Unlocked = false;
	CHECK(Make(Product::AiLimiter, 1.0, hungry).BeltGrade == 2 && Near(Make(Product::AiLimiter, 1.0, hungry).MaxPerMinute, 4.5));

	const auto frame = [](std::initializer_list<std::size_t> unlocked) { return Make(Product::HeavyFrame, 0.1, WithFasterBelts(unlocked)); };
	CHECK(frame({}).BeltGrade == 0 && Near(frame({}).MaxPerMinute, 0.5));
	CHECK(frame({1}).BeltGrade == 1 && Near(frame({1}).MaxPerMinute, 1.0));
	CHECK(frame({1, 2, 3}).BeltGrade == 2 && Near(frame({1, 2, 3}).MaxPerMinute, 2.0));
	const Plan connector = Make(Product::HighSpeedConnector, 0.1, WithFasterBelts({1, 2, 3}));
	CHECK(connector.BeltGrade == 2 && Near(connector.MaxPerMinute, 3.75));
	const auto scrap = [](std::initializer_list<std::size_t> unlocked) { return Make(Product::AluminumScrap, 1.0, WithFasterBelts(unlocked)); };
	CHECK(scrap({}).BeltGrade == 0 && Near(scrap({}).MaxPerMinute, 60.0));
	CHECK(scrap({1}).BeltGrade == 1 && Near(scrap({1}).MaxPerMinute, 120.0));
	CHECK(scrap({1, 2}).BeltGrade == 2 && Near(scrap({1, 2}).MaxPerMinute, 270.0));
	CHECK(scrap({1, 2, 3}).BeltGrade == 3 && Near(scrap({1, 2, 3}).MaxPerMinute, 360.0));

	for (const Product product : CountedProducts())
	{
		const auto most = [&](std::initializer_list<std::size_t> unlocked) { return LineRateOf({product}, WithFasterBelts(unlocked)).value_or(0.0); };
		const double rates[] = {most({}), most({1}), most({2}), most({3})};
		const double best = *std::max_element(std::begin(rates), std::end(rates));
		const auto slowest = static_cast<std::size_t>(std::find_if(std::begin(rates), std::end(rates), [&](double rate) { return Near(rate, best); }) - std::begin(rates));
		const Plan chosen = Make(product, 0.1, WithFasterBelts({1, 2, 3}));
		CHECK(chosen.BeltGrade == slowest && Near(chosen.MaxPerMinute, best));
		if (slowest > 0)
		{
			continue;
		}
		const double rate = *LineRateOf({product}, FullCatalog()) * MaxLinesOf({product});
		const Plan usual = Make(product, rate);
		const Plan rich = Make(product, rate, WithFasterBelts({1, 2, 3}));
		CHECK(rich.BeltGrade == 0);
		CHECK(rich.Lines == usual.Lines && Near(rich.MaxPerMinute, usual.MaxPerMinute));
		CHECK(rich.Connections.size() == usual.Connections.size() && rich.Placements.size() == usual.Placements.size());
	}
}

TEST_CASE("TC#265 고른 등급의 벨트와 승강기로 재료를 센다")
{
	const auto amount = [](const std::vector<ItemAmount>& items, ItemId id) {
		const auto found = std::find_if(items.begin(), items.end(), [&](const ItemAmount& item) { return item.Item == id; });
		return found == items.end() ? 0 : found->Amount;
	};
	for (const int storeys : {1, 3})
	{
		Catalog catalog = WithFasterBelts({1});
		catalog.Cost[Index(Part::Belt)] = {{Usual, 1}};
		catalog.Cost[Index(Part::Lift)] = {{Usual, 2}};
		const Request request{Product::AiLimiter, 1.0, true, 0, 0, storeys};
		const auto quick = std::get<Plan>(MakePlan(request, catalog, {}));
		const std::vector<ItemAmount> fast = TotalCost(quick, catalog, 0);
		catalog.FasterBelts[0].Unlocked = false;
		const std::vector<ItemAmount> slow = TotalCost(std::get<Plan>(MakePlan(request, catalog, {})), catalog, 0);
		CHECK(quick.BeltGrade == 1);
		CHECK(amount(fast, Usual) == 0 && amount(slow, Quick) == 0);
		CHECK(amount(fast, Quick) > 0 && amount(fast, Quick) == amount(slow, Usual));
	}
}

TEST_CASE("TC#177 남은 납품 수량을 만드는 데 걸리는 분을 올림한다")
{
	CHECK(MinutesToMake(50, 2.0) == 25);
	CHECK(MinutesToMake(50, 4.0) == 13);
	CHECK(MinutesToMake(1, 60.0) == 1);
	CHECK(MinutesToMake(0, 2.0) == 0);
	CHECK(MinutesToMake(10, 10.0 / 3.0) == 3);
}

TEST_CASE("TC#150 두 원료를 받는 기계마다 벨트가 하나씩 들어가고 왼쪽부터 층수만큼씩 번갈아 놓인다")
{
	for (const Product product : {Product::SteelBeam, Product::SteelPipe, Product::Stator, Product::Motor, Product::SmartPlating, Product::VersatileFramework, Product::AutomatedWiring, Product::EncasedBeam, Product::CircuitBoard, Product::AiLimiter, Product::AssemblyDirector, Product::MagneticFieldGenerator, Product::ElectromagneticControlRod})
	{
		const Part machine = JoinsTwoParts(product) ? Part::Assembler : Part::Foundry;
		for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
		{
			for (int storeys = 1; storeys <= MaxStoreys; ++storeys)
			{
				const Plan plan = storeys == 1 ? Make(product, LineRate(product) * lines) : MakeStoreys(product, lines, storeys);
				std::map<double, std::pair<std::size_t, bool>> inlets;
				std::map<std::size_t, int> fed;
				for (const Connection& belt : plan.Connections)
				{
					if (belt.Kind != Part::Belt || belt.From.Placement)
					{
						continue;
					}
					Endpoint end = belt.To;
					while (plan.Placements[*end.Placement].Kind != machine)
					{
						const auto next = std::find_if(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& c) { return c.Kind == Part::Belt && c.From.Placement == end.Placement; });
						const bool isInside = next != plan.Connections.end() && next->To.Placement;
						CHECK(isInside);
						if (!isInside)
						{
							return;
						}
						end = next->To;
					}
					const bool isFirst = end.Position.Y < plan.Placements[*end.Placement].Position.Y;
					inlets[belt.From.Position.Y] = {*end.Placement, isFirst};
					++fed[*end.Placement];
				}
				CHECK(inlets.size() == static_cast<std::size_t>(2 * lines * storeys));
				CHECK(fed.size() == static_cast<std::size_t>(lines * storeys));
				CHECK(std::all_of(fed.begin(), fed.end(), [](const auto& each) { return each.second == 2; }));
				int index = 0;
				for (const auto& [y, inlet] : inlets)
				{
					CHECK(inlet.second == (index / storeys % 2 == 0));
					++index;
				}
				const OutsideBelts belts = OutsideBeltsOf(plan);
				CHECK(belts.Ore == lines * storeys && belts.SecondOre == lines * storeys);
			}
		}
	}
	CHECK(OutsideBeltsOf(Make(Product::IronPlate, 20.0)).SecondOre == 0);
}

TEST_CASE("TC#105 원료 입구 하나가 벨트 한도를 넘겨 맡지 않는다")
{
	ForEveryPlan([](const Plan& plan, Product product, int) {
		// 균형 상태에서 레인이 쓰는 원료. 조립기가 다 쓰지 못하는 레인은 일부만 쓴다.
		const bool isFrame = product == Product::ModularFrame;
		const std::map<RecipeKind, double> laneOre = {{RecipeKind::IronPlate, isFrame ? 27.0 : 30.0}, {RecipeKind::IronRod, product == Product::Rotor ? 8.0 : isFrame ? 12.0 : 15.0}, {RecipeKind::Screw, isFrame ? 9.0 : 10.0}, {RecipeKind::CopperSheet, 20.0}, {RecipeKind::Wire, 15.0}, {RecipeKind::Concrete, 45.0},
			{RecipeKind::Quickwire, 36.0}, {RecipeKind::QuartzCrystal, 37.5}, {RecipeKind::Silica, 22.5}, {RecipeKind::SteelBeam, 45.0}, {RecipeKind::SteelPipe, 30.0},
			{RecipeKind::CopperPowder, 30.0}, {RecipeKind::AluminumIngot, 60.0}, {RecipeKind::EmptyCanister, 30.0}, {RecipeKind::EmptyTank, 60.0}, {RecipeKind::ReanimatedSam, 60.0}, {RecipeKind::FicsiteTrigon, 10.0}, {RecipeKind::SolidBiofuel, 60.0}, {RecipeKind::IronRebar, 15.0}, {RecipeKind::IronIngot, 30.0}, {RecipeKind::CopperIngot, 30.0}, {RecipeKind::CateriumIngot, 45.0}, {RecipeKind::SteelIngot, 45.0}};
		std::vector<std::vector<std::size_t>> next(plan.Placements.size());
		std::vector<std::size_t> starts;
		for (const Connection& belt : plan.Connections)
		{
			if (belt.Kind == Part::Belt && belt.To.Placement)
			{
				belt.From.Placement ? next[*belt.From.Placement].push_back(*belt.To.Placement) : starts.push_back(*belt.To.Placement);
			}
		}
		const std::map<Product, std::pair<double, double>> pairs = {{Product::Stator, {15.0, 40.0}}, {Product::Motor, {10.0, 10.0}}, {Product::SmartPlating, {2.0, 2.0}}, {Product::VersatileFramework, {2.5, 30.0}}, {Product::AutomatedWiring, {2.5, 50.0}},
			{Product::EncasedBeam, {18.0, 36.0}}, {Product::CircuitBoard, {15.0, 30.0}}, {Product::AiLimiter, {15.0, 60.0}}, {Product::AssemblyDirector, {1.5, 0.75}}, {Product::MagneticFieldGenerator, {2.5, 1.0}}, {Product::ElectromagneticControlRod, {6.0, 4.0}},
			{Product::AlcladSheet, {30.0, 10.0}}, {Product::HeatSink, {37.5, 22.5}}, {Product::BlackPowder, {15.0, 15.0}}, {Product::PressureCube, {1.0, 2.0}}, {Product::PlutoniumCell, {10.0, 20.0}},
			{Product::CompactedCoal, {25.0, 25.0}}, {Product::Fabric, {12.0, 60.0}}, {Product::RifleAmmo, {12.0, 8.0}}, {Product::HomingAmmo, {50.0, 2.5}}, {Product::StunRebar, {10.0, 50.0}}, {Product::ShatterRebar, {10.0, 15.0}}, {Product::Nobelisk, {20.0, 20.0}}, {Product::GasNobelisk, {5.0, 50.0}}, {Product::PulseNobelisk, {5.0, 1.0}}, {Product::ClusterNobelisk, {7.5, 10.0}}};
		const auto lane = [&](std::size_t at) {
			if (JoinsTwoParts(product))
			{
				return plan.Placements[at].Kind == Part::Merger ? pairs.at(product).first : pairs.at(product).second;
			}
			while (plan.Placements[at].Kind == Part::Merger)
			{
				at = next[at].at(0);
			}
			double ore = 0.0;
			while (plan.Placements[at].Recipe && plan.Placements[at].Kind != Part::Assembler)
			{
				const auto found = laneOre.find(*plan.Placements[at].Recipe);
				ore = found != laneOre.end() ? found->second : ore;
				if (next[at].empty())
				{
					break;
				}
				at = next[at][0];
			}
			return ore;
		};
		if (IsPiped(product))
		{
			CHECK(Count(plan, Part::Splitter) == 0);
			CHECK(std::all_of(plan.Raws.begin(), plan.Raws.end(), [&](const RawFlow& raw) { return raw.PerMinute / std::max(1, OutsideBeltsOf(plan).Ore) <= (IsFluid(raw) ? 300.0 : 60.0) + 1e-6; }));
			return;
		}
		if (IsManufactured(product) || IsAccelerated(product))
		{
			CHECK(Count(plan, Part::Splitter) == 0);
			for (const RawFlow& raw : plan.Raws)
			{
				CHECK(raw.PerMinute / std::max(1, OutsideBeltsOf(plan).Ore) <= (IsFluid(raw) ? 300.0 : 60.0) + 1e-6);
			}
			return;
		}
		std::size_t lanes = 0;
		for (const std::size_t start : starts)
		{
			double total = 0.0;
			std::vector<std::size_t> open = {start};
			while (!open.empty())
			{
				const std::size_t at = open.back();
				open.pop_back();
				if (plan.Placements[at].Kind == Part::Splitter)
				{
					open.insert(open.end(), next[at].begin(), next[at].end());
					continue;
				}
				++lanes;
				CHECK(lane(at) > 0.0);
				total += lane(at);
			}
			CHECK(total <= 60.0 + 1e-6);
		}
		CHECK(lanes == static_cast<std::size_t>(plan.WidthTiles - 1));
	});
}

TEST_CASE("TC#106 조립기 품목에만 드는 것을 해제하지 않았으면 그 품목만 막힌다")
{
	const auto missing = [](Product product, const Catalog& catalog) {
		const PlanResult result = MakePlan({product, 1.0, true}, catalog, Plenty());
		return std::holds_alternative<Locked>(result) ? std::optional(std::get<Locked>(result).Missing) : std::nullopt;
	};
	for (const Part part : {Part::Assembler, Part::Merger})
	{
		CHECK(missing(Product::ReinforcedPlate, Without({part})) == decltype(Locked::Missing){part});
		CHECK(!missing(Product::IronPlate, Without({part})));
	}
	for (const RecipeKind recipe : {RecipeKind::ReinforcedPlate, RecipeKind::Screw, RecipeKind::IronIngot, RecipeKind::IronPlate})
	{
		Catalog catalog = FullCatalog();
		catalog.Recipes[Index(recipe)].reset();
		CHECK(missing(Product::ReinforcedPlate, catalog) == decltype(Locked::Missing){recipe});
	}
	Catalog noRotor = FullCatalog();
	noRotor.Recipes[Index(RecipeKind::Rotor)].reset();
	CHECK(!missing(Product::ReinforcedPlate, noRotor));
}

TEST_CASE("TC#107 화면에 보이는 자리까지 반올림한 생산량은 그 줄 수로 본다")
{
	CHECK(Make(Product::ReinforcedPlate, 6.7).Lines == 2);
	CHECK(Make(Product::ReinforcedPlate, 13.3).Lines == 4);
	CHECK(Make(Product::IronPlate, 20.1).Lines == 2);
	const PlanResult result = MakePlan({Product::ReinforcedPlate, 13.4, true}, FullCatalog(), Plenty());
	CHECK(std::holds_alternative<TooLarge>(result) && Near(std::get<TooLarge>(result).MaxPerMinute, 40.0 / 3.0));
}

TEST_CASE("TC#110 공장이 차지하는 높이는 건물과 가장 높은 기계 중 높은 쪽이다")
{
	const auto height = [](Product product, bool withBuilding) {
		const PlanResult result = MakePlan({product, 1.0, withBuilding}, FullCatalog(), Plenty());
		return OccupiedHeightMeters(std::get<Plan>(result));
	};
	CHECK(Near(height(Product::IronPlate, false), 9.0));
	CHECK(Near(height(Product::Concrete, false), 9.0));
	CHECK(Near(height(Product::ReinforcedPlate, false), 11.0));
	CHECK(Near(height(Product::SteelBeam, false), 9.0));
	CHECK(Near(height(Product::ModularEngine, false), 15.0));

	const Plan building = Make(Product::ReinforcedPlate, 1.0);
	CHECK(building.HeightMeters > 11.0);
	CHECK(Near(OccupiedHeightMeters(building), building.HeightMeters));

	const Plan noFloor = Make(Product::IronPlate, 1.0, Without({Part::Floor}));
	CHECK(Near(OccupiedHeightMeters(noFloor), 9.0));
}

TEST_CASE("TC#24 요청량을 채우는 최소 줄 수")
{
	CHECK(Make(Product::IronPlate, 20.0).Lines == 1);
	const Plan two = Make(Product::IronPlate, 21.0);
	CHECK(two.Lines == 2);
	CHECK(Near(two.MaxPerMinute, 40.0));
	CHECK(Make(Product::IronPlate, 160.0).Lines == 8);
	CHECK(Count(two, Part::Smelter) == 2);
	CHECK(Count(two, Part::Constructor) == 2);
}

TEST_CASE("TC#25 최대 줄 수를 넘으면 가능한 최대값을 알린다")
{
	const PlanResult result = MakePlan({Product::IronPlate, 161.0, true}, FullCatalog(), Plenty());
	CHECK(std::holds_alternative<TooLarge>(result));
	CHECK(std::holds_alternative<TooLarge>(result) && Near(std::get<TooLarge>(result).MaxPerMinute, 160.0));
}

TEST_CASE("TC#26 올바르지 않은 생산량")
{
	for (const double rate : {0.0, -1.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()})
	{
		CHECK(std::holds_alternative<InvalidRate>(MakePlan({Product::IronPlate, rate, true}, FullCatalog(), Plenty())));
	}
}

TEST_CASE("TC#27 벨트 한도 안에서 입구와 출구를 묶는다")
{
	const Plan plan = Make(Product::IronPlate, 160.0);
	CHECK(Inlets(plan) == 4);
	CHECK(Outlets(plan) == 3);
	CHECK(Count(plan, Part::Splitter) == 8);
	CHECK(Count(plan, Part::Merger) == 8);
}

TEST_CASE("TC#127 플레이어가 이을 벨트를 센다")
{
	const auto check = [](const Plan& plan, std::int32_t ore, std::int32_t product) {
		const OutsideBelts belts = OutsideBeltsOf(plan);
		CHECK(belts.Ore == ore);
		CHECK(belts.Product == product);
	};
	check(Make(Product::IronPlate, 20.0), 1, 1);
	check(Make(Product::IronPlate, 160.0), 4, 3);
	check(Make(Product::Screw, 240.0), 1, 6);
	check(MakeStoreys(Product::IronPlate, 1, 2), 2, 2);
	check(MakeStoreys(Product::IronPlate, 3, 3), 6, 3);
}

TEST_CASE("TC#28 한 줄만 맡는 출구에는 병합기를 놓지 않는다")
{
	const Plan plan = Make(Product::Screw, 240.0);
	CHECK(Inlets(plan) == 1);
	CHECK(Outlets(plan) == 6);
	CHECK(Count(plan, Part::Splitter) == 6);
	CHECK(Count(plan, Part::Merger) == 0);
}

TEST_CASE("TC#29 분배기만 미해제")
{
	const Plan plan = Make(Product::IronPlate, 40.0, Without({Part::Splitter}));
	CHECK(Inlets(plan) == 2);
	CHECK(Outlets(plan) == 1);
	CHECK(Count(plan, Part::Splitter) == 0);
	CHECK(Count(plan, Part::Merger) == 2);
}

TEST_CASE("TC#30 모든 기계가 원료 입구와 제품 출구에 이어지고 연결구를 나눠 쓰지 않는다")
{
	ForEveryPlan([](const Plan& plan, Product, int) {
		const std::size_t size = plan.Placements.size();
		std::vector<std::vector<std::size_t>> next(size);
		std::vector<std::vector<std::size_t>> previous(size);
		std::vector<std::size_t> starts;
		std::vector<std::size_t> ends;
		std::set<std::tuple<std::size_t, double, double, double>> used;
		for (const Connection& belt : plan.Connections)
		{
			if (belt.Kind == Part::Pipe && IsFluid(plan.Raws.front()) && !belt.From.Placement && belt.To.Placement)
			{
				starts.push_back(*belt.To.Placement);
			}
			if (belt.Kind != Part::Belt)
			{
				continue;
			}
			CHECK(belt.From.Placement || belt.To.Placement);
			for (const Endpoint& end : {belt.From, belt.To})
			{
				CHECK(!end.Placement || used.insert({*end.Placement, end.Position.X, end.Position.Y, end.Position.Z}).second);
			}
			if (belt.From.Placement && belt.To.Placement)
			{
				next[*belt.From.Placement].push_back(*belt.To.Placement);
				previous[*belt.To.Placement].push_back(*belt.From.Placement);
			}
			else if (belt.To.Placement)
			{
				starts.push_back(*belt.To.Placement);
			}
			else
			{
				ends.push_back(*belt.From.Placement);
			}
		}
		const auto reach = [&](std::vector<std::size_t> open, const std::vector<std::vector<std::size_t>>& edges) {
			std::set<std::size_t> seen(open.begin(), open.end());
			while (!open.empty())
			{
				const std::size_t at = open.back();
				open.pop_back();
				for (const std::size_t to : edges[at])
				{
					if (seen.insert(to).second)
					{
						open.push_back(to);
					}
				}
			}
			return seen;
		};
		const auto fed = reach(starts, next);
		const auto drained = reach(ends, previous);
		int machines = 0;
		for (std::size_t i = 0; i < size; ++i)
		{
			const Part kind = plan.Placements[i].Kind;
			if (IsMachine(kind) || kind == Part::Splitter || kind == Part::Merger)
			{
				++machines;
				CHECK(fed.contains(i));
				CHECK(drained.contains(i));
			}
			CHECK(IsMachine(kind) == plan.Placements[i].Recipe.has_value());
		}
		CHECK(machines > 0);
	});
}

TEST_CASE("TC#53 벨트는 출력구에서 마주 보는 투입구로 수평 직선이다")
{
	ForEveryPlan([](const Plan& plan, Product, int) {
		int belts = 0;
		for (const Connection& belt : plan.Connections)
		{
			if (belt.Kind != Part::Belt)
			{
				continue;
			}
			++belts;
			const Vector span{belt.To.Position.X - belt.From.Position.X, belt.To.Position.Y - belt.From.Position.Y, belt.To.Position.Z - belt.From.Position.Z};
			const double length = std::sqrt(Dot(span, span));
			CHECK(length > 0.5);
			CHECK(Near(span.Z, 0.0));
			CHECK(Near(belt.From.Position.Z, 1.0));
			if (belt.From.Placement)
			{
				const auto ports = PortsOf(plan.Placements[*belt.From.Placement]);
				const PortSpec* port = FindPort(ports, belt.From.Position);
				CHECK(port != nullptr);
				CHECK(port != nullptr && port->Output && Near(Dot(port->Normal, span), length));
			}
			if (belt.To.Placement)
			{
				const auto ports = PortsOf(plan.Placements[*belt.To.Placement]);
				const PortSpec* port = FindPort(ports, belt.To.Position);
				CHECK(port != nullptr);
				CHECK(port != nullptr && !port->Output && Near(Dot(port->Normal, span), -length));
			}
			if (!belt.From.Placement)
			{
				CHECK(Near(belt.From.Position.X, -2.0));
			}
			if (!belt.To.Placement)
			{
				CHECK(Near(belt.To.Position.X, plan.DepthTiles * TileMeters + 2.0));
			}
		}
		CHECK(belts > 0);
	});
}

TEST_CASE("TC#31 설비는 겹치지 않고 창고 안에 있다")
{
	struct Box
	{
		double MinX, MaxX, MinY, MaxY;
	};
	ForEveryPlan([](const Plan& plan, Product product, int lines) {
		CHECK(plan.WidthTiles == lines * LanesPerLine(product) + 1);
		std::vector<Box> boxes;
		for (const Placement& p : plan.Placements)
		{
			if (IsBuildingPart(p.Kind) || p.Kind == Part::PipeWallHole)
			{
				continue;
			}
			double halfX = 2.0;
			double halfY = 2.0;
			if (p.Kind == Part::Smelter)
			{
				halfX = 5.0;
				halfY = 2.5;
			}
			else if (p.Kind == Part::Constructor)
			{
				halfX = 5.0;
				halfY = 4.0;
			}
			else if (p.Kind == Part::PowerPole)
			{
				halfX = halfY = 0.4;
			}
			double back = halfX;
			if (p.Kind == Part::Assembler)
			{
				halfX = 8.5;
				back = 7.5;
				halfY = 4.5;
			}
			else if (p.Kind == Part::Manufacturer)
			{
				halfX = 11.0;
				back = 9.0;
				halfY = 9.0;
			}
			else if (p.Kind == Part::Blender)
			{
				halfX = back = 8.0;
				halfY = 9.0;
			}
			else if (p.Kind == Part::Converter)
			{
				halfX = back = halfY = 8.0;
			}
			else if (p.Kind == Part::OilRefinery)
			{
				halfX = back = 11.0;
				halfY = 5.0;
			}
			else if (p.Kind == Part::Foundry)
			{
				halfX = 5.5;
				back = 4.5;
				halfY = 5.0;
			}
			boxes.push_back({p.Position.X - halfX, p.Position.X + back, p.Position.Y - halfY, p.Position.Y + halfY});
		}
		for (std::size_t i = 0; i < boxes.size(); ++i)
		{
			const Box& a = boxes[i];
			CHECK(a.MinX >= 0.0 && a.MaxX <= plan.DepthTiles * TileMeters && a.MinY >= 0.0 && a.MaxY <= plan.WidthTiles * TileMeters);
			for (std::size_t j = i + 1; j < boxes.size(); ++j)
			{
				const Box& b = boxes[j];
				CHECK(a.MaxX <= b.MinX || b.MaxX <= a.MinX || a.MaxY <= b.MinY || b.MaxY <= a.MinY);
			}
		}
	});
}

TEST_CASE("TC#32 하나의 전력망이고 외부 전력 자리가 남는다")
{
	ForEveryPlan([](const Plan& plan, Product, int) {
		Groups groups(plan.Placements.size());
		std::map<std::size_t, int> links;
		for (const Connection& wire : plan.Connections)
		{
			if (wire.Kind != Part::PowerLine)
			{
				continue;
			}
			CHECK(wire.From.Placement && wire.To.Placement);
			++links[*wire.From.Placement];
			++links[*wire.To.Placement];
			groups.Join(*wire.From.Placement, *wire.To.Placement);
		}
		CHECK(plan.Placements[plan.ExternalPowerPole].Kind == Part::PowerPole);
		CHECK(links[plan.ExternalPowerPole] <= 3);
		for (std::size_t i = 0; i < plan.Placements.size(); ++i)
		{
			const Part kind = plan.Placements[i].Kind;
			if (IsMachine(kind))
			{
				CHECK(links[i] == 1);
			}
			if (kind == Part::PowerPole)
			{
				CHECK(links[i] <= 4);
			}
			if (IsMachine(kind) || kind == Part::PowerPole)
			{
				CHECK(groups.Find(i) == groups.Find(plan.ExternalPowerPole));
			}
		}
	});
}

TEST_CASE("TC#33 철판 40 의 창고 부품")
{
	const Plan plan = Make(Product::IronPlate, 40.0);
	CHECK(Count(plan, Part::Floor) == 15);
	CHECK(LowerWalls(plan) == 28);
	CHECK(UpperWalls(plan) == 0);
	CHECK(Count(plan, Part::WindowWall) == 16);
	CHECK(Count(plan, Part::BeltWall) == 2);
	CHECK(Count(plan, Part::SlopedRoof) == 10);
	CHECK(Count(plan, Part::FlatRoof) == 5);
	CHECK(Count(plan, Part::LowWall) == 4);
	CHECK(Count(plan, Part::TriangleHighLeft) == 2);
	CHECK(Count(plan, Part::TriangleHighRight) == 2);

	for (const Placement& p : plan.Placements)
	{
		if (p.Kind == Part::SlopedRoof)
		{
			CHECK(p.Facing == (p.Position.Y < 12.0 ? Direction::Right : Direction::Left));
		}
		if (p.Kind == Part::TriangleHighRight)
		{
			CHECK((p.Facing == Direction::Front) == (p.Position.Y < 12.0));
		}
		if (p.Kind == Part::TriangleHighLeft)
		{
			CHECK((p.Facing == Direction::Front) == (p.Position.Y > 12.0));
		}
		const bool inDoorway = Near(p.Position.X, 0.0) && Near(p.Position.Y, 20.0) && p.Position.Z < 8.0;
		CHECK(!inDoorway || p.Kind == Part::Floor);
	}
}

TEST_CASE("TC#34 철 막대 60 의 창고 부품")
{
	const Plan plan = Make(Product::IronRod, 60.0);
	CHECK(Count(plan, Part::Floor) == 25);
	CHECK(Count(plan, Part::WindowWall) == 20);
	CHECK(Count(plan, Part::SlopedRoof) == 20);
	CHECK(Count(plan, Part::FlatRoof) == 5);
	CHECK(UpperWalls(plan) == 2);
	CHECK(Count(plan, Part::LowWall) == 8);
	CHECK(Triangles(plan) == 8);
}

TEST_CASE("TC#35 해제하지 않은 창고 부품은 규칙대로 빠지거나 바뀐다")
{
	const Plan full = Make(Product::IronPlate, 40.0);

	const Plan noFloor = Make(Product::IronPlate, 40.0, Without({Part::Floor}));
	CHECK(std::none_of(noFloor.Placements.begin(), noFloor.Placements.end(), [](const Placement& p) { return IsBuildingPart(p.Kind); }));

	const Plan noWall = Make(Product::IronPlate, 40.0, Without({Part::Wall}));
	CHECK(std::all_of(noWall.Placements.begin(), noWall.Placements.end(), [](const Placement& p) { return !IsBuildingPart(p.Kind) || p.Kind == Part::Floor; }));
	CHECK(Count(noWall, Part::Floor) == 15);

	const Plan noWindow = Make(Product::IronPlate, 40.0, Without({Part::WindowWall}));
	CHECK(Count(noWindow, Part::WindowWall) == 0);
	CHECK(LowerWalls(noWindow) == 44);

	const Plan noBeltWall = Make(Product::IronPlate, 40.0, Without({Part::BeltWall}));
	CHECK(Count(noBeltWall, Part::BeltWall) == 0);
	CHECK(LowerWalls(noBeltWall) == 28);

	const Plan noRoof = Make(Product::IronPlate, 40.0, Without({Part::SlopedRoof}));
	CHECK(Count(noRoof, Part::SlopedRoof) + Count(noRoof, Part::FlatRoof) + Count(noRoof, Part::LowWall) + Triangles(noRoof) == 0);
	CHECK(LowerWalls(noRoof) == 28);

	const Plan noFlatRoof = Make(Product::IronPlate, 40.0, Without({Part::FlatRoof}));
	CHECK(Count(noFlatRoof, Part::FlatRoof) == 0);
	CHECK(Count(noFlatRoof, Part::SlopedRoof) == 10);
	CHECK(Triangles(noFlatRoof) == 4);

	for (const Part part : {Part::TriangleHighLeft, Part::TriangleHighRight, Part::LowWall})
	{
		const Plan open = Make(Product::IronRod, 60.0, Without({part}));
		CHECK(Triangles(open) + Count(open, Part::LowWall) + UpperWalls(open) == 0);
		CHECK(Count(open, Part::SlopedRoof) == 20);
	}
	CHECK(!full.WindowsReplaced);
}

TEST_CASE("TC#36 외관을 빼도 설비 배치는 같다")
{
	const Plan with = Make(Product::Screw, 80.0);
	const Plan without = Make(Product::Screw, 80.0, FullCatalog(), false);
	std::vector<Placement> equipment;
	for (const Placement& p : with.Placements)
	{
		if (!IsBuildingPart(p.Kind))
		{
			equipment.push_back(p);
		}
	}
	CHECK(equipment.size() == without.Placements.size());
	CHECK(with.Connections.size() == without.Connections.size());
	for (std::size_t i = 0; i < std::min(equipment.size(), without.Placements.size()); ++i)
	{
		const Placement& a = equipment[i];
		const Placement& b = without.Placements[i];
		CHECK(a.Kind == b.Kind && a.Facing == b.Facing && Near(a.Position.X, b.Position.X) && Near(a.Position.Y, b.Position.Y) && Near(a.Position.Z, b.Position.Z));
	}
	CHECK(!equipment.empty());
}

TEST_CASE("TC#37 길이는 단위 길이로 나눠 올린다")
{
	CHECK(CostUnits(5.0, 2.0) == 3);
	CHECK(CostUnits(4.0, 2.0) == 2);
	CHECK(CostUnits(0.1, 2.0) == 1);
}

TEST_CASE("TC#38 부족한 양")
{
	const auto shortage = Shortage({{Cement, 100}, {Rod, 10}}, {{Cement, 30}, {Rod, 50}});
	CHECK(AmountOf(shortage, Cement) == 70);
	CHECK(AmountOf(shortage, Rod) == 0);
	CHECK(AmountOf(Shortage({{Silica, 5}}, {}), Silica) == 5);
}

TEST_CASE("TC#39 배율이 적용된 재료와 기둥을 합한다")
{
	Catalog catalog = FullCatalog();
	catalog.Cost[Index(Part::Belt)] = {{Plate, 1}};
	catalog.Cost[Index(Part::PowerLine)] = {{Cable, 1}};
	const Plan one = Make(Product::IronPlate, 20.0, catalog, false);
	CHECK(AmountOf(TotalCost(one, catalog, 3), Cement) == 1 + 3 * 5);
	int beltUnits = 0;
	int wireUnits = 0;
	for (const Connection& c : one.Connections)
	{
		const Vector d{c.To.Position.X - c.From.Position.X, c.To.Position.Y - c.From.Position.Y, c.To.Position.Z - c.From.Position.Z};
		(c.Kind == Part::Belt ? beltUnits : wireUnits) += c.Kind == Part::Belt ? RoundedUnits(std::sqrt(Dot(d, d)), 2.0) : RoundedUnits(std::sqrt(Dot(d, d)), 25.0);
	}
	CHECK(beltUnits > 0 && AmountOf(TotalCost(one, catalog, 0), Plate) == beltUnits);
	CHECK(wireUnits > 0 && AmountOf(TotalCost(one, catalog, 0), Cable) == 8 + wireUnits);

	catalog.Cost[Index(Part::Constructor)] = {{ReinforcedPlate, 4}, {Cable, 16}};
	CHECK(AmountOf(TotalCost(one, catalog, 0), ReinforcedPlate) == 4);
}

TEST_CASE("TC#195 벨트와 전선의 재료는 하나마다 길이를 반올림한 합이다")
{
	Catalog catalog = FullCatalog();
	catalog.Cost[Index(Part::Belt)] = {{Plate, 1}};
	catalog.BeltMetersPerCost = 2.0;
	const auto belts = [&](double meters) {
		Plan plan;
		plan.Connections.push_back({Part::Belt, {{}, {0.0, 0.0, 0.0}}, {{}, {meters, 0.0, 0.0}}});
		return AmountOf(TotalCost(plan, catalog, 0), Plate);
	};
	CHECK(belts(0.5) == 1 && belts(2.0) == 1 && belts(2.9) == 1);
	CHECK(belts(3.0) == 2 && belts(3.5) == 2 && belts(5.0) == 3);
	CHECK(belts(8.5) == 4 && belts(10.5) == 5 && belts(42.5) == 21);

	catalog.Cost[Index(Part::PowerLine)] = {{Plate, 1}};
	catalog.PowerLineMetersPerCost = 25.0;
	const auto wires = [&](double meters, bool isLight) {
		Plan plan;
		(isLight ? plan.LightWires : plan.Connections).push_back({Part::PowerLine, {{}, {0.0, 0.0, 0.0}}, {{}, {meters, 0.0, 0.0}}});
		return AmountOf(TotalCost(plan, catalog, 0), Plate);
	};
	for (const bool isLight : {false, true})
	{
		CHECK(wires(3.0, isLight) == 1 && wires(24.0, isLight) == 1 && wires(29.2, isLight) == 1);
		CHECK(wires(38.0, isLight) == 2 && wires(60.0, isLight) == 2 && wires(80.0, isLight) == 3);
	}
}

TEST_CASE("TC#54 창문 재료가 부족하면 모두 기본 벽으로 바꾼다")
{
	const auto withSilica = [](int amount) {
		std::vector<ItemAmount> owned = Plenty();
		owned.back().Amount = amount;
		const PlanResult result = MakePlan({Product::IronPlate, 40.0, true}, FullCatalog(), owned);
		CHECK(std::holds_alternative<Plan>(result));
		return std::holds_alternative<Plan>(result) ? std::get<Plan>(result) : Plan{};
	};
	const Plan replaced = withSilica(31);
	CHECK(replaced.WindowsReplaced);
	CHECK(Count(replaced, Part::WindowWall) == 0);
	CHECK(LowerWalls(replaced) == 44);
	const Plan kept = withSilica(32);
	CHECK(!kept.WindowsReplaced);
	CHECK(Count(kept, Part::WindowWall) == 16);

	Catalog shared = FullCatalog();
	shared.Cost[Index(Part::PowerPole)] = {{Silica, 1}};
	std::vector<ItemAmount> owned = Plenty();
	owned.back().Amount = 33;
	const PlanResult result = MakePlan({Product::IronPlate, 40.0, true}, shared, owned);
	CHECK(std::holds_alternative<Plan>(result) && std::get<Plan>(result).WindowsReplaced);
}

TEST_CASE("TC#55 철판 40 의 재료")
{
	const auto cost = TotalCost(Make(Product::IronPlate, 40.0), FullCatalog(), 0);
	CHECK(AmountOf(cost, Cement) == 198);
	CHECK(AmountOf(cost, Silica) == 32);
	CHECK(AmountOf(cost, Rod) == 16);
	CHECK(AmountOf(cost, Plate) == 8);
	CHECK(AmountOf(cost, WireItem) == 22);
	CHECK(AmountOf(cost, Cable) == 20);
	CHECK(AmountOf(cost, ReinforcedPlate) == 4);
}

TEST_CASE("TC#40 필수 항목이 잠겨 있으면 이름과 함께 알린다")
{
	for (const Part part : {Part::Smelter, Part::Constructor, Part::Belt, Part::PowerPole, Part::PowerLine})
	{
		const PlanResult result = MakePlan({Product::Screw, 40.0, true}, Without({part}), Plenty());
		CHECK(std::holds_alternative<Locked>(result));
		CHECK(std::holds_alternative<Locked>(result) && std::get<Locked>(result).Missing == decltype(Locked::Missing){part});
	}
	const auto withoutRecipe = [](Product product, RecipeKind recipe) {
		Catalog catalog = FullCatalog();
		catalog.Recipes[Index(recipe)].reset();
		return MakePlan({product, 10.0, true}, catalog, Plenty());
	};
	for (const RecipeKind recipe : {RecipeKind::IronIngot, RecipeKind::IronRod, RecipeKind::Screw})
	{
		const PlanResult result = withoutRecipe(Product::Screw, recipe);
		CHECK(std::holds_alternative<Locked>(result) && std::get<Locked>(result).Missing == decltype(Locked::Missing){recipe});
	}
	CHECK(std::holds_alternative<Plan>(withoutRecipe(Product::IronPlate, RecipeKind::Screw)));
	CHECK(std::holds_alternative<Locked>(withoutRecipe(Product::IronPlate, RecipeKind::IronPlate)));
}

TEST_CASE("TC#112 층마다 같은 줄 수로 요청량을 채운다")
{
	const auto ask = [](double rate, int storeys, bool withBuilding = true) {
		Request request{Product::IronPlate, rate, withBuilding};
		request.Storeys = storeys;
		return MakePlan(request, FullCatalog(), Plenty());
	};
	for (const auto& [rate, lines] : {std::pair{1.0, 2}, std::pair{40.0, 2}, std::pair{41.0, 4}, std::pair{320.0, 16}})
	{
		const PlanResult result = ask(rate, 2);
		CHECK(std::holds_alternative<Plan>(result));
		if (const Plan* plan = std::get_if<Plan>(&result))
		{
			CHECK(plan->Storeys == 2);
			CHECK(plan->Lines == lines);
			CHECK(Near(plan->MaxPerMinute, 20.0 * lines));
			CHECK(Near(plan->OrePerMinute, 30.0 * lines));
			CHECK(Near(plan->MaxMegawatts, 8.0 * lines));
			CHECK(Count(*plan, Part::Smelter) == lines && Count(*plan, Part::Constructor) == lines);
		}
	}
	const PlanResult most = ask(480.0, 3);
	CHECK(std::holds_alternative<Plan>(most) && std::get<Plan>(most).Lines == 24);
	const PlanResult over = ask(321.0, 2);
	CHECK(std::holds_alternative<TooLarge>(over) && Near(std::get<TooLarge>(over).MaxPerMinute, 320.0));
	const PlanResult farOver = ask(481.0, 3);
	CHECK(std::holds_alternative<TooLarge>(farOver) && Near(std::get<TooLarge>(farOver).MaxPerMinute, 480.0));

	const PlanResult bare = ask(60.0, 3, false);
	const PlanResult single = ask(60.0, 1, false);
	CHECK(std::holds_alternative<Plan>(bare) && std::get<Plan>(bare).Storeys == 1 && std::get<Plan>(bare).Lines == 3);
	CHECK(std::get<Plan>(bare).Placements.size() == std::get<Plan>(single).Placements.size());
	CHECK(std::get<Plan>(bare).WidthTiles == std::get<Plan>(single).WidthTiles && std::get<Plan>(bare).DepthTiles == std::get<Plan>(single).DepthTiles);
}

TEST_CASE("TC#113 층마다 설비가 한 층짜리 공장과 같다")
{
	for (const Product product : Products)
	{
		for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
		{
			const Plan single = Make(product, LineRate(product) * lines);
			for (int storeys = 2; storeys <= MaxStoreysOf({product}); ++storeys)
			{
				const Plan plan = MakeStoreys(product, lines, storeys);
				CHECK(plan.WidthTiles == single.WidthTiles + 1 && plan.DepthTiles == single.DepthTiles + 2);
				std::size_t matched = 0;
				for (int storey = 0; storey < storeys; ++storey)
				{
					const double aside[] = {0.0, 2.0, 6.0};
					for (const Placement& p : single.Placements)
					{
						if (IsBuildingPart(p.Kind))
						{
							continue;
						}
						const auto same = std::count_if(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& q) {
							return q.Kind == p.Kind && q.Facing == p.Facing && q.Recipe == p.Recipe && Near(q.Position.X, p.Position.X + 8.0) && Near(q.Position.Y, p.Position.Y + aside[storey])
								&& Near(q.Position.Z, p.Position.Z + storey * StoreyHeight(product));
						});
						CHECK(same == 1);
						matched += static_cast<std::size_t>(same);
					}
				}
				const auto equipment = std::count_if(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return !IsBuildingPart(p.Kind) && p.Kind != Part::Lift; });
				CHECK(static_cast<std::size_t>(equipment) == matched + static_cast<std::size_t>(storeys));
			}
		}
	}
}

TEST_CASE("TC#126 계획하지 않고도 층 높이를 안다")
{
	for (const Product product : CountedProducts())
	{
		CHECK(Near(StoreyMetersOf({product}), StoreyHeight(product)));
		CHECK(MaxStoreysOf({product}) == 1 || Near(MakeStoreys(product, 1, 2).StoreyMeters, StoreyMetersOf({product})));
	}
}

TEST_CASE("TC#114 위층의 원료와 제품도 바닥 높이에서 드나든다")
{
	const std::map<Product, double> oreOfLine = {{Product::IronPlate, 30.0}, {Product::IronRod, 15.0}, {Product::Screw, 10.0}, {Product::CopperSheet, 20.0}, {Product::Wire, 15.0}, {Product::Cable, 15.0}, {Product::Concrete, 45.0}, {Product::ReinforcedPlate, 40.0}, {Product::Rotor, 18.0},
		{Product::Quickwire, 36.0}, {Product::QuartzCrystal, 37.5}, {Product::Silica, 22.5}, {Product::ModularFrame, 48.0}, {Product::SteelBeam, 90.0}, {Product::SteelPipe, 60.0},
		{Product::Stator, 55.0}, {Product::Motor, 20.0}, {Product::SmartPlating, 4.0}, {Product::VersatileFramework, 32.5}, {Product::AutomatedWiring, 52.5}, {Product::EncasedBeam, 54.0}, {Product::CircuitBoard, 45.0}, {Product::AiLimiter, 75.0},
		{Product::HeavyFrame, 75.0}, {Product::Computer, 70.0}, {Product::ModularEngine, 19.0}, {Product::AdaptiveControlUnit, 13.0},
		{Product::AssemblyDirector, 2.25}, {Product::MagneticFieldGenerator, 3.5}, {Product::ThermalRocket, 7.5},
		{Product::ElectromagneticControlRod, 10.0}, {Product::HighSpeedConnector, 60.0 * 67.0 / 56.0}, {Product::Supercomputer, 69.375}, {Product::RadioControlUnit, 43.75}, {Product::TurboMotor, 63.75},
		{Product::CopperPowder, 30.0}, {Product::AluminumIngot, 110.0}, {Product::AluminumCasing, 110.0}, {Product::AlcladSheet, 40.0}, {Product::HeatSink, 60.0}, {Product::EmptyCanister, 30.0}, {Product::EmptyTank, 60.0}, {Product::BlackPowder, 30.0},
		{Product::CrystalOscillator, 34.5}, {Product::PressureCube, 3.0}, {Product::ReanimatedSam, 60.0}, {Product::SamFluctuator, 140.0}, {Product::FicsiteTrigon, 10.0}, {Product::SingularityCell, 96.3}, {Product::BallisticWarpDrive, 48.0}, {Product::UraniumRod, 23.2}, {Product::PlutoniumCell, 30.0}, {Product::PlutoniumRod, 16.0},
		{Product::CompactedCoal, 50.0}, {Product::Fabric, 72.0}, {Product::RifleAmmo, 20.0}, {Product::HomingAmmo, 52.5}, {Product::StunRebar, 60.0}, {Product::ShatterRebar, 25.0}, {Product::Nobelisk, 40.0}, {Product::GasNobelisk, 55.0}, {Product::PulseNobelisk, 6.0}, {Product::ClusterNobelisk, 17.5}, {Product::GasFilter, 60.0}, {Product::HazmatFilter, 37.5}, {Product::ExplosiveRebar, 30.0}, {Product::NukeNobelisk, 20.5}, {Product::IronIngot, 30.0}, {Product::CopperIngot, 30.0}, {Product::SteelIngot, 90.0}, {Product::CateriumIngot, 45.0}, {Product::SolidBiofuel, 60.0}, {Product::IronRebar, 15.0}};
	ForEveryStoreyPlan([&](const Plan& plan, Product product, int lines, int storeys) {
		const std::size_t size = plan.Placements.size();
		std::vector<std::vector<std::size_t>> next(size);
		std::vector<std::vector<std::size_t>> previous(size);
		std::vector<std::size_t> starts;
		std::vector<std::size_t> ends;
		std::set<std::pair<double, double>> outside;
		std::set<std::tuple<std::size_t, double, double, double>> used;
		for (const Connection& belt : plan.Connections)
		{
			if (belt.Kind != Part::Belt)
			{
				continue;
			}
			const Vector span{belt.To.Position.X - belt.From.Position.X, belt.To.Position.Y - belt.From.Position.Y, belt.To.Position.Z - belt.From.Position.Z};
			const double length = std::sqrt(Dot(span, span));
			CHECK(length > 0.5 && length < 56.0 && Near(span.Z, 0.0));
			for (const bool isFrom : {true, false})
			{
				const Endpoint& end = isFrom ? belt.From : belt.To;
				if (!end.Placement)
				{
					CHECK(Near(end.Position.Z, 1.0));
					CHECK(Near(end.Position.X, isFrom ? -2.0 : plan.DepthTiles * TileMeters + 2.0));
					CHECK(outside.insert({end.Position.X, end.Position.Y}).second);
					(isFrom ? starts : ends).push_back(isFrom ? *belt.To.Placement : *belt.From.Placement);
					continue;
				}
				CHECK(used.insert({*end.Placement, end.Position.X, end.Position.Y, end.Position.Z}).second);
				const auto ports = PortsOf(plan.Placements[*end.Placement]);
				const PortSpec* port = FindPort(ports, end.Position);
				CHECK(port != nullptr && port->Output == isFrom && Near(Dot(port->Normal, span), isFrom ? length : -length));
			}
			if (belt.From.Placement && belt.To.Placement)
			{
				next[*belt.From.Placement].push_back(*belt.To.Placement);
				previous[*belt.To.Placement].push_back(*belt.From.Placement);
			}
		}
		const auto reach = [&](const std::vector<std::size_t>& from, const std::vector<std::vector<std::size_t>>& edges) {
			std::set<std::size_t> seen(from.begin(), from.end());
			std::vector<std::size_t> open(from);
			while (!open.empty())
			{
				const std::size_t at = open.back();
				open.pop_back();
				for (const std::size_t to : edges[at])
				{
					if (seen.insert(to).second)
					{
						open.push_back(to);
					}
				}
			}
			return seen;
		};
		const auto fed = reach(starts, next);
		const auto drained = reach(ends, previous);
		int lifts = 0;
		for (std::size_t i = 0; i < size; ++i)
		{
			const Placement& p = plan.Placements[i];
			if (IsMachine(p.Kind) || p.Kind == Part::Splitter || p.Kind == Part::Merger || p.Kind == Part::Lift)
			{
				CHECK(fed.contains(i) && drained.contains(i));
			}
			if (p.Kind == Part::Lift)
			{
				++lifts;
				const double top = std::max(p.Position.Z, p.Position.Z + p.Rise);
				CHECK(Near(std::min(p.Position.Z, p.Position.Z + p.Rise), 1.0));
				CHECK(top > 1.0 && Near(std::fmod(top - 1.0, StoreyHeight(product)), 0.0));
			}
		}
		CHECK(lifts > 0 && lifts * storeys == static_cast<int>(starts.size() + ends.size()) * (storeys - 1));
		for (const std::size_t start : starts)
		{
			double ore = 0.0;
			for (const std::size_t at : reach({start}, next))
			{
				const Placement& p = plan.Placements[at];
				const bool isFirst = p.Kind == Part::Smelter || p.Kind == Part::Foundry || (StartsAtConstructor(product) && p.Kind == Part::Constructor) || (JoinsTwoParts(product) && p.Kind == Part::Assembler) || p.Kind == Part::Manufacturer;
				ore += isFirst ? oreOfLine.at(product) / LanesPerLine(product) : 0.0;
			}
			CHECK(ore > 0.0 && ore <= 60.0 + 1e-6);
		}
		CHECK(plan.Lines == lines * storeys);
	});
}

TEST_CASE("TC#115 여러 층의 설비와 벨트와 승강기와 계단이 겹치지 않는다")
{
	ForEveryStoreyPlan([](const Plan& plan, Product product, int, int storeys) {
		std::vector<Solid> solids;
		for (const Placement& p : plan.Placements)
		{
			const std::optional<Solid> solid = SolidOf(p);
			if (!solid)
			{
				continue;
			}
			CHECK(solid->MinX >= 0.0 && solid->MaxX <= plan.DepthTiles * TileMeters && solid->MinY >= 0.0 && solid->MaxY <= plan.WidthTiles * TileMeters);
			CHECK(solid->MinZ >= -1e-6 && solid->MaxZ <= storeys * StoreyHeight(product));
			CHECK(std::none_of(solids.begin(), solids.end(), [&](const Solid& other) { return Clash(*solid, other); }));
			solids.push_back(*solid);
		}
		for (const Connection& belt : plan.Connections)
		{
			if (belt.Kind != Part::Belt)
			{
				continue;
			}
			// 이어진 설비의 영역에는 벨트 끝이 들어간다.
			const Vector& a = belt.From.Position;
			const Vector& b = belt.To.Position;
			const bool isAlong = Near(a.Y, b.Y);
			const Solid path{std::min(a.X, b.X) - (isAlong ? 0.0 : 1.0), std::max(a.X, b.X) + (isAlong ? 0.0 : 1.0), std::min(a.Y, b.Y) - (isAlong ? 1.0 : 0.0), std::max(a.Y, b.Y) + (isAlong ? 1.0 : 0.0), a.Z - 0.5, a.Z + 1.0};
			for (std::size_t i = 0; i < plan.Placements.size(); ++i)
			{
				if (i != belt.From.Placement && i != belt.To.Placement)
				{
					const std::optional<Solid> solid = SolidOf(plan.Placements[i]);
					CHECK(!solid || !Clash(path, *solid));
				}
			}
		}
	});
}

TEST_CASE("TC#118 계단으로 맨 위층까지 오른다")
{
	ForEveryStoreyPlan([](const Plan& plan, Product product, int, int storeys) {
		const double height = StoreyHeight(product);
		const double lane = (plan.WidthTiles - 0.5) * TileMeters;
		std::vector<Placement> ramps;
		std::vector<Placement> floors;
		for (const Placement& p : plan.Placements)
		{
			if (p.Kind == Part::Ramp)
			{
				CHECK(p.Facing == Direction::Back && Near(p.Position.Y, lane));
				ramps.push_back(p);
			}
			if (p.Kind == Part::Floor)
			{
				floors.push_back(p);
			}
		}
		const int steps = static_cast<int>(height / 4.0);
		CHECK(ramps.size() == static_cast<std::size_t>(steps * (storeys - 1)));
		const auto floorAt = [&](double x, double z) {
			return std::any_of(floors.begin(), floors.end(), [&](const Placement& f) { return Near(f.Position.Y, lane) && Near(f.Position.Z, z) && std::abs(f.Position.X - x) < 4.0; });
		};
		for (int storey = 0; storey + 1 < storeys; ++storey)
		{
			const double base = storey * height;
			CHECK(floorAt(4.0, base));
			CHECK(floorAt(8.0 + steps * TileMeters + 4.0, base + height));
			for (double x = 8.5; x < 8.0 + steps * TileMeters; x += 1.0)
			{
				const double foot = base + (x - 8.0) / 2.0;
				const auto under = std::count_if(ramps.begin(), ramps.end(), [&](const Placement& r) { return std::abs(r.Position.X - x) < 4.0 && Near(r.Position.Z + (x - r.Position.X) / 2.0, foot); });
				CHECK(under == 1);
				CHECK(std::none_of(floors.begin(), floors.end(), [&](const Placement& f) {
					return Near(f.Position.Y, lane) && std::abs(f.Position.X - x) < 4.0 && f.Position.Z > foot && f.Position.Z - 1.0 < foot + 2.5;
				}));
				CHECK(std::none_of(ramps.begin(), ramps.end(), [&](const Placement& r) { return std::abs(r.Position.X - x) < 4.0 && r.Position.Z - 2.0 > foot && r.Position.Z - 2.0 < foot + 2.5; }));
			}
		}
	});
}

TEST_CASE("TC#119 층을 잇는 부품을 해제하지 않았을 때")
{
	const auto ask = [](int storeys, Part part) {
		Request request{Product::IronPlate, 40.0, true};
		request.Storeys = storeys;
		return MakePlan(request, Without({part}), Plenty());
	};
	for (const Part part : {Part::Lift, Part::Floor})
	{
		const PlanResult result = ask(2, part);
		CHECK(std::holds_alternative<Locked>(result) && std::get<Locked>(result).Missing == decltype(Locked::Missing){part});
		CHECK(std::holds_alternative<Plan>(ask(1, part)));
	}
	const PlanResult result = ask(2, Part::Ramp);
	CHECK(std::holds_alternative<Plan>(result));
	if (const Plan* plan = std::get_if<Plan>(&result))
	{
		CHECK(Count(*plan, Part::Ramp) == 0);
		CHECK(Count(*plan, Part::Floor) == plan->WidthTiles * plan->DepthTiles * 2);
		CHECK(plan->Missing == std::vector<Part>{Part::Ramp});
	}
	CHECK(std::get<Plan>(ask(1, Part::Ramp)).Missing.empty());
}

TEST_CASE("TC#120 승강기의 재료는 높이만큼 든다")
{
	Catalog catalog = FullCatalog();
	const Plan plan = MakeStoreys(Product::IronPlate, 1, 3, catalog);
	const int before = AmountOf(TotalCost(plan, catalog, 0), Rod);
	catalog.Cost[Index(Part::Lift)] = {{Rod, 1}};
	CHECK(Count(plan, Part::Lift) == 4);
	CHECK(AmountOf(TotalCost(plan, catalog, 0), Rod) - before == 2 * 6 + 2 * 12);
}

TEST_CASE("TC#143 층수의 최대보다 큰 생산량만 줄이고, 해제하지 않은 품목은 줄이지 않는다")
{
	for (const Product product : Products)
	{
		const double most = LineRate(product) * MaxLinesOf({product});
		CHECK(LineRateOf({product}, FullCatalog()).has_value() && Near(*LineRateOf({product}, FullCatalog()), LineRate(product)));
		for (std::int32_t storeys = 1; storeys <= MaxStoreys; ++storeys)
		{
			CHECK(Near(LimitedRate({product, most * MaxStoreys * 2.0, true, 0, 0, storeys}, FullCatalog()), most * std::min(storeys, MaxStoreysOf({product}))));
			CHECK(LimitedRate({product, 0.25, true, 0, 0, storeys}, FullCatalog()) == 0.25);
		}
		CHECK(Near(LimitedRate({product, most * MaxStoreys, false, 0, 0, MaxStoreys}, FullCatalog()), most));

		const Part machine = IsAccelerated(product) ? Part::ParticleAccelerator : IsConverted(product) ? Part::Converter : IsBlended(product) ? Part::Blender : IsEncoded(product) ? Part::QuantumEncoder : IsPiped(product) ? Part::OilRefinery : IsManufactured(product) ? Part::Manufacturer : JoinsTwoParts(product) ? Part::Assembler : product == Product::AluminumIngot || product == Product::SteelIngot ? Part::Foundry : product == Product::IronIngot || product == Product::CopperIngot || product == Product::CateriumIngot ? Part::Smelter : Part::Constructor;
		CHECK(!LineRateOf({product}, Without({machine})).has_value());
		CHECK(LimitedRate({product, most * MaxStoreys, true, 0, 0, 1}, Without({machine})) == most * MaxStoreys);
	}
}

TEST_CASE("TC#381 해제하지 않은 것을 한 번에 모두, 꼭 필요한 것만 알린다")
{
	for (const Product product : CountedProducts())
	{
		for (std::int32_t storeys = 1; storeys <= MaxStoreysOf({product}); ++storeys)
		{
			for (const int lines : {1, std::min(2, MaxLinesOf({product}))})
			{
				const Request request{product, LineRate(product) * lines * storeys, true, 0, 0, storeys};
				CHECK(TellsAllLocked(FullCatalog(), [&](const Catalog& catalog) { return MakePlan(request, catalog, Plenty()); }));
			}
		}
	}
	Request parts{Product::Stator, 1.0, true};
	parts.MakesParts = true;
	CHECK(TellsAllLocked(FullCatalog(), [&](const Catalog& catalog) { return MakePlan(parts, catalog, Plenty()); }));
}

TEST_CASE("TC#406 유체, 포장 품목, 광석, 주괴의 레시피마다 게임 자료의 양과 전력으로 한 줄을 계획한다")
{
	const Catalog catalog = GameCatalog();
	Catalog quick = catalog;
	quick.FasterBelts = WithFasterBelts({1, 2, 3}).FasterBelts;
	const std::map<Part, double> megawatts = {{Part::Smelter, 4.0}, {Part::Constructor, 4.0}, {Part::Assembler, 15.0}, {Part::Foundry, 16.0}, {Part::Manufacturer, 55.0}, {Part::OilRefinery, 30.0}, {Part::Blender, 75.0}, {Part::Packager, 10.0}, {Part::Converter, 400.0}, {Part::ParticleAccelerator, 1500.0}};
	const std::set<RecipeKind> ingots = {RecipeKind::IronIngot, RecipeKind::CopperIngot, RecipeKind::SteelIngot, RecipeKind::CateriumIngot};
	std::size_t seen = 0;
	for (const GameRecipe& recipe : GameRecipes())
	{
		const RecipeFacts& facts = FactsOf(recipe.Kind);
		if (recipe.Kind < RecipeKind::Charcoal && !ingots.contains(facts.Base))
		{
			continue;
		}
		++seen;
		const Request request = WithRecipe({MadeBy(recipe.Kind), 0.001}, recipe.Kind);
		CHECK(RecipeOf(request) == recipe.Kind);
		for (const Catalog* each : {&catalog, static_cast<const Catalog*>(&quick)})
		{
			const double belt = each == &catalog ? 60.0 : 480.0;
			double cycles = 60.0 / recipe.Seconds;
			for (const std::vector<GameItem>* items : {&recipe.In, &recipe.Out})
			{
				for (const GameItem& item : *items)
				{
					cycles = std::min(cycles, (item.Fluid ? 300.0 : belt) / item.Amount);
				}
			}
			const Plan plan = std::get<Plan>(MakePlan(request, *each, Plenty()));
			CHECK(plan.Lines == 1 && plan.Storeys == 1 && Near(plan.MaxPerMinute, cycles * recipe.Out[0].Amount));
			CHECK(Near(plan.ByproductPerMinute, recipe.Out.size() > 1 ? cycles * recipe.Out[1].Amount : 0.0));
			CHECK(plan.Raws.size() == recipe.In.size());
			for (std::size_t input = 0; input < plan.Raws.size(); ++input)
			{
				CHECK(Near(plan.Raws[input].PerMinute, cycles * recipe.In[input].Amount) && IsFluid(plan.Raws[input]) == recipe.In[input].Fluid);
			}
			CHECK(Count(plan, facts.Machine) == 1 && Near(plan.MaxMegawatts, megawatts.at(facts.Machine)));
			const auto count = [](const std::vector<GameItem>& items, bool fluid) { return static_cast<int>(std::count_if(items.begin(), items.end(), [&](const GameItem& item) { return item.Fluid == fluid; })); };
			const OutsideBelts belts = OutsideBeltsOf(plan);
			CHECK(Inlets(plan) == count(recipe.In, false) && belts.Water == count(recipe.In, true));
			CHECK(belts.Product == count(recipe.Out, false) && belts.FluidOut == count(recipe.Out, true));
		}
		CHECK(TellsAllLocked(catalog, [&](const Catalog& some) { return MakePlan(request, some, Plenty()); }));
	}
	CHECK(seen > 70);
}

TEST_CASE("TC#458 what is gathered by hand becomes biomass, protein and capsules")
{
	const Catalog catalog = GameCatalog();
	struct Expected
	{
		Product Item;
		RecipeKind Recipe;
		double Made;
		double Raw;
	};
	const Expected expected[] = {
		{Product::Biomass, RecipeKind::Biomass, 30.0, 60.0},
		{Product::Biomass, RecipeKind::WoodBiomass, 60.0, 12.0},
		{Product::Biomass, RecipeKind::MyceliaBiomass, 60.0, 6.0},
		{Product::Biomass, RecipeKind::ProteinBiomass, 60.0, 0.6},
		{Product::AlienProtein, RecipeKind::HogProtein, 20.0, 20.0},
		{Product::AlienProtein, RecipeKind::SpitterProtein, 20.0, 20.0},
		{Product::AlienProtein, RecipeKind::HatcherProtein, 20.0, 20.0},
		{Product::AlienProtein, RecipeKind::StingerProtein, 20.0, 20.0},
		{Product::AlienDnaCapsule, RecipeKind::AlienDnaCapsule, 10.0, 10.0}};
	for (const Expected& one : expected)
	{
		const Request request = WithRecipe({one.Item, 0.1}, one.Recipe);
		const Plan plan = std::get<Plan>(MakePlan(request, catalog, Plenty()));
		CHECK(plan.Lines == 1 && Near(plan.MaxPerMinute, one.Made) && Near(plan.OrePerMinute, one.Raw) && Near(plan.MaxMegawatts, 4.0));
		CHECK(Count(plan, Part::Constructor) == 1 && Inlets(plan) == 1 && Outlets(plan) == 1);
		CHECK(MaxStoreysOf(request) == MaxStoreys);
	}
}

TEST_CASE("TC#407 유체를 만드는 공장과 포장기 공장의 벨트와 파이프가 줄마다 연결구와 벽의 구멍에 닿는다")
{
	const Catalog catalog = GameCatalog();
	for (std::size_t index = Index(RecipeKind::Charcoal); index < RecipeCount; ++index)
	{
		const RecipeKind recipe = static_cast<RecipeKind>(index);
		const Part machine = FactsOf(recipe).Machine;
		if (machine == Part::OilRefinery || machine == Part::Blender || machine == Part::Converter || machine == Part::Packager)
		{
			CheckPipedLinks(recipe, catalog);
		}
	}
	const Request packing{Product::PackagedWater, 240.0};
	const Plan plan = std::get<Plan>(MakePlan(packing, catalog, Plenty()));
	CHECK(plan.Lines == 4 && MaxLinesOf(packing) == 4 && MaxStoreysOf(packing) == 1 && plan.WidthTiles == 9 && plan.DepthTiles == 4 && Near(plan.TopMeters, 16.0));
	Request bare = packing;
	bare.WithBuilding = false;
	CHECK(Near(OccupiedHeightMeters(std::get<Plan>(MakePlan(bare, catalog, Plenty()))), 12.0));
	Catalog quick = catalog;
	quick.FasterBelts = WithFasterBelts({1, 2, 3}).FasterBelts;
	const Plan slow = std::get<Plan>(MakePlan({Product::PackagedTurboFuel, 80.0}, catalog, Plenty()));
	CHECK(slow.Lines == 4 && Outlets(slow) == 2);
}

TEST_CASE("TC#409 픽소니움 공장의 파이프가 두 벨트와 다른 벽으로 들어와 병합기에 닿지 않는다")
{
	const Catalog catalog = GameCatalog();
	for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
	{
		Request request{Product::Ficsonium, 10.0};
		request.Shape = shape;
		const Plan plan = std::get<Plan>(MakePlan(request, catalog, Plenty()));
		CHECK(plan.WidthTiles == 6 && plan.DepthTiles == 6 && Inlets(plan) == 2 && Outlets(plan) == 1);
		const Placement& machine = *std::find_if(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return p.Kind == Part::ParticleAccelerator; });
		std::set<double> beltPorts;
		std::set<int> walls;
		for (const Connection& link : plan.Connections)
		{
			if (link.Kind == Part::Belt && link.To.Placement && plan.Placements[*link.To.Placement].Kind == Part::ParticleAccelerator)
			{
				CHECK(Near(link.To.Position.X - machine.Position.X, -11.0));
				beltPorts.insert(link.To.Position.Y - machine.Position.Y);
			}
			if (link.From.Placement || link.Kind == Part::PowerLine)
			{
				continue;
			}
			CHECK(walls.insert(static_cast<int>(link.From.Position.Y / TileMeters)).second);
			if (link.Kind != Part::Pipe)
			{
				continue;
			}
			CHECK(Near(link.To.Position.X - machine.Position.X, -11.9) && Near(link.To.Position.Y - machine.Position.Y, -8.0) && Near(link.To.Position.Z, 1.75));
			CHECK(std::count_if(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::PipeWallHole && Near(p.Position.X, 0.0) && Near(p.Position.Y, link.From.Position.Y) && Near(p.Position.Z, 3.0); }) == 1);
			CHECK(std::none_of(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& other) { return &other != &link && other.Kind != Part::PowerLine && Nearest(link, other) < 2.0; }));
			for (const Placement& p : plan.Placements)
			{
				// 병합기는 사방 2 m 이고 파이프의 반지름은 0.7 m 다.
				CHECK((p.Kind != Part::Merger && p.Kind != Part::PowerPole) || Nearest(link, {Part::PowerLine, {std::nullopt, p.Position}, {std::nullopt, {p.Position.X, p.Position.Y, p.Position.Z + 1.0}}}) > 3.6);
			}
		}
		CHECK(walls.size() == 3 && beltPorts.size() == 2 && Near(*beltPorts.begin(), -16.0) && Near(*beltPorts.rbegin(), -12.0));
	}
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
