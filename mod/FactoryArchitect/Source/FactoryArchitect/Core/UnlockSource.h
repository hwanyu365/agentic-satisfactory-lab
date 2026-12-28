#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace FactoryArchitect
{
// 알려 줄 순서. Hidden 은 다른 항목을 얻을 때 함께 풀려 플레이어에게 보이지 않는다.
enum class UnlockKind : std::uint8_t
{
	Hub,
	Research,
	Milestone,
	Shop,
	Drive,
	Hidden,
};

struct UnlockEntry
{
	UnlockKind Kind = UnlockKind::Hidden;
	std::int32_t Tier = 0;
	std::wstring Name;
	std::vector<std::size_t> Recipes;
	// 함께 풀어 주려 하는 항목.
	std::vector<std::size_t> Opens;
	// 모두 얻어야 풀리는 항목.
	std::vector<std::size_t> Needs;
	bool Done = false;
};

// 레시피를 풀기 위해 아직 얻어야 하는 항목을 모두 낸다. 알 수 없으면 비어 있다.
std::vector<std::size_t> UnlocksFor(const std::vector<UnlockEntry>& entries, std::size_t recipe);
// 같은 곳에서 얻는 것끼리 묶는다.
std::wstring DescribeUnlocks(const std::vector<UnlockEntry>& entries, std::vector<std::size_t> wanted);
}
