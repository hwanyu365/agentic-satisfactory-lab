#include "GameRecipes.h"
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
	add(RecipeKind::ElectromagneticConnectionRod, {15.0, 2.0, 2.0, 1.0});
	add(RecipeKind::SiliconConnector, {40.0, 60.0, 2.0, 25.0, {2.0, 0.0}});
	add(RecipeKind::SuperStateComputer, {25.0, 3.0, 1.0, 1.0, {10.0, 25.0}});
	add(RecipeKind::OverclockedSupercomputer, {20.0, 2.0, 1.0, 2.0});
	add(RecipeKind::RadioConnectionUnit, {16.0, 4.0, 1.0, 2.0, {12.0, 0.0}});
	add(RecipeKind::RadioControlSystem, {40.0, 1.0, 3.0, 10.0, {60.0, 30.0}});
	add(RecipeKind::ElectricTurboMotor, {64.0, 7.0, 3.0, 9.0, {5.0, 7.0}});
	add(RecipeKind::PressureTurboMotor, {32.0, 4.0, 2.0, 1.0, {24.0, 8.0}});
	add(RecipeKind::PureAluminumIngot, {2.0, 2.0, 1.0});
	add(RecipeKind::AlcladCasing, {8.0, 20.0, 15.0, 10.0});
	add(RecipeKind::HeatExchanger, {6.0, 3.0, 1.0, 3.0});
	add(RecipeKind::SteelCanister, {6.0, 4.0, 4.0});
	add(RecipeKind::CoatedIronCanister, {4.0, 2.0, 4.0, 1.0});
	add(RecipeKind::FineBlackPowder, {8.0, 1.0, 6.0, 2.0});
	add(RecipeKind::InsulatedOscillator, {32.0, 10.0, 1.0, 7.0, {1.0, 0.0}});
	add(RecipeKind::CrystalComputer, {36.0, 3.0, 2.0, 1.0});
	add(RecipeKind::UraniumUnit, {300.0, 100.0, 3.0, 10.0, {3.0, 10.0}});
	add(RecipeKind::PlutoniumUnit, {120.0, 20.0, 1.0, 1.0});
	add(RecipeKind::CoolingDevice, {24.0, 4.0, 2.0, 1.0, {24.0, 0.0}});
	add(RecipeKind::HeatFusedFrame, {20.0, 1.0, 1.0, 50.0, {8.0, 10.0}});
	add(RecipeKind::RecycledPlastic, {12.0, 6.0, 12.0, 6.0});
	add(RecipeKind::RecycledRubber, {12.0, 6.0, 12.0, 6.0});
	add(RecipeKind::CrudePlastic, {6.0, 3.0, 2.0, 0.0, {}, false, 1.0});
	add(RecipeKind::CrudeRubber, {6.0, 3.0, 2.0, 0.0, {}, false, 2.0});
	add(RecipeKind::ElectrodeScrap, {4.0, 4.0, 20.0, 12.0, {}, false, 7.0});
	add(RecipeKind::InstantScrap, {6.0, 15.0, 30.0, 10.0, {5.0, 6.0}, false, 5.0});
	add(RecipeKind::FertileUranium, {12.0, 5.0, 20.0, 5.0, {3.0, 5.0}, false, 8.0});
	add(RecipeKind::TurboDiamond, {3.0, 30.0, 3.0, 2.0, {}, false, 0.0, 750.0});
	add(RecipeKind::PetroleumDiamond, {2.0, 24.0, 1.0, 0.0, {}, false, 0.0, 750.0});
	add(RecipeKind::OilDiamond, {3.0, 10.0, 2.0, 0.0, {}, false, 0.0, 750.0});
	add(RecipeKind::CloudyDiamond, {3.0, 12.0, 1.0, 24.0, {}, false, 0.0, 750.0});
	add(RecipeKind::DarkMatterTrap, {2.0, 1.0, 2.0, 5.0, {}, false, 0.0, 1500.0});
	add(RecipeKind::DarkMatterCrystallization, {3.0, 10.0, 1.0, 0.0, {}, false, 0.0, 1500.0});
	add(RecipeKind::WetConcrete, {3.0, 6.0, 4.0, 5.0});
	add(RecipeKind::SteamedCopperSheet, {8.0, 3.0, 3.0, 3.0});
	add(RecipeKind::PureQuartzCrystal, {8.0, 9.0, 7.0, 5.0});
	add(RecipeKind::PurifiedQuartz, {12.0, 24.0, 15.0, 2.0, {}, false, 12.0});
	add(RecipeKind::CoatedCable, {8.0, 5.0, 9.0, 2.0});
	add(RecipeKind::DistilledSilica, {6.0, 5.0, 27.0, 12.0, {10.0, 0.0}, false, 8.0});
	add(RecipeKind::InstantPlutoniumCell, {120.0, 150.0, 20.0, 20.0, {}, false, 0.0, 750.0});
	add(RecipeKind::ClassicBattery, {8.0, 6.0, 4.0, 7.0, {8.0, 12.0}});
	add(RecipeKind::InfusedUraniumCell, {12.0, 5.0, 4.0, 3.0, {5.0, 15.0}});
	add(RecipeKind::PureIronIngot, {12.0, 7.0, 13.0, 4.0});
	add(RecipeKind::PureCopperIngot, {24.0, 6.0, 15.0, 4.0});
	add(RecipeKind::PureCateriumIngot, {5.0, 2.0, 1.0, 2.0});
	add(RecipeKind::LeachedIronIngot, {6.0, 5.0, 10.0, 1.0});
	add(RecipeKind::LeachedCopperIngot, {12.0, 9.0, 22.0, 5.0});
	add(RecipeKind::LeachedCateriumIngot, {10.0, 9.0, 6.0, 5.0});
	add(RecipeKind::BiofuelPower, {3.0, 1.0, 250.0});
	add(RecipeKind::TurboFuelPower, {8.0, 1.0, 250.0});
	add(RecipeKind::RocketFuelPower, {14.4, 1.0, 250.0});
	add(RecipeKind::IonizedFuelPower, {20.0, 1.0, 250.0});
	add(RecipeKind::PlutoniumPower, {600.0, 1.0, 2500.0, 2400.0});
	add(RecipeKind::FicsoniumPower, {60.0, 1.0, 2500.0, 240.0});
	add(RecipeKind::PolyesterFabric, {2.0, 1.0, 1.0, 1.0});
	add(RecipeKind::AluminumFicsiteIngot, {2.0, 2.0, 1.0, 4.0, {}, false, 0.0, 400.0});
	add(RecipeKind::CateriumFicsiteIngot, {4.0, 3.0, 1.0, 4.0, {}, false, 0.0, 400.0});
	add(RecipeKind::PinkDiamond, {4.0, 8.0, 1.0, 3.0, {}, false, 0.0, 400.0});
	const Catalog game = GameCatalog();
	std::copy(game.Recipes.begin() + Index(RecipeKind::Charcoal), game.Recipes.end(), catalog.Recipes.begin() + Index(RecipeKind::Charcoal));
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
	const std::map<Part, char> letters = {{Part::Smelter, 'S'}, {Part::Constructor, 'C'}, {Part::Assembler, 'A'}, {Part::Foundry, 'F'}, {Part::CoalGenerator, 'G'}, {Part::FuelGenerator, 'G'}, {Part::NuclearGenerator, 'G'}, {Part::BiomassGenerator, 'G'}, {Part::Manufacturer, 'M'}, {Part::ParticleAccelerator, 'P'}, {Part::Blender, 'B'}, {Part::OilRefinery, 'R'}, {Part::QuantumEncoder, 'Q'}, {Part::Converter, 'V'}, {Part::Packager, 'K'}};
	std::string text;
	for (const RecipeKind recipe : recipes)
	{
		text += letters.at(FactsOf(recipe).Machine);
	}
	return text;
}

// 자리를 정하는 것: 레인마다 기계의 순서와 밖에서 받는 재료의 수.
std::string ShapeOf(const Request& request)
{
	const Production production = ProductionOf(request);
	std::string text;
	for (const std::vector<RecipeKind>& lane : production.Lanes)
	{
		text += MachinesOf(lane) + std::to_string(FactsOf(lane.front()).OutsideInputs) + "|";
	}
	return text + MachinesOf(production.Assemblies);
}

std::vector<RecipeKind> Used(const Request& request) { return RecipesIn(ProductionOf(request)); }

bool Uses(const Request& request, RecipeKind recipe)
{
	const std::vector<RecipeKind> used = Used(request);
	return std::find(used.begin(), used.end(), recipe) != used.end();
}

Request MakingParts(Request request)
{
	request.MakesParts = true;
	return request;
}

std::vector<Request> EveryChoice(Product product, const Catalog& catalog)
{
	std::vector<Request> all = {Request{product, 0.001}, MakingParts(Request{product, 0.001})};
	std::set<std::vector<RecipeKind>> seen = {Used(all.front()), Used(all.back())};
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
		if (link.Kind == Part::Pipe)
		{
			CHECK(link.From.Placement.has_value() != link.To.Placement.has_value());
			const Endpoint& inside = link.From.Placement ? link.From : link.To;
			CHECK(used.insert({*inside.Placement, inside.Position.X, inside.Position.Y, inside.Position.Z}).second);
			++(link.From.Placement ? drained : fed)[*inside.Placement];
			continue;
		}
		const Vector span{link.To.Position.X - link.From.Position.X, link.To.Position.Y - link.From.Position.Y, link.To.Position.Z - link.From.Position.Z};
		const double length = std::sqrt(Dot(span, span));
		CHECK(length > 0.5 && length <= 56.0 && Near(span.Z, 0.0));
		// 게임은 31 m 벨트를 반 단위에 조금 못 미치게 재어 재료를 하나 적게 센다.
		CHECK(!Near(length, 31.0));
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
			CHECK(fed[i] == wanted && drained[i] == (FactsOf(*p.Recipe).GivesByproduct ? 2u : 1u));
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
		{RecipeKind::ElectromagneticConnectionRod, Product::ElectromagneticControlRod, "A"},
		{RecipeKind::SiliconConnector, Product::HighSpeedConnector, "M"},
		{RecipeKind::SuperStateComputer, Product::Supercomputer, "M"},
		{RecipeKind::OverclockedSupercomputer, Product::Supercomputer, "A"},
		{RecipeKind::RadioConnectionUnit, Product::RadioControlUnit, "M"},
		{RecipeKind::RadioControlSystem, Product::RadioControlUnit, "M"},
		{RecipeKind::ElectricTurboMotor, Product::TurboMotor, "M"},
		{RecipeKind::PressureTurboMotor, Product::TurboMotor, "M"},
		{RecipeKind::PureAluminumIngot, Product::AluminumIngot, "S"},
		{RecipeKind::AlcladCasing, Product::AluminumCasing, "A"},
		{RecipeKind::HeatExchanger, Product::HeatSink, "A"},
		{RecipeKind::SteelCanister, Product::EmptyCanister, "FC"},
		{RecipeKind::CoatedIronCanister, Product::EmptyCanister, "A"},
		{RecipeKind::FineBlackPowder, Product::BlackPowder, "A"},
		{RecipeKind::InsulatedOscillator, Product::CrystalOscillator, "M"},
		{RecipeKind::CrystalComputer, Product::Computer, "A"},
		{RecipeKind::UraniumUnit, Product::UraniumRod, "M"},
		{RecipeKind::PlutoniumUnit, Product::PlutoniumRod, "A"},
		{RecipeKind::CoolingDevice, Product::CoolingSystem, "B"},
		{RecipeKind::HeatFusedFrame, Product::FusedFrame, "B"},
		{RecipeKind::RecycledPlastic, Product::Plastic, "R"},
		{RecipeKind::RecycledRubber, Product::Rubber, "R"},
		{RecipeKind::CrudePlastic, Product::Plastic, "R"},
		{RecipeKind::CrudeRubber, Product::Rubber, "R"},
		{RecipeKind::ElectrodeScrap, Product::AluminumScrap, "R"},
		{RecipeKind::InstantScrap, Product::AluminumScrap, "B"},
		{RecipeKind::FertileUranium, Product::NonFissileUranium, "B"},
		{RecipeKind::TurboDiamond, Product::Diamond, "P"},
		{RecipeKind::PetroleumDiamond, Product::Diamond, "P"},
		{RecipeKind::OilDiamond, Product::Diamond, "P"},
		{RecipeKind::CloudyDiamond, Product::Diamond, "P"},
		{RecipeKind::DarkMatterTrap, Product::DarkMatterCrystal, "P"},
		{RecipeKind::DarkMatterCrystallization, Product::DarkMatterCrystal, "P"},
		{RecipeKind::WetConcrete, Product::Concrete, "R"},
		{RecipeKind::SteamedCopperSheet, Product::CopperSheet, "R"},
		{RecipeKind::PureQuartzCrystal, Product::QuartzCrystal, "R"},
		{RecipeKind::PurifiedQuartz, Product::QuartzCrystal, "R"},
		{RecipeKind::CoatedCable, Product::Cable, "R"},
		{RecipeKind::DistilledSilica, Product::Silica, "B"},
		{RecipeKind::InstantPlutoniumCell, Product::PlutoniumCell, "P"},
		{RecipeKind::ClassicBattery, Product::Battery, "M"},
		{RecipeKind::InfusedUraniumCell, Product::UraniumCell, "M"},
		{RecipeKind::PureIronIngot, Product::IronPlate, "RC"},
		{RecipeKind::PureCopperIngot, Product::Wire, "RC"},
		{RecipeKind::PureCateriumIngot, Product::Quickwire, "RC"},
		{RecipeKind::LeachedIronIngot, Product::IronPlate, "RC"},
		{RecipeKind::LeachedCopperIngot, Product::Wire, "RC"},
		{RecipeKind::LeachedCateriumIngot, Product::Quickwire, "RC"},
		{RecipeKind::BiofuelPower, Product::FuelPower, "G"},
		{RecipeKind::TurboFuelPower, Product::FuelPower, "G"},
		{RecipeKind::RocketFuelPower, Product::FuelPower, "G"},
		{RecipeKind::IonizedFuelPower, Product::FuelPower, "G"},
		{RecipeKind::PlutoniumPower, Product::NuclearPower, "G"},
		{RecipeKind::FicsoniumPower, Product::NuclearPower, "G"},
		{RecipeKind::PolyesterFabric, Product::Fabric, "R"},
		{RecipeKind::AluminumFicsiteIngot, Product::FicsiteIngot, "V"},
		{RecipeKind::CateriumFicsiteIngot, Product::FicsiteIngot, "V"},
		{RecipeKind::PinkDiamond, Product::Diamond, "V"},
		{RecipeKind::Charcoal, Product::Coal, "C"},
		{RecipeKind::Biocoal, Product::Coal, "C"},
		{RecipeKind::SulfurCopperOre, Product::CopperOre, "V"},
		{RecipeKind::QuartzCateriumOre, Product::CateriumOre, "V"},
		{RecipeKind::LimestoneCoal, Product::Coal, "V"},
		{RecipeKind::BauxiteRawQuartz, Product::RawQuartz, "V"},
		{RecipeKind::IronSulfur, Product::Sulfur, "V"},
		{RecipeKind::CopperBauxite, Product::Bauxite, "V"},
		{RecipeKind::ResidualFuel, Product::LiquidFuel, "R"},
		{RecipeKind::DilutedFuel, Product::LiquidFuel, "B"},
		{RecipeKind::SloppyAlumina, Product::AluminaSolution, "R"},
		{RecipeKind::TurboHeavyFuel, Product::TurboFuel, "R"},
		{RecipeKind::TurboBlendFuel, Product::TurboFuel, "B"},
		{RecipeKind::NitroRocketFuel, Product::RocketFuel, "B"},
		{RecipeKind::DarkIonFuel, Product::IonizedFuel, "V"},
		{RecipeKind::CateriumNitrogenGas, Product::NitrogenGas, "V"},
		{RecipeKind::DilutedPackagedFuel, Product::PackagedFuel, "R"},
		{RecipeKind::UnpackedResidue, Product::HeavyOilResidue, "K"},
		{RecipeKind::UnpackedFuel, Product::LiquidFuel, "K"},
		{RecipeKind::UnpackedBiofuel, Product::LiquidBiofuel, "K"},
		{RecipeKind::UnpackedTurboFuel, Product::TurboFuel, "K"},
		{RecipeKind::UnpackedAlumina, Product::AluminaSolution, "K"},
		{RecipeKind::UnpackedSulfuricAcid, Product::SulfuricAcid, "K"},
		{RecipeKind::UnpackedNitricAcid, Product::NitricAcid, "K"},
		{RecipeKind::UnpackedNitrogen, Product::NitrogenGas, "K"},
		{RecipeKind::UnpackedRocketFuel, Product::RocketFuel, "K"},
		{RecipeKind::UnpackedIonizedFuel, Product::IonizedFuel, "K"},
		{RecipeKind::PackagedTurboAmmo, Product::TurboAmmo, "M"},
		{RecipeKind::WoodBiomass, Product::Biomass, "C"},
		{RecipeKind::MyceliaBiomass, Product::Biomass, "C"},
		{RecipeKind::ProteinBiomass, Product::Biomass, "C"},
		{RecipeKind::SpitterProtein, Product::AlienProtein, "C"},
		{RecipeKind::HatcherProtein, Product::AlienProtein, "C"},
		{RecipeKind::StingerProtein, Product::AlienProtein, "C"},
		{RecipeKind::CompactedCoalPower, Product::CoalPower, "G"},
		{RecipeKind::PetroleumCokePower, Product::CoalPower, "G"},
		{RecipeKind::SolidBiofuelPower, Product::BiomassPower, "G"},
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
				if (!done.insert(ShapeOf(request) + std::to_string(one.Raws.size()) + ":" + group(one.OrePerMinute) + "/" + group(one.MaxPerMinute)).second)
				{
					continue;
				}
				for (request.Storeys = 1; request.Storeys <= MaxStoreysOf(request); ++request.Storeys)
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

TEST_CASE("TC#269 레인이 여럿인 품목도 레인마다 다른 원료로 시작하는 레시피를 고른다")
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
	CHECK(plates == std::set({RecipeKind::IronIngot, RecipeKind::IronPlate, RecipeKind::IronRod, RecipeKind::Screw, RecipeKind::ReinforcedPlate, RecipeKind::IronAlloyIngot, RecipeKind::BasicIronIngot, RecipeKind::CoatedIronPlate, RecipeKind::SteelCastPlate, RecipeKind::SteelRod, RecipeKind::AluminumRod, RecipeKind::CastScrew, RecipeKind::SteelScrew, RecipeKind::AdheredPlate, RecipeKind::BoltedPlate, RecipeKind::StitchedPlate}));

	for (const RecipeKind recipe : {RecipeKind::IronAlloyIngot, RecipeKind::CoatedIronPlate})
	{
		for (const Request& both : {Picking(Product::ReinforcedPlate, {recipe, RecipeKind::CastScrew}), Picking(Product::ReinforcedPlate, {RecipeKind::CastScrew, recipe})})
		{
			CHECK(Uses(both, recipe) && Uses(both, RecipeKind::CastScrew));
		}
	}
	CHECK(MachinesOf(Used(Picking(Product::ReinforcedPlate, {RecipeKind::CastScrew}))) == "SCSCA");
	CHECK(MachinesOf(Used(Picking(Product::ReinforcedPlate, {RecipeKind::SteelScrew}))) == "SCFCCA");
	CHECK(MachinesOf(Used(Picking(Product::ReinforcedPlate, {RecipeKind::IronAlloyIngot, RecipeKind::CoatedIronPlate}))) == "AFCCA");
	CHECK(MachinesOf(Used(Picking(Product::ReinforcedPlate, {RecipeKind::CastScrew, RecipeKind::AdheredPlate}))) == "A");
	CHECK(MachinesOf(Used(Picking(Product::Rotor, {RecipeKind::AluminumRod}))) == "CCCA");
	CHECK(MachinesOf(Used(Picking(Product::Rotor, {RecipeKind::AluminumRod, RecipeKind::CastScrew}))) == "CSCA");
	CHECK(MachinesOf(Used(Picking(Product::ModularFrame, {RecipeKind::AluminumRod}))) == "SCCCCAA");
	CHECK(!Uses(Picking(Product::ModularFrame, {RecipeKind::AdheredPlate}), RecipeKind::AdheredPlate));
}

TEST_CASE("TC#307 레인마다 원료가 다르면 입구마다 원료와 양을 준다")
{
	const Catalog catalog = RichCatalog();
	const auto one = [&](const Request& request) { return std::get<Plan>(MakePlan(request, catalog, Plenty())); };
	const auto gives = [](const Plan& plan, const std::vector<std::tuple<RecipeKind, std::size_t, double>>& expected) {
		return std::equal(plan.Raws.begin(), plan.Raws.end(), expected.begin(), expected.end(), [](const RawFlow& raw, const auto& want) {
			return raw.Recipe == std::get<0>(want) && raw.Input == std::get<1>(want) && Near(raw.PerMinute, std::get<2>(want));
		});
	};

	// 철판 20개와 나사 40개가 한 줄의 양이다 → 주괴 30개와 10개가 든다.
	const Request alloy = Picking(Product::ReinforcedPlate, {RecipeKind::IronAlloyIngot});
	const Plan plate = one(alloy);
	CHECK(Near(plate.MaxPerMinute, 10.0 / 3.0) && plate.WidthTiles == 5 && MaxLinesOf(alloy) == 2);
	CHECK(gives(plate, {{RecipeKind::IronAlloyIngot, 0, 16.0}, {RecipeKind::IronAlloyIngot, 1, 4.0}, {RecipeKind::IronAlloyIngot, 0, 16.0 / 3.0}, {RecipeKind::IronAlloyIngot, 1, 4.0 / 3.0}}));
	CHECK(OutsideBeltsOf(plate).Ore == 1);

	const Request mixed = Picking(Product::Rotor, {RecipeKind::AluminumRod, RecipeKind::CastScrew});
	const Plan rotor = one(mixed);
	CHECK(Near(rotor.MaxPerMinute, 2.0) && rotor.WidthTiles == 3 && MaxLinesOf(mixed) == 4);
	CHECK(gives(rotor, {{RecipeKind::AluminumRod, 0, 10.0 / 7.0}, {RecipeKind::IronIngot, 0, 12.5}}));

	const Request steel = Picking(Product::ReinforcedPlate, {RecipeKind::SteelScrew});
	const Plan screws = one(steel);
	CHECK(screws.WidthTiles == 4 && MaxLinesOf(steel) == 2 && screws.Raws.size() == 3);
	CHECK(screws.Raws[0].Recipe == RecipeKind::IronIngot && screws.Raws[1].Recipe == RecipeKind::SteelIngot && screws.Raws[2].Input == 1);

	const Request frame = Picking(Product::ModularFrame, {RecipeKind::IronAlloyIngot, RecipeKind::AluminumRod});
	CHECK(one(frame).WidthTiles == 5 && MaxLinesOf(frame) == 2 && one(frame).Raws.size() == 4);
	const Request wide = Picking(Product::ModularFrame, {RecipeKind::IronAlloyIngot});
	CHECK(one(wide).WidthTiles == 7 && MaxLinesOf(wide) == 1 && one(wide).Raws.size() == 6);

	const Plan same = one(Picking(Product::Rotor, {RecipeKind::AluminumRod}));
	CHECK(gives(same, {{RecipeKind::AluminumRod, 0, same.OrePerMinute}}) && OutsideBeltsOf(same).Ore == 1);
}

TEST_CASE("TC#311 조립기 하나로 만드는 품목의 두 부품을 앞 레인에서 만든다")
{
	const Catalog catalog = RichCatalog();
	const auto lanes = [](const Request& request) {
		const Production made = ProductionOf(request);
		std::vector<RecipeKind> ends;
		for (const std::vector<RecipeKind>& lane : made.Lanes)
		{
			ends.push_back(lane.back());
		}
		ends.insert(ends.end(), made.Assemblies.begin(), made.Assemblies.end());
		return ends;
	};
	using enum RecipeKind;
	const std::vector<std::pair<Request, std::vector<RecipeKind>>> cases = {
		{Picking(Product::ReinforcedPlate, {StitchedPlate}), {IronPlate, Wire, StitchedPlate}},
		{Picking(Product::ReinforcedPlate, {BoltedPlate}), {IronPlate, Screw, BoltedPlate}},
		{Picking(Product::Rotor, {CopperRotor}), {CopperSheet, Screw, CopperRotor}},
		{Picking(Product::Rotor, {SteelRotor}), {SteelPipe, Wire, SteelRotor}},
		{Picking(Product::ModularFrame, {BoltedFrame}), {IronPlate, Screw, Screw, ReinforcedPlate, BoltedFrame}},
		{Picking(Product::ModularFrame, {SteeledFrame}), {IronPlate, Screw, SteelPipe, ReinforcedPlate, SteeledFrame}},
		{Picking(Product::Stator, {}), {SteelPipe, Wire, Stator}},
		{Picking(Product::Stator, {QuickwireStator}), {SteelPipe, Quickwire, QuickwireStator}},
		{Picking(Product::EncasedBeam, {}), {SteelBeam, Concrete, EncasedBeam}},
		{Picking(Product::EncasedBeam, {EncasedPipe}), {SteelPipe, Concrete, EncasedPipe}},
		{Picking(Product::AiLimiter, {}), {CopperSheet, Quickwire, AiLimiter}},
		{Picking(Product::AutomatedWiring, {}), {SteelPipe, Wire, Cable, Stator, AutomatedWiring}},
	};
	for (const auto& [request, inside] : cases)
	{
		CHECK(CanChooseParts(request) && CanChooseParts(MakingParts(request)));
		CHECK(lanes(MakingParts(request)) == inside);
		CHECK(Used(request) == std::vector({inside.back()}));
	}
	for (const Request& request : {Picking(Product::ReinforcedPlate, {}), Picking(Product::Rotor, {}), Picking(Product::ModularFrame, {}), Picking(Product::IronPlate, {}), Picking(Product::Motor, {}), Picking(Product::SmartPlating, {}), Picking(Product::VersatileFramework, {}), Picking(Product::CircuitBoard, {}), Picking(Product::HeavyFrame, {}), Picking(Product::CoalPower, {}),
			 Picking(Product::ReinforcedPlate, {AdheredPlate}), Picking(Product::AiLimiter, {PlasticAiLimiter}), Picking(Product::AutomatedWiring, {HighSpeedWiring})})
	{
		CHECK(!CanChooseParts(request) && Used(MakingParts(request)) == Used(request));
	}

	CHECK(lanes(Picking(Product::ModularFrame, {StitchedPlate})) == std::vector({IronPlate, Wire, IronRod, StitchedPlate, ModularFrame}));
	CHECK(lanes(Picking(Product::ModularFrame, {BoltedPlate})) == std::vector({IronPlate, Screw, IronRod, BoltedPlate, ModularFrame}));
	CHECK(lanes(MakingParts(Picking(Product::ModularFrame, {SteeledFrame, StitchedPlate}))) == std::vector({IronPlate, Wire, SteelPipe, StitchedPlate, SteeledFrame}));
	CHECK(lanes(MakingParts(Picking(Product::AutomatedWiring, {QuickwireStator}))) == std::vector({SteelPipe, Quickwire, Cable, QuickwireStator, AutomatedWiring}));

	std::set<RecipeKind> inFrame;
	for (const RecipeStep& step : RecipeStepsOf(Picking(Product::ModularFrame, {}), catalog))
	{
		inFrame.insert(step.Choices.begin(), step.Choices.end());
	}
	CHECK(inFrame.contains(StitchedPlate) && inFrame.contains(BoltedPlate) && !inFrame.contains(AdheredPlate));
}

TEST_CASE("TC#312 부품을 만들면 부품이 따라오는 만큼 생산하고 광석만 받는다")
{
	Catalog catalog = RichCatalog();
	const auto one = [&](const Request& request) { return std::get<Plan>(MakePlan(request, catalog, Plenty())); };
	const auto raws = [](const Plan& plan) {
		std::vector<std::pair<RecipeKind, double>> all;
		for (const RawFlow& raw : plan.Raws)
		{
			all.push_back({raw.Recipe, std::round(raw.PerMinute * 1000.0) / 1000.0});
		}
		return all;
	};

	// 전선 30개가 한계다 → 분당 1.5번 조립하고 철판 15개를 쓴다.
	const Request stitched = Picking(Product::ReinforcedPlate, {RecipeKind::StitchedPlate});
	const Plan plate = one(MakingParts(stitched));
	const std::vector<std::pair<RecipeKind, double>> ores = {{RecipeKind::IronIngot, 22.5}, {RecipeKind::CopperIngot, 15.0}};
	CHECK(Near(one(stitched).MaxPerMinute, 5.625));
	CHECK(Near(plate.MaxPerMinute, 4.5) && raws(plate) == ores);

	// 게임이 옆 레인의 부품을 첫째 재료로 적어도 양은 품목을 따라간다.
	ProductionRecipe& listed = *catalog.Recipes[Index(RecipeKind::StitchedPlate)];
	std::swap(listed.InputPerCycle, listed.SecondInputPerCycle);
	listed.SidePartFirst = true;
	const Plan turned = one(MakingParts(stitched));
	CHECK(Near(turned.MaxPerMinute, plate.MaxPerMinute) && raws(turned) == raws(plate));
	CHECK(Near(one(stitched).OrePerMinute, 37.5) && Near(one(stitched).SecondOrePerMinute, 18.75));

	// 나사 40개가 한계다.
	const Plan bolted = one(MakingParts(Picking(Product::ReinforcedPlate, {RecipeKind::BoltedPlate})));
	CHECK(Near(bolted.MaxPerMinute, 40.0 / 50.0 * 3.0) && bolted.Raws.size() == 1 && Near(bolted.OrePerMinute, 40.0 / 50.0 * 18.0 * 1.5 + 10.0));

	// 철판과 나사로 강화 철판을 만들고, 다른 나사 레인이 볼트 고정 프레임의 한계가 된다.
	const Plan frame = one(MakingParts(Picking(Product::ModularFrame, {RecipeKind::BoltedFrame})));
	CHECK(Near(frame.MaxPerMinute, 40.0 / 56.0 * 2.0));
}

TEST_CASE("TC#308 입구를 왼쪽부터 따라가면 정한 원료를 받는 투입구에 닿는다")
{
	const Catalog catalog = RichCatalog();
	std::size_t inlets = 0;
	std::size_t manufactured = 0;
	for (const Product product : {Product::ReinforcedPlate, Product::Rotor, Product::ModularFrame, Product::Stator, Product::EncasedBeam, Product::AiLimiter, Product::AutomatedWiring})
	{
		for (Request request : EveryChoice(product, catalog))
		{
			const double line = *LineRateOf(request, catalog);
			for (request.Storeys = 1; request.Storeys <= MaxStoreysOf(request); ++request.Storeys)
			{
				request.PerMinute = line * MaxLinesOf(request) * request.Storeys;
				const Plan plan = std::get<Plan>(MakePlan(request, catalog, Plenty()));
				const std::vector<RawInlet> wanted = InletsOf(ProductionOf(request));
				CHECK(std::equal(plan.Raws.begin(), plan.Raws.end(), wanted.begin(), wanted.end(), [](const RawFlow& raw, const RawInlet& inlet) { return raw.Recipe == inlet.Recipe && raw.Input == inlet.Input; }));
				if (plan.Raws.size() < 2)
				{
					continue;
				}
				std::vector<const Connection*> outside;
				for (const Connection& link : plan.Connections)
				{
					if (link.Kind == Part::Belt && !link.From.Placement)
					{
						outside.push_back(&link);
					}
				}
				std::sort(outside.begin(), outside.end(), [](const Connection* a, const Connection* b) { return a->From.Position.Y < b->From.Position.Y; });
				CHECK(outside.size() == plan.Raws.size() * static_cast<std::size_t>(plan.Lines));
				for (std::size_t order = 0; order < outside.size(); ++order)
				{
					const RawFlow& raw = plan.Raws[order / static_cast<std::size_t>(plan.Storeys) % plan.Raws.size()];
					const Connection* link = outside[order];
					while (!IsMachine(plan.Placements[*link->To.Placement].Kind))
					{
						const std::size_t through = *link->To.Placement;
						const auto next = std::find_if(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& c) { return c.Kind == Part::Belt && c.From.Placement == through; });
						CHECK(next != plan.Connections.end());
						link = &*next;
					}
					const Placement& machine = plan.Placements[*link->To.Placement];
					const double aside = link->To.Position.Y - machine.Position.Y;
					CHECK(machine.Recipe == raw.Recipe);
					// 제조기는 투입구가 넷이고 재료를 오른쪽 투입구부터 채운다.
					const int ports = machine.Kind == Part::Manufacturer ? 4 : FactsOf(raw.Recipe).OutsideInputs;
					const int port = ports - FactsOf(raw.Recipe).OutsideInputs + static_cast<int>(raw.Input);
					CHECK(Near(aside, 4.0 * port - 2.0 * (ports - 1)));
					++inlets;
					manufactured += machine.Kind == Part::Manufacturer ? 1 : 0;
				}
			}
		}
	}
	CHECK(inlets > 500 && manufactured > 0);
}

TEST_CASE("TC#316 재료 배율이 커져도 한 줄이 나눠 쓰는 입구가 벨트 한도를 넘지 않는다")
{
	const auto dear = [](Catalog catalog, double times) {
		for (std::optional<ProductionRecipe>& recipe : catalog.Recipes)
		{
			if (recipe)
			{
				recipe->InputPerCycle *= times;
				recipe->SecondInputPerCycle *= times;
				std::for_each(recipe->MoreInputsPerCycle.begin(), recipe->MoreInputsPerCycle.end(), [&](double& input) { input *= times; });
			}
		}
		return catalog;
	};
	for (const auto& [times, isFast] : std::initializer_list<std::pair<double, bool>>{{1.0, false}, {2.0, false}, {2.0, true}, {5.0, true}})
	{
		Catalog catalog = dear(RichCatalog(), times);
		std::for_each(catalog.FasterBelts.begin(), catalog.FasterBelts.end(), [&](FasterBelt& belt) { belt.Unlocked = isFast; });
		for (std::size_t item = 0; item < ProductCount; ++item)
		{
			if (MakesPower(static_cast<Product>(item)))
			{
				continue;
			}
			for (Request request : EveryChoice(static_cast<Product>(item), catalog))
			{
				request.PerMinute = *LineRateOf(request, catalog);
				const Plan plan = std::get<Plan>(MakePlan(request, catalog, Plenty()));
				CHECK(plan.Lines == 1);
				const double belt = plan.BeltGrade == 0 ? catalog.BeltPerMinute : catalog.FasterBelts[plan.BeltGrade - 1].PerMinute;
				CHECK(std::all_of(plan.Raws.begin(), plan.Raws.end(), [&](const RawFlow& raw) { return raw.PerMinute <= (IsFluid(raw) ? catalog.PipePerMinute : belt) + 1e-6; }));
			}
		}
	}

	// 광석이 강화 철판 하나에 120개, 모듈식 프레임 하나에 408개 든다.
	Catalog catalog = dear(FullCatalog(), 2.0);
	CHECK(Near(*LineRateOf({Product::ReinforcedPlate}, catalog), 0.5));
	CHECK(Near(*LineRateOf({Product::ModularFrame}, catalog), 60.0 / 408.0));
	catalog.FasterBelts = {{true, 120.0, catalog.Cost[Index(Part::Belt)], catalog.Cost[Index(Part::Lift)]}};
	Request plates{Product::ReinforcedPlate};
	plates.PerMinute = 0.5;
	const Plan faster = std::get<Plan>(MakePlan(plates, catalog, Plenty()));
	CHECK(faster.BeltGrade == 1 && Near(faster.MaxPerMinute, 5.0 / 6.0) && Near(faster.OrePerMinute, 100.0));
}

TEST_CASE("TC#270 해제한 대체 레시피만 고를 수 있고 나머지는 수로 알린다")
{
	const auto ingots = [](const Request& request, const Catalog& catalog) { return RecipeStepsOf(request, catalog).front(); };
	Catalog catalog = RichCatalog();
	const RecipeStep open = ingots({Product::IronPlate}, catalog);
	CHECK(open.Chosen == RecipeKind::IronIngot && open.Locked == 0);
	CHECK(open.Choices == std::vector({RecipeKind::IronIngot, RecipeKind::IronAlloyIngot, RecipeKind::BasicIronIngot, RecipeKind::PureIronIngot, RecipeKind::LeachedIronIngot}));

	catalog.Recipes[Index(RecipeKind::IronAlloyIngot)].reset();
	const RecipeStep half = ingots({Product::IronPlate}, catalog);
	CHECK(half.Choices == std::vector({RecipeKind::IronIngot, RecipeKind::BasicIronIngot, RecipeKind::PureIronIngot, RecipeKind::LeachedIronIngot}) && half.Locked == 1);

	const RecipeStep none = ingots({Product::IronPlate}, FullCatalog());
	CHECK(none.Choices == std::vector({RecipeKind::IronIngot}) && none.Locked == 4);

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

TEST_CASE("TC#350 유체가 들거나 층수 한도가 다른 대체 레시피를 한 줄로 계획한다")
{
	Catalog catalog = RichCatalog();
	catalog.BeltPerMinute = 1200.0;
	catalog.FasterBelts.clear();
	struct Expected
	{
		Product Item;
		RecipeKind Recipe;
		const char* Machines;
		double Rate;
		std::vector<double> Raws;
		int Lines;
		int Storeys;
		double FluidOut = 0.0;
	};
	const Expected cases[] = {
		{Product::Concrete, RecipeKind::WetConcrete, "R", 80.0, {120.0, 100.0}, 4, 1},
		{Product::CopperSheet, RecipeKind::SteamedCopperSheet, "R", 22.5, {22.5, 22.5}, 4, 1},
		{Product::QuartzCrystal, RecipeKind::PureQuartzCrystal, "R", 52.5, {67.5, 37.5}, 4, 1},
		{Product::QuartzCrystal, RecipeKind::PurifiedQuartz, "R", 75.0, {120.0, 10.0}, 4, 1, 60.0},
		{Product::Cable, RecipeKind::CoatedCable, "R", 67.5, {37.5, 15.0}, 4, 1},
		{Product::Silica, RecipeKind::DistilledSilica, "B", 270.0, {50.0, 120.0, 100.0}, 2, 1, 80.0},
		{Product::PlutoniumCell, RecipeKind::InstantPlutoniumCell, "P", 10.0, {75.0, 10.0}, 1, 1},
		{Product::Battery, RecipeKind::ClassicBattery, "M", 30.0, {45.0, 52.5, 60.0, 90.0}, 2, 3},
		{Product::UraniumCell, RecipeKind::InfusedUraniumCell, "M", 20.0, {25.0, 15.0, 25.0, 75.0}, 2, 3},
		{Product::IronPlate, RecipeKind::PureIronIngot, "RC", 20.0, {30.0 * 7.0 / 13.0, 30.0 * 4.0 / 13.0}, 4, 1},
		{Product::Screw, RecipeKind::PureIronIngot, "RCC", 40.0, {10.0 * 7.0 / 13.0, 10.0 * 4.0 / 13.0}, 4, 1},
		{Product::Wire, RecipeKind::PureCopperIngot, "RC", 30.0, {6.0, 4.0}, 4, 1},
		{Product::Cable, RecipeKind::LeachedCopperIngot, "RCC", 15.0, {15.0 * 9.0 / 22.0, 15.0 * 5.0 / 22.0}, 4, 1},
		{Product::Quickwire, RecipeKind::PureCateriumIngot, "RC", 60.0, {24.0, 24.0}, 4, 1},
		{Product::IronRod, RecipeKind::LeachedIronIngot, "RC", 15.0, {7.5, 1.5}, 4, 1},
		{Product::Wire, RecipeKind::LeachedCopperIngot, "RC", 30.0, {15.0 * 9.0 / 22.0, 15.0 * 5.0 / 22.0}, 4, 1},
		{Product::Quickwire, RecipeKind::LeachedCateriumIngot, "RC", 60.0, {18.0, 10.0}, 4, 1},
	};
	for (const Expected& expected : cases)
	{
		Request request = Picking(expected.Item, {expected.Recipe});
		CHECK(MachinesOf(Used(request)) == expected.Machines);
		const Plan one = std::get<Plan>(MakePlan(request, catalog, Plenty()));
		const std::vector<double> raws = RawsPerMinute(one);
		CHECK(Near(one.MaxPerMinute, expected.Rate) && Near(one.ByproductPerMinute, expected.FluidOut));
		CHECK(std::equal(raws.begin(), raws.end(), expected.Raws.begin(), expected.Raws.end(), [](double a, double b) { return Near(a, b); }));
		CHECK(MaxLinesOf(request) == expected.Lines && MaxStoreysOf(request) == expected.Storeys);

		request.Storeys = MaxStoreys;
		request.PerMinute = 1e6;
		const double most = expected.Rate * expected.Lines * expected.Storeys;
		CHECK(Near(LimitedRate(request, catalog), most));
		CHECK(Near(std::get<TooLarge>(MakePlan(request, catalog, Plenty())).MaxPerMinute, most));
		request.PerMinute = most;
		CHECK(std::get<Plan>(MakePlan(request, catalog, Plenty())).Storeys == expected.Storeys);
	}
}

TEST_CASE("TC#351 조립기로 모으는 공장에서는 유체가 드는 레시피를 쓰지 않는다")
{
	const Catalog catalog = RichCatalog();
	const auto isPiped = [](RecipeKind recipe) { return FactsOf(recipe).Fluids > 0; };
	std::vector<RecipeKind> piped;
	for (std::size_t index = 0; index < RecipeCount; ++index)
	{
		if (const RecipeKind recipe = static_cast<RecipeKind>(index); IsAlternate(recipe) && isPiped(recipe))
		{
			piped.push_back(recipe);
		}
	}
	std::size_t assembled = 0;
	for (std::size_t index = 0; index < ProductCount; ++index)
	{
		for (const Request& request : EveryChoice(static_cast<Product>(index), catalog))
		{
			if (ProductionOf(request).Assemblies.empty())
			{
				continue;
			}
			++assembled;
			const std::vector<RecipeKind> used = Used(request);
			CHECK(std::none_of(used.begin(), used.end(), isPiped));
			for (const RecipeStep& step : RecipeStepsOf(request, catalog))
			{
				CHECK(std::none_of(step.Choices.begin(), step.Choices.end(), isPiped));
			}
			for (const RecipeKind recipe : piped)
			{
				if (std::any_of(request.Recipes.begin(), request.Recipes.end(), [&](RecipeKind pick) { return FactsOf(pick).Base == FactsOf(recipe).Base; }))
				{
					continue;
				}
				CHECK(Used(WithRecipe(request, recipe)) == used);
			}
		}
	}
	CHECK(assembled > 50);
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
