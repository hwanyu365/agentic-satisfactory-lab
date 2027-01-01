#pragma once

#include "FactoryPlan.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace FactoryArchitect
{
struct FlowInput
{
	ItemId Item = NoItem;
	double PerMinute = 0.0;
	// 레시피의 몇째 재료인가.
	std::size_t Slot = 0;
	// 비어 있으면 밖에서 받는다.
	std::optional<std::size_t> Step;
};

// 같은 기계를 붙여 세운 한 줄.
struct FlowStep
{
	RecipeKind Recipe = RecipeKind::IronIngot;
	double PerMinute = 0.0;
	std::int32_t Machines = 0;
	std::vector<FlowInput> Inputs;
};

struct ItemFlow
{
	ItemId Item = NoItem;
	double PerMinute = 0.0;
};

// 재료를 나눠 쓰지 않고 쓰는 줄마다 제 줄에서 받는다 → 벨트 하나에 한 재료만 흐르고 갈라지지 않는다.
struct FlowTree
{
	// 쓰는 줄이 만드는 줄보다 앞에 온다. 첫째가 완제품이다.
	std::vector<FlowStep> Steps;
	// 벨트가 모자라 같은 구성을 나란히 짓는 수. 줄의 값은 한 벌의 것이다.
	std::int32_t Copies = 1;
	// 모든 벌의 합.
	std::vector<ItemFlow> Outside;
	// 모든 벌의 합.
	std::int32_t Machines = 0;
};

// 완제품부터 통합 공장에서 만들 수 있고 넣는 재료도 골랐는가.
bool BuildsInside(const Request& request);

// depth 는 완제품에서 몇 단계까지 안에서 만드는가이다. 지을 수 없는 단계가 들거나 해제하지 않은 레시피가 들면 비어 있다.
std::optional<FlowTree> FlowTreeOf(const Request& request, std::int32_t depth, const Catalog& catalog, double beltPerMinute);

// 해제하지 않은 것도 든다.
std::vector<RecipeKind> FlowRecipesOf(const Request& request, std::int32_t depth, const Catalog& catalog);

// 단계를 늘려도 안에서 만드는 것이 늘지 않는 깊이는 빼고 센다. 완제품부터 통합 공장에서 만들 수 없으면 0 이다.
std::int32_t MaxFlowDepth(const Request& request, const Catalog& catalog);
}
