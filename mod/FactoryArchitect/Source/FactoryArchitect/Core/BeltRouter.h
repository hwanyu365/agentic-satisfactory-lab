#pragma once

#include "FactoryPlan.h"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace FactoryArchitect
{
// 벨트가 지나는 격자의 한 자리. 층마다 네 높이가 있다.
struct GridPoint
{
	std::int32_t X = 0;
	std::int32_t Y = 0;
	std::int32_t Layer = 0;
	bool operator==(const GridPoint&) const = default;
};

// 기계나 벽의 연결구와, 거기에 닿는 격자 자리.
struct GridPort
{
	GridPoint At;
	// 물건이 흐르는 쪽.
	Direction Flow = Direction::Back;
	Endpoint Port;
};

// 아직 잇지 않은 연결구의 앞. 다른 벨트가 Cost 만큼 돌아서라도 피한다.
struct PortHold
{
	GridPoint At;
	// 연결구에서 기계 밖으로 나가는 쪽.
	Direction Away = Direction::Front;
	double Cost = 0.0;
};

struct RouteBox
{
	double MinX = 0.0;
	double MaxX = 0.0;
	double MinY = 0.0;
	double MaxY = 0.0;
	double MinZ = 0.0;
	double MaxZ = 0.0;
};

class BeltRouter
{
public:
	static constexpr double GridMeters = 2.0;
	static constexpr std::int32_t LayersPerStorey = 4;

	BeltRouter(double depth, double width, std::int32_t storeys, double storeyMeters);

	void Block(const RouteBox& box);
	void Hold(const std::vector<PortHold>& holds);
	// 모든 From 을 모아 모든 To 로 나눈다. fromAny 나 toAny 면 그 가운데 하나만 쓰고 고른 것을 돌려준다.
	std::optional<std::size_t> Connect(const std::vector<GridPort>& from, const std::vector<GridPort>& to, bool fromAny, bool toAny);
	// 놓은 분배기, 병합기, 승강기와 벨트를 plan 에 더한다.
	bool Emit(std::vector<Placement>& placements, std::vector<Connection>& connections) const;

	double HeightOf(std::int32_t layer) const;
	// 지금까지 길을 찾으며 살핀 자리의 수. 시계와 달리 같은 입력이면 늘 같다.
	std::int64_t Effort() const { return mEffort; }

private:
	// 물건이 지나는 격자의 한 자리. 방향은 모두 물건이 흐르는 쪽이다.
	struct Node
	{
		GridPoint At;
		std::uint8_t In = 0;
		std::uint8_t Out = 0;
		std::array<std::int32_t, 4> Next{-1, -1, -1, -1};
		// 승강기의 다른 끝.
		std::int32_t LiftTo = -1;
		std::int32_t LiftFrom = -1;
		std::optional<GridPort> Source;
		std::optional<GridPort> Sink;
	};
	using Net = std::vector<Node>;

	struct Step
	{
		GridPoint At;
		Direction Flow = Direction::Back;
	};

	struct Stop
	{
		GridPoint At;
		Direction Flow = Direction::Back;
		double Cost = 0.0;
		// 갈라지거나 모이는 자리. 기계의 연결구면 -1 이다.
		std::int32_t Joint = -1;
		// 바로 앞의 분배기나 병합기에서 떨어진 칸.
		std::int32_t Run = 2;
		std::size_t Port = 0;
	};

	struct Found
	{
		std::vector<Step> Path;
		std::size_t Seed = 0;
		std::size_t Goal = 0;
	};

	std::size_t Spot(const GridPoint& at) const { return (static_cast<std::size_t>(at.Layer) * mSizeY + at.Y) * mSizeX + at.X; }
	bool Inside(const GridPoint& at) const { return at.X >= 0 && at.Y >= 0 && at.X < mSizeX && at.Y < mSizeY; }
	RouteBox BoxAt(const GridPoint& at, double side, double down, double up) const;
	bool IsClear(const RouteBox& box) const;
	// 곧은 벨트의 한가운데에 병합기를 끼울 수 있는가.
	bool FitsOnBelt(const GridPoint& at, Direction way) const;
	void Raster(const RouteBox& box);
	void RasterNet(const Net& net, std::vector<RouteBox>* kept);
	bool IsStraight(const Node& node) const;
	// 이 자리에 분배기나 병합기가 들어가는가. 이어진 벨트는 닿아도 된다.
	bool FitsJunction(const Net& net, std::int32_t node) const;
	bool FitsBranch(const Net& net, std::int32_t node, const GridPoint& cell) const;
	std::vector<Stop> MergeStops(const Net& net) const;
	std::vector<Stop> SplitStops(const Net& net) const;
	std::optional<Found> Search(const std::vector<Stop>& seeds, const std::vector<Stop>& goals) const;
	// starts 가운데 하나, ends 가운데 하나를 처음 잇는다.
	std::optional<std::size_t> ConnectFrom(const std::vector<GridPort>& from, const std::vector<GridPort>& to, bool fromAny, bool toAny, std::optional<std::size_t> start, std::optional<std::size_t> end);
	// 찾은 길이 제 승강기를 지나면 그 자리를 피해 다시 찾는다.
	std::optional<Found> Find(const std::vector<Stop>& seeds, const std::vector<Stop>& goals);
	std::optional<GridPoint> MeetsItselfAt(const std::vector<Step>& path) const;
	void Add(Net& net, const Found& found, const std::vector<Stop>& seeds, const std::vector<Stop>& goals, const std::vector<GridPort>& from, const std::vector<GridPort>& to);

	std::int32_t mSizeX;
	std::int32_t mSizeY;
	std::int32_t mLayers;
	double mStoreyMeters;
	std::vector<RouteBox> mBlocks;
	std::vector<std::uint8_t> mNoBelt;
	std::vector<std::uint8_t> mNoJunction;
	// 이 높이에서 바로 위 높이까지 승강기가 지나지 못한다.
	std::vector<std::uint8_t> mNoShaft;
	std::vector<float> mHeld;
	// 길 하나를 찾을 때마다 지우지 않고 mRun 이 같은 것만 읽는다.
	struct Mark
	{
		float Cost = 0.0f;
		std::int32_t From = -1;
		std::uint32_t Run = 0;
	};
	mutable std::vector<Mark> mMarks;
	mutable std::vector<std::int32_t> mGoals;
	std::vector<GridPoint> mPoints;
	mutable std::vector<std::uint8_t> mOpen;
	mutable std::uint32_t mRun = 0;
	mutable std::int64_t mEffort = 0;
	std::vector<Net> mNets;
};
}
