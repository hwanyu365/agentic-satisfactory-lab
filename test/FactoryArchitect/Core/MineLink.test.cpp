#include "MineLink.h"
#include "PlanChecks.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <optional>
#include <vector>

using namespace FactoryArchitect;
using namespace PlanChecks;

namespace
{
constexpr double Tight = 1e-6;

using Ground = std::function<double(double, double)>;

double Apart(const Vector& a, const Vector& b) { return std::hypot(a.X - b.X, a.Y - b.Y, a.Z - b.Z); }

// 게임의 곡선과 같은 식.
Vector On(const LinkBelt& belt, double t)
{
	const auto mix = [t](double from, double leave, double to, double arrive) {
		const double t2 = t * t;
		const double t3 = t2 * t;
		return (2 * t3 - 3 * t2 + 1) * from + (t3 - 2 * t2 + t) * leave + (3 * t2 - 2 * t3) * to + (t3 - t2) * arrive;
	};
	return {mix(belt.From.X, belt.Leave.X, belt.To.X, belt.Arrive.X), mix(belt.From.Y, belt.Leave.Y, belt.To.Y, belt.Arrive.Y), mix(belt.From.Z, belt.Leave.Z, belt.To.Z, belt.Arrive.Z)};
}

double MetersOf(const LinkBelt& belt)
{
	double sum = 0.0;
	for (int step = 0; step < 2000; ++step)
	{
		sum += Apart(On(belt, step / 2000.0), On(belt, (step + 1) / 2000.0));
	}
	return sum;
}

double TightestBend(const LinkBelt& belt)
{
	double least = 1e9;
	for (int step = 1; step < 200; ++step)
	{
		const Vector a = On(belt, (step - 1) / 200.0);
		const Vector b = On(belt, step / 200.0);
		const Vector c = On(belt, (step + 1) / 200.0);
		const double cross = std::abs((b.X - a.X) * (c.Y - a.Y) - (b.Y - a.Y) * (c.X - a.X));
		const double sides = std::hypot(b.X - a.X, b.Y - a.Y) * std::hypot(c.X - b.X, c.Y - b.Y) * std::hypot(c.X - a.X, c.Y - a.Y);
		least = cross > 1e-12 ? std::min(least, sides / (2.0 * cross)) : least;
	}
	return least;
}

Vector Unit(const Vector& v)
{
	const double size = std::hypot(v.X, v.Y, v.Z);
	return {v.X / size, v.Y / size, v.Z / size};
}

LinkTarget Inlet(double z = 1.0, double yaw = 0.0) { return {{100.0, 50.0, z}, std::cos(yaw), std::sin(yaw)}; }

// 입구에서 앞으로 나와 잰 거리와 각도의 광맥.
Vector NodeAt(const LinkTarget& inlet, double meters, double degrees)
{
	const double turn = std::atan2(-inlet.IntoY, -inlet.IntoX) + degrees * std::numbers::pi / 180.0;
	return {inlet.At.X + meters * std::cos(turn), inlet.At.Y + meters * std::sin(turn), 0.0};
}

std::vector<double> Measured(const LinkRoute& route, const Ground& ground)
{
	std::vector<double> heights;
	for (const LinkSpot& spot : SpotsOf(route))
	{
		heights.push_back(ground(spot.X, spot.Y));
	}
	return heights;
}

double SlopeOf(const Vector& a, const Vector& b) { return std::abs(b.Z - a.Z) / std::hypot(b.X - a.X, b.Y - a.Y); }

bool IsClear(const LinkRoute& route, const Ground& ground)
{
	for (std::size_t belt = 0; belt + 1 < route.Joints.size(); ++belt)
	{
		const Vector& a = route.Joints[belt];
		const Vector& b = route.Joints[belt + 1];
		if (SlopeOf(a, b) > MaxBeltSlope + Tight || (belt == route.Bend && std::abs(a.Z - b.Z) > Tight))
		{
			return false;
		}
	}
	const std::vector<LinkSpot> spots = SpotsOf(route);
	return std::all_of(spots.begin(), spots.end(), [&](const LinkSpot& spot) {
		const double z = route.Joints[spot.Belt].Z * (1.0 - spot.Along) + route.Joints[spot.Belt + 1].Z * spot.Along;
		return z >= ground(spot.X, spot.Y) + BeltClearance - Tight;
	});
}

TEST_CASE("TC#287 the belts run unbroken from the miner to the inlet")
{
	for (const double yaw : {0.0, 0.7, 2.5, -1.9})
	{
		const LinkTarget inlet = Inlet(1.0, yaw);
		for (const double meters : {25.0, 60.0, 143.0, 400.0})
		{
			for (const double degrees : {-70.0, -45.0, -10.0, 0.0, 3.0, 30.0, 70.0})
			{
				const Vector node = NodeAt(inlet, meters, degrees);
				const auto routed = RouteLink(node, inlet);
				CHECK(std::holds_alternative<LinkRoute>(routed));
				if (!std::holds_alternative<LinkRoute>(routed))
				{
					continue;
				}
				const LinkRoute& route = std::get<LinkRoute>(routed);
				const std::vector<LinkBelt> belts = BeltsOf(route);
				CHECK(belts.size() >= 3 && belts.size() + 1 == route.Joints.size());
				if (belts.empty())
				{
					continue;
				}
				CHECK(Near(std::hypot(route.OutX, route.OutY), 1.0));
				const Vector port{node.X + MinerPortMeters * route.OutX, node.Y + MinerPortMeters * route.OutY, node.Z + MinerPortHeight};
				CHECK(Apart(belts.front().From, port) < Tight);
				CHECK(Apart(belts.back().To, inlet.At) < Tight);
				const Vector out = Unit(belts.front().Leave);
				CHECK(Near(out.X, route.OutX) && Near(out.Y, route.OutY));
				const Vector into = Unit(belts.back().Arrive);
				CHECK(Near(into.X, inlet.IntoX) && Near(into.Y, inlet.IntoY));
				for (std::size_t index = 0; index < belts.size(); ++index)
				{
					CHECK(std::abs(belts[index].Meters - MetersOf(belts[index])) < 0.01);
					CHECK(belts[index].Meters <= MaxBeltMeters && belts[index].Meters >= 1.0);
					CHECK(TightestBend(belts[index]) >= MinBendMeters);
					if (index > 0)
					{
						CHECK(Apart(belts[index - 1].To, belts[index].From) < Tight);
						const Vector before = Unit(belts[index - 1].Arrive);
						const Vector after = Unit(belts[index].Leave);
						CHECK(Near(before.X, after.X) && Near(before.Y, after.Y));
					}
				}
			}
		}
	}
}

TEST_CASE("TC#288 a node that cannot be joined says why")
{
	const LinkTarget inlet = Inlet();
	const auto why = [&](double meters, double degrees) {
		const auto routed = RouteLink(NodeAt(inlet, meters, degrees), inlet);
		const LinkProblem* problem = std::get_if<LinkProblem>(&routed);
		return problem != nullptr ? std::optional<LinkProblem>(*problem) : std::nullopt;
	};
	CHECK(why(80.0, 180.0) == LinkProblem::Behind);
	CHECK(why(80.0, 120.0) == LinkProblem::Behind);
	CHECK(why(80.0, -120.0) == LinkProblem::Behind);
	CHECK(why(10.0, 0.0) == LinkProblem::TooClose);
	// 1 m 보다 짧은 벨트가 남는 거리.
	CHECK(why(18.5, 0.0) == LinkProblem::TooClose);
	CHECK(why(19.5, 0.0) == std::nullopt);
	CHECK(why(0.0, 0.0) == LinkProblem::TooClose);
	CHECK(why(6.0, 0.0) == LinkProblem::TooClose);
	CHECK(why(MaxLinkMeters + 20.0, 0.0) == LinkProblem::TooFar);
	CHECK(why(MaxLinkMeters - 20.0, 0.0) == std::nullopt);
}

TEST_CASE("TC#289 belts stay above the ground and no higher than they must")
{
	const Ground flat = [](double, double) { return 0.0; };
	const Ground hill = [](double x, double) { return 12.0 * std::exp(-std::pow((x - 20.0) / 18.0, 2.0)); };
	const Ground valley = [](double x, double) { return -15.0 * std::exp(-std::pow((x - 20.0) / 20.0, 2.0)); };
	const Ground bumps = [](double x, double y) { return 0.7 * std::sin(x / 3.0) * std::sin(y / 4.0) - 0.7; };
	for (const Ground& ground : {flat, hill, valley, bumps})
	{
		for (const double z : {1.0, 6.0, -1.0})
		{
			const LinkTarget inlet = Inlet(z);
			// 입구 둘레의 땅은 입구보다 낮다.
			const Ground land = [&](double x, double y) { return std::min(ground(x, y), x > 75.0 ? z - 1.0 : 1e9); };
			Vector node = NodeAt(inlet, 150.0, 20.0);
			node.Z = land(node.X, node.Y);
			LinkRoute route = std::get<LinkRoute>(RouteLink(node, inlet));
			CHECK(route.Joints.size() > 5);
			if (route.Joints.size() < 6)
			{
				continue;
			}
			const Vector first = route.Joints.front();
			CHECK(RaiseLink(route, Measured(route, land)));
			CHECK(IsClear(route, land));
			CHECK(Apart(route.Joints.front(), first) < Tight && Apart(route.Joints.back(), inlet.At) < Tight);
			double highest = -1e9;
			for (const LinkSpot& spot : SpotsOf(route))
			{
				highest = std::max(highest, land(spot.X, spot.Y));
			}
			for (std::size_t joint = 1; joint + 1 < route.Joints.size(); ++joint)
			{
				CHECK(route.Joints[joint].Z <= std::max({highest + 3.0, first.Z, z}) + Tight);
				// 굽이는 평평해 양 끝이 함께 움직인다.
				if (joint == route.Bend + 1)
				{
					continue;
				}
				LinkRoute lower = route;
				lower.Joints[joint].Z -= 0.01;
				if (joint == route.Bend)
				{
					lower.Joints[joint + 1].Z -= 0.01;
				}
				const bool low = lower.Joints[joint].Z < land(lower.Joints[joint].X, lower.Joints[joint].Y) + MinerPortHeight - Tight
					|| (joint == route.Bend && lower.Joints[joint + 1].Z < land(lower.Joints[joint + 1].X, lower.Joints[joint + 1].Y) + MinerPortHeight - Tight);
				CHECK(low || !IsClear(lower, land));
			}
		}
	}
}

TEST_CASE("TC#290 ground that the slope cannot clear has no heights")
{
	const LinkTarget inlet = Inlet();
	const Vector node = NodeAt(inlet, 60.0, 0.0);
	const auto raised = [&](const LinkTarget& target, const Vector& from, const Ground& ground) {
		LinkRoute route = std::get<LinkRoute>(RouteLink(from, target));
		const std::vector<Vector> before = route.Joints;
		const bool done = RaiseLink(route, Measured(route, ground));
		CHECK(done || std::equal(before.begin(), before.end(), route.Joints.begin(), [](const Vector& a, const Vector& b) { return a.Z == b.Z; }));
		return done;
	};
	const double port = node.X + MinerPortMeters;
	CHECK(raised(inlet, node, [](double, double) { return 0.0; }));
	CHECK(!raised(inlet, node, [&](double x, double) { return x > port + 1.0 && x < port + 5.0 ? 6.0 : 0.0; }));
	CHECK(!raised(inlet, node, [&](double x, double) { return x > 95.0 && x < 99.0 ? 6.0 : 0.0; }));
	CHECK(raised(inlet, node, [&](double x, double) { return x > 65.0 && x < 69.0 ? 6.0 : 0.0; }));
	CHECK(!raised(Inlet(60.0), node, [](double, double) { return 0.0; }));
	CHECK(!raised(Inlet(-60.0), node, [](double, double) { return -100.0; }));
}

Catalog Mines(std::size_t miners, std::size_t belts)
{
	Catalog catalog = FullCatalog();
	catalog.BeltPerMinute = 60.0;
	catalog.FasterBelts = {{belts > 1, 120.0, {{Plate, 2}}, {}}, {belts > 2, 270.0, {{Rod, 5}}, {}}};
	catalog.Miners = {{miners > 0, 60.0, {{Plate, 10}, {Cement, 10}}}, {miners > 1, 120.0, {{Rod, 7}}}, {miners > 2, 240.0, {{WireItem, 9}}}};
	catalog.Cost[SlotOf(0, Part::Belt)] = {{Plate, 1}};
	catalog.BeltPoleCost = {{Rod, 1}, {Cement, 1}};
	return catalog;
}

TEST_CASE("TC#291 grades follow what the inlet needs")
{
	const auto expect = [](const std::optional<LinkGrades>& grades, std::size_t miner, std::size_t belt, double perMinute, double missing) {
		CHECK(grades.has_value());
		if (grades)
		{
			CHECK(grades->Miner == miner && grades->Belt == belt);
			CHECK(Near(grades->PerMinute, perMinute) && Near(grades->Missing, missing));
		}
	};
	expect(GradesFor(45.0, 1.0, Mines(3, 3)), 0, 0, 60.0, 0.0);
	expect(GradesFor(45.0, 0.5, Mines(3, 3)), 1, 0, 60.0, 0.0);
	expect(GradesFor(90.0, 1.0, Mines(3, 3)), 1, 1, 120.0, 0.0);
	expect(GradesFor(60.0, 1.0, Mines(1, 1)), 0, 0, 60.0, 0.0);
	expect(GradesFor(60.0, 0.5, Mines(1, 1)), 0, 0, 30.0, 30.0);
	expect(GradesFor(400.0, 2.0, Mines(3, 3)), 2, 2, 270.0, 130.0);
	// 벨트가 60 까지만 나르면 더 빠른 채굴기는 쓸모가 없다.
	expect(GradesFor(200.0, 1.0, Mines(3, 1)), 0, 0, 60.0, 140.0);
	expect(GradesFor(std::nullopt, 1.0, Mines(2, 3)), 1, 1, 120.0, 0.0);
	expect(GradesFor(std::nullopt, 2.0, Mines(3, 3)), 2, 2, 270.0, 0.0);
	CHECK(!GradesFor(45.0, 1.0, Mines(0, 3)));
	CHECK(!GradesFor(std::nullopt, 1.0, Mines(0, 3)));
}

TEST_CASE("TC#292 the cost counts the miner, every belt and every pole")
{
	const LinkTarget inlet = Inlet();
	const Catalog catalog = Mines(3, 3);
	for (const double meters : {25.0, 60.0, 143.0})
	{
		const LinkRoute route = std::get<LinkRoute>(RouteLink(NodeAt(inlet, meters, 30.0), inlet));
		std::int32_t units = 0;
		for (const LinkBelt& belt : BeltsOf(route))
		{
			units += RoundedUnits(MetersOf(belt), catalog.BeltMetersPerCost);
		}
		CHECK(units > 0);
		const std::vector<ItemAmount> basic = LinkCost(route, {0, 0, 60.0, 0.0}, 4, catalog);
		std::int32_t perBelt = 0;
		for (const ItemAmount& item : catalog.Cost[SlotOf(0, Part::Belt)])
		{
			perBelt += item.Amount;
		}
		CHECK(perBelt > 0);
		std::int32_t all = 0;
		for (const ItemAmount& item : basic)
		{
			all += item.Amount;
		}
		CHECK(all == 20 + 4 * 2 + units * perBelt);
		const std::vector<ItemAmount> fast = LinkCost(route, {1, 2, 120.0, 0.0}, 0, catalog);
		CHECK(fast.size() == 1 && fast.front().Item == Rod && fast.front().Amount == 7 + 5 * units);
	}
}
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }
