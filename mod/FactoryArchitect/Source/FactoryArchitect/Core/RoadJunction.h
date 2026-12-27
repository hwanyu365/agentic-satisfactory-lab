#pragma once

#include "RoadPlan.h"
#include "SitePlacement.h"

namespace FactoryArchitect
{
// 새 길이 기존 바닥과 맞닿은 변. 위치는 변의 가운데이고 Into 는 기존 바닥 쪽이다.
struct RoadMouth
{
	Vector At;
	Direction Into = Direction::Front;
};

// 시작하는 칸이 같은 높이의 바닥에서 벗어나려면 앞으로 가야 하는 칸 수.
std::optional<std::int32_t> TilesToEdge(const std::vector<LocalFloor>& floors, std::int32_t widthTiles, double top);

// 끝에서부터 같은 높이의 바닥과 겹치는 칸을 덜어 낸다. 굽이가 걸리면 그대로 두고 false 를 낸다.
bool StopAtFloor(RoadLayout& layout, const std::vector<LocalFloor>& floors, double top);

bool EndsAtFloor(const RoadLayout& layout, const std::vector<LocalFloor>& floors, double top);

// base 는 길의 높이 0 이 놓이는 높이다.
std::vector<RoadMouth> MouthsOf(const RoadLayout& layout, const std::vector<LocalFloor>& floors, double base);

// 기존 도로의 가장자리에 선 난간의 자리인지 본다.
bool InMouth(const RoadMouth& mouth, std::int32_t widthTiles, const Vector& at);

// 입구를 지나는 차가 비워야 하는 너비의 반.
double MouthHalfWidth(std::int32_t widthTiles);

// 치우는 부품 count 개의 재료를 뺀다.
std::vector<ItemAmount> WithRefund(std::vector<ItemAmount> cost, const std::vector<ItemAmount>& part, std::int32_t count);
}
