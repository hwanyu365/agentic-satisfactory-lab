#include "WireLink.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>

namespace FactoryArchitect
{
namespace
{
constexpr double BackMeters = 4.0;
constexpr double LeastHop = 4.0;
constexpr std::array<double, 5> Asides{0.0, 6.0, -6.0, 12.0, -12.0};
constexpr int MostSpots = 300;
constexpr double Slip = 1e-6;

double Between(const Vector& a, const Vector& b) { return std::hypot(a.X - b.X, a.Y - b.Y, a.Z - b.Z); }

Vector TopOf(const Vector& foot) { return {foot.X, foot.Y, foot.Z + PoleTop}; }

class Walk
{
public:
	Walk(const Vector& from, const Vector& to, double longest, const WireGround& ground)
		: mFrom(from), mTo(to), mLongest(longest), mGround(ground), mLength(std::hypot(to.X - from.X, to.Y - from.Y))
	{
	}

	// along 은 from 에서 to 쪽으로 나아간 거리다.
	bool Reach(const Vector& top, double along, double near)
	{
		if (Between(top, mTo) <= mLongest + Slip && mGround.IsClear(top, mTo))
		{
			return true;
		}
		const double left = mLength - along;
		const double even = left / std::ceil(Between(top, mTo) / mLongest - Slip);
		if (TryAt(top, along, even, near))
		{
			return true;
		}
		for (double hop = std::floor(std::min(mLongest, left - 1.0)); hop >= LeastHop; hop -= BackMeters)
		{
			if (TryAt(top, along, hop, near))
			{
				return true;
			}
		}
		return false;
	}

	std::vector<Vector> Feet;

private:
	bool TryAt(const Vector& top, double along, double hop, double near)
	{
		const double next = along + hop;
		if (hop < LeastHop || next >= mLength)
		{
			return false;
		}
		const double wayX = (mTo.X - mFrom.X) / mLength;
		const double wayY = (mTo.Y - mFrom.Y) / mLength;
		for (const double aside : Asides)
		{
			const std::pair spot{std::lround(next), std::lround(aside)};
			if (mDead.contains(spot))
			{
				continue;
			}
			if (mSpots >= MostSpots)
			{
				return false;
			}
			++mSpots;
			const double x = mFrom.X + wayX * next - wayY * aside;
			const double y = mFrom.Y + wayY * next + wayX * aside;
			const std::optional<double> ground = mGround.FootAt(x, y, near);
			if (!ground)
			{
				mDead.insert(spot);
				continue;
			}
			const Vector foot{x, y, *ground};
			if (Between(top, TopOf(foot)) > mLongest + Slip || !mGround.IsClear(top, TopOf(foot)))
			{
				continue;
			}
			Feet.push_back(foot);
			if (Reach(TopOf(foot), next, *ground))
			{
				return true;
			}
			Feet.pop_back();
			mDead.insert(spot);
		}
		return false;
	}

	Vector mFrom;
	Vector mTo;
	double mLongest;
	const WireGround& mGround;
	double mLength;
	// 세울 수 없거나, 세워도 끝까지 닿지 않는 자리.
	std::set<std::pair<long, long>> mDead;
	int mSpots = 0;
};
}

std::optional<std::vector<Vector>> PolesBetween(const Vector& from, const Vector& to, double longest, const WireGround& ground)
{
	Walk walk(from, to, longest, ground);
	return walk.Reach(from, 0.0, from.Z - PoleTop) ? std::optional(walk.Feet) : std::nullopt;
}

std::vector<ItemAmount> WireCost(const Vector& from, const Vector& to, const std::vector<Vector>& feet, const Catalog& catalog)
{
	std::int32_t units = 0;
	Vector last = from;
	for (const Vector& foot : feet)
	{
		units += RoundedUnits(Between(last, TopOf(foot)), catalog.PowerLineMetersPerCost);
		last = TopOf(foot);
	}
	units += RoundedUnits(Between(last, to), catalog.PowerLineMetersPerCost);
	std::vector<ItemAmount> total;
	AddCost(total, catalog.Cost[SlotOf(0, Part::PowerPole)], static_cast<std::int32_t>(feet.size()));
	AddCost(total, catalog.Cost[SlotOf(0, Part::PowerLine)], units);
	return total;
}

double PowerShort(const PowerLoad& one, const PowerLoad& other) { return std::max(0.0, one.Uses + other.Uses - one.Makes - other.Makes); }
}
