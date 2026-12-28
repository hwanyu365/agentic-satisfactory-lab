#include "WireLink.h"
#include "PlanChecks.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>

using namespace FactoryArchitect;
using namespace PlanChecks;

namespace
{
constexpr double Longest = 100.0;

double Between(const Vector& a, const Vector& b) { return std::hypot(a.X - b.X, a.Y - b.Y, a.Z - b.Z); }

std::vector<Vector> TopsOf(const Vector& from, const Vector& to, const std::vector<Vector>& feet)
{
	std::vector<Vector> tops{from};
	for (const Vector& foot : feet)
	{
		tops.push_back({foot.X, foot.Y, foot.Z + PoleTop});
	}
	tops.push_back(to);
	return tops;
}

struct Land
{
	std::function<double(double, double)> Height = [](double, double) { return 0.0; };
	std::function<bool(double, double)> IsOpen = [](double, double) { return true; };

	bool Clears(const Vector& from, const Vector& to) const
	{
		for (int part = 0; part <= 200; ++part)
		{
			const double share = part / 200.0;
			if (from.Z + (to.Z - from.Z) * share < Height(from.X + (to.X - from.X) * share, from.Y + (to.Y - from.Y) * share))
			{
				return false;
			}
		}
		return true;
	}

	WireGround Look() const
	{
		return {[this](double x, double y, double) { return IsOpen(x, y) ? std::optional<double>(Height(x, y)) : std::nullopt; }, [this](const Vector& from, const Vector& to) { return Clears(from, to); }};
	}
};

std::optional<std::vector<Vector>> Checked(const Land& land, const Vector& from, const Vector& to)
{
	const auto feet = PolesBetween(from, to, Longest, land.Look());
	if (!feet)
	{
		return feet;
	}
	const std::vector<Vector> tops = TopsOf(from, to, *feet);
	for (std::size_t index = 1; index < tops.size(); ++index)
	{
		CHECK(Between(tops[index - 1], tops[index]) <= Longest + 1e-6);
		CHECK(land.Clears(tops[index - 1], tops[index]));
	}
	for (const Vector& foot : *feet)
	{
		CHECK(land.IsOpen(foot.X, foot.Y));
		CHECK(Near(foot.Z, land.Height(foot.X, foot.Y)));
	}
	return feet;
}

TEST_CASE("TC#393 poles stand within reach of each other and around what is in the way")
{
	const Land flat;
	const auto direct = Checked(flat, {0.0, 0.0, 7.0}, {60.0, 79.0, 7.0});
	CHECK(direct && direct->empty());

	for (const double far : {101.0, 199.0, 250.0, 300.0, 999.0})
	{
		const auto feet = Checked(flat, {0.0, 0.0, 7.0}, {far * 0.6, far * 0.8, 7.0});
		CHECK(feet && feet->size() + 1 == static_cast<std::size_t>(std::ceil(far / Longest)));
		if (feet)
		{
			const std::vector<Vector> tops = TopsOf({0.0, 0.0, 7.0}, {far * 0.6, far * 0.8, 7.0}, *feet);
			double least = Longest;
			double most = 0.0;
			for (std::size_t index = 1; index < tops.size(); ++index)
			{
				least = std::min(least, Between(tops[index - 1], tops[index]));
				most = std::max(most, Between(tops[index - 1], tops[index]));
			}
			CHECK(most - least < 6.0);
		}
	}

	Land slope;
	slope.Height = [](double x, double) { return x * 0.8; };
	CHECK(Checked(slope, {0.0, 0.0, 7.0}, {240.0, 0.0, 199.0}).has_value());

	Land yard;
	yard.IsOpen = [](double x, double y) { return x < 60.0 || x > 140.0 || y > 5.0; };
	const auto aside = Checked(yard, {0.0, 0.0, 7.0}, {200.0, 0.0, 7.0});
	CHECK(aside && !aside->empty());

	Land ridge;
	ridge.Height = [](double x, double) { return std::max(0.0, 30.0 - std::abs(x - 120.0)); };
	CHECK(Checked(ridge, {0.0, 0.0, 7.0}, {240.0, 0.0, 7.0}).has_value());

	// 앞에서 가장 멀리 간 자리에서는 더 갈 수 없다.
	Land trap;
	trap.IsOpen = [](double x, double) { return x < 45.0 || (x > 95.0 && x < 101.0) || (x > 130.0 && x < 142.0); };
	trap.Height = [](double x, double y) { return x > 110.0 && x < 112.0 && std::abs(y) < 5.0 ? 9.0 : 0.0; };
	CHECK(Checked(trap, {0.0, 0.0, 7.0}, {230.0, 0.0, 7.0}).has_value());

	Land wall;
	wall.Height = [](double x, double) { return x > 90.0 && x < 110.0 ? 400.0 : 0.0; };
	CHECK(!Checked(wall, {0.0, 0.0, 7.0}, {200.0, 0.0, 7.0}));
	Land lake;
	lake.IsOpen = [](double x, double) { return x < 40.0 || x > 160.0; };
	CHECK(!Checked(lake, {0.0, 0.0, 7.0}, {200.0, 0.0, 7.0}));
	CHECK(!Checked(flat, {0.0, 0.0, 7.0}, {0.0, 0.0, 150.0}));
}

TEST_CASE("TC#394 a power link costs what the game counts and tells how much power is missing")
{
	Catalog catalog = FullCatalog();
	catalog.PowerLineMetersPerCost = 25.0;
	catalog.Cost[SlotOf(0, Part::PowerLine)] = {{Cement, 1}};
	catalog.Cost[SlotOf(0, Part::PowerPole)] = {{Rod, 3}, {Plate, 1}};
	const auto amount = [](const std::vector<ItemAmount>& cost, ItemId item) {
		const auto found = std::find_if(cost.begin(), cost.end(), [&](const ItemAmount& one) { return one.Item == item; });
		return found == cost.end() ? 0 : found->Amount;
	};
	const Vector from{0.0, 0.0, 7.0};
	const std::vector<ItemAmount> direct = WireCost(from, {60.0, 0.0, 7.0}, {}, catalog);
	CHECK(amount(direct, Cement) == RoundedUnits(60.0, 25.0) && amount(direct, Rod) == 0 && amount(direct, Plate) == 0);
	const std::vector<ItemAmount> far = WireCost(from, {240.0, 0.0, 37.0}, {{80.0, 0.0, 0.0}, {160.0, 0.0, 30.0}}, catalog);
	CHECK(amount(far, Cement) == RoundedUnits(80.0, 25.0) * 2 + RoundedUnits(std::hypot(80.0, 30.0), 25.0));
	CHECK(amount(far, Rod) == 6 && amount(far, Plate) == 2);

	CHECK(Near(PowerShort({300.0, 100.0}, {0.0, 120.0}), 0.0));
	CHECK(Near(PowerShort({300.0, 100.0}, {0.0, 200.0}), 0.0));
	CHECK(Near(PowerShort({0.0, 45.5}, {30.0, 0.0}), 15.5));
	CHECK(Near(PowerShort({0.0, 0.0}, {0.0, 12.0}), 12.0));
	CHECK(Near(PowerShort({50.0, 80.0}, {50.0, 40.0}), 20.0));
}
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }
