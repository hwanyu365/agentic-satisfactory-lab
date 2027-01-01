#include "FlowTree.h"

#include "RecipeChoice.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace FactoryArchitect
{
namespace
{
constexpr double FlowSlack = 1e-9;
constexpr std::int32_t MostCopies = 64;
constexpr std::size_t MostSteps = 64;

double InputOf(const ProductionRecipe& recipe, std::size_t input) { return input == 0 ? recipe.InputPerCycle : input == 1 ? recipe.SecondInputPerCycle : recipe.MoreInputsPerCycle[input - 2]; }

// 더 깊으면 어떤 생산량으로도 벨트의 길을 내지 못한다.
std::int32_t MostDepthOf(Product item)
{
	switch (item)
	{
	case Product::AdaptiveControlUnit:
	case Product::AssemblyDirector:
	case Product::ThermalRocket:
	case Product::BallisticWarpDrive:
		return 3;
	case Product::RadioControlUnit:
	case Product::TurboMotor:
		return 4;
	default:
		return std::numeric_limits<std::int32_t>::max();
	}
}

bool IsBankable(RecipeKind recipe)
{
	const Part machine = FactsOf(recipe).Machine;
	const bool isKnown = machine == Part::Smelter || machine == Part::Constructor || machine == Part::Foundry || machine == Part::Assembler || machine == Part::Manufacturer;
	return isKnown && FactsOf(recipe).Fluids == 0 && !FactsOf(recipe).MakesFluid && !FactsOf(recipe).GivesByproduct;
}

class FlowBuilder
{
public:
	FlowBuilder(const Request& request, const Catalog& catalog) : mRequest(request), mCatalog(catalog)
	{
		for (std::size_t index = 0; index < ProductCount; ++index)
		{
			const Product item = static_cast<Product>(index);
			if (MakesPower(item) || Stores(item))
			{
				continue;
			}
			const RecipeKind recipe = RecipeFor(item);
			const ItemId out = mCatalog.Items[static_cast<std::size_t>(recipe)].Out;
			if (out != NoItem && out < mCatalog.Sources.size() && mCatalog.Sources[out] == ItemSource::Crafted)
			{
				mMakers.emplace(out, recipe);
			}
		}
		Measure(RecipeFor(request.Item));
	}

	RecipeKind Last() const { return RecipeFor(mRequest.Item); }

	std::int32_t Deepest() const
	{
		std::int32_t deepest = 0;
		for (const auto& [recipe, distance] : mDistances)
		{
			deepest = std::max(deepest, distance);
		}
		return std::min(deepest + 1, MostDepthOf(mRequest.Item));
	}

	std::vector<RecipeKind> Within(std::int32_t depth) const
	{
		depth = std::min(depth, MostDepthOf(mRequest.Item));
		std::vector<RecipeKind> recipes;
		for (const RecipeKind recipe : mReached)
		{
			if (mDistances.at(recipe) < depth)
			{
				recipes.push_back(recipe);
			}
		}
		return recipes;
	}

	std::optional<FlowTree> Build(std::int32_t depth, double perMinute) const
	{
		FlowTree tree;
		if (!Add(tree, Last(), perMinute, std::min(depth, MostDepthOf(mRequest.Item))))
		{
			return std::nullopt;
		}
		return tree;
	}

private:
	RecipeKind RecipeFor(Product item) const
	{
		Request one{item};
		one.Recipes = mRequest.Recipes;
		return RecipeOf(one);
	}

	std::optional<RecipeKind> MakerOf(ItemId item) const
	{
		const auto found = mMakers.find(item);
		return found != mMakers.end() && IsBankable(found->second) ? std::optional(found->second) : std::nullopt;
	}

	// 완제품에서 가장 가까운 길로 잰다.
	void Measure(RecipeKind last)
	{
		std::vector<RecipeKind>& reached = mReached;
		reached = {last};
		mDistances.emplace(last, 0);
		for (std::size_t next = 0; next < reached.size(); ++next)
		{
			for (const ItemId item : mCatalog.Items[static_cast<std::size_t>(reached[next])].In)
			{
				const std::optional<RecipeKind> maker = item != NoItem ? MakerOf(item) : std::nullopt;
				if (maker && mDistances.emplace(*maker, mDistances.at(reached[next]) + 1).second)
				{
					reached.push_back(*maker);
				}
			}
		}
	}

	std::optional<std::size_t> Add(FlowTree& tree, RecipeKind recipe, double perMinute, std::int32_t depth) const
	{
		const std::optional<ProductionRecipe>& facts = mCatalog.Recipes[static_cast<std::size_t>(recipe)];
		if (!IsBankable(recipe) || !facts)
		{
			return std::nullopt;
		}
		if (tree.Steps.size() >= MostSteps)
		{
			return std::nullopt;
		}
		const double cycles = perMinute / facts->OutputPerCycle;
		const std::size_t step = tree.Steps.size();
		tree.Steps.push_back({recipe, perMinute, std::max(1, static_cast<std::int32_t>(std::ceil(cycles * facts->DurationSeconds / 60.0 - FlowSlack))), {}});
		const RecipeItems& items = mCatalog.Items[static_cast<std::size_t>(recipe)];
		for (std::size_t input = 0; input < items.In.size(); ++input)
		{
			if (items.In[input] == NoItem)
			{
				continue;
			}
			FlowInput one{items.In[input], cycles * InputOf(*facts, input), input, std::nullopt};
			const std::optional<RecipeKind> maker = MakerOf(one.Item);
			if (maker && mDistances.at(*maker) < depth)
			{
				one.Step = Add(tree, *maker, one.PerMinute, depth);
				if (!one.Step)
				{
					return std::nullopt;
				}
			}
			tree.Steps[step].Inputs.push_back(one);
		}
		return step;
	}

	const Request& mRequest;
	const Catalog& mCatalog;
	std::map<ItemId, RecipeKind> mMakers;
	std::map<RecipeKind, std::int32_t> mDistances;
	// 완제품에서 가까운 것부터.
	std::vector<RecipeKind> mReached;
};

bool FitsBelts(const FlowTree& tree, double beltPerMinute)
{
	return std::all_of(tree.Steps.begin(), tree.Steps.end(), [&](const FlowStep& step) {
		return step.PerMinute <= beltPerMinute + FlowSlack && std::all_of(step.Inputs.begin(), step.Inputs.end(), [&](const FlowInput& input) { return input.PerMinute <= beltPerMinute + FlowSlack; });
	});
}
}

bool BuildsInside(const Request& request) { return request.InsideSteps > 0 && IsBankable(RecipeOf(request)); }

std::optional<FlowTree> FlowTreeOf(const Request& request, std::int32_t depth, const Catalog& catalog, double beltPerMinute)
{
	const FlowBuilder builder(request, catalog);
	for (std::int32_t copies = 1; request.PerMinute > 0.0 && copies <= MostCopies; ++copies)
	{
		std::optional<FlowTree> tree = builder.Build(depth, request.PerMinute / copies);
		if (!tree)
		{
			return std::nullopt;
		}
		if (!FitsBelts(*tree, beltPerMinute))
		{
			continue;
		}
		tree->Copies = copies;
		for (const FlowStep& step : tree->Steps)
		{
			tree->Machines += step.Machines * copies;
			for (const FlowInput& input : step.Inputs)
			{
				if (input.Step)
				{
					continue;
				}
				const auto found = std::find_if(tree->Outside.begin(), tree->Outside.end(), [&](const ItemFlow& one) { return one.Item == input.Item; });
				if (found != tree->Outside.end())
				{
					found->PerMinute += input.PerMinute * copies;
				}
				else
				{
					tree->Outside.push_back({input.Item, input.PerMinute * copies});
				}
			}
		}
		return tree;
	}
	return std::nullopt;
}

std::vector<RecipeKind> FlowRecipesOf(const Request& request, std::int32_t depth, const Catalog& catalog) { return FlowBuilder(request, catalog).Within(depth); }

std::int32_t MaxFlowDepth(const Request& request, const Catalog& catalog) { return IsBankable(RecipeOf(request)) ? FlowBuilder(request, catalog).Deepest() : 0; }
}
