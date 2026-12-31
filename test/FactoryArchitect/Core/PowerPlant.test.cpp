#include "Decoration.h"
#include "Facade.h"
#include "Entrance.h"
#include "FactoryPlan.h"
#include "Interior.h"
#include "PlanChecks.h"
#include "ProductionBoost.h"
#include "RecipeChoice.h"
#include "SavedChoice.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <numeric>
#include <set>
#include <string>
#include <utility>

using namespace FactoryArchitect;
using TestRunner::Near;

namespace
{
constexpr double Megawatts = 75.0;

struct Box
{
	double FromX, ToX, FromY, ToY, FromZ, ToZ;
};

Catalog PowerCatalog()
{
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::CoalPower)] = ProductionRecipe{4.0, 1.0, Megawatts, 3.0};
	catalog.BeltPerMinute = 60.0;
	catalog.BeltMetersPerCost = 2.0;
	catalog.PowerLineMetersPerCost = 25.0;
	catalog.PipeMetersPerCost = 4.0;
	return catalog;
}

Request PowerRequest(int generators, std::size_t style = 0, std::size_t shape = 0) { return {Product::CoalPower, generators * Megawatts, true, style, shape, 1}; }

Plan PowerPlan(int generators, std::size_t style = 0, std::size_t shape = 0)
{
	const PlanResult result = MakePlan(PowerRequest(generators, style, shape), PowerCatalog(), {{1, 1000000}});
	const Plan* plan = std::get_if<Plan>(&result);
	CHECK(plan != nullptr);
	return plan != nullptr ? *plan : Plan{};
}

std::vector<std::size_t> Every(const Plan& plan, Part kind)
{
	std::vector<std::size_t> found;
	for (std::size_t index = 0; index < plan.Placements.size(); ++index)
	{
		if (plan.Placements[index].Kind == kind)
		{
			found.push_back(index);
		}
	}
	return found;
}

int Count(const Plan& plan, Part kind) { return static_cast<int>(Every(plan, kind).size()); }

// 게임에서 읽은 크기를 앞을 보게 돌린 값이다.
Box BodyOf(const Vector& at) { return {at.X - 12.5, at.X + 13.5, at.Y - 5.0, at.Y + 5.0, at.Z, at.Z + 9.0}; }
Box ChimneyOf(const Vector& at) { return {at.X - 10.0, at.X - 7.5, at.Y - 4.09, at.Y - 1.49, at.Z + 9.0, at.Z + 32.0}; }

constexpr double FuelMegawatts = 250.0;

Catalog FuelCatalog()
{
	Catalog catalog = PowerCatalog();
	const std::pair<RecipeKind, double> energies[] = {{RecipeKind::FuelPower, 750.0}, {RecipeKind::BiofuelPower, 750.0}, {RecipeKind::TurboFuelPower, 2000.0}, {RecipeKind::RocketFuelPower, 3600.0}, {RecipeKind::IonizedFuelPower, 5000.0}};
	for (const auto& [recipe, energy] : energies)
	{
		catalog.Recipes[static_cast<std::size_t>(recipe)] = ProductionRecipe{energy / FuelMegawatts, 1.0, FuelMegawatts};
	}
	catalog.PipePerMinute = 300.0;
	return catalog;
}

Request FuelRequest(int generators, std::size_t style = 0, std::size_t shape = 0) { return {Product::FuelPower, generators * FuelMegawatts, true, style, shape, 1}; }

Plan FuelPlan(const Request& request, const Catalog& catalog = FuelCatalog())
{
	const PlanResult result = MakePlan(request, catalog, {{1, 1000000}});
	const Plan* plan = std::get_if<Plan>(&result);
	CHECK(plan != nullptr);
	return plan != nullptr ? *plan : Plan{};
}

// 게임에서 읽은 충돌 상자다. 가운데만 높고, 굴뚝에는 사다리와 고리가 붙어 있다.
std::vector<Box> FuelBodyOf(const Vector& at)
{
	return {{at.X - 10.1, at.X + 10.1, at.Y - 10.3, at.Y + 10.3, at.Z, at.Z + 7.0}, {at.X - 2.0, at.X + 2.0, at.Y - 10.3, at.Y + 10.3, at.Z, at.Z + 11.0}, {at.X - 3.6, at.X + 3.6, at.Y - 3.6, at.Y + 3.6, at.Z, at.Z + 26.6}};
}

bool Overlap(const Box& a, const Box& b) { return a.FromX < b.ToX && b.FromX < a.ToX && a.FromY < b.ToY && b.FromY < a.ToY && a.FromZ < b.ToZ && b.FromZ < a.ToZ; }

// 바깥 끝에서 한 종류의 연결만 따라가 닿는 부품.
std::set<std::size_t> ReachedFromOutside(const Plan& plan, Part kind)
{
	std::set<std::size_t> reached;
	for (const Connection& link : plan.Connections)
	{
		if (link.Kind == kind && !link.From.Placement && link.To.Placement)
		{
			reached.insert(*link.To.Placement);
		}
	}
	for (std::size_t before = 0; before != reached.size();)
	{
		before = reached.size();
		for (const Connection& link : plan.Connections)
		{
			if (link.Kind == kind && link.From.Placement && link.To.Placement && reached.count(*link.From.Placement) > 0)
			{
				reached.insert(*link.To.Placement);
			}
		}
	}
	return reached;
}

int OutsideEnds(const Plan& plan, Part kind)
{
	return static_cast<int>(std::count_if(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& link) { return link.Kind == kind && (!link.From.Placement || !link.To.Placement); }));
}

double Distance(const Connection& a, const Connection& b)
{
	constexpr int Steps = 60;
	const auto at = [](const Connection& link, int step) {
		const double part = static_cast<double>(step) / Steps;
		const Vector& from = link.From.Position;
		const Vector& to = link.To.Position;
		return Vector{from.X + (to.X - from.X) * part, from.Y + (to.Y - from.Y) * part, from.Z + (to.Z - from.Z) * part};
	};
	double nearest = 1e9;
	for (int i = 0; i <= Steps; ++i)
	{
		for (int j = 0; j <= Steps; ++j)
		{
			const Vector p = at(a, i);
			const Vector q = at(b, j);
			nearest = std::min(nearest, std::hypot(p.X - q.X, p.Y - q.Y, p.Z - q.Z));
		}
	}
	return nearest;
}
}

TEST_CASE("TC#180 발전량에 맞는 발전기 수와 석탄과 물, 크기를 낸다")
{
	CHECK(MakesPower(Product::CoalPower) && !MakesPower(Product::IronPlate));
	CHECK(MaxLinesOf({Product::CoalPower}) == 4);
	for (int generators = 1; generators <= 4; ++generators)
	{
		const Plan plan = PowerPlan(generators);
		CHECK(Count(plan, Part::CoalGenerator) == generators && plan.Lines == generators);
		CHECK(Near(plan.MaxPerMinute, generators * Megawatts));
		CHECK(Near(plan.OrePerMinute, generators * 15.0));
		CHECK(Near(plan.SecondOrePerMinute, generators * 45.0));
		CHECK(plan.WidthTiles == generators * 2 + 1 && plan.DepthTiles == 5);
		CHECK(Near(plan.MaxMegawatts, 0.0));
		CHECK(OccupiedHeightMeters(plan) >= 32.0);
	}
	const PlanResult between = MakePlan({Product::CoalPower, 80.0}, PowerCatalog(), {});
	CHECK(std::holds_alternative<Plan>(between) && std::get<Plan>(between).Lines == 2);
}

TEST_CASE("TC#181 바깥 석탄 벨트 하나가 모든 발전기까지 이어진다")
{
	for (int generators = 1; generators <= 4; ++generators)
	{
		const Plan plan = PowerPlan(generators);
		const OutsideBelts belts = OutsideBeltsOf(plan);
		CHECK(OutsideEnds(plan, Part::Belt) == 1 && belts.Ore == 1 && belts.Product == 0 && belts.SecondOre == 0);
		const std::set<std::size_t> reached = ReachedFromOutside(plan, Part::Belt);
		for (const std::size_t generator : Every(plan, Part::CoalGenerator))
		{
			CHECK(reached.count(generator) == 1);
		}
		CHECK(Count(plan, Part::Splitter) == (generators > 1 ? generators : 0));
	}
}

TEST_CASE("TC#182 바깥 물 파이프 하나가 벨트와 떨어져 모든 발전기까지 이어진다")
{
	for (int generators = 1; generators <= 4; ++generators)
	{
		const Plan plan = PowerPlan(generators);
		CHECK(OutsideEnds(plan, Part::Pipe) == 1 && OutsideBeltsOf(plan).Water == 1);
		const std::set<std::size_t> reached = ReachedFromOutside(plan, Part::Pipe);
		for (const std::size_t generator : Every(plan, Part::CoalGenerator))
		{
			CHECK(reached.count(generator) == 1);
		}
		CHECK(Count(plan, Part::PipeJunction) == (generators > 1 ? generators : 0));
		for (const Connection& pipe : plan.Connections)
		{
			for (const Connection& belt : plan.Connections)
			{
				CHECK(pipe.Kind != Part::Pipe || belt.Kind != Part::Belt || Distance(pipe, belt) > 1.0);
			}
		}
	}
}

TEST_CASE("TC#193 물 파이프가 지나는 앞벽에 벽 구멍 부품을 놓고, 해제하지 않았으면 빼고 짓는다")
{
	for (int generators = 1; generators <= 4; ++generators)
	{
		const Plan plan = PowerPlan(generators);
		const std::vector<std::size_t> holes = Every(plan, Part::PipeWallHole);
		const auto pipe = std::find_if(plan.Connections.begin(), plan.Connections.end(), [](const Connection& link) { return link.Kind == Part::Pipe && !link.From.Placement; });
		CHECK(holes.size() == 1 && pipe != plan.Connections.end());
		if (holes.size() == 1 && pipe != plan.Connections.end())
		{
			const Vector& at = plan.Placements[holes.front()].Position;
			CHECK(Near(at.X, 0.0) && Near(at.Y, pipe->From.Position.Y) && Near(at.Z, pipe->From.Position.Z));
			CHECK(std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& part) { return part.Kind == Part::Wall && Near(part.Position.X, 0.0) && std::abs(part.Position.Y - at.Y) <= TileMeters / 2.0 && part.Position.Z <= at.Z - 1.0 && part.Position.Z + WallMeters >= at.Z + 1.0; }));
		}
	}
	Catalog catalog = PowerCatalog();
	catalog.Unlocked[SlotOf(0, Part::PipeWallHole)] = false;
	const PlanResult result = MakePlan(PowerRequest(2), catalog, {});
	CHECK(std::holds_alternative<Plan>(result) && Count(std::get<Plan>(result), Part::PipeWallHole) == 0 && std::get<Plan>(result).HasWalls && std::get<Plan>(result).Missing == std::vector<Part>{Part::PipeWallHole});
	Request bare = PowerRequest(2);
	bare.WithBuilding = false;
	const PlanResult open = MakePlan(bare, PowerCatalog(), {});
	CHECK(std::holds_alternative<Plan>(open) && Count(std::get<Plan>(open), Part::PipeWallHole) == 0);
}

TEST_CASE("TC#183 발전기가 서로, 벽과, 전봇대와 겹치지 않는다")
{
	for (int generators = 1; generators <= 4; ++generators)
	{
		const Plan plan = PowerPlan(generators);
		const std::vector<std::size_t> found = Every(plan, Part::CoalGenerator);
		CHECK(!found.empty());
		for (const std::size_t one : found)
		{
			const Box body = BodyOf(plan.Placements[one].Position);
			CHECK(body.FromX >= 0.5 && body.ToX <= plan.DepthTiles * TileMeters - 0.5 && body.FromY >= 0.5 && body.ToY <= plan.WidthTiles * TileMeters - 0.5);
			for (const std::size_t other : found)
			{
				CHECK(one == other || !Overlap(body, BodyOf(plan.Placements[other].Position)));
			}
			for (const Part small : {Part::PowerPole, Part::Splitter, Part::PipeJunction})
			{
				for (const std::size_t part : Every(plan, small))
				{
					const Vector& at = plan.Placements[part].Position;
					CHECK(!Overlap(body, {at.X - 1.2, at.X + 1.2, at.Y - 1.2, at.Y + 1.2, at.Z, at.Z + 1.0}));
				}
			}
		}
	}
}

TEST_CASE("TC#184 굴뚝 자리에는 아무것도 없고 다른 칸은 모두 지붕이 있다")
{
	const Catalog catalog = PowerCatalog();
	for (std::size_t style = 0; style < Styles().size(); ++style)
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			for (int generators = 1; generators <= 4; ++generators)
			{
				const Request request = PowerRequest(generators, style, shape);
				const Plan plan = Decorate(PowerPlan(generators, style, shape), request, catalog, {}, 0);
				const std::vector<std::size_t> found = Every(plan, Part::CoalGenerator);
				CHECK(static_cast<int>(found.size()) == generators && plan.HasRoof);
				std::set<std::pair<int, int>> open;
				std::set<std::pair<int, int>> covered;
				std::vector<Box> chimneys;
				for (const std::size_t generator : found)
				{
					const Box chimney = ChimneyOf(plan.Placements[generator].Position);
					chimneys.push_back(chimney);
					open.insert({static_cast<int>(chimney.FromX / TileMeters), static_cast<int>(chimney.FromY / TileMeters)});
					CHECK(static_cast<int>(chimney.FromX / TileMeters) == static_cast<int>(chimney.ToX / TileMeters));
					CHECK(static_cast<int>(chimney.FromY / TileMeters) == static_cast<int>(chimney.ToY / TileMeters));
				}
				for (const Placement& part : plan.Placements)
				{
					const Vector& at = part.Position;
					double halfX = 0.25;
					double halfY = 0.25;
					double height = WallMeters;
					switch (part.Kind)
					{
					case Part::FlatRoof:
					case Part::GentleRoof:
					case Part::SlopedRoof:
					case Part::SteepRoof:
						halfX = halfY = TileMeters / 2.0;
						covered.insert({static_cast<int>(at.X / TileMeters), static_cast<int>(at.Y / TileMeters)});
						break;
					case Part::Wall:
					case Part::WindowWall:
					case Part::LowWall:
						(part.Facing == Direction::Front || part.Facing == Direction::Back ? halfY : halfX) = TileMeters / 2.0;
						break;
					case Part::CeilingLight:
						halfX = 1.0;
						halfY = 6.5;
						height = -1.0;
						break;
					case Part::Spire: halfX = halfY = 1.0; break;
					default: continue;
					}
					const Box box{at.X - halfX, at.X + halfX, at.Y - halfY, at.Y + halfY, std::min(at.Z, at.Z + height), std::max(at.Z, at.Z + height)};
					CHECK(std::none_of(chimneys.begin(), chimneys.end(), [&](const Box& chimney) { return Overlap(chimney, box); }));
				}
				for (int x = 0; x < plan.DepthTiles; ++x)
				{
					for (int y = 0; y < plan.WidthTiles; ++y)
					{
						CHECK(covered.count({x, y}) + open.count({x, y}) == 1);
					}
				}
			}
		}
	}
}

TEST_CASE("TC#185 네 대보다 크면 최대 발전량을 알리고 여러 층을 골라도 1층으로 짓는다")
{
	const PlanResult large = MakePlan({Product::CoalPower, 301.0}, PowerCatalog(), {});
	CHECK(std::holds_alternative<TooLarge>(large) && Near(std::get<TooLarge>(large).MaxPerMinute, 300.0));
	Request stacked = PowerRequest(4);
	stacked.Storeys = 3;
	const PlanResult result = MakePlan(stacked, PowerCatalog(), {});
	CHECK(std::holds_alternative<Plan>(result) && std::get<Plan>(result).Storeys == 1 && std::get<Plan>(result).Lines == 4);
	CHECK(MaxStoreysOf({Product::CoalPower}) == 1 && MaxStoreysOf({Product::IronPlate}) == MaxStoreys);
	stacked.PerMinute = 900.0;
	CHECK(Near(LimitedRate(stacked, PowerCatalog()), 300.0));
}

TEST_CASE("TC#186 해제하지 않은 부품을 알리고 한 대면 나누는 부품이 없어도 짓는다")
{
	for (const Part part : {Part::CoalGenerator, Part::Pipe, Part::Belt, Part::PipeJunction, Part::Splitter})
	{
		Catalog catalog = PowerCatalog();
		catalog.Unlocked[SlotOf(0, part)] = false;
		const PlanResult four = MakePlan(PowerRequest(4), catalog, {});
		CHECK(std::holds_alternative<Locked>(four) && std::get<Locked>(four).Missing == decltype(Locked::Missing)(part));
		const PlanResult one = MakePlan(PowerRequest(1), catalog, {});
		CHECK(std::holds_alternative<Plan>(one) == (part == Part::PipeJunction || part == Part::Splitter));
	}
	Catalog plain = PowerCatalog();
	for (const Part part : {Part::Merger, Part::Smelter, Part::Constructor, Part::Assembler, Part::Foundry})
	{
		plain.Unlocked[SlotOf(0, part)] = false;
	}
	CHECK(std::holds_alternative<Plan>(MakePlan(PowerRequest(4), plain, {})));
}

TEST_CASE("TC#187 발전소의 재료는 놓은 부품과 이은 길이의 합이다")
{
	constexpr ItemId Generator = 11;
	constexpr ItemId Junction = 12;
	constexpr ItemId Sheet = 13;
	Catalog catalog = PowerCatalog();
	catalog.Cost[SlotOf(0, Part::CoalGenerator)] = {{Generator, 20}};
	catalog.Cost[SlotOf(0, Part::PipeJunction)] = {{Junction, 5}};
	catalog.Cost[SlotOf(0, Part::Pipe)] = {{Sheet, 1}};
	for (int generators = 1; generators <= 4; ++generators)
	{
		const Plan plan = PowerPlan(generators);
		const std::vector<ItemAmount> cost = TotalCost(plan, catalog, 0);
		const auto amount = [&](ItemId item) {
			const auto found = std::find_if(cost.begin(), cost.end(), [&](const ItemAmount& one) { return one.Item == item; });
			return found == cost.end() ? 0 : found->Amount;
		};
		constexpr int Units[] = {3, 7, 12, 17};
		CHECK(amount(Generator) == generators * 20);
		CHECK(amount(Junction) == (generators > 1 ? generators * 5 : 0));
		CHECK(amount(Sheet) == Units[generators - 1]);
	}
}

TEST_CASE("TC#188 발전기와 조명이 한 전력망이고 바깥 전력선 자리가 남는다")
{
	for (int generators = 1; generators <= 4; ++generators)
	{
		const Request request = PowerRequest(generators);
		const Plan plan = Decorate(PowerPlan(generators), request, PowerCatalog(), {}, 0);
		std::vector<std::size_t> group(plan.Placements.size());
		std::iota(group.begin(), group.end(), std::size_t{0});
		std::map<std::size_t, int> wires;
		const auto join = [&](const Connection& wire) {
			if (wire.Kind != Part::PowerLine)
			{
				return;
			}
			const std::size_t from = *wire.From.Placement;
			const std::size_t to = *wire.To.Placement;
			++wires[from];
			++wires[to];
			const std::size_t old = group[to];
			std::replace(group.begin(), group.end(), old, group[from]);
		};
		std::for_each(plan.Connections.begin(), plan.Connections.end(), join);
		std::for_each(plan.LightWires.begin(), plan.LightWires.end(), join);
		CHECK(plan.Placements[plan.ExternalPowerPole].Kind == Part::PowerPole && wires[plan.ExternalPowerPole] < 4);
		CHECK(Count(plan, Part::CeilingLight) > 0);
		for (std::size_t index = 0; index < plan.Placements.size(); ++index)
		{
			const Part kind = plan.Placements[index].Kind;
			CHECK((kind != Part::CoalGenerator && kind != Part::CeilingLight) || group[index] == group[plan.ExternalPowerPole]);
			CHECK(kind != Part::PowerPole || wires[index] <= 4);
			CHECK(kind != Part::CoalGenerator || wires[index] == 1);
		}
	}
}

TEST_CASE("TC#189 물의 양에 필요한 추출기 수는 올림한다")
{
	CHECK(ExtractorsFor(45.0, 120.0) == 1);
	CHECK(ExtractorsFor(120.0, 120.0) == 1);
	CHECK(ExtractorsFor(180.0, 120.0) == 2);
}

TEST_CASE("TC#354 연료 발전기의 수와 연료의 양, 크기를 낸다")
{
	CHECK(MakesPower(Product::FuelPower) && MaxLinesOf({Product::FuelPower}) == 2 && MaxStoreysOf({Product::FuelPower}) == 1);
	for (int generators = 1; generators <= 2; ++generators)
	{
		const Plan plan = FuelPlan(FuelRequest(generators));
		CHECK(Count(plan, Part::FuelGenerator) == generators && Count(plan, Part::CoalGenerator) == 0 && plan.Lines == generators);
		CHECK(Near(plan.MaxPerMinute, generators * FuelMegawatts) && Near(plan.OrePerMinute, generators * 20.0));
		CHECK(plan.Raws.size() == 1 && Near(plan.SecondOrePerMinute, 0.0) && Near(plan.MaxMegawatts, 0.0));
		CHECK(plan.WidthTiles == generators * 3 + 1 && plan.DepthTiles == 5 && OccupiedHeightMeters(plan) >= 26.6);
	}
	const PlanResult large = MakePlan({Product::FuelPower, 501.0}, FuelCatalog(), {});
	CHECK(std::holds_alternative<TooLarge>(large) && Near(std::get<TooLarge>(large).MaxPerMinute, 500.0));
	Request stacked = FuelRequest(2);
	stacked.Storeys = 3;
	CHECK(FuelPlan(stacked).Storeys == 1 && FuelPlan(stacked).Lines == 2);
}

TEST_CASE("TC#355 바깥 연료 파이프 하나가 모든 연료 발전기까지 이어진다")
{
	for (int generators = 1; generators <= 2; ++generators)
	{
		const Plan plan = FuelPlan(FuelRequest(generators));
		const OutsideBelts belts = OutsideBeltsOf(plan);
		CHECK(OutsideEnds(plan, Part::Pipe) == 1 && belts.Water == 1 && belts.Ore == 0 && belts.Product == 0);
		CHECK(std::none_of(plan.Connections.begin(), plan.Connections.end(), [](const Connection& link) { return link.Kind == Part::Belt; }));
		const std::set<std::size_t> reached = ReachedFromOutside(plan, Part::Pipe);
		for (const std::size_t generator : Every(plan, Part::FuelGenerator))
		{
			CHECK(reached.count(generator) == 1);
			const auto into = std::find_if(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& link) { return link.Kind == Part::Pipe && link.To.Placement == generator; });
			const Vector& at = plan.Placements[generator].Position;
			CHECK(into != plan.Connections.end() && Near(into->To.Position.X, at.X - 8.6) && Near(into->To.Position.Y, at.Y) && Near(into->To.Position.Z, 1.75));
		}
		CHECK(Count(plan, Part::PipeJunction) == (generators > 1 ? generators : 0) && Count(plan, Part::Splitter) == 0);
		CHECK(Count(plan, Part::PipeWallHole) == 1);
	}
	Catalog catalog = FuelCatalog();
	catalog.Unlocked[SlotOf(0, Part::PipeWallHole)] = false;
	const Plan plain = FuelPlan(FuelRequest(2), catalog);
	CHECK(Count(plain, Part::PipeWallHole) == 0 && plain.HasWalls && plain.Missing == std::vector<Part>{Part::PipeWallHole});
}

TEST_CASE("TC#356 연료 발전기와 굴뚝이 건물과 겹치지 않고 굴뚝의 칸만 지붕이 없다")
{
	const Catalog catalog = FuelCatalog();
	for (std::size_t style = 0; style < Styles().size(); ++style)
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			for (int generators = 1; generators <= 2; ++generators)
			{
				const Request request = FuelRequest(generators, style, shape);
				const Plan plan = Decorate(FuelPlan(request), request, catalog, {}, 0);
				CHECK(plan.HasRoof && Count(plan, Part::CeilingLight) > 0);
				std::vector<std::vector<Box>> bodies;
				std::set<std::pair<int, int>> open;
				for (const std::size_t generator : Every(plan, Part::FuelGenerator))
				{
					const Vector& at = plan.Placements[generator].Position;
					bodies.push_back(FuelBodyOf(at));
					open.insert({static_cast<int>(at.X / TileMeters), static_cast<int>(at.Y / TileMeters)});
					const Box& chimney = bodies.back().back();
					CHECK(static_cast<int>(chimney.FromX / TileMeters) == static_cast<int>(chimney.ToX / TileMeters) && static_cast<int>(chimney.FromY / TileMeters) == static_cast<int>(chimney.ToY / TileMeters));
					const Box& body = bodies.back().front();
					CHECK(body.FromX >= 0.5 && body.ToX <= plan.DepthTiles * TileMeters - 0.5 && body.FromY >= 0.5 && body.ToY <= plan.WidthTiles * TileMeters - 0.5);
				}
				CHECK(static_cast<int>(bodies.size()) == generators);
				CHECK(bodies.size() < 2 || !Overlap(bodies[0].front(), bodies[1].front()));
				const auto isHit = [&](const Box& box) { return std::any_of(bodies.begin(), bodies.end(), [&](const std::vector<Box>& body) { return std::any_of(body.begin(), body.end(), [&](const Box& each) { return Overlap(each, box); }); }); };
				std::set<std::pair<int, int>> covered;
				for (const Placement& part : plan.Placements)
				{
					const Vector& at = part.Position;
					double halfX = 0.25;
					double halfY = 0.25;
					double height = WallMeters;
					switch (part.Kind)
					{
					case Part::FlatRoof:
					case Part::GentleRoof:
					case Part::SlopedRoof:
					case Part::SteepRoof:
						halfX = halfY = TileMeters / 2.0;
						covered.insert({static_cast<int>(at.X / TileMeters), static_cast<int>(at.Y / TileMeters)});
						break;
					case Part::Wall:
					case Part::WindowWall:
					case Part::LowWall: (part.Facing == Direction::Front || part.Facing == Direction::Back ? halfY : halfX) = TileMeters / 2.0; break;
					case Part::CeilingLight:
						halfX = 1.0;
						halfY = 6.5;
						height = -1.0;
						break;
					case Part::Spire: halfX = halfY = 1.0; break;
					case Part::PowerPole:
						halfX = halfY = 0.4;
						height = 7.6;
						break;
					case Part::PipeJunction: halfX = halfY = height = 1.0; break;
					default: continue;
					}
					CHECK(!isHit({at.X - halfX, at.X + halfX, at.Y - halfY, at.Y + halfY, std::min(at.Z, at.Z + height), std::max(at.Z, at.Z + height)}));
				}
				for (int x = 0; x < plan.DepthTiles; ++x)
				{
					for (int y = 0; y < plan.WidthTiles; ++y)
					{
						CHECK(covered.count({x, y}) + open.count({x, y}) == 1);
					}
				}
				const auto crosses = [&](const Connection& wire) {
					constexpr int Steps = 100;
					const Vector& from = wire.From.Position;
					const Vector& to = wire.To.Position;
					for (int step = 0; wire.Kind == Part::PowerLine && step <= Steps; ++step)
					{
						const double part = static_cast<double>(step) / Steps;
						const Vector at{from.X + (to.X - from.X) * part, from.Y + (to.Y - from.Y) * part, from.Z + (to.Z - from.Z) * part};
						if (isHit({at.X - 0.05, at.X + 0.05, at.Y - 0.05, at.Y + 0.05, at.Z - 0.05, at.Z + 0.05}))
						{
							return true;
						}
					}
					return false;
				};
				CHECK(std::none_of(plan.Connections.begin(), plan.Connections.end(), crosses) && std::none_of(plan.LightWires.begin(), plan.LightWires.end(), crosses));
			}
		}
	}
}

TEST_CASE("TC#357 고른 연료에 맞춰 분당 양만 바뀌고 고른 연료를 저장한다")
{
	const Plan usual = FuelPlan(FuelRequest(2));
	const std::pair<RecipeKind, double> amounts[] = {{RecipeKind::FuelPower, 20.0}, {RecipeKind::BiofuelPower, 20.0}, {RecipeKind::TurboFuelPower, 7.5}, {RecipeKind::RocketFuelPower, 25.0 / 6.0}, {RecipeKind::IonizedFuelPower, 3.0}};
	for (const auto& [fuel, perMinute] : amounts)
	{
		const Request request = WithRecipe(FuelRequest(2), fuel);
		const Plan plan = FuelPlan(request);
		CHECK(Near(plan.OrePerMinute, 2 * perMinute) && plan.Raws.front().Recipe == fuel && IsFluid(plan.Raws.front()));
		CHECK(Near(plan.MaxPerMinute, usual.MaxPerMinute) && plan.Placements.size() == usual.Placements.size() && plan.Connections.size() == usual.Connections.size());
		CHECK(ReadChoice(WriteChoice(request), {}).Recipes == request.Recipes && ReadChoice(WriteChoice(request), {}).Item == Product::FuelPower);
	}
	const std::vector<RecipeStep> steps = RecipeStepsOf(FuelRequest(1), FuelCatalog());
	CHECK(steps.size() == 1 && steps.front().Choices.size() == 5 && steps.front().Locked == 0);
	Request boosted = FuelRequest(1);
	boosted.Boosted = {RecipeKind::FuelPower};
	CHECK(ReadChoice(WriteChoice(boosted), {}).Boosted.empty());
	CHECK(BoostStepsOf(FuelRequest(1), FuelCatalog()).empty());
}

TEST_CASE("TC#358 연료 발전소에 드는 부품만 해제를 묻는다")
{
	for (const Part part : {Part::FuelGenerator, Part::Pipe, Part::PipeJunction})
	{
		Catalog catalog = FuelCatalog();
		catalog.Unlocked[SlotOf(0, part)] = false;
		const PlanResult two = MakePlan(FuelRequest(2), catalog, {});
		CHECK(std::holds_alternative<Locked>(two) && std::get<Locked>(two).Missing == decltype(Locked::Missing)(part));
		CHECK(std::holds_alternative<Plan>(MakePlan(FuelRequest(1), catalog, {})) == (part == Part::PipeJunction));
	}
	Catalog plain = FuelCatalog();
	for (const Part part : {Part::CoalGenerator, Part::Belt, Part::Splitter, Part::Merger, Part::Smelter})
	{
		plain.Unlocked[SlotOf(0, part)] = false;
	}
	CHECK(std::holds_alternative<Plan>(MakePlan(FuelRequest(2), plain, {})));
	Catalog coal = PowerCatalog();
	coal.Unlocked[SlotOf(0, Part::FuelGenerator)] = false;
	CHECK(std::holds_alternative<Plan>(MakePlan(PowerRequest(2), coal, {})));
}

TEST_CASE("TC#359 연료 발전소의 재료를 세고 발전기와 조명을 한 전력망으로 묶는다")
{
	constexpr ItemId Generator = 11;
	constexpr ItemId Sheet = 13;
	Catalog catalog = FuelCatalog();
	catalog.Cost[SlotOf(0, Part::FuelGenerator)] = {{Generator, 15}};
	catalog.Cost[SlotOf(0, Part::Pipe)] = {{Sheet, 1}};
	for (int generators = 1; generators <= 2; ++generators)
	{
		const Request request = FuelRequest(generators);
		const Plan bare = FuelPlan(request, catalog);
		int units = 0;
		for (const Connection& link : bare.Connections)
		{
			const Vector& from = link.From.Position;
			const Vector& to = link.To.Position;
			units += link.Kind == Part::Pipe ? std::max(1, static_cast<int>(std::lround(std::hypot(to.X - from.X, to.Y - from.Y, to.Z - from.Z) / 4.0))) : 0;
		}
		const std::vector<ItemAmount> cost = TotalCost(bare, catalog, 0);
		const auto amount = [&](ItemId item) { return std::accumulate(cost.begin(), cost.end(), 0, [&](int sum, const ItemAmount& one) { return sum + (one.Item == item ? one.Amount : 0); }); };
		CHECK(amount(Generator) == generators * 15 && units > 0 && amount(Sheet) == units);
		const Plan plan = Decorate(bare, request, catalog, {}, 0);
		std::set<std::size_t> joined = {plan.ExternalPowerPole};
		std::map<std::size_t, int> wires;
		std::vector<Connection> lines = plan.LightWires;
		std::copy_if(plan.Connections.begin(), plan.Connections.end(), std::back_inserter(lines), [](const Connection& link) { return link.Kind == Part::PowerLine; });
		for (const Connection& wire : lines)
		{
			++wires[*wire.From.Placement];
			++wires[*wire.To.Placement];
		}
		for (std::size_t before = 0; before != joined.size();)
		{
			before = joined.size();
			for (const Connection& wire : lines)
			{
				if (joined.count(*wire.From.Placement) + joined.count(*wire.To.Placement) > 0)
				{
					joined.insert({*wire.From.Placement, *wire.To.Placement});
				}
			}
		}
		CHECK(plan.Placements[plan.ExternalPowerPole].Kind == Part::PowerPole && wires[plan.ExternalPowerPole] < 4 && Count(plan, Part::CeilingLight) > 0);
		for (std::size_t index = 0; index < plan.Placements.size(); ++index)
		{
			const Part kind = plan.Placements[index].Kind;
			CHECK((kind != Part::FuelGenerator && kind != Part::CeilingLight) || joined.count(index) == 1);
			CHECK(kind != Part::PowerPole || wires[index] <= 4);
			CHECK(kind != Part::FuelGenerator || wires[index] == 1);
		}
	}
}

namespace
{
constexpr double NuclearMegawatts = 2500.0;

struct Rod
{
	RecipeKind Kind;
	double PerMinute;
	double WastePerMinute;
};

constexpr Rod Rods[] = {{RecipeKind::NuclearPower, 0.2, 10.0}, {RecipeKind::PlutoniumPower, 0.1, 1.0}, {RecipeKind::FicsoniumPower, 1.0, 0.0}};

Catalog NuclearCatalog()
{
	Catalog catalog = PowerCatalog();
	for (const Rod& rod : Rods)
	{
		ProductionRecipe recipe{60.0 / rod.PerMinute, 1.0, NuclearMegawatts, 240.0 / rod.PerMinute};
		recipe.WastePerCycle = rod.WastePerMinute / rod.PerMinute;
		catalog.Recipes[static_cast<std::size_t>(rod.Kind)] = recipe;
	}
	catalog.PipePerMinute = 300.0;
	return catalog;
}

Request NuclearRequest(RecipeKind rod = RecipeKind::NuclearPower, std::size_t style = 0, std::size_t shape = 0) { return WithRecipe({Product::NuclearPower, NuclearMegawatts, true, style, shape, 1}, rod); }

Box ReactorOf(const Vector& at) { return {at.X - 24.03, at.X + 20.34, at.Y - 17.27, at.Y + 17.27, at.Z, at.Z + 38.52}; }

const Connection* LinkOf(const Plan& plan, Part kind, bool isOut)
{
	const auto found = std::find_if(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& link) { return link.Kind == kind && !(isOut ? link.To : link.From).Placement; });
	return found != plan.Connections.end() ? &*found : nullptr;
}

bool IsAt(const Vector& at, double x, double y, double z) { return Near(at.X, x) && Near(at.Y, y) && Near(at.Z, z); }
}

TEST_CASE("TC#374 원자력 발전기의 수와 연료봉, 물, 폐기물의 양, 크기를 낸다")
{
	CHECK(MakesPower(Product::NuclearPower) && MaxLinesOf({Product::NuclearPower}) == 1 && MaxStoreysOf({Product::NuclearPower}) == 1);
	for (const Rod& rod : Rods)
	{
		const Plan plan = FuelPlan(NuclearRequest(rod.Kind), NuclearCatalog());
		CHECK(Count(plan, Part::NuclearGenerator) == 1 && plan.Lines == 1 && Near(plan.MaxPerMinute, NuclearMegawatts) && Near(plan.MaxMegawatts, 0.0));
		CHECK(Near(plan.OrePerMinute, rod.PerMinute) && Near(plan.SecondOrePerMinute, 240.0) && Near(plan.WastePerMinute, rod.WastePerMinute));
		CHECK(plan.Raws.size() == 2 && !IsFluid(plan.Raws[0]) && IsFluid(plan.Raws[1]));
		CHECK(plan.WidthTiles == 6 && plan.DepthTiles == 8 && Near(plan.TopMeters, 40.0) && OccupiedHeightMeters(plan) >= 40.0);
	}
	Request bare = NuclearRequest();
	bare.WithBuilding = false;
	CHECK(OccupiedHeightMeters(FuelPlan(bare, NuclearCatalog())) >= 38.5);
	const PlanResult large = MakePlan({Product::NuclearPower, 2501.0}, NuclearCatalog(), {});
	CHECK(std::holds_alternative<TooLarge>(large) && Near(std::get<TooLarge>(large).MaxPerMinute, 2500.0));
	Request stacked = NuclearRequest();
	stacked.Storeys = 3;
	CHECK(FuelPlan(stacked, NuclearCatalog()).Storeys == 1);
	CHECK(Near(FuelPlan(FuelRequest(1)).WastePerMinute, 0.0) && Near(PowerPlan(1).WastePerMinute, 0.0));
}

TEST_CASE("TC#375 연료봉과 물이 앞벽으로 들어오고 폐기물이 앞벽으로 나간다")
{
	for (const Rod& rod : Rods)
	{
		const Plan plan = FuelPlan(NuclearRequest(rod.Kind), NuclearCatalog());
		const std::size_t generator = Every(plan, Part::NuclearGenerator).front();
		const Vector& at = plan.Placements[generator].Position;
		const Connection* fuel = LinkOf(plan, Part::Belt, false);
		const Connection* water = LinkOf(plan, Part::Pipe, false);
		const Connection* waste = LinkOf(plan, Part::Belt, true);
		CHECK(fuel != nullptr && fuel->To.Placement == generator && IsAt(fuel->To.Position, at.X - 19.88, at.Y - 2.0, 1.0) && IsAt(fuel->From.Position, -2.0, at.Y - 2.0, 1.0));
		CHECK(water != nullptr && water->To.Placement == generator && IsAt(water->To.Position, at.X - 20.65, at.Y, 5.75) && IsAt(water->From.Position, -2.0, at.Y, 3.0));
		CHECK((waste != nullptr) == (rod.WastePerMinute > 0.0));
		CHECK(waste == nullptr || (waste->From.Placement == generator && IsAt(waste->From.Position, at.X - 19.88, at.Y + 2.0, 1.0) && IsAt(waste->To.Position, -2.0, at.Y + 2.0, 1.0)));
		const OutsideBelts belts = OutsideBeltsOf(plan);
		CHECK(belts.Ore == 1 && belts.Water == 1 && belts.Product == (waste != nullptr ? 1 : 0) && belts.FluidOut == 0);
		CHECK(Count(plan, Part::WideBeltWall) == 1 && Count(plan, Part::BeltWall) == 0 && Count(plan, Part::PipeWallHole) == 1);
		CHECK(Count(plan, Part::Splitter) + Count(plan, Part::Merger) + Count(plan, Part::PipeJunction) == 0);
		const Placement& wall = plan.Placements[Every(plan, Part::WideBeltWall).front()];
		CHECK(wall.Facing == Direction::Front && Near(wall.Position.Y, at.Y));
	}
	Catalog catalog = NuclearCatalog();
	catalog.Unlocked[SlotOf(0, Part::PipeWallHole)] = false;
	const Plan plain = FuelPlan(NuclearRequest(), catalog);
	CHECK(Count(plain, Part::PipeWallHole) == 0 && plain.HasWalls && plain.Missing == std::vector<Part>{Part::PipeWallHole});
}

TEST_CASE("TC#376 원자력 발전기가 건물과 겹치지 않고 모든 칸에 지붕이 있다")
{
	const Catalog catalog = NuclearCatalog();
	for (std::size_t style = 0; style < Styles().size(); ++style)
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			const Request request = NuclearRequest(RecipeKind::NuclearPower, style, shape);
			const Plan plan = Decorate(FuelPlan(request, catalog), request, catalog, {}, 0);
			CHECK(plan.HasRoof && plan.Openings.empty() && Count(plan, Part::CeilingLight) > 0);
			const Box body = ReactorOf(plan.Placements[Every(plan, Part::NuclearGenerator).front()].Position);
			CHECK(body.FromX >= 1.0 && body.ToX <= plan.DepthTiles * TileMeters - 1.0 && body.FromY >= 0.5 && body.ToY <= plan.WidthTiles * TileMeters - 0.5);
			std::set<std::pair<int, int>> covered;
			for (const Placement& part : plan.Placements)
			{
				const Vector& at = part.Position;
				double halfX = 0.25;
				double halfY = 0.25;
				double height = WallMeters;
				switch (part.Kind)
				{
				case Part::FlatRoof:
				case Part::GentleRoof:
				case Part::SlopedRoof:
				case Part::SteepRoof:
					halfX = halfY = TileMeters / 2.0;
					covered.insert({static_cast<int>(at.X / TileMeters), static_cast<int>(at.Y / TileMeters)});
					break;
				case Part::CeilingLight:
					halfX = 1.0;
					halfY = 6.5;
					height = -1.0;
					break;
				case Part::Spire:
				case Part::Pier: halfX = halfY = 1.0; break;
				case Part::PowerPole:
					halfX = halfY = 0.4;
					height = 7.6;
					break;
				default: continue;
				}
				CHECK(!Overlap(body, {at.X - halfX, at.X + halfX, at.Y - halfY, at.Y + halfY, std::min(at.Z, at.Z + height), std::max(at.Z, at.Z + height)}));
			}
			CHECK(static_cast<int>(covered.size()) == plan.DepthTiles * plan.WidthTiles);
			// 기계에 꽂히는 끝은 몸체의 안에 있다.
			const auto crosses = [&](const Connection& wire) {
				constexpr int Steps = 200;
				const Vector& from = wire.From.Position;
				const Vector& to = wire.To.Position;
				const bool isPlugged = wire.To.Placement && plan.Placements[*wire.To.Placement].Kind == Part::NuclearGenerator;
				for (int step = 0; wire.Kind == Part::PowerLine && !isPlugged && step <= Steps; ++step)
				{
					const double part = static_cast<double>(step) / Steps;
					const Vector at{from.X + (to.X - from.X) * part, from.Y + (to.Y - from.Y) * part, from.Z + (to.Z - from.Z) * part};
					if (Overlap(body, {at.X - 0.05, at.X + 0.05, at.Y - 0.05, at.Y + 0.05, at.Z - 0.05, at.Z + 0.05}))
					{
						return true;
					}
				}
				return false;
			};
			CHECK(std::none_of(plan.Connections.begin(), plan.Connections.end(), crosses) && std::none_of(plan.LightWires.begin(), plan.LightWires.end(), crosses));
		}
	}
}

TEST_CASE("TC#377 원자력 발전소에 드는 것만 해제를 묻고 고른 연료봉을 저장한다")
{
	for (const Part part : {Part::NuclearGenerator, Part::Belt, Part::Pipe})
	{
		Catalog catalog = NuclearCatalog();
		catalog.Unlocked[SlotOf(0, part)] = false;
		const PlanResult result = MakePlan(NuclearRequest(), catalog, {});
		CHECK(std::holds_alternative<Locked>(result) && std::get<Locked>(result).Missing == decltype(Locked::Missing)(part));
	}
	for (const Rod& locked : Rods)
	{
		Catalog catalog = NuclearCatalog();
		catalog.Recipes[static_cast<std::size_t>(locked.Kind)].reset();
		for (const Rod& rod : Rods)
		{
			const PlanResult result = MakePlan(NuclearRequest(rod.Kind), catalog, {});
			CHECK(std::holds_alternative<Plan>(result) == (rod.Kind != locked.Kind));
			CHECK(rod.Kind != locked.Kind || std::get<Locked>(result).Missing == decltype(Locked::Missing)(rod.Kind));
		}
	}
	Catalog plain = NuclearCatalog();
	for (const Part part : {Part::CoalGenerator, Part::FuelGenerator, Part::Splitter, Part::Merger, Part::PipeJunction, Part::Smelter})
	{
		plain.Unlocked[SlotOf(0, part)] = false;
	}
	CHECK(std::holds_alternative<Plan>(MakePlan(NuclearRequest(), plain, {})));
	for (const Rod& rod : Rods)
	{
		const Request request = NuclearRequest(rod.Kind);
		CHECK(ReadChoice(WriteChoice(request), {}).Recipes == request.Recipes && ReadChoice(WriteChoice(request), {}).Item == Product::NuclearPower);
	}
	const std::vector<RecipeStep> steps = RecipeStepsOf(NuclearRequest(), NuclearCatalog());
	CHECK(steps.size() == 1 && steps.front().Choices.size() == 3 && steps.front().Locked == 0);
	CHECK(BoostStepsOf(NuclearRequest(), NuclearCatalog()).empty());
}

TEST_CASE("TC#378 원자력 발전기와 조명을 한 전력망으로 묶고 재료를 센다")
{
	constexpr ItemId Generator = 12;
	Catalog catalog = NuclearCatalog();
	catalog.Cost[SlotOf(0, Part::NuclearGenerator)] = {{Generator, 25}};
	const Request request = NuclearRequest();
	const Plan plan = Decorate(FuelPlan(request, catalog), request, catalog, {}, 0);
	const std::vector<ItemAmount> cost = TotalCost(plan, catalog, 0);
	CHECK(std::accumulate(cost.begin(), cost.end(), 0, [&](int sum, const ItemAmount& one) { return sum + (one.Item == Generator ? one.Amount : 0); }) == 25);
	std::vector<Connection> lines = plan.LightWires;
	std::copy_if(plan.Connections.begin(), plan.Connections.end(), std::back_inserter(lines), [](const Connection& link) { return link.Kind == Part::PowerLine; });
	std::set<std::size_t> joined = {plan.ExternalPowerPole};
	std::map<std::size_t, int> wires;
	for (const Connection& wire : lines)
	{
		++wires[*wire.From.Placement];
		++wires[*wire.To.Placement];
	}
	for (std::size_t before = 0; before != joined.size();)
	{
		before = joined.size();
		for (const Connection& wire : lines)
		{
			if (joined.count(*wire.From.Placement) + joined.count(*wire.To.Placement) > 0)
			{
				joined.insert({*wire.From.Placement, *wire.To.Placement});
			}
		}
	}
	CHECK(plan.Placements[plan.ExternalPowerPole].Kind == Part::PowerPole && wires[plan.ExternalPowerPole] < 4 && Count(plan, Part::CeilingLight) > 0);
	for (std::size_t index = 0; index < plan.Placements.size(); ++index)
	{
		const Part kind = plan.Placements[index].Kind;
		CHECK((kind != Part::NuclearGenerator && kind != Part::CeilingLight) || joined.count(index) == 1);
		CHECK(kind != Part::PowerPole || wires[index] <= 4);
		CHECK(kind != Part::NuclearGenerator || wires[index] == 1);
	}
}

TEST_CASE("TC#434 발전소의 외벽 조명 전선은 기계와 굴뚝을 지나지 않는다")
{
	const std::vector<FacadeDefinition>& facades = Facades();
	const std::size_t lit = static_cast<std::size_t>(std::find_if(facades.begin(), facades.end(), [](const FacadeDefinition& one) { return one.HasLights; }) - facades.begin());
	const auto check = [&](Request request, Catalog catalog) {
		request.Facade = lit;
		catalog.FloodlightMegawatts = 6.0;
		for (const bool isDark : {false, true})
		{
			catalog.Unlocked[SlotOf(0, Part::CeilingLight)] = !isDark;
			const Plan plan = Decorate(FuelPlan(request, catalog), request, catalog, {}, 0);
			CHECK(Count(plan, Part::Floodlight) == plan.DepthTiles / 2 * 2 && Count(plan, Part::WallOutlet) == 2);
			std::vector<Box> bodies;
			for (const Placement& part : plan.Placements)
			{
				if (part.Kind == Part::CoalGenerator)
				{
					bodies.push_back(BodyOf(part.Position));
					bodies.push_back(ChimneyOf(part.Position));
				}
				else if (part.Kind == Part::FuelGenerator)
				{
					const std::vector<Box> boxes = FuelBodyOf(part.Position);
					bodies.insert(bodies.end(), boxes.begin(), boxes.end());
				}
				else if (part.Kind == Part::NuclearGenerator)
				{
					bodies.push_back(ReactorOf(part.Position));
				}
			}
			CHECK(!bodies.empty());
			std::map<std::size_t, int> links;
			for (const Connection& wire : plan.Connections)
			{
				if (wire.Kind == Part::PowerLine)
				{
					++links[*wire.From.Placement];
					++links[*wire.To.Placement];
				}
			}
			for (const Connection& wire : plan.LightWires)
			{
				++links[*wire.From.Placement];
				++links[*wire.To.Placement];
				if (plan.Placements[*wire.To.Placement].Kind != Part::WallOutlet)
				{
					continue;
				}
				const Vector& from = wire.From.Position;
				const Vector& to = wire.To.Position;
				for (int step = 0; step <= 200; ++step)
				{
					const double share = step / 200.0;
					const Vector at{from.X + (to.X - from.X) * share, from.Y + (to.Y - from.Y) * share, from.Z + (to.Z - from.Z) * share};
					for (const Box& body : bodies)
					{
						const bool isInside = at.X > body.FromX && at.X < body.ToX && at.Y > body.FromY && at.Y < body.ToY && at.Z > body.FromZ && at.Z < body.ToZ;
						CHECK(!isInside);
					}
				}
			}
			CHECK(std::all_of(links.begin(), links.end(), [&](const auto& one) { return plan.Placements[one.first].Kind != Part::PowerPole || one.second <= 4; }));
		}
	};
	for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
	{
		for (int generators = 1; generators <= 4; ++generators)
		{
			check(PowerRequest(generators, 0, shape), PowerCatalog());
		}
		for (int generators = 1; generators <= MaxLinesOf({Product::FuelPower}); ++generators)
		{
			check(FuelRequest(generators, 0, shape), FuelCatalog());
		}
		check(NuclearRequest(RecipeKind::NuclearPower, 0, shape), NuclearCatalog());
	}
}

namespace
{
struct Burnt
{
	RecipeKind Kind;
	double PerMinute;
};

constexpr Burnt Solids[] = {{RecipeKind::CoalPower, 15.0}, {RecipeKind::CompactedCoalPower, 50.0 / 7.0}, {RecipeKind::PetroleumCokePower, 25.0}};
constexpr ItemId SlowBelt = 21;
constexpr ItemId QuickBelt = 22;

Catalog SolidCatalog()
{
	Catalog catalog = PowerCatalog();
	for (const Burnt& fuel : Solids)
	{
		catalog.Recipes[static_cast<std::size_t>(fuel.Kind)] = ProductionRecipe{60.0 / fuel.PerMinute, 1.0, Megawatts, 45.0 / fuel.PerMinute};
	}
	catalog.PipePerMinute = 300.0;
	catalog.Cost[SlotOf(0, Part::Belt)] = {{SlowBelt, 1}};
	return catalog;
}

Catalog QuickCatalog(bool isUnlocked)
{
	Catalog catalog = SolidCatalog();
	catalog.FasterBelts = {{isUnlocked, 120.0, {{QuickBelt, 1}}, {}}, {isUnlocked, 270.0, {{QuickBelt, 3}}, {}}};
	return catalog;
}

int AmountIn(const Plan& plan, const Catalog& catalog, ItemId item)
{
	const std::vector<ItemAmount> cost = TotalCost(plan, catalog, 0);
	return std::accumulate(cost.begin(), cost.end(), 0, [&](int sum, const ItemAmount& one) { return sum + (one.Item == item ? one.Amount : 0); });
}
}

TEST_CASE("TC#480 석탄 발전기의 연료를 바꾸면 분당 연료만 바뀐다")
{
	for (int generators = 1; generators <= 4; ++generators)
	{
		const Plan usual = FuelPlan(PowerRequest(generators), SolidCatalog());
		for (const Burnt& fuel : Solids)
		{
			const Request request = WithRecipe(PowerRequest(generators), fuel.Kind);
			const Plan plan = FuelPlan(request, SolidCatalog());
			CHECK(plan.Lines == generators && Near(plan.MaxPerMinute, generators * Megawatts) && Near(plan.OrePerMinute, generators * fuel.PerMinute) && Near(plan.SecondOrePerMinute, generators * 45.0));
			CHECK(plan.Raws.size() == 2 && plan.Raws.front().Recipe == fuel.Kind && !IsFluid(plan.Raws[0]) && IsFluid(plan.Raws[1]));
			CHECK(Count(plan, Part::CoalGenerator) == generators && plan.WidthTiles == usual.WidthTiles && plan.DepthTiles == usual.DepthTiles && MaxLinesOf(request) == 4);
		}
	}
	const std::vector<RecipeStep> steps = RecipeStepsOf(PowerRequest(1), SolidCatalog());
	CHECK(steps.size() == 1 && steps.front().Chosen == RecipeKind::CoalPower && steps.front().Choices.size() == 3 && steps.front().Locked == 0);
}

TEST_CASE("TC#481 벨트 하나로 모자란 연료는 벨트를 나눠 모든 발전기에 잇는다")
{
	for (const Catalog& catalog : {SolidCatalog(), QuickCatalog(false)})
	{
		for (int generators = 1; generators <= 4; ++generators)
		{
			for (const Burnt& fuel : Solids)
			{
				const Plan plan = FuelPlan(WithRecipe(PowerRequest(generators), fuel.Kind), catalog);
				const int belts = fuel.Kind == RecipeKind::PetroleumCokePower && generators > 2 ? 2 : 1;
				CHECK(plan.BeltGrade == 0 && OutsideEnds(plan, Part::Belt) == belts && OutsideBeltsOf(plan).Ore == belts && OutsideBeltsOf(plan).Water == 1);
				const std::set<std::size_t> reached = ReachedFromOutside(plan, Part::Belt);
				for (const std::size_t generator : Every(plan, Part::CoalGenerator))
				{
					CHECK(reached.count(generator) == 1);
				}
				for (const Connection& pipe : plan.Connections)
				{
					for (const Connection& belt : plan.Connections)
					{
						CHECK(pipe.Kind != Part::Pipe || belt.Kind != Part::Belt || Distance(pipe, belt) > 1.0);
					}
				}
				for (const Connection& link : plan.Connections)
				{
					const bool isEntry = link.Kind == Part::Belt && !link.From.Placement;
					CHECK(!isEntry || std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& part) { return part.Kind == Part::WideBeltWall && Near(part.Position.X, 0.0) && std::abs(part.Position.Y - link.From.Position.Y) <= TileMeters / 2.0; }));
				}
			}
		}
	}
}

TEST_CASE("TC#482 빠른 벨트를 해제했으면 모자라지 않는 가장 느린 벨트 하나로 잇는다")
{
	const Catalog catalog = QuickCatalog(true);
	for (int generators = 1; generators <= 4; ++generators)
	{
		for (const Burnt& fuel : Solids)
		{
			const Plan plan = FuelPlan(WithRecipe(PowerRequest(generators), fuel.Kind), catalog);
			const bool isQuick = generators * fuel.PerMinute > 60.0 + 1e-6;
			CHECK(isQuick == (fuel.Kind == RecipeKind::PetroleumCokePower && generators > 2));
			CHECK(plan.BeltGrade == (isQuick ? std::size_t{1} : std::size_t{0}) && OutsideEnds(plan, Part::Belt) == 1);
			CHECK((AmountIn(plan, catalog, QuickBelt) > 0) == isQuick && (AmountIn(plan, catalog, SlowBelt) > 0) == !isQuick);
		}
	}
	Catalog atoms = NuclearCatalog();
	atoms.FasterBelts = catalog.FasterBelts;
	CHECK(FuelPlan(NuclearRequest(), atoms).BeltGrade == 0);
	Catalog fluids = FuelCatalog();
	fluids.FasterBelts = catalog.FasterBelts;
	CHECK(FuelPlan(FuelRequest(2), fluids).BeltGrade == 0);
}

TEST_CASE("TC#483 해제하지 않은 연료만 고를 수 없다")
{
	for (const RecipeKind locked : {RecipeKind::CompactedCoalPower, RecipeKind::PetroleumCokePower})
	{
		Catalog catalog = SolidCatalog();
		catalog.Recipes[static_cast<std::size_t>(locked)].reset();
		for (const Burnt& fuel : Solids)
		{
			const PlanResult result = MakePlan(WithRecipe(PowerRequest(2), fuel.Kind), catalog, {});
			CHECK(std::holds_alternative<Plan>(result) == (fuel.Kind != locked));
			CHECK(fuel.Kind != locked || std::get<Locked>(result).Missing == decltype(Locked::Missing)(locked));
		}
		const std::vector<RecipeStep> steps = RecipeStepsOf(PowerRequest(2), catalog);
		CHECK(steps.size() == 1 && steps.front().Choices.size() == 2 && steps.front().Locked == 1);
		Request request = WithRecipe(PowerRequest(2), locked);
		DropLockedRecipes(request, catalog);
		CHECK(request.Recipes.empty() && RecipeOf(request) == RecipeKind::CoalPower);
	}
}

TEST_CASE("TC#484 고른 연료를 저장하고 연료가 없는 저장은 석탄으로 읽는다")
{
	for (const Burnt& fuel : Solids)
	{
		const Request request = WithRecipe(PowerRequest(2), fuel.Kind);
		const Request read = ReadChoice(WriteChoice(request), {});
		CHECK(read.Item == Product::CoalPower && read.Recipes == request.Recipes && RecipeOf(read) == fuel.Kind);
		CHECK(ReadChoice("boosted=" + std::to_string(static_cast<std::size_t>(fuel.Kind)) + "\n", {}).Boosted.empty());
	}
	const std::string item = "product=" + std::to_string(static_cast<std::size_t>(Product::CoalPower)) + "\nrate=150\n";
	for (const char* rest : {"", "recipes=\n", "recipes=\nboosted=\n"})
	{
		const Request old = ReadChoice(item + rest, {});
		CHECK(old.Item == Product::CoalPower && Near(old.PerMinute, 150.0) && RecipeOf(old) == RecipeKind::CoalPower);
	}
	CHECK(static_cast<int>(RecipeKind::CompactedCoalPower) == static_cast<int>(RecipeKind::AlienDnaCapsule) + 1);
	CHECK(static_cast<int>(RecipeKind::PetroleumCokePower) == static_cast<int>(RecipeKind::AlienDnaCapsule) + 2);
	CHECK(BoostStepsOf(WithRecipe(PowerRequest(1), RecipeKind::PetroleumCokePower), SolidCatalog()).empty());
}

namespace
{
constexpr double BurnerMegawatts = 30.0;
constexpr Burnt Gathered[] = {{RecipeKind::BiomassPower, 10.0}, {RecipeKind::SolidBiofuelPower, 4.0}};

Catalog BurnerCatalog()
{
	Catalog catalog = SolidCatalog();
	for (const Burnt& fuel : Gathered)
	{
		catalog.Recipes[static_cast<std::size_t>(fuel.Kind)] = ProductionRecipe{60.0 / fuel.PerMinute, 1.0, BurnerMegawatts};
	}
	return catalog;
}

Request BurnerRequest(int burners, RecipeKind fuel = RecipeKind::BiomassPower, std::size_t style = 0, std::size_t shape = 0)
{
	return WithRecipe({Product::BiomassPower, burners * BurnerMegawatts, true, style, shape, 1}, fuel);
}

// 게임이 겹침을 재는 상자에 굴뚝의 높이를 더했다.
Box BurnerOf(const Vector& at) { return {at.X - 4.0, at.X + 4.0, at.Y - 4.0, at.Y + 4.0, at.Z, at.Z + 10.0}; }

Catalog StarterCatalog()
{
	Catalog catalog = BurnerCatalog();
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), false);
	for (const Part part : {Part::BiomassGenerator, Part::Belt, Part::PowerPole, Part::PowerLine})
	{
		catalog.Unlocked[SlotOf(0, part)] = true;
	}
	catalog.Recipes[static_cast<std::size_t>(RecipeKind::SolidBiofuelPower)].reset();
	return catalog;
}
}

TEST_CASE("TC#505 바이오매스 발전소의 연소기 수와 분당 연료, 크기를 낸다")
{
	CHECK(MakesPower(Product::BiomassPower) && MaxLinesOf({Product::BiomassPower}) == 6 && MaxStoreysOf({Product::BiomassPower}) == 1);
	for (int burners = 1; burners <= 6; ++burners)
	{
		for (const Burnt& fuel : Gathered)
		{
			Request request = BurnerRequest(burners, fuel.Kind);
			request.Storeys = 3;
			const Plan plan = FuelPlan(request, BurnerCatalog());
			CHECK(Count(plan, Part::BiomassGenerator) == burners && plan.Lines == burners && plan.Storeys == 1);
			CHECK(Near(plan.MaxPerMinute, burners * BurnerMegawatts) && Near(plan.MaxMegawatts, 0.0) && Near(plan.OrePerMinute, burners * fuel.PerMinute));
			CHECK(plan.Raws.size() == 1 && plan.Raws.front().Recipe == fuel.Kind && !IsFluid(plan.Raws.front()) && Near(plan.SecondOrePerMinute, 0.0) && Near(plan.WastePerMinute, 0.0));
			CHECK(plan.WidthTiles == burners + 1 && plan.DepthTiles == 4 && Near(plan.TopMeters, 12.0));
			CHECK(OutsideEnds(plan, Part::Pipe) == 0 && Count(plan, Part::PipeJunction) == 0 && Count(plan, Part::PipeWallHole) == 0);
			request.WithBuilding = false;
			CHECK(Near(OccupiedHeightMeters(FuelPlan(request, BurnerCatalog())), 10.0));
		}
	}
	const PlanResult over = MakePlan(BurnerRequest(7), BurnerCatalog(), {});
	CHECK(std::holds_alternative<TooLarge>(over) && Near(std::get<TooLarge>(over).MaxPerMinute, 180.0));
	const std::vector<RecipeStep> steps = RecipeStepsOf(BurnerRequest(1), BurnerCatalog());
	CHECK(steps.size() == 1 && steps.front().Chosen == RecipeKind::BiomassPower && steps.front().Choices.size() == 2 && steps.front().Locked == 0);
}

TEST_CASE("TC#506 연료 벨트 하나를 모든 연소기에 나눈다")
{
	for (const bool isQuick : {false, true})
	{
		Catalog catalog = BurnerCatalog();
		catalog.FasterBelts = QuickCatalog(isQuick).FasterBelts;
		for (int burners = 1; burners <= 6; ++burners)
		{
			for (const Burnt& fuel : Gathered)
			{
				const Plan plan = FuelPlan(BurnerRequest(burners, fuel.Kind), catalog);
				CHECK(plan.BeltGrade == 0 && OutsideEnds(plan, Part::Belt) == 1 && OutsideBeltsOf(plan).Ore == 1 && OutsideBeltsOf(plan).Water == 0);
				CHECK(Count(plan, Part::Splitter) == (burners > 1 ? burners : 0));
				const std::set<std::size_t> reached = ReachedFromOutside(plan, Part::Belt);
				for (const std::size_t burner : Every(plan, Part::BiomassGenerator))
				{
					CHECK(reached.count(burner) == 1);
				}
				const auto entry = std::find_if(plan.Connections.begin(), plan.Connections.end(), [](const Connection& link) { return link.Kind == Part::Belt && !link.From.Placement; });
				CHECK(entry != plan.Connections.end() && std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& part) { return part.Kind == Part::WideBeltWall && Near(part.Position.X, 0.0) && Near(std::abs(part.Position.Y - entry->From.Position.Y), 2.0); }));
			}
		}
	}
}

TEST_CASE("TC#507 연소기가 건물과 겹치지 않고 모든 칸에 지붕이 있다")
{
	const Catalog catalog = BurnerCatalog();
	for (std::size_t style = 0; style < Styles().size(); ++style)
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			for (int burners = 1; burners <= 6; ++burners)
			{
				Request request = BurnerRequest(burners, RecipeKind::BiomassPower, style, shape);
				request.Facade = (style + shape) % Facades().size();
				const Plan plan = Decorate(FuelPlan(request, catalog), request, catalog, {}, 0);
				CHECK(plan.HasRoof && plan.Openings.empty() && Count(plan, Part::CeilingLight) > 0);
				std::vector<Box> bodies;
				for (const std::size_t burner : Every(plan, Part::BiomassGenerator))
				{
					const Box body = BurnerOf(plan.Placements[burner].Position);
					CHECK(body.FromX >= 1.0 && body.ToX <= plan.DepthTiles * TileMeters - 1.0 && body.FromY >= 1.0 && body.ToY <= plan.WidthTiles * TileMeters - 1.0);
					CHECK(std::none_of(bodies.begin(), bodies.end(), [&](const Box& other) { return Overlap(other, body); }));
					bodies.push_back(body);
				}
				CHECK(static_cast<int>(bodies.size()) == burners);
				const auto isHit = [&](const Box& box) { return std::any_of(bodies.begin(), bodies.end(), [&](const Box& body) { return Overlap(body, box); }); };
				std::set<std::pair<int, int>> covered;
				for (const Placement& part : plan.Placements)
				{
					const Vector& at = part.Position;
					double halfX = 0.25;
					double halfY = 0.25;
					double height = WallMeters;
					switch (part.Kind)
					{
					case Part::FlatRoof:
					case Part::GentleRoof:
					case Part::SlopedRoof:
					case Part::SteepRoof:
						halfX = halfY = TileMeters / 2.0;
						covered.insert({static_cast<int>(at.X / TileMeters), static_cast<int>(at.Y / TileMeters)});
						break;
					case Part::Wall:
					case Part::WindowWall:
					case Part::WideBeltWall:
					case Part::LowWall: (part.Facing == Direction::Front || part.Facing == Direction::Back ? halfY : halfX) = TileMeters / 2.0; break;
					case Part::CeilingLight:
						halfX = 1.0;
						halfY = 6.5;
						height = -1.0;
						break;
					case Part::Spire:
					case Part::Pier: halfX = halfY = 1.0; break;
					case Part::PowerPole:
						halfX = halfY = 0.4;
						height = 7.6;
						CHECK(at.Y >= 0.5 && at.X <= plan.DepthTiles * TileMeters - 0.5);
						break;
					case Part::Splitter: halfX = halfY = 2.0; break;
					default: continue;
					}
					CHECK(!isHit({at.X - halfX, at.X + halfX, at.Y - halfY, at.Y + halfY, std::min(at.Z, at.Z + height), std::max(at.Z, at.Z + height)}));
				}
				CHECK(static_cast<int>(covered.size()) == plan.DepthTiles * plan.WidthTiles);
				std::vector<Connection> wires = plan.LightWires;
				std::copy_if(plan.Connections.begin(), plan.Connections.end(), std::back_inserter(wires), [](const Connection& link) { return link.Kind == Part::PowerLine; });
				for (const Connection& wire : wires)
				{
					constexpr int Steps = 100;
					const Vector& from = wire.From.Position;
					const Vector& to = wire.To.Position;
					const std::optional<std::size_t> plugged = plan.Placements[*wire.To.Placement].Kind == Part::BiomassGenerator ? wire.To.Placement : std::nullopt;
					for (int step = 0; step <= Steps; ++step)
					{
						const double part = static_cast<double>(step) / Steps;
						const Vector at{from.X + (to.X - from.X) * part, from.Y + (to.Y - from.Y) * part, from.Z + (to.Z - from.Z) * part};
						const Box dot{at.X - 0.05, at.X + 0.05, at.Y - 0.05, at.Y + 0.05, at.Z - 0.05, at.Z + 0.05};
						// 꽂히는 끝은 제 몸체의 안에 있다.
						CHECK(!isHit(dot) || (plugged && Overlap(BurnerOf(plan.Placements[*plugged].Position), dot)));
					}
				}
			}
		}
	}
}

TEST_CASE("TC#508 바이오매스 발전소에 드는 것만 해제를 묻는다")
{
	const Catalog starter = StarterCatalog();
	for (const bool withBuilding : {false, true})
	{
		Request one = BurnerRequest(1);
		one.WithBuilding = withBuilding;
		const PlanResult made = MakePlan(one, starter, {});
		CHECK(std::holds_alternative<Plan>(made) && Count(std::get<Plan>(made), Part::BiomassGenerator) == 1 && !std::get<Plan>(made).HasWalls);
		Request two = BurnerRequest(2);
		two.WithBuilding = withBuilding;
		const PlanResult told = MakePlan(two, starter, {});
		CHECK(std::holds_alternative<Locked>(told) && std::get<Locked>(told).Missing == LockedKind(Part::Splitter) && std::get<Locked>(told).Rest.empty());
	}
	for (const Part part : {Part::BiomassGenerator, Part::Belt, Part::PowerPole, Part::PowerLine})
	{
		Catalog catalog = BurnerCatalog();
		catalog.Unlocked[SlotOf(0, part)] = false;
		const PlanResult told = MakePlan(BurnerRequest(2), catalog, {});
		CHECK(std::holds_alternative<Locked>(told) && std::get<Locked>(told).Missing == LockedKind(part) && std::get<Locked>(told).Rest.empty());
	}
	Catalog catalog = BurnerCatalog();
	for (const Part part : {Part::CoalGenerator, Part::FuelGenerator, Part::NuclearGenerator, Part::Pipe, Part::PipeJunction, Part::PipeWallHole, Part::Merger, Part::Constructor})
	{
		catalog.Unlocked[SlotOf(0, part)] = false;
	}
	const PlanResult plain = MakePlan(BurnerRequest(6), catalog, {});
	CHECK(std::holds_alternative<Plan>(plain) && std::get<Plan>(plain).Missing.empty());
	Catalog coal = BurnerCatalog();
	coal.Unlocked[SlotOf(0, Part::BiomassGenerator)] = false;
	CHECK(std::holds_alternative<Plan>(MakePlan(PowerRequest(2), coal, {})));

	Request solid = BurnerRequest(1, RecipeKind::SolidBiofuelPower);
	const PlanResult told = MakePlan(solid, starter, {});
	CHECK(std::holds_alternative<Locked>(told) && std::get<Locked>(told).Missing == LockedKind(RecipeKind::SolidBiofuelPower));
	const std::vector<RecipeStep> steps = RecipeStepsOf(BurnerRequest(1), starter);
	CHECK(steps.size() == 1 && steps.front().Choices.size() == 1 && steps.front().Locked == 1);
	DropLockedRecipes(solid, starter);
	CHECK(solid.Recipes.empty() && RecipeOf(solid) == RecipeKind::BiomassPower);
}

TEST_CASE("TC#515 바이오매스 발전소의 조명은 연소기 한 대로 켜진다")
{
	Catalog catalog = BurnerCatalog();
	catalog.LightMegawatts = 2.0;
	catalog.FloodlightMegawatts = 6.0;
	for (std::size_t facade = 0; facade < Facades().size(); ++facade)
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			for (int burners = 1; burners <= 6; ++burners)
			{
				Request request = BurnerRequest(burners, RecipeKind::BiomassPower, 0, shape);
				request.Facade = facade;
				const Plan plan = Decorate(FuelPlan(request, catalog), request, catalog, {}, 0);
				CHECK(Count(plan, Part::CeilingLight) > 0 && Count(plan, Part::Floodlight) == 0);
				CHECK(plan.MaxMegawatts == Count(plan, Part::CeilingLight) * 2.0 && plan.MaxMegawatts <= 30.0);
				CHECK(std::none_of(plan.Decorations.begin(), plan.Decorations.end(), [](const DecorResult& one) { return one.Kind == Decor::Floodlights; }));
			}
		}
	}
}

TEST_CASE("TC#509 바이오매스 발전소의 재료를 세고 연소기와 조명을 한 전력망으로 묶는다")
{
	constexpr ItemId Generator = 11;
	Catalog catalog = BurnerCatalog();
	catalog.Cost[SlotOf(0, Part::BiomassGenerator)] = {{Generator, 15}};
	for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
	{
		for (int burners = 1; burners <= 6; ++burners)
		{
			const Request request = BurnerRequest(burners, RecipeKind::BiomassPower, 0, shape);
			const Plan bare = FuelPlan(request, catalog);
			CHECK(AmountIn(bare, catalog, Generator) == burners * 15 && AmountIn(bare, catalog, SlowBelt) > 0);
			const Plan plan = Decorate(bare, request, catalog, {}, 0);
			std::vector<Connection> lines = plan.LightWires;
			std::copy_if(plan.Connections.begin(), plan.Connections.end(), std::back_inserter(lines), [](const Connection& link) { return link.Kind == Part::PowerLine; });
			std::map<std::size_t, int> wires;
			std::set<std::size_t> joined = {plan.ExternalPowerPole};
			for (const Connection& wire : lines)
			{
				++wires[*wire.From.Placement];
				++wires[*wire.To.Placement];
			}
			for (std::size_t before = 0; before != joined.size();)
			{
				before = joined.size();
				for (const Connection& wire : lines)
				{
					if (joined.count(*wire.From.Placement) + joined.count(*wire.To.Placement) > 0)
					{
						joined.insert({*wire.From.Placement, *wire.To.Placement});
					}
				}
			}
			CHECK(plan.Placements[plan.ExternalPowerPole].Kind == Part::PowerPole && wires[plan.ExternalPowerPole] < 4 && Count(plan, Part::CeilingLight) > 0);
			for (std::size_t index = 0; index < plan.Placements.size(); ++index)
			{
				const Part kind = plan.Placements[index].Kind;
				CHECK((kind != Part::BiomassGenerator && kind != Part::CeilingLight && kind != Part::PowerPole) || joined.count(index) == 1);
				CHECK(kind != Part::PowerPole || wires[index] <= 4);
				CHECK(kind != Part::BiomassGenerator || wires[index] == 1);
			}
		}
	}
}

TEST_CASE("TC#510 고른 연료를 저장하고 연료가 없는 저장은 바이오매스로 읽는다")
{
	for (const Burnt& fuel : Gathered)
	{
		const Request request = BurnerRequest(2, fuel.Kind);
		const Request read = ReadChoice(WriteChoice(request), {});
		CHECK(read.Item == Product::BiomassPower && read.Recipes == request.Recipes && RecipeOf(read) == fuel.Kind);
		CHECK(ReadChoice("boosted=" + std::to_string(static_cast<std::size_t>(fuel.Kind)) + "\n", {}).Boosted.empty());
		CHECK(BoostStepsOf(request, BurnerCatalog()).empty());
	}
	const Request old = ReadChoice("product=" + std::to_string(static_cast<std::size_t>(Product::BiomassPower)) + "\nrate=60\nrecipes=\n", {});
	CHECK(old.Item == Product::BiomassPower && Near(old.PerMinute, 60.0) && RecipeOf(old) == RecipeKind::BiomassPower);
	CHECK(static_cast<int>(Product::BiomassPower) == static_cast<int>(Product::AlienDnaCapsule) + 1);
	CHECK(static_cast<int>(RecipeKind::BiomassPower) == static_cast<int>(RecipeKind::PetroleumCokePower) + 1);
	CHECK(static_cast<int>(RecipeKind::SolidBiofuelPower) == static_cast<int>(RecipeKind::PetroleumCokePower) + 2);
}

namespace
{
// 원료 하나를 받는 제작기 한 줄이 기본 벨트로 대는 연소기의 수와 한 대의 분당 원료.
struct Maker
{
	RecipeKind Raw;
	RecipeKind Fuel;
	int Burners;
	double RawPerBurner;
};

constexpr Maker Makers[] = {
	{RecipeKind::Biomass, RecipeKind::BiomassPower, 3, 20.0},
	{RecipeKind::WoodBiomass, RecipeKind::BiomassPower, 6, 2.0},
	{RecipeKind::MyceliaBiomass, RecipeKind::BiomassPower, 6, 1.0},
	{RecipeKind::ProteinBiomass, RecipeKind::BiomassPower, 6, 0.1},
	{RecipeKind::Biomass, RecipeKind::SolidBiofuelPower, 3, 16.0},
	{RecipeKind::WoodBiomass, RecipeKind::SolidBiofuelPower, 6, 1.6},
};

Catalog MakerCatalog()
{
	Catalog catalog = BurnerCatalog();
	const auto set = [&](RecipeKind kind, double seconds, double in, double out) { catalog.Recipes[static_cast<std::size_t>(kind)] = ProductionRecipe{seconds, in, out}; };
	set(RecipeKind::Biomass, 5.0, 10.0, 5.0);
	set(RecipeKind::WoodBiomass, 4.0, 4.0, 20.0);
	set(RecipeKind::MyceliaBiomass, 4.0, 1.0, 10.0);
	set(RecipeKind::ProteinBiomass, 4.0, 1.0, 100.0);
	set(RecipeKind::SolidBiofuel, 4.0, 8.0, 4.0);
	catalog.ConstructorMegawatts = 4.0;
	catalog.LightMegawatts = 2.0;
	return catalog;
}

Request MakerRequest(const Maker& maker, int burners, std::size_t style = 0, std::size_t shape = 0)
{
	Request request = WithRecipe(BurnerRequest(burners, maker.Fuel, style, shape), maker.Raw);
	request.MakesParts = true;
	return request;
}

int StagesOf(const Maker& maker) { return maker.Fuel == RecipeKind::SolidBiofuelPower ? 2 : 1; }
int ChainsFor(const Maker& maker, int burners) { return (burners + maker.Burners - 1) / maker.Burners; }
}

TEST_CASE("TC#557 바이오매스 발전소가 손으로 모은 재료로 연료를 만들어 태운다")
{
	for (const Maker& maker : Makers)
	{
		for (int burners = 1; burners <= 6; ++burners)
		{
			const Request request = MakerRequest(maker, burners);
			const Plan plan = FuelPlan(request, MakerCatalog());
			const int chains = ChainsFor(maker, burners);
			CHECK(Count(plan, Part::BiomassGenerator) == burners && Count(plan, Part::Constructor) == chains * StagesOf(maker));
			CHECK(Near(plan.MaxPerMinute, burners * BurnerMegawatts) && Near(plan.MaxMegawatts, chains * StagesOf(maker) * 4.0));
			CHECK(plan.Raws.size() == 1 && plan.Raws.front().Recipe == maker.Raw && plan.Raws.front().Input == 0 && Near(plan.OrePerMinute, burners * maker.RawPerBurner));
			CHECK(OutsideBeltsOf(plan).Ore == chains && OutsideBeltsOf(plan).Product == 0 && plan.BeltGrade == 0 && plan.OrePerMinute / chains <= 60.0);
			CHECK(plan.WidthTiles == burners + 1 && plan.DepthTiles == 4 + 2 * StagesOf(maker));
			CHECK(InletsOf(ProductionOf(request)).size() == 1 && InletsOf(ProductionOf(request)).front().Recipe == maker.Raw && RecipeOf(request) == maker.Fuel);
		}
	}
	CHECK(CanChooseParts(BurnerRequest(1)));
	Request received = BurnerRequest(2);
	CHECK(!received.MakesParts && Count(FuelPlan(received, MakerCatalog()), Part::Constructor) == 0);
	const std::vector<RecipeStep> steps = RecipeStepsOf(MakerRequest(Makers[1], 1), MakerCatalog());
	CHECK(steps.size() == 2 && steps[0].Chosen == RecipeKind::WoodBiomass && steps[0].Choices.size() == 4 && steps[1].Chosen == RecipeKind::BiomassPower && steps[1].Choices.size() == 2);
	Catalog boosting = MakerCatalog();
	boosting.Boosts[static_cast<std::size_t>(Part::Constructor)].Shards = 1;
	CHECK(BoostStepsOf(MakerRequest(Makers[0], 1), boosting).empty());
	CHECK(ReadChoice(WriteChoice(MakerRequest(Makers[5], 2)), {}).MakesParts);
}

TEST_CASE("TC#558 연료를 만드는 제작기가 연소기마다 이어지고 건물이나 다른 설비와 겹치지 않는다")
{
	const Catalog catalog = MakerCatalog();
	for (const Maker& maker : Makers)
	{
		for (int burners = 1; burners <= 6; ++burners)
		{
			const Plan plan = FuelPlan(MakerRequest(maker, burners), catalog);
			std::map<std::size_t, int> fed;
			for (const Connection& link : plan.Connections)
			{
				if (link.Kind != Part::Belt)
				{
					continue;
				}
				CHECK(std::abs(link.From.Position.Y - link.To.Position.Y) < 1e-9 ? link.To.Position.X > link.From.Position.X : Near(link.From.Position.X, link.To.Position.X));
				const auto fits = [&](const Endpoint& end, bool output) {
					if (!end.Placement)
					{
						return true;
					}
					const Placement& part = plan.Placements[*end.Placement];
					const std::vector<PlanChecks::PortSpec> ports = PlanChecks::PortsOf(part);
					const PlanChecks::PortSpec* port = PlanChecks::FindPort(ports, end.Position);
					return part.Kind == Part::BiomassGenerator || (port != nullptr && port->Output == output);
				};
				CHECK(fits(link.From, true) && fits(link.To, false));
				++fed[*link.To.Placement];
			}
			const std::set<std::size_t> reached = ReachedFromOutside(plan, Part::Belt);
			for (std::size_t index = 0; index < plan.Placements.size(); ++index)
			{
				const Part kind = plan.Placements[index].Kind;
				CHECK((kind != Part::BiomassGenerator && kind != Part::Constructor) || (reached.count(index) == 1 && fed[index] == 1));
			}
		}
	}
	for (const Maker& maker : {Makers[0], Makers[4], Makers[5]})
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			for (std::size_t interior = 0; interior < Interiors().size(); ++interior)
			{
				for (int burners = 1; burners <= 6; ++burners)
				{
					Request request = MakerRequest(maker, burners, shape % Styles().size(), shape);
					request.Interior = interior;
					request.Entrance = (shape + interior) % Entrances().size();
					request.Facade = shape % Facades().size();
					const std::vector<ItemAmount> plenty = PlanChecks::Plenty();
					const Plan plan = Decorate(FuelPlan(request, catalog), request, catalog, plenty, 0);
					CHECK(plan.HasRoof && Count(plan, Part::CeilingLight) > 0 && plan.MaxMegawatts < plan.MaxPerMinute);
					std::vector<std::pair<Part, PlanChecks::Solid>> solids;
					for (const Placement& part : plan.Placements)
					{
						const Box burner = BurnerOf(part.Position);
						const std::optional<PlanChecks::Solid> solid = part.Kind == Part::BiomassGenerator ? PlanChecks::Solid{burner.FromX, burner.ToX, burner.FromY, burner.ToY, burner.FromZ, burner.ToZ} : PlanChecks::SolidOf(part);
						if (solid)
						{
							solids.push_back({part.Kind, *solid});
						}
					}
					for (std::size_t one = 0; one < solids.size(); ++one)
					{
						const Part kind = solids[one].first;
						if (kind != Part::Constructor && kind != Part::Splitter && kind != Part::PowerPole)
						{
							continue;
						}
						CHECK(solids[one].second.MinX >= 0.5 && solids[one].second.MinY >= 0.5 && solids[one].second.MaxX <= plan.DepthTiles * TileMeters - 0.5 && solids[one].second.MaxY <= plan.WidthTiles * TileMeters - 0.5);
						for (std::size_t other = 0; other < solids.size(); ++other)
						{
							CHECK(one == other || !PlanChecks::Clash(solids[one].second, solids[other].second));
						}
					}
				}
			}
		}
	}
}

TEST_CASE("TC#559 연료를 만드는 제작기가 발전소의 전력망에 이어진다")
{
	const Catalog catalog = MakerCatalog();
	for (const Maker& maker : Makers)
	{
		for (int burners = 1; burners <= 6; ++burners)
		{
			const Request request = MakerRequest(maker, burners);
			const Plan plan = Decorate(FuelPlan(request, catalog), request, catalog, {}, 0);
			std::vector<Connection> lines = plan.LightWires;
			std::copy_if(plan.Connections.begin(), plan.Connections.end(), std::back_inserter(lines), [](const Connection& link) { return link.Kind == Part::PowerLine; });
			std::map<std::size_t, int> wires;
			for (const Connection& wire : lines)
			{
				++wires[*wire.From.Placement];
				++wires[*wire.To.Placement];
			}
			std::set<std::size_t> joined = {plan.ExternalPowerPole};
			for (std::size_t before = 0; before != joined.size();)
			{
				before = joined.size();
				for (const Connection& wire : lines)
				{
					if (joined.count(*wire.From.Placement) + joined.count(*wire.To.Placement) > 0)
					{
						joined.insert({*wire.From.Placement, *wire.To.Placement});
					}
				}
			}
			CHECK(wires[plan.ExternalPowerPole] < 4);
			for (std::size_t index = 0; index < plan.Placements.size(); ++index)
			{
				const Part kind = plan.Placements[index].Kind;
				CHECK(kind != Part::PowerPole || (joined.count(index) == 1 && wires[index] <= 4));
				CHECK((kind != Part::BiomassGenerator && kind != Part::Constructor) || (joined.count(index) == 1 && wires[index] == 1));
			}
		}
	}
}

TEST_CASE("TC#560 연료를 만들 때 드는 것을 해제하지 않았으면 알린다")
{
	const auto told = [](const Request& request, const Catalog& catalog) {
		const PlanResult result = MakePlan(request, catalog, {});
		const Locked* locked = std::get_if<Locked>(&result);
		return locked != nullptr && locked->Rest.empty() ? std::optional<LockedKind>(locked->Missing) : std::nullopt;
	};
	Catalog catalog = MakerCatalog();
	catalog.Unlocked[SlotOf(0, Part::Constructor)] = false;
	CHECK(told(MakerRequest(Makers[0], 1), catalog) == LockedKind(Part::Constructor));
	CHECK(std::holds_alternative<Plan>(MakePlan(BurnerRequest(1), catalog, {})));
	for (const RecipeKind recipe : {RecipeKind::Biomass, RecipeKind::SolidBiofuel, RecipeKind::SolidBiofuelPower})
	{
		Catalog some = MakerCatalog();
		some.Recipes[static_cast<std::size_t>(recipe)].reset();
		CHECK(told(MakerRequest(Makers[4], 2), some) == LockedKind(recipe));
	}
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
