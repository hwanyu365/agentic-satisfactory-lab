#include "PipeLink.h"
#include "PlanChecks.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

using namespace FactoryArchitect;
using namespace PlanChecks;

namespace
{
LinkRoute RouteOver(double from, double to)
{
	const LinkOutlet outlet{{0.0, 0.0, from}, 1.0, 0.0};
	return std::get<LinkRoute>(RouteLink(outlet, LinkTarget{{90.0, 30.0, to}, 1.0, 0.0}));
}

TEST_CASE("TC#389 liquid reaches as high as its source or a pump lifts it")
{
	const std::vector<PipeSource> source{{2.0, 10.0}};
	CHECK(Near(LiftShort(source, RouteOver(2.0, 2.0), 2.0), 0.0));
	CHECK(Near(LiftShort(source, RouteOver(2.0, 12.0), 12.0), 0.0));
	CHECK(Near(LiftShort(source, RouteOver(2.0, 15.0), 15.0), 3.0));
	// 입구보다 위층의 기계가 높다.
	CHECK(Near(LiftShort(source, RouteOver(2.0, 8.0), 20.0), 8.0));
	// 출구가 건물 위쪽에 있어도 액체는 기계에서부터 오른다.
	CHECK(Near(LiftShort({{0.0, 10.0}}, RouteOver(13.0, 2.0), 2.0), 3.0));

	LinkRoute hill = RouteOver(2.0, 2.0);
	hill.Joints[hill.Joints.size() / 2].Z = 16.5;
	CHECK(Near(LiftShort(source, hill, 2.0), 4.5));
	CHECK(Near(LiftShort({{2.0, 10.0}, {5.0, 20.0}}, hill, 24.0), 0.0));
	CHECK(Near(LiftShort({{5.0, 20.0}, {2.0, 10.0}}, hill, 27.0), 2.0));
	CHECK(Near(LiftShort({}, hill, 400.0), 0.0));
}

TEST_CASE("TC#390 a pipe carries up to its limit and costs what the game counts")
{
	const auto expect = [](const PipeFlow& flow, double perMinute, double missing, double spare) { CHECK(Near(flow.PerMinute, perMinute) && Near(flow.Missing, missing) && Near(flow.Spare, spare)); };
	expect(FlowThrough(120.0, 90.0, 300.0), 120.0, 0.0, 30.0);
	expect(FlowThrough(120.0, 120.0, 300.0), 120.0, 0.0, 0.0);
	expect(FlowThrough(120.0, 200.0, 300.0), 120.0, 80.0, 0.0);
	expect(FlowThrough(500.0, 400.0, 300.0), 300.0, 100.0, 0.0);
	expect(FlowThrough(500.0, std::nullopt, 300.0), 300.0, 0.0, 0.0);

	Catalog catalog = FullCatalog();
	catalog.PipeMetersPerCost = 4.0;
	catalog.Cost[SlotOf(0, Part::Pipe)] = {{Plate, 2}, {Rod, 1}};
	catalog.PipePoleCost = {{Rod, 3}, {Cement, 1}};
	const LinkRoute route = RouteOver(2.0, 9.0);
	std::int32_t units = 0;
	for (const LinkBelt& pipe : BeltsOf(route))
	{
		units += RoundedUnits(pipe.Meters, 4.0);
	}
	const std::vector<ItemAmount> cost = PipeCost(route, 5, catalog);
	const auto amount = [&](ItemId item) {
		const auto found = std::find_if(cost.begin(), cost.end(), [&](const ItemAmount& one) { return one.Item == item; });
		return found != cost.end() ? found->Amount : 0;
	};
	CHECK(units > 10 && cost.size() == 3);
	CHECK(amount(Plate) == 2 * units && amount(Rod) == units + 15 && amount(Cement) == 5);
}
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }
