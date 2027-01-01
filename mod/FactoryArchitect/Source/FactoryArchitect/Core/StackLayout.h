#pragma once

#include "FactoryPlan.h"
#include "FlowTree.h"

#include <cstdint>
#include <limits>
#include <optional>
#include <variant>
#include <vector>

namespace FactoryArchitect
{
constexpr double StackStoreyMeters = 16.0;
// 제조기는 16 의 조명 높이에 닿는다.
constexpr double ManufacturerStackStoreyMeters = 20.0;
// 안에서 만드는 레시피로 통합 공장의 층 높이를 정한다.
double StackStoreyMetersOf(const std::vector<RecipeKind>& recipes);

struct StackInlet
{
	ItemId Item = NoItem;
	// 이 재료를 쓰는 첫 기계의 레시피와 몇째 재료인가.
	RecipeKind Recipe = RecipeKind::IronIngot;
	std::size_t Input = 0;
	double PerMinute = 0.0;
	double Y = 0.0;
};

struct StackLayout
{
	std::int32_t DepthTiles = 0;
	// 계단이 놓이는 마지막 칸까지 든다.
	std::int32_t WidthTiles = 0;
	std::vector<Placement> Placements;
	std::vector<Connection> Connections;
	std::vector<StackInlet> Inlets;
	std::vector<double> OutletYs;
	// 외부 전력선과 층마다의 조명을 이을 전봇대.
	std::vector<std::size_t> StoreyPoles;
};

// 기계를 층마다 줄지어 채우고 그 사이를 벨트로 잇는다. 땅을 가장 적게 쓰는 것을 낸다.
// hasAisle 이면 오른쪽 한 칸을 문과 계단에 비운다. mostTiles 보다 넓은 것은 보지 않는다.
std::optional<StackLayout> StackLayoutOf(const FlowTree& tree, std::int32_t storeys, bool hasAisle, double beltPerMinute, std::int32_t mostTiles = std::numeric_limits<std::int32_t>::max());

struct StackPick
{
	FlowTree Tree;
	std::size_t BeltGrade = 0;
	double BeltPerMinute = 0.0;
	// 기계가 모두 돌 때 만드는 양이 고른 생산량의 몇 배인가.
	double Scale = 1.0;
	std::int32_t Storeys = 1;
	StackLayout Layout;
};

// 고른 층수까지에서 땅이 가장 적은 것 가운데 가장 낮은 것이다. 레시피를 모두 해제했어야 한다.
std::variant<StackPick, TooLarge> PickStack(const Request& request, const Catalog& catalog);
// PickStack 이 새로 찾을 것 없이 바로 답하는가. 어느 스레드에서 찾았든 안다.
bool IsStackKnown(const Request& request, const Catalog& catalog);

// 통합 공장 하나에서 마지막 기계를 몇 대까지 두는가. 지을 자리를 찾는지는 보지 않는다.
std::int32_t MostInsideLines(const Request& request, const Catalog& catalog);
// 쉬지 않는 기계 한 대의 생산량.
double MachineRateOf(RecipeKind recipe, const Catalog& catalog);

// 벌의 수가 가장 적은 벨트 가운데 가장 느린 것으로 나눈 공정.
std::optional<StackPick> FlowFor(const Request& request, const Catalog& catalog);
}
