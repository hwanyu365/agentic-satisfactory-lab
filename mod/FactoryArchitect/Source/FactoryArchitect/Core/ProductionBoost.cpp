#include "ProductionBoost.h"

#include "FlowTree.h"
#include "RecipeChoice.h"

#include <algorithm>
#include <limits>

namespace FactoryArchitect
{
bool IsBoosted(const Request& request, RecipeKind recipe) { return std::find(request.Boosted.begin(), request.Boosted.end(), FactsOf(recipe).Base) != request.Boosted.end(); }

Request WithBoost(Request request, RecipeKind recipe, bool on)
{
	std::erase(request.Boosted, FactsOf(recipe).Base);
	if (on)
	{
		request.Boosted.push_back(FactsOf(recipe).Base);
	}
	return request;
}

std::vector<RecipeKind> BoostStepsOf(const Request& request, const Catalog& catalog)
{
	std::vector<RecipeKind> steps;
	if (BuildsInside(request))
	{
		return steps;
	}
	Production production = ProductionOf(request);
	production.Fuel.clear();
	const std::vector<RecipeKind> recipes = RecipesIn(production);
	for (auto recipe = recipes.rbegin(); recipe != recipes.rend(); ++recipe)
	{
		if (catalog.Boosts[static_cast<std::size_t>(FactsOf(*recipe).Machine)].Shards > 0 && std::find(steps.begin(), steps.end(), *recipe) == steps.end())
		{
			steps.push_back(*recipe);
		}
	}
	return steps;
}

std::vector<ItemAmount> EnoughShards(const Catalog& catalog) { return {{catalog.BoostItem, std::numeric_limits<std::int32_t>::max()}}; }
}
