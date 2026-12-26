#pragma once

#include "FactoryPlan.h"

namespace FactoryArchitect
{
constexpr double PierMeters = 4.0;

// joint 는 칸 경계 번호다.
double PierY(std::size_t tiles, std::int32_t joint);
double CanopyY(std::size_t tiles);

// 지붕을 넘지 않는 단 수를 낸다.
std::int32_t PierLevels(const std::vector<RoofColumn>& columns, std::int32_t joint, double eaves = EavesMeters);

// 받침 기둥 수를 알아야 남는 재료를 셀 수 있어 자리를 정한 뒤 다시 부른다.
Plan Decorate(const Plan& plan, const Request& request, const Catalog& catalog, const std::vector<ItemAmount>& owned, std::int32_t pillars, const std::vector<Decor>& blocked = {});
}
