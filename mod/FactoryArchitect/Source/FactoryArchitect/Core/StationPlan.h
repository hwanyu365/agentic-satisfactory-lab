#pragma once

#include "RoadJunction.h"

#include <functional>

namespace FactoryArchitect
{
struct HallRequest
{
	bool Built = false;
	std::size_t Style = 0;
	std::size_t Shape = 0;
	// 벽 없이 기둥과 지붕만 세운다.
	bool Open = false;
	// 벽이 있을 때만 두른다.
	std::size_t Facade = 0;
};

struct StationRequest
{
	std::int32_t Cars = 2;
	bool Asphalt = false;
	HallRequest Hall;
	bool Fluid = false;
};

// 건물의 긴 양옆에서 벨트와 차가 지나도록 비우는 높이.
constexpr double ArcadeMeters = 8.0;

// x 가 용마루를 따라가는 건물의 외벽. 비운 높이 위의 벽에만 붙는다.
std::vector<BeamLine> HallFacade(const HallRequest& request, std::int32_t length, std::int32_t across, double eaves);

constexpr std::int32_t MaxStationCars = 4;
constexpr double PlatformMeters = 16.0;

struct YardRequest
{
	std::int32_t Stops = 1;
	bool Asphalt = false;
	HallRequest Hall;
	bool Fluid = false;
};

// 가장 긴 정류장의 한쪽 끝을 조준해도 반대쪽 끝의 바닥까지 닿는 거리.
constexpr double YardReach = 120.0;
constexpr std::int32_t MaxYardStops = 3;

struct DockRequest
{
	bool Trucks = false;
	StationRequest Rail;
	YardRequest Yard;
};

// 선로가 시작하는 끝에서 곧게 뻗는 바닥. 벨트 쪽이 한 칸 넓고, 건물을 세우면 양쪽이 같다.
RoadLayout StationLayout(std::int32_t cars, bool withHall = false);

// 시작하는 변의 왼쪽 끝에서 선로까지의 거리.
double StationRail(bool beltsRight, bool withHall = false);

struct StationPort
{
	enum class Use
	{
		BeltIn,
		BeltOut,
		PipeIn,
		PipeOut,
		Fuel,
		Power
	};

	Use Kind = Use::BeltIn;
	Vector At;
};

// 플랫폼 하나에서 플레이어가 이을 자리. 위치의 기준은 Plan 과 같다.
std::vector<StationPort> PortsOf(const Placement& platform);

// 플랫폼의 Facing 은 벨트를 잇는 쪽, 역의 Facing 은 기차가 들어가는 쪽이다. 플랫폼은 놓인 순서로 이어진다.
std::variant<Plan, Locked> MakeStation(const StationRequest& request, bool beltsRight, const Catalog& catalog);

// 도로의 가장자리에서 바깥으로 뻗는 바닥. 폭은 도로를 따라 잰다.
RoadLayout YardLayout(std::int32_t stops);

// 도로 쪽 가장자리의 양 끝에 있는, 차가 드나드는 자리.
constexpr std::int32_t YardMouthTiles = 2;
std::vector<RoadMouth> YardMouths(std::int32_t stops);

// 도로 쪽 가장자리의 모든 칸이 같은 높이의 바닥에 닿는지 본다.
bool BesideFloor(const std::vector<LocalFloor>& floors, std::int32_t widthTiles, double top);

struct YardSpot
{
	SitePose Pose;
	double Top = 0.0;
	// 드나드는 자리가 모두 비었는지.
	bool Open = false;
};

// 조준한 바닥에서 가까운 가장자리나 그 맞은편에 맞춘 자리.
std::optional<YardSpot> FindYard(const std::vector<FloorTile>& floors, const FloorTile& floor, double x, double y, std::int32_t stops, bool otherSide, const std::function<bool(const SitePose&)>& isOpen);

std::vector<RoadPost> YardPosts(std::int32_t stops);

std::variant<Plan, Locked> MakeYard(const YardRequest& request, const Catalog& catalog);
}
