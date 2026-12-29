#pragma once

#include "FactoryPlan.h"

namespace FactoryArchitect
{
struct InteriorDefinition
{
	const wchar_t* Name;
	bool HasAisle = false;
};

// 첫 내부는 아무것도 놓지 않는다.
const std::vector<InteriorDefinition>& Interiors();

// 문이 있는 칸 줄의 바닥을 바꾼다.
void PaveAisle(Plan& plan, std::size_t style);
std::vector<Placement> AisleRailsOf(const Plan& plan);
// 계단 옆으로 지나갈 폭이 남는 1층 건물인지.
bool HasGallery(const Plan& plan);
std::vector<Placement> GalleryOf(const Plan& plan);
}
