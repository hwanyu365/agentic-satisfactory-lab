#pragma once

#include "FactoryPlan.h"

#include <cstddef>
#include <vector>

namespace FactoryArchitect
{
// 선택 화면이 카드 두 줄로 보이는 수.
constexpr std::size_t MaxGroupProducts = 8;

struct ProductGroup
{
	const wchar_t* Name;
	std::vector<Product> Products;
};

const std::vector<ProductGroup>& ProductGroups();
std::size_t GroupOf(Product item);
}
