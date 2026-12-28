#include "SavedChoice.h"

#include "RecipeChoice.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <optional>

namespace FactoryArchitect
{
namespace
{
template <typename Number>
std::optional<Number> NumberIn(std::string_view text)
{
	Number value{};
	const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
	return error == std::errc() && end == text.data() + text.size() ? std::optional<Number>(value) : std::nullopt;
}

std::optional<std::size_t> IndexIn(std::string_view text, std::size_t count)
{
	const std::optional<std::size_t> index = NumberIn<std::size_t>(text);
	return index && *index < count ? index : std::nullopt;
}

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
		if (recipe && IsAlternate(*recipe) == alternate && (alternate || !Generates(FactsOf(*recipe).Machine)) && std::none_of(recipes.begin(), recipes.end(), [&](RecipeKind each) { return FactsOf(each).Base == FactsOf(*recipe).Base; }))
		{
			recipes.push_back(*recipe);
		}
	}
	return recipes;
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
	AddLine(text, "style", request.Style);
	AddLine(text, "shape", request.Shape);
	AddLine(text, "storeys", request.Storeys);
	AddLine(text, "parts", request.MakesParts ? 1 : 0);
	AddRecipes(text, "recipes", request.Recipes);
	AddRecipes(text, "boosted", request.Boosted);
	return text;
}

Request ReadChoice(std::string_view text, const Request& fallback)
{
	std::optional<std::size_t> product;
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
			product = IndexIn(value, ProductCount);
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
		else if (name == "parts")
		{
			request.MakesParts = IndexIn(value, 2) == std::size_t{1};
		}
		else if (name == "style")
		{
			request.Style = IndexIn(value, Styles().size()).value_or(fallback.Style);
		}
		else if (name == "shape")
		{
			request.Shape = IndexIn(value, Shapes().size()).value_or(fallback.Shape);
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
		request.Item = static_cast<Product>(*product);
		request.PerMinute = rate && std::isfinite(*rate) && *rate > 0.0 ? *rate : fallback.PerMinute;
	}
	return request;
}
}
