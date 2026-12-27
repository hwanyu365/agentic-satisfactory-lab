#pragma once

#include "FactoryPlan.h"

#include <cstdint>
#include <vector>

namespace FactoryArchitect
{
bool IsBoosted(const Request& request, RecipeKind recipe);
// 같은 품목을 만드는 다른 레시피로 바꿔도 켜져 있다.
Request WithBoost(Request request, RecipeKind recipe, bool on);
// 증폭할 수 있는 단계의 지금 레시피. 마지막 단계부터.
std::vector<RecipeKind> BoostStepsOf(const Request& request, const Catalog& catalog);
// 소머슬룹이 모자라지 않은 것으로 계획할 때 쓴다.
std::vector<ItemAmount> EnoughShards(const Catalog& catalog);
}
