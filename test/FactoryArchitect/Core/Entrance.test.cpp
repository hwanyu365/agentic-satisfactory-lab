#include "Decoration.h"
#include "Entrance.h"
#include "Facade.h"
#include "GameRecipes.h"
#include "PlanChecks.h"
#include "RecipeChoice.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <optional>

using namespace FactoryArchitect;
using PlanChecks::Clash;
using PlanChecks::Solid;
using TestRunner::Near;

namespace
{
constexpr ItemId Common = 5000;
constexpr ItemId Base = 6000;
constexpr ItemId Fuels = 10000;
constexpr std::size_t Plain = 0;
constexpr std::size_t Forecourt = 1;
const Part Parts[] = {Part::ForecourtFloor, Part::Gate, Part::Container, Part::InletSign, Part::OutletSign};
const Decor Decors[] = {Decor::Gate, Decor::Containers, Decor::PortSigns};

ItemId ItemOf(Part part) { return Base + static_cast<ItemId>(part); }

// 입구의 부품마다 자기만의 재료를 쓴다.
Catalog EntranceCatalog()
{
	Catalog catalog = PlanChecks::GameCatalog();
	for (std::vector<ItemAmount>& cost : catalog.Cost)
	{
		cost = {{Common, 1}};
	}
	for (const Part part : Parts)
	{
		catalog.Cost[SlotOf(0, part)] = {{ItemOf(part), 1}};
	}
	catalog.FloodlightMegawatts = 6.0;
	for (std::size_t recipe = 0; recipe < RecipeCount; ++recipe)
	{
		if (RecipeItems& items = catalog.Items[recipe]; items.Out == NoItem)
		{
			const ItemId first = Fuels + static_cast<ItemId>(recipe) * 3;
			items = {{first, first + 1, NoItem, NoItem}, NoItem, first + 2};
		}
	}
	return catalog;
}

const Catalog& Full()
{
	static const Catalog catalog = EntranceCatalog();
	return catalog;
}

std::vector<ItemAmount> Plenty(std::optional<Part> without = std::nullopt)
{
	std::vector<ItemAmount> items = {{Common, 100000000}};
	for (const Part part : Parts)
	{
		items.push_back({ItemOf(part), part == without ? 0 : 100000});
	}
	return items;
}

Plan Make(Request request, std::size_t entrance, const Catalog& catalog = Full(), const std::vector<ItemAmount>& owned = Plenty())
{
	request.Entrance = entrance;
	const PlanResult result = MakePlan(request, catalog, owned);
	CHECK(std::holds_alternative<Plan>(result));
	return std::holds_alternative<Plan>(result) ? Decorate(std::get<Plan>(result), request, catalog, owned, 0) : Plan{};
}

Request Ask(Product product, int lines, int storeys = 1)
{
	Request request{product, LineRateOf({product}, Full()).value() * lines * storeys, true};
	request.Storeys = storeys;
	return request;
}

void ForEveryRequest(const std::function<void(const Request&)>& check)
{
	for (const Product product : PlanChecks::CountedProducts())
	{
		for (int storeys = 1; storeys <= MaxStoreysOf({product}); ++storeys)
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

bool IsEntrance(Part part) { return std::find(std::begin(Parts), std::end(Parts), part) != std::end(Parts); }
bool SameSpot(const Vector& a, const Vector& b) { return Near(a.X, b.X) && Near(a.Y, b.Y) && Near(a.Z, b.Z); }
double WidthOf(const Plan& plan) { return plan.WidthTiles * TileMeters; }
double DepthOf(const Plan& plan) { return plan.DepthTiles * TileMeters; }
bool StoresItems(Product product) { return product == Product::SmallStorage || product == Product::LargeStorage; }

Solid Between(const Vector& a, const Vector& b, double half)
{
	return {std::min(a.X, b.X) - half, std::max(a.X, b.X) + half, std::min(a.Y, b.Y) - half, std::max(a.Y, b.Y) + half, std::min(a.Z, b.Z) - half, std::max(a.Z, b.Z) + half};
}

Solid Around(const Placement& p, double halfX, double halfY, double down, double up) { return {p.Position.X - halfX, p.Position.X + halfX, p.Position.Y - halfY, p.Position.Y + halfY, p.Position.Z - down, p.Position.Z + up}; }

// 게임 자료에 적힌 몸체.
std::optional<Solid> BodyOf(const Placement& p)
{
	switch (p.Kind)
	{
	case Part::Gate: return Around(p, 0.25, 4.0, 0.0, 4.0);
	case Part::Container: return Around(p, 5.5, 2.5, 0.0, 4.0);
	case Part::InletSign:
	case Part::OutletSign: return Around(p, 0.09, 1.0, 0.25, 0.25);
	case Part::Pier: return Around(p, 1.0, 1.0, 2.0, 2.0);
	case Part::Canopy: return Around(p, 4.0, 4.0, 0.25, 0.25);
	case Part::Sign: return Around(p, 0.09, 1.0, 1.5, 1.5);
	case Part::Floodlight: return Solid{p.Position.X - 2.0, p.Position.X + 2.0, std::min(p.Position.Y, p.Position.Y + (p.Facing == Direction::Left ? -5.2 : 5.2)), std::max(p.Position.Y, p.Position.Y + (p.Facing == Direction::Left ? -5.2 : 5.2)), p.Position.Z - 1.0, p.Position.Z + 0.75};
	case Part::WallOutlet: return Around(p, 0.5, 0.7, 0.5, 0.5);
	case Part::AisleRail:
	case Part::Catwalk:
	case Part::CatwalkTurn:
	case Part::CatwalkStairs: return Around(p, 2.1, 2.0, 0.36, 4.93);
	default: return PlanChecks::SolidOf(p);
	}
}
}

TEST_CASE("TC#525 앞면 전체에 앞마당이 깔리고 문 자리에 자동문이, 문 옆 모퉁이에 컨테이너가 있다")
{
	CHECK(Entrances().size() == 2 && !Entrances()[Plain].HasForecourt && Entrances()[Forecourt].HasForecourt);
	ForEveryRequest([](const Request& request) {
		const Plan plain = Make(request, Plain);
		const Plan plan = Make(request, Forecourt);
		const double width = WidthOf(plan);
		CHECK(Near(plain.ForecourtMeters, 0.0) && Near(plan.ForecourtMeters, 8.0));
		CHECK(plan.WidthTiles == plain.WidthTiles && plan.DepthTiles == plain.DepthTiles && Near(plan.HeightMeters, plain.HeightMeters) && Near(plan.MaxPerMinute, plain.MaxPerMinute) && Near(plan.MaxMegawatts, plain.MaxMegawatts));
		CHECK(plan.Connections.size() == plain.Connections.size() && plan.ExternalPowerPole == plain.ExternalPowerPole);
		for (std::size_t index = 0; index < plain.Connections.size(); ++index)
		{
			const Connection& before = plain.Connections[index];
			const Connection& after = plan.Connections[index];
			CHECK(before.From.Placement == after.From.Placement && before.To.Placement == after.To.Placement && SameSpot(before.From.Position, after.From.Position) && SameSpot(before.To.Position, after.To.Position));
		}
		std::vector<Placement> rest;
		std::copy_if(plan.Placements.begin(), plan.Placements.end(), std::back_inserter(rest), [&](const Placement& p) { return !IsEntrance(p.Kind); });
		const auto isLintel = [&](const Placement& p) { return p.Kind == Part::Wall && p.Facing == Direction::Front && SameSpot(p.Position, {0.0, width - 4.0, 4.0}); };
		CHECK(std::count_if(rest.begin(), rest.end(), isLintel) == 1 && std::none_of(plain.Placements.begin(), plain.Placements.end(), isLintel));
		std::erase_if(rest, isLintel);
		CHECK(std::equal(rest.begin(), rest.end(), plain.Placements.begin(), plain.Placements.end(), [](const Placement& a, const Placement& b) { return a.Kind == b.Kind && a.Facing == b.Facing && a.Recipe == b.Recipe && SameSpot(a.Position, b.Position); }));

		const std::vector<Placement> floors = Of(plan, Part::ForecourtFloor);
		CHECK(static_cast<int>(floors.size()) == plan.WidthTiles + 2);
		const auto isPaved = [&](double x, double y) { return std::any_of(floors.begin(), floors.end(), [&](const Placement& p) { return SameSpot(p.Position, {x, y, 0.0}); }); };
		for (int tile = 0; tile <= plan.WidthTiles; ++tile)
		{
			CHECK(isPaved(-4.0, tile * 8.0 + 4.0));
		}
		CHECK(isPaved(4.0, width + 4.0));
		const std::vector<Placement> gates = Of(plan, Part::Gate);
		CHECK(gates.size() == 1 && SameSpot(gates.front().Position, {0.0, width - 4.0, 0.0}) && gates.front().Facing == Direction::Front);
		const std::vector<Placement> containers = Of(plan, Part::Container);
		CHECK(containers.size() == 2 && Near(containers[0].Position.Z, 0.0) && Near(containers[1].Position.Z, 4.0));
		for (const Placement& container : containers)
		{
			const Solid body = *BodyOf(container);
			CHECK(body.MinX >= -8.0 && body.MaxX <= 8.0 && body.MinY >= width && body.MaxY <= width + 8.0);
		}
		CHECK(StateOf(plan, Decor::Gate) == DecorState::Placed && StateOf(plan, Decor::Containers) == DecorState::Placed);
	});
}

TEST_CASE("TC#543 컨테이너의 자리를 보는 범위에 컨테이너가 모두 들어간다")
{
	// 게임에서 잰 폭.
	constexpr double RealHalf = 3.0;
	ForEveryRequest([](const Request& request) {
		const Plan plan = Make(request, Forecourt);
		for (const Placement& container : Of(plan, Part::Container))
		{
			CHECK(container.Position.Y - RealHalf >= WidthOf(plan) && container.Position.Y + RealHalf <= WidthOf(plan) + ContainerReachMeters);
		}
	});
}

TEST_CASE("TC#526 입구의 부품은 벨트, 파이프, 기둥, 외벽, 조명과 겹치지 않는다")
{
	int turn = 0;
	ForEveryRequest([&](Request request) {
		request.Facade = static_cast<std::size_t>(turn) % Facades().size();
		request.Shape = static_cast<std::size_t>(turn) % Shapes().size();
		request.Interior = static_cast<std::size_t>(turn++) % 2;
		const Plan plan = Make(request, Forecourt);
		std::vector<Solid> others;
		std::vector<Solid> piers;
		std::vector<Solid> mine;
		std::optional<Solid> gate;
		for (const Placement& part : plan.Placements)
		{
			const std::optional<Solid> body = BodyOf(part);
			if (body && part.Kind == Part::Pier)
			{
				piers.push_back(*body);
			}
			// 문은 벽 한 칸이라 벽의 이음매에 서는 기둥과 맞물린다.
			else if (body && part.Kind == Part::Gate)
			{
				gate = body;
			}
			else if (body)
			{
				(IsEntrance(part.Kind) ? mine : others).push_back(*body);
			}
		}
		for (const Connection& link : plan.Connections)
		{
			// 비스듬한 파이프는 잘게 나눠 본다.
			constexpr int Pieces = 40;
			const auto at = [&](int piece) {
				const double share = static_cast<double>(piece) / Pieces;
				const Vector& a = link.From.Position;
				const Vector& b = link.To.Position;
				return Vector{a.X + (b.X - a.X) * share, a.Y + (b.Y - a.Y) * share, a.Z + (b.Z - a.Z) * share};
			};
			for (int piece = 0; piece < Pieces; ++piece)
			{
				others.push_back(Between(at(piece), at(piece + 1), link.Kind == Part::Belt ? 1.0 : link.Kind == Part::Pipe ? 0.7 : 0.05));
			}
		}
		for (const Connection& wire : plan.LightWires)
		{
			others.push_back(Between(wire.From.Position, wire.To.Position, 0.05));
		}
		for (const BeamLine& beam : plan.Beams)
		{
			others.push_back(Between(beam.From, beam.To, 0.5));
		}
		CHECK(mine.size() >= 2 && gate);
		const Solid way{-1.0, 1.0, WidthOf(plan) - 6.9, WidthOf(plan) - 2.6, 0.0, 4.0};
		for (const std::vector<Solid>* solids : {&piers, &others, &mine})
		{
			CHECK(std::none_of(solids->begin(), solids->end(), [&](const Solid& other) { return Clash(way, other) || (solids != &piers && Clash(*gate, other)); }));
		}
		others.insert(others.end(), piers.begin(), piers.end());
		for (std::size_t index = 0; index < mine.size(); ++index)
		{
			CHECK(std::none_of(others.begin(), others.end(), [&](const Solid& other) { return Clash(mine[index], other); }));
			CHECK(std::none_of(mine.begin() + static_cast<std::ptrdiff_t>(index) + 1, mine.end(), [&](const Solid& other) { return Clash(mine[index], other); }));
		}
	});
	CHECK(turn > 1000);
}

TEST_CASE("TC#527 드나드는 자리마다 그 자리의 품목을 보이는 간판이 있다")
{
	std::size_t inlets = 0;
	std::size_t outlets = 0;
	ForEveryRequest([&](const Request& request) {
		const Plan plan = Make(request, Forecourt);
		std::vector<Placement> signs = Of(plan, Part::InletSign);
		const std::vector<Placement> out = Of(plan, Part::OutletSign);
		signs.insert(signs.end(), out.begin(), out.end());
		if (StoresItems(request.Item))
		{
			CHECK(signs.empty() && !StateOf(plan, Decor::PortSigns));
			return;
		}
		CHECK(StateOf(plan, Decor::PortSigns) == DecorState::Placed);
		std::size_t ends = 0;
		const RecipeItems& made = Full().Items[static_cast<std::size_t>(RecipeOf(request))];
		for (const Connection& link : plan.Connections)
		{
			const bool isInlet = !link.From.Placement;
			if (link.Kind == Part::PowerLine || (!isInlet && link.To.Placement))
			{
				continue;
			}
			++ends;
			const Vector& port = isInlet ? link.From.Position : link.To.Position;
			const bool isFront = port.X < 0.0;
			const auto sign = std::find_if(signs.begin(), signs.end(), [&](const Placement& p) { return Near(p.Position.Y, port.Y) && (p.Position.X < 0.0) == isFront; });
			CHECK(sign != signs.end());
			if (sign == signs.end())
			{
				continue;
			}
			CHECK(sign->Kind == (isInlet ? Part::InletSign : Part::OutletSign) && sign->Facing == (isFront ? Direction::Front : Direction::Back));
			CHECK(sign->Position.Z > port.Z && Near(isFront ? -sign->Position.X : sign->Position.X - DepthOf(plan), 0.35));
			if (!isInlet)
			{
				++outlets;
				const bool isMain = !isFront && (link.Kind == Part::Pipe) == MakesFluid(request.Item);
				CHECK(sign->Shows == (isMain ? made.Out : made.Byproduct) && sign->Shows != NoItem);
				continue;
			}
			++inlets;
			std::size_t at = *link.To.Placement;
			while (!PlanChecks::IsMachine(plan.Placements[at].Kind) && !Generates(plan.Placements[at].Kind))
			{
				const auto next = std::find_if(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& c) { return c.Kind == link.Kind && c.From.Placement == at && c.To.Placement; });
				CHECK(next != plan.Connections.end());
				if (next == plan.Connections.end())
				{
					return;
				}
				at = *next->To.Placement;
			}
			const RecipeItems& eaten = Full().Items[static_cast<std::size_t>(*plan.Placements[at].Recipe)];
			CHECK(sign->Shows != NoItem && std::find(eaten.In.begin(), eaten.In.end(), sign->Shows) != eaten.In.end());
		}
		CHECK(signs.size() == ends);
	});
	CHECK(inlets > 1000 && outlets > 1000);
}

TEST_CASE("TC#528 기본을 고르거나 건물 없이 지으면 입구의 부품도 결과도 없다")
{
	Request open = Ask(Product::IronPlate, 1);
	open.WithBuilding = false;
	for (const Plan& plan : {Make(Ask(Product::IronPlate, 2), Plain), Make(Ask(Product::IronPlate, 1, 2), Plain), Make(open, Forecourt)})
	{
		CHECK(!plan.Placements.empty() && Near(plan.ForecourtMeters, 0.0));
		CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return IsEntrance(p.Kind); }));
		for (const Decor decor : Decors)
		{
			CHECK(!StateOf(plan, decor));
		}
	}
}

TEST_CASE("TC#529 해제하지 않았거나 재료가 모자란 부품이 드는 것만 빠진다")
{
	const auto needs = [](Decor decor, Part part) {
		return decor == Decor::Gate ? part == Part::Gate : decor == Decor::Containers ? part == Part::Container || part == Part::ForecourtFloor : part == Part::InletSign || part == Part::OutletSign;
	};
	const Request request = Ask(Product::IronPlate, 2);
	for (const Part part : Parts)
	{
		Catalog locked = Full();
		locked.Unlocked[SlotOf(0, part)] = false;
		const Plan without = Make(request, Forecourt, locked);
		CHECK(Count(without, part) == 0);
		CHECK(Near(without.ForecourtMeters, part == Part::ForecourtFloor ? 0.0 : 8.0));
		CHECK((std::find(without.Missing.begin(), without.Missing.end(), Part::ForecourtFloor) != without.Missing.end()) == (part == Part::ForecourtFloor));
		for (const Decor decor : Decors)
		{
			CHECK(StateOf(without, decor) == (needs(decor, part) ? DecorState::Locked : DecorState::Placed));
		}
		if (part == Part::ForecourtFloor)
		{
			continue;
		}
		const Plan poor = Make(request, Forecourt, Full(), Plenty(part));
		CHECK(Count(poor, part) == 0 && Near(poor.ForecourtMeters, 8.0));
		for (const Decor decor : Decors)
		{
			CHECK(StateOf(poor, decor) == (needs(decor, part) ? DecorState::Short : DecorState::Placed));
		}
	}
	const Plan blocked = [&] {
		Request wanted = request;
		wanted.Entrance = Forecourt;
		return Decorate(std::get<Plan>(MakePlan(wanted, Full(), Plenty())), wanted, Full(), Plenty(), 0, {Decor::Containers});
	}();
	CHECK(StateOf(blocked, Decor::Containers) == DecorState::Blocked && Count(blocked, Part::ForecourtFloor) == blocked.WidthTiles && Count(blocked, Part::Gate) == 1);
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
