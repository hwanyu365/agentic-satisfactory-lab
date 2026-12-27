#pragma once

#include "RoadPlan.h"

namespace FactoryArchitect
{
struct StationRequest
{
	std::int32_t Cars = 2;
	bool Asphalt = false;
};

constexpr std::int32_t MaxStationCars = 4;
constexpr double PlatformMeters = 16.0;

// 선로가 시작하는 끝에서 곧게 뻗는 바닥. 벨트 쪽이 한 칸 넓다.
RoadLayout StationLayout(std::int32_t cars);

// 시작하는 변의 왼쪽 끝에서 선로까지의 거리.
double StationRail(bool beltsRight);

struct StationPort
{
	enum class Use
	{
		BeltIn,
		BeltOut,
		Power
	};

	Use Kind = Use::BeltIn;
	Vector At;
};

// 플랫폼 하나에서 플레이어가 이을 자리. 위치의 기준은 Plan 과 같다.
std::vector<StationPort> PortsOf(const Placement& platform);

// 플랫폼의 Facing 은 벨트를 잇는 쪽, 역의 Facing 은 기차가 들어가는 쪽이다. 플랫폼은 놓인 순서로 이어진다.
std::variant<Plan, Locked> MakeStation(const StationRequest& request, bool beltsRight, const Catalog& catalog);
}
