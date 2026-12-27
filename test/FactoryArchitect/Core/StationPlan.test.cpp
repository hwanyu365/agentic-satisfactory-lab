#include "StationPlan.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <map>
#include <numeric>
#include <optional>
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

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }
