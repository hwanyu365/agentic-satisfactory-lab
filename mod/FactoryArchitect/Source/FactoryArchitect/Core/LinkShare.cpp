#include "LinkShare.h"

#include <algorithm>
#include <cmath>

namespace FactoryArchitect
{
namespace
{
// 홀수 미터는 벨트의 재료를 세는 반올림이 갈리는 길이라 피한다.
constexpr double LiftAhead = 3.2;
constexpr double BranchStraight = 1.4;
constexpr double ShareRounding = 1e-6;

Vector Moved(const Vector& from, double x, double y, double meters) { return {from.X + x * meters, from.Y + y * meters, from.Z}; }
}

Vector Moved(const Vector& from, const LinkTarget& way, double meters) { return Moved(from, way.IntoX, way.IntoY, meters); }

std::vector<std::size_t> ChooseShared(const std::vector<ShareInlet>& inlets, double most)
{
	if (inlets.empty())
	{
		return {};
	}
	std::vector<std::size_t> chosen{0};
	if (!inlets.front().PerMinute)
	{
		return chosen;
	}
	std::vector<std::size_t> order;
	for (std::size_t index = 1; index < inlets.size(); ++index)
	{
		order.push_back(index);
	}
	std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return std::abs(inlets[a].Away) < std::abs(inlets[b].Away); });
	std::vector<const void*> fed = inlets.front().Machines;
	double sum = *inlets.front().PerMinute;
	for (const std::size_t index : order)
	{
		const ShareInlet& inlet = inlets[index];
		const bool isFed = std::any_of(inlet.Machines.begin(), inlet.Machines.end(), [&](const void* machine) { return std::find(fed.begin(), fed.end(), machine) != fed.end(); });
		if (!inlet.PerMinute || isFed)
		{
			continue;
		}
		sum += *inlet.PerMinute;
		if (chosen.size() == MaxShared || sum > most + ShareRounding)
		{
			break;
		}
		chosen.push_back(index);
		fed.insert(fed.end(), inlet.Machines.begin(), inlet.Machines.end());
	}
	return chosen;
}

LinkShare ShareInlets(const std::vector<ShareTarget>& targets, double side, double rise, const Catalog& catalog)
{
	LinkShare share;
	share.Rise = rise;
	if (targets.empty())
	{
		return share;
	}
	const LinkTarget& wall = targets.front().At;
	const double outX = side > 0.0 ? wall.IntoY : -wall.IntoY;
	const double outY = side > 0.0 ? -wall.IntoX : wall.IntoX;
	const auto away = [&](const Vector& at) { return (at.X - wall.At.X) * outX + (at.Y - wall.At.Y) * outY; };
	double left = 0.0;
	for (std::size_t index = 0; index < targets.size(); ++index)
	{
		const Vector& end = targets[index].At.At;
		ShareBranch branch;
		branch.Inlet = index;
		branch.End = end;
		branch.Grade = SlowestBelt(targets[index].PerMinute, catalog);
		if (rise > 0.0)
		{
			branch.Lift = Moved(end, wall.IntoX, wall.IntoY, -LiftAhead);
			branch.Lift->Z += rise;
		}
		left += targets[index].PerMinute;
		share.Branches.push_back(std::move(branch));
	}
	std::stable_sort(share.Branches.begin(), share.Branches.end(), [&](const ShareBranch& a, const ShareBranch& b) { return away(a.End) > away(b.End); });
	const auto arrival = [](const ShareBranch& branch) { return branch.Lift.value_or(branch.End); };
	if (targets.size() == 1)
	{
		share.Entry = {arrival(share.Branches.front()), wall.IntoX, wall.IntoY};
		return share;
	}
	// 낮은 배선도 이웃한 입구에 승강기가 설 자리를 남기고 굽는다.
	const double runIn = rise > 0.0 ? RunInMeters : RunInMeters + LiftAhead;
	const double axis = away(share.Branches.back().End) - (SplitterPort + BranchStraight + BendMeters);
	for (std::size_t order = 0; order < share.Branches.size(); ++order)
	{
		ShareBranch& branch = share.Branches[order];
		const LinkTarget end{arrival(branch), wall.IntoX, wall.IntoY};
		const Vector corner = Moved(end.At, wall.IntoX, wall.IntoY, -(runIn + BendMeters) - SplitterSpacing * static_cast<double>(share.Branches.size() - 1 - order));
		branch.Splitter = Moved(corner, outX, outY, axis - away(corner));
		branch.Route = BentRoute(Moved(*branch.Splitter, outX, outY, SplitterPort), outX, outY, corner, end);
		left -= targets[branch.Inlet].PerMinute;
		branch.Onward = SlowestBelt(left, catalog);
	}
	share.Entry = {Moved(*share.Branches.front().Splitter, wall.IntoX, wall.IntoY, -SplitterPort), wall.IntoX, wall.IntoY};
	return share;
}

LinkBelt StraightBelt(const Vector& from, const Vector& to)
{
	const Vector along{to.X - from.X, to.Y - from.Y, to.Z - from.Z};
	return {from, to, along, along, std::hypot(along.X, along.Y, along.Z)};
}

std::vector<ShareBelt> BeltsOf(const LinkShare& share)
{
	const double x = share.Entry.IntoX;
	const double y = share.Entry.IntoY;
	std::vector<ShareBelt> belts;
	for (std::size_t order = 0; order < share.Branches.size(); ++order)
	{
		const ShareBranch& branch = share.Branches[order];
		if (branch.Splitter && order + 1 < share.Branches.size())
		{
			belts.push_back({StraightBelt(Moved(*branch.Splitter, x, y, SplitterPort), Moved(*share.Branches[order + 1].Splitter, x, y, -SplitterPort)), branch.Onward, std::nullopt});
		}
		for (const LinkBelt& belt : BeltsOf(branch.Route))
		{
			belts.push_back({belt, branch.Grade, std::nullopt});
		}
		if (branch.Lift)
		{
			belts.push_back({StraightBelt({branch.Lift->X, branch.Lift->Y, branch.End.Z}, branch.End), branch.Grade, std::nullopt});
		}
		if (branch.Lift || branch.Splitter)
		{
			belts.back().Inlet = branch.Inlet;
		}
	}
	return belts;
}

std::vector<ItemAmount> ShareCost(const LinkShare& share, const Catalog& catalog)
{
	std::vector<ItemAmount> total;
	for (const ShareBelt& belt : BeltsOf(share))
	{
		AddCost(total, belt.Grade > 0 ? catalog.FasterBelts[belt.Grade - 1].BeltCost : catalog.Cost[SlotOf(0, Part::Belt)], RoundedUnits(belt.Belt.Meters, catalog.BeltMetersPerCost));
	}
	for (const ShareBranch& branch : share.Branches)
	{
		if (branch.Splitter)
		{
			AddCost(total, catalog.Cost[SlotOf(0, Part::Splitter)], 1);
		}
		if (branch.Lift)
		{
			AddCost(total, branch.Grade > 0 ? catalog.FasterBelts[branch.Grade - 1].LiftCost : catalog.Cost[SlotOf(0, Part::Lift)], CostUnits(share.Rise, catalog.LiftMetersPerCost));
		}
	}
	return total;
}
}
