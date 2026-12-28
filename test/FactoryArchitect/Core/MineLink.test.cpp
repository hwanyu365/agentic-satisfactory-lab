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

bool IsBend(const LinkRoute& route, std::size_t belt) { return belt == route.Bend || belt == route.FirstBend; }

bool IsClear(const LinkRoute& route, const Ground& ground)
{
	for (std::size_t belt = 0; belt + 1 < route.Joints.size(); ++belt)
	{
		const Vector& a = route.Joints[belt];
		const Vector& b = route.Joints[belt + 1];
		if (SlopeOf(a, b) > MaxBeltSlope + Tight || (IsBend(route, belt) && std::abs(a.Z - b.Z) > Tight))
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

// 양 끝을 빼고 이음매 하나만 낮춰도 조건이 깨지는지. 굽이는 평평해 양 끝이 함께 움직인다.
void CheckLowest(const LinkRoute& route, const Ground& land)
{
	for (std::size_t joint = 1; joint + 1 < route.Joints.size(); ++joint)
	{
		if (IsBend(route, joint - 1))
		{
			continue;
		}
		LinkRoute lower = route;
		const std::size_t last = IsBend(route, joint) ? joint + 1 : joint;
		bool low = false;
		for (std::size_t each = joint; each <= last; ++each)
		{
			Vector& at = lower.Joints[each];
			at.Z -= 0.01;
			low = low || at.Z < land(at.X, at.Y) + MinerPortHeight - Tight;
		}
		CHECK(low || !IsClear(lower, land));
	}
}

void CheckUnbroken(const LinkRoute& route, const Vector& start, const LinkTarget& inlet)
{
	const std::vector<LinkBelt> belts = BeltsOf(route);
	CHECK(belts.size() >= 3 && belts.size() + 1 == route.Joints.size());
	if (belts.empty())
	{
		return;
	}
	CHECK(Near(std::hypot(route.OutX, route.OutY), 1.0));
	CHECK(Apart(belts.front().From, start) < Tight);
	CHECK(Apart(belts.back().To, inlet.At) < Tight);
	const Vector out = Unit(belts.front().Leave);
	CHECK(Near(out.X, route.OutX) && Near(out.Y, route.OutY));
	const Vector into = Unit(belts.back().Arrive);
	CHECK(Near(into.X, inlet.IntoX) && Near(into.Y, inlet.IntoY));
	for (std::size_t index = 0; index < belts.size(); ++index)
	{
		CHECK(std::abs(belts[index].Meters - MetersOf(belts[index])) < 0.01);
		CHECK(belts[index].Meters <= MaxBeltMeters && belts[index].Meters >= (route.FirstBend ? 1.0 - Tight : 1.0));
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
				CHECK(!route.FirstBend);
				CheckUnbroken(route, {node.X + MinerPortMeters * route.OutX, node.Y + MinerPortMeters * route.OutY, node.Z + MinerPortHeight}, inlet);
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
			}
			CheckLowest(route, land);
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

// x 를 따라가는 길을 가로지르는 벨트.
std::vector<Vector> BeltAcross(double x, double z, double lean = 0.0)
{
	std::vector<Vector> points;
	for (double y = 0.0; y <= 100.0; y += 0.5)
	{
		points.push_back({x + (y - 50.0) * lean, y, z});
	}
	return points;
}

// 오르내림을 빼고 위에서 본 길.
LinkRoute Level(LinkRoute route)
{
	for (Vector& joint : route.Joints)
	{
		joint.Z = route.Joints.front().Z;
	}
	return route;
}

double NearestOver(const LinkRoute& route, const std::vector<Vector>& hurdles)
{
	double least = 1e9;
	for (std::size_t belt = 0; belt + 1 < route.Joints.size(); ++belt)
	{
		const Vector& a = route.Joints[belt];
		const Vector& b = route.Joints[belt + 1];
		for (int step = 0; step <= 200; ++step)
		{
			const double t = step / 200.0;
			for (const Vector& one : hurdles)
			{
				const double beside = std::hypot(a.X + (b.X - a.X) * t - one.X, a.Y + (b.Y - a.Y) * t - one.Y);
				least = beside < 1.5 ? std::min(least, std::abs(a.Z + (b.Z - a.Z) * t - one.Z)) : least;
			}
		}
	}
	return least;
}

TEST_CASE("TC#422 a link rises over the belts it would run into")
{
	const auto floor = [](const LinkSpot&) { return std::optional<double>(0.0); };
	const auto flat = [](double, double) { return 0.0; };
	const LinkTarget inlet = Inlet();
	const LinkOutlet ahead{{40.0, 50.0, 1.0}, 1.0, 0.0};
	const LinkOutlet aside{{60.0, 20.0, 1.0}, 1.0, 0.0};
	const auto join = [](std::vector<Vector> a, const std::vector<Vector>& b) {
		a.insert(a.end(), b.begin(), b.end());
		return a;
	};
	const std::vector<std::vector<Vector>> crossings{BeltAcross(70.0, 1.0), BeltAcross(70.0, 1.0, 0.6), join(BeltAcross(66.0, 1.0), BeltAcross(74.0, 1.0)), join(BeltAcross(70.0, 1.0), BeltAcross(70.0, 3.0)), BeltAcross(72.0, 0.2)};
	for (const std::vector<Vector>& hurdles : crossings)
	{
		LinkRoute route = std::get<LinkRoute>(RouteLink(ahead, inlet));
		CHECK(NearestOver(route, hurdles) < CrossingRise - 0.01);
		CHECK(RaiseOver(route, floor, hurdles));
		CHECK(NearestOver(route, hurdles) >= CrossingRise - 0.01);
		CHECK(IsClear(route, flat));
		CheckUnbroken(Level(route), ahead.At, inlet);
	}

	// 두 굽이 사이에서 옆으로 건너가는 길.
	std::vector<Vector> along;
	for (double x = 0.0; x <= 200.0; x += 0.5)
	{
		along.push_back({x, 35.0, 1.0});
	}
	LinkRoute bent = std::get<LinkRoute>(RouteLink(aside, inlet));
	CHECK(RaiseOver(bent, floor, along));
	CHECK(NearestOver(bent, along) >= CrossingRise - 0.01);
	CHECK(IsClear(bent, flat));
	CheckUnbroken(Level(bent), aside.At, inlet);

	// 부딪히지 않는 벨트는 길을 바꾸지 않는다.
	LinkRoute plain = std::get<LinkRoute>(RouteLink(ahead, inlet));
	LinkRoute under = plain;
	CHECK(RaiseLink(plain, Measured(plain, flat)));
	CHECK(RaiseOver(under, floor, join(BeltAcross(70.0, 5.0), BeltAcross(200.0, 1.0))));
	CHECK(under.Joints.size() == plain.Joints.size() && std::equal(under.Joints.begin(), under.Joints.end(), plain.Joints.begin(), [](const Vector& a, const Vector& b) { return Near(a.Z, b.Z); }));
}

TEST_CASE("TC#423 a belt too close to either end cannot be crossed")
{
	const auto floor = [](const LinkSpot&) { return std::optional<double>(0.0); };
	const LinkTarget inlet = Inlet();
	const LinkOutlet outlet{{40.0, 50.0, 1.0}, 1.0, 0.0};
	const LinkRoute before = std::get<LinkRoute>(RouteLink(outlet, inlet));
	for (const double x : {41.5, 98.5})
	{
		LinkRoute route = before;
		CHECK(!RaiseOver(route, floor, BeltAcross(x, 1.0)));
		CHECK(route.Joints.size() == before.Joints.size() && Near(route.Joints[2].Z, before.Joints[2].Z));
	}
	LinkRoute lost = before;
	CHECK(!RaiseOver(lost, [](const LinkSpot&) { return std::optional<double>(); }, BeltAcross(70.0, 1.0)));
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

LinkOutlet Outlet(double x, double y, double yaw, double z = 1.0) { return {{x, y, z}, std::cos(yaw), std::sin(yaw)}; }

// 출구에서 본 자리와 방향의 입구.
LinkTarget Seen(const LinkOutlet& from, double ahead, double left, double turn, double z = 1.0)
{
	const double yaw = std::atan2(from.OutY, from.OutX) + turn;
	return {{from.At.X + ahead * from.OutX - left * from.OutY, from.At.Y + ahead * from.OutY + left * from.OutX, z}, std::cos(yaw), std::sin(yaw)};
}

double MetersOf(const LinkRoute& route)
{
	double sum = 0.0;
	for (const LinkBelt& belt : BeltsOf(route))
	{
		sum += belt.Meters;
	}
	return sum;
}

TEST_CASE("TC#369 the belts run unbroken from an outlet to an inlet")
{
	constexpr double Half = std::numbers::pi;
	const auto joins = [](const LinkOutlet& from, const LinkTarget& to) {
		const auto routed = RouteLink(from, to);
		const LinkRoute* route = std::get_if<LinkRoute>(&routed);
		CHECK(route != nullptr);
		if (route == nullptr)
		{
			return 0.0;
		}
		CHECK(route->FirstBend.has_value());
		CHECK(Near(route->OutX, from.OutX) && Near(route->OutY, from.OutY));
		CheckUnbroken(*route, from.At, to);
		return MetersOf(*route);
	};
	for (const double yaw : {0.0, 0.7, 2.5, -1.9})
	{
		const LinkOutlet from = Outlet(30.0, -20.0, yaw);
		for (const double ahead : {25.0, 60.0, 200.0})
		{
			for (const double left : {-40.0, -7.0, 0.0, 0.3, 15.0, 60.0})
			{
				joins(from, Seen(from, ahead, left, 0.0));
			}
		}
		for (const double side : {1.0, -1.0})
		{
			// 옆으로 돌아 들어가는 입구.
			joins(from, Seen(from, 40.0, side * 40.0, side * Half / 2.0));
			// 같은 쪽을 보고 나란한 두 건물. 어느 쪽이 더 나와 있어도 옆으로만 건너간다.
			for (const double ahead : {-30.0, -3.0, 0.0, 3.0, 30.0})
			{
				const double meters = joins(from, Seen(from, ahead, side * 40.0, Half));
				CHECK(meters < 40.0 + std::abs(ahead) + 2.0 * (RunInMeters + BendMeters) + 1.0);
			}
		}
		const auto why = [&](const LinkTarget& to) {
			const auto routed = RouteLink(from, to);
			const LinkProblem* problem = std::get_if<LinkProblem>(&routed);
			return problem != nullptr ? std::optional<LinkProblem>(*problem) : std::nullopt;
		};
		CHECK(why(Seen(from, -60.0, 0.0, 0.0)) == LinkProblem::Behind);
		CHECK(why(Seen(from, -60.0, 10.0, 0.0)) == LinkProblem::Behind);
		CHECK(why(Seen(from, 60.0, 0.0, Half)) == LinkProblem::Behind);
		CHECK(why(Seen(from, 10.0, 0.0, 0.0)) == LinkProblem::TooClose);
		CHECK(why(Seen(from, 0.0, 8.0, Half)) == LinkProblem::TooClose);
		CHECK(why(Seen(from, MaxLinkMeters + 1.0, 0.0, 0.0)) == LinkProblem::TooFar);
		CHECK(why(Seen(from, MaxLinkMeters - 1.0, 0.0, 0.0)) == std::nullopt);
	}
}

TEST_CASE("TC#370 belts with two bends stay above the ground and no higher than they must")
{
	const Ground flat = [](double, double) { return 0.0; };
	const Ground hill = [](double x, double) { return 9.0 * std::exp(-std::pow((x - 75.0) / 18.0, 2.0)); };
	const Ground valley = [](double x, double) { return -15.0 * std::exp(-std::pow((x - 75.0) / 20.0, 2.0)); };
	const Ground bumps = [](double x, double y) { return 0.7 * std::sin(x / 3.0) * std::sin(y / 4.0) - 0.7; };
	for (const Ground& ground : {flat, hill, valley, bumps})
	{
		for (const double end : {1.0, 6.0, -1.0})
		{
			for (const double begin : {1.0, 4.0})
			{
				const LinkOutlet from = Outlet(0.0, 0.0, 0.0, begin);
				const LinkTarget to = Seen(from, 150.0, 40.0, 0.0, end);
				const Ground land = [&](double x, double y) { return std::min(ground(x, y), x < 25.0 ? begin - 1.0 : x > 125.0 ? end - 1.0 : 1e9); };
				LinkRoute route = std::get<LinkRoute>(RouteLink(from, to));
				CHECK(RaiseLink(route, Measured(route, land)));
				CHECK(IsClear(route, land));
				CHECK(Apart(route.Joints.front(), from.At) < Tight && Apart(route.Joints.back(), to.At) < Tight);
				CheckLowest(route, land);
			}
		}
	}
	const LinkOutlet from = Outlet(0.0, 0.0, 0.0);
	const auto raised = [&](const LinkTarget& to, const Ground& ground) {
		LinkRoute route = std::get<LinkRoute>(RouteLink(from, to));
		return RaiseLink(route, Measured(route, ground));
	};
	CHECK(raised(Seen(from, 60.0, 0.0, 0.0), flat));
	CHECK(!raised(Seen(from, 60.0, 0.0, 0.0), [](double x, double) { return x > 1.0 && x < 6.0 ? 6.0 : 0.0; }));
	CHECK(!raised(Seen(from, 60.0, 0.0, 0.0), [](double x, double) { return x > 55.0 && x < 59.0 ? 6.0 : 0.0; }));
	CHECK(!raised(Seen(from, 60.0, 0.0, 0.0, 60.0), flat));
}

TEST_CASE("TC#371 the belt carries what the outlet gives and costs no miner")
{
	const auto expect = [](const LinkGrades& grades, std::size_t belt, double perMinute, double missing) {
		CHECK(grades.Belt == belt);
		CHECK(Near(grades.PerMinute, perMinute) && Near(grades.Missing, missing));
	};
	expect(GradesFrom(40.0, 30.0, Mines(3, 3)), 0, 40.0, 0.0);
	expect(GradesFrom(60.0, 90.0, Mines(3, 3)), 0, 60.0, 30.0);
	expect(GradesFrom(100.0, 30.0, Mines(3, 3)), 1, 100.0, 0.0);
	expect(GradesFrom(100.0, 90.0, Mines(3, 1)), 0, 60.0, 30.0);
	expect(GradesFrom(400.0, std::nullopt, Mines(0, 3)), 2, 270.0, 0.0);

	const Catalog catalog = Mines(3, 3);
	const LinkOutlet from = Outlet(0.0, 0.0, 0.3);
	const LinkRoute route = std::get<LinkRoute>(RouteLink(from, Seen(from, 70.0, 25.0, 0.0)));
	std::int32_t units = 0;
	for (const LinkBelt& belt : BeltsOf(route))
	{
		units += RoundedUnits(MetersOf(belt), catalog.BeltMetersPerCost);
	}
	const std::vector<ItemAmount> cost = BeltCost(route, 2, 3, catalog);
	const auto amount = [&](ItemId item) {
		const auto found = std::find_if(cost.begin(), cost.end(), [&](const ItemAmount& one) { return one.Item == item; });
		return found != cost.end() ? found->Amount : 0;
	};
	CHECK(cost.size() == 2);
	CHECK(amount(Rod) == 5 * units + 3 && amount(Cement) == 3);
}
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }
