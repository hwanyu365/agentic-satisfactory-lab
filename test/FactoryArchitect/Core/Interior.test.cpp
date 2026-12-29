#include "Decoration.h"
#include "GameRecipes.h"
#include "Interior.h"
#include "PlanChecks.h"
#include "RecipeChoice.h"
#include "TestRunner.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <optional>

using namespace FactoryArchitect;
using PlanChecks::Clash;
using PlanChecks::Solid;
using TestRunner::Near;

namespace
{
constexpr ItemId Common = 1;
constexpr ItemId Base = 100;
constexpr std::size_t Plain = 0;
constexpr std::size_t Aisle = 1;
const Part Parts[] = {Part::AisleFloor, Part::AisleRail, Part::Catwalk, Part::CatwalkTurn, Part::CatwalkStairs};
const Decor Decors[] = {Decor::AisleFloor, Decor::AisleRails, Decor::Gallery};
const Product Generators[] = {Product::CoalPower, Product::FuelPower, Product::NuclearPower, Product::BiomassPower};

ItemId ItemOf(Part part) { return Base + static_cast<ItemId>(part); }

// 내부의 부품마다 자기만의 재료를 쓴다.
Catalog FullCatalog()
{
	Catalog catalog = PlanChecks::FullCatalog();
	for (std::vector<ItemAmount>& cost : catalog.Cost)
	{
		cost = {{Common, 1}};
	}
	for (const Part part : Parts)
	{
		catalog.Cost[SlotOf(0, part)] = {{ItemOf(part), 1}};
	}
	return catalog;
}

std::vector<ItemAmount> Plenty(std::optional<Part> without = std::nullopt)
{
	std::vector<ItemAmount> items = {{Common, 1000000}};
	for (const Part part : Parts)
	{
		items.push_back({ItemOf(part), part == without ? 0 : 100000});
	}
	return items;
}

Plan Make(Request request, std::size_t interior, const Catalog& catalog = FullCatalog(), const std::vector<ItemAmount>& owned = Plenty())
{
	request.Interior = interior;
	const PlanResult result = MakePlan(request, catalog, owned);
	CHECK(std::holds_alternative<Plan>(result));
	return std::holds_alternative<Plan>(result) ? Decorate(std::get<Plan>(result), request, catalog, owned, 0) : Plan{};
}

Request Ask(Product product, int lines, int storeys = 1)
{
	Request request{product, LineRateOf({product}, FullCatalog()).value() * lines * storeys, true};
	request.Storeys = storeys;
	return request;
}

void ForEveryRequest(int fromStoreys, int toStoreys, const std::function<void(const Request&)>& check)
{
	std::vector<Product> products = PlanChecks::AllFactoryProducts();
	products.insert(products.end(), std::begin(Generators), std::end(Generators));
	for (const Product product : products)
	{
		for (int storeys = fromStoreys; storeys <= std::min(toStoreys, MaxStoreysOf({product})); ++storeys)
		{
			for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
			{
				check(Ask(product, lines, storeys));
			}
		}
	}
}

std::vector<Placement> Of(const Plan& plan, Part part)
{
	std::vector<Placement> found;
	std::copy_if(plan.Placements.begin(), plan.Placements.end(), std::back_inserter(found), [&](const Placement& p) { return p.Kind == part; });
	return found;
}

int Count(const Plan& plan, Part part) { return static_cast<int>(Of(plan, part).size()); }

std::optional<DecorState> StateOf(const Plan& plan, Decor decor)
{
	const auto found = std::find_if(plan.Decorations.begin(), plan.Decorations.end(), [&](const DecorResult& one) { return one.Kind == decor; });
	return found == plan.Decorations.end() ? std::nullopt : std::optional<DecorState>(found->State);
}

bool IsInterior(Part part) { return std::find(std::begin(Parts), std::end(Parts), part) != std::end(Parts); }

bool SamePlace(const Placement& a, const Placement& b) { return Near(a.Position.X, b.Position.X) && Near(a.Position.Y, b.Position.Y) && Near(a.Position.Z, b.Position.Z) && a.Facing == b.Facing; }

bool SameEnd(const Endpoint& a, const Endpoint& b) { return a.Placement == b.Placement && Near(a.Position.X, b.Position.X) && Near(a.Position.Y, b.Position.Y) && Near(a.Position.Z, b.Position.Z); }

double WidthOf(const Plan& plan) { return plan.WidthTiles * TileMeters; }
double DepthOf(const Plan& plan) { return plan.DepthTiles * TileMeters; }

// 게임에서 잰 부품의 몸체.
Solid BoxOf(const Placement& p)
{
	const auto around = [&](double halfX, double halfY, double down, double up) {
		return Solid{p.Position.X - halfX, p.Position.X + halfX, p.Position.Y - halfY, p.Position.Y + halfY, p.Position.Z - down, p.Position.Z + up};
	};
	const bool isAlongX = p.Facing == Direction::Left || p.Facing == Direction::Right;
	switch (p.Kind)
	{
	case Part::AisleRail: return around(isAlongX ? 2.0 : 0.12, isAlongX ? 0.12 : 2.0, 0.0, 1.16);
	case Part::CatwalkStairs: return around(2.1, 2.0, 0.0, 4.93);
	default: return around(2.0, 2.0, 0.36, 1.1);
	}
}

Solid Between(const Vector& a, const Vector& b, double half)
{
	return {std::min(a.X, b.X) - half, std::max(a.X, b.X) + half, std::min(a.Y, b.Y) - half, std::max(a.Y, b.Y) + half, std::min(a.Z, b.Z) - half, std::max(a.Z, b.Z) + half};
}

std::vector<Solid> ObstaclesOf(const Plan& plan)
{
	std::vector<Solid> solids;
	for (const Placement& p : plan.Placements)
	{
		if (const std::optional<Solid> solid = PlanChecks::SolidOf(p))
		{
			solids.push_back(*solid);
		}
		else if (p.Kind == Part::BiomassGenerator)
		{
			solids.push_back({p.Position.X - 4.0, p.Position.X + 4.0, p.Position.Y - 4.0, p.Position.Y + 4.0, 0.0, 10.0});
		}
		else if (Generates(p.Kind))
		{
			solids.push_back({0.0, DepthOf(plan), p.Position.Y - 4.0, p.Position.Y + 4.0, 0.0, 40.0});
		}
		else if (p.Kind == Part::Pier)
		{
			solids.push_back({p.Position.X - 1.0, p.Position.X + 1.0, p.Position.Y - 1.0, p.Position.Y + 1.0, p.Position.Z - 2.0, p.Position.Z + 2.0});
		}
		else if (p.Kind == Part::CeilingLight)
		{
			solids.push_back({p.Position.X - 5.5, p.Position.X + 5.5, p.Position.Y - 6.5, p.Position.Y + 6.5, p.Position.Z - 0.85, p.Position.Z});
		}
	}
	for (const Connection& link : plan.Connections)
	{
		solids.push_back(Between(link.From.Position, link.To.Position, link.Kind == Part::Belt ? 1.0 : link.Kind == Part::Pipe ? 0.7 : 0.05));
	}
	for (const Connection& wire : plan.LightWires)
	{
		solids.push_back(Between(wire.From.Position, wire.To.Position, 0.05));
	}
	return solids;
}
}

TEST_CASE("TC#516 1층 건물의 문이 있는 칸 줄이 통로가 되고 2층 통로가 뒷벽까지 이어진다")
{
	CHECK(Interiors().size() == 2 && !Interiors()[Plain].HasAisle && Interiors()[Aisle].HasAisle);
	ForEveryRequest(1, 1, [](const Request& request) {
		const Plan plain = Make(request, Plain);
		const Plan plan = Make(request, Aisle);
		const double width = WidthOf(plan);
		CHECK(plan.WidthTiles == plain.WidthTiles && plan.DepthTiles == plain.DepthTiles && Near(plan.HeightMeters, plain.HeightMeters) && Near(plan.MaxPerMinute, plain.MaxPerMinute) && Near(plan.MaxMegawatts, plain.MaxMegawatts));
		CHECK(plan.Placements.size() > plain.Placements.size());
		for (std::size_t index = 0; index < plain.Placements.size(); ++index)
		{
			const Placement& before = plain.Placements[index];
			const Placement& after = plan.Placements[index];
			const bool isAisle = before.Kind == Part::Floor && before.Position.Y > width - TileMeters;
			CHECK(after.Kind == (isAisle ? Part::AisleFloor : before.Kind) && SamePlace(before, after));
		}
		CHECK(Count(plan, Part::AisleFloor) == plan.DepthTiles);
		CHECK(plan.Connections.size() == plain.Connections.size());
		for (std::size_t index = 0; index < plain.Connections.size(); ++index)
		{
			CHECK(SameEnd(plan.Connections[index].From, plain.Connections[index].From) && SameEnd(plan.Connections[index].To, plain.Connections[index].To));
		}
		CHECK(StateOf(plan, Decor::AisleFloor) == DecorState::Placed && StateOf(plan, Decor::AisleRails) == DecorState::Placed);
		CHECK(std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::AisleRail && Near(p.Position.Z, 0.0) && p.Position.Y < width - 4.25; }));
		if (Count(plan, Part::QuantumEncoder) > 0)
		{
			CHECK(!StateOf(plan, Decor::Gallery) && Count(plan, Part::CatwalkStairs) + Count(plan, Part::Catwalk) + Count(plan, Part::CatwalkTurn) == 0);
			return;
		}
		CHECK(StateOf(plan, Decor::Gallery) == DecorState::Placed);

		const std::vector<Placement> stairs = Of(plan, Part::CatwalkStairs);
		CHECK(stairs.size() == 1 && Near(stairs.front().Position.Z, 0.0) && stairs.front().Facing == Direction::Back);
		std::vector<Placement> walks = Of(plan, Part::Catwalk);
		const std::vector<Placement> turns = Of(plan, Part::CatwalkTurn);
		walks.insert(walks.end(), turns.begin(), turns.end());
		CHECK(std::all_of(walks.begin(), walks.end(), [](const Placement& p) { return Near(p.Position.Z, 4.0); }));
		double reached = stairs.front().Position.X + 2.0;
		for (bool grows = true; grows;)
		{
			grows = false;
			for (const Placement& walk : walks)
			{
				if (Near(walk.Position.Y, stairs.front().Position.Y) && walk.Position.X - 2.0 <= reached + 1e-6 && walk.Position.X + 2.0 > reached + 1e-6)
				{
					reached = walk.Position.X + 2.0;
					grows = true;
				}
			}
		}
		CHECK(Near(reached, DepthOf(plan) - 1.0));
	});
}

TEST_CASE("TC#517 내부의 부품은 설비, 연결, 조명, 벽, 문과 겹치지 않는다")
{
	ForEveryRequest(1, MaxStoreys, [](const Request& request) {
		const Plan plan = Make(request, Aisle);
		const std::vector<Solid> obstacles = ObstaclesOf(plan);
		for (const Placement& part : plan.Placements)
		{
			if (!IsInterior(part.Kind) || part.Kind == Part::AisleFloor)
			{
				continue;
			}
			const Solid box = BoxOf(part);
			CHECK(box.MinX >= -1e-6 && box.MaxX <= DepthOf(plan) - 0.25 + 1e-6);
			CHECK(box.MinY >= 0.25 - 1e-6 && box.MaxY <= WidthOf(plan) - 0.25 + 1e-6);
			CHECK(part.Kind == Part::AisleRail || box.MinX >= 2.9 - 1e-6);
			for (const Solid& obstacle : obstacles)
			{
				CHECK(!Clash(box, obstacle));
			}
		}
	});
}

TEST_CASE("TC#518 뒷벽 앞이 비어 있을 때만 2층 통로가 뒷벽을 따라 꺾인다")
{
	const Plan open = Make(Ask(Product::IronPlate, 2), Aisle);
	const std::vector<Placement> turns = Of(open, Part::CatwalkTurn);
	CHECK(turns.size() == 1);
	const double back = DepthOf(open) - 3.0;
	double left = turns.front().Position.Y;
	for (const Placement& walk : Of(open, Part::Catwalk))
	{
		if (Near(walk.Position.X, back))
		{
			CHECK(walk.Facing == Direction::Right);
			left = std::min(left, walk.Position.Y);
		}
	}
	CHECK(left < 2.25 + 4.0 + 1e-6);
	const std::vector<Placement> rails = Of(open, Part::AisleRail);
	CHECK(std::count_if(rails.begin(), rails.end(), [&](const Placement& rail) { return Near(rail.Position.Z, 4.0) && Near(rail.Position.X, back) && Near(rail.Position.Y, left - 1.85) && rail.Facing == Direction::Right; }) == 1);
	for (const Product product : {Product::CoalPower, Product::NuclearPower})
	{
		const Plan closed = Make(Ask(product, 1), Aisle);
		CHECK(Count(closed, Part::CatwalkTurn) == 0 && Count(closed, Part::Catwalk) > 0);
		CHECK(StateOf(closed, Decor::Gallery) == DecorState::Placed);
	}
}

TEST_CASE("TC#519 여러 층 건물은 비탈 칸 줄이 통로가 되고 비탈 구멍의 옆에 난간이 선다")
{
	int seen = 0;
	ForEveryRequest(2, MaxStoreys, [&](const Request& request) {
		const Plan plan = Make(request, Aisle);
		++seen;
		const double aisle = WidthOf(plan) - TileMeters;
		for (const Part part : {Part::Floor, Part::AisleFloor})
		{
			const std::vector<Placement> floors = Of(plan, part);
			CHECK(!floors.empty() && std::all_of(floors.begin(), floors.end(), [&](const Placement& p) { return (p.Position.Y > aisle) == (part == Part::AisleFloor); }));
		}
		CHECK(Count(plan, Part::CatwalkStairs) + Count(plan, Part::Catwalk) + Count(plan, Part::CatwalkTurn) == 0);
		CHECK(!StateOf(plan, Decor::Gallery));
		double top = 0.0;
		for (const Placement& ramp : Of(plan, Part::Ramp))
		{
			top = std::max(top, ramp.Position.X + 4.0);
		}
		const std::vector<Placement> rails = Of(plan, Part::AisleRail);
		CHECK(static_cast<int>(rails.size()) == 4 * (plan.Storeys - 1) + 2);
		for (int storey = 1; storey < plan.Storeys; ++storey)
		{
			const double z = storey * plan.StoreyMeters;
			for (const double x : {top - 14.0, top - 10.0, top - 6.0, top - 2.0})
			{
				CHECK(std::any_of(rails.begin(), rails.end(), [&](const Placement& rail) { return Near(rail.Position.X, x) && Near(rail.Position.Z, z) && rail.Facing == Direction::Right && rail.Position.Y < aisle && rail.Position.Y > aisle - 0.5; }));
			}
			const auto across = std::count_if(rails.begin(), rails.end(), [&](const Placement& rail) { return rail.Facing == Direction::Front && Near(rail.Position.Z, z); });
			CHECK(across == (storey + 1 == plan.Storeys ? 2 : 0));
		}
		CHECK(std::none_of(rails.begin(), rails.end(), [&](const Placement& rail) { return rail.Position.X > top; }));
	});
	CHECK(seen > 0);
}

TEST_CASE("TC#520 기본을 고르거나 건물 없이 지으면 내부의 부품도 결과도 없다")
{
	Request open = Ask(Product::IronPlate, 1);
	open.WithBuilding = false;
	for (const Plan& plan : {Make(Ask(Product::IronPlate, 2), Plain), Make(Ask(Product::IronPlate, 1, 2), Plain), Make(open, Aisle)})
	{
		CHECK(!plan.Placements.empty());
		CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return IsInterior(p.Kind); }));
		for (const Decor decor : Decors)
		{
			CHECK(!StateOf(plan, decor));
		}
	}
}

TEST_CASE("TC#521 해제하지 않았거나 재료가 모자란 부품이 드는 것만 빠진다")
{
	const auto needs = [](Decor decor, Part part) { return decor == Decor::AisleFloor ? part == Part::AisleFloor : decor == Decor::AisleRails ? part == Part::AisleRail : part != Part::AisleFloor; };
	for (const Part part : Parts)
	{
		Catalog locked = FullCatalog();
		locked.Unlocked[SlotOf(0, part)] = false;
		const Request request = Ask(Product::IronPlate, 2);
		const Plan without = Make(request, Aisle, locked);
		const Plan poor = Make(request, Aisle, FullCatalog(), Plenty(part));
		for (const Decor decor : Decors)
		{
			CHECK(StateOf(without, decor) == (needs(decor, part) ? DecorState::Locked : DecorState::Placed));
			CHECK(StateOf(poor, decor) == (needs(decor, part) ? DecorState::Short : DecorState::Placed));
		}
		CHECK(Count(without, part) == 0 && Count(poor, part) == 0);
		const auto tiles = static_cast<int>(poor.WidthTiles * poor.DepthTiles);
		CHECK(Count(poor, Part::Floor) + Count(poor, Part::AisleFloor) == tiles && Count(without, Part::Floor) + Count(without, Part::AisleFloor) == tiles);
	}
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
