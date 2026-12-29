#include "Facade.h"
#include "PlanChecks.h"
#include "RailPlan.h"
#include "StationPlan.h"
#include "TestRunner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <iterator>
#include <map>
#include <numeric>
#include <optional>
#include <set>
#include <tuple>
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

namespace
{
Plan Yard(std::int32_t stops, const Catalog& catalog = Everything(), bool asphalt = false) { return std::get<Plan>(MakeYard({stops, asphalt}, catalog)); }

double YardWidth(std::int32_t stops) { return YardLayout(stops).WidthTiles * TileMeters; }

std::vector<Placement> Only(const Plan& plan, Part kind)
{
	std::vector<Placement> found;
	std::copy_if(plan.Placements.begin(), plan.Placements.end(), std::back_inserter(found), [&](const Placement& item) { return item.Kind == kind; });
	return found;
}
}

TEST_CASE("TC#229 정류장이 도로 옆 바닥 위에 32 m 간격으로 놓인다")
{
	for (std::int32_t stops = 1; stops <= MaxYardStops; ++stops)
	{
		const Plan plan = Yard(stops);
		std::map<std::pair<std::int32_t, std::int32_t>, int> tiles;
		for (const Placement& item : Only(plan, Part::Floor))
		{
			++tiles[{static_cast<std::int32_t>(std::floor(item.Position.X / TileMeters)), static_cast<std::int32_t>(std::floor(item.Position.Y / TileMeters))}];
			CHECK(std::abs(item.Position.Z) < 1e-9);
		}
		const std::int32_t width = 4 * stops + 2;
		CHECK(YardLayout(stops).WidthTiles == width);
		CHECK(static_cast<std::int32_t>(tiles.size()) == 4 * width);
		for (std::int32_t x = 0; x < 4; ++x)
		{
			for (std::int32_t y = 0; y < width; ++y)
			{
				CHECK((tiles[{x, y}]) == 1);
			}
		}
		const std::vector<Placement> stations = Only(plan, Part::TruckStation);
		CHECK(static_cast<std::int32_t>(stations.size()) == stops);
		for (std::size_t index = 0; index < stations.size(); ++index)
		{
			const Placement& item = stations[index];
			CHECK(item.Facing == Direction::Right);
			CHECK(index == 0 || std::abs(item.Position.Y - stations[index - 1].Position.Y - 32.0) < 1e-9);
			// 게임의 건물은 서는 자리에서 옆으로 -5.33~10.51 m, 뒤로 -2.43~11.97 m 를 차지한다.
			CHECK(item.Position.Y - 5.33 >= 16.0);
			CHECK(item.Position.Y + 10.51 <= YardWidth(stops) - 16.0);
			CHECK(item.Position.X - 2.43 >= TileMeters);
			CHECK(item.Position.X + 11.97 <= 3 * TileMeters);
		}
	}
}

TEST_CASE("TC#229 받침 기둥이 바닥 아래에 16 m 안쪽 간격으로 선다")
{
	for (std::int32_t stops = 1; stops <= MaxYardStops; ++stops)
	{
		const std::vector<RoadPost> posts = YardPosts(stops);
		for (const RoadPost& post : posts)
		{
			CHECK(post.X > PillarMeters / 2.0 - 1e-9 && post.X < 4 * TileMeters - PillarMeters / 2.0 + 1e-9);
			CHECK(post.Y > PillarMeters / 2.0 - 1e-9 && post.Y < YardWidth(stops) - PillarMeters / 2.0 + 1e-9);
			CHECK(std::abs(post.Top + 1.0) < 1e-9);
			CHECK(std::any_of(posts.begin(), posts.end(), [&](const RoadPost& other) { return other.X == post.X && std::abs(other.Y - post.Y) > 1.0 && std::abs(other.Y - post.Y) <= 16.0 + 1e-9; }));
		}
	}
}

TEST_CASE("TC#230 가장자리 전부가 같은 높이의 바닥에 닿을 때만 붙인다")
{
	const std::int32_t width = YardLayout(1).WidthTiles;
	std::vector<LocalFloor> road;
	for (std::int32_t y = 0; y < width; ++y)
	{
		road.push_back({-1, y, 5.0});
		road.push_back({-2, y, 5.0});
	}
	CHECK(BesideFloor(road, width, 5.0));
	CHECK(!BesideFloor(road, width, 6.0));
	CHECK(!BesideFloor(road, width + 1, 5.0));
	CHECK(!BesideFloor({}, width, 5.0));
	for (std::int32_t y = 0; y < width; ++y)
	{
		std::vector<LocalFloor> sloped = road;
		sloped[static_cast<std::size_t>(y) * 2].Top = 5.5;
		CHECK(!BesideFloor(sloped, width, 5.0));
		std::vector<LocalFloor> broken = road;
		broken.erase(broken.begin() + y * 2);
		CHECK(!BesideFloor(broken, width, 5.0));
	}
}

namespace
{
// 원점에서 yaw 쪽으로 곧게 뻗은 도로.
struct Street
{
	double Yaw = 0.0;
	std::vector<FloorTile> Floors;

	Street(double yaw, std::int32_t length, std::int32_t width) : Yaw(yaw)
	{
		for (std::int32_t along = 0; along < length; ++along)
		{
			for (std::int32_t across = 0; across < width; ++across)
			{
				const Vector at = At((along + 0.5) * TileMeters, (across + 0.5) * TileMeters);
				Floors.push_back({at.X, at.Y, 5.0, yaw});
			}
		}
	}

	Vector At(double along, double across) const
	{
		const double turn = Yaw * 3.14159265358979323846 / 180.0;
		return {along * std::cos(turn) - across * std::sin(turn), along * std::sin(turn) + across * std::cos(turn), 5.0};
	}

	std::optional<YardSpot> Find(double along, double across, std::int32_t stops, bool other = false, const std::function<bool(const SitePose&)>& open = [](const SitePose&) { return true; }) const
	{
		const Vector at = At(along, across);
		return FindYard(Floors, *FloorUnder(Floors, at.X, at.Y, at.Z), at.X, at.Y, stops, other, open);
	}

	// 정류장의 바닥이 도로에서 차지하는 구간.
	std::pair<double, double> Along(const SitePose& pose, std::int32_t stops) const
	{
		const double back = -Yaw * 3.14159265358979323846 / 180.0;
		const double from = pose.X * std::cos(back) - pose.Y * std::sin(back);
		const double width = YardLayout(stops).WidthTiles * TileMeters;
		return std::cos((pose.Yaw - Yaw - 90.0) * 3.14159265358979323846 / 180.0) > 0.0 ? std::pair(from - width, from) : std::pair(from, from + width);
	}

	double Across(const SitePose& pose) const
	{
		const double back = -Yaw * 3.14159265358979323846 / 180.0;
		return pose.X * std::sin(back) + pose.Y * std::cos(back);
	}
};
}

TEST_CASE("TC#239 가까운 쪽 가장자리의 빈 곳에 맞춘다")
{
	const auto near = [](double left, double right) { return std::abs(left - right) < 1e-6; };
	for (const double yaw : {0.0, 30.0, 90.0, 215.0})
	{
		const Street road(yaw, 20, 2);
		for (std::int32_t stops = 1; stops <= MaxYardStops; ++stops)
		{
			const double width = YardLayout(stops).WidthTiles * TileMeters;
			for (const bool far : {false, true})
			{
				const double across = far ? 14.0 : 2.0;
				const std::optional<YardSpot> spot = road.Find(81.0, across, stops);
				CHECK(spot && spot->Open && near(spot->Top, 5.0));
				CHECK(spot && near(road.Across(spot->Pose), far ? 16.0 : 0.0));
				CHECK(spot && std::abs(road.Along(spot->Pose, stops).first + width / 2.0 - 81.0) <= TileMeters / 2.0 + 1e-6);
				const std::optional<YardSpot> other = road.Find(81.0, across, stops, true);
				CHECK(other && near(road.Across(other->Pose), far ? 0.0 : 16.0));
			}
			const std::optional<YardSpot> first = road.Find(1.0, 2.0, stops);
			CHECK(first && near(road.Along(first->Pose, stops).first, 0.0));
			const std::optional<YardSpot> last = road.Find(159.0, 2.0, stops);
			CHECK(last && near(road.Along(last->Pose, stops).second, 160.0));
			const std::optional<YardSpot> moved = road.Find(81.0, 2.0, stops, false, [&](const SitePose& pose) { return near(road.Along(pose, stops).first, 88.0 - width / 2.0); });
			CHECK(moved && moved->Open && near(road.Along(moved->Pose, stops).first, 88.0 - width / 2.0));
			const std::optional<YardSpot> shut = road.Find(81.0, 2.0, stops, false, [](const SitePose&) { return false; });
			CHECK(shut && !shut->Open);
			const std::int32_t tiles = YardLayout(stops).WidthTiles;
			CHECK(Street(yaw, tiles, 1).Find(4.0, 2.0, stops));
			CHECK(!Street(yaw, tiles - 1, 1).Find(4.0, 2.0, stops));
		}
	}
}

TEST_CASE("TC#239 막힌 자리에서는 조준한 곳에 더 가까운 옆칸으로 옮긴다")
{
	const Street road(30.0, 20, 2);
	for (std::int32_t stops = 1; stops <= MaxYardStops; ++stops)
	{
		const double width = YardLayout(stops).WidthTiles * TileMeters;
		// 칸의 왼쪽 반과 오른쪽 반.
		for (const double along : {81.0, 87.0})
		{
			for (const double across : {2.0, 14.0})
			{
				const auto middle = [&](const SitePose& pose) { return road.Along(pose, stops).first + width / 2.0; };
				const std::optional<YardSpot> first = road.Find(along, across, stops);
				const std::optional<YardSpot> next = road.Find(along, across, stops, false, [&](const SitePose& pose) { return std::abs(middle(pose) - middle(first->Pose)) > 1.0; });
				CHECK(next && next->Open && std::abs(middle(next->Pose) - along) <= TileMeters);
			}
		}
	}
}

TEST_CASE("TC#239 도로의 끝을 조준해도 미리보기가 모으는 범위의 바닥으로 자리를 찾는다")
{
	for (std::int32_t stops = 1; stops <= MaxYardStops; ++stops)
	{
		for (const double along : {0.5, 159.5})
		{
			Street road(30.0, 20, 3);
			const Vector aim = road.At(along, 23.5);
			std::erase_if(road.Floors, [&](const FloorTile& floor) { return std::hypot(floor.X - aim.X, floor.Y - aim.Y) > YardReach; });
			CHECK(road.Find(along, 23.5, stops));
			CHECK(road.Find(along, 23.5, stops, true));
		}
	}
}

TEST_CASE("TC#239 가까운 쪽에 자리가 없으면 자리가 있는 다른 쪽에 붙는다")
{
	Street road(0.0, 20, 2);
	std::erase_if(road.Floors, [](const FloorTile& floor) { return floor.Y < TileMeters && floor.X > 3 * TileMeters; });
	const std::optional<YardSpot> spot = road.Find(4.0, 1.0, 1);
	CHECK(spot && spot->Open && std::abs(road.Across(spot->Pose) - 16.0) < 1e-6);
}

TEST_CASE("TC#239 가까운 쪽이 모두 막히면 비어 있는 다른 쪽에 붙는다")
{
	for (const double yaw : {0.0, 30.0})
	{
		const Street road(yaw, 20, 2);
		for (const double blocked : {0.0, 16.0})
		{
			const auto open = [&](const SitePose& pose) { return std::abs(road.Across(pose) - blocked) > 1.0; };
			const double aim = blocked > 0.0 ? 14.0 : 2.0;
			const std::optional<YardSpot> spot = road.Find(81.0, aim, 1, false, open);
			CHECK(spot && spot->Open && std::abs(road.Across(spot->Pose) - (16.0 - blocked)) < 1e-6);
			const std::optional<YardSpot> other = road.Find(81.0, aim, 1, true, open);
			CHECK(other && !other->Open && std::abs(road.Across(other->Pose) - blocked) < 1e-6);
		}
	}
}

TEST_CASE("TC#239 바깥에 바닥이 이어진 가장자리에는 붙지 않는다")
{
	// 도로의 한쪽에 정류장의 바닥이 붙어 있다. 정류장의 옆면은 도로와 이어져 정류장 하나가 들어갈 만큼 길다.
	Street road(0.0, 20, 6);
	std::erase_if(road.Floors, [](const FloorTile& floor) { return floor.Y > 2 * TileMeters && (floor.X < 6 * TileMeters || floor.X > 12 * TileMeters); });
	const auto open = [&](const SitePose& pose) { return std::abs(road.Across(pose) - 48.0) > 1.0; };
	const std::optional<YardSpot> spot = road.Find(76.0, 44.0, 1, false, open);
	CHECK(spot && !spot->Open && std::abs(road.Across(spot->Pose) - 48.0) < 1e-6);
}

TEST_CASE("TC#239 도로에 이어진 다른 바닥을 가로지르지 않는다")
{
	for (const std::int32_t deep : {4, 8})
	{
		// 폭 16 m 인 도로의 한쪽에 정류장이나 공장의 바닥이 붙어 있다.
		const Street road(30.0, 20, 2 + deep);
		CHECK(road.Find(60.0, 2.0, 1));
		CHECK(!road.Find(60.0, 2.0, 1, true));
		const std::optional<YardSpot> near = road.Find(60.0, 14.0, 1);
		CHECK(near && std::abs(road.Across(near->Pose)) < 1e-6);
	}
}

TEST_CASE("TC#231 양 끝의 16 m 로 드나든다")
{
	for (std::int32_t stops = 1; stops <= MaxYardStops; ++stops)
	{
		const std::vector<RoadMouth> mouths = YardMouths(stops);
		CHECK(mouths.size() == 2);
		CHECK(std::abs(mouths[0].At.Y - 8.0) < 1e-9);
		CHECK(std::abs(mouths[1].At.Y - (YardWidth(stops) - 8.0)) < 1e-9);
		CHECK(mouths[1].At.Y - mouths[0].At.Y >= 32.0);
		for (const RoadMouth& mouth : mouths)
		{
			CHECK(mouth.Into == Direction::Front);
			CHECK(std::abs(mouth.At.X) < 1e-9);
			CHECK(std::abs(mouth.At.Z) < 1e-9);
		}
	}
}

TEST_CASE("TC#231 가로등이 선 도로에서도 두 자리가 함께 비는 곳이 있다")
{
	constexpr double Clear = 6.5;
	constexpr double LampSpacing = 32.0;
	for (std::int32_t stops = 1; stops <= MaxYardStops; ++stops)
	{
		// 가로등은 칸의 가운데나 경계에 선다.
		for (const double shift : {0.0, 4.0})
		{
			int open = 0;
			for (double slide = 0.0; slide < LampSpacing; slide += TileMeters)
			{
				const std::vector<RoadMouth> mouths = YardMouths(stops);
				open += std::all_of(mouths.begin(), mouths.end(), [&](const RoadMouth& mouth) {
					const double off = std::fmod(mouth.At.Y + slide + shift, LampSpacing);
					return std::min(off, LampSpacing - off) > Clear;
				});
			}
			CHECK(open > 0);
		}
	}
}

TEST_CASE("TC#232 난간은 바깥 옆면에만 선다")
{
	for (std::int32_t stops = 1; stops <= MaxYardStops; ++stops)
	{
		const std::vector<Placement> barriers = Only(Yard(stops), Part::Barrier);
		CHECK(!barriers.empty());
		CHECK(std::count_if(barriers.begin(), barriers.end(), [](const Placement& item) { return item.Facing == Direction::Left; }) * 2 == static_cast<std::ptrdiff_t>(barriers.size()));
		for (const Placement& item : barriers)
		{
			CHECK(item.Facing == Direction::Left ? item.Position.Y < 1.0 : item.Facing == Direction::Right && item.Position.Y > YardWidth(stops) - 1.0);
			CHECK(item.Position.X > 0.0);
			CHECK(item.Position.X < 3 * TileMeters);
		}
	}
	Catalog bare = Everything();
	bare.Unlocked[SlotOf(0, Part::Barrier)] = false;
	CHECK(Only(Yard(1, bare), Part::Barrier).empty());
	CHECK(Only(Yard(1, bare), Part::TruckStation).size() == 1);
}

TEST_CASE("TC#233 정류장의 재료는 바닥과 난간과 정류장의 합이다")
{
	Catalog catalog = Everything();
	catalog.Cost[SlotOf(0, Part::Floor)] = {{0, 5}};
	catalog.Cost[SlotOf(0, Part::AsphaltFloor)] = {{1, 6}};
	catalog.Cost[SlotOf(0, Part::Barrier)] = {{2, 1}};
	catalog.Cost[SlotOf(0, Part::TruckStation)] = {{3, 100}};
	for (std::int32_t stops = 1; stops <= MaxYardStops; ++stops)
	{
		for (const bool asphalt : {false, true})
		{
			std::map<ItemId, std::int32_t> cost;
			for (const ItemAmount& item : TotalCost(Yard(stops, catalog, asphalt), catalog, 0))
			{
				cost[item.Item] += item.Amount;
			}
			const std::int32_t tiles = 4 * (4 * stops + 2);
			CHECK(cost[0] == (asphalt ? 0 : tiles * 5));
			CHECK(cost[1] == (asphalt ? tiles * 6 : 0));
			CHECK(cost[2] == 12);
			CHECK(cost[3] == stops * 100);

			catalog.Cost[SlotOf(0, Part::Pillar)] = {{4, 7}};
			const std::vector<ItemAmount> standing = WithRefund(TotalCost(Yard(stops, catalog, asphalt), catalog, 9), catalog.Cost[SlotOf(0, Part::Barrier)], 8);
			catalog.Cost[SlotOf(0, Part::Pillar)].clear();
			const auto amount = [&](ItemId id) { return std::accumulate(standing.begin(), standing.end(), 0, [&](std::int32_t sum, const ItemAmount& item) { return sum + (item.Item == id ? item.Amount : 0); }); };
			CHECK(amount(4) == 63);
			CHECK(amount(2) == 4);
			CHECK(amount(3) == stops * 100);
		}
	}
}

TEST_CASE("TC#234 정류장에 드는 해제하지 않은 부품을 알린다")
{
	for (const Part missing : {Part::TruckStation, Part::Floor, Part::AsphaltFloor})
	{
		Catalog catalog = Everything();
		catalog.Unlocked[SlotOf(0, missing)] = false;
		const auto made = MakeYard({2, missing == Part::AsphaltFloor}, catalog);
		const Locked* locked = std::get_if<Locked>(&made);
		CHECK(locked != nullptr);
		CHECK(locked != nullptr && std::get<Part>(locked->Missing) == missing);
	}
}

TEST_CASE("TC#235 정류장에서 이을 자리가 도로 반대편에 있다")
{
	for (const Placement& item : Only(Yard(3), Part::TruckStation))
	{
		const std::vector<StationPort> ports = PortsOf(item);
		const auto count = [&](StationPort::Use kind) { return std::count_if(ports.begin(), ports.end(), [&](const StationPort& port) { return port.Kind == kind; }); };
		CHECK(count(StationPort::Use::BeltIn) == 2);
		CHECK(count(StationPort::Use::BeltOut) == 2);
		CHECK(count(StationPort::Use::Fuel) == 1);
		CHECK(count(StationPort::Use::Power) == 1);
		for (const StationPort& port : ports)
		{
			CHECK(port.At.X - item.Position.X > 9.9);
			CHECK(port.At.X < 3 * TileMeters);
			const double along = port.At.Y - item.Position.Y;
			CHECK(port.Kind != StationPort::Use::Fuel || std::abs(along - 7.0) < 1e-9);
			CHECK(port.Kind != StationPort::Use::BeltIn || std::abs(along - 3.0) < 1e-9);
			CHECK(port.Kind != StationPort::Use::BeltOut || std::abs(along + 3.0) < 1e-9);
		}
	}
}

TEST_CASE("TC#382 길과 역에 드는 해제하지 않은 부품을 한 번에 모두 알린다")
{
	RoadLayout hill = StationLayout(2, false);
	for (std::size_t index = 1; index < hill.Levels.size(); ++index)
	{
		hill.Levels[index] = index < 3 ? 1 : 3;
	}
	for (const bool asphalt : {false, true})
	{
		RoadRequest road;
		road.Asphalt = asphalt;
		RailRequest rail;
		rail.Asphalt = asphalt;
		using PlanChecks::TellsAllLocked;
		CHECK(TellsAllLocked(Everything(), [&](const Catalog& catalog) { return MakeRoad(hill, road, catalog); }));
		CHECK(TellsAllLocked(Everything(), [&](const Catalog& catalog) { return MakeRail(hill, rail, catalog); }));
		CHECK(TellsAllLocked(Everything(), [&](const Catalog& catalog) { return MakeLoop(rail, catalog); }));
		CHECK(TellsAllLocked(Everything(), [&](const Catalog& catalog) { return MakeStation({2, asphalt}, false, catalog); }));
		CHECK(TellsAllLocked(Everything(), [&](const Catalog& catalog) { return MakeYard({2, asphalt}, catalog); }));
	}
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }

namespace
{
struct Box
{
	Vector From;
	Vector To;
};

bool Touch(const Box& a, const Box& b)
{
	constexpr double Slack = 0.01;
	return a.From.X < b.To.X - Slack && b.From.X < a.To.X - Slack && a.From.Y < b.To.Y - Slack && b.From.Y < a.To.Y - Slack && a.From.Z < b.To.Z - Slack && b.From.Z < a.To.Z - Slack;
}

bool IsRoof(Part kind) { return kind >= Part::FlatRoof && kind <= Part::SteepRoof; }

bool IsWall(Part kind) { return kind >= Part::Wall && kind <= Part::SteepTriangleHighRight; }

double WallHeight(Part kind)
{
	switch (kind)
	{
	case Part::LowWall:
	case Part::GentleTriangleHighLeft:
	case Part::GentleTriangleHighRight: return 1.0;
	case Part::TriangleHighLeft:
	case Part::TriangleHighRight: return 2.0;
	default: return WallMeters;
	}
}

// 벽과 받침이 차지하는 자리.
std::vector<Box> Solids(const Plan& plan)
{
	constexpr double HalfWall = 0.25;
	constexpr double HalfPost = 0.5;
	std::vector<Box> solids;
	for (const Placement& item : plan.Placements)
	{
		if (IsWall(item.Kind))
		{
			const bool across = item.Facing == Direction::Front || item.Facing == Direction::Back;
			const double x = across ? HalfWall : TileMeters / 2.0;
			const double y = across ? TileMeters / 2.0 : HalfWall;
			solids.push_back({{item.Position.X - x, item.Position.Y - y, item.Position.Z}, {item.Position.X + x, item.Position.Y + y, item.Position.Z + WallHeight(item.Kind)}});
		}
	}
	for (const BeamLine& post : plan.Beams)
	{
		CHECK(post.From.X == post.To.X && post.From.Y == post.To.Y && post.To.Z > post.From.Z);
		solids.push_back({{post.From.X - HalfPost, post.From.Y - HalfPost, post.From.Z}, {post.To.X + HalfPost, post.To.Y + HalfPost, post.To.Z}});
	}
	return solids;
}

bool AnyTouches(const std::vector<Box>& solids, const Box& box)
{
	return std::any_of(solids.begin(), solids.end(), [&](const Box& solid) { return Touch(solid, box); });
}

// 반지름이 half 인 물건이 두 점 사이를 곧게 지난다.
bool IsBlocked(const std::vector<Box>& solids, const Vector& from, const Vector& to, double half, double height)
{
	constexpr int Steps = 400;
	for (int step = 0; step <= Steps; ++step)
	{
		const double t = static_cast<double>(step) / Steps;
		const Vector at{from.X + (to.X - from.X) * t, from.Y + (to.Y - from.Y) * t, from.Z + (to.Z - from.Z) * t};
		const auto touches = [&](const Box& solid) {
			const double x = std::max({solid.From.X - at.X, at.X - solid.To.X, 0.0});
			const double y = std::max({solid.From.Y - at.Y, at.Y - solid.To.Y, 0.0});
			return std::hypot(x, y) < half && solid.From.Z < at.Z + height && at.Z < solid.To.Z;
		};
		if (std::any_of(solids.begin(), solids.end(), touches))
		{
			return true;
		}
	}
	return false;
}

bool IsCovered(const Plan& plan, double x, double y)
{
	return std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& item) { return IsRoof(item.Kind) && std::abs(item.Position.X - x) < 0.01 && std::abs(item.Position.Y - y) < 0.01; });
}

double LowestRoof(const Plan& plan)
{
	double lowest = 1000.0;
	for (const Placement& item : plan.Placements)
	{
		lowest = IsRoof(item.Kind) ? std::min(lowest, item.Position.Z) : lowest;
	}
	return lowest;
}

std::ptrdiff_t FloorsOf(const Plan& plan)
{
	return std::count_if(plan.Placements.begin(), plan.Placements.end(), [](const Placement& item) { return item.Kind == Part::Floor; });
}

Plan HallStation(std::int32_t cars, bool right, std::size_t style, std::size_t shape, const Catalog& catalog = Everything()) { return std::get<Plan>(MakeStation({cars, false, {true, style, shape}}, right, catalog)); }

Plan HallYard(std::int32_t stops, std::size_t style, std::size_t shape, const Catalog& catalog = Everything()) { return std::get<Plan>(MakeYard({stops, false, {true, style, shape}}, catalog)); }

template <typename Check>
void EveryHall(const Check& check)
{
	for (std::size_t style = 0; style < Styles().size(); ++style)
	{
		for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
		{
			check(style, shape);
		}
	}
}

std::vector<Placement> StopsOf(const Plan& plan)
{
	std::vector<Placement> stops;
	std::copy_if(plan.Placements.begin(), plan.Placements.end(), std::back_inserter(stops), [](const Placement& item) { return item.Kind == Part::TruckStation; });
	return stops;
}

Catalog Priced()
{
	Catalog catalog = Everything();
	for (std::size_t slot = 0; slot < catalog.Cost.size(); ++slot)
	{
		catalog.Cost[slot] = {{static_cast<ItemId>(slot + 1), 1}};
	}
	catalog.BeamMetersPerCost = 4.0;
	return catalog;
}
}

TEST_CASE("TC#447 유체 역은 같은 자리에 유체 플랫폼을 놓고 파이프로 잇는다")
{
	for (std::int32_t cars = 1; cars <= MaxStationCars; ++cars)
	{
		for (const bool right : {false, true})
		{
			const Plan solid = Station(cars, right);
			const Plan fluid = std::get<Plan>(MakeStation({cars, false, {}, true}, right, Everything()));
			CHECK(fluid.Placements.size() == solid.Placements.size());
			for (std::size_t index = 0; index < std::min(fluid.Placements.size(), solid.Placements.size()); ++index)
			{
				const Placement& one = fluid.Placements[index];
				const Placement& other = solid.Placements[index];
				CHECK(one.Kind == (other.Kind == Part::FreightPlatform ? Part::FluidPlatform : other.Kind));
				CHECK(one.Position.X == other.Position.X && one.Position.Y == other.Position.Y && one.Position.Z == other.Position.Z && one.Facing == other.Facing);
			}
			const double side = right ? 1.0 : -1.0;
			for (const Placement& item : Only(fluid, Part::FluidPlatform))
			{
				std::multiset<std::tuple<StationPort::Use, double, double, double>> ports;
				for (const StationPort& port : PortsOf(item))
				{
					ports.insert({port.Kind, (port.At.X - item.Position.X) * side, (port.At.Y - item.Position.Y) * side, port.At.Z});
				}
				using Use = StationPort::Use;
				CHECK((ports == std::multiset<std::tuple<Use, double, double, double>>{{Use::PipeIn, -3.0, 16.0, 1.75}, {Use::PipeIn, -3.0, 16.0, 5.75}, {Use::PipeOut, 3.0, 16.0, 1.75}, {Use::PipeOut, 3.0, 16.0, 5.75}, {Use::Power, 0.0, 20.25, 16.65}}));
			}
		}
	}
}

TEST_CASE("TC#448 유체 정류장은 같은 자리에 놓고 유체는 파이프로, 연료는 벨트로 잇는다")
{
	for (std::int32_t stops = 1; stops <= MaxYardStops; ++stops)
	{
		const Plan solid = Yard(stops);
		const Plan fluid = std::get<Plan>(MakeYard({stops, false, {}, true}, Everything()));
		CHECK(fluid.Placements.size() == solid.Placements.size());
		for (std::size_t index = 0; index < std::min(fluid.Placements.size(), solid.Placements.size()); ++index)
		{
			const Placement& one = fluid.Placements[index];
			const Placement& other = solid.Placements[index];
			CHECK(one.Kind == (other.Kind == Part::TruckStation ? Part::FluidTruckStation : other.Kind));
			CHECK(one.Position.X == other.Position.X && one.Position.Y == other.Position.Y && one.Position.Z == other.Position.Z && one.Facing == other.Facing);
		}
		for (const Placement& item : Only(fluid, Part::FluidTruckStation))
		{
			std::multiset<std::tuple<StationPort::Use, int, int>> ports;
			for (const StationPort& port : PortsOf(item))
			{
				CHECK(port.At.X - item.Position.X > 9.9 && port.At.X < 3 * TileMeters);
				ports.insert({port.Kind, static_cast<int>(std::lround((port.At.Y - item.Position.Y) * 10.0)), static_cast<int>(std::lround(port.At.Z * 10.0))});
			}
			using Use = StationPort::Use;
			CHECK((ports == std::multiset<std::tuple<Use, int, int>>{{Use::Fuel, 70, 10}, {Use::PipeIn, 30, 18}, {Use::PipeIn, 30, 38}, {Use::PipeOut, -30, 18}, {Use::PipeOut, -30, 38}, {Use::Power, -25, 107}}));
		}
	}
}

TEST_CASE("TC#449 유체 부품을 해제하지 않았으면 그 부품만 알리고, 건물 받침은 파이프 자리를 비킨다")
{
	for (const Part missing : {Part::FluidPlatform, Part::FluidTruckStation})
	{
		Catalog catalog = Everything();
		catalog.Unlocked[SlotOf(0, missing)] = false;
		const auto make = [&](bool fluid) { return missing == Part::FluidPlatform ? MakeStation({2, false, {}, fluid}, false, catalog) : MakeYard({2, false, {}, fluid}, catalog); };
		const auto made = make(true);
		const Locked* locked = std::get_if<Locked>(&made);
		CHECK(locked != nullptr && std::get<Part>(locked->Missing) == missing);
		CHECK(std::holds_alternative<Plan>(make(false)));
	}
	Catalog solidLocked = Everything();
	solidLocked.Unlocked[SlotOf(0, Part::FreightPlatform)] = solidLocked.Unlocked[SlotOf(0, Part::TruckStation)] = false;
	CHECK(std::holds_alternative<Plan>(MakeStation({2, false, {}, true}, false, solidLocked)));
	CHECK(std::holds_alternative<Plan>(MakeYard({2, false, {}, true}, solidLocked)));
	for (const bool open : {false, true})
	{
		const auto posts = [&](bool fluid) { return std::get<Plan>(MakeYard({3, false, {true, 0, 0, open}, fluid}, Everything())).Beams.size(); };
		CHECK(posts(true) == posts(false));
	}
}

TEST_CASE("TC#240 건물을 고르지 않으면 벽, 지붕, 받침이 없다")
{
	for (std::int32_t count = 1; count <= MaxStationCars; ++count)
	{
		for (const Plan& plan : {Station(count, false), Station(count, true), std::get<Plan>(MakeYard({std::min(count, MaxYardStops), false}, Everything()))})
		{
			CHECK(plan.Beams.empty());
			CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& item) { return IsWall(item.Kind) || IsRoof(item.Kind); }));
		}
	}
	CHECK(StationLayout(2).WidthTiles == 5 && StationRail(false) == 24.0 && StationRail(true) == 16.0);
}

TEST_CASE("TC#241 역의 건물은 플랫폼과 기차를 비켜 모든 칸을 덮는다")
{
	for (std::int32_t cars = 1; cars <= MaxStationCars; ++cars)
	{
		for (const bool right : {false, true})
		{
			EveryHall([&](std::size_t style, std::size_t shape) {
				const Plan plan = HallStation(cars, right, style, shape);
				const std::vector<Box> solids = Solids(plan);
				const double rail = StationRail(right, true);
				const RoadLayout bed = StationLayout(cars, true);
				const double length = static_cast<double>(bed.Slices.size()) * TileMeters;
				CHECK(rail == 24.0 && bed.WidthTiles == 6);
				CHECK(!solids.empty() && plan.HeightMeters >= 24.0 && LowestRoof(plan) >= 24.0);
				CHECK(!AnyTouches(solids, {{-8.0, rail - 3.0, 0.0}, {length + 8.0, rail + 3.0, 7.0}}));
				for (const Placement& item : plan.Placements)
				{
					if (IsPlatform(item))
					{
						const bool isStation = item.Kind == Part::TrainStation;
						CHECK(item.Position.Y == rail);
						CHECK(!AnyTouches(solids, {{item.Position.X - (isStation ? 9.43 : 8.0), rail - 17.14, 0.0}, {item.Position.X + 8.01, rail + 17.14, isStation ? 20.7 : 20.14}}));
					}
				}
				for (std::int32_t x = 0; x < length / TileMeters; ++x)
				{
					for (std::int32_t y = 0; y < bed.WidthTiles; ++y)
					{
						CHECK(IsCovered(plan, (x + 0.5) * TileMeters, (y + 0.5) * TileMeters));
					}
				}
			});
		}
	}
}

TEST_CASE("TC#444 지붕만 덮으면 처마까지 벽이 없고 기둥과 보가 지붕을 받친다")
{
	const auto check = [](const Plan& plan, const Plan& walled, double eaves, double fromX, double toX, double width, const std::vector<Box>& clear) {
		CHECK(plan.HeightMeters == walled.HeightMeters && FloorsOf(plan) == FloorsOf(walled));
		const auto roofs = [](const Plan& from) { return std::count_if(from.Placements.begin(), from.Placements.end(), [](const Placement& item) { return IsRoof(item.Kind); }); };
		CHECK(roofs(plan) > 0 && roofs(plan) == roofs(walled));
		CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& item) { return IsWall(item.Kind) && item.Position.Z < eaves; }));
		const auto above = [&](const Plan& from) {
			std::multiset<std::tuple<Part, double, double, double, Direction>> walls;
			for (const Placement& item : from.Placements)
			{
				if (IsWall(item.Kind) && item.Position.Z >= eaves)
				{
					walls.insert({item.Kind, item.Position.X, item.Position.Y, item.Position.Z, item.Facing});
				}
			}
			return walls;
		};
		CHECK(above(plan) == above(walled));
		int corners = 0;
		int ties = 0;
		bool isClear = true;
		for (const BeamLine& beam : plan.Beams)
		{
			const bool isPost = beam.From.X == beam.To.X && beam.From.Y == beam.To.Y;
			CHECK(isPost ? beam.From.Z == 0.0 && beam.To.Z == eaves : beam.From.Z == beam.To.Z && beam.From.Z > eaves - 1.0 && beam.From.Z < eaves);
			CHECK(std::hypot(beam.To.X - beam.From.X, beam.To.Y - beam.From.Y, beam.To.Z - beam.From.Z) <= 40.0);
			corners += isPost && (beam.From.X == fromX || beam.From.X == toX) && (beam.From.Y == 0.0 || beam.From.Y == width) ? 1 : 0;
			ties += isPost ? 0 : 1;
			const Box body{{std::min(beam.From.X, beam.To.X) - 0.5, std::min(beam.From.Y, beam.To.Y) - 0.5, std::min(beam.From.Z, beam.To.Z) - (isPost ? 0.0 : 0.5)}, {std::max(beam.From.X, beam.To.X) + 0.5, std::max(beam.From.Y, beam.To.Y) + 0.5, std::max(beam.From.Z, beam.To.Z)}};
			isClear = isClear && !AnyTouches(clear, body);
		}
		CHECK(corners == 4 && ties >= 4 && isClear);
	};
	EveryHall([&](std::size_t style, std::size_t shape) {
		for (const std::int32_t count : {1, 3})
		{
			for (const bool right : {false, true})
			{
				const Plan plan = std::get<Plan>(MakeStation({count, false, {true, style, shape, true}}, right, Everything()));
				const double length = static_cast<double>(StationLayout(count, true).Slices.size()) * TileMeters;
				check(plan, HallStation(count, right, style, shape), 24.0, 0.0, length, 48.0, {{{-8.0, 24.0 - 17.14, 0.0}, {length + 8.0, 24.0 + 17.14, 20.7}}});
			}
			const Plan yard = std::get<Plan>(MakeYard({count, false, {true, style, shape, true}}, Everything()));
			const double width = YardLayout(count).WidthTiles * TileMeters;
			std::vector<Box> clear{{{0.0, 1.0, 0.0}, {TileMeters + 1.0, width - 1.0, 12.5}}};
			for (const Placement& stop : StopsOf(yard))
			{
				for (const StationPort& port : PortsOf(stop))
				{
					clear.push_back({{port.At.X, port.At.Y - 1.0, port.At.Z}, {40.0, port.At.Y + 1.0, port.At.Z + 1.0}});
				}
			}
			check(yard, HallYard(count, style, shape), 16.0, TileMeters, 4 * TileMeters, width, clear);
			const auto barriers = [](const Plan& from) { return std::count_if(from.Placements.begin(), from.Placements.end(), [](const Placement& item) { return item.Kind == Part::Barrier; }); };
			CHECK(barriers(yard) == barriers(std::get<Plan>(MakeYard({count, false}, Everything()))));
		}
	});
}

TEST_CASE("TC#445 지붕만 덮을 때 기둥을 해제하지 않았으면 건물 없이 짓고 알린다")
{
	Catalog catalog = Everything();
	catalog.Unlocked[SlotOf(0, Part::Beam)] = false;
	const HallRequest shed{true, 0, 0, true};
	for (const auto& [plan, bare] : {std::pair{std::get<Plan>(MakeStation({2, false, shed}, false, catalog)), std::get<Plan>(MakeStation({2, false}, false, catalog))}, std::pair{std::get<Plan>(MakeYard({2, false, shed}, catalog)), std::get<Plan>(MakeYard({2, false}, catalog))}})
	{
		CHECK(plan.Missing == std::vector<Part>{Part::Beam});
		CHECK(plan.Substituted.empty() && plan.Beams.empty() && plan.HeightMeters == bare.HeightMeters);
		CHECK(std::none_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& item) { return IsWall(item.Kind) || IsRoof(item.Kind); }));
	}
}

namespace
{
constexpr double ArcadeTop = 8.0;

std::vector<BeamLine> FacadeOf(const Plan& plan)
{
	std::vector<BeamLine> beams;
	std::copy_if(plan.Beams.begin(), plan.Beams.end(), std::back_inserter(beams), [](const BeamLine& beam) { return beam.Kind == Part::Brace; });
	return beams;
}

// 빔의 끝은 방향에 수직인 면으로 잘린다.
Box BodyOf(const BeamLine& beam)
{
	const Vector along{beam.To.X - beam.From.X, beam.To.Y - beam.From.Y, beam.To.Z - beam.From.Z};
	const double length = std::hypot(along.X, along.Y, along.Z);
	const auto half = [&](double part) { return 0.5 * std::sqrt(std::max(0.0, 1.0 - part / length * (part / length))); };
	return {{std::min(beam.From.X, beam.To.X) - half(along.X), std::min(beam.From.Y, beam.To.Y) - half(along.Y), std::min(beam.From.Z, beam.To.Z) - half(along.Z)},
		{std::max(beam.From.X, beam.To.X) + half(along.X), std::max(beam.From.Y, beam.To.Y) + half(along.Y), std::max(beam.From.Z, beam.To.Z) + half(along.Z)}};
}

std::vector<Box> FacadeSolids(const Plan& plan)
{
	std::vector<Box> solids;
	for (const BeamLine& beam : FacadeOf(plan))
	{
		solids.push_back(BodyOf(beam));
	}
	return solids;
}

template <typename Check>
void EveryFacade(const Check& check)
{
	EveryHall([&](std::size_t style, std::size_t shape) {
		for (std::size_t facade = 0; facade < Facades().size(); ++facade)
		{
			check(HallRequest{true, style, shape, false, facade});
		}
	});
}
}

TEST_CASE("TC#461 외벽이 긴 양옆의 벽에만 붙어 선다")
{
	const auto check = [](const Plan& plan, const Plan& plain, const HallRequest& hall, std::int32_t across, double eaves, bool isYard) {
		CHECK(plan.Placements.size() == plain.Placements.size() && plan.HeightMeters == plain.HeightMeters && plan.Missing.empty() && plan.Substituted.empty());
		CHECK(plan.Beams.size() - FacadeOf(plan).size() == plain.Beams.size());
		const double reach = Facades()[hall.Facade].Reach;
		const double width = across * TileMeters;
		const double length = isYard ? plain.Beams[1].From.Y : plain.Beams.back().From.X;
		const std::vector<RoofColumn> columns = Shapes()[hall.Shape].Columns(across);
		std::array<int, 2> counts{};
		std::array<double, 2> furthest{};
		std::array<double, 2> highest{};
		std::array<double, 2> lowest{1000.0, 1000.0};
		bool isBeside = true;
		for (const BeamLine& beam : FacadeOf(plan))
		{
			const Box body = BodyOf(beam);
			CHECK(beam.Style == hall.Style && std::hypot(beam.To.X - beam.From.X, beam.To.Y - beam.From.Y, beam.To.Z - beam.From.Z) <= 40.0 + 1e-6);
			const double low = isYard ? body.From.X - TileMeters : body.From.Y;
			const double high = isYard ? body.To.X - TileMeters : body.To.Y;
			const bool isFar = low > width / 2.0;
			const std::size_t side = isFar ? 1 : 0;
			isBeside = isBeside && (isFar ? low - width : -high) >= WallHalf - 1e-6;
			isBeside = isBeside && (isYard ? body.From.Y : body.From.X) >= -1e-6 && (isYard ? body.To.Y : body.To.X) <= length + 1e-6;
			++counts[side];
			furthest[side] = std::max(furthest[side], isFar ? high - width : -low);
			highest[side] = std::max(highest[side], body.To.Z);
			lowest[side] = std::min(lowest[side], body.From.Z);
		}
		CHECK(isBeside && (counts[0] > 0) == (hall.Facade > 0) && (counts[1] > 0) == (hall.Facade > 0));
		for (std::size_t side = 0; hall.Facade > 0 && side < 2; ++side)
		{
			// 비스듬한 빔은 끝이 기울어 잘려 조금 덜 나온다.
			CHECK(furthest[side] <= reach + 1e-6 && furthest[side] > reach - 0.1);
			CHECK(lowest[side] >= ArcadeTop - 1e-6 && lowest[side] < ArcadeTop + 0.6);
			const double top = SideMeters(columns, side == 1, eaves);
			CHECK(highest[side] <= top + 1e-6 && highest[side] >= top - 0.6);
		}
	};
	EveryFacade([&](const HallRequest& hall) {
		HallRequest bare = hall;
		bare.Facade = 0;
		for (std::int32_t cars = 1; cars <= MaxStationCars; ++cars)
		{
			check(std::get<Plan>(MakeStation({cars, false, hall}, true, Everything())), std::get<Plan>(MakeStation({cars, false, bare}, true, Everything())), hall, StationLayout(cars, true).WidthTiles, 24.0, false);
		}
		for (std::int32_t stops = 1; stops <= MaxYardStops; ++stops)
		{
			check(std::get<Plan>(MakeYard({stops, false, hall}, Everything())), std::get<Plan>(MakeYard({stops, false, bare}, Everything())), hall, 3, 16.0, true);
		}
	});
}

TEST_CASE("TC#462 외벽이 기차, 트럭, 벨트, 전력선이 지나는 자리를 비킨다")
{
	const auto reaches = [](const Plan& plan, double width, bool isYard) {
		const std::vector<Box> solids = FacadeSolids(plan);
		int ports = 0;
		for (const Placement& item : plan.Placements)
		{
			for (const StationPort& port : PortsOf(item))
			{
				++ports;
				const bool isPower = port.Kind == StationPort::Use::Power;
				const double z = isPower ? 1.0 : port.At.Z;
				const double aside = isPower ? 3.0 : 0.0;
				const double edge = isPower ? 1.5 : 4.0;
				const Vector away = isYard ? Vector{YardLayout(1).Slices.size() * TileMeters + edge, port.At.Y + aside, z} : Vector{port.At.X + aside, port.At.Y > width / 2.0 ? width + edge : -edge, z};
				CHECK(!IsBlocked(solids, port.At, away, isPower ? 0.1 : 1.0, isPower ? 0.2 : 1.5));
			}
		}
		CHECK(ports > 0);
	};
	EveryFacade([&](const HallRequest& hall) {
		if (hall.Facade == 0 || hall.Style > 0)
		{
			return;
		}
		for (const bool right : {false, true})
		{
			const Plan plan = std::get<Plan>(MakeStation({2, false, hall}, right, Everything()));
			const double width = StationLayout(2, true).WidthTiles * TileMeters;
			CHECK(!AnyTouches(FacadeSolids(plan), {{-8.0, 0.0, 0.0}, {56.0, width, 100.0}}));
			reaches(plan, width, false);
		}
		const Plan plan = std::get<Plan>(MakeYard({2, false, hall}, Everything()));
		CHECK(!AnyTouches(FacadeSolids(plan), {{-8.0, -8.0, 0.0}, {5.0, 200.0, 100.0}}));
		CHECK(!AnyTouches(FacadeSolids(plan), {{-8.0, -8.0, 0.0}, {60.0, 200.0, ArcadeTop}}));
		reaches(plan, 0.0, true);
	});
}

TEST_CASE("TC#463 외벽을 해제하지 않았거나 벽이 없으면 외벽 없이 짓는다")
{
	const std::size_t last = Facades().size() - 1;
	const auto make = [](bool isYard, const HallRequest& hall, const Catalog& catalog) { return isYard ? std::get<Plan>(MakeYard({2, false, hall}, catalog)) : std::get<Plan>(MakeStation({2, false, hall}, false, catalog)); };
	for (const bool isYard : {false, true})
	{
		Catalog locked = Priced();
		for (std::size_t style = 0; style < Styles().size(); ++style)
		{
			locked.Unlocked[SlotOf(style, Part::Brace)] = false;
		}
		const Plan without = make(isYard, {true, 0, 0, false, last}, locked);
		CHECK(FacadeOf(without).empty() && without.Missing == std::vector<Part>{Part::Brace});
		CHECK(make(isYard, {true, 0, 0}, locked).Missing.empty());
		for (const HallRequest& hall : {HallRequest{true, 0, 0, true, last}, HallRequest{false, 0, 0, false, last}})
		{
			const Plan plan = make(isYard, hall, locked);
			CHECK(FacadeOf(plan).empty() && plan.Missing.empty());
			CHECK(FacadeOf(make(isYard, hall, Everything())).empty());
		}
		Catalog postless = Priced();
		postless.Unlocked[SlotOf(0, Part::Beam)] = false;
		const Plan hung = make(isYard, {true, 0, 0, false, last}, postless);
		CHECK(!FacadeOf(hung).empty() && hung.Missing == std::vector<Part>{Part::Beam});

		const Catalog catalog = Priced();
		const Plan plan = make(isYard, {true, 0, 0, false, last}, catalog);
		std::int32_t wanted = 0;
		for (const BeamLine& beam : FacadeOf(plan))
		{
			wanted += BeamUnits(std::hypot(beam.To.X - beam.From.X, beam.To.Y - beam.From.Y, beam.To.Z - beam.From.Z), catalog.BeamMetersPerCost);
		}
		std::int32_t found = 0;
		for (const ItemAmount& item : TotalCost(plan, catalog, 0))
		{
			found += item.Item == static_cast<ItemId>(SlotOf(0, Part::Brace) + 1) ? item.Amount : 0;
		}
		CHECK(wanted > 0 && found == wanted);
	}
}

TEST_CASE("TC#242 창고는 도로에 붙은 칸, 정류장, 드나드는 트럭을 비켜 나머지 칸을 덮는다")
{
	constexpr double Lane = 4.0;
	constexpr double HalfTruck = 1.9;
	constexpr double TruckTall = 5.0;
	for (std::int32_t count = 1; count <= MaxYardStops; ++count)
	{
		const std::int32_t tiles = YardLayout(count).WidthTiles;
		const double width = tiles * TileMeters;
		EveryHall([&](std::size_t style, std::size_t shape) {
			const Plan plan = HallYard(count, style, shape);
			const std::vector<Box> solids = Solids(plan);
			CHECK(!solids.empty() && plan.HeightMeters >= 16.0 && LowestRoof(plan) >= 16.0);
			CHECK(!AnyTouches(solids, {{-8.0, -8.0, 0.0}, {7.4, width + 8.0, 100.0}}));
			CHECK(!AnyTouches(solids, {{-8.0, 1.0, 0.0}, {12.0, width - 1.0, 7.9}}));
			for (const Placement& stop : StopsOf(plan))
			{
				const Vector& at = stop.Position;
				CHECK(!AnyTouches(solids, {{at.X - 2.43, at.Y - 5.33, 0.0}, {at.X + 11.97, at.Y + 10.51, 12.43}}));
				for (const double way : {1.0, -1.0})
				{
					const double enter = way > 0.0 ? 0.0 : width;
					const double leave = width - enter;
					const std::vector<Vector> path = {{-8.0, enter - way * 2.0, 0.0}, {Lane, enter + way * 12.0, 0.0}, {Lane, std::abs(at.Y - enter) > 40.0 ? at.Y - way * 18.0 : enter + way * 12.0, 0.0}, {at.X, at.Y, 0.0},
						{Lane, std::abs(at.Y - leave) > 40.0 ? at.Y + way * 18.0 : leave - way * 12.0, 0.0}, {Lane, leave - way * 12.0, 0.0}, {-8.0, leave + way * 2.0, 0.0}};
					for (std::size_t leg = 1; leg < path.size(); ++leg)
					{
						CHECK(!IsBlocked(solids, path[leg - 1], path[leg], HalfTruck, TruckTall));
					}
				}
			}
			CHECK(std::all_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& item) { return item.Kind != Part::Barrier || item.Position.X < TileMeters; }));
			for (std::int32_t y = 0; y < tiles; ++y)
			{
				CHECK(!IsCovered(plan, TileMeters / 2.0, (y + 0.5) * TileMeters));
				for (std::int32_t x = 1; x < static_cast<std::int32_t>(YardLayout(count).Slices.size()); ++x)
				{
					CHECK(IsCovered(plan, (x + 0.5) * TileMeters, (y + 0.5) * TileMeters));
				}
			}
		});
	}
}

TEST_CASE("TC#243 벨트와 전력선을 바깥에서 곧게 잇는다")
{
	const auto check = [](const Plan& plan, double width, bool isYard) {
		const std::vector<Box> solids = Solids(plan);
		int belts = 0;
		int powers = 0;
		for (const Placement& item : plan.Placements)
		{
			for (const StationPort& port : PortsOf(item))
			{
				const double middle = isYard ? 0.0 : width / 2.0;
				const double out = isYard || port.At.Y > middle ? 1.0 : -1.0;
				const auto away = [&](double edge, double aside, double z) { return isYard ? Vector{YardLayout(1).Slices.size() * TileMeters + edge, port.At.Y + aside, z} : Vector{port.At.X + aside, out > 0.0 ? width + edge : -edge, z}; };
				if (port.Kind == StationPort::Use::Power)
				{
					++powers;
					CHECK(!IsBlocked(solids, port.At, away(1.5, 3.0, 1.0), 0.1, 0.2));
				}
				else
				{
					++belts;
					CHECK(!IsBlocked(solids, port.At, away(4.0, 0.0, port.At.Z), 1.0, 1.5));
				}
			}
		}
		CHECK(belts > 0 && powers > 0);
	};
	EveryHall([&](std::size_t style, std::size_t shape) {
		for (std::int32_t cars = 1; cars <= MaxStationCars; ++cars)
		{
			for (const bool right : {false, true})
			{
				check(HallStation(cars, right, style, shape), StationLayout(cars, true).WidthTiles * TileMeters, false);
			}
		}
		for (std::int32_t stops = 1; stops <= MaxYardStops; ++stops)
		{
			check(HallYard(stops, style, shape), 0.0, true);
		}
	});
}

TEST_CASE("TC#244 재료가 놓는 바닥, 역이나 정류장, 난간, 건물 부품의 합이다")
{
	const Catalog catalog = Priced();
	EveryHall([&](std::size_t style, std::size_t shape) {
		for (const Plan& plan : {HallStation(2, true, style, shape, catalog), HallYard(2, style, shape, catalog)})
		{
			std::map<ItemId, std::int32_t> wanted;
			for (const Placement& item : plan.Placements)
			{
				++wanted[static_cast<ItemId>(SlotOf(item.Style, item.Kind) + 1)];
			}
			for (const BeamLine& post : plan.Beams)
			{
				wanted[static_cast<ItemId>(SlotOf(0, post.Kind) + 1)] += BeamUnits(post.To.Z - post.From.Z, catalog.BeamMetersPerCost);
			}
			std::map<ItemId, std::int32_t> found;
			for (const ItemAmount& item : TotalCost(plan, catalog, 0))
			{
				found[item.Item] += item.Amount;
			}
			CHECK(found == wanted);
			CHECK(std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& item) { return IsWall(item.Kind) && item.Style == style; }));
		}
	});
}

TEST_CASE("TC#245 해제하지 않은 건물 부품은 대신하거나 빼고 알린다")
{
	constexpr std::size_t Steel = 1;
	const auto listed = [](const std::vector<Part>& parts, Part part) { return std::find(parts.begin(), parts.end(), part) != parts.end(); };
	for (const bool isYard : {false, true})
	{
		const auto make = [&](const Catalog& catalog) { return isYard ? HallYard(2, Steel, 0, catalog) : HallStation(2, false, Steel, 0, catalog); };
		for (const Part part : {Part::Wall, Part::WindowWall, Part::SlopedRoof})
		{
			Catalog catalog = Everything();
			catalog.Unlocked[SlotOf(Steel, part)] = false;
			const Plan replaced = make(catalog);
			CHECK(listed(replaced.Substituted, part) && !listed(replaced.Missing, part));
			CHECK(std::any_of(replaced.Placements.begin(), replaced.Placements.end(), [&](const Placement& item) { return item.Kind == part && item.Style == 0; }));
			catalog.Unlocked[SlotOf(0, part)] = false;
			const Plan without = make(catalog);
			CHECK(listed(without.Missing, part));
			CHECK(std::none_of(without.Placements.begin(), without.Placements.end(), [&](const Placement& item) { return item.Kind == part; }));
			CHECK(FloorsOf(without) == FloorsOf(make(Everything())));
			CHECK(part != Part::Wall || (without.Beams.empty() && LowestRoof(without) == 1000.0));
		}
		Catalog catalog = Everything();
		CHECK(!make(catalog).Beams.empty() && make(catalog).Missing.empty());
		catalog.Unlocked[SlotOf(0, Part::Beam)] = false;
		CHECK(make(catalog).Beams.empty() && listed(make(catalog).Missing, Part::Beam));
	}
}
