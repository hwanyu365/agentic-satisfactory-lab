#pragma once

#include "FactoryPlan.h"

namespace FactoryArchitect
{
struct EntranceDefinition
{
	const wchar_t* Name;
	bool HasForecourt = false;
};

// 첫 입구는 아무것도 놓지 않는다.
const std::vector<EntranceDefinition>& Entrances();

// 컨테이너의 바닥은 문 쪽 옆벽에서 밖으로 ContainerYardMeters, 앞벽에서 앞뒤로 ContainerStackMeters 씩 차지한다.
constexpr double ContainerYardMeters = 8.0;
// 컨테이너의 몸체는 바닥 끝을 조금 넘는다.
constexpr double ContainerReachMeters = 8.25;
constexpr double ContainerStackMeters = 8.0;
constexpr double ContainersHigh = 8.0;

std::vector<Placement> ContainersOf(const Plan& plan);
std::vector<Placement> ContainerFloorOf(const Plan& plan);
// 품목을 알 수 없는 입출구에는 놓지 않는다.
std::vector<Placement> PortSignsOf(const Plan& plan, const Request& request, const Catalog& catalog);
}
