#include "Decoration.h"
#include "PlanChecks.h"
#include "RawSupply.h"
#include "SavedChoice.h"
#include "SupplyPlan.h"
#include "TestRunner.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <vector>

using namespace FactoryArchitect;
using namespace PlanChecks;

namespace
{
Request Ask(Product item, double perMinute, int storeys)
{
	Request request{item, perMinute, false};
	request.Deck = true;
	request.Storeys = storeys;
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

std::vector<Product> Everything()
{
	std::vector<Product> products = CountedProducts();
	products.push_back(Product::SmallStorage);
	products.push_back(Product::LargeStorage);
	return products;
}

bool KeepsAisle(Product product)
{
	const Part machine = FactsOf(RecipeOf({product})).Machine;
	return MakesPower(product) || machine == Part::Blender || machine == Part::QuantumEncoder;
}

void ForEveryDeck(const std::function<void(const Plan&, const Request&, int lines)>& check)
{
	const Catalog catalog = FullCatalog();
	for (const Product product : Everything())
	{
		const double rate = LineRateOf({product}, catalog).value();
		for (int storeys = 1; storeys <= MaxStoreysOf({product}); ++storeys)
		{
			for (int lines = 1; lines <= MaxLinesOf({product}); ++lines)
			{
				const Request request = Ask(product, rate * lines * storeys, storeys);
				check(Make(request, catalog), request, lines);
			}
		}
	}
}

double StepsOf(const Plan& plan) { return plan.StoreyMeters / WallMeters; }

Solid PathOf(const Connection& belt)
{
	const Vector& a = belt.From.Position;
	const Vector& b = belt.To.Position;
	const double alongX = Near(a.Y, b.Y) ? 0.0 : 1.0;
	return {std::min(a.X, b.X) - alongX, std::max(a.X, b.X) + alongX, std::min(a.Y, b.Y) - 1.0 + alongX, std::max(a.Y, b.Y) + 1.0 - alongX, a.Z - 0.5, a.Z + 1.0};
}

Catalog Without(Part part)
{
	Catalog catalog = FullCatalog();
	catalog.Unlocked[Index(part)] = false;
	return catalog;
}
}

TEST_CASE("TC#568 토대만 고르면 벽과 지붕 없이 층마다 토대를 깐다")
{
	ForEveryDeck([](const Plan& plan, const Request& request, int lines) {
		CHECK(plan.Storeys == request.Storeys && plan.Lines == lines * request.Storeys);
		CHECK(!plan.HasWalls && !plan.HasRoof && plan.Missing.empty() && plan.Substituted.empty());
		const int ramps = request.Storeys > 1 ? static_cast<int>(StepsOf(plan)) * (request.Storeys - 1) : 0;
		const int open = 2 * (request.Storeys - 1);
		CHECK(Count(plan, Part::Ramp) == ramps);
		CHECK(Count(plan, Part::Floor) == plan.WidthTiles * plan.DepthTiles * request.Storeys - open);
		CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return p.Kind > Part::Floor && p.Kind != Part::Ramp; }));

		Request fancy = request;
		fancy.Style = 1;
		fancy.Shape = 2;
		fancy.Facade = 1;
		fancy.Interior = 1;
		fancy.Entrance = 2;
		const Plan decorated = Decorate(Make(fancy), fancy, FullCatalog(), Plenty(), 0);
		CHECK(decorated.Placements.size() == plan.Placements.size() && decorated.Decorations.empty() && decorated.Beams.empty() && Near(decorated.ForecourtMeters, 0.0));
	});
}

TEST_CASE("TC#569 토대만 지은 공장은 같은 생산량의 건물보다 좁다")
{
	ForEveryDeck([](const Plan& plan, const Request& request, int) {
		Request built = request;
		built.WithBuilding = true;
		const Plan hall = Make(built);
		CHECK(Near(plan.MaxPerMinute, hall.MaxPerMinute) && Near(plan.MaxMegawatts, hall.MaxMegawatts));
		const int deck = plan.WidthTiles * plan.DepthTiles;
		const int ground = hall.WidthTiles * hall.DepthTiles;
		CHECK(deck <= ground);
		CHECK(plan.DepthTiles <= hall.DepthTiles);
		CHECK(plan.WidthTiles == hall.WidthTiles - (request.Storeys == 1 && !KeepsAisle(request.Item) ? 1 : 0));
	});
	const auto sizeOf = [](Product product, int storeys) {
		const Plan plan = Make(Ask(product, 0.001, storeys));
		return std::pair{plan.WidthTiles, plan.DepthTiles};
	};
	CHECK(sizeOf(Product::Concrete, 1) == std::pair(1, 3) && sizeOf(Product::Concrete, 2) == std::pair(3, 5));
	CHECK(sizeOf(Product::IronPlate, 1) == std::pair(1, 5) && sizeOf(Product::IronPlate, 3) == std::pair(3, 6));
	CHECK(sizeOf(Product::Screw, 1) == std::pair(1, 7) && sizeOf(Product::Screw, 3) == std::pair(3, 8));
	CHECK(sizeOf(Product::ReinforcedPlate, 1) == std::pair(2, 9) && sizeOf(Product::ReinforcedPlate, 2) == std::pair(4, 10));
	CHECK(sizeOf(Product::Rubber, 1) == std::pair(2, 5) && sizeOf(Product::CoolingSystem, 1) == std::pair(4, 4));
	CHECK(sizeOf(Product::SmallStorage, 1) == std::pair(1, 3) && sizeOf(Product::SmallStorage, 3) == std::pair(3, 5));
}

TEST_CASE("TC#570 토대 위의 설비와 벨트와 승강기와 경사로가 겹치지 않는다")
{
	ForEveryDeck([](const Plan& plan, const Request&, int) {
		std::vector<std::pair<std::size_t, Solid>> solids;
		for (std::size_t index = 0; index < plan.Placements.size(); ++index)
		{
			const std::optional<Solid> solid = SolidOf(plan.Placements[index]);
			if (!solid)
			{
				continue;
			}
			CHECK(solid->MinX >= 0.0 && solid->MaxX <= plan.DepthTiles * TileMeters && solid->MinY >= 0.0 && solid->MaxY <= plan.WidthTiles * TileMeters);
			CHECK(std::none_of(solids.begin(), solids.end(), [&](const auto& other) { return Clash(*solid, other.second); }));
			solids.push_back({index, *solid});
		}
		for (const Placement& floor : plan.Placements)
		{
			if (floor.Kind == Part::Floor && floor.Position.Z > 0.0)
			{
				const Solid slab{floor.Position.X - 4.0, floor.Position.X + 4.0, floor.Position.Y - 4.0, floor.Position.Y + 4.0, floor.Position.Z - 1.0, floor.Position.Z};
				CHECK(std::none_of(solids.begin(), solids.end(), [&](const auto& other) { return plan.Placements[other.first].Kind != Part::Lift && Clash(slab, other.second); }));
			}
		}
		for (const Connection& belt : plan.Connections)
		{
			if (belt.Kind != Part::Belt)
			{
				continue;
			}
			CHECK(std::none_of(solids.begin(), solids.end(), [&](const auto& solid) { return solid.first != belt.From.Placement && solid.first != belt.To.Placement && Clash(PathOf(belt), solid.second); }));
		}
	});
}

TEST_CASE("TC#571 토대만 지어도 모든 층의 원료와 제품이 1층에서 드나든다")
{
	ForEveryDeck([](const Plan& plan, const Request& request, int) {
		std::set<std::pair<double, double>> outside;
		std::set<std::tuple<std::size_t, double, double>> used;
		std::map<std::size_t, int> ends;
		for (const Connection& belt : plan.Connections)
		{
			if (belt.Kind != Part::Belt)
			{
				continue;
			}
			const double alongX = belt.To.Position.X - belt.From.Position.X;
			const double alongY = belt.To.Position.Y - belt.From.Position.Y;
			const double length = std::hypot(alongX, alongY);
			CHECK(Near(belt.From.Position.Z, belt.To.Position.Z));
			CHECK((Near(alongX, 0.0) || Near(alongY, 0.0)) && length > 0.5 && length < 56.0 && !Near(length, 31.0));
			for (const bool isFrom : {true, false})
			{
				const Endpoint& end = isFrom ? belt.From : belt.To;
				if (!end.Placement)
				{
					CHECK(Near(end.Position.Z, 1.0) && outside.insert({end.Position.X, end.Position.Y}).second);
					CHECK(Near(end.Position.X, -2.0) || Near(end.Position.X, plan.DepthTiles * TileMeters + 2.0));
					continue;
				}
				++ends[*end.Placement];
				CHECK(used.insert({*end.Placement, end.Position.X * 1000.0 + end.Position.Y, end.Position.Z}).second);
				if (!MakesPower(request.Item))
				{
					const PortSpec* port = FindPort(PortsOf(plan.Placements[*end.Placement]), end.Position) ? &PortsOf(plan.Placements[*end.Placement]).front() : nullptr;
					CHECK(port != nullptr);
				}
			}
		}
		for (std::size_t index = 0; index < plan.Placements.size(); ++index)
		{
			const Placement& p = plan.Placements[index];
			if (p.Kind == Part::Lift)
			{
				CHECK(ends[index] == 2);
				CHECK(Near(std::min(p.Position.Z, p.Position.Z + p.Rise), 1.0) && Near(std::fmod(std::abs(p.Rise), plan.StoreyMeters), 0.0));
			}
		}
		const auto upper = static_cast<int>(outside.size()) * (request.Storeys - 1);
		CHECK(Count(plan, Part::Lift) * request.Storeys == upper);
	});
}

TEST_CASE("TC#572 토대만 지은 공장의 모든 기계가 전력망 하나에 이어진다")
{
	ForEveryDeck([](const Plan& plan, const Request& request, int) {
		if (Stores(request.Item))
		{
			CHECK(Count(plan, Part::PowerPole) == 0);
			CHECK(std::none_of(plan.Connections.begin(), plan.Connections.end(), [](const Connection& c) { return c.Kind == Part::PowerLine; }));
			return;
		}
		Groups groups(plan.Placements.size());
		std::vector<int> wires(plan.Placements.size());
		for (const Connection& wire : plan.Connections)
		{
			if (wire.Kind == Part::PowerLine)
			{
				groups.Join(*wire.From.Placement, *wire.To.Placement);
				++wires[*wire.From.Placement];
				++wires[*wire.To.Placement];
			}
		}
		for (std::size_t index = 0; index < plan.Placements.size(); ++index)
		{
			const Placement& p = plan.Placements[index];
			if (p.Recipe || p.Kind == Part::PowerPole)
			{
				CHECK(groups.Find(index) == groups.Find(plan.ExternalPowerPole));
			}
			CHECK(p.Kind != Part::PowerPole || wires[index] <= 4);
		}
		CHECK(plan.Placements[plan.ExternalPowerPole].Kind == Part::PowerPole && wires[plan.ExternalPowerPole] < 4);
		CHECK(Near(plan.Placements[plan.ExternalPowerPole].Position.Z, 0.0));
	});
}

TEST_CASE("TC#573 경사로 끝에 내려설 토대가 있다")
{
	ForEveryDeck([](const Plan& plan, const Request& request, int) {
		const double lane = (plan.WidthTiles - 0.5) * TileMeters;
		const auto hasFloor = [&](double x, double z) {
			return std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::Floor && Near(p.Position.Y, lane) && Near(p.Position.X, x) && Near(p.Position.Z, z); });
		};
		for (int storey = 0; storey + 1 < request.Storeys; ++storey)
		{
			const double top = (storey + 1) * plan.StoreyMeters;
			CHECK(hasFloor(4.0, top - plan.StoreyMeters) && hasFloor((StepsOf(plan) + 1.5) * TileMeters, top));
		}
	});
}

TEST_CASE("TC#574 토대만 짓는 데 드는 것을 해제하지 않았을 때")
{
	const auto isLocked = [](Part part, int storeys) {
		const PlanResult result = MakePlan(Ask(Product::IronPlate, 1.0, storeys), Without(part), Plenty());
		const Locked* locked = std::get_if<Locked>(&result);
		return locked != nullptr && locked->Missing == LockedKind(part) && locked->Rest.empty();
	};
	CHECK(isLocked(Part::Floor, 1) && isLocked(Part::Floor, 3));
	CHECK(!isLocked(Part::Lift, 1) && isLocked(Part::Lift, 2));
	for (const Part part : {Part::Wall, Part::FlatRoof, Part::BeltWall})
	{
		CHECK(Make(Ask(Product::IronPlate, 1.0, 2), Without(part)).Missing.empty());
	}
	const Plan plan = Make(Ask(Product::IronPlate, 1.0, 2), Without(Part::Ramp));
	CHECK(Count(plan, Part::Ramp) == 0 && Count(plan, Part::Floor) == plan.WidthTiles * plan.DepthTiles * 2);
	CHECK(plan.Missing == std::vector<Part>{Part::Ramp});
}

TEST_CASE("TC#575 토대만 지은 공장의 높이는 맨 위층 기계까지다")
{
	const auto heightOf = [](Product product, int storeys) {
		const Plan plan = Make(Ask(product, 0.001, storeys));
		CHECK(Near(plan.HeightMeters, OccupiedHeightMeters(plan)));
		return OccupiedHeightMeters(plan);
	};
	CHECK(Near(heightOf(Product::IronPlate, 1), 9.0) && Near(heightOf(Product::IronPlate, 2), 21.0) && Near(heightOf(Product::IronPlate, 3), 33.0));
	CHECK(Near(heightOf(Product::ReinforcedPlate, 3), 43.0) && Near(heightOf(Product::ModularEngine, 3), 55.0));
	CHECK(Near(heightOf(Product::SmallStorage, 3), 28.0) && Near(heightOf(Product::LargeStorage, 3), 32.0));
}

TEST_CASE("TC#576 건물을 고르면 토대만의 값을 쓰지 않는다")
{
	for (const Product product : Everything())
	{
		for (const int storeys : {1, MaxStoreysOf({product})})
		{
			Request built{product, 0.001, true};
			built.Storeys = storeys;
			const Plan before = Make(built);
			built.Deck = true;
			const Plan after = Make(built);
			CHECK(before.WidthTiles == after.WidthTiles && before.DepthTiles == after.DepthTiles && before.Placements.size() == after.Placements.size());
		}
	}
}

TEST_CASE("TC#577 토대만의 생산량 한도는 고른 층수를 따른다")
{
	const Catalog catalog = FullCatalog();
	CHECK(Near(LimitedRate(Ask(Product::IronPlate, 1000.0, 3), catalog), 480.0));
	CHECK(Near(LimitedRate(Ask(Product::IronPlate, 1000.0, 1), catalog), 160.0));
	const PlanResult over = MakePlan(Ask(Product::IronPlate, 481.0, 3), catalog, Plenty());
	CHECK(std::holds_alternative<TooLarge>(over) && Near(std::get<TooLarge>(over).MaxPerMinute, 480.0));
	CHECK(Near(WholeRate(Ask(Product::SmallStorage, 4.0, 3)), 6.0));
	CHECK(StoreysOf(Ask(Product::IronPlate, 1.0, 3)) == 3 && StoreysOf(Ask(Product::Rubber, 1.0, 3)) == 1);
	Request bare{Product::IronPlate, 1.0, false};
	bare.Storeys = 3;
	CHECK(StoreysOf(bare) == 1);
}

TEST_CASE("TC#578 토대만을 고른 선택을 저장하고 읽는다")
{
	const Request fallback{Product::IronPlate, 20.0};
	const Request chosen = Ask(Product::Screw, 40.0, 3);
	const Request read = ReadChoice(WriteChoice(chosen), fallback);
	CHECK(read.Deck && !read.WithBuilding && read.Storeys == 3);
	CHECK(!ReadChoice("building=0\nstoreys=3\n", fallback).Deck);
	for (const char* value : {"", "2", "-1", "true"})
	{
		CHECK(!ReadChoice(std::string("building=0\ndeck=") + value + "\n", fallback).Deck);
	}
}

TEST_CASE("TC#579 이어 고른 재료 공장과 생산 계획도 토대만 짓는다")
{
	const Catalog catalog = FullCatalog();
	const double storey = LineRateOf({Product::IronPlate}, catalog).value() * MaxLinesOf({Product::IronPlate});
	const Feeder feeder = FeederFor(Product::IronPlate, storey * 2.5, Ask(Product::ReinforcedPlate, 1.0, 1), catalog);
	CHECK(feeder.Factories == 1 && feeder.Wanted.Deck && !feeder.Wanted.WithBuilding && feeder.Wanted.Storeys == 3);

	SupplyRequest wanted;
	wanted.Goals = {{Product::IronPlate, storey * 2.5}};
	const auto platesFrom = [&](const Catalog& open) {
		const SupplyPlan plan = PlanSupply(wanted, Ask(Product::IronPlate, 1.0, 1), open);
		const auto found = std::find_if(plan.Factories.begin(), plan.Factories.end(), [](const SupplyFactory& one) { return one.Wanted.Item == Product::IronPlate; });
		CHECK(found != plan.Factories.end());
		return found != plan.Factories.end() ? *found : SupplyFactory{};
	};
	const SupplyFactory decks = platesFrom(catalog);
	CHECK(decks.Factories == 1 && decks.Wanted.Deck && decks.Wanted.Storeys == 3);
	const SupplyFactory machines = platesFrom(Without(Part::Floor));
	CHECK(machines.Factories == 3 && !machines.Wanted.Deck);
}

TEST_CASE("TC#583 설비만 쌓으면 토대만 지은 공장에서 1층의 토대만 빠진다")
{
	ForEveryDeck([](const Plan& plan, const Request& request, int) {
		Request bare = request;
		bare.OwnGround = true;
		const Plan stacked = Make(bare);
		if (request.Storeys == 1)
		{
			bare.Deck = bare.OwnGround = false;
			const Plan plain = Make(bare);
			CHECK(stacked.WidthTiles == plain.WidthTiles && stacked.DepthTiles == plain.DepthTiles && stacked.Placements.size() == plain.Placements.size());
			CHECK(Count(stacked, Part::Floor) == 0);
			return;
		}
		const auto isGround = [](const Placement& p) { return p.Kind == Part::Floor && Near(p.Position.Z, 0.0); };
		const auto isSame = [](const Placement& a, const Placement& b) { return a.Kind == b.Kind && Near(a.Position.X, b.Position.X) && Near(a.Position.Y, b.Position.Y) && Near(a.Position.Z, b.Position.Z); };
		std::vector<Placement> kept;
		std::copy_if(plan.Placements.begin(), plan.Placements.end(), std::back_inserter(kept), [&](const Placement& p) { return !isGround(p); });
		CHECK(kept.size() < plan.Placements.size());
		CHECK(std::equal(kept.begin(), kept.end(), stacked.Placements.begin(), stacked.Placements.end(), isSame));
		CHECK(stacked.Connections.size() == plan.Connections.size() && stacked.ExternalPowerPole == plan.ExternalPowerPole);
		const std::size_t size = stacked.Placements.size();
		CHECK(std::all_of(stacked.Connections.begin(), stacked.Connections.end(), [&](const Connection& c) { return c.From.Placement.value_or(0) < size && c.To.Placement.value_or(0) < size; }));
		CHECK(stacked.Storeys == request.Storeys && Near(stacked.HeightMeters, plan.HeightMeters) && Near(stacked.MaxPerMinute, plan.MaxPerMinute));
	});
}

TEST_CASE("TC#584 설비만 쌓을 때 해제해야 하는 것은 위층에만 든다")
{
	for (const Part part : {Part::Floor, Part::Lift})
	{
		for (const int storeys : {1, 2})
		{
			Request bare = Ask(Product::IronPlate, 1.0, storeys);
			bare.OwnGround = true;
			const PlanResult result = MakePlan(bare, Without(part), Plenty());
			const Locked* locked = std::get_if<Locked>(&result);
			CHECK(storeys == 1 ? std::holds_alternative<Plan>(result) : locked != nullptr && locked->Missing == LockedKind(part));
		}
	}
}

TEST_CASE("TC#585 설비만 쌓은 선택을 저장하고 읽는다")
{
	const Request fallback{Product::IronPlate, 20.0};
	Request chosen = Ask(Product::Screw, 40.0, 3);
	chosen.OwnGround = true;
	const Request read = ReadChoice(WriteChoice(chosen), fallback);
	CHECK(read.Deck && read.OwnGround && !read.WithBuilding && read.Storeys == 3);
	CHECK(!ReadChoice("building=0\ndeck=1\nstoreys=3\n", fallback).OwnGround);
	for (const char* value : {"", "2", "-1", "true"})
	{
		CHECK(!ReadChoice(std::string("building=0\ndeck=1\nownground=") + value + "\n", fallback).OwnGround);
	}
}

TEST_CASE("TC#586 설비만 쌓은 공장의 재료 공장과 생산 계획도 설비만 쌓는다")
{
	const Catalog catalog = FullCatalog();
	const double storey = LineRateOf({Product::IronPlate}, catalog).value() * MaxLinesOf({Product::IronPlate});
	Request bare = Ask(Product::ReinforcedPlate, 1.0, 2);
	bare.OwnGround = true;
	const Feeder feeder = FeederFor(Product::IronPlate, storey * 2.5, bare, catalog);
	CHECK(feeder.Factories == 1 && feeder.Wanted.Deck && feeder.Wanted.OwnGround && feeder.Wanted.Storeys == 3);
	SupplyRequest wanted;
	wanted.Goals = {{Product::IronPlate, storey * 2.5}};
	const SupplyPlan plan = PlanSupply(wanted, bare, catalog);
	const auto found = std::find_if(plan.Factories.begin(), plan.Factories.end(), [](const SupplyFactory& one) { return one.Wanted.Item == Product::IronPlate; });
	CHECK(found != plan.Factories.end() && found->Factories == 1 && found->Wanted.OwnGround && found->Wanted.Storeys == 3);
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }
