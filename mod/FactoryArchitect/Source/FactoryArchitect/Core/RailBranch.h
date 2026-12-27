#pragma once

#include "RailPlan.h"
#include "SitePlacement.h"

namespace FactoryArchitect
{
// 기존 선로를 따라 떠나자마자 옆으로 꺾는 길. 끝점이 선로에 너무 가까우면 비어 있다.
std::vector<RoadSlice> BranchSlices(double right, std::int32_t widthTiles);

// 기존 바닥에 없어 새로 깔아야 하는 칸. base 는 길의 높이 0 이 놓이는 높이다.
std::vector<LocalFloor> NewTiles(const RoadLayout& layout, const std::vector<LocalFloor>& floors, double base);

// 기존 바닥에 조금이라도 걸친 마지막 조각까지의 수.
std::size_t LaidSlices(const RoadLayout& layout, const std::vector<LocalFloor>& floors, double base);

// 같은 자리에 바닥이 이미 있는 부품을 뺀다.
Plan WithoutLaid(const Plan& plan, const std::vector<LocalFloor>& floors, double base);
}
