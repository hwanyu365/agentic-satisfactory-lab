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

// 문 쪽 옆벽 밖에서 컨테이너의 바닥이 차지하는 폭과, 앞벽에서 뒤로 들어간 깊이.
constexpr double ContainerYardMeters = 8.0;
constexpr double ContainerStackMeters = 8.0;
constexpr double ContainersHigh = 8.0;

std::vector<Placement> ContainersOf(const Plan& plan);
std::vector<Placement> ContainerFloorOf(const Plan& plan);
// 품목을 알 수 없는 입출구에는 놓지 않는다.
std::vector<Placement> PortSignsOf(const Plan& plan, const Request& request, const Catalog& catalog);
}
