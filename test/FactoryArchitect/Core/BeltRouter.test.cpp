#include "BeltRouter.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace FactoryArchitect;

namespace
{
// 폭 가운데 줄을 100 m 곧게 잇는다. clearUntil 너머는 옆이 좁아 병합기를 끼울 수 없다.
bool Route(double clearUntil, std::vector<Placement>& placements, std::vector<Connection>& connections)
{
	BeltRouter router(110.0, 20.0, 1, 16.0);
	for (double x = clearUntil; x < 100.0; x += BeltRouter::GridMeters)
	{
		router.Block({x, x + 0.2, 11.8, 12.0, 0.0, 16.0});
		router.Block({x, x + 0.2, 8.0, 8.2, 0.0, 16.0});
	}
	const GridPort from{{1, 5, 0}, Direction::Back, {std::nullopt, {2.0, 10.0, router.HeightOf(0)}}};
	const GridPort to{{50, 5, 0}, Direction::Back, {std::nullopt, {100.0, 10.0, router.HeightOf(0)}}};
	return router.Connect({from}, {to}, false, false).has_value() && router.Emit(placements, connections);
}
}

TEST_CASE("TC#613 50 m 를 넘는 벨트는 병합기로 나누고 나눌 자리가 없으면 그 배치를 쓰지 않는다")
{
	std::vector<Placement> placements;
	std::vector<Connection> connections;
	CHECK(Route(100.0, placements, connections));
	CHECK(!placements.empty());
	CHECK(std::all_of(connections.begin(), connections.end(), [](const Connection& belt) { return std::abs(belt.To.Position.X - belt.From.Position.X) <= 50.0; }));

	placements.clear();
	connections.clear();
	CHECK(!Route(30.0, placements, connections));
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }
