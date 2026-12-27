#include "StationPlan.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace FactoryArchitect
{
namespace
{
constexpr std::int32_t StationWidth = 5;
constexpr std::int32_t YardDepth = 4;
// 디자인된 도로의 가로등 간격과 같아야 드나드는 두 자리가 함께 비켜 간다.
constexpr std::int32_t StopPitch = 4;
constexpr double TruckLane = 12.0;
constexpr double FirstStop = 21.4;
}

RoadLayout StationLayout(std::int32_t cars)
{
	RoadLayout layout;
	layout.WidthTiles = StationWidth;
	layout.Slices = RoadSlices((cars + 1) * PlatformMeters, 0.0, layout.WidthTiles);
	layout.Levels.assign(layout.Slices.size() + 1, 0);
	return layout;
}

double StationRail(bool beltsRight) { return (beltsRight ? 2 : 3) * TileMeters; }

std::vector<StationPort> PortsOf(const Placement& platform)
{
	using Use = StationPort::Use;
	// 게임 부품의 원점에서 잰 자리.
	std::vector<StationPort> ports;
	if (platform.Kind == Part::FreightPlatform)
	{
		ports = {{Use::BeltIn, {-3.0, 16.0, 1.0}}, {Use::BeltIn, {-3.0, 16.0, 5.0}}, {Use::BeltOut, {3.0, 16.0, 1.0}}, {Use::BeltOut, {3.0, 16.0, 5.0}}, {Use::Power, {0.0, 20.25, 16.65}}};
	}
	else if (platform.Kind == Part::TrainStation)
	{
		ports = {{Use::Power, {-0.26, -16.63, 18.8}}};
	}
	else if (platform.Kind == Part::TruckStation)
	{
		ports = {{Use::Fuel, {7.0, -10.05, 1.0}}, {Use::BeltIn, {3.0, -10.05, 1.0}}, {Use::BeltIn, {3.0, -10.05, 3.0}}, {Use::BeltOut, {-3.0, -10.06, 1.0}}, {Use::BeltOut, {-3.0, -10.06, 3.0}}, {Use::Power, {-2.51, -9.94, 10.68}}};
		for (StationPort& port : ports)
		{
			port.At = {platform.Position.X - port.At.Y, platform.Position.Y + port.At.X, platform.Position.Z + port.At.Z};
		}
		return ports;
	}
	const double turn = platform.Facing == Direction::Right ? 1.0 : -1.0;
	for (StationPort& port : ports)
	{
		port.At = {platform.Position.X + turn * port.At.X, platform.Position.Y + turn * port.At.Y, platform.Position.Z + port.At.Z};
	}
	return ports;
}

std::variant<Plan, Locked> MakeStation(const StationRequest& request, bool beltsRight, const Catalog& catalog)
{
	for (const Part part : {Part::TrainStation, Part::FreightPlatform})
	{
		if (!catalog.Unlocked[SlotOf(0, part)])
		{
			return Locked{part};
		}
	}
	RoadRequest floor;
	floor.Asphalt = request.Asphalt;
	floor.Barriers = false;
	auto made = MakeRoad(StationLayout(request.Cars), floor, catalog);
	if (Plan* plan = std::get_if<Plan>(&made))
	{
		for (std::int32_t car = 0; car <= request.Cars; ++car)
		{
			const Vector at{(car + 0.5) * PlatformMeters, StationRail(beltsRight), 0.0};
			plan->Placements.push_back(car == request.Cars ? Placement{Part::TrainStation, at, Direction::Back} : Placement{Part::FreightPlatform, at, beltsRight ? Direction::Right : Direction::Left});
		}
	}
	return made;
}

RoadLayout YardLayout(std::int32_t stops)
{
	RoadLayout layout;
	layout.WidthTiles = StopPitch * stops + YardMouthTiles;
	layout.Slices = RoadSlices(YardDepth * TileMeters, 0.0, layout.WidthTiles);
	layout.Levels.assign(layout.Slices.size() + 1, 0);
	return layout;
}

std::vector<RoadMouth> YardMouths(std::int32_t stops)
{
	const double half = YardMouthTiles * TileMeters / 2.0;
	const double width = YardLayout(stops).WidthTiles * TileMeters;
	return {{{0.0, half, 0.0}, Direction::Front}, {{0.0, width - half, 0.0}, Direction::Front}};
}

bool BesideFloor(const std::vector<LocalFloor>& floors, std::int32_t widthTiles, double top)
{
	for (std::int32_t tile = 0; tile < widthTiles; ++tile)
	{
		const auto isFloor = [&](std::int32_t row) { return std::any_of(floors.begin(), floors.end(), [&](const LocalFloor& floor) { return floor.X == row && floor.Y == tile && std::abs(floor.Top - top) <= JoinTolerance; }); };
		if (!isFloor(-1) || isFloor(0))
		{
			return false;
		}
	}
	return true;
}

std::optional<YardSpot> FindYard(const std::vector<FloorTile>& floors, const FloorTile& floor, double x, double y, std::int32_t stops, bool otherSide, const std::function<bool(const SitePose&)>& isOpen)
{
	constexpr int Quarters = 4;
	const std::int32_t width = YardLayout(stops).WidthTiles;
	std::array<std::optional<YardSpot>, Quarters> spots;
	std::optional<int> nearest;
	double best = 0.0;
	for (int quarter = 0; quarter < Quarters; ++quarter)
	{
		const double yaw = floor.Yaw + 90.0 * quarter;
		const SitePose front = MoveAhead({floor.X, floor.Y, yaw}, -TileMeters / 2.0);
		const SitePose tile = PoseFromFront(front.X, front.Y, yaw, {TileMeters, TileMeters});
		const std::optional<std::int32_t> ahead = TilesToEdge(LocalFloors(tile, floors), 1, floor.Top);
		// 더 멀면 도로가 아니라 도로에 이어진 다른 바닥의 가장자리다.
		if (!ahead || *ahead > MaxRoadWidth)
		{
			continue;
		}
		const SitePose edge = MoveAhead(tile, *ahead * TileMeters);
		const auto aside = [&](const SitePose& from, double meters) {
			const SitePose moved = MoveAhead({from.X, from.Y, yaw + 90.0}, meters);
			return SitePose{moved.X, moved.Y, yaw};
		};
		const SitePose right = MoveAhead({0.0, 0.0, yaw + 90.0}, 1.0);
		const bool rightHalf = (x - floor.X) * right.X + (y - floor.Y) * right.Y > 0.0;
		const std::int32_t middle = -width / 2 + (rightHalf ? 1 : 0);
		const std::int32_t nearer = rightHalf ? -1 : 1;
		std::optional<YardSpot>& spot = spots[static_cast<std::size_t>(quarter)];
		for (std::int32_t step = 0; step < 2 * width && !(spot && spot->Open); ++step)
		{
			const std::int32_t slide = middle + nearer * (step % 2 == 0 ? -step / 2 : (step + 1) / 2);
			if (slide > 0 || slide <= -width)
			{
				continue;
			}
			const SitePose pose = aside(edge, slide * TileMeters);
			if (!BesideFloor(LocalFloors(pose, floors), width, floor.Top))
			{
				continue;
			}
			const bool open = isOpen(pose);
			if (open || !spot)
			{
				spot = YardSpot{pose, floor.Top, open};
			}
		}
		const SitePose out = MoveAhead({0.0, 0.0, yaw}, 1.0);
		const double away = (edge.X - x) * out.X + (edge.Y - y) * out.Y;
		const bool openNow = nearest && spots[static_cast<std::size_t>(*nearest)]->Open;
		if (spot && (!nearest || (spot->Open != openNow ? spot->Open : away < best)))
		{
			nearest = quarter;
			best = away;
		}
	}
	return nearest ? spots[static_cast<std::size_t>((*nearest + (otherSide ? Quarters / 2 : 0)) % Quarters)] : std::nullopt;
}

std::vector<RoadPost> YardPosts(std::int32_t stops)
{
	constexpr double Inset = 4.0;
	constexpr double Slab = 1.0;
	const double width = YardLayout(stops).WidthTiles * TileMeters;
	const std::int32_t gaps = YardLayout(stops).WidthTiles / 2;
	std::vector<RoadPost> posts;
	for (const double out : {1.5 * TileMeters, YardDepth * TileMeters - Inset})
	{
		for (std::int32_t post = 0; post <= gaps; ++post)
		{
			posts.push_back({out, std::lerp(Inset, width - Inset, static_cast<double>(post) / gaps), -Slab});
		}
	}
	return posts;
}

std::variant<Plan, Locked> MakeYard(const YardRequest& request, const Catalog& catalog)
{
	if (!catalog.Unlocked[SlotOf(0, Part::TruckStation)])
	{
		return Locked{Part::TruckStation};
	}
	RoadRequest floor;
	floor.Asphalt = request.Asphalt;
	floor.Barriers = false;
	const RoadLayout layout = YardLayout(request.Stops);
	auto made = MakeRoad(layout, floor, catalog);
	Plan* plan = std::get_if<Plan>(&made);
	if (plan == nullptr)
	{
		return made;
	}
	for (std::int32_t stop = 0; stop < request.Stops; ++stop)
	{
		plan->Placements.push_back({Part::TruckStation, {TruckLane, FirstStop + stop * StopPitch * TileMeters, 0.0}, Direction::Right});
	}
	if (catalog.Unlocked[SlotOf(0, Part::Barrier)])
	{
		constexpr double Inset = 0.3;
		constexpr double Length = 4.0;
		const double width = layout.WidthTiles * TileMeters;
		for (double out = Length / 2.0; out < (YardDepth - 1) * TileMeters; out += Length)
		{
			plan->Placements.push_back({Part::Barrier, {out, Inset, 0.0}, Direction::Left});
			plan->Placements.push_back({Part::Barrier, {out, width - Inset, 0.0}, Direction::Right});
		}
	}
	return made;
}
}
