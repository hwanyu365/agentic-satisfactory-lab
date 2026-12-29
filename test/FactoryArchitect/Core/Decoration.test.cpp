#include "Decoration.h"
#include "Facade.h"
#include "GameRecipes.h"
#include "PlanChecks.h"
#include "RecipeChoice.h"
#include "SitePlacement.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <string>

using namespace FactoryArchitect;
using TestRunner::Near;

namespace
{
constexpr ItemId Common = 1;
constexpr ItemId Base = 100;
constexpr double LightPower = 2.0;

const std::vector<Product> Products = PlanChecks::AllFactoryProducts();
const Decor Decors[] = {Decor::Piers, Decor::Canopy, Decor::Sign, Decor::Lights};

Part PartOf(Decor decor)
{
	switch (decor)
	{
	case Decor::Piers: return Part::Pier;
	case Decor::Canopy: return Part::Canopy;
	case Decor::Sign: return Part::Sign;
	default: return Part::CeilingLight;
	}
}

// 장식마다 자기만의 재료를 쓴다.
ItemId ItemOf(Decor decor) { return Base + static_cast<ItemId>(decor); }

Catalog FullCatalog()
{
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	for (std::vector<ItemAmount>& cost : catalog.Cost)
	{
		cost = {{Common, 1}};
	}
	for (std::size_t style = 0; style < Styles().size(); ++style)
	{
		for (const Decor decor : Decors)
		{
			catalog.Cost[SlotOf(style, PartOf(decor))] = {{ItemOf(decor), 3}};
		}
	}
	catalog.Recipes = PlanChecks::FullCatalog().Recipes;
	catalog.SmelterMegawatts = 4.0;
	catalog.ConstructorMegawatts = 4.0;
	catalog.AssemblerMegawatts = 15.0;
	catalog.FoundryMegawatts = 16.0;
	catalog.ManufacturerMegawatts = 55.0;
	catalog.LightMegawatts = LightPower;
	catalog.BeltPerMinute = 60.0;
	catalog.PipePerMinute = 300.0;
	catalog.BeltMetersPerCost = 2.0;
	catalog.PowerLineMetersPerCost = 25.0;
	catalog.LiftMetersPerCost = 2.0;
	return catalog;
}

double LineRate(Product product) { return LineRateOf({product}, FullCatalog()).value(); }

std::vector<ItemAmount> Plenty()
{
	std::vector<ItemAmount> items = {{Common, 100000}};
	for (const Decor decor : Decors)
	{
		items.push_back({ItemOf(decor), 100000});
	}
	return items;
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

std::vector<ItemAmount> With(std::vector<ItemAmount> items, ItemId item, int amount)
{
	for (ItemAmount& each : items)
	{
		each.Amount = each.Item == item ? amount : each.Amount;
	}
	return items;
}

Request Ask(Product product, int lines, std::size_t style = 0, std::size_t shape = 0)
{
	Request request{product, LineRate(product) * lines, true};
	request.Style = style;
	request.Shape = shape;
	return request;
}

Plan Bare(const Request& request, const Catalog& catalog, const std::vector<ItemAmount>& owned = Plenty())
{
	const PlanResult result = MakePlan(request, catalog, owned);
	CHECK(std::holds_alternative<Plan>(result));
	return std::holds_alternative<Plan>(result) ? std::get<Plan>(result) : Plan{};
}

Plan Make(const Request& request, const Catalog& catalog = FullCatalog(), const std::vector<ItemAmount>& owned = Plenty(), int pillars = 0)
{
	return Decorate(Bare(request, catalog, owned), request, catalog, owned, pillars);
}

int Count(const Plan& plan, Part part)
{
	return static_cast<int>(std::count_if(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == part; }));
}

std::vector<Placement> Of(const Plan& plan, Part part)
{
	std::vector<Placement> found;
	std::copy_if(plan.Placements.begin(), plan.Placements.end(), std::back_inserter(found), [&](const Placement& p) { return p.Kind == part; });
	return found;
}

std::optional<DecorState> StateOf(const Plan& plan, Decor decor)
{
	const auto found = std::find_if(plan.Decorations.begin(), plan.Decorations.end(), [&](const DecorResult& r) { return r.Kind == decor; });
	return found == plan.Decorations.end() ? std::nullopt : std::optional<DecorState>(found->State);
}

// 하나만 빠지고 나머지는 모두 놓였는지 본다.
void CheckOnlyDropped(const Plan& plan, Decor dropped, DecorState why)
{
	CHECK(plan.Decorations.size() == 4);
	for (const Decor decor : Decors)
	{
		CHECK(StateOf(plan, decor) == (decor == dropped ? why : DecorState::Placed));
		CHECK((Count(plan, PartOf(decor)) > 0) == (decor != dropped));
	}
	CHECK(plan.LightWires.empty() == (dropped == Decor::Lights));
}

struct Box
{
	double MinX, MaxX, MinY, MaxY, MinZ, MaxZ;
};

Box Around(const Placement& p, double halfX, double halfY, double down, double up)
{
	return {p.Position.X - halfX, p.Position.X + halfX, p.Position.Y - halfY, p.Position.Y + halfY, p.Position.Z - down, p.Position.Z + up};
}

bool Overlap(const Box& a, const Box& b)
{
	constexpr double Slack = 1e-6;
	return a.MinX < b.MaxX - Slack && b.MinX < a.MaxX - Slack && a.MinY < b.MaxY - Slack && b.MinY < a.MaxY - Slack && a.MinZ < b.MaxZ - Slack && b.MinZ < a.MaxZ - Slack;
}

std::optional<Box> DecorBox(const Placement& p)
{
	switch (p.Kind)
	{
	case Part::Pier: return Around(p, 1.0, 1.0, 2.0, 2.0);
	case Part::Canopy: return Around(p, 4.0, 4.0, 0.25, 0.25);
	case Part::Sign: return Around(p, 0.1, 1.0, 1.5, 1.5);
	case Part::CeilingLight:
	{
		Box box = Around(p, 5.5, 6.5, 0.85, 0.0);
		(p.Facing == Direction::Front ? box.MinY : box.MaxY) = p.Position.Y + (p.Facing == Direction::Front ? -5.5 : 5.5);
		return box;
	}
	default: return std::nullopt;
	}
}

// 게임에서 잰 양자 인코더의 몸체는 가운데가 높고 앞뒤가 좁다.
std::vector<Box> EncoderSections(const Placement& p)
{
	const Vector& at = p.Position;
	return {Around(p, 10.0, 11.0, 0.0, 14.0), {at.X - 21.0, at.X - 10.0, at.Y - 8.0, at.Y + 8.0, 0.0, 4.5}, {at.X - 26.0, at.X - 21.0, at.Y - 4.5, at.Y + 4.5, 0.0, 5.0}, {at.X + 10.0, at.X + 22.4, at.Y - 6.0, at.Y + 6.0, 0.0, 5.0}};
}

std::optional<Box> EquipmentBox(const Placement& p)
{
	switch (p.Kind)
	{
	case Part::Smelter: return Around(p, 5.0, 2.5, 0.0, 9.0);
	case Part::Constructor: return Around(p, 5.0, 4.0, 0.0, 8.0);
	case Part::Assembler:
	{
		Box box = Around(p, 8.5, 4.5, 0.0, 10.75);
		box.MaxX = p.Position.X + 7.5;
		return box;
	}
	case Part::Foundry:
	{
		Box box = Around(p, 5.5, 5.0, 0.0, 9.0);
		box.MaxX = p.Position.X + 4.5;
		return box;
	}
	case Part::Manufacturer:
	{
		Box box = Around(p, 11.0, 9.0, 0.0, 14.6);
		box.MaxX = p.Position.X + 9.0;
		return box;
	}
	case Part::Blender: return Around(p, 8.0, 9.0, 0.0, 14.9);
	case Part::Converter: return Around(p, 8.0, 8.0, 0.0, 17.5);
	case Part::OilRefinery: return Around(p, 11.0, 5.0, 0.0, 22.8);
	case Part::Packager: return Around(p, 4.5, 4.05, 0.0, 12.0);
	case Part::QuantumEncoder: return Box{p.Position.X - 26.0, p.Position.X + 22.4, p.Position.Y - 11.0, p.Position.Y + 11.0, 0.0, 14.0};
	case Part::ParticleAccelerator:
	{
		Box box = Around(p, 12.5, 18.6, 0.0, 32.3);
		box.MaxX = p.Position.X + 12.0;
		return box;
	}
	case Part::Splitter:
	case Part::Merger: return Around(p, 2.0, 2.0, 1.0, 1.0);
	case Part::PowerPole: return Around(p, 0.4, 0.4, 0.0, 7.6);
	case Part::Lift: return Around(p, 2.0, 1.0, std::max(0.0, -p.Rise) + 1.0, std::max(0.0, p.Rise) + 1.0);
	case Part::Ramp: return Around(p, 4.0, 4.0, 2.0, 2.0);
	default: return std::nullopt;
	}
}

int RiseOf(Part part)
{
	switch (part)
	{
	case Part::FlatRoof: return 0;
	case Part::GentleRoof: return 1;
	case Part::SlopedRoof: return 2;
	case Part::SteepRoof: return 4;
	default: return -1;
	}
}

double LowestRoof(const Plan& plan, double minX, double maxX, double minY, double maxY)
{
	constexpr double HalfTile = TileMeters / 2.0;
	double lowest = std::numeric_limits<double>::max();
	for (const Placement& p : plan.Placements)
	{
		const int rise = RiseOf(p.Kind);
		const double fromY = std::max(minY, p.Position.Y - HalfTile);
		const double toY = std::min(maxY, p.Position.Y + HalfTile);
		if (rise < 0 || fromY >= toY || p.Position.X + HalfTile <= minX || p.Position.X - HalfTile >= maxX)
		{
			continue;
		}
		for (const double y : {fromY, toY})
		{
			lowest = std::min(lowest, p.Position.Z + (y - p.Position.Y) / TileMeters * rise * (p.Facing == Direction::Right ? 1.0 : -1.0));
		}
	}
	return lowest;
}

void ForEveryBuilding(const std::function<void(const Plan&, std::size_t style, std::size_t shape)>& check)
{
	for (std::size_t style = 0; style < Styles().size(); ++style)
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			for (const Product product : {Product::IronPlate, Product::Screw, Product::Concrete, Product::ReinforcedPlate, Product::ModularFrame, Product::SteelBeam, Product::Computer})
			{
				for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
				{
					check(Make(Ask(product, lines, style, shape)), style, shape);
				}
			}
		}
	}
}

void ForEveryLine(const std::function<void(const Plan& bare, const Plan& decorated)>& check)
{
	for (const Product product : Products)
	{
		for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
		{
			const Request request = Ask(product, lines);
			check(Bare(request, FullCatalog()), Make(request));
		}
	}
}

// 맨 위층의 지붕은 한 층보다 높이 솟을 수 있다.
int StoreyAt(const Plan& plan, double z) { return std::min(plan.Storeys - 1, static_cast<int>(z / plan.StoreyMeters)); }

void CheckLightWires(const Plan& plan)
{
	std::map<std::size_t, int> links;
	std::set<std::size_t> powered(plan.LightPoles.begin(), plan.LightPoles.end());
	CHECK(powered.size() == static_cast<std::size_t>(plan.Storeys));
	for (const Connection& wire : plan.Connections)
	{
		if (wire.Kind == Part::PowerLine)
		{
			++links[*wire.From.Placement];
			++links[*wire.To.Placement];
		}
	}
	for (std::size_t storey = 0; storey < plan.LightPoles.size(); ++storey)
	{
		const Placement& source = plan.Placements[plan.LightPoles[storey]];
		CHECK(source.Kind == Part::PowerPole && Near(source.Position.Z, static_cast<double>(storey) * plan.StoreyMeters));
		for (const Placement& pole : Of(plan, Part::PowerPole))
		{
			const bool isTrunk = plan.Storeys > 1 && Near(pole.Position.Y, (plan.WidthTiles - 2) * TileMeters + 7.0);
			CHECK(isTrunk || !Near(pole.Position.Z, source.Position.Z) || (pole.Position.X <= source.Position.X && (pole.Position.X < source.Position.X || pole.Position.Y >= source.Position.Y)));
		}
		CHECK(plan.LightWires.empty() || std::any_of(plan.LightWires.begin(), plan.LightWires.end(), [&](const Connection& wire) { return *wire.From.Placement == plan.LightPoles[storey]; }));
	}
	const auto isLight = [&](const Connection& wire) { return plan.Placements[*wire.To.Placement].Kind == Part::CeilingLight; };
	CHECK(static_cast<int>(std::count_if(plan.LightWires.begin(), plan.LightWires.end(), isLight)) == Count(plan, Part::CeilingLight));
	for (const Connection& wire : plan.LightWires)
	{
		CHECK(wire.Kind == Part::PowerLine && wire.From.Placement && wire.To.Placement);
		CHECK(powered.contains(*wire.From.Placement) && powered.insert(*wire.To.Placement).second);
		CHECK(isLight(wire) || plan.Placements[*wire.To.Placement].Kind == Part::PowerPole);
		CHECK(StoreyAt(plan, wire.From.Position.Z) == StoreyAt(plan, wire.To.Position.Z));
		++links[*wire.From.Placement];
		++links[*wire.To.Placement];
	}
	for (const auto& [index, count] : links)
	{
		const Part kind = plan.Placements[index].Kind;
		CHECK(count <= (kind == Part::PowerPole ? 4 : kind == Part::CeilingLight ? 2 : 1));
	}
	CHECK(plan.Placements[plan.ExternalPowerPole].Kind == Part::PowerPole);
	CHECK(links[plan.ExternalPowerPole] <= 3);
}

void ForEveryStorey(const std::function<void(const Plan& bare, const Plan& decorated)>& check)
{
	for (const Product product : Products)
	{
		for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
		{
			for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
			{
				for (int storeys = 2; storeys <= MaxStoreysOf({product}); ++storeys)
				{
					Request request = Ask(product, lines * storeys, 0, shape);
					request.Storeys = storeys;
					check(Bare(request, FullCatalog()), Make(request));
				}
			}
		}
	}
}
}

TEST_CASE("TC#88 외부 장식은 앞뒤에 서고 옆면을 넘지 않는다")
{
	ForEveryBuilding([](const Plan& plan, std::size_t style, std::size_t shape) {
		const bool hasSpires = Shapes()[shape].CrownOf != nullptr && !Shapes()[shape].CrownOf(plan.WidthTiles, plan.DepthTiles).Spires.empty();
		const double depth = plan.DepthTiles * TileMeters;
		const double width = plan.WidthTiles * TileMeters;
		CHECK(plan.Decorations.size() == (hasSpires ? 5 : 4));
		CHECK(!hasSpires || StateOf(plan, Decor::Spires) == DecorState::Placed);
		for (const Decor decor : Decors)
		{
			CHECK(StateOf(plan, decor) == DecorState::Placed);
		}
		std::map<std::pair<double, double>, std::vector<double>> stacks;
		for (const Placement& pier : Of(plan, Part::Pier))
		{
			CHECK(pier.Style == style);
			stacks[{pier.Position.X, pier.Position.Y}].push_back(pier.Position.Z);
		}
		CHECK(stacks.size() == static_cast<std::size_t>(plan.WidthTiles + 1) * 2);
		for (int joint = 0; joint <= plan.WidthTiles; ++joint)
		{
			const double y = std::clamp(joint * TileMeters, 1.5, width - 1.5);
			for (const double x : {0.0, depth})
			{
				std::vector<double>& levels = stacks[{x, y}];
				std::sort(levels.begin(), levels.end());
				for (std::size_t level = 0; level < levels.size(); ++level)
				{
					CHECK(Near(levels[level], level * 4.0 + 2.0));
				}
				const double inside = x == 0.0 ? 1.0 : depth - 1.0;
				const double roof = LowestRoof(plan, std::min(x, inside), std::max(x, inside), y - 1.0, y + 1.0);
				const double top = static_cast<double>(levels.size()) * 4.0;
				CHECK(top <= roof + 1e-6 && top + 4.0 > roof);
			}
		}
		const std::vector<Placement> canopies = Of(plan, Part::Canopy);
		CHECK(canopies.size() == 1 && canopies[0].Style == style);
		CHECK(Near(canopies[0].Position.X, 0.0) && Near(canopies[0].Position.Y, width - TileMeters / 2.0 - 0.5) && Near(canopies[0].Position.Z, 8.0));
		const std::vector<Placement> signs = Of(plan, Part::Sign);
		CHECK(signs.size() == 1 && signs[0].Facing == Direction::Front);
		CHECK(signs[0].Position.X < -0.25 && signs[0].Position.X > -0.6 && Near(signs[0].Position.Y, 4.0) && Near(signs[0].Position.Z, 6.0));
		for (const Placement& p : plan.Placements)
		{
			if (const std::optional<Box> box = DecorBox(p))
			{
				CHECK(box->MinY >= -1e-6 && box->MaxY <= width + 1e-6);
			}
		}
	});
}

TEST_CASE("TC#89 장식은 설비와 벨트와 입구를 막지 않는다")
{
	ForEveryLine([](const Plan& bare, const Plan& plan) {
		CHECK(plan.Placements.size() > bare.Placements.size());
		CHECK(std::equal(bare.Placements.begin(), bare.Placements.end(), plan.Placements.begin(), [](const Placement& a, const Placement& b) {
			return a.Kind == b.Kind && a.Facing == b.Facing && Near(a.Position.X, b.Position.X) && Near(a.Position.Y, b.Position.Y) && Near(a.Position.Z, b.Position.Z) && a.Recipe == b.Recipe;
		}));
		CHECK(plan.ExternalPowerPole == bare.ExternalPowerPole);
		CHECK(std::equal(bare.Connections.begin(), bare.Connections.end(), plan.Connections.begin(), plan.Connections.end(), [](const Connection& a, const Connection& b) {
			return a.Kind == b.Kind && a.From.Placement == b.From.Placement && a.To.Placement == b.To.Placement && Near(a.From.Position.X, b.From.Position.X) && Near(a.From.Position.Y, b.From.Position.Y)
				&& Near(a.To.Position.X, b.To.Position.X) && Near(a.To.Position.Y, b.To.Position.Y);
		}));

		std::vector<Box> busy;
		for (const Placement& p : plan.Placements)
		{
			if (const std::optional<Box> box = EquipmentBox(p))
			{
				busy.push_back(*box);
			}
		}
		for (const Connection& belt : plan.Connections)
		{
			if (belt.Kind == Part::Belt)
			{
				const Vector& a = belt.From.Position;
				const Vector& b = belt.To.Position;
				busy.push_back({std::min(a.X, b.X) - 1.0, std::max(a.X, b.X) + 1.0, std::min(a.Y, b.Y) - 1.0, std::max(a.Y, b.Y) + 1.0, 0.0, 3.0});
			}
		}
		const double width = plan.WidthTiles * TileMeters;
		busy.push_back({-4.0, 4.0, width - 7.0, width - 2.5, 0.0, 7.0});
		for (const Placement& p : plan.Placements)
		{
			const std::optional<Box> box = DecorBox(p);
			CHECK(!box || std::none_of(busy.begin(), busy.end(), [&](const Box& other) { return Overlap(*box, other); }));
		}
		for (const Placement& sign : Of(plan, Part::Sign))
		{
			for (const Placement& pier : Of(plan, Part::Pier))
			{
				CHECK(!Overlap(*DecorBox(sign), *DecorBox(pier)));
			}
		}
	});
}

TEST_CASE("TC#89 간판은 만드는 품목을 담는다")
{
	const std::map<Product, RecipeKind> made = {{Product::IronPlate, RecipeKind::IronPlate}, {Product::IronRod, RecipeKind::IronRod}, {Product::Screw, RecipeKind::Screw},
		{Product::CopperSheet, RecipeKind::CopperSheet}, {Product::Wire, RecipeKind::Wire}, {Product::Cable, RecipeKind::Cable}, {Product::Concrete, RecipeKind::Concrete},
		{Product::ReinforcedPlate, RecipeKind::ReinforcedPlate}, {Product::Rotor, RecipeKind::Rotor}, {Product::Quickwire, RecipeKind::Quickwire},
		{Product::QuartzCrystal, RecipeKind::QuartzCrystal}, {Product::Silica, RecipeKind::Silica}, {Product::ModularFrame, RecipeKind::ModularFrame}, {Product::SteelBeam, RecipeKind::SteelBeam}, {Product::SteelPipe, RecipeKind::SteelPipe}};
	for (const auto& [product, recipe] : made)
	{
		const std::vector<Placement> signs = Of(Make(Ask(product, 2)), Part::Sign);
		CHECK(signs.size() == 1 && signs[0].Recipe == recipe);
	}
}

TEST_CASE("TC#90 조명은 지붕 바로 아래에서 서로 겹치지 않는다")
{
	ForEveryBuilding([](const Plan& plan, std::size_t, std::size_t) {
		std::vector<Box> lights;
		const int across = plan.WidthTiles / 2;
		std::set<std::pair<int, int>> spots;
		for (const Placement& p : Of(plan, Part::CeilingLight))
		{
			const Box box = *DecorBox(p);
			CHECK(box.MinX >= 0.0 && box.MaxX <= plan.DepthTiles * TileMeters && box.MinY >= 0.0 && box.MaxY <= plan.WidthTiles * TileMeters);
			CHECK(Near(p.Position.Z, LowestRoof(plan, box.MinX, box.MaxX, box.MinY, box.MaxY) - 0.25));
			CHECK(box.MinZ > 9.0);
			const double row = (p.Position.X - (plan.DepthTiles % 2 == 0 ? 8.0 : 12.0)) / 16.0;
			const double column = p.Position.Y / (plan.WidthTiles * TileMeters) * across - 0.5;
			CHECK(row > -0.5 && Near(row, std::round(row)) && Near(column, std::round(column)));
			CHECK(spots.insert({static_cast<int>(std::round(row)), static_cast<int>(std::round(column))}).second);
			CHECK(std::none_of(lights.begin(), lights.end(), [&](const Box& other) { return Overlap(box, other); }));
			lights.push_back(box);
		}
		CHECK(static_cast<int>(lights.size()) == plan.DepthTiles / 2 * (plan.WidthTiles / 2));
	});
}

TEST_CASE("TC#91 조명은 공장 전력에 이어지고 외부 자리를 남긴다")
{
	ForEveryLine([](const Plan& bare, const Plan& plan) {
		CheckLightWires(plan);
		CHECK(Near(plan.MaxMegawatts, bare.MaxMegawatts + LightPower * Count(plan, Part::CeilingLight)));
		CHECK(Count(plan, Part::CeilingLight) > 0);
	});

	const Request request = Ask(Product::Screw, 3);
	const Plan bare = Bare(request, FullCatalog());
	std::vector<std::size_t> dropped;
	for (std::size_t index = 0; index < bare.Placements.size(); ++index)
	{
		if (bare.Placements[index].Kind == Part::Wall && bare.Placements[index].Facing == Direction::Left)
		{
			dropped.push_back(index);
		}
	}
	CHECK(!dropped.empty());
	CheckLightWires(Decorate(WithoutPlacements(bare, dropped), request, FullCatalog(), Plenty(), 0));

	const Plan decorated = Make(request);
	const Plan rest = WithoutPlacements(decorated, dropped);
	CHECK(rest.LightWires.size() == decorated.LightWires.size());
	CheckLightWires(rest);
}

TEST_CASE("TC#134 조명 전선은 지붕 아래로만 지나간다")
{
	const auto check = [](const Plan& bare, const Plan& plan) {
		constexpr double Sliver = 1e-3;
		for (const Connection& wire : plan.LightWires)
		{
			const Vector& a = wire.From.Position;
			const Vector& b = wire.To.Position;
			for (int step = 0; step <= 64; ++step)
			{
				const double part = step / 64.0;
				const double x = a.X + (b.X - a.X) * part;
				const double y = a.Y + (b.Y - a.Y) * part;
				const double z = a.Z + (b.Z - a.Z) * part;
				if (StoreyAt(plan, a.Z) + 1 == plan.Storeys)
				{
					CHECK(z < LowestRoof(plan, x - Sliver, x + Sliver, y - Sliver, y + Sliver) - 0.25);
				}
			}
		}
		std::vector<Box> busy;
		for (const Placement& p : bare.Placements)
		{
			if (p.Kind == Part::QuantumEncoder)
			{
				const std::vector<Box> sections = EncoderSections(p);
				busy.insert(busy.end(), sections.begin(), sections.end());
			}
			else if (const std::optional<Box> box = EquipmentBox(p))
			{
				busy.push_back(*box);
			}
		}
		for (const Connection& belt : bare.Connections)
		{
			if (belt.Kind == Part::Belt)
			{
				const Vector& a = belt.From.Position;
				const Vector& b = belt.To.Position;
				busy.push_back({std::min(a.X, b.X) - 1.0, std::max(a.X, b.X) + 1.0, std::min(a.Y, b.Y) - 1.0, std::max(a.Y, b.Y) + 1.0, a.Z - 1.0, a.Z + 2.0});
			}
		}
		const std::vector<Placement> poles = Of(plan, Part::PowerPole);
		for (std::size_t index = static_cast<std::size_t>(Count(bare, Part::PowerPole)); index < poles.size(); ++index)
		{
			const Box box = *EquipmentBox(poles[index]);
			CHECK(std::none_of(busy.begin(), busy.end(), [&](const Box& other) { return Overlap(box, other); }));
			busy.push_back(box);
		}
	};
	const auto added = [](const Plan& bare, const Plan& plan) { return Count(plan, Part::PowerPole) - Count(bare, Part::PowerPole); };
	for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
	{
		const std::wstring name = Shapes()[shape].Name;
		for (const Product product : Products)
		{
			for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
			{
				const Request request = Ask(product, lines, 0, shape);
				const Plan bare = Bare(request, FullCatalog());
				const Plan plan = Make(request);
				check(bare, plan);
				CheckLightWires(plan);
				int steps = 0;
				const std::vector<RoofColumn> columns = Shapes()[shape].Columns(plan.WidthTiles);
				for (std::size_t edge = 1; edge < columns.size(); ++edge)
				{
					steps += columns[edge - 1].Right != columns[edge].Left ? 1 : 0;
				}
				CHECK(added(bare, plan) <= (name == L"솟을지붕" || name == L"층진 지붕" ? steps : 0));
			}
		}
	}
	ForEveryStorey(check);
}

TEST_CASE("TC#92 해제하지 않은 장식만 빠진다")
{
	const std::size_t glass = 2;
	for (const Decor decor : Decors)
	{
		Catalog catalog = FullCatalog();
		for (std::size_t style = 0; style < Styles().size(); ++style)
		{
			catalog.Unlocked[SlotOf(style, PartOf(decor))] = false;
		}
		CheckOnlyDropped(Make(Ask(Product::IronPlate, 3, glass), catalog), decor, DecorState::Locked);
	}

	Catalog noGlassPier = FullCatalog();
	noGlassPier.Unlocked[SlotOf(glass, Part::Pier)] = false;
	const Plan replaced = Make(Ask(Product::IronPlate, 3, glass), noGlassPier);
	CHECK(replaced.Substituted == std::vector<Part>{Part::Pier});
	CHECK(Make(Ask(Product::IronPlate, 3, glass)).Substituted.empty());
	CHECK(Decorate(Bare(Ask(Product::IronPlate, 3, glass), noGlassPier), Ask(Product::IronPlate, 3, glass), noGlassPier, Plenty(), 0, {Decor::Piers}).Substituted.empty());
	const std::vector<Placement> piers = Of(replaced, Part::Pier);
	CHECK(!piers.empty() && std::all_of(piers.begin(), piers.end(), [](const Placement& p) { return p.Style == 0; }));

	Catalog noWall = FullCatalog();
	noWall.Unlocked[SlotOf(0, Part::Wall)] = false;
	Request without = Ask(Product::IronPlate, 3);
	without.WithBuilding = false;
	for (const Plan& plan : {Make(Ask(Product::IronPlate, 3), noWall), Make(without)})
	{
		CHECK(plan.Decorations.empty() && plan.LightWires.empty());
		CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return IsDecor(p.Kind); }));
	}

	Catalog noRoof = FullCatalog();
	noRoof.Unlocked[SlotOf(0, Part::SlopedRoof)] = false;
	const Plan open = Make(Ask(Product::IronPlate, 3), noRoof);
	CheckOnlyDropped(open, Decor::Lights, DecorState::Locked);
	CHECK(std::all_of(open.Placements.begin(), open.Placements.end(), [](const Placement& p) { return p.Position.Z < 12.0; }));

	Catalog noFlat = FullCatalog();
	for (std::size_t style = 0; style < Styles().size(); ++style)
	{
		noFlat.Unlocked[SlotOf(style, Part::FlatRoof)] = false;
	}
	CheckOnlyDropped(Make(Ask(Product::IronPlate, 2), noFlat), Decor::Lights, DecorState::Locked);
	CHECK(StateOf(Make(Ask(Product::IronPlate, 3), noFlat), Decor::Lights) == DecorState::Placed);
}

TEST_CASE("TC#93 재료가 부족한 장식만 빠지고 부족한 양은 늘지 않는다")
{
	const Request request = Ask(Product::IronPlate, 3);
	const Catalog catalog = FullCatalog();
	const std::vector<ItemAmount> all = TotalCost(Make(request), catalog, 0);
	for (const Decor decor : Decors)
	{
		const int needed = AmountOf(all, ItemOf(decor));
		CHECK(needed > 0);
		const std::vector<ItemAmount> lacking = With(Plenty(), ItemOf(decor), needed - 1);
		const Plan without = Make(request, catalog, lacking);
		CheckOnlyDropped(without, decor, DecorState::Short);
		CHECK(Shortage(TotalCost(without, catalog, 0), lacking).empty());
		CHECK(StateOf(Make(request, catalog, With(Plenty(), ItemOf(decor), needed)), decor) == DecorState::Placed);
	}

	const Plan bare = Bare(request, catalog);
	const int common = AmountOf(TotalCost(bare, catalog, 0), Common);
	const int wires = AmountOf(all, Common) - common;
	CHECK(wires > 0);
	CheckOnlyDropped(Make(request, catalog, With(Plenty(), Common, common + wires - 1)), Decor::Lights, DecorState::Short);

	Catalog shared = catalog;
	shared.Cost[SlotOf(0, Part::Pier)] = {{Common, 1}};
	const int piers = Count(Make(request, shared), Part::Pier);
	const std::vector<ItemAmount> justEnough = With(Plenty(), Common, common + piers + wires);
	CHECK(StateOf(Make(request, shared, justEnough), Decor::Piers) == DecorState::Placed);
	const Plan sloped = Make(request, shared, justEnough, wires + 1);
	CheckOnlyDropped(sloped, Decor::Piers, DecorState::Short);
	CHECK(Shortage(TotalCost(sloped, shared, wires + 1), justEnough).empty());

	const std::vector<ItemAmount> poor = With(Plenty(), Common, common - 5);
	const Plan missing = Make(request, shared, poor);
	CHECK(StateOf(missing, Decor::Piers) == DecorState::Short && StateOf(missing, Decor::Lights) == DecorState::Short);
	CHECK(StateOf(missing, Decor::Canopy) == DecorState::Placed && StateOf(missing, Decor::Sign) == DecorState::Placed);
	const std::vector<ItemAmount> shortage = Shortage(TotalCost(missing, shared, 0), poor);
	CHECK(shortage.size() == 1 && shortage[0].Item == Common && shortage[0].Amount == 5);
}

TEST_CASE("TC#93 앞 순서의 장식이 재료를 먼저 쓴다")
{
	constexpr ItemId Contested = 200;
	const Request request = Ask(Product::IronPlate, 3);
	for (std::size_t first = 0; first < 4; ++first)
	{
		for (std::size_t second = first + 1; second < 4; ++second)
		{
			Catalog catalog = FullCatalog();
			catalog.Cost[SlotOf(0, PartOf(Decors[first]))] = {{Contested, 1}};
			catalog.Cost[SlotOf(0, PartOf(Decors[second]))] = {{Contested, 1}};
			std::vector<ItemAmount> owned = Plenty();
			owned.push_back({Contested, 100000});
			const Plan all = Make(request, catalog, owned);
			owned.back().Amount = std::max(Count(all, PartOf(Decors[first])), Count(all, PartOf(Decors[second])));
			CheckOnlyDropped(Make(request, catalog, owned), Decors[second], DecorState::Short);
		}
	}
}

TEST_CASE("TC#94 자리가 막힌 장식만 빠진다")
{
	const Request request = Ask(Product::IronPlate, 3);
	const Catalog catalog = FullCatalog();
	for (const Decor decor : {Decor::Piers, Decor::Canopy, Decor::Sign})
	{
		CheckOnlyDropped(Decorate(Bare(request, catalog), request, catalog, Plenty(), 0, {decor}), decor, DecorState::Blocked);
	}
	const Plan front = Decorate(Bare(request, catalog), request, catalog, Plenty(), 0, {Decor::Piers, Decor::Sign});
	CHECK(StateOf(front, Decor::Piers) == DecorState::Blocked && StateOf(front, Decor::Sign) == DecorState::Blocked);
	CHECK(StateOf(front, Decor::Canopy) == DecorState::Placed && StateOf(front, Decor::Lights) == DecorState::Placed);

	Catalog locked = catalog;
	locked.Unlocked[SlotOf(0, Part::Canopy)] = false;
	CheckOnlyDropped(Decorate(Bare(request, locked), request, locked, Plenty(), 0, {Decor::Canopy}), Decor::Canopy, DecorState::Locked);
}

TEST_CASE("TC#116 모든 층의 기계와 조명이 전력망 하나다")
{
	ForEveryStorey([](const Plan&, const Plan& plan) {
		CheckLightWires(plan);
		std::map<std::size_t, std::vector<std::size_t>> next;
		for (const std::vector<Connection>* wires : {&plan.Connections, &plan.LightWires})
		{
			for (const Connection& wire : *wires)
			{
				if (wire.Kind == Part::PowerLine)
				{
					next[*wire.From.Placement].push_back(*wire.To.Placement);
					next[*wire.To.Placement].push_back(*wire.From.Placement);
				}
			}
		}
		std::set<std::size_t> seen = {plan.ExternalPowerPole};
		std::vector<std::size_t> open = {plan.ExternalPowerPole};
		while (!open.empty())
		{
			const std::size_t at = open.back();
			open.pop_back();
			for (const std::size_t to : next[at])
			{
				if (seen.insert(to).second)
				{
					open.push_back(to);
				}
			}
		}
		for (std::size_t index = 0; index < plan.Placements.size(); ++index)
		{
			const Part kind = plan.Placements[index].Kind;
			const bool isPowered = kind == Part::Smelter || kind == Part::Constructor || kind == Part::Assembler || kind == Part::Foundry || kind == Part::Manufacturer || kind == Part::ParticleAccelerator || kind == Part::PowerPole || kind == Part::CeilingLight;
			CHECK(!isPowered || seen.contains(index));
		}
		CHECK(Near(plan.Placements[plan.ExternalPowerPole].Position.Z, 0.0));
	});
}

TEST_CASE("TC#121 여러 층에도 장식이 모두 놓이고 설비와 겹치지 않는다")
{
	ForEveryStorey([](const Plan& bare, const Plan& plan) {
		for (const Decor decor : Decors)
		{
			CHECK(StateOf(plan, decor) == DecorState::Placed);
		}
		CHECK(Near(plan.MaxMegawatts, bare.MaxMegawatts + LightPower * Count(plan, Part::CeilingLight)));
		const double depth = plan.DepthTiles * TileMeters;
		const double width = plan.WidthTiles * TileMeters;
		std::vector<Box> busy;
		for (const Placement& p : plan.Placements)
		{
			if (const std::optional<Box> box = EquipmentBox(p))
			{
				busy.push_back(*box);
			}
		}
		for (const Connection& belt : plan.Connections)
		{
			if (belt.Kind == Part::Belt)
			{
				const Vector& a = belt.From.Position;
				const Vector& b = belt.To.Position;
				busy.push_back({std::min(a.X, b.X) - 1.0, std::max(a.X, b.X) + 1.0, std::min(a.Y, b.Y) - 1.0, std::max(a.Y, b.Y) + 1.0, a.Z - 1.0, a.Z + 2.0});
			}
		}
		std::vector<Box> lights;
		std::vector<int> perStorey(static_cast<std::size_t>(plan.Storeys), 0);
		for (const Placement& p : plan.Placements)
		{
			const std::optional<Box> box = DecorBox(p);
			CHECK(!box || std::none_of(busy.begin(), busy.end(), [&](const Box& other) { return Overlap(*box, other); }));
			if (p.Kind != Part::CeilingLight)
			{
				continue;
			}
			const int storey = StoreyAt(plan, p.Position.Z);
			++perStorey[static_cast<std::size_t>(storey)];
			CHECK(box->MinX >= TileMeters && box->MaxX <= depth - TileMeters && box->MinY >= 0.0 && box->MaxY <= width - TileMeters);
			const double ceiling = storey + 1 < plan.Storeys ? (storey + 1) * plan.StoreyMeters - 1.0 : LowestRoof(plan, box->MinX, box->MaxX, box->MinY, box->MaxY) - 0.25;
			CHECK(Near(p.Position.Z, ceiling));
			CHECK(std::none_of(lights.begin(), lights.end(), [&](const Box& other) { return Overlap(*box, other); }));
			lights.push_back(*box);
		}
		for (const int count : perStorey)
		{
			CHECK(count == (plan.DepthTiles - 2) / 2 * ((plan.WidthTiles - 1) / 2));
		}
		std::map<std::pair<double, double>, std::set<double>> stacks;
		for (const Placement& pier : Of(plan, Part::Pier))
		{
			stacks[{pier.Position.X, pier.Position.Y}].insert(pier.Position.Z);
		}
		CHECK(stacks.size() == static_cast<std::size_t>(plan.WidthTiles + 1) * 2);
		for (const auto& [spot, levels] : stacks)
		{
			const double inside = spot.first == 0.0 ? 1.0 : depth - 1.0;
			const double roof = LowestRoof(plan, std::min(spot.first, inside), std::max(spot.first, inside), spot.second - 1.0, spot.second + 1.0);
			const double top = static_cast<double>(levels.size()) * 4.0;
			CHECK(Near(*levels.begin(), 2.0) && Near(*levels.rbegin(), top - 2.0) && top <= roof + 1e-6 && top + 4.0 > roof);
		}
	});
}

TEST_CASE("TC#331 입자 가속기가 지붕과 조명에 닿지 않고 전선이 몸체를 지나지 않는다")
{
	// 몸체는 아래의 기계실과 탑, 비스듬히 선 고리들로 나뉘어 사이가 비어 있다.
	const Box parts[] = {{-12.0, 3.0, -19.0, -6.0, 0.0, 5.2}, {3.0, 12.0, -18.0, -10.0, 0.0, 18.0}, {5.5, 8.5, -13.5, 18.2, 0.0, 32.3}, {-3.0, 6.5, -13.0, 2.0, 4.0, 23.0}, {-8.0, -2.2, 1.7, 10.7, 0.0, 10.0}};
	for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
	{
		const Plan plan = Make(Ask(Product::NuclearPasta, 1, 0, shape));
		const std::vector<Placement> machines = Of(plan, Part::ParticleAccelerator);
		CHECK(machines.size() == 1);
		const Placement& machine = machines.front();
		const Box box = *EquipmentBox(machine);
		CHECK(box.MinX > 0.25 && box.MaxX < plan.DepthTiles * TileMeters - 0.25 && box.MinY > 0.25 && box.MaxY < (plan.WidthTiles - 1) * TileMeters);
		CHECK(LowestRoof(plan, box.MinX, box.MaxX, box.MinY, box.MaxY) - 0.25 > box.MaxZ);
		CHECK(Count(plan, Part::CeilingLight) > 0);
		CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::CeilingLight && Overlap(box, *DecorBox(p)); }));
		for (const std::vector<Connection>* wires : {&plan.Connections, &plan.LightWires})
		{
			for (const Connection& wire : *wires)
			{
				for (int step = 0; wire.Kind == Part::PowerLine && step <= 100; ++step)
				{
					const double share = step / 100.0;
					const Vector& a = wire.From.Position;
					const Vector& b = wire.To.Position;
					const Vector at{a.X + (b.X - a.X) * share - machine.Position.X, a.Y + (b.Y - a.Y) * share - machine.Position.Y, a.Z + (b.Z - a.Z) * share};
					CHECK(std::none_of(std::begin(parts), std::end(parts), [&](const Box& p) { return at.X > p.MinX && at.X < p.MaxX && at.Y > p.MinY && at.Y < p.MaxY && at.Z > p.MinZ && at.Z < p.MaxZ; }));
				}
			}
		}
	}
}

namespace
{
void CheckPipedBuilding(const Request& asked, const Catalog& catalog = FullCatalog())
{
	const Part kind = FactsOf(ProductionOf(asked).Lanes.front().front()).Machine;
	const std::size_t makers = RecipesIn(ProductionOf(asked)).size() - 1;
	const bool isRefinery = kind == Part::OilRefinery;
	for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
	{
		for (int lines = 1; lines <= MaxLinesOf(asked); ++lines)
		{
			Request request = asked;
			request.PerMinute = *LineRateOf(asked, catalog) * lines;
			request.WithBuilding = true;
			request.Shape = shape;
			const Plan plan = Make(request, catalog);
			const std::vector<Placement> machines = Of(plan, kind);
			CHECK(static_cast<int>(machines.size()) == lines && Count(plan, Part::CeilingLight) > 0);
			std::vector<Box> bodies;
			std::set<std::pair<int, int>> open;
			for (const Placement& machine : machines)
			{
				const Box box = *EquipmentBox(machine);
				// 높이를 재면 혼합기의 몸체는 차지하는 자리보다 왼쪽에서 1 m 안쪽이다.
				bodies.push_back({machine.Position.X - 7.0, machine.Position.X + 7.9, machine.Position.Y - 8.0, machine.Position.Y + 9.0, 0.0, 14.9});
				if (kind == Part::Converter)
				{
					bodies.back() = Around(machine, 7.98, 7.87, 0.0, 17.5);
				}
				if (kind == Part::Packager)
				{
					bodies.back() = Around(machine, 4.45, 4.01, 0.0, 11.7);
				}
				if (kind == Part::QuantumEncoder)
				{
					const std::vector<Box> sections = EncoderSections(machine);
					bodies.pop_back();
					bodies.insert(bodies.end(), sections.begin(), sections.end());
				}
				if (isRefinery)
				{
					const Box chimney{machine.Position.X - 10.4, machine.Position.X - 8.7, machine.Position.Y - 1.0, machine.Position.Y + 1.0, 0.0, 30.3};
					bodies.back() = Around(machine, 10.4, 5.0, 0.0, 16.0);
					bodies.push_back(chimney);
					bodies.push_back({machine.Position.X + 4.5, machine.Position.X + 9.6, machine.Position.Y - 5.0, machine.Position.Y + 5.0, 0.0, 18.6});
					open.insert({static_cast<int>(chimney.MinX / TileMeters), static_cast<int>(chimney.MinY / TileMeters)});
					CHECK(static_cast<int>(chimney.MaxX / TileMeters) == static_cast<int>(chimney.MinX / TileMeters) && static_cast<int>(chimney.MaxY / TileMeters) == static_cast<int>(chimney.MinY / TileMeters));
				}
				CHECK(box.MinX > 0.25 && box.MaxX < plan.DepthTiles * TileMeters - 0.25 && box.MinY > 0.25 && box.MaxY < plan.WidthTiles * TileMeters - 0.25);
				CHECK(LowestRoof(plan, box.MinX, box.MaxX, box.MinY, box.MaxY) - 0.25 > box.MaxZ);
			}
			const std::vector<Placement> constructors = Of(plan, Part::Constructor);
			CHECK(constructors.size() == makers * static_cast<std::size_t>(lines));
			for (const Placement& constructor : constructors)
			{
				bodies.push_back(*EquipmentBox(constructor));
				CHECK(bodies.back().MaxX < plan.DepthTiles * TileMeters - 0.25);
			}
			std::set<std::pair<int, int>> uncovered;
			for (int x = 0; x < plan.DepthTiles; ++x)
			{
				for (int y = 0; y < plan.WidthTiles; ++y)
				{
					const auto covers = [&](const Placement& p) { return RiseOf(p.Kind) >= 0 && static_cast<int>(p.Position.X / TileMeters) == x && static_cast<int>(p.Position.Y / TileMeters) == y; };
					if (std::none_of(plan.Placements.begin(), plan.Placements.end(), covers))
					{
						uncovered.insert({x, y});
					}
				}
			}
			CHECK(uncovered == open);
			for (const Box& body : bodies)
			{
				CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::CeilingLight && Overlap(body, *DecorBox(p)); }));
			}
			for (const std::vector<Connection>* wires : {&plan.Connections, &plan.LightWires})
			{
				for (const Connection& wire : *wires)
				{
					for (int step = 0; wire.Kind == Part::PowerLine && step <= 100; ++step)
					{
						const double share = step / 100.0;
						const Vector& a = wire.From.Position;
						const Vector& b = wire.To.Position;
						const Vector at{a.X + (b.X - a.X) * share, a.Y + (b.Y - a.Y) * share, a.Z + (b.Z - a.Z) * share};
						const bool feedsMaker = wire.To.Placement && plan.Placements[*wire.To.Placement].Kind == Part::Constructor;
						// 제작기의 전기 연결구는 몸체 가운데에 있다.
						const auto inside = [&](const Box& p) { return at.X > p.MinX && at.X < p.MaxX && at.Y > p.MinY && at.Y < p.MaxY && at.Z > p.MinZ && at.Z < p.MaxZ && !(feedsMaker && b.X > p.MinX && b.X < p.MaxX && b.Y > p.MinY && b.Y < p.MaxY); };
						// 혼합기, 변환기, 포장기의 전기 연결구는 몸체를 감싼 상자 안에 있다.
						const bool isPacker = wire.To.Placement && plan.Placements[*wire.To.Placement].Kind == Part::Packager;
						const bool isEnd = !isRefinery && step >= (isPacker ? 73 : 88) && wire.To.Placement && (isPacker || plan.Placements[*wire.To.Placement].Kind == Part::Blender || plan.Placements[*wire.To.Placement].Kind == Part::Converter);
						CHECK(isEnd || std::none_of(bodies.begin(), bodies.end(), inside));
					}
				}
			}
		}
	}
}
}

TEST_CASE("TC#337 혼합기와 정제소가 지붕과 조명에 닿지 않고 굴뚝의 칸만 비며 전선이 몸체를 지나지 않는다")
{
	CheckPipedBuilding({Product::CoolingSystem});
	CheckPipedBuilding({Product::Rubber});
}

TEST_CASE("TC#342 유체가 함께 나오는 공장의 기계가 지붕과 조명에 닿지 않고 전선이 몸체를 지나지 않는다")
{
	CheckPipedBuilding({Product::AiExpansionServer});
	CheckPipedBuilding({Product::Battery});
	CheckPipedBuilding({Product::AluminumScrap});
}

TEST_CASE("TC#366 변환기가 지붕과 조명에 닿지 않고 전선이 몸체를 지나지 않는다")
{
	CheckPipedBuilding({Product::TimeCrystal});
	CheckPipedBuilding({Product::FicsiteIngot});
}

TEST_CASE("TC#408 포장기와 유체를 만드는 변환기가 지붕과 조명에 닿지 않고 전선이 몸체를 지나지 않는다")
{
	Catalog catalog = FullCatalog();
	catalog.Recipes = PlanChecks::GameCatalog().Recipes;
	CheckPipedBuilding({Product::PackagedWater}, catalog);
	CheckPipedBuilding({Product::Water}, catalog);
	CheckPipedBuilding({Product::PhotonicMatter}, catalog);
}

TEST_CASE("TC#373 굴뚝의 앞쪽 천장에도 조명이 있고 굴뚝과 기둥에 닿지 않는다")
{
	// 굴뚝의 자리를 기계의 기준점에서 잰다.
	struct Stack
	{
		Product Item;
		Part Machine;
		Box Around;
		std::int32_t FreeTiles;
	};
	const Stack stacks[] = {{Product::Rubber, Part::OilRefinery, {-10.4, -8.7, -1.0, 1.0, 0.0, 60.0}, 1}, {Product::CoalPower, Part::CoalGenerator, {-10.0, -7.5, -4.09, -1.49, 0.0, 60.0}, 1}, {Product::FuelPower, Part::FuelGenerator, {-4.0, 4.0, -4.0, 4.0, 9.0, 60.0}, 2}};
	Catalog catalog = FullCatalog();
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::CoalPower)] = ProductionRecipe{4.0, 1.0, 75.0, 3.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::FuelPower)] = ProductionRecipe{3.0, 1.0, 250.0};
	for (const Stack& stack : stacks)
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			for (int lines = 1; lines <= MaxLinesOf({stack.Item}); ++lines)
			{
				Request request{stack.Item};
				request.PerMinute = *LineRateOf(request, catalog) * lines;
				request.WithBuilding = true;
				request.Shape = shape;
				const Plan plan = Make(request, catalog);
				std::vector<Box> busy;
				for (const Placement& machine : Of(plan, stack.Machine))
				{
					const Vector& at = machine.Position;
					busy.push_back({at.X + stack.Around.MinX, at.X + stack.Around.MaxX, at.Y + stack.Around.MinY, at.Y + stack.Around.MaxY, stack.Around.MinZ, stack.Around.MaxZ});
				}
				CHECK(static_cast<int>(busy.size()) == lines);
				const std::vector<Box> chimneys = busy;
				for (const Placement& pier : Of(plan, Part::Pier))
				{
					busy.push_back(*DecorBox(pier));
				}
				int ahead = 0;
				for (const Placement& light : Of(plan, Part::CeilingLight))
				{
					const Box box = *DecorBox(light);
					CHECK(box.MinX >= 0.25 && box.MaxX <= plan.DepthTiles * TileMeters - 0.25 && box.MinY >= 0.0 && box.MaxY <= plan.WidthTiles * TileMeters);
					CHECK(Near(light.Position.Z, LowestRoof(plan, box.MinX, box.MaxX, box.MinY, box.MaxY) - 0.25));
					CHECK(std::none_of(busy.begin(), busy.end(), [&](const Box& other) { return Overlap(box, other); }));
					busy.push_back(box);
					ahead += light.Position.X < stack.FreeTiles * TileMeters ? 1 : 0;
				}
				CHECK(ahead == (stack.FreeTiles > 1 ? plan.WidthTiles / 2 : lines));
				CheckLightWires(plan);
				for (const Connection& wire : plan.LightWires)
				{
					for (int step = 0; step <= 100; ++step)
					{
						const Vector& a = wire.From.Position;
						const Vector& b = wire.To.Position;
						const Vector at{a.X + (b.X - a.X) * step / 100.0, a.Y + (b.Y - a.Y) * step / 100.0, a.Z + (b.Z - a.Z) * step / 100.0};
						CHECK(std::none_of(chimneys.begin(), chimneys.end(), [&](const Box& p) { return at.X > p.MinX && at.X < p.MaxX && at.Y > p.MinY && at.Y < p.MaxY && at.Z > p.MinZ && at.Z < p.MaxZ; }));
					}
				}
			}
		}
	}
}

TEST_CASE("TC#352 정제소 뒤에 제작기가 이어지는 공장의 기계와 전선이 서로 닿지 않는다")
{
	Catalog catalog = FullCatalog();
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::PureIronIngot)] = ProductionRecipe{12.0, 7.0, 13.0, 4.0};
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::PureCopperIngot)] = ProductionRecipe{24.0, 6.0, 15.0, 4.0};
	for (const auto& [product, recipe, depth] : {std::tuple(Product::IronPlate, RecipeKind::PureIronIngot, 7), std::tuple(Product::Cable, RecipeKind::PureCopperIngot, 9)})
	{
		const Request request = WithRecipe({product, 1.0}, recipe);
		CHECK(Bare(request, catalog).DepthTiles == depth);
		CheckPipedBuilding(request, catalog);
	}
}

TEST_CASE("TC#303 제조기의 꼭대기가 지붕과 위층 바닥과 조명에 닿지 않는다")
{
	for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
	{
		for (int lines = 1; lines <= 2; ++lines)
		{
			for (int storeys = 1; storeys <= MaxStoreys; ++storeys)
			{
				Request request = Ask(Product::AdaptiveControlUnit, lines * storeys, 0, shape);
				request.Storeys = storeys;
				const Plan plan = Make(request);
				CHECK(Near(plan.StoreyMeters, 20.0) && Near(EavesOf(plan), (storeys - 1) * 20.0 + 16.0));
				const std::vector<Placement> machines = Of(plan, Part::Manufacturer);
				CHECK(machines.size() == static_cast<std::size_t>(lines * storeys));
				for (const Placement& machine : machines)
				{
					const Box box = *EquipmentBox(machine);
					CHECK(LowestRoof(plan, box.MinX, box.MaxX, box.MinY, box.MaxY) - 0.25 > box.MaxZ);
					CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::Floor && Overlap(box, Around(p, 4.0, 4.0, 1.0, 0.0)); }));
					CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::CeilingLight && Overlap(box, *DecorBox(p)); }));
				}
				for (const std::vector<Connection>* wires : {&plan.Connections, &plan.LightWires})
				{
					for (const Connection& wire : *wires)
					{
						for (int step = 0; wire.Kind == Part::PowerLine && step <= 100; ++step)
						{
							const double share = step / 100.0;
							const Vector& a = wire.From.Position;
							const Vector& b = wire.To.Position;
							const Vector at{a.X + (b.X - a.X) * share, a.Y + (b.Y - a.Y) * share, a.Z + (b.Z - a.Z) * share};
							// 연결구는 몸체의 왼쪽 면에서 0.5 m 안쪽에 있다.
							CHECK(std::none_of(machines.begin(), machines.end(), [&](const Placement& m) { return std::abs(at.X - m.Position.X) < 9.0 && std::abs(at.Y - m.Position.Y) < 8.3 && at.Z > m.Position.Z && at.Z < m.Position.Z + 12.2; }));
						}
					}
				}
				std::set<double> walls;
				std::set<double> windows;
				for (const Placement& p : plan.Placements)
				{
					if (p.Facing == Direction::Left && Near(p.Position.X, 4.0) && Near(p.Position.Y, 0.0) && (p.Kind == Part::Wall || p.Kind == Part::WindowWall) && p.Position.Z < EavesOf(plan))
					{
						(p.Kind == Part::Wall ? walls : windows).insert(p.Position.Z);
					}
				}
				CHECK(walls.size() + windows.size() == static_cast<std::size_t>((storeys - 1) * 5 + 4));
				CHECK(windows.size() == static_cast<std::size_t>(storeys) && Near(*windows.rbegin(), EavesOf(plan) - 4.0));
			}
		}
	}
}

TEST_CASE("TC#155 첨탑은 탑의 지붕 위에 이어 서고 랜드마크형에만 있다")
{
	const Catalog catalog = FullCatalog();
	constexpr ItemId Contested = 200;
	CHECK(std::any_of(Shapes().begin(), Shapes().end(), [](const ShapeDefinition& shape) { return shape.CrownOf != nullptr && !shape.CrownOf(4, 5).Spires.empty(); }));
	for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
	{
		for (const int storeys : {1, 2})
		{
			Request request = Ask(Product::IronPlate, 4);
			request.Shape = shape;
			request.Storeys = storeys;
			const Plan bare = Bare(request, catalog);
			const Plan plan = Make(request, catalog);
			const Crown crown = Shapes()[shape].CrownOf != nullptr ? Shapes()[shape].CrownOf(plan.WidthTiles, plan.DepthTiles) : Crown{};
			const std::vector<Placement> spires = Of(plan, Part::Spire);
			CHECK(StateOf(plan, Decor::Spires) == (crown.Spires.empty() ? std::nullopt : std::optional(DecorState::Placed)));
			CHECK(spires.size() == crown.Spires.size() * 4);
			for (const SpireSpot& spot : crown.Spires)
			{
				const double roof = EavesOf(plan) + spot.Row * 4.0;
				for (int level = 0; level < 4; ++level)
				{
					CHECK(std::count_if(spires.begin(), spires.end(), [&](const Placement& p) { return Near(p.Position.X, spot.X * TileMeters) && Near(p.Position.Y, spot.Y * TileMeters) && Near(p.Position.Z, roof + level * 4.0 + 2.0); }) == 1);
				}
				CHECK(Near(plan.HeightMeters, roof + 16.0));
			}
			if (crown.Spires.empty())
			{
				CHECK(Near(plan.HeightMeters, bare.HeightMeters));
				continue;
			}
			Catalog locked = catalog;
			for (std::size_t style = 0; style < Styles().size(); ++style)
			{
				locked.Unlocked[SlotOf(style, Part::Spire)] = false;
			}
			const Plan without = Make(request, locked);
			CHECK(StateOf(without, Decor::Spires) == DecorState::Locked && Of(without, Part::Spire).empty());
			CHECK(StateOf(without, Decor::Piers) == DecorState::Placed && StateOf(without, Decor::Lights) == DecorState::Placed);
			CHECK(Near(without.HeightMeters, bare.HeightMeters));

			const int needed = static_cast<int>(spires.size());
			for (const Decor other : Decors)
			{
				Catalog shared = catalog;
				shared.Cost[SlotOf(0, Part::Spire)] = {{Contested, 1}};
				shared.Cost[SlotOf(0, PartOf(other))] = {{Contested, 1}};
				std::vector<ItemAmount> owned = Plenty();
				owned.push_back({Contested, Count(plan, PartOf(other)) + needed - 1});
				const Plan lacking = Make(request, shared, owned);
				CHECK(StateOf(lacking, Decor::Spires) == DecorState::Short && Of(lacking, Part::Spire).empty());
				CHECK(std::all_of(std::begin(Decors), std::end(Decors), [&](Decor decor) { return StateOf(lacking, decor) == DecorState::Placed; }));
				CHECK(Near(lacking.HeightMeters, bare.HeightMeters));
				++owned.back().Amount;
				CHECK(StateOf(Make(request, shared, owned), Decor::Spires) == DecorState::Placed);
			}
		}
	}
}

TEST_CASE("TC#427 외벽은 두 옆벽의 바깥에만 서고 꼭대기를 넘지 않는다")
{
	const auto check = [](Request request) {
		const Plan plain = Make(request);
		for (std::size_t facade = 1; facade < Facades().size(); ++facade)
		{
			request.Facade = facade;
			const Plan plan = Make(request);
			CHECK(StateOf(plan, Decor::Facade) == DecorState::Placed);
			CHECK(plan.Placements.size() == plain.Placements.size() && plan.Connections.size() == plain.Connections.size() && plan.LightWires.size() == plain.LightWires.size());
			CHECK(Facades()[facade].Reach > 0.0 && Facades()[facade].Reach <= 3.0);
			const std::vector<RoofColumn> columns = Shapes()[request.Shape].Columns(plan.WidthTiles);
			const double width = plan.WidthTiles * TileMeters;
			const double depth = plan.DepthTiles * TileMeters;
			for (const bool isRight : {false, true})
			{
				const double top = SideMeters(columns, isRight, EavesOf(plan));
				CHECK(Near(top, EavesOf(plan) + (isRight ? columns.back().Right : columns.front().Left)));
				std::map<int, std::pair<double, double>> spans;
				double furthest = 0.0;
				int count = 0;
				for (const BeamLine& beam : plan.Beams)
				{
					if ((beam.From.Y > width / 2.0) != isRight)
					{
						continue;
					}
					++count;
					CHECK(beam.Kind == Part::Brace && beam.Style == request.Style);
					const double length = std::hypot(beam.To.X - beam.From.X, beam.To.Y - beam.From.Y, beam.To.Z - beam.From.Z);
					CHECK(length > 0.5 && length <= 40.0 + 1e-6);
					// 빔의 끝은 방향에 수직인 면으로 잘린다.
					const auto halfOf = [&](double along) { return 0.5 * std::sqrt(std::max(0.0, 1.0 - along / length * (along / length))); };
					const double halfX = halfOf(beam.To.X - beam.From.X);
					const double halfY = halfOf(beam.To.Y - beam.From.Y);
					const double halfZ = halfOf(beam.To.Z - beam.From.Z);
					for (const Vector& end : {beam.From, beam.To})
					{
						const double out = isRight ? end.Y - width : -end.Y;
						CHECK(out - halfY >= 0.25 - 1e-6 && out + halfY <= Facades()[facade].Reach + 1e-6);
						CHECK(end.X - halfX >= -1e-6 && end.X + halfX <= depth + 1e-6);
						CHECK(end.Z - halfZ >= -1.0 - 1e-6 && end.Z + halfZ <= top + 1e-6);
						furthest = std::max(furthest, out + halfY);
						const double joint = std::round(end.X / TileMeters);
						if (std::abs(end.X - std::clamp(joint * TileMeters, 0.5, depth - 0.5)) < 1e-6)
						{
							auto& [low, high] = spans.try_emplace(static_cast<int>(joint), end.Z, end.Z).first->second;
							low = std::min(low, end.Z);
							high = std::max(high, end.Z);
						}
					}
				}
				CHECK(count > 0 && Near(furthest, Facades()[facade].Reach));
				CHECK(spans.size() == static_cast<std::size_t>(plan.DepthTiles) + 1);
				for (const auto& [joint, span] : spans)
				{
					CHECK(Near(span.first, -1.0) && span.second >= top - 0.5 - 1e-6);
				}
			}
		}
	};
	for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
	{
		for (std::size_t style = 0; style < Styles().size(); ++style)
		{
			for (const Product product : {Product::IronPlate, Product::ReinforcedPlate, Product::Computer})
			{
				for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
				{
					check(Ask(product, lines, style, shape));
				}
			}
		}
		for (int storeys = 2; storeys <= MaxStoreys; ++storeys)
		{
			Request request = Ask(Product::IronPlate, 3 * storeys, 0, shape);
			request.Storeys = storeys;
			check(request);
		}
		check(Ask(Product::NuclearPasta, 1, 0, shape));
		check(Ask(Product::Plastic, 2, 0, shape));
	}
}

TEST_CASE("TC#428 외벽만 빠지고 이유가 적힌다")
{
	constexpr std::size_t glass = 2;
	constexpr ItemId steel = 500;
	Request request = Ask(Product::IronPlate, 3, glass);
	request.Facade = 1;
	Catalog catalog = FullCatalog();
	catalog.BeamMetersPerCost = 4.0;
	catalog.Cost[SlotOf(glass, Part::Brace)] = {{steel, 2}};
	const auto checkDropped = [&](const Plan& plan, DecorState why) {
		CHECK(StateOf(plan, Decor::Facade) == why && plan.Beams.empty());
		for (const Decor decor : Decors)
		{
			CHECK(StateOf(plan, decor) == DecorState::Placed);
		}
	};

	std::vector<ItemAmount> owned = Plenty();
	owned.push_back({steel, 100000});
	const Plan whole = Make(request, catalog, owned);
	int units = 0;
	for (const BeamLine& beam : whole.Beams)
	{
		units += BeamUnits(std::hypot(beam.To.X - beam.From.X, beam.To.Y - beam.From.Y, beam.To.Z - beam.From.Z), 4.0);
	}
	CHECK(units > 0 && AmountOf(TotalCost(whole, catalog, 0), steel) == units * 2);
	CHECK(StateOf(Make(request, catalog, With(owned, steel, units * 2)), Decor::Facade) == DecorState::Placed);
	checkDropped(Make(request, catalog, With(owned, steel, units * 2 - 1)), DecorState::Short);
	checkDropped(Decorate(Bare(request, catalog, owned), request, catalog, owned, 0, {Decor::Facade}), DecorState::Blocked);

	catalog.Unlocked[SlotOf(glass, Part::Brace)] = false;
	const Plan replaced = Make(request, catalog, owned);
	CHECK(StateOf(replaced, Decor::Facade) == DecorState::Placed && replaced.Substituted == std::vector<Part>{Part::Brace});
	CHECK(std::all_of(replaced.Beams.begin(), replaced.Beams.end(), [](const BeamLine& beam) { return beam.Style == 0; }));
	catalog.Unlocked[SlotOf(0, Part::Brace)] = false;
	checkDropped(Make(request, catalog, owned), DecorState::Locked);

	request.WithBuilding = false;
	const Plan open = Make(request);
	CHECK(open.Beams.empty() && open.Decorations.empty());
}

namespace
{
constexpr double FloodPower = 6.0;
constexpr double OutletPort = 0.7;

std::size_t LitFacade()
{
	const std::vector<FacadeDefinition>& all = Facades();
	return static_cast<std::size_t>(std::find_if(all.begin(), all.end(), [](const FacadeDefinition& one) { return one.HasLights; }) - all.begin());
}

Catalog LitCatalog()
{
	Catalog catalog = FullCatalog();
	catalog.FloodlightMegawatts = FloodPower;
	return catalog;
}

std::vector<Request> LitRequests()
{
	std::vector<Request> requests;
	for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
	{
		for (const Product product : Products)
		{
			for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
			{
				for (int storeys = 1; storeys <= (lines == 3 ? MaxStoreysOf({product}) : 1); ++storeys)
				{
					Request request = Ask(product, lines * storeys, shape % Styles().size(), shape);
					request.Storeys = storeys;
					request.Facade = LitFacade();
					requests.push_back(request);
				}
			}
		}
	}
	return requests;
}

void CheckFloodWires(const Plan& plan, std::size_t before)
{
	const double width = plan.WidthTiles * TileMeters;
	std::map<std::pair<std::size_t, bool>, int> links;
	std::set<std::size_t> powered(plan.LightPoles.begin(), plan.LightPoles.end());
	for (const Connection& wire : plan.Connections)
	{
		if (wire.Kind == Part::PowerLine)
		{
			++links[{*wire.From.Placement, false}];
			++links[{*wire.To.Placement, false}];
		}
	}
	for (std::size_t index = 0; index < plan.LightWires.size(); ++index)
	{
		const Connection& wire = plan.LightWires[index];
		CHECK(powered.contains(*wire.From.Placement) && powered.insert(*wire.To.Placement).second);
		const auto isOutside = [&](const Endpoint& end) { return end.Position.Y < 0.0 || end.Position.Y > width; };
		CHECK(isOutside(wire.From) == isOutside(wire.To));
		for (const Endpoint& end : {wire.From, wire.To})
		{
			const Placement& part = plan.Placements[*end.Placement];
			const bool isOutlet = part.Kind == Part::WallOutlet;
			++links[{*end.Placement, isOutlet && isOutside(end)}];
			if (isOutlet)
			{
				CHECK(Near(std::abs(end.Position.Y - part.Position.Y), OutletPort) && Near(end.Position.X, part.Position.X) && Near(end.Position.Z, part.Position.Z));
			}
		}
		if (index < before || isOutside(wire.From))
		{
			continue;
		}
		for (int step = 0; step <= 40; ++step)
		{
			const double share = step / 40.0;
			const double y = wire.From.Position.Y + (wire.To.Position.Y - wire.From.Position.Y) * share;
			const double z = wire.From.Position.Z + (wire.To.Position.Z - wire.From.Position.Z) * share;
			const double x = wire.From.Position.X + (wire.To.Position.X - wire.From.Position.X) * share;
			CHECK(z < LowestRoof(plan, x - 0.1, x + 0.1, std::max(0.0, y - 0.1), std::min(width, y + 0.1)));
			for (const RoofOpening& hole : plan.Openings)
			{
				CHECK(std::hypot(x - (hole.X + 0.5) * TileMeters, y - hole.Chimney) > 2.0);
			}
		}
	}
	for (const auto& [end, count] : links)
	{
		const Part kind = plan.Placements[end.first].Kind;
		CHECK(count <= (kind == Part::PowerPole || kind == Part::WallOutlet ? 4 : kind == Part::CeilingLight || kind == Part::Floodlight ? 2 : 1));
	}
	const int external = links[{plan.ExternalPowerPole, false}];
	CHECK(external <= 3);
	for (std::size_t index = 0; index < plan.Placements.size(); ++index)
	{
		const Part kind = plan.Placements[index].Kind;
		CHECK((kind != Part::Floodlight && kind != Part::WallOutlet) || powered.contains(index));
	}
}
}

TEST_CASE("TC#433 처마 아래에만 옆벽을 비추는 조명이 두 칸마다 달린다")
{
	CHECK(LitFacade() < Facades().size());
	for (Request request : LitRequests())
	{
		const Plan plan = Make(request, LitCatalog());
		CHECK(StateOf(plan, Decor::Facade) == DecorState::Placed && StateOf(plan, Decor::Floodlights) == DecorState::Placed);
		const double width = plan.WidthTiles * TileMeters;
		const std::vector<RoofColumn> columns = Shapes()[request.Shape].Columns(plan.WidthTiles);
		for (const bool isRight : {false, true})
		{
			const double top = SideMeters(columns, isRight, EavesOf(plan));
			std::vector<double> spots;
			for (const Placement& light : Of(plan, Part::Floodlight))
			{
				if ((light.Position.Y > width / 2.0) != isRight)
				{
					continue;
				}
				spots.push_back(light.Position.X);
				CHECK(light.Facing == (isRight ? Direction::Right : Direction::Left));
				CHECK(Near(light.Position.Y, isRight ? width + 0.15 : -0.15));
				CHECK(light.Position.Z + 0.73 <= top - 1.0 + 1e-6 && light.Position.Z > 4.0);
			}
			std::sort(spots.begin(), spots.end());
			CHECK(spots.size() == static_cast<std::size_t>(plan.DepthTiles / 2));
			for (std::size_t index = 0; index < spots.size(); ++index)
			{
				CHECK(Near(spots[index], 12.0 + 16.0 * static_cast<double>(index)));
			}
		}
		const std::vector<Placement> outlets = Of(plan, Part::WallOutlet);
		CHECK(outlets.size() == 2 && Near(std::abs(outlets[0].Position.Y - outlets[1].Position.Y), width));
		for (const Placement& outlet : outlets)
		{
			CHECK(Near(outlet.Position.Y, outlet.Facing == Direction::Right ? width : 0.0));
			// 세로 빔과 조명을 피한다.
			CHECK(Near(std::fmod(outlet.Position.X, 16.0), 4.0) && outlet.Position.X < plan.DepthTiles * TileMeters);
		}
	}
	for (std::size_t facade = 0; facade < Facades().size(); ++facade)
	{
		Request request = Ask(Product::IronPlate, 3);
		request.Facade = facade;
		const Plan plan = Make(request, LitCatalog());
		CHECK((Count(plan, Part::Floodlight) > 0) == Facades()[facade].HasLights && StateOf(plan, Decor::Floodlights).has_value() == Facades()[facade].HasLights);
		CHECK((Count(plan, Part::WallOutlet) > 0) == Facades()[facade].HasLights);
	}
}

TEST_CASE("TC#434 외벽 조명은 콘센트를 지나 공장의 전력에 이어진다")
{
	Catalog dark = LitCatalog();
	dark.Unlocked[SlotOf(0, Part::CeilingLight)] = false;
	for (const Request& request : LitRequests())
	{
		for (const Catalog& catalog : {LitCatalog(), dark})
		{
			const Plan plan = Make(request, catalog);
			Catalog without = catalog;
			without.FloodlightMegawatts = 0.0;
			const Plan plain = Make(request, without);
			CHECK(StateOf(plain, Decor::Floodlights) == DecorState::Locked && Count(plain, Part::Floodlight) == 0);
			CHECK(Count(plan, Part::Floodlight) > 0 && Near(plan.MaxMegawatts, plain.MaxMegawatts + FloodPower * Count(plan, Part::Floodlight)));
			CHECK(plan.LightWires.size() == plain.LightWires.size() + 2 + static_cast<std::size_t>(Count(plan, Part::Floodlight)));
			CheckFloodWires(plan, plain.LightWires.size());
		}
	}
}

TEST_CASE("TC#435 외벽 조명만 빠지고 이유가 적힌다")
{
	constexpr ItemId lamp = 501;
	constexpr ItemId outlet = 502;
	Request request = Ask(Product::IronPlate, 3, 2);
	request.Facade = LitFacade();
	Catalog catalog = LitCatalog();
	catalog.Cost[SlotOf(0, Part::Floodlight)] = {{lamp, 5}};
	catalog.Cost[SlotOf(0, Part::WallOutlet)] = {{outlet, 1}};
	std::vector<ItemAmount> owned = Plenty();
	owned.push_back({lamp, 1000});
	owned.push_back({outlet, 1000});
	const Plan whole = Make(request, catalog, owned);
	const int lamps = Count(whole, Part::Floodlight) * 5;
	CHECK(lamps > 0 && AmountOf(TotalCost(whole, catalog, 0), lamp) == lamps && AmountOf(TotalCost(whole, catalog, 0), outlet) == 2);
	const auto checkDropped = [&](const Plan& plan, DecorState why) {
		CHECK(StateOf(plan, Decor::Floodlights) == why && Count(plan, Part::Floodlight) == 0 && Count(plan, Part::WallOutlet) == 0);
		CHECK(StateOf(plan, Decor::Facade) == DecorState::Placed && plan.Beams.size() == whole.Beams.size());
		CHECK(StateOf(plan, Decor::Lights) == DecorState::Placed && Count(plan, Part::CeilingLight) == Count(whole, Part::CeilingLight));
	};
	CHECK(StateOf(Make(request, catalog, With(owned, lamp, lamps)), Decor::Floodlights) == DecorState::Placed);
	checkDropped(Make(request, catalog, With(owned, lamp, lamps - 1)), DecorState::Short);
	checkDropped(Make(request, catalog, With(owned, outlet, 1)), DecorState::Short);
	checkDropped(Decorate(Bare(request, catalog, owned), request, catalog, owned, 0, {Decor::Floodlights}), DecorState::Blocked);
	for (const Part part : {Part::Floodlight, Part::WallOutlet})
	{
		Catalog locked = catalog;
		locked.Unlocked[SlotOf(0, part)] = false;
		checkDropped(Make(request, locked, owned), DecorState::Locked);
	}
	const Plan bare = Decorate(Bare(request, catalog, owned), request, catalog, owned, 0, {Decor::Facade});
	CHECK(StateOf(bare, Decor::Facade) == DecorState::Blocked && !StateOf(bare, Decor::Floodlights) && Count(bare, Part::Floodlight) == 0);
}

TEST_CASE("TC#429 외벽이 기본이면 옆면에 아무것도 없다")
{
	ForEveryBuilding([](const Plan& plan, std::size_t, std::size_t) { CHECK(plan.Beams.empty() && !StateOf(plan, Decor::Facade)); });
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}

TEST_CASE("TC#144 앞뒤 기둥은 옆벽에 닿지 않고 좌우 대칭이다")
{
	const auto check = [](const Plan& plan) {
		constexpr double wallInside = 0.25;
		const double width = plan.WidthTiles * TileMeters;
		double left = width;
		double right = 0.0;
		for (const Placement& pier : Of(plan, Part::Pier))
		{
			const Box box = *DecorBox(pier);
			CHECK(box.MinY >= wallInside + 0.25 - 1e-6);
			CHECK(box.MaxY <= width - wallInside - 0.25 + 1e-6);
			left = std::min(left, box.MinY);
			right = std::max(right, box.MaxY);
		}
		CHECK(Near(left, width - right));
	};
	ForEveryBuilding([&](const Plan& plan, std::size_t, std::size_t) { check(plan); });
	ForEveryStorey([&](const Plan&, const Plan& plan) { check(plan); });
}

TEST_CASE("TC#145 입구 지붕은 옆벽에 닿지 않고 입구 칸을 덮는다")
{
	const auto check = [](const Plan& plan) {
		constexpr double wallInside = 0.25;
		const double width = plan.WidthTiles * TileMeters;
		for (const Placement& canopy : Of(plan, Part::Canopy))
		{
			const Box box = *DecorBox(canopy);
			CHECK(box.MinY >= wallInside + 0.25 - 1e-6);
			CHECK(box.MaxY <= width - wallInside - 0.25 + 1e-6);
			CHECK(box.MinY <= width - TileMeters + 1e-6);
		}
	};
	ForEveryBuilding([&](const Plan& plan, std::size_t, std::size_t) { check(plan); });
	ForEveryStorey([&](const Plan&, const Plan& plan) { check(plan); });
}
