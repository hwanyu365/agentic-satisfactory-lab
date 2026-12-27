#pragma once

#include "FactoryPlan.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace FactoryArchitect
{
struct NodeSupply
{
	std::int32_t Nodes = 0;
	// Catalog.Miners 의 자리.
	std::size_t Miner = 0;
	// Plan.BeltGrade 와 같은 번호.
	std::size_t Belt = 0;
};

// 채굴기를 하나도 해제하지 않았으면 비어 있다.
std::optional<NodeSupply> SupplyFrom(double perMinute, double purity, const Catalog& catalog);
}
