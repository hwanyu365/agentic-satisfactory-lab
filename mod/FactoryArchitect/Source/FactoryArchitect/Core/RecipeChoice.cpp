#include "RecipeChoice.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace FactoryArchitect
{
namespace
{
// RecipeKind 의 순서와 같다.
constexpr RecipeFacts RecipeTable[] = {
	{RecipeKind::IronIngot, Part::Smelter, 1, RecipeKind::IronIngot, std::nullopt},
	{RecipeKind::IronPlate, Part::Constructor, 1, RecipeKind::IronPlate, RecipeKind::IronIngot},
	{RecipeKind::IronRod, Part::Constructor, 1, RecipeKind::IronRod, RecipeKind::IronIngot},
	{RecipeKind::Screw, Part::Constructor, 1, RecipeKind::Screw, RecipeKind::IronRod},
	{RecipeKind::CopperIngot, Part::Smelter, 1, RecipeKind::CopperIngot, std::nullopt},
	{RecipeKind::CopperSheet, Part::Constructor, 1, RecipeKind::CopperSheet, RecipeKind::CopperIngot},
	{RecipeKind::Wire, Part::Constructor, 1, RecipeKind::Wire, RecipeKind::CopperIngot},
	{RecipeKind::Cable, Part::Constructor, 1, RecipeKind::Cable, RecipeKind::Wire},
	{RecipeKind::Concrete, Part::Constructor, 1, RecipeKind::Concrete, std::nullopt},
	{RecipeKind::ReinforcedPlate, Part::Assembler, 1, RecipeKind::ReinforcedPlate, std::nullopt},
	{RecipeKind::Rotor, Part::Assembler, 1, RecipeKind::Rotor, std::nullopt},
	{RecipeKind::CateriumIngot, Part::Smelter, 1, RecipeKind::CateriumIngot, std::nullopt},
	{RecipeKind::Quickwire, Part::Constructor, 1, RecipeKind::Quickwire, RecipeKind::CateriumIngot},
	{RecipeKind::QuartzCrystal, Part::Constructor, 1, RecipeKind::QuartzCrystal, std::nullopt},
	{RecipeKind::Silica, Part::Constructor, 1, RecipeKind::Silica, std::nullopt},
	{RecipeKind::ModularFrame, Part::Assembler, 1, RecipeKind::ModularFrame, std::nullopt},
	{RecipeKind::SteelIngot, Part::Foundry, 2, RecipeKind::SteelIngot, std::nullopt},
	{RecipeKind::SteelBeam, Part::Constructor, 1, RecipeKind::SteelBeam, RecipeKind::SteelIngot},
	{RecipeKind::SteelPipe, Part::Constructor, 1, RecipeKind::SteelPipe, RecipeKind::SteelIngot},
	{RecipeKind::Stator, Part::Assembler, 2, RecipeKind::Stator, std::nullopt},
	{RecipeKind::Motor, Part::Assembler, 2, RecipeKind::Motor, std::nullopt},
	{RecipeKind::SmartPlating, Part::Assembler, 2, RecipeKind::SmartPlating, std::nullopt},
	{RecipeKind::VersatileFramework, Part::Assembler, 2, RecipeKind::VersatileFramework, std::nullopt},
	{RecipeKind::AutomatedWiring, Part::Assembler, 2, RecipeKind::AutomatedWiring, std::nullopt},
	{RecipeKind::EncasedBeam, Part::Assembler, 2, RecipeKind::EncasedBeam, std::nullopt},
	{RecipeKind::CircuitBoard, Part::Assembler, 2, RecipeKind::CircuitBoard, std::nullopt},
	{RecipeKind::AiLimiter, Part::Assembler, 2, RecipeKind::AiLimiter, std::nullopt},
	{RecipeKind::CoalPower, Part::CoalGenerator, 1, RecipeKind::CoalPower, std::nullopt},
	{RecipeKind::IronAlloyIngot, Part::Foundry, 2, RecipeKind::IronIngot, std::nullopt},
	{RecipeKind::BasicIronIngot, Part::Foundry, 2, RecipeKind::IronIngot, std::nullopt},
	{RecipeKind::CoatedIronPlate, Part::Assembler, 2, RecipeKind::IronPlate, std::nullopt},
	{RecipeKind::SteelCastPlate, Part::Foundry, 2, RecipeKind::IronPlate, std::nullopt},
	{RecipeKind::SteelRod, Part::Constructor, 1, RecipeKind::IronRod, RecipeKind::SteelIngot},
	{RecipeKind::AluminumRod, Part::Constructor, 1, RecipeKind::IronRod, std::nullopt},
	{RecipeKind::CastScrew, Part::Constructor, 1, RecipeKind::Screw, RecipeKind::IronIngot},
	{RecipeKind::SteelScrew, Part::Constructor, 1, RecipeKind::Screw, RecipeKind::SteelBeam},
	{RecipeKind::CopperAlloyIngot, Part::Foundry, 2, RecipeKind::CopperIngot, std::nullopt},
	{RecipeKind::TemperedCopperIngot, Part::Foundry, 2, RecipeKind::CopperIngot, std::nullopt},
	{RecipeKind::IronWire, Part::Constructor, 1, RecipeKind::Wire, RecipeKind::IronIngot},
	{RecipeKind::CateriumWire, Part::Constructor, 1, RecipeKind::Wire, RecipeKind::CateriumIngot},
	{RecipeKind::FusedWire, Part::Assembler, 2, RecipeKind::Wire, std::nullopt},
	{RecipeKind::InsulatedCable, Part::Assembler, 2, RecipeKind::Cable, std::nullopt},
	{RecipeKind::QuickwireCable, Part::Assembler, 2, RecipeKind::Cable, std::nullopt},
	{RecipeKind::FineConcrete, Part::Assembler, 2, RecipeKind::Concrete, std::nullopt},
	{RecipeKind::RubberConcrete, Part::Assembler, 2, RecipeKind::Concrete, std::nullopt},
	{RecipeKind::AdheredPlate, Part::Assembler, 2, RecipeKind::ReinforcedPlate, std::nullopt},
	{RecipeKind::BoltedPlate, Part::Assembler, 2, RecipeKind::ReinforcedPlate, std::nullopt},
	{RecipeKind::StitchedPlate, Part::Assembler, 2, RecipeKind::ReinforcedPlate, std::nullopt},
	{RecipeKind::CopperRotor, Part::Assembler, 2, RecipeKind::Rotor, std::nullopt},
	{RecipeKind::SteelRotor, Part::Assembler, 2, RecipeKind::Rotor, std::nullopt},
	{RecipeKind::BoltedFrame, Part::Assembler, 2, RecipeKind::ModularFrame, std::nullopt},
	{RecipeKind::SteeledFrame, Part::Assembler, 2, RecipeKind::ModularFrame, std::nullopt},
	{RecipeKind::TemperedCateriumIngot, Part::Foundry, 2, RecipeKind::CateriumIngot, std::nullopt},
	{RecipeKind::FusedQuickwire, Part::Assembler, 2, RecipeKind::Quickwire, std::nullopt},
	{RecipeKind::FusedQuartzCrystal, Part::Foundry, 2, RecipeKind::QuartzCrystal, std::nullopt},
	{RecipeKind::CheapSilica, Part::Assembler, 2, RecipeKind::Silica, std::nullopt},
	{RecipeKind::CokeSteelIngot, Part::Foundry, 2, RecipeKind::SteelIngot, std::nullopt},
	{RecipeKind::SolidSteelIngot, Part::Foundry, 2, RecipeKind::SteelIngot, std::nullopt},
	{RecipeKind::CompactedSteelIngot, Part::Foundry, 2, RecipeKind::SteelIngot, std::nullopt},
	{RecipeKind::MoldedBeam, Part::Foundry, 2, RecipeKind::SteelBeam, std::nullopt},
	{RecipeKind::AluminumBeam, Part::Constructor, 1, RecipeKind::SteelBeam, std::nullopt},
	{RecipeKind::IronPipe, Part::Constructor, 1, RecipeKind::SteelPipe, RecipeKind::IronIngot},
	{RecipeKind::MoldedPipe, Part::Foundry, 2, RecipeKind::SteelPipe, std::nullopt},
	{RecipeKind::QuickwireStator, Part::Assembler, 2, RecipeKind::Stator, std::nullopt},
	{RecipeKind::ElectricMotor, Part::Assembler, 2, RecipeKind::Motor, std::nullopt},
	{RecipeKind::EncasedPipe, Part::Assembler, 2, RecipeKind::EncasedBeam, std::nullopt},
	{RecipeKind::ElectrodeCircuitBoard, Part::Assembler, 2, RecipeKind::CircuitBoard, std::nullopt},
	{RecipeKind::SiliconCircuitBoard, Part::Assembler, 2, RecipeKind::CircuitBoard, std::nullopt},
	{RecipeKind::CateriumCircuitBoard, Part::Assembler, 2, RecipeKind::CircuitBoard, std::nullopt},
	{RecipeKind::PlasticAiLimiter, Part::Assembler, 2, RecipeKind::AiLimiter, std::nullopt},
	{RecipeKind::HeavyFrame, Part::Manufacturer, 4, RecipeKind::HeavyFrame, std::nullopt},
	{RecipeKind::Computer, Part::Manufacturer, 3, RecipeKind::Computer, std::nullopt},
	{RecipeKind::ModularEngine, Part::Manufacturer, 3, RecipeKind::ModularEngine, std::nullopt},
	{RecipeKind::AdaptiveControlUnit, Part::Manufacturer, 4, RecipeKind::AdaptiveControlUnit, std::nullopt},
	{RecipeKind::CateriumComputer, Part::Manufacturer, 3, RecipeKind::Computer, std::nullopt},
	{RecipeKind::EncasedHeavyFrame, Part::Manufacturer, 4, RecipeKind::HeavyFrame, std::nullopt},
	{RecipeKind::FlexibleHeavyFrame, Part::Manufacturer, 4, RecipeKind::HeavyFrame, std::nullopt},
	{RecipeKind::RigorMotor, Part::Manufacturer, 3, RecipeKind::Motor, std::nullopt},
	{RecipeKind::PlasticSmartPlating, Part::Manufacturer, 3, RecipeKind::SmartPlating, std::nullopt},
	{RecipeKind::HighSpeedWiring, Part::Manufacturer, 3, RecipeKind::AutomatedWiring, std::nullopt},
	{RecipeKind::FlexibleFramework, Part::Manufacturer, 3, RecipeKind::VersatileFramework, std::nullopt},
};
static_assert(std::size(RecipeTable) == RecipeCount);

constexpr std::size_t MaxStages = 3;

struct Goal
{
	std::vector<RecipeKind> Lanes;
	std::vector<RecipeKind> Assemblies;
};

// 품목마다 레인의 마지막 단계와 조립. 모두 기본 레시피다.
Goal GoalOf(Product product)
{
	switch (product)
	{
	case Product::IronPlate: return {{RecipeKind::IronPlate}, {}};
	case Product::IronRod: return {{RecipeKind::IronRod}, {}};
	case Product::Screw: return {{RecipeKind::Screw}, {}};
	case Product::CopperSheet: return {{RecipeKind::CopperSheet}, {}};
	case Product::Wire: return {{RecipeKind::Wire}, {}};
	case Product::Cable: return {{RecipeKind::Cable}, {}};
	case Product::ReinforcedPlate: return {{RecipeKind::IronPlate, RecipeKind::Screw}, {RecipeKind::ReinforcedPlate}};
	case Product::Rotor: return {{RecipeKind::IronRod, RecipeKind::Screw}, {RecipeKind::Rotor}};
	case Product::Quickwire: return {{RecipeKind::Quickwire}, {}};
	case Product::QuartzCrystal: return {{RecipeKind::QuartzCrystal}, {}};
	case Product::Silica: return {{RecipeKind::Silica}, {}};
	case Product::ModularFrame: return {{RecipeKind::IronPlate, RecipeKind::Screw, RecipeKind::IronRod}, {RecipeKind::ReinforcedPlate, RecipeKind::ModularFrame}};
	case Product::SteelBeam: return {{RecipeKind::SteelBeam}, {}};
	case Product::SteelPipe: return {{RecipeKind::SteelPipe}, {}};
	case Product::Stator: return {{RecipeKind::Stator}, {}};
	case Product::Motor: return {{RecipeKind::Motor}, {}};
	case Product::SmartPlating: return {{RecipeKind::SmartPlating}, {}};
	case Product::VersatileFramework: return {{RecipeKind::VersatileFramework}, {}};
	case Product::AutomatedWiring: return {{RecipeKind::AutomatedWiring}, {}};
	case Product::EncasedBeam: return {{RecipeKind::EncasedBeam}, {}};
	case Product::CircuitBoard: return {{RecipeKind::CircuitBoard}, {}};
	case Product::AiLimiter: return {{RecipeKind::AiLimiter}, {}};
	case Product::HeavyFrame: return {{RecipeKind::HeavyFrame}, {}};
	case Product::Computer: return {{RecipeKind::Computer}, {}};
	case Product::ModularEngine: return {{RecipeKind::ModularEngine}, {}};
	case Product::AdaptiveControlUnit: return {{RecipeKind::AdaptiveControlUnit}, {}};
	case Product::CoalPower: return {{RecipeKind::CoalPower}, {}};
	default: return {{RecipeKind::Concrete}, {}};
	}
}

RecipeKind Picked(RecipeKind base, const std::vector<RecipeKind>& picks)
{
	const auto found = std::find_if(picks.begin(), picks.end(), [&](RecipeKind pick) { return FactsOf(pick).Base == base; });
	return found != picks.end() ? *found : base;
}

std::vector<RecipeKind> ChainOf(RecipeKind last, const std::vector<RecipeKind>& picks)
{
	std::vector<RecipeKind> chain = {last};
	while (const std::optional<RecipeKind> before = FactsOf(chain.front()).Before)
	{
		chain.insert(chain.begin(), Picked(*before, picks));
	}
	return chain;
}

Production Assemble(Product product, const std::vector<RecipeKind>& picks)
{
	const Goal goal = GoalOf(product);
	const RecipeKind base = goal.Assemblies.empty() ? goal.Lanes.front() : goal.Assemblies.back();
	const RecipeKind last = Picked(base, picks);
	if (goal.Assemblies.empty() || last != base)
	{
		return {{ChainOf(last, picks)}, {}};
	}
	Production production{{}, goal.Assemblies};
	for (const RecipeKind lane : goal.Lanes)
	{
		production.Lanes.push_back(ChainOf(Picked(lane, picks), picks));
	}
	return production;
}

bool CanLayOut(const Production& production)
{
	const RecipeKind first = production.Lanes.front().front();
	const bool isShort = std::all_of(production.Lanes.begin(), production.Lanes.end(), [](const std::vector<RecipeKind>& lane) { return lane.size() <= MaxStages; });
	// 원료 입구 하나를 모든 레인이 나눠 쓴다.
	const bool sharesOre = std::all_of(production.Lanes.begin(), production.Lanes.end(), [&](const std::vector<RecipeKind>& lane) { return lane.front() == first; });
	return isShort && sharesOre && (production.Lanes.size() == 1 || FactsOf(first).OutsideInputs == 1);
}

bool Contains(const std::vector<RecipeKind>& recipes, RecipeKind recipe) { return std::find(recipes.begin(), recipes.end(), recipe) != recipes.end(); }
}

const RecipeFacts& FactsOf(RecipeKind recipe) { return RecipeTable[static_cast<std::size_t>(recipe)]; }

bool IsAlternate(RecipeKind recipe) { return FactsOf(recipe).Base != recipe; }

Production ProductionOf(const Request& request)
{
	std::vector<RecipeKind> kept;
	for (const RecipeKind pick : request.Recipes)
	{
		kept.push_back(pick);
		if (!CanLayOut(Assemble(request.Item, kept)))
		{
			kept.pop_back();
		}
	}
	return Assemble(request.Item, kept);
}

std::vector<RecipeKind> RecipesIn(const Production& production)
{
	std::vector<RecipeKind> recipes;
	for (const std::vector<RecipeKind>& lane : production.Lanes)
	{
		recipes.insert(recipes.end(), lane.begin(), lane.end());
	}
	recipes.insert(recipes.end(), production.Assemblies.begin(), production.Assemblies.end());
	return recipes;
}

std::array<RecipeKind, 2> IngredientsOf(const Production& production, std::size_t assembly)
{
	return {assembly == 0 ? production.Lanes.front().back() : production.Assemblies[assembly - 1], production.Lanes[assembly + 1].back()};
}

RecipeKind RecipeOf(const Request& request) { return RecipesIn(ProductionOf(request)).back(); }

Request WithRecipe(Request request, RecipeKind recipe)
{
	std::erase_if(request.Recipes, [&](RecipeKind pick) { return FactsOf(pick).Base == FactsOf(recipe).Base; });
	if (IsAlternate(recipe))
	{
		// 함께 배치할 수 없는 선택이 있으면 앞의 것을 쓴다.
		request.Recipes.insert(request.Recipes.begin(), recipe);
	}
	return request;
}

void DropLockedRecipes(Request& request, const Catalog& catalog)
{
	std::erase_if(request.Recipes, [&](RecipeKind pick) { return !catalog.Recipes[static_cast<std::size_t>(pick)]; });
}

std::vector<RecipeStep> RecipeStepsOf(const Request& request, const Catalog& catalog)
{
	std::vector<RecipeStep> steps;
	for (const RecipeKind chosen : RecipesIn(ProductionOf(request)))
	{
		if (std::any_of(steps.begin(), steps.end(), [&](const RecipeStep& step) { return step.Chosen == chosen; }))
		{
			continue;
		}
		RecipeStep step{chosen, {FactsOf(chosen).Base}};
		for (const RecipeFacts& facts : RecipeTable)
		{
			if (facts.Base != FactsOf(chosen).Base || !IsAlternate(facts.Kind) || !Contains(RecipesIn(ProductionOf(WithRecipe(request, facts.Kind))), facts.Kind))
			{
				continue;
			}
			if (catalog.Recipes[static_cast<std::size_t>(facts.Kind)])
			{
				step.Choices.push_back(facts.Kind);
			}
			else
			{
				++step.Locked;
			}
		}
		steps.push_back(std::move(step));
	}
	return steps;
}
}
