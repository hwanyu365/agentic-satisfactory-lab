#include "StationPlan.h"

namespace FactoryArchitect
{
namespace
{
constexpr std::int32_t StationWidth = 5;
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
}
