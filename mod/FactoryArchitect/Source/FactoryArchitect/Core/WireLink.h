#pragma once

#include "FactoryPlan.h"

#include <functional>

namespace FactoryArchitect
{
constexpr double MaxWireLinkMeters = 1000.0;

struct WireGround
{
	// 전봇대를 세울 수 있으면 그 자리의 땅 높이. near 는 가까운 곳의 땅 높이다.
	std::function<std::optional<double>(double x, double y, double near)> FootAt;
	// 전력선이 두 점 사이를 지날 수 있는가.
	std::function<bool(const Vector& from, const Vector& to)> IsClear;
};

// 지금 발전할 수 있는 양과, 모든 기계가 돌 때 쓰는 양.
struct PowerLoad
{
	double Makes = 0.0;
	double Uses = 0.0;
};

// 세울 전봇대의 밑동을 from 쪽부터 낸다. 닿을 수 없으면 비어 있다.
std::optional<std::vector<Vector>> PolesBetween(const Vector& from, const Vector& to, double longest, const WireGround& ground);

std::vector<ItemAmount> WireCost(const Vector& from, const Vector& to, const std::vector<Vector>& feet, const Catalog& catalog);

// 두 전력망을 이었을 때 모자라는 발전량.
double PowerShort(const PowerLoad& one, const PowerLoad& other);
}
