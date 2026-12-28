#include "MineLink.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace FactoryArchitect
{
namespace
{
// 받침대로 땅을 따라갈 수 있게 한도보다 짧게 나눈다.
constexpr double PoleSpacing = 24.0;
constexpr double SpotSpacing = 2.0;
// 이보다 크게 꺾으면 굽이의 반경이 한도에 가까워진다.
constexpr double LeastCosine = -0.17;
constexpr double Settled = 1e-6;

double Flat(const Vector& a, const Vector& b) { return std::hypot(b.X - a.X, b.Y - a.Y); }

Vector Way(const Vector& from, const Vector& to)
{
	const double meters = Flat(from, to);
	return {(to.X - from.X) / meters, (to.Y - from.Y) / meters, 0.0};
}

// 이음매 뒤로 곧은 벨트를 잇는다. 끝의 높이까지 고르게 오르내린다.
void AddStraight(std::vector<Vector>& joints, const Vector& to)
{
	const Vector from = joints.back();
	const std::size_t belts = static_cast<std::size_t>(std::ceil(Flat(from, to) / PoleSpacing - Settled));
	for (std::size_t belt = 1; belt < belts; ++belt)
	{
		const double part = static_cast<double>(belt) / static_cast<double>(belts);
		joints.push_back({from.X + (to.X - from.X) * part, from.Y + (to.Y - from.Y) * part, from.Z + (to.Z - from.Z) * part});
	}
	joints.push_back(to);
}

std::variant<LinkRoute, LinkProblem> CrossOver(const LinkOutlet& outlet, const LinkTarget& target, double runOut, double runIn)
{
	const auto along = [](const Vector& from, double x, double y, double meters) { return Vector{from.X + x * meters, from.Y + y * meters, from.Z}; };
	const Vector near = along(outlet.At, outlet.OutX, outlet.OutY, runOut + BendMeters);
	const Vector far = along(target.At, target.IntoX, target.IntoY, -(runIn + BendMeters));
	const double across = Flat(near, far);
	if (across < 2.0 * BendMeters + ShortestStraight)
	{
		return LinkProblem::TooClose;
	}
	const double x = (far.X - near.X) / across;
	const double y = (far.Y - near.Y) / across;
	if (outlet.OutX * x + outlet.OutY * y < LeastCosine || target.IntoX * x + target.IntoY * y < LeastCosine)
	{
		return LinkProblem::Behind;
	}
	LinkRoute route{outlet.OutX, outlet.OutY, target.IntoX, target.IntoY, {outlet.At}, 0, std::nullopt};
	AddStraight(route.Joints, along(outlet.At, outlet.OutX, outlet.OutY, runOut));
	route.FirstBend = route.Joints.size() - 1;
	route.Joints.push_back(along(near, x, y, BendMeters));
	AddStraight(route.Joints, along(far, x, y, -BendMeters));
	route.Bend = route.Joints.size() - 1;
	route.Joints.push_back(along(target.At, target.IntoX, target.IntoY, -runIn));
	AddStraight(route.Joints, target.At);
	return route;
}

// 양 끝을 빼면 앞뒤 이음매를 함께 움직여야 하는 것은 굽이뿐이다.
struct Heights
{
	const LinkRoute& Route;
	const std::vector<LinkSpot> Spots;
	const std::vector<double>& Ground;

	std::size_t Last() const { return Route.Joints.size() - 1; }
	double Climb(std::size_t belt) const { return Route.IsBend(belt) ? 0.0 : MaxBeltSlope * Flat(Route.Joints[belt], Route.Joints[belt + 1]); }

	bool IsClear(const std::vector<double>& heights) const
	{
		for (std::size_t belt = 0; belt < Last(); ++belt)
		{
			if (std::abs(heights[belt + 1] - heights[belt]) > Climb(belt) + Settled)
			{
				return false;
			}
		}
		for (std::size_t index = 0; index < Spots.size(); ++index)
		{
			const LinkSpot& spot = Spots[index];
			const double z = heights[spot.Belt] * (1.0 - spot.Along) + heights[spot.Belt + 1] * spot.Along;
			if (z < Ground[index] + (spot.Along == 1.0 ? MinerPortHeight : BeltClearance) - Settled)
			{
				return false;
			}
		}
		return true;
	}

	// 양 끝에서 한도로 오를 때 닿는 높이.
	std::vector<double> Highest() const
	{
		std::vector<double> heights(Last() + 1);
		heights.front() = Route.Joints.front().Z;
		for (std::size_t joint = 1; joint <= Last(); ++joint)
		{
			heights[joint] = heights[joint - 1] + Climb(joint - 1);
		}
		heights.back() = Route.Joints.back().Z;
		for (std::size_t joint = Last(); joint-- > 1;)
		{
			heights[joint] = std::min(heights[joint], heights[joint + 1] + Climb(joint));
		}
		return heights;
	}

	// 다른 이음매를 그대로 둘 때 이 이음매가 내려갈 수 있는 높이. 굽이의 앞이면 뒤와 함께 내려간다.
	double Lowest(std::size_t joint, const std::vector<double>& heights) const
	{
		const std::size_t after = Route.IsBend(joint) ? joint + 1 : joint;
		double least = std::max(heights[joint - 1] - Climb(joint - 1), heights[after + 1] - Climb(after));
		for (std::size_t index = 0; index < Spots.size(); ++index)
		{
			const LinkSpot& spot = Spots[index];
			if (spot.Belt + 1 < joint || spot.Belt > after)
			{
				continue;
			}
			if (spot.Along == 1.0)
			{
				least = std::max(least, spot.Belt < after ? Ground[index] + MinerPortHeight : least);
				continue;
			}
			const double clear = Ground[index] + BeltClearance;
			const bool movesFrom = spot.Belt >= joint;
			const bool movesTo = spot.Belt < after;
			const double still = (movesFrom ? 0.0 : heights[spot.Belt] * (1.0 - spot.Along)) + (movesTo ? 0.0 : heights[spot.Belt + 1] * spot.Along);
			least = std::max(least, (clear - still) / ((movesFrom ? 1.0 - spot.Along : 0.0) + (movesTo ? spot.Along : 0.0)));
		}
		return least;
	}
};

constexpr double HurdleStep = 0.5;

std::vector<Vector> HitBy(const LinkRoute& route, const std::vector<Vector>& hurdles)
{
	std::vector<Vector> hit;
	for (std::size_t belt = 0; belt + 1 < route.Joints.size(); ++belt)
	{
		const Vector& from = route.Joints[belt];
		const Vector& to = route.Joints[belt + 1];
		const int steps = std::max(1, static_cast<int>(std::ceil(Flat(from, to) / HurdleStep)));
		for (const Vector& one : hurdles)
		{
			bool touches = false;
			for (int step = 0; step <= steps && !touches; ++step)
			{
				const double t = static_cast<double>(step) / steps;
				touches = std::hypot(from.X + (to.X - from.X) * t - one.X, from.Y + (to.Y - from.Y) * t - one.Y) < CrossingBeside && std::abs(from.Z + (to.Z - from.Z) * t - one.Z) < CrossingRise - Settled;
			}
			if (touches)
			{
				hit.push_back(one);
			}
		}
	}
	return hit;
}

// 넘을 벨트의 위에서는 땅이 그만큼 솟은 것으로 본다. 이음매 사이가 곧으므로 옆으로 조금 더 넓게 본다.
double FloorOver(const LinkSpot& spot, const std::vector<Vector>& crossed)
{
	double floor = -1e9;
	for (const Vector& one : crossed)
	{
		if (std::hypot(spot.X - one.X, spot.Y - one.Y) < CrossingBeside + HurdleStep)
		{
			floor = std::max(floor, one.Z + CrossingRise - (spot.Along == 1.0 ? MinerPortHeight : BeltClearance));
		}
	}
	return floor;
}

// 곧은 벨트를 넘을 자리의 앞뒤에서 나눈다 → 그 사이만 높이고 나머지는 낮게 둔다.
LinkRoute WithRamps(const LinkRoute& route, const std::vector<Vector>& crossed)
{
	struct Hump
	{
		double From = 0.0;
		double To = 0.0;
		double Ramp = 0.0;
	};
	LinkRoute split = route;
	split.Joints = {route.Joints.front()};
	for (std::size_t belt = 0; belt + 1 < route.Joints.size(); ++belt)
	{
		const Vector& from = route.Joints[belt];
		const Vector& to = route.Joints[belt + 1];
		if (route.IsBend(belt))
		{
			(belt == route.Bend ? split.Bend : *split.FirstBend) = split.Joints.size() - 1;
			split.Joints.push_back(to);
			continue;
		}
		const double meters = Flat(from, to);
		const int steps = std::max(1, static_cast<int>(std::ceil(meters / HurdleStep)));
		std::vector<Hump> humps;
		for (int step = 0; step <= steps; ++step)
		{
			const double t = static_cast<double>(step) / steps;
			const Vector at{from.X + (to.X - from.X) * t, from.Y + (to.Y - from.Y) * t, from.Z + (to.Z - from.Z) * t};
			double top = -1e9;
			for (const Vector& one : crossed)
			{
				top = Flat(at, one) < CrossingBeside ? std::max(top, one.Z + CrossingRise) : top;
			}
			if (top <= at.Z)
			{
				continue;
			}
			const Hump here{meters * t - HurdleStep, meters * t + HurdleStep, (top - at.Z) / MaxBeltSlope + HurdleStep};
			if (!humps.empty() && here.From - humps.back().To < here.Ramp + humps.back().Ramp + ShortestStraight)
			{
				humps.back().To = here.To;
				humps.back().Ramp = std::max(humps.back().Ramp, here.Ramp);
				continue;
			}
			humps.push_back(here);
		}
		double last = 0.0;
		for (const Hump& hump : humps)
		{
			for (const double along : {hump.From - hump.Ramp, hump.From, hump.To, hump.To + hump.Ramp})
			{
				if (along - last >= ShortestStraight && meters - along >= ShortestStraight)
				{
					const double t = along / meters;
					split.Joints.push_back({from.X + (to.X - from.X) * t, from.Y + (to.Y - from.Y) * t, from.Z + (to.Z - from.Z) * t});
					last = along;
				}
			}
		}
		split.Joints.push_back(to);
	}
	return split;
}

std::vector<double> Capped(std::vector<double> heights, double cap)
{
	for (std::size_t joint = 1; joint + 1 < heights.size(); ++joint)
	{
		heights[joint] = std::min(heights[joint], cap);
	}
	return heights;
}
}

LinkRoute BentRoute(const Vector& start, double outX, double outY, const Vector& corner, const LinkTarget& end)
{
	LinkRoute route;
	route.OutX = outX;
	route.OutY = outY;
	route.IntoX = end.IntoX;
	route.IntoY = end.IntoY;
	const double straight = Flat(start, corner) - BendMeters;
	const std::size_t belts = static_cast<std::size_t>(std::ceil(straight / PoleSpacing));
	for (std::size_t joint = 0; joint <= belts; ++joint)
	{
		const double part = static_cast<double>(joint) / static_cast<double>(belts);
		route.Joints.push_back({start.X + outX * straight * part, start.Y + outY * straight * part, start.Z + (end.At.Z - start.Z) * part});
	}
	route.Bend = belts;
	route.Joints.push_back({corner.X + end.IntoX * BendMeters, corner.Y + end.IntoY * BendMeters, end.At.Z});
	route.Joints.push_back(end.At);
	return route;
}

std::variant<LinkRoute, LinkProblem> RouteLink(const Vector& node, const LinkTarget& target)
{
	const Vector corner{target.At.X - target.IntoX * (RunInMeters + BendMeters), target.At.Y - target.IntoY * (RunInMeters + BendMeters), target.At.Z};
	const double toCorner = Flat(node, corner);
	if (Flat(node, target.At) > MaxLinkMeters)
	{
		return LinkProblem::TooFar;
	}
	if (toCorner < MinerPortMeters + ShortestStraight + BendMeters)
	{
		return LinkProblem::TooClose;
	}
	const double outX = (corner.X - node.X) / toCorner;
	const double outY = (corner.Y - node.Y) / toCorner;
	if (outX * target.IntoX + outY * target.IntoY < LeastCosine)
	{
		return LinkProblem::Behind;
	}
	return BentRoute({node.X + outX * MinerPortMeters, node.Y + outY * MinerPortMeters, node.Z + MinerPortHeight}, outX, outY, corner, target);
}

std::variant<LinkRoute, LinkProblem> RouteLink(const LinkOutlet& outlet, const LinkTarget& target)
{
	if (Flat(outlet.At, target.At) > MaxLinkMeters)
	{
		return LinkProblem::TooFar;
	}
	const std::variant<LinkRoute, LinkProblem> shortest = CrossOver(outlet, target, RunInMeters, RunInMeters);
	if (std::holds_alternative<LinkRoute>(shortest))
	{
		return shortest;
	}
	// 덜 나온 쪽의 곧은 벨트를 늘이면 나란한 두 건물 사이를 직각으로 건너간다.
	const double x = target.At.X - outlet.At.X - (target.IntoX + outlet.OutX) * (RunInMeters + BendMeters);
	const double y = target.At.Y - outlet.At.Y - (target.IntoY + outlet.OutY) * (RunInMeters + BendMeters);
	const double ahead = std::max(0.0, x * outlet.OutX + y * outlet.OutY);
	const double behind = std::max(0.0, x * target.IntoX + y * target.IntoY);
	// 다 늘이면 두 굽이가 너무 가까워지는 자리에서는 덜 늘인다.
	for (const double part : {1.0, 0.75, 0.5, 0.25})
	{
		for (const auto& [runOut, runIn] : {std::pair{ahead * part, 0.0}, std::pair{0.0, behind * part}})
		{
			const std::variant<LinkRoute, LinkProblem> longer = CrossOver(outlet, target, RunInMeters + runOut, RunInMeters + runIn);
			if (std::holds_alternative<LinkRoute>(longer))
			{
				return longer;
			}
		}
	}
	return shortest;
}

std::vector<LinkBelt> BeltsOf(const LinkRoute& route)
{
	std::vector<LinkBelt> belts;
	for (std::size_t index = 0; index + 1 < route.Joints.size(); ++index)
	{
		const Vector& from = route.Joints[index];
		const Vector& to = route.Joints[index + 1];
		const Vector along{to.X - from.X, to.Y - from.Y, to.Z - from.Z};
		if (!route.IsBend(index))
		{
			belts.push_back({from, to, along, along, std::hypot(along.X, along.Y, along.Z)});
			continue;
		}
		// 원호에 가장 가까운 3차 곡선.
		const bool leaves = index == route.FirstBend;
		const Vector before = leaves || !route.FirstBend ? Vector{route.OutX, route.OutY, 0.0} : Way(route.Joints[index - 1], from);
		const Vector after = leaves ? Way(to, route.Joints[index + 2]) : Vector{route.IntoX, route.IntoY, 0.0};
		const double angle = std::acos(std::clamp(before.X * after.X + before.Y * after.Y, -1.0, 1.0));
		const double pull = angle < 1e-4 ? 2.0 * BendMeters : 4.0 * std::tan(angle / 4.0) * BendMeters / std::tan(angle / 2.0);
		LinkBelt belt{from, to, {before.X * pull, before.Y * pull, along.Z}, {after.X * pull, after.Y * pull, along.Z}, 0.0};
		constexpr int Steps = 64;
		Vector last = from;
		for (int step = 1; step <= Steps; ++step)
		{
			const double t = static_cast<double>(step) / Steps;
			const double leave = t * (1.0 - t) * (1.0 - t);
			const double done = t * t * (3.0 - 2.0 * t);
			const double arrive = t * t * (t - 1.0);
			const Vector at{from.X + along.X * done + belt.Leave.X * leave + belt.Arrive.X * arrive, from.Y + along.Y * done + belt.Leave.Y * leave + belt.Arrive.Y * arrive, from.Z + along.Z * done + (leave + arrive) * along.Z};
			belt.Meters += std::hypot(at.X - last.X, at.Y - last.Y, at.Z - last.Z);
			last = at;
		}
		belts.push_back(belt);
	}
	return belts;
}

std::vector<LinkSpot> SpotsOf(const LinkRoute& route)
{
	std::vector<LinkSpot> spots;
	for (std::size_t belt = 0; belt + 1 < route.Joints.size(); ++belt)
	{
		const Vector& from = route.Joints[belt];
		const Vector& to = route.Joints[belt + 1];
		const int parts = std::max(2, static_cast<int>(std::ceil(Flat(from, to) / SpotSpacing)));
		// 출구와 입구는 움직일 수 없는 자리다.
		const int end = belt + 2 < route.Joints.size() ? parts : parts - 1;
		for (int part = 1; part <= end; ++part)
		{
			const double along = part == parts ? 1.0 : static_cast<double>(part) / parts;
			spots.push_back({belt, along, from.X + (to.X - from.X) * along, from.Y + (to.Y - from.Y) * along});
		}
	}
	return spots;
}

bool RaiseLink(LinkRoute& route, const std::vector<double>& ground)
{
	const Heights rules{route, SpotsOf(route), ground};
	const std::vector<double> highest = rules.Highest();
	if (!rules.IsClear(highest))
	{
		return false;
	}
	// 한꺼번에 낮출 수 있는 데까지 낮춘 뒤 하나씩 더 낮춘다. 하나씩만 낮추면 언덕 한쪽이 높은 채로 남는다.
	double low = std::max(highest.front(), highest.back());
	double high = std::max(low, *std::max_element(highest.begin(), highest.end()));
	if (rules.IsClear(Capped(highest, low)))
	{
		high = low;
	}
	while (high - low > Settled)
	{
		const double middle = (low + high) / 2.0;
		(rules.IsClear(Capped(highest, middle)) ? high : low) = middle;
	}
	std::vector<double> heights = Capped(highest, high);
	for (bool moved = true; moved;)
	{
		moved = false;
		for (std::size_t joint = 1; joint + 1 < heights.size(); ++joint)
		{
			const double least = rules.Lowest(joint, heights);
			const bool lower = least < heights[joint] - Settled;
			moved = moved || lower;
			const double height = lower ? least : heights[joint];
			heights[joint] = height;
			if (route.IsBend(joint))
			{
				heights[++joint] = height;
			}
		}
	}
	for (std::size_t joint = 1; joint + 1 < heights.size(); ++joint)
	{
		route.Joints[joint].Z = heights[joint];
	}
	return true;
}

bool RaiseOver(LinkRoute& route, const LandAt& ground, const std::vector<Vector>& hurdles)
{
	// 넘은 자리에서 더 높은 벨트를 만나면 그것까지 넘는다.
	constexpr int MostPasses = 8;
	std::vector<Vector> crossed;
	for (int pass = 0; pass < MostPasses; ++pass)
	{
		LinkRoute raised = WithRamps(route, crossed);
		std::vector<double> heights;
		for (const LinkSpot& spot : SpotsOf(raised))
		{
			const std::optional<double> land = ground(spot);
			if (!land)
			{
				return false;
			}
			heights.push_back(std::max(*land, FloorOver(spot, crossed)));
		}
		if (!RaiseLink(raised, heights))
		{
			return false;
		}
		const std::vector<Vector> hit = HitBy(raised, hurdles);
		if (hit.empty())
		{
			route = raised;
			return true;
		}
		crossed.insert(crossed.end(), hit.begin(), hit.end());
	}
	return false;
}

std::vector<ItemAmount> BeltCost(const LinkRoute& route, std::size_t grade, std::int32_t poles, const Catalog& catalog)
{
	std::int32_t units = 0;
	for (const LinkBelt& belt : BeltsOf(route))
	{
		units += RoundedUnits(belt.Meters, catalog.BeltMetersPerCost);
	}
	std::vector<ItemAmount> total;
	AddCost(total, grade > 0 ? catalog.FasterBelts[grade - 1].BeltCost : catalog.Cost[SlotOf(0, Part::Belt)], units);
	AddCost(total, catalog.BeltPoleCost, poles);
	return total;
}

std::vector<ItemAmount> LinkCost(const LinkRoute& route, const LinkGrades& grades, std::int32_t poles, const Catalog& catalog)
{
	std::vector<ItemAmount> total;
	AddCost(total, catalog.Miners[grades.Miner].Cost, 1);
	AddCost(total, BeltCost(route, grades.Belt, poles, catalog), 1);
	return total;
}
}
