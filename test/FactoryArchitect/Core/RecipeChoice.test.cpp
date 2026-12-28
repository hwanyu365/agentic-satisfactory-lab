#include "PlanChecks.h"
#include "RecipeChoice.h"
#include "TestRunner.h"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <tuple>

using namespace FactoryArchitect;
using namespace PlanChecks;

namespace
{
Catalog RichCatalog()
{
	Catalog catalog = FullCatalog();
	catalog.FasterBelts = {{true, 120.0, {}, {}}, {true, 270.0, {}, {}}, {true, 480.0, {}, {}}};
	const auto add = [&](RecipeKind kind, const ProductionRecipe& recipe) { catalog.Recipes[Index(kind)] = recipe; };
	add(RecipeKind::IronAlloyIngot, {12.0, 8.0, 15.0, 2.0});
	add(RecipeKind::BasicIronIngot, {12.0, 5.0, 10.0, 8.0});
	add(RecipeKind::CoatedIronPlate, {8.0, 5.0, 10.0, 1.0});
	add(RecipeKind::SteelCastPlate, {4.0, 1.0, 3.0, 1.0});
	add(RecipeKind::SteelRod, {5.0, 1.0, 4.0});
	add(RecipeKind::AluminumRod, {8.0, 1.0, 7.0});
	add(RecipeKind::CastScrew, {24.0, 5.0, 20.0});
	add(RecipeKind::SteelScrew, {12.0, 1.0, 52.0});
	add(RecipeKind::CopperAlloyIngot, {6.0, 5.0, 10.0, 5.0});
	add(RecipeKind::TemperedCopperIngot, {12.0, 5.0, 12.0, 8.0});
	add(RecipeKind::IronWire, {24.0, 5.0, 9.0});
	add(RecipeKind::CateriumWire, {4.0, 1.0, 8.0});
	add(RecipeKind::FusedWire, {20.0, 4.0, 30.0, 1.0});
	add(RecipeKind::InsulatedCable, {12.0, 9.0, 20.0, 6.0});
	add(RecipeKind::QuickwireCable, {24.0, 3.0, 11.0, 2.0});
	add(RecipeKind::FineConcrete, {12.0, 3.0, 10.0, 12.0});
	add(RecipeKind::RubberConcrete, {6.0, 10.0, 9.0, 2.0});
	add(RecipeKind::AdheredPlate, {16.0, 3.0, 1.0, 1.0});
	add(RecipeKind::BoltedPlate, {12.0, 18.0, 3.0, 50.0});
	add(RecipeKind::StitchedPlate, {32.0, 10.0, 3.0, 20.0});
	add(RecipeKind::CopperRotor, {16.0, 6.0, 3.0, 52.0});
	add(RecipeKind::SteelRotor, {12.0, 2.0, 1.0, 6.0});
	add(RecipeKind::BoltedFrame, {24.0, 3.0, 2.0, 56.0});
	add(RecipeKind::SteeledFrame, {60.0, 2.0, 3.0, 10.0});
	add(RecipeKind::TemperedCateriumIngot, {8.0, 6.0, 3.0, 2.0});
	add(RecipeKind::FusedQuickwire, {8.0, 1.0, 12.0, 5.0});
	add(RecipeKind::FusedQuartzCrystal, {20.0, 25.0, 18.0, 12.0});
	add(RecipeKind::CheapSilica, {8.0, 3.0, 7.0, 5.0});
	add(RecipeKind::CokeSteelIngot, {12.0, 15.0, 20.0, 15.0});
	add(RecipeKind::SolidSteelIngot, {3.0, 2.0, 3.0, 2.0});
	add(RecipeKind::CompactedSteelIngot, {24.0, 2.0, 4.0, 1.0});
	add(RecipeKind::MoldedBeam, {12.0, 24.0, 9.0, 16.0});
	add(RecipeKind::AluminumBeam, {8.0, 3.0, 3.0});
	add(RecipeKind::IronPipe, {12.0, 20.0, 5.0});
	add(RecipeKind::MoldedPipe, {6.0, 5.0, 5.0, 3.0});
	add(RecipeKind::QuickwireStator, {15.0, 4.0, 2.0, 15.0});
	add(RecipeKind::ElectricMotor, {16.0, 1.0, 2.0, 2.0});
	add(RecipeKind::EncasedPipe, {15.0, 6.0, 1.0, 5.0});
	add(RecipeKind::ElectrodeCircuitBoard, {12.0, 4.0, 1.0, 8.0});
	add(RecipeKind::SiliconCircuitBoard, {24.0, 11.0, 5.0, 11.0});
	add(RecipeKind::CateriumCircuitBoard, {48.0, 10.0, 7.0, 30.0});
	add(RecipeKind::PlasticAiLimiter, {15.0, 30.0, 2.0, 7.0});
	add(RecipeKind::CateriumComputer, {16.0, 4.0, 1.0, 14.0, {6.0, 0.0}});
	add(RecipeKind::EncasedHeavyFrame, {64.0, 8.0, 3.0, 10.0, {36.0, 22.0}});
	add(RecipeKind::FlexibleHeavyFrame, {16.0, 5.0, 1.0, 3.0, {20.0, 104.0}});
	add(RecipeKind::RigorMotor, {48.0, 3.0, 6.0, 3.0, {1.0, 0.0}});
	add(RecipeKind::PlasticSmartPlating, {24.0, 1.0, 2.0, 1.0, {3.0, 0.0}});
	add(RecipeKind::HighSpeedWiring, {32.0, 2.0, 4.0, 40.0, {1.0, 0.0}});
	add(RecipeKind::FlexibleFramework, {16.0, 1.0, 2.0, 6.0, {8.0, 0.0}});
	return catalog;
}

Request Picking(Product product, std::initializer_list<RecipeKind> recipes)
{
	Request request{product, 0.001};
	for (const RecipeKind recipe : recipes)
	{
		request = WithRecipe(request, recipe);
	}
	return request;
}

std::string MachinesOf(const std::vector<RecipeKind>& recipes)
{
	const std::map<Part, char> letters = {{Part::Smelter, 'S'}, {Part::Constructor, 'C'}, {Part::Assembler, 'A'}, {Part::Foundry, 'F'}, {Part::CoalGenerator, 'G'}, {Part::Manufacturer, 'M'}};
	std::string text;
	for (const RecipeKind recipe : recipes)
	{
		text += letters.at(FactsOf(recipe).Machine);
	}
	return text;
}

std::vector<RecipeKind> Used(const Request& request) { return RecipesIn(ProductionOf(request)); }

bool Uses(const Request& request, RecipeKind recipe)
{
	const std::vector<RecipeKind> used = Used(request);
	return std::find(used.begin(), used.end(), recipe) != used.end();
}

std::vector<Request> EveryChoice(Product product, const Catalog& catalog)
{
	std::vector<Request> all = {Request{product, 0.001}};
	std::set<std::vector<RecipeKind>> seen = {Used(all.front())};
	for (std::size_t next = 0; next < all.size(); ++next)
	{
		const Request from = all[next];
		for (const RecipeStep& step : RecipeStepsOf(from, catalog))
		{
			for (const RecipeKind choice : step.Choices)
			{
				const Request request = WithRecipe(from, choice);
				if (seen.insert(Used(request)).second)
				{
					all.push_back(request);
				}
			}
		}
	}
	return all;
}

void CheckLayout(const Plan& plan)
{
	const std::size_t size = plan.Placements.size();
	const double depth = plan.DepthTiles * TileMeters;
	std::vector<Solid> solids;
	for (const Placement& p : plan.Placements)
	{
		if (const std::optional<Solid> solid = SolidOf(p))
		{
			CHECK(solid->MinX >= 0.0 && solid->MaxX <= depth && solid->MinY >= 0.0 && solid->MaxY <= plan.WidthTiles * TileMeters);
			CHECK(plan.Storeys == 1 || solid->MaxZ <= plan.Storeys * plan.StoreyMeters);
			CHECK(std::none_of(solids.begin(), solids.end(), [&](const Solid& other) { return Clash(*solid, other); }));
			solids.push_back(*solid);
		}
	}
	Groups flow(size + 2);
	Groups power(size);
	std::set<std::tuple<std::size_t, double, double, double>> used;
	std::vector<std::size_t> fed(size);
	std::vector<std::size_t> drained(size);
	for (const Connection& link : plan.Connections)
	{
		if (link.Kind == Part::PowerLine)
		{
			power.Join(*link.From.Placement, *link.To.Placement);
			continue;
		}
		const Vector span{link.To.Position.X - link.From.Position.X, link.To.Position.Y - link.From.Position.Y, link.To.Position.Z - link.From.Position.Z};
		const double length = std::sqrt(Dot(span, span));
		CHECK(length > 0.5 && Near(span.Z, 0.0));
		for (const bool isFrom : {true, false})
		{
			const Endpoint& end = isFrom ? link.From : link.To;
			if (!end.Placement)
			{
				CHECK(Near(end.Position.X, isFrom ? -2.0 : depth + 2.0) && Near(end.Position.Z, 1.0));
				const auto holes = std::count_if(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) {
					return (p.Kind == Part::BeltWall || p.Kind == Part::WideBeltWall) && Near(p.Position.X, isFrom ? 0.0 : depth) && std::abs(p.Position.Y - end.Position.Y) < TileMeters / 2.0 && (p.Kind == Part::WideBeltWall || Near(p.Position.Y, end.Position.Y));
				});
				CHECK(holes == 1);
				continue;
			}
			CHECK(used.insert({*end.Placement, end.Position.X, end.Position.Y, end.Position.Z}).second);
			const auto ports = PortsOf(plan.Placements[*end.Placement]);
			const PortSpec* port = FindPort(ports, end.Position);
			CHECK(port != nullptr && port->Output == isFrom && Near(Dot(port->Normal, span), isFrom ? length : -length));
			++(isFrom ? drained : fed)[*end.Placement];
		}
	}
	for (std::size_t i = 0; i < size; ++i)
	{
		const Placement& p = plan.Placements[i];
		if (IsMachine(p.Kind))
		{
			const std::size_t wanted = p.Kind == Part::Assembler ? 2 : static_cast<std::size_t>(FactsOf(*p.Recipe).OutsideInputs);
			CHECK(fed[i] == wanted && drained[i] == 1);
			CHECK(FactsOf(*p.Recipe).Machine == p.Kind);
		}
		if (IsMachine(p.Kind) || p.Kind == Part::PowerPole)
		{
			CHECK(power.Find(i) == power.Find(plan.ExternalPowerPole));
		}
		if (p.Kind == Part::Splitter || p.Kind == Part::Merger || p.Kind == Part::Lift)
		{
			CHECK(fed[i] >= 1 && drained[i] >= 1);
		}
	}
}
}

TEST_CASE("TC#267 고른 대체 레시피의 기계와 단계로 계획한다")
{
	for (std::size_t index = 0; index < RecipeCount; ++index)
	{
		CHECK(FactsOf(static_cast<RecipeKind>(index)).Kind == static_cast<RecipeKind>(index));
	}
	const std::tuple<RecipeKind, Product, const char*> expected[] = {
		{RecipeKind::IronAlloyIngot, Product::IronPlate, "FC"},
		{RecipeKind::BasicIronIngot, Product::IronPlate, "FC"},
		{RecipeKind::CoatedIronPlate, Product::IronPlate, "A"},
		{RecipeKind::SteelCastPlate, Product::IronPlate, "F"},
		{RecipeKind::SteelRod, Product::IronRod, "FC"},
		{RecipeKind::AluminumRod, Product::IronRod, "C"},
		{RecipeKind::CastScrew, Product::Screw, "SC"},
		{RecipeKind::SteelScrew, Product::Screw, "FCC"},
		{RecipeKind::CopperAlloyIngot, Product::Wire, "FC"},
		{RecipeKind::TemperedCopperIngot, Product::Wire, "FC"},
		{RecipeKind::IronWire, Product::Wire, "SC"},
		{RecipeKind::CateriumWire, Product::Wire, "SC"},
		{RecipeKind::FusedWire, Product::Wire, "A"},
		{RecipeKind::InsulatedCable, Product::Cable, "A"},
		{RecipeKind::QuickwireCable, Product::Cable, "A"},
		{RecipeKind::FineConcrete, Product::Concrete, "A"},
		{RecipeKind::RubberConcrete, Product::Concrete, "A"},
		{RecipeKind::AdheredPlate, Product::ReinforcedPlate, "A"},
		{RecipeKind::BoltedPlate, Product::ReinforcedPlate, "A"},
		{RecipeKind::StitchedPlate, Product::ReinforcedPlate, "A"},
		{RecipeKind::CopperRotor, Product::Rotor, "A"},
		{RecipeKind::SteelRotor, Product::Rotor, "A"},
		{RecipeKind::BoltedFrame, Product::ModularFrame, "A"},
		{RecipeKind::SteeledFrame, Product::ModularFrame, "A"},
		{RecipeKind::TemperedCateriumIngot, Product::Quickwire, "FC"},
		{RecipeKind::FusedQuickwire, Product::Quickwire, "A"},
		{RecipeKind::FusedQuartzCrystal, Product::QuartzCrystal, "F"},
		{RecipeKind::CheapSilica, Product::Silica, "A"},
		{RecipeKind::CokeSteelIngot, Product::SteelBeam, "FC"},
		{RecipeKind::SolidSteelIngot, Product::SteelBeam, "FC"},
		{RecipeKind::CompactedSteelIngot, Product::SteelBeam, "FC"},
		{RecipeKind::MoldedBeam, Product::SteelBeam, "F"},
		{RecipeKind::AluminumBeam, Product::SteelBeam, "C"},
		{RecipeKind::IronPipe, Product::SteelPipe, "SC"},
		{RecipeKind::MoldedPipe, Product::SteelPipe, "F"},
		{RecipeKind::QuickwireStator, Product::Stator, "A"},
		{RecipeKind::ElectricMotor, Product::Motor, "A"},
		{RecipeKind::EncasedPipe, Product::EncasedBeam, "A"},
		{RecipeKind::ElectrodeCircuitBoard, Product::CircuitBoard, "A"},
		{RecipeKind::SiliconCircuitBoard, Product::CircuitBoard, "A"},
		{RecipeKind::CateriumCircuitBoard, Product::CircuitBoard, "A"},
		{RecipeKind::PlasticAiLimiter, Product::AiLimiter, "A"},
		{RecipeKind::CateriumComputer, Product::Computer, "M"},
		{RecipeKind::EncasedHeavyFrame, Product::HeavyFrame, "M"},
		{RecipeKind::FlexibleHeavyFrame, Product::HeavyFrame, "M"},
		{RecipeKind::RigorMotor, Product::Motor, "M"},
		{RecipeKind::PlasticSmartPlating, Product::SmartPlating, "M"},
		{RecipeKind::HighSpeedWiring, Product::AutomatedWiring, "M"},
		{RecipeKind::FlexibleFramework, Product::VersatileFramework, "M"},
	};
	std::size_t alternates = 0;
	for (std::size_t index = 0; index < RecipeCount; ++index)
	{
		alternates += IsAlternate(static_cast<RecipeKind>(index)) ? 1 : 0;
	}
	CHECK(std::size(expected) == alternates);
	const Catalog catalog = RichCatalog();
	for (const auto& [recipe, product, machines] : expected)
	{
		const Request request = Picking(product, {recipe});
		CHECK(IsAlternate(recipe) && Uses(request, recipe));
		CHECK(MachinesOf(Used(request)) == machines);
		const PlanResult result = MakePlan(request, catalog, Plenty());
		CHECK(std::holds_alternative<Plan>(result));
		const Plan& plan = std::get<Plan>(result);
		CHECK(RawsPerMinute(plan).size() == static_cast<std::size_t>(FactsOf(Used(request).front()).OutsideInputs));
		CHECK(Near(*LineRateOf(request, catalog), plan.MaxPerMinute));
	}

	const Plan plate = std::get<Plan>(MakePlan(Picking(Product::IronPlate, {RecipeKind::IronAlloyIngot}), catalog, Plenty()));
	CHECK(Near(plate.MaxPerMinute, 20.0) && Near(plate.OrePerMinute, 16.0) && Near(plate.SecondOrePerMinute, 4.0) && Near(plate.MaxMegawatts, 20.0));
	const Plan screw = std::get<Plan>(MakePlan(Picking(Product::Screw, {RecipeKind::CastScrew}), catalog, Plenty()));
	CHECK(Near(screw.MaxPerMinute, 50.0) && Near(screw.OrePerMinute, 12.5) && Near(screw.MaxMegawatts, 8.0));
	const Plan rod = std::get<Plan>(MakePlan(Picking(Product::IronRod, {RecipeKind::SteelRod}), catalog, Plenty()));
	CHECK(Near(rod.MaxPerMinute, 48.0) && Near(rod.OrePerMinute, 12.0) && Near(rod.SecondOrePerMinute, 12.0));
}

TEST_CASE("TC#268 고를 수 있는 모든 조합의 설비가 겹치지 않고 모두 이어진다")
{
	std::size_t shapes = 0;
	for (const auto& slow : {false, true})
	{
		Catalog catalog = RichCatalog();
		if (slow)
		{
			catalog.FasterBelts.clear();
		}
		for (std::size_t index = 0; index < ProductCount; ++index)
		{
			const Product product = static_cast<Product>(index);
			if (MakesPower(product))
			{
				continue;
			}
			std::set<std::string> done;
			for (Request request : EveryChoice(product, catalog))
			{
				// 기계의 순서와 분기의 수가 같으면 자리도 같다.
				const double line = *LineRateOf(request, catalog);
				const Plan one = std::get<Plan>(MakePlan(request, catalog, Plenty()));
				const double belt = one.BeltGrade == 0 ? catalog.BeltPerMinute : catalog.FasterBelts[one.BeltGrade - 1].PerMinute;
				const auto group = [&](double perLine) { return std::to_string(std::min(MaxLanes, static_cast<int>(belt / perLine + 1e-9))); };
				if (!done.insert(MachinesOf(Used(request)) + group(one.OrePerMinute) + "/" + group(one.MaxPerMinute)).second)
				{
					continue;
				}
				for (request.Storeys = 1; request.Storeys <= MaxStoreys; ++request.Storeys)
				{
					for (int lines = 1; lines <= MaxLinesOf(request); ++lines)
					{
						request.PerMinute = line * lines * request.Storeys;
						const PlanResult result = MakePlan(request, catalog, Plenty());
						CHECK(std::holds_alternative<Plan>(result));
						const Plan& plan = std::get<Plan>(result);
						CHECK(plan.Lines == lines * request.Storeys);
						CHECK(Near(plan.StoreyMeters, StoreyMetersOf(request)));
						CheckLayout(plan);
						++shapes;
					}
				}
			}
		}
	}
	CHECK(shapes > 500);
}

TEST_CASE("TC#269 레인이 여럿이면 모든 레인이 같은 원료로 시작하는 레시피만 쓴다")
{
	const Catalog catalog = RichCatalog();
	const auto offered = [&](const Request& request) {
		std::set<RecipeKind> choices;
		for (const RecipeStep& step : RecipeStepsOf(request, catalog))
		{
			choices.insert(step.Choices.begin(), step.Choices.end());
		}
		return choices;
	};
	const auto plates = offered(Picking(Product::ReinforcedPlate, {}));
	CHECK(plates == std::set({RecipeKind::IronIngot, RecipeKind::IronPlate, RecipeKind::IronRod, RecipeKind::Screw, RecipeKind::ReinforcedPlate, RecipeKind::CastScrew, RecipeKind::AdheredPlate, RecipeKind::BoltedPlate, RecipeKind::StitchedPlate}));

	for (const RecipeKind recipe : {RecipeKind::IronAlloyIngot, RecipeKind::CoatedIronPlate, RecipeKind::SteelRod, RecipeKind::SteelScrew})
	{
		CHECK(Used(Picking(Product::ReinforcedPlate, {recipe})) == Used(Picking(Product::ReinforcedPlate, {})));
		CHECK(Uses(Picking(Product::ReinforcedPlate, {recipe, RecipeKind::CastScrew}), RecipeKind::CastScrew) || recipe == RecipeKind::SteelScrew);
		CHECK(Uses(Picking(Product::ReinforcedPlate, {RecipeKind::CastScrew, recipe}), RecipeKind::CastScrew) || recipe == RecipeKind::SteelScrew);
	}
	CHECK(MachinesOf(Used(Picking(Product::ReinforcedPlate, {RecipeKind::CastScrew}))) == "SCSCA");
	CHECK(MachinesOf(Used(Picking(Product::ReinforcedPlate, {RecipeKind::CastScrew, RecipeKind::AdheredPlate}))) == "A");
	CHECK(MachinesOf(Used(Picking(Product::Rotor, {RecipeKind::AluminumRod}))) == "CCCA");
	CHECK(Uses(Picking(Product::Rotor, {RecipeKind::AluminumRod, RecipeKind::CastScrew}), RecipeKind::CastScrew));
	CHECK(!Uses(Picking(Product::Rotor, {RecipeKind::AluminumRod, RecipeKind::CastScrew}), RecipeKind::AluminumRod));
	CHECK(!Uses(Picking(Product::ModularFrame, {RecipeKind::AdheredPlate}), RecipeKind::AdheredPlate));
	CHECK(!offered(Picking(Product::ModularFrame, {})).contains(RecipeKind::AluminumRod));
}

TEST_CASE("TC#270 해제한 대체 레시피만 고를 수 있고 나머지는 수로 알린다")
{
	const auto ingots = [](const Request& request, const Catalog& catalog) { return RecipeStepsOf(request, catalog).front(); };
	Catalog catalog = RichCatalog();
	const RecipeStep open = ingots({Product::IronPlate}, catalog);
	CHECK(open.Chosen == RecipeKind::IronIngot && open.Locked == 0);
	CHECK(open.Choices == std::vector({RecipeKind::IronIngot, RecipeKind::IronAlloyIngot, RecipeKind::BasicIronIngot}));

	catalog.Recipes[Index(RecipeKind::IronAlloyIngot)].reset();
	const RecipeStep half = ingots({Product::IronPlate}, catalog);
	CHECK(half.Choices == std::vector({RecipeKind::IronIngot, RecipeKind::BasicIronIngot}) && half.Locked == 1);

	const RecipeStep none = ingots({Product::IronPlate}, FullCatalog());
	CHECK(none.Choices == std::vector({RecipeKind::IronIngot}) && none.Locked == 2);

	Request request = Picking(Product::IronPlate, {RecipeKind::IronAlloyIngot});
	CHECK(ingots(request, RichCatalog()).Chosen == RecipeKind::IronAlloyIngot);
	const PlanResult blocked = MakePlan(request, catalog, Plenty());
	CHECK(std::holds_alternative<Locked>(blocked) && std::get<Locked>(blocked).Missing == decltype(Locked::Missing){RecipeKind::IronAlloyIngot});
	DropLockedRecipes(request, catalog);
	CHECK(request.Recipes.empty() && Used(request) == Used({Product::IronPlate}));
	CHECK(std::holds_alternative<Plan>(MakePlan(request, catalog, Plenty())));

	Request both = Picking(Product::IronPlate, {RecipeKind::IronAlloyIngot, RecipeKind::CastScrew});
	DropLockedRecipes(both, catalog);
	CHECK(both.Recipes == std::vector({RecipeKind::CastScrew}));

	Catalog noBase = RichCatalog();
	noBase.Recipes[Index(RecipeKind::IronIngot)].reset();
	CHECK(std::holds_alternative<Plan>(MakePlan(Picking(Product::IronPlate, {RecipeKind::IronAlloyIngot}), noBase, Plenty())));
}

TEST_CASE("TC#271 한 단계에는 마지막에 고른 레시피만 남는다")
{
	Request request = Picking(Product::Screw, {RecipeKind::CastScrew, RecipeKind::IronAlloyIngot, RecipeKind::SteelScrew});
	CHECK(request.Recipes.size() == 2 && MachinesOf(Used(request)) == "FCC");
	CHECK(Uses(request, RecipeKind::SteelScrew) && !Uses(request, RecipeKind::CastScrew));
	request = WithRecipe(request, RecipeKind::Screw);
	CHECK(request.Recipes == std::vector({RecipeKind::IronAlloyIngot}) && MachinesOf(Used(request)) == "FCC" && Uses(request, RecipeKind::IronRod));
	request = WithRecipe(request, RecipeKind::IronIngot);
	CHECK(request.Recipes.empty() && Used(request) == Used({Product::Screw}));
	CHECK(RecipeOf(Picking(Product::Screw, {RecipeKind::CastScrew})) == RecipeKind::CastScrew);
	CHECK(RecipeOf({Product::ModularFrame}) == RecipeKind::ModularFrame);
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
