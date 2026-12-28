#pragma once

#include "MineLink.h"

namespace FactoryArchitect
{
// 액체를 밀어 올리는 자리. 유체를 내보내는 연결구나 펌프다.
struct PipeSource
{
	double Z = 0.0;
	double Lift = 0.0;
};

struct PipeFlow
{
	double PerMinute = 0.0;
	double Missing = 0.0;
	double Spare = 0.0;
};

// 액체가 길을 넘어 top 까지 가는 데 모자라는 높이. 기체면 sources 를 비운다.
double LiftShort(const std::vector<PipeSource>& sources, const LinkRoute& route, double top);

// need 가 비어 있으면 모자라거나 남는 양을 알 수 없다.
PipeFlow FlowThrough(double given, std::optional<double> need, double limit);

std::vector<ItemAmount> PipeCost(const LinkRoute& route, std::int32_t poles, const Catalog& catalog);
}
