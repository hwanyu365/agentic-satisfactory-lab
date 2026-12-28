#include "UnlockSource.h"

#include <algorithm>
#include <tuple>

namespace FactoryArchitect
{
namespace
{
using EntryIds = std::vector<std::size_t>;

auto OrderOf(const std::vector<UnlockEntry>& entries, std::size_t index)
{
	const UnlockEntry& entry = entries[index];
	return std::make_tuple(entry.Kind, entry.Kind == UnlockKind::Milestone ? entry.Tier : 0, index);
}

bool Holds(const EntryIds& ids, std::size_t id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); }

// 비어 있으면 이 항목으로는 풀 수 없다.
EntryIds StepsTo(const std::vector<UnlockEntry>& entries, std::size_t target, EntryIds& visited);

template <typename Gives>
EntryIds EarliestSteps(const std::vector<UnlockEntry>& entries, EntryIds& visited, Gives gives)
{
	const auto latest = [&](const EntryIds& steps) {
		auto order = OrderOf(entries, steps.front());
		for (const std::size_t step : steps)
		{
			order = std::max(order, OrderOf(entries, step));
		}
		return order;
	};
	EntryIds best;
	for (std::size_t index = 0; index < entries.size(); ++index)
	{
		if (!gives(entries[index]))
		{
			continue;
		}
		EntryIds steps = StepsTo(entries, index, visited);
		if (!steps.empty() && (best.empty() || latest(steps) < latest(best)))
		{
			best = std::move(steps);
		}
	}
	return best;
}

EntryIds StepsTo(const std::vector<UnlockEntry>& entries, std::size_t target, EntryIds& visited)
{
	const UnlockEntry& entry = entries[target];
	if (entry.Kind != UnlockKind::Hidden)
	{
		return entry.Done ? EntryIds() : EntryIds{target};
	}
	if (Holds(visited, target))
	{
		return {};
	}
	visited.push_back(target);
	EntryIds steps;
	for (const std::size_t need : entry.Needs)
	{
		if (!entries[need].Done)
		{
			steps.push_back(need);
		}
	}
	if (std::none_of(steps.begin(), steps.end(), [&](std::size_t step) { return Holds(entries[step].Opens, target); }))
	{
		const EntryIds openers = EarliestSteps(entries, visited, [&](const UnlockEntry& one) { return Holds(one.Opens, target); });
		steps.insert(steps.end(), openers.begin(), openers.end());
	}
	visited.pop_back();
	return steps;
}
}

std::vector<std::size_t> UnlocksFor(const std::vector<UnlockEntry>& entries, std::size_t recipe)
{
	const auto gives = [&](const UnlockEntry& one) { return Holds(one.Recipes, recipe); };
	if (std::any_of(entries.begin(), entries.end(), [&](const UnlockEntry& one) { return one.Done && gives(one); }))
	{
		return {};
	}
	EntryIds visited;
	return EarliestSteps(entries, visited, gives);
}

std::wstring DescribeUnlocks(const std::vector<UnlockEntry>& entries, std::vector<std::size_t> wanted)
{
	const auto groupOf = [&](std::size_t index) { return std::make_pair(entries[index].Kind, entries[index].Kind == UnlockKind::Milestone ? entries[index].Tier : 0); };
	std::stable_sort(wanted.begin(), wanted.end(), [&](std::size_t left, std::size_t right) { return groupOf(left) < groupOf(right); });
	std::wstring text;
	std::vector<std::wstring> names;
	for (std::size_t index = 0; index < wanted.size(); ++index)
	{
		const UnlockEntry& entry = entries[wanted[index]];
		const bool isNew = index == 0 || groupOf(wanted[index - 1]) != groupOf(wanted[index]);
		if (isNew)
		{
			names.clear();
			text += text.empty() ? L"" : L" / ";
			text += entry.Kind == UnlockKind::Research ? L"MAM: " : entry.Kind == UnlockKind::Milestone ? L"마일스톤 " + std::to_wstring(entry.Tier) + L"단계: " : entry.Kind == UnlockKind::Shop ? L"AWESOME 상점: " : entry.Kind == UnlockKind::Drive ? L"하드 드라이브: " : L"";
		}
		if (std::find(names.begin(), names.end(), entry.Name) != names.end())
		{
			continue;
		}
		text += (isNew ? L"" : L", ") + entry.Name;
		names.push_back(entry.Name);
	}
	return text;
}
}
