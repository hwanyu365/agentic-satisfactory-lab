#include "RoadJunction.h"

#include <algorithm>
#include <cmath>

namespace FactoryArchitect
{
namespace Junction
{
struct TileStep
{
	std::int32_t X = 0;
	std::int32_t Y = 0;
};

TileStep StepOf(Direction travel)
{
	switch (travel)
	{
	case Direction::Back: return {1, 0};
	case Direction::Front: return {-1, 0};
	case Direction::Right: return {0, 1};
	default: return {0, -1};
	}
}

Direction Behind(Direction travel)
{
	switch (travel)
	{
	case Direction::Back: return Direction::Front;
	case Direction::Front: return Direction::Back;
	case Direction::Right: return Direction::Left;
	default: return Direction::Right;
	}
}

// 조각에서 진행 방향으로 ahead 칸 옮긴 자리에 같은 높이의 바닥이 하나라도 있는지 본다.
bool Touches(const RoadSlice& slice, std::int32_t width, std::int32_t ahead, const std::vector<LocalFloor>& floors, double top)
{
	const TileStep step = StepOf(slice.Travel);
	return std::any_of(floors.begin(), floors.end(), [&](const LocalFloor& floor) {
		const double x = (floor.X + 0.5) * TileMeters - slice.X;
		const double y = (floor.Y + 0.5) * TileMeters - slice.Y;
		const double along = x * step.X + y * step.Y;
		const double across = x * step.Y - y * step.X;
		return std::abs(floor.Top - top) <= JoinTolerance && std::abs(along - ahead * TileMeters) < 1.0 && std::abs(across) < width * TileMeters / 2.0;
	});
}
}

using namespace Junction;

std::optional<std::int32_t> TilesToEdge(const std::vector<LocalFloor>& floors, std::int32_t widthTiles, double top)
{
	constexpr std::int32_t Farthest = 8;
	const RoadSlice mouth{TileMeters / 2.0, widthTiles * TileMeters / 2.0, Direction::Back, false};
	for (std::int32_t ahead = 0; ahead <= Farthest; ++ahead)
	{
		if (!Touches(mouth, widthTiles, ahead, floors, top))
		{
			return ahead;
		}
	}
	return {};
}

bool StopAtFloor(RoadLayout& layout, const std::vector<LocalFloor>& floors, double top)
{
	std::size_t left = layout.Slices.size();
	while (left > 0 && Touches(layout.Slices[left - 1], layout.WidthTiles, 0, floors, top))
	{
		if (layout.Slices[left - 1].Flat)
		{
			return false;
		}
		--left;
	}
	if (left == 0)
	{
		return false;
	}
	layout.Slices.resize(left);
	layout.Levels.resize(left + 1);
	return true;
}

bool EndsAtFloor(const RoadLayout& layout, const std::vector<LocalFloor>& floors, double top) { return !layout.Slices.empty() && Touches(layout.Slices.back(), layout.WidthTiles, 1, floors, top); }

std::vector<RoadMouth> MouthsOf(const RoadLayout& layout, const std::vector<LocalFloor>& floors, double base)
{
	std::vector<RoadMouth> mouths;
	if (layout.Slices.empty())
	{
		return mouths;
	}
	const auto add = [&](const RoadSlice& slice, std::int32_t ahead, std::int32_t level) {
		if (!Touches(slice, layout.WidthTiles, ahead, floors, base + level))
		{
			return;
		}
		const TileStep step = StepOf(slice.Travel);
		const double edge = ahead * TileMeters / 2.0;
		mouths.push_back({{slice.X + step.X * edge, slice.Y + step.Y * edge, static_cast<double>(level)}, ahead > 0 ? slice.Travel : Behind(slice.Travel)});
	};
	add(layout.Slices.front(), -1, layout.Levels.front());
	add(layout.Slices.back(), 1, layout.Levels.back());
	return mouths;
}

bool InMouth(const RoadMouth& mouth, std::int32_t widthTiles, const Vector& at)
{
	constexpr double Deep = 1.0;
	constexpr double Tall = 0.5;
	const TileStep step = StepOf(mouth.Into);
	const double x = at.X - mouth.At.X;
	const double y = at.Y - mouth.At.Y;
	const double deep = x * step.X + y * step.Y;
	return deep > 0.0 && deep < Deep && std::abs(x * step.Y - y * step.X) < widthTiles * TileMeters / 2.0 && std::abs(at.Z - mouth.At.Z) <= Tall;
}

double MouthHalfWidth(std::int32_t widthTiles) { return widthTiles == 1 ? 2.0 : widthTiles * TileMeters / 2.0 - 1.5; }

std::optional<double> DeckOver(const Obstacle& below, double under)
{
	constexpr double Slab = 1.0;
	constexpr double ForCars = 5.0;
	constexpr double ForTrains = 7.0;
	if (below.Top - below.Ground > MaxObstacleMeters)
	{
		return {};
	}
	return below.Top + Slab + under + (below.Rail ? ForTrains : ForCars);
}

std::vector<ItemAmount> WithRefund(std::vector<ItemAmount> cost, const std::vector<ItemAmount>& part, std::int32_t count)
{
	for (ItemAmount& item : cost)
	{
		for (const ItemAmount& back : part)
		{
			item.Amount -= back.Item == item.Item ? back.Amount * count : 0;
		}
	}
	std::erase_if(cost, [](const ItemAmount& item) { return item.Amount <= 0; });
	return cost;
}
}
