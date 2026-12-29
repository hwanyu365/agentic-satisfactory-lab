#pragma once

#include "FactoryPlan.h"

namespace FactoryArchitect
{
struct FacadeDefinition
{
	const wchar_t* Name;
	// 옆선에서 밖으로 나오는 거리.
	double Reach = 0.0;
	std::vector<BeamLine> (*Raise)(const Plan& plan, const std::vector<RoofColumn>& columns) = nullptr;
};

// 첫 외벽은 아무것도 세우지 않는다.
const std::vector<FacadeDefinition>& Facades();

// 바닥에서 옆벽의 꼭대기까지.
double SideMeters(const std::vector<RoofColumn>& columns, bool isRight, double eaves);
}
