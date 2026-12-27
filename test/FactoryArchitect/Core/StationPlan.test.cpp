#include "StationPlan.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

using namespace FactoryArchitect;

namespace
{
Catalog Everything()
{
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	return catalog;
}

bool IsPlatform(const Placement& item) { return item.Kind == Part::FreightPlatform || item.Kind == Part::TrainStation; }

Plan Station(std::int32_t cars, bool right, bool asphalt = false) { return std::get<Plan>(MakeStation({cars, asphalt}, right, Everything())); }
}

TEST_CASE("TC#220 선로 끝에서 화물 플랫폼과 역이 한 줄로 놓인다")
{
	for (std::int32_t cars = 1; cars <= MaxStationCars; ++cars)
	{
		for (const bool right : {false, true})
		{
			std::vector<Placement> platforms;
			for (const Placement& item : Station(cars, right).Placements)
			{
				if (IsPlatform(item))
				{
					platforms.push_back(item);
				}
			}
			CHECK(static_cast<std::int32_t>(platforms.size()) == cars + 1);
			for (std::size_t index = 0; index < platforms.size(); ++index)
			{
				const Placement& item = platforms[index];
				const bool last = index + 1 == platforms.size();
				CHECK(item.Kind == (last ? Part::TrainStation : Part::FreightPlatform));
				CHECK(item.Facing == (last ? Direction::Back : right ? Direction::Right : Direction::Left));
				CHECK(std::abs(item.Position.X - (static_cast<double>(index) + 0.5) * PlatformMeters) < 1e-9);
				CHECK(std::abs(item.Position.Y - StationRail(right)) < 1e-9);
				CHECK(std::abs(item.Position.Z) < 1e-9);
			}
		}
	}
}

TEST_CASE("TC#221 바닥이 플랫폼 아래와 벨트 쪽 한 칸을 한 번씩 덮는다")
{
	for (std::int32_t cars = 1; cars <= MaxStationCars; ++cars)
	{
		for (const bool right : {false, true})
		{
			std::map<std::pair<std::int32_t, std::int32_t>, int> tiles;
			for (const Placement& item : Station(cars, right).Placements)
			{
				if (item.Kind == Part::Floor)
				{
					const double beside = (item.Position.Y - StationRail(right)) * (right ? 1.0 : -1.0);
					++tiles[{static_cast<std::int32_t>(std::floor(item.Position.X / TileMeters)), static_cast<std::int32_t>(std::floor(beside / TileMeters))}];
					CHECK(std::abs(item.Position.Z) < 1e-9);
				}
			}
			const std::int32_t length = 2 * (cars + 1);
			CHECK(static_cast<std::int32_t>(tiles.size()) == length * 5);
			for (std::int32_t x = 0; x < length; ++x)
			{
				for (std::int32_t y = -2; y < 3; ++y)
				{
					CHECK((tiles[{x, y}]) == 1);
				}
			}
			const RoadLayout layout = StationLayout(cars);
			CHECK(layout.WidthTiles == 5);
			CHECK(static_cast<std::int32_t>(layout.Slices.size()) == length);
			CHECK(layout.Levels.size() == layout.Slices.size() + 1);
		}
	}
}

TEST_CASE("TC#222 재료는 바닥과 화물 플랫폼과 역의 합이다")
{
	Catalog catalog = Everything();
	catalog.Cost[SlotOf(0, Part::Floor)] = {{0, 5}};
	catalog.Cost[SlotOf(0, Part::AsphaltFloor)] = {{1, 6}};
	catalog.Cost[SlotOf(0, Part::FreightPlatform)] = {{2, 7}};
	catalog.Cost[SlotOf(0, Part::TrainStation)] = {{2, 100}};
	for (std::int32_t cars = 1; cars <= MaxStationCars; ++cars)
	{
		for (const bool asphalt : {false, true})
		{
			std::map<ItemId, std::int32_t> cost;
			for (const ItemAmount& item : TotalCost(std::get<Plan>(MakeStation({cars, asphalt}, false, catalog)), catalog, 0))
			{
				cost[item.Item] += item.Amount;
			}
			const std::int32_t tiles = 10 * (cars + 1);
			CHECK(cost[0] == (asphalt ? 0 : tiles * 5));
			CHECK(cost[1] == (asphalt ? tiles * 6 : 0));
			CHECK(cost[2] == cars * 7 + 100);
		}
	}
}

TEST_CASE("TC#223 해제하지 않은 부품을 알린다")
{
	for (const Part missing : {Part::TrainStation, Part::FreightPlatform, Part::Floor, Part::AsphaltFloor})
	{
		Catalog catalog = Everything();
		catalog.Unlocked[SlotOf(0, missing)] = false;
		const auto made = MakeStation({2, missing == Part::AsphaltFloor}, false, catalog);
		const Locked* locked = std::get_if<Locked>(&made);
		CHECK(locked != nullptr);
		CHECK(locked != nullptr && std::get<Part>(locked->Missing) == missing);
	}
}

TEST_CASE("TC#227 벨트와 전력을 이을 자리가 고른 쪽에 있다")
{
	for (const bool right : {false, true})
	{
		const double side = right ? 1.0 : -1.0;
		for (const Placement& item : Station(2, right).Placements)
		{
			const std::vector<StationPort> ports = PortsOf(item);
			const auto count = [&](StationPort::Use kind) { return std::count_if(ports.begin(), ports.end(), [&](const StationPort& port) { return port.Kind == kind; }); };
			const bool freight = item.Kind == Part::FreightPlatform;
			CHECK(count(StationPort::Use::BeltIn) == (freight ? 2 : 0));
			CHECK(count(StationPort::Use::BeltOut) == (freight ? 2 : 0));
			CHECK(count(StationPort::Use::Power) == (IsPlatform(item) ? 1 : 0));
			for (const StationPort& port : ports)
			{
				const double beside = (port.At.Y - item.Position.Y) * side;
				CHECK(std::abs(port.At.X - item.Position.X) < PlatformMeters / 2.0);
				CHECK(!freight || beside > 15.9);
				if (port.Kind != StationPort::Use::Power)
				{
					// 게임의 플랫폼은 벨트 쪽에서 바라볼 때 들어오는 자리가 왼쪽이다.
					CHECK(std::abs(beside - 16.0) < 1e-9);
					CHECK(std::abs((port.At.X - item.Position.X) * side - (port.Kind == StationPort::Use::BeltOut ? 3.0 : -3.0)) < 1e-9);
				}
				CHECK(freight || port.At.Y - item.Position.Y > 16.0);
			}
		}
	}
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }
