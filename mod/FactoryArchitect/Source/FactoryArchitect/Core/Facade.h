#pragma once

#include "FactoryPlan.h"

namespace FactoryArchitect
{
constexpr double WallHalf = 0.25;
// 토대의 두께만큼 내려 바닥 옆면까지 가린다.
constexpr double GroundFoot = -1.0;
// 외벽 조명이 옆선에서 밖으로 나오는 거리와, 처마에서 그 아랫면까지.
constexpr double FloodlightReach = 5.2;
constexpr double FloodlightDrop = 3.0;

struct FacadeDefinition
{
	const wchar_t* Name;
	// 옆선에서 밖으로 나오는 거리.
	double Reach = 0.0;
	// foot 은 외벽이 시작하는 높이. 바닥보다 높으면 그 위의 벽에만 붙인다.
	std::vector<BeamLine> (*Raise)(const Plan& plan, const std::vector<RoofColumn>& columns, double foot) = nullptr;
	bool HasLights = false;
};

// 첫 외벽은 아무것도 세우지 않는다.
const std::vector<FacadeDefinition>& Facades();

// 바닥에서 옆벽의 꼭대기까지.
double SideMeters(const std::vector<RoofColumn>& columns, bool isRight, double eaves);
}
