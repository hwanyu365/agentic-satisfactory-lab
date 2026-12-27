#include "RailBranch.h"

#include <algorithm>
#include <cmath>

namespace FactoryArchitect
{
namespace Branch
{
LocalFloor TileAt(double x, double y, double top) { return {static_cast<std::int32_t>(std::floor(x / TileMeters)), static_cast<std::int32_t>(std::floor(y / TileMeters)), top}; }

bool IsLaid(const LocalFloor& tile, const std::vector<LocalFloor>& floors)
{
	return std::any_of(floors.begin(), floors.end(), [&](const LocalFloor& floor) { return floor.X == tile.X && floor.Y == tile.Y && std::abs(floor.Top - tile.Top) <= JoinTolerance; });
}
}

std::vector<RoadSlice> BranchSlices(double right, std::int32_t widthTiles)
{
	std::vector<RoadSlice> slices = RailSlices(0.0, right, widthTiles);
	return slices.front().Travel == slices.back().Travel ? std::vector<RoadSlice>() : slices;
}

std::vector<LocalFloor> NewTiles(const RoadLayout& layout, const std::vector<LocalFloor>& floors, double base)
{
	std::vector<LocalFloor> tiles;
	for (std::size_t index = 0; index < layout.Slices.size(); ++index)
	{
		const RoadSlice& slice = layout.Slices[index];
		const bool isAlong = slice.Travel == Direction::Back || slice.Travel == Direction::Front;
		for (std::int32_t lane = 0; lane < layout.WidthTiles; ++lane)
		{
			const double across = (lane + 0.5 - layout.WidthTiles / 2.0) * TileMeters;
			const LocalFloor tile = Branch::TileAt(slice.X + (isAlong ? 0.0 : across), slice.Y + (isAlong ? across : 0.0), base + layout.Levels[index]);
			if (!Branch::IsLaid(tile, floors))
			{
				tiles.push_back(tile);
			}
		}
	}
	return tiles;
}

std::size_t LaidSlices(const RoadLayout& layout, const std::vector<LocalFloor>& floors, double base)
{
	std::size_t laid = 0;
	for (std::size_t index = 0; index < layout.Slices.size(); ++index)
	{
		const RoadLayout alone{layout.WidthTiles, {layout.Slices[index]}, {layout.Levels[index], layout.Levels[index + 1]}};
		laid = NewTiles(alone, floors, base).size() < static_cast<std::size_t>(layout.WidthTiles) ? index + 1 : laid;
	}
	return laid;
}

Plan WithoutLaid(const Plan& plan, const std::vector<LocalFloor>& floors, double base)
{
	std::vector<std::size_t> laid;
	for (std::size_t index = 0; index < plan.Placements.size(); ++index)
	{
		const Placement& part = plan.Placements[index];
		const bool isFloor = part.Kind == Part::Floor || part.Kind == Part::AsphaltFloor;
		if (isFloor && Branch::IsLaid(Branch::TileAt(part.Position.X, part.Position.Y, base + std::round(part.Position.Z)), floors))
		{
			laid.push_back(index);
		}
	}
	return WithoutPlacements(plan, laid);
}
}
