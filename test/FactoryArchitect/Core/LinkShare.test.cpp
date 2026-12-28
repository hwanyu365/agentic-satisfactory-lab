#include "LinkShare.h"
#include "PlanChecks.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

using namespace FactoryArchitect;
using namespace PlanChecks;

namespace
{
constexpr double Tight = 1e-6;

double Flat(const Vector& a, const Vector& b) { return std::hypot(a.X - b.X, a.Y - b.Y); }
double Apart(const Vector& a, const Vector& b) { return std::hypot(Flat(a, b), a.Z - b.Z); }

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

std::vector<Vector> Along(const LinkBelt& belt)
{
	const int steps = std::max(4, static_cast<int>(Apart(belt.From, belt.To) * 5.0));
	std::vector<Vector> points;
	for (int step = 0; step <= steps; ++step)
	{
		points.push_back(On(belt, static_cast<double>(step) / steps));
	}
	return points;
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
		least = cross > 1e-12 ? std::min(least, Flat(a, b) * Flat(b, c) * Flat(c, a) / (2.0 * cross)) : least;
	}
	return least;
}

Catalog Mines()
{
	Catalog catalog = FullCatalog();
	catalog.BeltPerMinute = 60.0;
	catalog.FasterBelts = {{true, 120.0, {{Plate, 2}}, {{Plate, 11}}}, {true, 270.0, {{Rod, 5}}, {{Rod, 13}}}};
	catalog.Miners = {{true, 60.0, {{Plate, 10}, {Cement, 10}}}};
	catalog.Cost[SlotOf(0, Part::Belt)] = {{WireItem, 1}};
	catalog.Cost[SlotOf(0, Part::Lift)] = {{WireItem, 100}};
	catalog.Cost[SlotOf(0, Part::Splitter)] = {{Cement, 1000}};
	return catalog;
}

// 벽을 따라 놓인 거리마다 입구 하나.
std::vector<ShareTarget> Wall(const std::vector<double>& lanes, double yaw, double perMinute = 45.0)
{
	std::vector<ShareTarget> targets;
	for (const double lane : lanes)
	{
		targets.push_back({{{30.0 - std::sin(yaw) * lane, -20.0 + std::cos(yaw) * lane, 7.0}, std::cos(yaw), std::sin(yaw)}, perMinute});
	}
	return targets;
}

const std::vector<std::vector<double>> Lanes{{0, 2}, {0, 4, 8}, {0, 2, 4}, {0, 8, 16, 24, 32, 40, 48, 56}, {0, 2, 12, 14, 24}, {14, 0, 2, 12}};

struct Piece
{
	std::size_t Branch;
	std::vector<Vector> Points;
};

std::vector<Piece> PiecesOf(const LinkShare& share)
{
	std::vector<Piece> pieces;
	for (std::size_t index = 0; index < share.Branches.size(); ++index)
	{
		const ShareBranch& branch = share.Branches[index];
		for (const LinkBelt& belt : BeltsOf(branch.Route))
		{
			pieces.push_back({index, Along(belt)});
		}
		if (branch.Lift)
		{
			pieces.push_back({index, Along(StraightBelt({branch.Lift->X, branch.Lift->Y, branch.End.Z}, branch.End))});
		}
	}
	return pieces;
}

// 벨트의 폭은 2 m 이고, 실린 물건까지 3 m 면 위아래로 닿지 않는다.
bool AreClear(const std::vector<Vector>& a, const std::vector<Vector>& b, double wide)
{
	return std::all_of(a.begin(), a.end(), [&](const Vector& one) {
		return std::all_of(b.begin(), b.end(), [&](const Vector& other) { return Flat(one, other) >= wide - 0.01 || std::abs(one.Z - other.Z) >= 3.0; });
	});
}

std::map<ItemId, std::int32_t> Sum(const std::vector<ItemAmount>& items)
{
	std::map<ItemId, std::int32_t> sum;
	for (const ItemAmount& item : items)
	{
		sum[item.Item] += item.Amount;
	}
	return sum;
}

TEST_CASE("TC#295 a node is shared with the nearest inlets it can fill")
{
	int machines[6] = {};
	const auto one = [&](double away, std::optional<double> need, std::vector<int> fed) {
		ShareInlet inlet{away, need, {}};
		for (const int index : fed)
		{
			inlet.Machines.push_back(&machines[index]);
		}
		return inlet;
	};
	using Chosen = std::vector<std::size_t>;
	CHECK(ChooseShared({one(0, 45, {0})}, 120) == (Chosen{0}));
	CHECK(ChooseShared({one(0, 45, {0}), one(16, 45, {1}), one(8, 45, {2})}, 120) == (Chosen{0, 2}));
	CHECK(ChooseShared({one(0, 45, {0}), one(16, 45, {1}), one(8, 45, {2})}, 135) == (Chosen{0, 2, 1}));
	CHECK(ChooseShared({one(0, 45, {0}), one(8, 45, {2})}, 89) == (Chosen{0}));
	CHECK(ChooseShared({one(0, 130, {0}), one(8, 10, {2})}, 120) == (Chosen{0}));
	// 못 채우는 입구를 건너뛰고 더 먼 입구로 가면 배선만 길어진다.
	CHECK(ChooseShared({one(0, 45, {0}), one(8, 90, {1}), one(16, 45, {2})}, 120) == (Chosen{0}));
	CHECK(ChooseShared({one(0, 45, {0, 3}), one(4, 45, {3}), one(8, 45, {1}), one(12, 45, {1, 2})}, 240) == (Chosen{0, 2}));
	CHECK(ChooseShared({one(0, std::nullopt, {}), one(8, 45, {1})}, 240) == (Chosen{0}));
	CHECK(ChooseShared({one(0, 45, {0}), one(4, std::nullopt, {}), one(8, 45, {1})}, 240) == (Chosen{0, 2}));
	std::vector<ShareInlet> many;
	for (int index = 0; index < 12; ++index)
	{
		many.push_back({index * 8.0, 10.0, {}});
	}
	CHECK(ChooseShared(many, 480).size() == MaxShared);
	CHECK(ChooseShared({}, 480).empty());
}

TEST_CASE("TC#296 every inlet gets a branch of its own")
{
	for (const std::vector<double>& lanes : Lanes)
	{
		for (const double yaw : {0.0, 0.7, 1.5707963267948966, 3.1, -2.2})
		{
			for (const double side : {1.0, -1.0})
			{
				for (const double rise : {0.0, ShareRise})
				{
					const std::vector<ShareTarget> targets = Wall(lanes, yaw);
					const LinkShare share = ShareInlets(targets, side, rise, Mines());
					CHECK(share.Branches.size() == targets.size());
					if (share.Branches.size() != targets.size())
					{
						continue;
					}
					const Vector into{std::cos(yaw), std::sin(yaw), 0.0};
					const Vector left{-into.Y, into.X, 0.0};
					std::vector<bool> met(targets.size());
					Vector before{share.Entry.At.X, share.Entry.At.Y, share.Entry.At.Z};
					CHECK(Near(share.Entry.IntoX, into.X) && Near(share.Entry.IntoY, into.Y));
					for (const ShareBranch& branch : share.Branches)
					{
						CHECK(branch.Splitter.has_value() && branch.Inlet < targets.size() && !met[branch.Inlet]);
						if (!branch.Splitter)
						{
							continue;
						}
						met[branch.Inlet] = true;
						// 앞 분배기의 나가는 자리에서 벨트 하나로 닿는다.
						const Vector& at = *branch.Splitter;
						const Vector in{at.X - into.X, at.Y - into.Y, at.Z};
						const double gap = Apart(before, in);
						CHECK(&branch == &share.Branches.front() ? gap < Tight : Near(gap, SplitterSpacing - 2.0));
						before = {at.X + into.X, at.Y + into.Y, at.Z};

						const std::vector<LinkBelt> belts = BeltsOf(branch.Route);
						CHECK(!belts.empty());
						Vector last{at.X - left.X * side, at.Y - left.Y * side, at.Z};
						for (const LinkBelt& belt : belts)
						{
							CHECK(Apart(belt.From, last) < Tight);
							CHECK(belt.Meters <= MaxBeltMeters && TightestBend(belt) >= MinBendMeters);
							last = belt.To;
						}
						const Vector& first = belts.front().Leave;
						CHECK(first.X * -left.X * side + first.Y * -left.Y * side > 0.999 * std::hypot(first.X, first.Y));
						const Vector& arrive = belts.back().Arrive;
						CHECK(arrive.X * into.X + arrive.Y * into.Y > 0.999 * std::hypot(arrive.X, arrive.Y));
						CHECK(Apart(branch.End, targets[branch.Inlet].At.At) < Tight);
						CHECK(Apart(last, branch.Lift.value_or(branch.End)) < Tight);
						CHECK(branch.Lift.has_value() == (rise > 0.0));
					}
					const std::vector<Piece> pieces = PiecesOf(share);
					for (const Piece& a : pieces)
					{
						for (const Vector& point : a.Points)
						{
							CHECK((point.X - targets[0].At.At.X) * into.X + (point.Y - targets[0].At.At.Y) * into.Y < Tight);
						}
						for (const Piece& b : pieces)
						{
							CHECK(a.Branch == b.Branch || AreClear(a.Points, b.Points, 2.0));
						}
						for (std::size_t other = 0; other < share.Branches.size(); ++other)
						{
							CHECK(other == a.Branch || AreClear(a.Points, {*share.Branches[other].Splitter}, 3.0));
						}
					}
				}
			}
		}
	}
	// 하나면 그 입구로 바로 간다.
	const std::vector<ShareTarget> lone = Wall({5.0}, 0.7);
	const LinkShare single = ShareInlets(lone, 1.0, 0.0, Mines());
	CHECK(single.Branches.size() == 1 && Apart(single.Entry.At, lone[0].At.At) < Tight && BeltsOf(single).empty());
}

TEST_CASE("TC#297 the raised wiring passes over the low one")
{
	const std::vector<std::pair<std::vector<double>, std::vector<double>>> mixed{{{0, 8}, {4, 12}}, {{0, 2, 4}, {6, 8, 10}}, {{0, 2, 12, 14}, {4, 6, 16, 18}}, {{0, 8}, {4}}};
	for (const auto& [low, high] : mixed)
	{
		for (const double side : {1.0, -1.0})
		{
			const LinkShare below = ShareInlets(Wall(low, 0.7), 1.0, 0.0, Mines());
			const LinkShare above = ShareInlets(Wall(high, 0.7), side, ShareRise, Mines());
			CHECK(below.Branches.size() == low.size() && above.Branches.size() == high.size());
			CHECK(Near(above.Entry.At.Z, 7.0 + ShareRise));
			for (const ShareBranch& branch : above.Branches)
			{
				CHECK(branch.Lift && Near(branch.Lift->Z, 7.0 + ShareRise) && Near(branch.End.Z, 7.0));
				if (!branch.Lift)
				{
					continue;
				}
				CHECK(!branch.Splitter || Near(branch.Splitter->Z, 7.0 + ShareRise));
				for (const LinkBelt& belt : BeltsOf(branch.Route))
				{
					CHECK(Near(belt.From.Z, 7.0 + ShareRise) && Near(belt.To.Z, 7.0 + ShareRise));
				}
				// 승강기의 폭은 2 m 다.
				for (const Piece& piece : PiecesOf(below))
				{
					CHECK(AreClear(piece.Points, {{branch.Lift->X, branch.Lift->Y, 7.0}}, 2.0));
				}
				for (const ShareBranch& other : below.Branches)
				{
					CHECK(!other.Splitter || Flat(*other.Splitter, *branch.Lift) >= 3.0 - Tight);
				}
			}
			for (const Piece& a : PiecesOf(below))
			{
				for (const Piece& b : PiecesOf(above))
				{
					CHECK(AreClear(a.Points, b.Points, 2.0));
				}
			}
		}
	}
}

TEST_CASE("TC#298 the wiring costs every belt, splitter and lift")
{
	std::vector<ShareTarget> targets = Wall({0, 8, 16}, 0.0);
	targets[2].PerMinute = 100.0;
	const Catalog catalog = Mines();
	const LinkShare low = ShareInlets(targets, 1.0, 0.0, catalog);
	CHECK(low.Branches.size() == 3);
	if (low.Branches.size() != 3)
	{
		return;
	}
	// 왼쪽 옆에 놓으면 가장 먼 것은 0 이고, 남은 양은 145, 100, 0 이다.
	CHECK(low.Branches[0].Inlet == 0 && low.Branches[1].Inlet == 1 && low.Branches[2].Inlet == 2);
	CHECK(low.Branches[0].Grade == 0 && low.Branches[1].Grade == 0 && low.Branches[2].Grade == 1);
	CHECK(low.Branches[0].Onward == 2 && low.Branches[1].Onward == 1);
	const LinkShare high = ShareInlets(targets, 1.0, ShareRise, catalog);
	for (const LinkShare& share : {low, high})
	{
		std::int32_t units[3] = {};
		std::int32_t lifts[3] = {};
		for (std::size_t index = 0; index < 3; ++index)
		{
			const ShareBranch& branch = share.Branches[index];
			for (const LinkBelt& belt : BeltsOf(branch.Route))
			{
				units[branch.Grade] += RoundedUnits(belt.Meters, catalog.BeltMetersPerCost);
			}
			if (index < 2)
			{
				units[branch.Onward] += RoundedUnits(SplitterSpacing - 2.0, catalog.BeltMetersPerCost);
			}
			if (branch.Lift)
			{
				units[branch.Grade] += RoundedUnits(Apart({branch.Lift->X, branch.Lift->Y, branch.End.Z}, branch.End), catalog.BeltMetersPerCost);
				lifts[branch.Grade] += CostUnits(ShareRise, catalog.LiftMetersPerCost);
			}
		}
		std::map<ItemId, std::int32_t> paid = Sum(ShareCost(share, catalog));
		CHECK(paid[WireItem] == units[0] + 100 * lifts[0]);
		CHECK(paid[Plate] == 2 * units[1] + 11 * lifts[1]);
		CHECK(paid[Rod] == 5 * units[2]);
		CHECK(paid[Cement] == 3000);
		CHECK(BeltsOf(share).size() >= 8);
		int ends = 0;
		for (const ShareBelt& belt : BeltsOf(share))
		{
			ends += belt.Inlet && Apart(belt.Belt.To, targets[*belt.Inlet].At.At) < Tight ? 1 : 0;
		}
		CHECK(ends == 3);
	}
	CHECK(ShareCost(ShareInlets({targets[0]}, 1.0, 0.0, catalog), catalog).empty());
	// 반올림이 갈리는 길이면 소수점 오차만으로 게임이 센 재료와 달라진다.
	for (const std::vector<double>& at : {std::vector<double>{0, 2, 4}, {0, 4, 12}, {0, 8, 16, 24}, {0, 1, 60}, {0, 3, 7}})
	{
		for (const double side : {1.0, -1.0})
		{
			for (const double rise : {0.0, ShareRise})
			{
				for (const ShareBelt& belt : BeltsOf(ShareInlets(Wall(at, 0.7), side, rise, catalog)))
				{
					const double units = belt.Belt.Meters / catalog.BeltMetersPerCost;
					CHECK(std::abs(units - std::floor(units) - 0.5) > 0.05);
				}
			}
		}
	}
}
}

int main(int argc, char** argv) { return TestRunner::Main(argc, argv); }
