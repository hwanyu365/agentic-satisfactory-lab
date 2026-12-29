#include "BuildingDesign.h"
#include "Decoration.h"
#include "PlanChecks.h"
#include "ProductGroup.h"
#include "SavedChoice.h"
#include "SupplyPlan.h"
#include "TestRunner.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace FactoryArchitect;
using namespace PlanChecks;

namespace
{
constexpr Product Storages[] = {Product::SmallStorage, Product::LargeStorage};

Part BodyOf(Product item) { return item == Product::LargeStorage ? Part::LargeStorage : Part::SmallStorage; }

Request Ask(Product item, int lines, int storeys = 1, bool withBuilding = true, std::size_t shape = 0)
{
	Request request{item, static_cast<double>(lines * storeys), withBuilding};
	request.Storeys = storeys;
	request.Shape = shape;
	return request;
}

Plan Make(const Request& request, const Catalog& catalog = FullCatalog())
{
	const PlanResult result = MakePlan(request, catalog, Plenty());
	CHECK(std::holds_alternative<Plan>(result));
	return std::holds_alternative<Plan>(result) ? std::get<Plan>(result) : Plan{};
}

int Count(const Plan& plan, Part part)
{
	return static_cast<int>(std::count_if(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == part; }));
}

void ForEveryHall(const std::function<void(const Request&, const Plan&, int lines)>& check)
{
	for (const Product item : Storages)
	{
		for (int storeys = 1; storeys <= MaxStoreys; ++storeys)
		{
			for (int lines = 1; lines <= 8; ++lines)
			{
				const Request request = Ask(item, lines, storeys);
				check(request, Make(request), lines * storeys);
			}
		}
	}
}

Catalog WithFasterBelts(std::initializer_list<std::size_t> unlocked)
{
	Catalog catalog = FullCatalog();
	catalog.FasterBelts = {{false, 120.0, {}, {}}, {false, 270.0, {}, {}}, {false, 480.0, {}, {}}};
	for (const std::size_t grade : unlocked)
	{
		catalog.FasterBelts[grade - 1].Unlocked = true;
	}
	return catalog;
}

using Spot = std::vector<double>;

std::multiset<Spot> SpotsOf(const Plan& plan, Part part)
{
	std::multiset<Spot> spots;
	for (const Placement& p : plan.Placements)
	{
		if (p.Kind == part)
		{
			spots.insert({p.Position.X, p.Position.Y, p.Position.Z});
		}
	}
	return spots;
}
}

TEST_CASE("TC#492 줄마다 보관함 하나를 놓고 최대보다 많은 줄은 알린다")
{
	ForEveryHall([](const Request& request, const Plan& plan, int lines) {
		CHECK(plan.Lines == lines && plan.Storeys == request.Storeys);
		CHECK(Count(plan, BodyOf(request.Item)) == lines);
		CHECK(Count(plan, Part::SmallStorage) + Count(plan, Part::LargeStorage) == lines);
		CHECK(Count(plan, Part::Splitter) == 0 && Count(plan, Part::Merger) == 0 && Count(plan, Part::Constructor) == 0);
		const bool isStacked = request.Storeys > 1;
		CHECK(plan.WidthTiles == lines / request.Storeys + (isStacked ? 2 : 1));
		CHECK(plan.DepthTiles == (isStacked ? 6 : 4));
		CHECK(Near(EavesOf(plan), 12.0 * request.Storeys));
		CHECK(plan.Raws.empty() && Near(plan.OrePerMinute, 0.0) && Near(plan.MaxMegawatts, 0.0));
		CHECK(Near(plan.MaxPerMinute, lines));
		CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return p.Recipe.has_value(); }));
	});
	for (const Product item : Storages)
	{
		CHECK(MaxLinesOf({item}) == 8 && MaxStoreysOf({item}) == 3);
		CHECK(Near(LineRateOf({item}, FullCatalog()).value_or(0.0), 1.0));
		for (int storeys = 1; storeys <= MaxStoreys; ++storeys)
		{
			const PlanResult result = MakePlan(Ask(item, 9, storeys), FullCatalog(), Plenty());
			const TooLarge* large = std::get_if<TooLarge>(&result);
			CHECK(large != nullptr && Near(large->MaxPerMinute, 8.0 * storeys));
			CHECK(Near(LimitedRate(Ask(item, 9, storeys), FullCatalog()), 8.0 * storeys));
		}
		CHECK(Count(Make(Ask(item, 1, 1, false)), BodyOf(item)) == 1);

		Request part{item, 2.4};
		CHECK(Near(WholeRate(part), 3.0) && Near(LimitedRate(part, FullCatalog()), 3.0));
		part.PerMinute = 9.0;
		CHECK(Near(WholeRate(part), 9.0));
		part.PerMinute = 4.0;
		part.Storeys = 3;
		CHECK(Near(WholeRate(part), 6.0) && Near(LimitedRate(part, FullCatalog()), 6.0));
		part.WithBuilding = false;
		CHECK(Near(WholeRate(part), 4.0));
	}
	CHECK(Near(WholeRate({Product::IronPlate, 2.4}), 2.4));
	for (const Product item : Storages)
	{
		CHECK(std::holds_alternative<InvalidRate>(MakePlan({item, WholeRate({item, 0.0})}, FullCatalog(), {})));
	}
}

TEST_CASE("TC#493 바깥 입구마다 보관함 하나를 지나 바깥 출구 하나로 이어진다")
{
	ForEveryHall([](const Request& request, const Plan& plan, int lines) {
		std::map<std::size_t, std::size_t> next;
		std::vector<std::size_t> starts;
		std::set<std::size_t> ends;
		int in = 0;
		int out = 0;
		for (const Connection& belt : plan.Connections)
		{
			if (belt.Kind != Part::Belt)
			{
				continue;
			}
			CHECK(Near(belt.From.Position.Y, belt.To.Position.Y) && Near(belt.From.Position.Z, belt.To.Position.Z) && belt.To.Position.X > belt.From.Position.X);
			for (const bool isFrom : {true, false})
			{
				const Endpoint& end = isFrom ? belt.From : belt.To;
				if (!end.Placement)
				{
					CHECK(Near(end.Position.Z, 1.0) && Near(end.Position.X, isFrom ? -2.0 : plan.DepthTiles * TileMeters + 2.0));
					continue;
				}
				const std::vector<PortSpec> ports = PortsOf(plan.Placements[*end.Placement]);
				const PortSpec* port = FindPort(ports, end.Position);
				CHECK(port != nullptr && port->Output == isFrom);
			}
			if (belt.From.Placement && belt.To.Placement)
			{
				CHECK(next.emplace(*belt.From.Placement, *belt.To.Placement).second);
			}
			else if (belt.To.Placement)
			{
				++in;
				starts.push_back(*belt.To.Placement);
			}
			else
			{
				++out;
				CHECK(belt.From.Placement && ends.insert(*belt.From.Placement).second);
			}
		}
		CHECK(in == lines && out == lines);
		CHECK(OutsideBeltsOf(plan).Ore == lines && OutsideBeltsOf(plan).Product == lines);
		std::set<std::size_t> bodies;
		std::set<std::size_t> reached;
		for (std::size_t at : starts)
		{
			int passed = 0;
			for (int step = 0; step < 4; ++step)
			{
				if (plan.Placements[at].Kind == BodyOf(request.Item))
				{
					++passed;
					CHECK(bodies.insert(at).second);
				}
				const auto found = next.find(at);
				if (found == next.end())
				{
					break;
				}
				at = found->second;
			}
			CHECK(passed == 1 && ends.contains(at) && reached.insert(at).second);
		}
		CHECK(bodies.size() == static_cast<std::size_t>(lines));
		const OutsideBelts belts = OutsideBeltsOf(plan);
		CHECK(belts.Ore == lines && belts.Product == lines && belts.SecondOre == 0 && belts.Water == 0 && belts.FluidOut == 0);
	});
}

TEST_CASE("TC#494 보관함이 서로, 벽, 전봇대, 승강기, 계단, 조명, 전선과 겹치지 않는다")
{
	for (const Product item : Storages)
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			for (int storeys = 1; storeys <= MaxStoreys; ++storeys)
			{
				for (int lines = 1; lines <= 8; ++lines)
				{
					const Request request = Ask(item, lines, storeys, true, shape);
					const Plan plan = Decorate(Make(request), request, FullCatalog(), Plenty(), 0);
					std::vector<Solid> bodies;
					std::vector<Solid> others;
					for (const Placement& p : plan.Placements)
					{
						if (Stores(p.Kind))
						{
							bodies.push_back(*SolidOf(p));
						}
						else if (p.Kind == Part::CeilingLight)
						{
							others.push_back({p.Position.X - 5.5, p.Position.X + 5.5, p.Position.Y - 6.5, p.Position.Y + 6.5, p.Position.Z - 0.85, p.Position.Z});
						}
						else if (const std::optional<Solid> solid = SolidOf(p))
						{
							others.push_back(*solid);
						}
					}
					CHECK(bodies.size() == static_cast<std::size_t>(lines * storeys));
					CHECK(Count(plan, Part::CeilingLight) > 0);
					for (std::size_t index = 0; index < bodies.size(); ++index)
					{
						const Solid& body = bodies[index];
						CHECK(body.MinX > 0.5 && body.MaxX < plan.DepthTiles * TileMeters - 0.5 && body.MinY > 0.5 && body.MaxY < plan.WidthTiles * TileMeters - 0.5);
						CHECK(body.MaxZ < (static_cast<int>(body.MinZ / 12.0) + 1) * 12.0);
						CHECK(std::none_of(others.begin(), others.end(), [&](const Solid& other) { return Clash(body, other); }));
						CHECK(std::none_of(bodies.begin() + static_cast<std::ptrdiff_t>(index) + 1, bodies.end(), [&](const Solid& other) { return Clash(body, other); }));
					}
					for (const std::vector<Connection>* wires : {&plan.Connections, &plan.LightWires})
					{
						for (const Connection& wire : *wires)
						{
							for (int step = 0; wire.Kind == Part::PowerLine && step <= 32; ++step)
							{
								const double part = step / 32.0;
								const Vector& a = wire.From.Position;
								const Vector& b = wire.To.Position;
								const Vector at{a.X + (b.X - a.X) * part, a.Y + (b.Y - a.Y) * part, a.Z + (b.Z - a.Z) * part};
								const bool hit = std::any_of(bodies.begin(), bodies.end(), [&](const Solid& body) { return Clash(body, {at.X - 0.1, at.X + 0.1, at.Y - 0.1, at.Y + 0.1, at.Z - 0.1, at.Z + 0.1}); });
								CHECK(!hit);
							}
						}
					}
				}
			}
		}
	}
}

TEST_CASE("TC#495 벨트가 지나는 앞벽과 뒷벽의 칸에만 벨트 구멍이 있다")
{
	ForEveryHall([](const Request&, const Plan& plan, int) {
		for (const Direction facing : {Direction::Front, Direction::Back})
		{
			std::set<int> passed;
			for (const Connection& belt : plan.Connections)
			{
				const Endpoint& outside = facing == Direction::Front ? belt.From : belt.To;
				if (belt.Kind == Part::Belt && !outside.Placement)
				{
					passed.insert(static_cast<int>(outside.Position.Y / TileMeters));
				}
			}
			std::set<int> holes;
			for (const Placement& p : plan.Placements)
			{
				if ((p.Kind == Part::BeltWall || p.Kind == Part::WideBeltWall) && p.Facing == facing)
				{
					CHECK(p.Position.Z < WallMeters);
					holes.insert(static_cast<int>(p.Position.Y / TileMeters));
				}
			}
			CHECK(!passed.empty() && holes == passed);
		}
		CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return (p.Kind == Part::BeltWall || p.Kind == Part::WideBeltWall) && (p.Facing == Direction::Left || p.Facing == Direction::Right); }));
	});
}

TEST_CASE("TC#496 창고는 해제한 가장 빠른 벨트를 쓴다")
{
	for (const Product item : Storages)
	{
		const auto grade = [&](std::initializer_list<std::size_t> unlocked) { return Make(Ask(item, 2), WithFasterBelts(unlocked)).BeltGrade; };
		CHECK(Make(Ask(item, 2)).BeltGrade == 0);
		CHECK(grade({}) == 0);
		CHECK(grade({1}) == 1);
		CHECK(grade({2}) == 2);
		CHECK(grade({1, 2}) == 2);
		CHECK(grade({1, 2, 3}) == 3);
		CHECK(Near(Make(Ask(item, 2), WithFasterBelts({1, 2, 3})).MaxPerMinute, 2.0));
	}
	CHECK(Make({Product::Concrete, 15.0}, WithFasterBelts({1, 2, 3})).BeltGrade == 0);
}

TEST_CASE("TC#497 재료가 놓은 부품과 이은 길이의 합이다")
{
	Catalog catalog = FullCatalog();
	for (std::size_t part = 0; part < PartCount; ++part)
	{
		catalog.Cost[part] = {{static_cast<ItemId>(100 + part), 1}};
	}
	for (const Product item : Storages)
	{
		const auto amounts = [&](const Request& request) {
			const Plan plan = Make(request, catalog);
			std::map<Part, int> found;
			for (const ItemAmount& each : TotalCost(plan, catalog, 0))
			{
				found[static_cast<Part>(each.Item - 100)] += each.Amount;
			}
			for (const Part part : {Part::Floor, Part::Wall, Part::Ramp, Part::SlopedRoof})
			{
				CHECK(found[part] == Count(plan, part));
			}
			return found;
		};
		std::map<Part, int> bare = amounts(Ask(item, 2, 1, false));
		CHECK(bare[BodyOf(item)] == 2 && bare[Part::Belt] == 30 && bare[Part::PowerPole] == 0 && bare[Part::PowerLine] == 0 && bare[Part::Floor] == 0);

		std::map<Part, int> single = amounts(Ask(item, 2));
		CHECK(single[BodyOf(item)] == 2 && single[Part::Belt] == 30 && single[Part::PowerPole] == 2 && single[Part::PowerLine] == 1 && single[Part::Floor] == 12);

		std::map<Part, int> stacked = amounts(Ask(item, 1, 3));
		CHECK(stacked[BodyOf(item)] == 3 && stacked[Part::Belt] == 69 && stacked[Part::Lift] == 36 && stacked[Part::PowerPole] == 6 && stacked[Part::PowerLine] == 5);
	}
}

TEST_CASE("TC#498 조명과 전봇대가 제작기 공장과 같은 자리이고 설비만 지으면 없다")
{
	const auto wires = [](const std::vector<Connection>& connections) {
		std::multiset<Spot> spots;
		for (const Connection& wire : connections)
		{
			const Vector& a = wire.From.Position;
			const Vector& b = wire.To.Position;
			if (wire.Kind == Part::PowerLine)
			{
				spots.insert({a.X, a.Y, a.Z, b.X, b.Y, b.Z});
			}
		}
		return spots;
	};
	const double rate = *LineRateOf({Product::Concrete}, FullCatalog());
	for (const Product item : Storages)
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			for (int storeys = 1; storeys <= MaxStoreys; ++storeys)
			{
				for (int lines = 1; lines <= 8; ++lines)
				{
					const Request request = Ask(item, lines, storeys, true, shape);
					Request usual = request;
					usual.Item = Product::Concrete;
					usual.PerMinute = rate * lines * storeys;
					const Plan hall = Decorate(Make(request), request, FullCatalog(), Plenty(), 0);
					const Plan factory = Decorate(Make(usual), usual, FullCatalog(), Plenty(), 0);
					CHECK(SpotsOf(hall, Part::CeilingLight) == SpotsOf(factory, Part::CeilingLight));
					CHECK(SpotsOf(hall, Part::PowerPole) == SpotsOf(factory, Part::PowerPole));
					CHECK(!hall.LightWires.empty() && wires(hall.LightWires) == wires(factory.LightWires));
					CHECK(hall.LightPoles.size() == static_cast<std::size_t>(storeys));
					CHECK(hall.Placements[hall.ExternalPowerPole].Kind == Part::PowerPole);
				}
			}
		}
		const Plan bare = Make(Ask(item, 4, 1, false));
		CHECK(Count(bare, BodyOf(item)) == 4 && Count(bare, Part::PowerPole) == 0 && wires(bare.Connections).empty() && bare.LightPoles.empty());
	}
}

TEST_CASE("TC#499 창고에 필요한 것을 모두 알리고 필요 없는 것은 알리지 않는다")
{
	const auto lockedOf = [](const Request& request, const Catalog& catalog) {
		std::set<Part> parts;
		const PlanResult result = MakePlan(request, catalog, Plenty());
		if (const Locked* locked = std::get_if<Locked>(&result))
		{
			std::vector<LockedKind> all = {locked->Missing};
			all.insert(all.end(), locked->Rest.begin(), locked->Rest.end());
			for (const LockedKind& kind : all)
			{
				CHECK(std::holds_alternative<Part>(kind));
				parts.insert(std::get_if<Part>(&kind) != nullptr ? std::get<Part>(kind) : Part::Count);
			}
		}
		return parts;
	};
	Catalog none = FullCatalog();
	std::fill(none.Unlocked.begin(), none.Unlocked.end(), false);
	for (const Product item : Storages)
	{
		const Part body = BodyOf(item);
		CHECK((lockedOf(Ask(item, 2, 1, false), none) == std::set<Part>{body, Part::Belt}));
		CHECK((lockedOf(Ask(item, 2), none) == std::set<Part>{body, Part::Belt, Part::PowerPole, Part::PowerLine}));
		CHECK((lockedOf(Ask(item, 2, 3), none) == std::set<Part>{body, Part::Belt, Part::PowerPole, Part::PowerLine, Part::Lift, Part::Floor}));
		for (const Request& request : {Ask(item, 2, 1, false), Ask(item, 2), Ask(item, 2, 3)})
		{
			CHECK(TellsAllLocked(FullCatalog(), [&](const Catalog& catalog) { return MakePlan(request, catalog, Plenty()); }));
		}

		Catalog other = FullCatalog();
		other.Unlocked[Index(body)] = false;
		CHECK((lockedOf(Ask(item, 1), other) == std::set<Part>{body}));
		Catalog few = none;
		few.Unlocked[Index(body)] = true;
		few.Unlocked[Index(Part::Belt)] = true;
		CHECK(Count(Make(Ask(item, 3, 1, false), few), body) == 3);
	}
}

TEST_CASE("TC#500 창고의 선택을 저장하고 읽는다")
{
	const Request fallback{Product::IronPlate, 20.0};
	const std::string numbers[] = {"1000", "1001"};
	for (std::size_t index = 0; index < std::size(Storages); ++index)
	{
		Request request = Ask(Storages[index], 5, 2, true, 3);
		request.Facade = 1;
		const std::string saved = WriteChoice(request);
		CHECK(saved.starts_with("product=" + numbers[index] + "\n"));
		const Request read = ReadChoice(saved, fallback);
		CHECK(read.Item == request.Item && Near(read.PerMinute, 10.0) && read.Storeys == 2 && read.Shape == 3 && read.Facade == 1);
	}
	for (const char* broken : {"999", "1002", "10000", "-1000"})
	{
		const Request read = ReadChoice(std::string("product=") + broken + "\nrate=3\n", fallback);
		CHECK(read.Item == Product::IronPlate && Near(read.PerMinute, 20.0));
	}
	for (const RecipeKind kind : {RecipeKind::SmallStorage, RecipeKind::LargeStorage})
	{
		const std::string number = std::to_string(static_cast<std::size_t>(kind));
		CHECK(ReadChoice("boosted=" + number + "\n", fallback).Boosted.empty() && ReadChoice("recipes=" + number + "\n", fallback).Recipes.empty());
	}
}

TEST_CASE("TC#501 창고는 생산 계획에 들지 않고 보관 분류에만 있다")
{
	for (const Product item : Storages)
	{
		SupplyRequest wanted;
		SetGoal(wanted, item, 4.0);
		SetAmount(wanted.Stock, item, 4.0);
		AddGoal(wanted, Ask(item, 4));
		CHECK(wanted.Goals.empty() && wanted.Power.empty() && wanted.Stock.empty() && wanted.Pins.empty());

		wanted.Goals = {{item, 4.0}};
		wanted.Stock = {{item, 4.0}};
		const SupplyPlan plan = PlanSupply(wanted, Ask(item, 4), FullCatalog());
		CHECK(plan.Factories.empty() && plan.Outside.empty() && plan.Cost.empty());

		const std::string number = std::to_string(static_cast<std::size_t>(item));
		const SupplyRequest read = ReadSupply("goal=" + number + ",4\nstock=" + number + ",4\npin=" + number + ",\nplant=" + number + "\n");
		CHECK(read.Goals.empty() && read.Stock.empty() && read.Pins.empty() && read.Plant == Product::CoalPower);

		CHECK(static_cast<std::size_t>(item) > ProductCount);
		CHECK(!MakesPower(item) && !MakesFluid(item) && !CanChooseParts({item}));
		std::set<std::wstring> groups;
		for (const ProductGroup& group : ProductGroups())
		{
			if (std::find(group.Products.begin(), group.Products.end(), item) != group.Products.end())
			{
				groups.insert(group.Name);
			}
		}
		CHECK(groups == std::set<std::wstring>{L"보관"});
		CHECK(ProductGroups()[GroupOf(item)].Name == std::wstring(L"보관"));
		CHECK(GroupOf(item) + 1 == ProductGroups().size());
		CHECK(RecipeStepsOf({item}, FullCatalog()).front().Choices.size() == 1);
	}
	CHECK(!Stores(Product::IronPlate) && !Stores(Product::CoalPower));
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
