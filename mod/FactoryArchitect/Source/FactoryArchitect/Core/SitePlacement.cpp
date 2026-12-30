#include "SitePlacement.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace FactoryArchitect
{
namespace
{
constexpr double HalfFloor = TileMeters / 2.0;
constexpr double Touching = 0.05;
constexpr double Pi = 3.14159265358979323846;
constexpr double WalkableStep = 1.0;
constexpr double MaxPillarGap = 16.0;

struct Point
{
	double X = 0.0;
	double Y = 0.0;
};

// 90도 단위에서 0 과 1 이 정확히 나와야 격자에 맞춘 좌표가 어긋나지 않는다.
Point Rotate(const Point& point, double yaw)
{
	double cosine = std::cos(yaw * Pi / 180.0);
	double sine = std::sin(yaw * Pi / 180.0);
	if (std::remainder(yaw, 90.0) == 0.0)
	{
		cosine = std::round(cosine);
		sine = std::round(sine);
	}
	return {point.X * cosine - point.Y * sine, point.X * sine + point.Y * cosine};
}

struct Box
{
	Point Min;
	Point Max;
};

Box Footprint(const Point& origin, double yaw, const SiteSize& size)
{
	const Point far = Rotate({size.Depth, size.Width}, yaw);
	return {{origin.X + std::min(0.0, far.X), origin.Y + std::min(0.0, far.Y)}, {origin.X + std::max(0.0, far.X), origin.Y + std::max(0.0, far.Y)}};
}

double QuarterTurn(double yaw) { return std::round(yaw / 90.0) * 90.0; }

// 타일 가운데가 격자의 배수이므로 가장자리는 반 칸 어긋나 있다.
double ToTileEdge(double value) { return std::round((value - HalfFloor) / TileMeters) * TileMeters + HalfFloor; }

bool Overlaps(const SitePose& pose, const SiteSize& size, const FloorTile& floor)
{
	const Point local = Rotate({floor.X - pose.X, floor.Y - pose.Y}, -pose.Yaw);
	return local.X > -HalfFloor + Touching && local.X < size.Depth + HalfFloor - Touching && local.Y > -HalfFloor + Touching && local.Y < size.Width + HalfFloor - Touching;
}
}

SitePose PoseFromFront(double frontX, double frontY, double yaw, const SiteSize& size)
{
	const Point corner = Rotate({0.0, -size.Width / 2.0}, yaw);
	return {frontX + corner.X, frontY + corner.Y, yaw};
}

std::optional<FloorSnap> SnapToFloors(const SitePose& pose, double height, const SiteSize& size, const std::vector<FloorTile>& floors)
{
	const Point half = Rotate({0.0, size.Width / 2.0}, pose.Yaw);
	std::optional<FloorSnap> best;
	double bestCost = 0.0;
	for (const FloorTile& floor : floors)
	{
		if (std::abs(floor.Top - height) > SnapHeightMeters)
		{
			continue;
		}
		const double yaw = floor.Yaw + QuarterTurn(pose.Yaw - floor.Yaw);
		const double turned = QuarterTurn(pose.Yaw - floor.Yaw);
		const SitePose facing = PoseFromFront(pose.X + half.X, pose.Y + half.Y, yaw, size);
		const Point origin = Rotate({facing.X - floor.X, facing.Y - floor.Y}, -floor.Yaw);
		const Box box = Footprint(origin, turned, size);
		const Point lattice{ToTileEdge(box.Min.X) - box.Min.X, ToTileEdge(box.Min.Y) - box.Min.Y};
		const struct
		{
			double Gap;
			bool AlongX;
		} sides[] = {{HalfFloor - box.Min.X, true}, {-HalfFloor - box.Max.X, true}, {HalfFloor - box.Min.Y, false}, {-HalfFloor - box.Max.Y, false}};
		for (const auto& side : sides)
		{
			if (std::abs(side.Gap) > SnapRangeMeters)
			{
				continue;
			}
			const Point shift = side.AlongX ? Point{side.Gap, lattice.Y} : Point{lattice.X, side.Gap};
			const double low = side.AlongX ? box.Min.Y + shift.Y : box.Min.X + shift.X;
			const double high = side.AlongX ? box.Max.Y + shift.Y : box.Max.X + shift.X;
			if (low > -HalfFloor + Touching || high < HalfFloor - Touching)
			{
				continue;
			}
			const double cost = std::hypot(shift.X, shift.Y) + std::abs(floor.Top - height) / 100.0;
			if (best && cost >= bestCost)
			{
				continue;
			}
			const Point moved = Rotate({origin.X + shift.X, origin.Y + shift.Y}, floor.Yaw);
			const SitePose candidate{floor.X + moved.X, floor.Y + moved.Y, yaw};
			if (std::any_of(floors.begin(), floors.end(), [&](const FloorTile& other) { return Overlaps(candidate, size, other); }))
			{
				continue;
			}
			best = FloorSnap{candidate, floor.Top};
			bestCost = cost;
		}
	}
	return best;
}

std::optional<FloorTile> FloorUnder(const std::vector<FloorTile>& floors, double x, double y, double z)
{
	constexpr double Reach = 1.5;
	const auto found = std::find_if(floors.begin(), floors.end(), [&](const FloorTile& floor) {
		const Point local = Rotate({x - floor.X, y - floor.Y}, -floor.Yaw);
		return std::abs(local.X) <= HalfFloor && std::abs(local.Y) <= HalfFloor && std::abs(floor.Top - z) <= Reach;
	});
	return found == floors.end() ? std::optional<FloorTile>() : *found;
}

SitePose AlignToFloor(const SitePose& pose, const SiteSize& size, const FloorTile& floor)
{
	const double turned = QuarterTurn(pose.Yaw - floor.Yaw);
	const Point half = Rotate({0.0, size.Width / 2.0}, pose.Yaw);
	const SitePose facing = PoseFromFront(pose.X + half.X, pose.Y + half.Y, floor.Yaw + turned, size);
	const Point origin = Rotate({facing.X - floor.X, facing.Y - floor.Y}, -floor.Yaw);
	const Box box = Footprint(origin, turned, size);
	const Point shift = Rotate({ToTileEdge(box.Min.X) - box.Min.X, ToTileEdge(box.Min.Y) - box.Min.Y}, floor.Yaw);
	return {facing.X + shift.X, facing.Y + shift.Y, facing.Yaw};
}

std::optional<FloorSnap> StandOnFloor(const SitePose& pose, const SiteSize& size, const std::vector<FloorTile>& floors, const Vector& aim)
{
	std::vector<FloorTile> level;
	std::copy_if(floors.begin(), floors.end(), std::back_inserter(level), [&](const FloorTile& floor) { return std::abs(floor.Top - aim.Z) <= JoinTolerance; });
	const std::optional<FloorTile> floor = FloorUnder(level, aim.X, aim.Y, aim.Z);
	return floor ? std::optional<FloorSnap>({AlignToFloor(pose, size, *floor), floor->Top}) : std::nullopt;
}

bool IsCovered(const std::vector<FloorTile>& floors, double x, double y)
{
	constexpr double Reach = HalfFloor + JoinTolerance;
	return std::any_of(floors.begin(), floors.end(), [&](const FloorTile& floor) {
		const Point local = Rotate({x - floor.X, y - floor.Y}, -floor.Yaw);
		return std::abs(local.X) <= Reach && std::abs(local.Y) <= Reach;
	});
}

SitePose MoveAhead(const SitePose& pose, double meters)
{
	const Point step = Rotate({meters, 0.0}, pose.Yaw);
	return {pose.X + step.X, pose.Y + step.Y, pose.Yaw};
}

std::vector<FloorTile> WithoutTurned(const std::vector<FloorTile>& floors)
{
	constexpr double SameYaw = 0.1;
	constexpr double Apart = TileMeters - 0.2;
	std::vector<FloorTile> kept;
	const auto isTurned = [](const FloorTile& one, const FloorTile& other) { return std::abs(std::remainder(one.Yaw - other.Yaw, 90.0)) > SameYaw; };
	if (std::none_of(floors.begin(), floors.end(), [&](const FloorTile& one) { return isTurned(one, floors.front()); }))
	{
		return floors;
	}
	// 곧은 칸에는 호의 맨 끝 칸 하나만 겹치고, 호의 칸에는 앞뒤의 두 칸이 겹친다.
	std::copy_if(floors.begin(), floors.end(), std::back_inserter(kept), [&](const FloorTile& one) {
		return std::count_if(floors.begin(), floors.end(), [&](const FloorTile& other) { return isTurned(one, other) && std::abs(one.Top - other.Top) < JoinTolerance && std::hypot(one.X - other.X, one.Y - other.Y) < Apart; }) < 2;
	});
	return kept;
}

std::vector<LocalFloor> LocalFloors(const SitePose& pose, const std::vector<FloorTile>& floors)
{
	constexpr double YawTolerance = 0.1;
	std::vector<LocalFloor> local;
	for (const FloorTile& floor : floors)
	{
		const Point at = Rotate({floor.X - pose.X, floor.Y - pose.Y}, -pose.Yaw);
		const double x = std::round(at.X / TileMeters - 0.5);
		const double y = std::round(at.Y / TileMeters - 0.5);
		const bool isAligned = std::abs(at.X - (x + 0.5) * TileMeters) <= JoinTolerance && std::abs(at.Y - (y + 0.5) * TileMeters) <= JoinTolerance;
		if (isAligned && std::abs(std::remainder(floor.Yaw - pose.Yaw, 90.0)) <= YawTolerance)
		{
			local.push_back({static_cast<std::int32_t>(x), static_cast<std::int32_t>(y), floor.Top});
		}
	}
	return local;
}

SitePose SnapToGrid(const SitePose& pose) { return {ToTileEdge(pose.X), ToTileEdge(pose.Y), QuarterTurn(pose.Yaw)}; }

SitePose Nudge(const SitePose& pose, double viewYaw, double forward, double right)
{
	const Point step = Rotate({forward, right}, pose.Yaw + QuarterTurn(viewYaw - pose.Yaw));
	return {pose.X + step.X, pose.Y + step.Y, pose.Yaw};
}

FloorHeight Raise(const FloorHeight& height, double current, double meters) { return {height.Fixed.value_or(current) + meters, height.Raised + meters}; }

SitePose TurnInPlace(const SitePose& pose, std::int32_t quarters, const SiteSize& size)
{
	const double pivot = std::floor(size.Width / TileMeters / 2.0) * TileMeters;
	const double yaw = pose.Yaw + quarters * 90.0;
	const Point before = Rotate({0.0, pivot}, pose.Yaw);
	const Point after = Rotate({0.0, pivot}, yaw);
	return {pose.X + before.X - after.X, pose.Y + before.Y - after.Y, yaw};
}

double MaxDropMeters(bool hasFloor, bool hasPillar)
{
	if (!hasFloor)
	{
		return 1.0;
	}
	return hasPillar ? 20.0 : 4.0;
}

std::int32_t PillarLevels(double gap) { return gap > 0.0 ? static_cast<std::int32_t>(std::ceil(gap / PillarMeters)) : 0; }

std::vector<double> PillarOffsets(double length)
{
	const double span = length - 2.0 * PillarInsetMeters;
	const std::int32_t gaps = std::max(1, static_cast<std::int32_t>(std::ceil(span / MaxPillarGap)));
	std::vector<double> offsets;
	for (std::int32_t index = 0; index <= gaps; ++index)
	{
		offsets.push_back(PillarInsetMeters + span * index / gaps);
	}
	return offsets;
}

bool NeedsSteps(double floor, std::optional<double> ground) { return !ground || floor - *ground > WalkableStep; }

std::vector<std::size_t> CoveredFloors(const Plan& plan, const std::vector<LocalFloor>& floors, double level)
{
	std::vector<std::size_t> covered;
	for (std::size_t index = 0; index < plan.Placements.size(); ++index)
	{
		const Placement& item = plan.Placements[index];
		if ((item.Kind != Part::Floor && item.Kind != Part::ForecourtFloor) || item.Position.Z != 0.0)
		{
			continue;
		}
		const auto isSame = [&](const LocalFloor& floor) { return floor.X == std::floor(item.Position.X / TileMeters) && floor.Y == std::floor(item.Position.Y / TileMeters) && std::abs(floor.Top - level) <= JoinTolerance; };
		if (std::any_of(floors.begin(), floors.end(), isSame))
		{
			covered.push_back(index);
		}
	}
	return covered;
}

Plan WithoutPlacements(const Plan& plan, const std::vector<std::size_t>& dropped)
{
	Plan rest = plan;
	rest.Placements.clear();
	std::vector<std::size_t> moved(plan.Placements.size(), 0);
	for (std::size_t index = 0; index < plan.Placements.size(); ++index)
	{
		moved[index] = rest.Placements.size();
		if (std::find(dropped.begin(), dropped.end(), index) == dropped.end())
		{
			rest.Placements.push_back(plan.Placements[index]);
		}
	}
	for (std::vector<Connection>* links : {&rest.Connections, &rest.LightWires})
	{
		for (Connection& link : *links)
		{
			for (Endpoint* end : {&link.From, &link.To})
			{
				if (end->Placement)
				{
					end->Placement = moved[*end->Placement];
				}
			}
		}
	}
	if (rest.ExternalPowerPole < moved.size())
	{
		rest.ExternalPowerPole = moved[rest.ExternalPowerPole];
	}
	for (std::size_t& pole : rest.LightPoles)
	{
		pole = moved[pole];
	}
	return rest;
}
}
