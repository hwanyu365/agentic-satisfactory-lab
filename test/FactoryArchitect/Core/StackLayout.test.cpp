#include "Decoration.h"
#include "FlowTree.h"
#include "GameRecipes.h"
#include "RawSupply.h"
#include "SavedChoice.h"
#include "StackLayout.h"
#include "SupplyPlan.h"
#include "TestRunner.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <thread>

using namespace FactoryArchitect;
using namespace PlanChecks;

namespace
{
constexpr double Slow = 60.0;
constexpr double Fast = 120.0;

Catalog WithBelt(double perMinute)
{
	Catalog catalog = GameCatalog();
	catalog.BeltPerMinute = perMinute;
	catalog.FasterBelts.clear();
	return catalog;
}

Request Inside(Product item, double perMinute, std::int32_t steps, std::int32_t storeys = 1)
{
	Request request{item, perMinute};
	request.InsideSteps = steps;
	request.Storeys = storeys;
	return request;
}

Plan PlanOf(const Request& request, const Catalog& catalog)
{
	const PlanResult result = MakePlan(request, catalog, Plenty());
	const Plan* plan = std::get_if<Plan>(&result);
	CHECK(plan != nullptr);
	return plan != nullptr ? *plan : Plan{};
}

std::int32_t TilesOf(const Plan& plan) { return plan.DepthTiles * plan.WidthTiles; }

double RateOf(Product item, const Catalog& catalog)
{
	const ProductionRecipe& recipe = *catalog.Recipes[Index(RecipeOf({item}))];
	return recipe.OutputPerCycle * 60.0 / recipe.DurationSeconds;
}

double NeedOf(const ProductionRecipe& recipe, std::size_t input) { return (input == 0 ? recipe.InputPerCycle : input == 1 ? recipe.SecondInputPerCycle : recipe.MoreInputsPerCycle[input - 2]) * 60.0 / recipe.DurationSeconds; }

std::set<std::string> OutsideOf(const Plan& plan, const Catalog& catalog)
{
	std::set<std::string> names;
	for (const RawFlow& raw : plan.Raws)
	{
		const ItemId item = catalog.Items[Index(raw.Recipe)].In[raw.Input];
		for (const GameRecipe& recipe : GameRecipes())
		{
			for (const GameItem& one : recipe.In)
			{
				if (IdOf(one.Name) == item)
				{
					names.insert(one.Name);
				}
			}
		}
	}
	return names;
}

// 여러 모양의 공장. 품목마다 가장 깊은 단계를 한 번씩, 층수와 벨트를 바꿔 가며.
struct Sample
{
	Request Wanted;
	double Belt;
};

std::vector<Sample> Samples(std::size_t part, std::size_t parts)
{
	const Catalog catalog = GameCatalog();
	std::vector<Sample> samples;
	for (std::size_t index = 0; index < ProductCount; ++index)
	{
		const Product item = static_cast<Product>(index);
		if (MakesPower(item) || Stores(item))
		{
			continue;
		}
		const std::int32_t deepest = MaxFlowDepth({item}, catalog);
		for (std::int32_t steps = 1; steps <= deepest; ++steps)
		{
			const std::size_t order = samples.size();
			samples.push_back({Inside(item, RateOf(item, catalog) * (steps < 3 ? 2.0 : 1.0), steps, static_cast<std::int32_t>(order % MaxStoreys) + 1), order % 2 == 0 ? Slow : Fast});
		}
	}
	for (const double belt : {Slow, Fast})
	{
		for (std::int32_t storeys = 1; storeys <= MaxStoreys; ++storeys)
		{
			samples.push_back({Inside(Product::SmartPlating, 4.0, 4, storeys), belt});
		}
	}
	std::vector<Sample> mine;
	for (std::size_t index = part; index < samples.size(); index += parts)
	{
		mine.push_back(samples[index]);
	}
	return mine;
}

template <typename Check>
void EachPlan(Check check, std::size_t part = 0, std::size_t parts = 1)
{
	std::size_t planned = 0;
	for (const Sample& sample : Samples(part, parts))
	{
		const Catalog catalog = WithBelt(sample.Belt);
		const PlanResult result = MakePlan(sample.Wanted, catalog, Plenty());
		if (const Plan* plan = std::get_if<Plan>(&result))
		{
			++planned;
			check(sample, catalog, *plan);
			continue;
		}
		const TooLarge* large = std::get_if<TooLarge>(&result);
		CHECK(large != nullptr && large->MaxPerMinute > 0.0 && large->MaxPerMinute < sample.Wanted.PerMinute);
		Request fitting = sample.Wanted;
		fitting.PerMinute = large != nullptr ? large->MaxPerMinute : 0.0;
		CHECK(std::holds_alternative<Plan>(MakePlan(fitting, catalog, Plenty())));
	}
	CHECK(planned > 20 / parts);
}

// 벨트와 병합기, 분배기, 승강기로 이어진 한 덩이.
struct Net
{
	std::set<std::size_t> Makers;
	std::vector<std::size_t> Users;
	std::vector<double> Inlets;
	std::int32_t Outlets = 0;
};

std::vector<Net> NetsOf(const Plan& plan)
{
	const std::size_t size = plan.Placements.size();
	// 기계의 입구와 출구는 서로 다른 덩이다.
	Groups groups(size * 2 + plan.Connections.size());
	const auto endOf = [&](const Endpoint& end, bool isFrom, std::size_t connection) {
		if (!end.Placement)
		{
			return size * 2 + connection;
		}
		return !isFrom && IsMachine(plan.Placements[*end.Placement].Kind) ? std::size_t{size * 2 + connection} : *end.Placement;
	};
	for (std::size_t index = 0; index < plan.Connections.size(); ++index)
	{
		const Connection& belt = plan.Connections[index];
		if (belt.Kind == Part::Belt)
		{
			groups.Join(endOf(belt.From, true, index), endOf(belt.To, false, index));
			groups.Join(endOf(belt.From, true, index), size * 2 + index);
		}
	}
	std::map<std::size_t, Net> nets;
	for (std::size_t index = 0; index < plan.Connections.size(); ++index)
	{
		const Connection& belt = plan.Connections[index];
		if (belt.Kind != Part::Belt)
		{
			continue;
		}
		Net& net = nets[groups.Find(size * 2 + index)];
		if (!belt.From.Placement)
		{
			net.Inlets.push_back(belt.From.Position.Y);
		}
		else if (IsMachine(plan.Placements[*belt.From.Placement].Kind))
		{
			net.Makers.insert(*belt.From.Placement);
		}
		if (!belt.To.Placement)
		{
			++net.Outlets;
		}
		else if (IsMachine(plan.Placements[*belt.To.Placement].Kind))
		{
			net.Users.push_back(*belt.To.Placement);
		}
	}
	std::vector<Net> all;
	for (auto& [key, net] : nets)
	{
		all.push_back(std::move(net));
	}
	return all;
}

const ProductionRecipe& RecipeIn(const Plan& plan, std::size_t machine, const Catalog& catalog) { return *catalog.Recipes[Index(*plan.Placements[machine].Recipe)]; }

double MadePerMinute(const Plan& plan, std::size_t machine, const Catalog& catalog)
{
	const ProductionRecipe& recipe = RecipeIn(plan, machine, catalog);
	return recipe.OutputPerCycle * 60.0 / recipe.DurationSeconds;
}

std::optional<std::size_t> InputOf(const Plan& plan, std::size_t machine, ItemId item, const Catalog& catalog)
{
	const auto& in = catalog.Items[Index(*plan.Placements[machine].Recipe)].In;
	for (std::size_t input = 0; input < in.size(); ++input)
	{
		if (in[input] == item && item != NoItem)
		{
			return input;
		}
	}
	return std::nullopt;
}

ItemId ItemAt(const Plan& plan, double inlet, const Catalog& catalog)
{
	std::vector<double> inlets;
	for (const Connection& belt : plan.Connections)
	{
		if (belt.Kind == Part::Belt && !belt.From.Placement)
		{
			inlets.push_back(belt.From.Position.Y);
		}
	}
	std::sort(inlets.begin(), inlets.end());
	const std::size_t order = static_cast<std::size_t>(std::find(inlets.begin(), inlets.end(), inlet) - inlets.begin());
	return order < plan.Raws.size() ? catalog.Items[Index(plan.Raws[order].Recipe)].In[plan.Raws[order].Input] : NoItem;
}

Solid BoxOf(const Connection& belt)
{
	const Vector& a = belt.From.Position;
	const Vector& b = belt.To.Position;
	const double alongX = std::abs(a.X - b.X) > 0.1 ? 0.0 : 1.0;
	const double alongY = std::abs(a.Y - b.Y) > 0.1 ? 0.0 : 1.0;
	return {std::min(a.X, b.X) - alongX, std::max(a.X, b.X) + alongX, std::min(a.Y, b.Y) - alongY, std::max(a.Y, b.Y) + alongY, a.Z - 0.5, a.Z + 1.0};
}

void CheckBelts(const Sample& sample, const Catalog& catalog, const Plan& plan)
{
	std::set<std::pair<std::size_t, std::size_t>> used;
	for (const Connection& belt : plan.Connections)
	{
		if (belt.Kind != Part::Belt)
		{
			continue;
		}
		const double dx = belt.To.Position.X - belt.From.Position.X;
		const double dy = belt.To.Position.Y - belt.From.Position.Y;
		const double length = std::abs(dx) + std::abs(dy);
		CHECK(Near(belt.From.Position.Z, belt.To.Position.Z) && (Near(dx, 0.0) || Near(dy, 0.0)) && length >= 1.0 && length <= 50.0);
		for (const bool isFrom : {true, false})
		{
			const Endpoint& end = isFrom ? belt.From : belt.To;
			if (!end.Placement)
			{
				continue;
			}
			const std::vector<PortSpec> ports = PortsOf(plan.Placements[*end.Placement]);
			const PortSpec* port = FindPort(ports, end.Position);
			CHECK(port != nullptr);
			if (port == nullptr)
			{
				continue;
			}
			const double sign = isFrom ? 1.0 : -1.0;
			CHECK(port->Output == isFrom && Near(port->Normal.X * sign, dx / length) && Near(port->Normal.Y * sign, dy / length));
			CHECK(used.insert({*end.Placement, static_cast<std::size_t>(port - ports.data())}).second);
		}
	}
	const std::vector<Net> nets = NetsOf(plan);
	// 기계가 쉬지 않고 돌 때의 몇 배로 돌아야 하는가.
	std::map<std::size_t, double> load;
	const std::function<double(std::size_t)> loadOf = [&](std::size_t machine) -> double {
		if (const auto known = load.find(machine); known != load.end())
		{
			return known->second;
		}
		const auto net = std::find_if(nets.begin(), nets.end(), [&](const Net& one) { return one.Makers.contains(machine); });
		CHECK(net != nets.end());
		if (net == nets.end())
		{
			return 0.0;
		}
		double made = 0.0;
		for (const std::size_t maker : net->Makers)
		{
			made += MadePerMinute(plan, maker, catalog);
		}
		double wanted = 0.0;
		if (net->Outlets > 0)
		{
			CHECK(net->Users.empty() && net->Outlets == 1);
			double all = 0.0;
			for (std::size_t one = 0; one < plan.Placements.size(); ++one)
			{
				all += plan.Placements[one].Recipe == RecipeOf(sample.Wanted) ? MadePerMinute(plan, one, catalog) : 0.0;
			}
			wanted = plan.MaxPerMinute * made / all;
		}
		const ItemId item = catalog.Items[Index(*plan.Placements[machine].Recipe)].Out;
		for (const std::size_t user : net->Users)
		{
			const std::optional<std::size_t> input = InputOf(plan, user, item, catalog);
			CHECK(input.has_value());
			wanted += input ? NeedOf(RecipeIn(plan, user, catalog), *input) * loadOf(user) : 0.0;
		}
		CHECK(wanted > 0.0 && wanted <= sample.Belt + 1e-6);
		return load[machine] = wanted / made;
	};
	std::map<std::size_t, std::set<ItemId>> brought;
	for (const Net& net : nets)
	{
		CHECK(net.Inlets.size() <= 1 && net.Inlets.empty() != net.Makers.empty() && (net.Outlets > 0 || !net.Users.empty()));
		const ItemId item = net.Inlets.empty() ? catalog.Items[Index(*plan.Placements[*net.Makers.begin()].Recipe)].Out : ItemAt(plan, net.Inlets.front(), catalog);
		for (const std::size_t maker : net.Makers)
		{
			CHECK(catalog.Items[Index(*plan.Placements[maker].Recipe)].Out == item);
		}
		for (const std::size_t user : net.Users)
		{
			CHECK(InputOf(plan, user, item, catalog).has_value() && brought[user].insert(item).second);
		}
	}
	for (std::size_t machine = 0; machine < plan.Placements.size(); ++machine)
	{
		if (!IsMachine(plan.Placements[machine].Kind))
		{
			continue;
		}
		CHECK(loadOf(machine) <= 1.0 + 1e-6);
		const auto& in = catalog.Items[Index(*plan.Placements[machine].Recipe)].In;
		CHECK(static_cast<std::ptrdiff_t>(brought[machine].size()) == std::count_if(in.begin(), in.end(), [](ItemId item) { return item != NoItem; }));
	}
	for (const Net& net : nets)
	{
		double wanted = 0.0;
		for (const std::size_t user : net.Inlets.empty() ? std::vector<std::size_t>{} : net.Users)
		{
			const std::optional<std::size_t> input = InputOf(plan, user, ItemAt(plan, net.Inlets.front(), catalog), catalog);
			wanted += input ? NeedOf(RecipeIn(plan, user, catalog), *input) * loadOf(user) : 0.0;
		}
		CHECK(wanted <= sample.Belt + 1e-6);
		if (!net.Inlets.empty())
		{
			CHECK(std::any_of(plan.Raws.begin(), plan.Raws.end(), [&](const RawFlow& raw) { return catalog.Items[Index(raw.Recipe)].In[raw.Input] == ItemAt(plan, net.Inlets.front(), catalog) && std::abs(raw.PerMinute - wanted) < 1e-6; }));
		}
	}
	CHECK(plan.MaxPerMinute >= sample.Wanted.PerMinute - 1e-9);
}

int DiagClashes = 0;
void CheckRoom(const Sample&, const Catalog&, const Plan& plan)
{
	struct Body
	{
		Solid Box;
		std::set<std::size_t> Ends;
	};
	std::vector<Body> bodies;
	for (std::size_t index = 0; index < plan.Placements.size(); ++index)
	{
		if (const std::optional<Solid> box = SolidOf(plan.Placements[index]))
		{
			bodies.push_back({*box, {index}});
		}
	}
	for (const Connection& belt : plan.Connections)
	{
		if (belt.Kind == Part::Belt)
		{
			Body body{BoxOf(belt), {}};
			for (const Endpoint* end : {&belt.From, &belt.To})
			{
				if (end->Placement)
				{
					body.Ends.insert(*end->Placement);
				}
			}
			bodies.push_back(std::move(body));
		}
	}
	const double depth = plan.DepthTiles * TileMeters;
	const double width = plan.WidthTiles * TileMeters;
	for (std::size_t one = 0; one < bodies.size(); ++one)
	{
		CHECK(bodies[one].Box.MinY >= -1e-6 && bodies[one].Box.MaxY <= width + 1e-6);
		for (std::size_t other = one + 1; other < bodies.size(); ++other)
		{
			const bool isJoined = std::any_of(bodies[one].Ends.begin(), bodies[one].Ends.end(), [&](std::size_t end) { return bodies[other].Ends.contains(end); });
			if (!isJoined && Clash(bodies[one].Box, bodies[other].Box) && DiagClashes++ == 0)
			{
				for (const Solid& b : {bodies[one].Box, bodies[other].Box}) std::printf(" [x %g..%g y %g..%g z %g..%g]", b.MinX, b.MaxX, b.MinY, b.MaxY, b.MinZ, b.MaxZ);
			}
		}
	}
	for (const Placement& p : plan.Placements)
	{
		if (const std::optional<Solid> box = SolidOf(p))
		{
			CHECK(box->MinX >= -1e-6 && box->MaxX <= depth + 1e-6 && box->MaxZ <= EavesOf(plan) + 1e-6);
		}
	}
}
}

TEST_CASE("TC#591 넣을 수 있는 재료는 안에서 만드는 단계마다 하나씩이다")
{
	const Catalog catalog = WithBelt(Fast);
	for (const Product item : {Product::Plastic, Product::CoalPower, Product::SmallStorage})
	{
		CHECK(MaxFlowDepth({item}, catalog) == 0);
	}
	CHECK(MaxFlowDepth({Product::IronPlate}, catalog) == 2);
	CHECK(MaxFlowDepth({Product::SmartPlating}, catalog) == 4);
	const std::set<std::string> expected[] = {{"IronPlateReinforced", "Rotor"}, {"IronPlate", "IronScrew", "IronRod"}, {"IronIngot"}, {"OreIron"}};
	for (std::int32_t steps = 1; steps <= 4; ++steps)
	{
		CHECK(OutsideOf(PlanOf(Inside(Product::SmartPlating, 4.0, steps), catalog), catalog) == expected[steps - 1]);
	}
	// 플라스틱은 유체로 만들고 석유 코크스는 부산물로 나온다 → 아무리 깊어도 밖에서 받는다.
	CHECK(OutsideOf(PlanOf(Inside(Product::CircuitBoard, 7.5, 9), catalog), catalog) == std::set<std::string>({"OreCopper", "Plastic"}));
}

TEST_CASE("TC#592 통합 공장의 기계는 필요한 만큼이다")
{
	const auto countOf = [](const Plan& plan) { return std::count_if(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return IsMachine(p.Kind); }); };
	for (const auto& [belt, machines] : {std::pair{Slow, std::array{2, 6, 20, 28}}, std::pair{Fast, std::array{2, 4, 16, 21}}})
	{
		for (std::int32_t steps = 1; steps <= 4; ++steps)
		{
			const Plan plan = PlanOf(Inside(Product::SmartPlating, 4.0, steps), WithBelt(belt));
			CHECK(countOf(plan) == machines[static_cast<std::size_t>(steps - 1)]);
			CHECK(plan.MaxPerMinute >= 4.0 - 1e-9 && plan.Lines == 2);
		}
	}
	Catalog graded = WithBelt(Slow);
	graded.FasterBelts = {{true, 120.0, {}, {}}, {true, 270.0, {}, {}}, {false, 480.0, {}, {}}};
	CHECK(PlanOf(Inside(Product::SmartPlating, 4.0, 4), graded).BeltGrade == 1);
	CHECK(PlanOf(Inside(Product::SmartPlating, 2.0, 4), graded).BeltGrade == 0);
	graded.FasterBelts[0].Unlocked = false;
	CHECK(PlanOf(Inside(Product::SmartPlating, 4.0, 4), graded).BeltGrade == 2);
}

TEST_CASE("TC#593 통합 공장은 층을 올리면 땅을 덜 쓴다")
{
	for (const double belt : {Slow, Fast})
	{
		std::int32_t last = std::numeric_limits<std::int32_t>::max();
		for (std::int32_t storeys = 1; storeys <= MaxStoreys; ++storeys)
		{
			const Plan plan = PlanOf(Inside(Product::SmartPlating, 4.0, 4, storeys), WithBelt(belt));
			CHECK(plan.Storeys == storeys && TilesOf(plan) < last);
			last = TilesOf(plan);
		}
	}
}

TEST_CASE("TC#594 층을 올려도 땅이 줄지 않으면 낮게 짓는다")
{
	const Catalog catalog = WithBelt(Slow);
	const Plan low = PlanOf(Inside(Product::IronPlate, 20.0, 1, 1), catalog);
	const Plan high = PlanOf(Inside(Product::IronPlate, 20.0, 1, 3), catalog);
	CHECK(low.Storeys == 1 && high.Storeys == 1);
	CHECK(TilesOf(low) == TilesOf(high) && low.Placements.size() == high.Placements.size());
}

TEST_CASE("TC#595 통합 공장의 벨트는 맞는 재료를 한도 안에서 나른다")
{
	EachPlan(CheckBelts);
}

TEST_CASE("TC#596 통합 공장의 부품과 벨트는 서로 겹치지 않는다")
{
	EachPlan(CheckRoom);
	EachPlan([](const Sample& sample, const Catalog& catalog, const Plan& bare) {
		Request walked = sample.Wanted;
		walked.Interior = 1;
		const Plan plan = Decorate(bare, walked, catalog, Plenty(), 0);
		for (const Placement& walk : plan.Placements)
		{
			if (walk.Kind != Part::Catwalk && walk.Kind != Part::CatwalkTurn && walk.Kind != Part::CatwalkStairs)
			{
				continue;
			}
			// 통로와 그 위를 걷는 사람의 자리.
			const Solid box{walk.Position.X - 2.0, walk.Position.X + 2.0, walk.Position.Y - 2.0, walk.Position.Y + 2.0, walk.Position.Z, walk.Position.Z + 2.0};
			CHECK(std::none_of(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& c) { return c.Kind == Part::Belt && Clash(box, BoxOf(c)); }));
			CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return SolidOf(p) && Clash(box, *SolidOf(p)); }));
		}
		CHECK(std::any_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return p.Kind == Part::CeilingLight; }));
		for (const Placement& light : plan.Placements)
		{
			if (light.Kind != Part::CeilingLight)
			{
				continue;
			}
			// 매단 등과 그 옆의 연결구.
			const Solid box{light.Position.X - 1.0, light.Position.X + 1.0, light.Position.Y - 1.0, light.Position.Y + 1.0, light.Position.Z - 0.7, light.Position.Z};
			CHECK(std::none_of(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& c) { return c.Kind == Part::Belt && Clash(box, BoxOf(c)); }));
			CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return SolidOf(p) && p.Kind != Part::Ramp && Clash(box, *SolidOf(p)); }));
		}
	}, 0, 4);
}

TEST_CASE("TC#597 통합 공장의 기계는 한 전력망에 있다")
{
	EachPlan([](const Sample&, const Catalog&, const Plan& plan) {
		Groups groups(plan.Placements.size());
		std::map<std::size_t, int> wires;
		for (const Connection& wire : plan.Connections)
		{
			if (wire.Kind == Part::PowerLine)
			{
				CHECK(std::hypot(wire.To.Position.X - wire.From.Position.X, wire.To.Position.Y - wire.From.Position.Y, wire.To.Position.Z - wire.From.Position.Z) <= 100.0);
				groups.Join(*wire.From.Placement, *wire.To.Placement);
				++wires[*wire.From.Placement];
				++wires[*wire.To.Placement];
			}
		}
		CHECK(plan.LightPoles.size() == static_cast<std::size_t>(plan.Storeys) && plan.Placements[plan.ExternalPowerPole].Position.Z == 0.0);
		for (std::size_t index = 0; index < plan.Placements.size(); ++index)
		{
			const Part kind = plan.Placements[index].Kind;
			if (IsMachine(kind) || kind == Part::PowerPole)
			{
				CHECK(groups.Find(index) == groups.Find(plan.ExternalPowerPole));
				CHECK(wires[index] <= (kind == Part::PowerPole ? 4 : 1));
			}
		}
		// 조명으로 가는 전선과 외부 전력선.
		CHECK(wires[plan.ExternalPowerPole] <= 2);
	});
}

TEST_CASE("TC#598 통합 공장에 해제할 것이 모두 나온다")
{
	const Request request = Inside(Product::SmartPlating, 4.0, 4, 2);
	for (const Part part : {Part::Smelter, Part::Constructor, Part::Assembler, Part::Splitter, Part::Merger, Part::Belt, Part::Lift, Part::PowerPole, Part::PowerLine, Part::Floor})
	{
		Catalog catalog = WithBelt(Fast);
		catalog.Unlocked[Index(part)] = false;
		const PlanResult result = MakePlan(request, catalog, Plenty());
		const Locked* locked = std::get_if<Locked>(&result);
		CHECK(locked != nullptr && locked->Missing == LockedKind(part) && locked->Rest.empty());
	}
	Catalog catalog = WithBelt(Fast);
	catalog.Recipes[Index(RecipeKind::Screw)].reset();
	catalog.Recipes[Index(RecipeKind::Rotor)].reset();
	const PlanResult result = MakePlan(request, catalog, Plenty());
	const Locked* locked = std::get_if<Locked>(&result);
	CHECK(locked != nullptr && locked->Rest.size() == 1);
	// 밖에서 받는 재료의 레시피는 해제하지 않아도 된다.
	CHECK(std::holds_alternative<Plan>(MakePlan(Inside(Product::SmartPlating, 4.0, 1), catalog, Plenty())));
	Request usual = request;
	usual.InsideSteps = 0;
	usual.Storeys = 1;
	catalog = WithBelt(Fast);
	catalog.Unlocked[Index(Part::Lift)] = false;
	CHECK(std::holds_alternative<Plan>(MakePlan(usual, catalog, Plenty())));
}

TEST_CASE("TC#599 너무 큰 통합 공장은 지을 수 있는 생산량을 알려 준다")
{
	const Catalog catalog = WithBelt(Fast);
	const PlanResult result = MakePlan(Inside(Product::SmartPlating, 200.0, 4, 3), catalog, Plenty());
	const TooLarge* large = std::get_if<TooLarge>(&result);
	CHECK(large != nullptr && large->MaxPerMinute >= 4.0 && large->MaxPerMinute < 200.0);
	const Plan most = PlanOf(Inside(Product::SmartPlating, large != nullptr ? large->MaxPerMinute : 4.0, 4, 3), catalog);
	CHECK(std::any_of(most.Placements.begin(), most.Placements.end(), [](const Placement& p) { return p.Kind == Part::Smelter; }));
	CHECK(std::count_if(most.Placements.begin(), most.Placements.end(), [](const Placement& p) { return IsMachine(p.Kind); }) <= 40);
	for (const double rate : {0.0, -1.0, std::numeric_limits<double>::quiet_NaN()})
	{
		CHECK(std::holds_alternative<InvalidRate>(MakePlan(Inside(Product::SmartPlating, rate, 4), catalog, Plenty())));
	}
	CHECK(Near(LineRateOf(Inside(Product::SmartPlating, 4.0, 4), catalog).value(), 2.0));
	CHECK(MaxLinesOf(Inside(Product::SmartPlating, 4.0, 4), catalog) >= 2);
	CHECK(Near(LimitedRate(Inside(Product::SmartPlating, 4.0, 4, 3), catalog), 4.0));
}

TEST_CASE("TC#600 넣는 재료의 선택을 저장하고 읽는다")
{
	const Request fallback{Product::IronPlate, 20.0};
	const Request read = ReadChoice(WriteChoice(Inside(Product::SmartPlating, 4.0, 3, 2)), fallback);
	CHECK(read.Item == Product::SmartPlating && read.InsideSteps == 3 && read.Storeys == 2);
	CHECK(ReadChoice("product=0\nrate=20\n", fallback).InsideSteps == 0);
	for (const char* value : {"", "-1", "1.5", "many", "99999999999"})
	{
		CHECK(ReadChoice(std::string("inside=") + value + "\n", fallback).InsideSteps == 0);
	}
	// 지금 만들 수 있는 것보다 깊으면 가장 깊은 것과 같다.
	const Catalog catalog = WithBelt(Fast);
	CHECK(TilesOf(PlanOf(Inside(Product::SmartPlating, 4.0, 50), catalog)) == TilesOf(PlanOf(Inside(Product::SmartPlating, 4.0, 4), catalog)));
	CHECK(PlanOf(Inside(Product::Plastic, 20.0, 3), catalog).Placements.size() == PlanOf(Inside(Product::Plastic, 20.0, 0), catalog).Placements.size());
}

TEST_CASE("TC#601 넣는 재료의 선택은 다른 공장에 번지지 않는다")
{
	const Catalog catalog = WithBelt(Fast);
	const Request inside = Inside(Product::SmartPlating, 4.0, 4, 2);
	Request usual = inside;
	usual.InsideSteps = 0;
	const Feeder one = FeederFor(Product::IronPlate, 40.0, inside, catalog);
	const Feeder other = FeederFor(Product::IronPlate, 40.0, usual, catalog);
	CHECK(one.Wanted.InsideSteps == 0 && one.Factories == other.Factories && Near(one.Wanted.PerMinute, other.Wanted.PerMinute));
	SupplyRequest wanted;
	wanted.Goals = {{Product::SmartPlating, 4.0}};
	const SupplyPlan planned = PlanSupply(wanted, inside, catalog);
	const SupplyPlan expected = PlanSupply(wanted, usual, catalog);
	CHECK(!planned.Factories.empty() && planned.Factories.size() == expected.Factories.size());
	for (std::size_t index = 0; index < planned.Factories.size(); ++index)
	{
		CHECK(planned.Factories[index].Wanted.InsideSteps == 0 && planned.Factories[index].Factories == expected.Factories[index].Factories);
	}
}

TEST_CASE("TC#602 통합 공장도 건물과 토대와 설비만으로 짓는다")
{
	const Catalog catalog = WithBelt(Fast);
	for (std::int32_t storeys = 1; storeys <= 2; ++storeys)
	{
		const Request whole = Inside(Product::SmartPlating, 4.0, 4, storeys);
		const Plan built = PlanOf(whole, catalog);
		CHECK(built.HasWalls && built.HasRoof);
		for (const Connection& belt : built.Connections)
		{
			if (belt.Kind != Part::Belt || (belt.From.Placement && belt.To.Placement))
			{
				continue;
			}
			const bool isInlet = !belt.From.Placement;
			const double y = (isInlet ? belt.From : belt.To).Position.Y;
			const double x = isInlet ? 0.0 : built.DepthTiles * TileMeters;
			CHECK(std::any_of(built.Placements.begin(), built.Placements.end(), [&](const Placement& p) { return p.Kind == Part::BeltWall && Near(p.Position.X, x) && Near(p.Position.Y, y) && p.Position.Z < 4.0; }));
		}
		Request deck = whole;
		deck.WithBuilding = false;
		deck.Deck = true;
		const Plan open = PlanOf(deck, catalog);
		const auto floors = [](const Plan& plan, double least) { return std::count_if(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::Floor && p.Position.Z >= least; }); };
		CHECK(!open.HasWalls && !open.HasRoof && floors(open, 0.0) > 0 && open.Storeys == storeys);
		deck.OwnGround = true;
		const Plan bare = PlanOf(deck, catalog);
		CHECK(floors(bare, 0.0) == floors(open, 1.0) && bare.Connections.size() == open.Connections.size());
	}
}

TEST_CASE("TC#604 통합 공장의 자리를 찾은 뒤에는 어느 스레드에서 찾았든 안다")
{
	const Catalog catalog = WithBelt(Fast);
	// 다른 시험이 찾아 두지 않는 생산량이어야 한다.
	const Request wanted = Inside(Product::SmartPlating, 2.5, 3, 2);
	CHECK(!IsStackKnown(wanted, catalog));
	std::int32_t found = 0;
	std::thread([&] { found = static_cast<std::int32_t>(std::get<StackPick>(PickStack(wanted, catalog)).Layout.Placements.size()); }).join();
	CHECK(IsStackKnown(wanted, catalog));
	CHECK(found > 0 && std::get<StackPick>(PickStack(wanted, catalog)).Layout.Placements.size() == static_cast<std::size_t>(found));
	Request other = wanted;
	other.Storeys = 3;
	CHECK(!IsStackKnown(other, catalog));
}

TEST_CASE("TC#607 승강기의 재료는 길이를 반올림해 센다")
{
	CHECK(CostUnits(12.25, 2.0) == 6);
	CHECK(CostUnits(10.75, 2.0) == 5);
	CHECK(CostUnits(6.75, 2.0) == 3);
	CHECK(CostUnits(5.25, 2.0) == 3);
	CHECK(CostUnits(28.25, 2.0) == 14);
	CHECK(CostUnits(16.0, 2.0) == 8);
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }

TEST_CASE("TC#608 제조기 품목에도 넣을 재료가 있다")
{
	const Catalog catalog = WithBelt(Fast);
	for (const Product item : {Product::Computer, Product::HeavyFrame})
	{
		const std::int32_t deepest = MaxFlowDepth({item}, catalog);
		CHECK(deepest >= 1);
		for (std::int32_t steps = 1; steps <= deepest; ++steps)
		{
			const std::optional<FlowTree> tree = FlowTreeOf(Inside(item, RateOf(item, catalog), steps), steps, catalog, Fast);
			CHECK(tree && std::any_of(tree->Outside.begin(), tree->Outside.end(), [](const ItemFlow& one) { return one.Item == IdOf("Plastic"); }) == (item == Product::Computer));
		}
	}
}

TEST_CASE("TC#609 제조기 단계의 벨트는 맞는 재료를 나르고 겹치지 않는다")
{
	const Catalog catalog = WithBelt(Fast);
	CHECK(MaxFlowDepth({Product::Computer}, catalog) == 4);
	std::vector<Sample> samples;
	for (std::int32_t steps = 1; steps <= MaxFlowDepth({Product::Computer}, catalog); ++steps)
	{
		samples.push_back({Inside(Product::Computer, RateOf(Product::Computer, catalog), steps), Fast});
	}
	samples.push_back({Inside(Product::CrystalOscillator, RateOf(Product::CrystalOscillator, catalog), 1, 2), Fast});
	std::size_t planned = 0;
	for (const Sample& sample : samples)
	{
		const PlanResult result = MakePlan(sample.Wanted, catalog, Plenty());
		if (const Plan* plan = std::get_if<Plan>(&result))
		{
			++planned;
			CHECK(plan->StoreyMeters == 20.0 && plan->TopMeters == 20.0);
			CHECK(std::any_of(plan->Placements.begin(), plan->Placements.end(), [](const Placement& p) { return p.Kind == Part::Manufacturer; }));
			CheckBelts(sample, catalog, *plan);
			CheckRoom(sample, catalog, *plan);
		}
		else
		{
			CHECK(std::holds_alternative<TooLarge>(result));
		}
	}
	CHECK(planned >= 2);
}

TEST_CASE("TC#610 제조기가 없는 통합 공장은 그대로다")
{
	for (const auto& [belt, tiles] : {std::pair{Slow, std::array{108, 63, 54}}, std::pair{Fast, std::array{84, 55, 35}}})
	{
		for (std::int32_t storeys = 1; storeys <= MaxStoreys; ++storeys)
		{
			const Plan plan = PlanOf(Inside(Product::SmartPlating, 4.0, 4, storeys), WithBelt(belt));
			CHECK(plan.StoreyMeters == 16.0 && TilesOf(plan) == tiles[static_cast<std::size_t>(storeys - 1)]);
		}
	}
	CHECK(PlanOf(Inside(Product::Motor, 5.0, 9, 3), WithBelt(270.0)).StoreyMeters == 16.0);
}

TEST_CASE("TC#612 길을 낼 수 없는 단계는 고를 수 없고 고를 수 있는 단계는 지을 수 있다")
{
	const Catalog catalog = WithBelt(Fast);
	const std::pair<Product, std::int32_t> most[] = {{Product::AdaptiveControlUnit, 3}, {Product::AssemblyDirector, 3}, {Product::ThermalRocket, 3}, {Product::BallisticWarpDrive, 3}, {Product::RadioControlUnit, 4}, {Product::TurboMotor, 4}};
	for (const auto& [item, depth] : most)
	{
		CHECK(MaxFlowDepth({item}, catalog) == depth);
		for (std::int32_t steps = 1; steps <= depth; ++steps)
		{
			const PlanResult result = MakePlan(Inside(item, RateOf(item, catalog), steps), catalog, Plenty());
			const TooLarge* large = std::get_if<TooLarge>(&result);
			CHECK(std::holds_alternative<Plan>(result) || (large != nullptr && large->MaxPerMinute > 0.0));
		}
	}
}
