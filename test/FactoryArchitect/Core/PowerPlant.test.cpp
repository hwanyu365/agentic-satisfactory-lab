#include "Decoration.h"
#include "FactoryPlan.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <set>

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

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
