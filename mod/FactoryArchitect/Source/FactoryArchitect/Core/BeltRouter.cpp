#include "BeltRouter.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

namespace FactoryArchitect
{
namespace
{
constexpr double Touch = 1e-6;
// 기계 위의 두 높이는 조립기보다 높고 위층 바닥보다 낮다.
constexpr double LayerMeters[BeltRouter::LayersPerStorey] = {1.0, 5.0, 11.75, 13.25};
constexpr double LeastRise = 4.0;
constexpr double TurnCost = 6.0;
constexpr double LiftCost = 12.0;
constexpr double LongestBelt = 40.0;
constexpr double JunctionReach = 1.0;
constexpr std::int32_t FarRun = 2;
constexpr Direction AllWays[] = {Direction::Front, Direction::Back, Direction::Left, Direction::Right};

std::uint8_t Bit(Direction way) { return static_cast<std::uint8_t>(1u << static_cast<unsigned>(way)); }

Direction TurnedBack(Direction way)
{
	switch (way)
	{
	case Direction::Front: return Direction::Back;
	case Direction::Back: return Direction::Front;
	case Direction::Left: return Direction::Right;
	default: return Direction::Left;
	}
}

GridPoint Moved(GridPoint at, Direction way, std::int32_t cells = 1)
{
	at.X += way == Direction::Back ? cells : way == Direction::Front ? -cells : 0;
	at.Y += way == Direction::Right ? cells : way == Direction::Left ? -cells : 0;
	return at;
}

bool Meets(const RouteBox& a, const RouteBox& b)
{
	return a.MinX < b.MaxX - Touch && b.MinX < a.MaxX - Touch && a.MinY < b.MaxY - Touch && b.MinY < a.MaxY - Touch && a.MinZ < b.MaxZ - Touch && b.MinZ < a.MaxZ - Touch;
}

int CountOf(std::uint8_t ways) { return static_cast<int>(std::count_if(std::begin(AllWays), std::end(AllWays), [&](Direction way) { return (ways & Bit(way)) != 0; })); }

Direction FirstOf(std::uint8_t ways) { return *std::find_if(std::begin(AllWays), std::end(AllWays), [&](Direction way) { return (ways & Bit(way)) != 0; }); }
}

BeltRouter::BeltRouter(double depth, double width, std::int32_t storeys, double storeyMeters)
	: mSizeX(static_cast<std::int32_t>(depth / GridMeters) + 1), mSizeY(static_cast<std::int32_t>(width / GridMeters) + 1), mLayers(storeys * LayersPerStorey), mStoreyMeters(storeyMeters)
{
	const std::size_t spots = static_cast<std::size_t>(mSizeX) * mSizeY * mLayers;
	mNoBelt.assign(spots, 0);
	mNoJunction.assign(spots, 0);
	mNoShaft.assign(spots, 0);
	mHeld.assign(spots, 0.0f);
	mMarks.resize(spots * std::size(AllWays) * (FarRun + 1));
	mGoals.assign(spots * std::size(AllWays), -1);
	mOpen.assign(spots, 0);
	mPoints.reserve(spots);
	for (std::int32_t layer = 0; layer < mLayers; ++layer)
	{
		for (std::int32_t y = 0; y < mSizeY; ++y)
		{
			for (std::int32_t x = 0; x < mSizeX; ++x)
			{
				mPoints.push_back({x, y, layer});
			}
		}
	}
}

double BeltRouter::HeightOf(std::int32_t layer) const { return layer / LayersPerStorey * mStoreyMeters + LayerMeters[layer % LayersPerStorey]; }

RouteBox BeltRouter::BoxAt(const GridPoint& at, double side, double down, double up) const
{
	const double x = at.X * GridMeters;
	const double y = at.Y * GridMeters;
	const double z = HeightOf(at.Layer);
	return {x - side, x + side, y - side, y + side, z - down, z + up};
}

bool BeltRouter::IsClear(const RouteBox& box) const
{
	return std::none_of(mBlocks.begin(), mBlocks.end(), [&](const RouteBox& other) { return Meets(box, other); });
}

bool BeltRouter::FitsOnBelt(const GridPoint& at, Direction way) const
{
	const RouteBox wide = BoxAt(at, 2.0, 1.0, 1.0);
	RouteBox belt = BoxAt(at, 1.0, 0.5, 1.0);
	(way == Direction::Left || way == Direction::Right ? belt.MinY : belt.MinX) -= 2.0;
	(way == Direction::Left || way == Direction::Right ? belt.MaxY : belt.MaxX) += 2.0;
	const auto isWithin = [&](const RouteBox& box) { return box.MinX >= belt.MinX - Touch && box.MaxX <= belt.MaxX + Touch && box.MinY >= belt.MinY - Touch && box.MaxY <= belt.MaxY + Touch && box.MinZ >= belt.MinZ - Touch && box.MaxZ <= belt.MaxZ + Touch; };
	return std::none_of(mBlocks.begin(), mBlocks.end(), [&](const RouteBox& box) { return Meets(wide, box) && !isWithin(box); });
}

void BeltRouter::Raster(const RouteBox& box)
{
	constexpr double Reach = 2.0;
	const auto low = [](double at) { return std::max(0, static_cast<std::int32_t>(std::floor((at - Reach) / GridMeters))); };
	const auto high = [](double at, std::int32_t size) { return std::min(size - 1, static_cast<std::int32_t>(std::ceil((at + Reach) / GridMeters))); };
	for (std::int32_t layer = 0; layer < mLayers; ++layer)
	{
		const double top = layer + 1 < mLayers ? HeightOf(layer + 1) - HeightOf(layer) : 0.0;
		for (std::int32_t y = low(box.MinY); y <= high(box.MaxY, mSizeY); ++y)
		{
			for (std::int32_t x = low(box.MinX); x <= high(box.MaxX, mSizeX); ++x)
			{
				const GridPoint at{x, y, layer};
				const std::size_t spot = Spot(at);
				mNoBelt[spot] |= Meets(BoxAt(at, 1.0, 0.5, 1.0), box) ? 1 : 0;
				mNoJunction[spot] |= Meets(BoxAt(at, 2.0, 1.0, 1.0), box) ? 1 : 0;
				mNoShaft[spot] |= Meets(BoxAt(at, 2.0, 1.0, top + 1.0), box) ? 1 : 0;
			}
		}
	}
}

void BeltRouter::Block(const RouteBox& box)
{
	mBlocks.push_back(box);
	Raster(box);
}

void BeltRouter::Hold(const std::vector<PortHold>& holds)
{
	// 승강기 하나가 서고 벨트가 그 앞을 지날 만큼.
	constexpr std::int32_t Deep = 3;
	std::fill(mHeld.begin(), mHeld.end(), 0.0f);
	for (const PortHold& hold : holds)
	{
		const Direction side = hold.Away == Direction::Front || hold.Away == Direction::Back ? Direction::Right : Direction::Back;
		const std::int32_t floor = hold.At.Layer / LayersPerStorey * LayersPerStorey;
		for (std::int32_t layer = floor; layer < floor + LayersPerStorey - 1; ++layer)
		{
			for (std::int32_t ahead = 0; ahead < Deep; ++ahead)
			{
				for (std::int32_t beside = -1; beside <= 1; ++beside)
				{
					GridPoint at = Moved(Moved(hold.At, hold.Away, ahead), side, beside);
					at.Layer = layer;
					if (Inside(at))
					{
						mHeld[Spot(at)] += static_cast<float>(hold.Cost);
					}
				}
			}
		}
	}
}

bool BeltRouter::IsStraight(const Node& node) const
{
	const std::uint8_t in = node.In | (node.Source ? Bit(node.Source->Flow) : 0);
	const std::uint8_t out = node.Out | (node.Sink ? Bit(node.Sink->Flow) : 0);
	return node.LiftTo < 0 && node.LiftFrom < 0 && in == out && CountOf(in) == 1;
}

void BeltRouter::RasterNet(const Net& net, std::vector<RouteBox>* kept)
{
	const auto put = [&](const RouteBox& box) {
		Raster(box);
		if (kept != nullptr)
		{
			kept->push_back(box);
		}
	};
	for (const Node& node : net)
	{
		if (node.LiftTo >= 0)
		{
			const GridPoint& other = net[static_cast<std::size_t>(node.LiftTo)].At;
			RouteBox box = BoxAt(node.At, 2.0, 1.0, 1.0);
			box.MinZ = std::min(box.MinZ, HeightOf(other.Layer) - 1.0);
			box.MaxZ = std::max(box.MaxZ, HeightOf(other.Layer) + 1.0);
			put(box);
		}
		else if (node.LiftFrom < 0)
		{
			put(IsStraight(node) ? BoxAt(node.At, 1.0, 0.5, 1.0) : BoxAt(node.At, 2.0, 1.0, 1.0));
		}
	}
}

bool BeltRouter::FitsJunction(const Net& net, std::int32_t index) const
{
	const Node& node = net[static_cast<std::size_t>(index)];
	if (!IsClear(BoxAt(node.At, 2.0, 1.0, 1.0)))
	{
		return false;
	}
	return std::none_of(net.begin(), net.end(), [&](const Node& other) {
		const std::int32_t at = static_cast<std::int32_t>(&other - net.data());
		const std::int32_t dx = std::abs(other.At.X - node.At.X);
		const std::int32_t dy = std::abs(other.At.Y - node.At.Y);
		const bool isLift = other.LiftTo >= 0 || other.LiftFrom >= 0;
		if (at == index || dx > 1 || dy > 1 || (other.At.Layer != node.At.Layer && !isLift))
		{
			return false;
		}
		if (isLift || !IsStraight(other))
		{
			return true;
		}
		const auto leads = [](const Node& from, std::int32_t to) { return std::find(from.Next.begin(), from.Next.end(), to) != from.Next.end(); };
		return !leads(node, at) && !leads(other, index);
	});
}

bool BeltRouter::FitsBranch(const Net& net, std::int32_t index, const GridPoint& cell) const
{
	if (!Inside(cell) || !IsClear(BoxAt(cell, 1.0, 0.5, 1.0)))
	{
		return false;
	}
	return std::none_of(net.begin(), net.end(), [&](const Node& other) {
		const std::int32_t dx = std::abs(other.At.X - cell.X);
		const std::int32_t dy = std::abs(other.At.Y - cell.Y);
		const bool isLift = other.LiftTo >= 0 || other.LiftFrom >= 0;
		const std::int32_t reach = IsStraight(other) ? 0 : 1;
		return &other != &net[static_cast<std::size_t>(index)] && dx <= reach && dy <= reach && (isLift || other.At.Layer == cell.Layer);
	});
}

std::vector<BeltRouter::Stop> BeltRouter::MergeStops(const Net& net) const
{
	std::vector<Stop> stops;
	for (std::size_t index = 0; index < net.size(); ++index)
	{
		const Node& node = net[index];
		const std::uint8_t out = node.Out | (node.Sink ? Bit(node.Sink->Flow) : 0);
		const std::uint8_t in = node.In | (node.Source ? Bit(node.Source->Flow) : 0);
		if (node.LiftTo >= 0 || node.LiftFrom >= 0 || CountOf(out) != 1 || !FitsJunction(net, static_cast<std::int32_t>(index)))
		{
			continue;
		}
		for (const Direction way : AllWays)
		{
			const GridPoint cell = Moved(node.At, TurnedBack(way));
			if ((in & Bit(way)) == 0 && way != TurnedBack(FirstOf(out)) && FitsBranch(net, static_cast<std::int32_t>(index), cell))
			{
				// 나눌 자리를 남기려고 앞쪽에서 모은다.
				stops.push_back({cell, way, static_cast<double>(index), static_cast<std::int32_t>(index), 1, 0});
			}
		}
	}
	return stops;
}

std::vector<BeltRouter::Stop> BeltRouter::SplitStops(const Net& net) const
{
	const std::function<bool(std::int32_t)> merges = [&](std::int32_t index) {
		const Node& node = net[static_cast<std::size_t>(index)];
		if (CountOf(node.In | (node.Source ? Bit(node.Source->Flow) : 0)) > 1 || (node.LiftTo >= 0 && merges(node.LiftTo)))
		{
			return true;
		}
		return std::any_of(node.Next.begin(), node.Next.end(), [&](std::int32_t next) { return next >= 0 && merges(next); });
	};
	std::vector<Stop> stops;
	for (std::size_t index = 0; index < net.size(); ++index)
	{
		const Node& node = net[index];
		const std::uint8_t out = node.Out | (node.Sink ? Bit(node.Sink->Flow) : 0);
		const std::uint8_t in = node.In | (node.Source ? Bit(node.Source->Flow) : 0);
		if (node.LiftTo >= 0 || node.LiftFrom >= 0 || CountOf(in) != 1 || merges(static_cast<std::int32_t>(index)) || !FitsJunction(net, static_cast<std::int32_t>(index)))
		{
			continue;
		}
		for (const Direction way : AllWays)
		{
			const GridPoint cell = Moved(node.At, way);
			if ((out & Bit(way)) == 0 && way != TurnedBack(FirstOf(in)) && FitsBranch(net, static_cast<std::int32_t>(index), cell))
			{
				stops.push_back({cell, way, 0.0, static_cast<std::int32_t>(index), 1, 0});
			}
		}
	}
	return stops;
}

std::optional<BeltRouter::Found> BeltRouter::Search(const std::vector<Stop>& seeds, const std::vector<Stop>& goals) const
{
	constexpr std::size_t Ways = 4;
	constexpr std::size_t Runs = FarRun + 1;
	const std::size_t states = mMarks.size();
	++mRun;
	const auto stateOf = [&](const GridPoint& at, Direction way, std::int32_t run) { return (Spot(at) * Ways + static_cast<std::size_t>(way)) * Runs + static_cast<std::size_t>(run); };
	const auto pointOf = [&](std::size_t state) -> const GridPoint& { return mPoints[state / (Ways * Runs)]; };
	const auto goalOf = [&](const Stop& goal) -> std::int32_t& { return mGoals[Spot(goal.At) * Ways + static_cast<std::size_t>(goal.Flow)]; };
	for (std::size_t index = 0; index < goals.size(); ++index)
	{
		goalOf(goals[index]) = static_cast<std::int32_t>(index);
		mOpen[Spot(goals[index].At)] = goals[index].Joint >= 0;
	}
	GridPoint low{mSizeX, mSizeY, mLayers};
	GridPoint high{0, 0, 0};
	for (const Stop& one : goals)
	{
		low = {std::min(low.X, one.At.X), std::min(low.Y, one.At.Y), std::min(low.Layer, one.At.Layer)};
		high = {std::max(high.X, one.At.X), std::max(high.Y, one.At.Y), std::max(high.Layer, one.At.Layer)};
	}
	// 어떤 길도 이보다 짧을 수 없다.
	const auto leftFrom = [&](std::size_t state) {
		const GridPoint at = pointOf(state);
		const std::int32_t cells = std::max({low.X - at.X, at.X - high.X, 0}) + std::max({low.Y - at.Y, at.Y - high.Y, 0});
		const double rise = at.Layer < low.Layer ? HeightOf(low.Layer) - HeightOf(at.Layer) : at.Layer > high.Layer ? HeightOf(at.Layer) - HeightOf(high.Layer) : 0.0;
		return cells * GridMeters + (rise > 0.0 ? LiftCost + rise : 0.0);
	};
	using Entry = std::pair<float, std::size_t>;
	std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> queue;
	const auto reach = [&](std::size_t state, double cost, std::size_t from) {
		Mark& mark = mMarks[state];
		if (mark.Run != mRun || static_cast<float>(cost) < mark.Cost)
		{
			mark = {static_cast<float>(cost), from == states ? -2 : static_cast<std::int32_t>(from), mRun};
			queue.push({static_cast<float>(cost + leftFrom(state)), state});
		}
	};
	for (const Stop& seed : seeds)
	{
		if (Inside(seed.At) && (seed.Joint >= 0 || mNoBelt[Spot(seed.At)] == 0))
		{
			reach(stateOf(seed.At, seed.Flow, seed.Run), seed.Cost, states);
		}
	}
	double best = std::numeric_limits<double>::max();
	std::size_t last = states;
	std::size_t goal = 0;
	while (!queue.empty())
	{
		const auto [least, state] = queue.top();
		queue.pop();
		++mEffort;
		if (least >= best)
		{
			break;
		}
		const float cost = mMarks[state].Cost;
		if (least > static_cast<float>(cost + leftFrom(state)))
		{
			continue;
		}
		const GridPoint at = pointOf(state);
		const Direction way = static_cast<Direction>(state / Runs % Ways);
		const std::int32_t run = static_cast<std::int32_t>(state % Runs);
		if (const std::int32_t found = mGoals[Spot(at) * Ways + static_cast<std::size_t>(way)]; found >= 0 && (goals[static_cast<std::size_t>(found)].Joint < 0 || run >= 1) && cost + goals[static_cast<std::size_t>(found)].Cost < best)
		{
			best = cost + goals[static_cast<std::size_t>(found)].Cost;
			last = state;
			goal = static_cast<std::size_t>(found);
		}
		const GridPoint ahead = Moved(at, way);
		if (Inside(ahead) && (mNoBelt[Spot(ahead)] == 0 || mOpen[Spot(ahead)] != 0))
		{
			reach(stateOf(ahead, way, std::min(FarRun, run + 1)), cost + GridMeters + mHeld[Spot(ahead)], state);
		}
		if (run < FarRun)
		{
			continue;
		}
		if (mNoJunction[Spot(at)] == 0)
		{
			for (const Direction turned : AllWays)
			{
				if (turned != way && turned != TurnedBack(way))
				{
					reach(stateOf(at, turned, 0), cost + TurnCost + mHeld[Spot(at)], state);
				}
			}
		}
		for (const std::int32_t step : {1, -1})
		{
			for (std::int32_t layer = at.Layer + step; layer >= 0 && layer < mLayers; layer += step)
			{
				if (mNoShaft[Spot({at.X, at.Y, std::min(layer, layer - step)})] != 0)
				{
					break;
				}
				const double rise = std::abs(HeightOf(layer) - HeightOf(at.Layer));
				if (rise < LeastRise)
				{
					continue;
				}
				for (const Direction leaves : AllWays)
				{
					reach(stateOf({at.X, at.Y, layer}, leaves, 0), cost + LiftCost + rise + mHeld[Spot(at)] + mHeld[Spot({at.X, at.Y, layer})], state);
				}
			}
		}
	}
	for (const Stop& one : goals)
	{
		goalOf(one) = -1;
		mOpen[Spot(one.At)] = 0;
	}
	if (last == states)
	{
		return std::nullopt;
	}
	Found found;
	found.Goal = goal;
	for (std::int32_t state = static_cast<std::int32_t>(last); state >= 0; state = mMarks[static_cast<std::size_t>(state)].From)
	{
		found.Path.push_back({pointOf(static_cast<std::size_t>(state)), static_cast<Direction>(static_cast<std::size_t>(state) / Runs % Ways)});
	}
	std::reverse(found.Path.begin(), found.Path.end());
	found.Seed = static_cast<std::size_t>(std::find_if(seeds.begin(), seeds.end(), [&](const Stop& seed) { return seed.At == found.Path.front().At && seed.Flow == found.Path.front().Flow; }) - seeds.begin());
	return found;
}

std::optional<BeltRouter::Found> BeltRouter::Find(const std::vector<Stop>& seeds, const std::vector<Stop>& goals)
{
	constexpr std::int32_t MostTries = 6;
	constexpr float Avoided = 40.0f;
	for (std::int32_t tries = 0; tries < MostTries; ++tries)
	{
		std::optional<Found> found = Search(seeds, goals);
		const std::optional<GridPoint> at = found ? MeetsItselfAt(found->Path) : std::nullopt;
		if (!at)
		{
			return found;
		}
		mHeld[Spot(*at)] += Avoided;
	}
	return std::nullopt;
}

std::optional<GridPoint> BeltRouter::MeetsItselfAt(const std::vector<Step>& path) const
{
	struct Part
	{
		RouteBox Box;
		std::size_t Place;
	};
	std::vector<Part> parts;
	for (std::size_t index = 0; index < path.size(); ++index)
	{
		const bool isLift = index + 1 < path.size() && path[index].At.Layer != path[index + 1].At.Layer;
		const bool isTurn = index + 1 < path.size() && path[index].At == path[index + 1].At;
		const bool isPut = index > 0 && (path[index].At == path[index - 1].At || path[index].At.Layer != path[index - 1].At.Layer);
		if (isPut)
		{
			continue;
		}
		RouteBox box = isLift || isTurn ? BoxAt(path[index].At, 2.0, 1.0, 1.0) : BoxAt(path[index].At, 1.0, 0.5, 1.0);
		if (isLift)
		{
			const double other = HeightOf(path[index + 1].At.Layer);
			box.MinZ = std::min(box.MinZ, other - 1.0);
			box.MaxZ = std::max(box.MaxZ, other + 1.0);
		}
		parts.push_back({box, index});
	}
	for (std::size_t one = 0; one < parts.size(); ++one)
	{
		// 이어진 벨트는 승강기와 병합기 안에서 시작한다.
		for (std::size_t other = one + 2; other < parts.size(); ++other)
		{
			if (Meets(parts[one].Box, parts[other].Box))
			{
				return path[parts[other].Place].At;
			}
		}
	}
	return std::nullopt;
}

void BeltRouter::Add(Net& net, const Found& found, const std::vector<Stop>& seeds, const std::vector<Stop>& goals, const std::vector<GridPort>& from, const std::vector<GridPort>& to)
{
	const Stop& seed = seeds[found.Seed];
	const Stop& goal = goals[found.Goal];
	const auto link = [&](std::int32_t a, std::int32_t b, Direction way) {
		net[static_cast<std::size_t>(a)].Out |= Bit(way);
		net[static_cast<std::size_t>(a)].Next[static_cast<std::size_t>(way)] = b;
		net[static_cast<std::size_t>(b)].In |= Bit(way);
	};
	const auto add = [&](const GridPoint& at) {
		Node node;
		node.At = at;
		net.push_back(node);
		return static_cast<std::int32_t>(net.size()) - 1;
	};
	std::int32_t current = add(seed.At);
	if (seed.Joint >= 0)
	{
		link(seed.Joint, current, seed.Flow);
	}
	else
	{
		net.back().Source = from[seed.Port];
	}
	for (std::size_t index = 1; index < found.Path.size(); ++index)
	{
		const Step& step = found.Path[index];
		const GridPoint before = net[static_cast<std::size_t>(current)].At;
		if (step.At == before)
		{
			continue;
		}
		const std::int32_t next = add(step.At);
		if (step.At.Layer != before.Layer)
		{
			net[static_cast<std::size_t>(current)].LiftTo = next;
			net[static_cast<std::size_t>(next)].LiftFrom = current;
		}
		else
		{
			link(current, next, step.Flow);
		}
		current = next;
	}
	if (goal.Joint >= 0)
	{
		link(current, goal.Joint, goal.Flow);
	}
	else
	{
		net[static_cast<std::size_t>(current)].Sink = to[goal.Port];
	}
}

std::optional<std::size_t> BeltRouter::Connect(const std::vector<GridPort>& from, const std::vector<GridPort>& to, bool fromAny, bool toAny)
{
	using Ends = std::pair<std::optional<std::size_t>, std::optional<std::size_t>>;
	// 가장 가까운 둘을 먼저 이으면 너무 짧아 갈라내거나 모을 자리가 없을 수 있다.
	std::vector<Ends> tries{{std::nullopt, std::nullopt}};
	const auto add = [&](const Ends& ends) {
		if (std::find(tries.begin(), tries.end(), ends) == tries.end())
		{
			tries.push_back(ends);
		}
	};
	const bool isManyFrom = !fromAny && from.size() > 1;
	const bool isManyTo = !toAny && to.size() > 1;
	if (isManyFrom || isManyTo)
	{
		const auto startOf = [&](std::size_t index) { return isManyFrom ? std::optional(index) : std::nullopt; };
		const auto endOf = [&](std::size_t index) { return isManyTo ? std::optional(index) : std::nullopt; };
		add({startOf(0), endOf(to.size() - 1)});
		add({startOf(from.size() - 1), endOf(0)});
		add({startOf(0), endOf(0)});
		add({startOf(from.size() - 1), endOf(to.size() - 1)});
	}
	const auto noBelt = mNoBelt;
	const auto noJunction = mNoJunction;
	const auto noShaft = mNoShaft;
	const auto held = mHeld;
	for (const auto& [start, end] : tries)
	{
		if (const std::optional<std::size_t> chosen = ConnectFrom(from, to, fromAny, toAny, start, end))
		{
			return chosen;
		}
		mNoBelt = noBelt;
		mNoJunction = noJunction;
		mNoShaft = noShaft;
		mHeld = held;
	}
	return std::nullopt;
}

std::optional<std::size_t> BeltRouter::ConnectFrom(const std::vector<GridPort>& from, const std::vector<GridPort>& to, bool fromAny, bool toAny, std::optional<std::size_t> start, std::optional<std::size_t> end)
{
	const auto stopsOf = [](const std::vector<GridPort>& ports) {
		std::vector<Stop> stops;
		for (std::size_t index = 0; index < ports.size(); ++index)
		{
			stops.push_back({ports[index].At, ports[index].Flow, 0.0, -1, FarRun, index});
		}
		return stops;
	};
	std::vector<Stop> sources = stopsOf(from);
	std::vector<Stop> sinks = stopsOf(to);
	Net net;
	std::size_t chosen = 0;
	const auto take = [](std::vector<Stop>& stops, std::size_t index, bool isAny) {
		const std::size_t port = stops[index].Port;
		stops.erase(stops.begin() + static_cast<std::ptrdiff_t>(index));
		if (isAny)
		{
			stops.clear();
		}
		return port;
	};
	const std::vector<Stop> starts = start ? std::vector<Stop>{sources[*start]} : sources;
	const std::vector<Stop> ends = end ? std::vector<Stop>{sinks[*end]} : sinks;
	const std::optional<Found> first = Find(starts, ends);
	if (!first)
	{
		return std::nullopt;
	}
	Add(net, *first, starts, ends, from, to);
	RasterNet(net, nullptr);
	chosen = fromAny ? starts[first->Seed].Port : ends[first->Goal].Port;
	take(sources, start ? *start : first->Seed, fromAny);
	take(sinks, end ? *end : first->Goal, toAny);
	while (!sources.empty())
	{
		const std::vector<Stop> goals = MergeStops(net);
		const std::optional<Found> found = Find(sources, goals);
		if (!found)
		{
			return std::nullopt;
		}
		Add(net, *found, sources, goals, from, to);
		RasterNet(net, nullptr);
		take(sources, found->Seed, false);
	}
	while (!sinks.empty())
	{
		const std::vector<Stop> seeds = SplitStops(net);
		const std::optional<Found> found = Find(seeds, sinks);
		if (!found)
		{
			return std::nullopt;
		}
		Add(net, *found, seeds, sinks, from, to);
		RasterNet(net, nullptr);
		take(sinks, found->Goal, false);
	}
	RasterNet(net, &mBlocks);
	mNets.push_back(std::move(net));
	return chosen;
}

bool BeltRouter::Emit(std::vector<Placement>& placements, std::vector<Connection>& connections) const
{
	for (const Net& net : mNets)
	{
		std::vector<std::int32_t> placed(net.size(), -1);
		const auto positionOf = [&](const GridPoint& at) { return Vector{at.X * GridMeters, at.Y * GridMeters, HeightOf(at.Layer)}; };
		for (std::size_t index = 0; index < net.size(); ++index)
		{
			const Node& node = net[index];
			if (node.LiftFrom >= 0 || IsStraight(node))
			{
				continue;
			}
			const std::uint8_t in = node.In | (node.Source ? Bit(node.Source->Flow) : 0);
			const std::uint8_t out = node.Out | (node.Sink ? Bit(node.Sink->Flow) : 0);
			Placement one;
			one.Position = positionOf(node.At);
			if (node.LiftTo >= 0)
			{
				const Node& other = net[static_cast<std::size_t>(node.LiftTo)];
				const std::uint8_t leaves = other.Out | (other.Sink ? Bit(other.Sink->Flow) : 0);
				if (CountOf(in) != 1 || CountOf(leaves) != 1 || other.LiftTo >= 0)
				{
					return false;
				}
				one.Kind = Part::Lift;
				one.Facing = FirstOf(in);
				one.Rise = HeightOf(other.At.Layer) - HeightOf(node.At.Layer);
				if (FirstOf(leaves) != one.Facing)
				{
					one.Leaves = FirstOf(leaves);
				}
				placed[static_cast<std::size_t>(node.LiftTo)] = static_cast<std::int32_t>(placements.size());
			}
			else if (CountOf(out) == 1)
			{
				one.Kind = Part::Merger;
				one.Facing = FirstOf(out);
			}
			else if (CountOf(in) == 1)
			{
				one.Kind = Part::Splitter;
				one.Facing = FirstOf(in);
			}
			else
			{
				return false;
			}
			placed[index] = static_cast<std::int32_t>(placements.size());
			placements.push_back(one);
		}
		const auto endOf = [&](std::size_t index, Direction way, double side) {
			Vector at = positionOf(net[index].At);
			if (net[index].LiftTo < 0 && net[index].LiftFrom < 0)
			{
				const double reach = side * JunctionReach;
				at.X += way == Direction::Back ? reach : way == Direction::Front ? -reach : 0.0;
				at.Y += way == Direction::Right ? reach : way == Direction::Left ? -reach : 0.0;
			}
			return Endpoint{static_cast<std::size_t>(placed[index]), at};
		};
		// 첫 자리에서 way 쪽으로 곧게 가다가 다음 설비나 연결구에서 끝난다.
		bool isWhole = true;
		const auto run = [&](Endpoint start, std::int32_t first, Direction way) {
			std::vector<std::int32_t> straight;
			for (std::int32_t index = first;;)
			{
				const Node& node = net[static_cast<std::size_t>(index)];
				std::optional<Endpoint> end;
				if (placed[static_cast<std::size_t>(index)] >= 0)
				{
					end = endOf(static_cast<std::size_t>(index), way, -1.0);
				}
				else if (node.Sink)
				{
					end = node.Sink->Port;
				}
				if (!end)
				{
					straight.push_back(index);
					index = node.Next[static_cast<std::size_t>(way)];
					continue;
				}
				const auto lengthTo = [&](const Vector& at) { return std::abs(at.X - start.Position.X) + std::abs(at.Y - start.Position.Y); };
				while (lengthTo(end->Position) > LongestBelt)
				{
					const auto joint = std::find_if(straight.rbegin(), straight.rend(), [&](std::int32_t one) {
						const Vector at = positionOf(net[static_cast<std::size_t>(one)].At);
						// 지나온 자리를 다시 고르면 병합기를 끝없이 놓는다.
						if (placed[static_cast<std::size_t>(one)] >= 0 || std::abs(at.X - end->Position.X) + std::abs(at.Y - end->Position.Y) >= lengthTo(end->Position))
						{
							return false;
						}
						return lengthTo(at) <= LongestBelt && lengthTo(at) >= 2.0 * GridMeters && std::abs(at.X - end->Position.X) + std::abs(at.Y - end->Position.Y) >= 2.0 * GridMeters && lengthTo(at) < lengthTo(end->Position) && FitsOnBelt(net[static_cast<std::size_t>(one)].At, way);
					});
					if (joint == straight.rend())
					{
						isWhole = false;
						break;
					}
					placed[static_cast<std::size_t>(*joint)] = static_cast<std::int32_t>(placements.size());
					Placement merger;
					merger.Kind = Part::Merger;
					merger.Facing = way;
					merger.Position = positionOf(net[static_cast<std::size_t>(*joint)].At);
					placements.push_back(merger);
					connections.push_back({Part::Belt, start, endOf(static_cast<std::size_t>(*joint), way, -1.0)});
					start = endOf(static_cast<std::size_t>(*joint), way, 1.0);
				}
				connections.push_back({Part::Belt, start, *end});
				return;
			}
		};
		const std::vector<std::int32_t> elements = placed;
		for (std::size_t index = 0; index < net.size(); ++index)
		{
			const Node& node = net[index];
			if (node.Source)
			{
				run(node.Source->Port, static_cast<std::int32_t>(index), node.Source->Flow);
			}
			if (elements[index] < 0 || node.LiftTo >= 0)
			{
				continue;
			}
			for (const Direction way : AllWays)
			{
				if (node.Next[static_cast<std::size_t>(way)] >= 0)
				{
					run(endOf(index, way, 1.0), node.Next[static_cast<std::size_t>(way)], way);
				}
			}
			if (node.Sink)
			{
				connections.push_back({Part::Belt, endOf(index, node.Sink->Flow, 1.0), node.Sink->Port});
			}
		}
		// 나눌 자리가 없는 긴 벨트는 게임이 짓지 못한다.
		if (!isWhole)
		{
			return false;
		}
	}
	return true;
}
}
