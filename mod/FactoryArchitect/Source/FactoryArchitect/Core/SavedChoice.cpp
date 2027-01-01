#include "SavedChoice.h"

#include "Entrance.h"
#include "Facade.h"
#include "Interior.h"
#include "RecipeChoice.h"
#include "TextValue.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <optional>

namespace FactoryArchitect
{
namespace
{
template <typename Number>
void AddLine(std::string& text, std::string_view name, Number value)
{
	char digits[32];
	const auto [end, error] = std::to_chars(std::begin(digits), std::end(digits), value);
	text.append(name).append("=").append(digits, end).append("\n");
}

// 품목마다 하나까지만 읽는다.
std::vector<RecipeKind> RecipesFrom(std::string_view text, bool alternate)
{
	std::vector<RecipeKind> recipes;
	while (!text.empty())
	{
		const std::size_t comma = text.find(',');
		const std::optional<std::size_t> index = IndexIn(text.substr(0, comma), RecipeCount);
		text.remove_prefix(comma == std::string_view::npos ? text.size() : comma + 1);
		const std::optional<RecipeKind> recipe = index ? std::optional(static_cast<RecipeKind>(*index)) : std::nullopt;
		if (recipe && IsAlternate(*recipe) == alternate && (alternate || (!Generates(FactsOf(*recipe).Machine) && !Stores(FactsOf(*recipe).Machine))) && std::none_of(recipes.begin(), recipes.end(), [&](RecipeKind each) { return FactsOf(each).Base == FactsOf(*recipe).Base; }))
		{
			recipes.push_back(*recipe);
		}
	}
	return recipes;
}

std::optional<Product> ProductIn(std::string_view text)
{
	for (const Product storage : {Product::SmallStorage, Product::LargeStorage})
	{
		if (IndexIn(text, static_cast<std::size_t>(storage) + 1) == static_cast<std::size_t>(storage))
		{
			return storage;
		}
	}
	const std::optional<std::size_t> index = IndexIn(text, ProductCount);
	return index ? std::optional(static_cast<Product>(*index)) : std::nullopt;
}

void AddRecipes(std::string& text, std::string_view name, const std::vector<RecipeKind>& recipes)
{
	text.append(name).append("=");
	for (const RecipeKind recipe : recipes)
	{
		text.append(text.back() == '=' ? "" : ",").append(std::to_string(static_cast<std::size_t>(recipe)));
	}
	text.append("\n");
}
}

std::string WriteChoice(const Request& request)
{
	std::string text;
	AddLine(text, "product", static_cast<std::size_t>(request.Item));
	AddLine(text, "rate", request.PerMinute);
	AddLine(text, "building", request.WithBuilding ? 1 : 0);
	AddLine(text, "deck", request.Deck ? 1 : 0);
	AddLine(text, "ownground", request.OwnGround ? 1 : 0);
	AddLine(text, "style", request.Style);
	AddLine(text, "shape", request.Shape);
	AddLine(text, "storeys", request.Storeys);
	AddLine(text, "facade", request.Facade);
	AddLine(text, "interior", request.Interior);
	AddLine(text, "entrance", request.Entrance);
	AddLine(text, "parts", request.MakesParts ? 1 : 0);
	AddLine(text, "inside", request.InsideSteps);
	AddRecipes(text, "recipes", request.Recipes);
	AddRecipes(text, "boosted", request.Boosted);
	return text;
}

Request ReadChoice(std::string_view text, const Request& fallback)
{
	std::optional<Product> product;
	std::optional<double> rate;
	Request request = fallback;
	while (!text.empty())
	{
		const std::size_t end = text.find('\n');
		std::string_view line = text.substr(0, end);
		text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
		if (line.ends_with('\r'))
		{
			line.remove_suffix(1);
		}
		const std::size_t equals = line.find('=');
		if (equals == std::string_view::npos)
		{
			continue;
		}
		const std::string_view name = line.substr(0, equals);
		const std::string_view value = line.substr(equals + 1);
		if (name == "product")
		{
			product = ProductIn(value);
		}
		else if (name == "rate")
		{
			rate = NumberIn<double>(value);
		}
		else if (name == "building")
		{
			const std::optional<std::size_t> building = IndexIn(value, 2);
			request.WithBuilding = building ? *building == 1 : fallback.WithBuilding;
		}
		else if (name == "deck")
		{
			request.Deck = IndexIn(value, 2) == std::size_t{1};
		}
		else if (name == "ownground")
		{
			request.OwnGround = IndexIn(value, 2) == std::size_t{1};
		}
		else if (name == "parts")
		{
			request.MakesParts = IndexIn(value, 2) == std::size_t{1};
		}
		else if (name == "inside")
		{
			request.InsideSteps = std::max(0, NumberIn<std::int32_t>(value).value_or(0));
		}
		else if (name == "style")
		{
			request.Style = IndexIn(value, Styles().size()).value_or(fallback.Style);
		}
		else if (name == "shape")
		{
			request.Shape = IndexIn(value, Shapes().size()).value_or(fallback.Shape);
		}
		else if (name == "facade")
		{
			request.Facade = IndexIn(value, Facades().size()).value_or(fallback.Facade);
		}
		else if (name == "interior")
		{
			request.Interior = IndexIn(value, Interiors().size()).value_or(fallback.Interior);
		}
		else if (name == "entrance")
		{
			request.Entrance = IndexIn(value, Entrances().size()).value_or(fallback.Entrance);
		}
		else if (name == "recipes")
		{
			request.Recipes = RecipesFrom(value, true);
		}
		else if (name == "boosted")
		{
			request.Boosted = RecipesFrom(value, false);
		}
		else if (name == "storeys")
		{
			const std::optional<std::int32_t> storeys = NumberIn<std::int32_t>(value);
			request.Storeys = storeys && *storeys >= 1 && *storeys <= MaxStoreys ? *storeys : fallback.Storeys;
		}
	}
	if (product)
	{
		request.Item = *product;
		request.PerMinute = rate && std::isfinite(*rate) && *rate > 0.0 ? *rate : fallback.PerMinute;
	}
	return request;
}
}
