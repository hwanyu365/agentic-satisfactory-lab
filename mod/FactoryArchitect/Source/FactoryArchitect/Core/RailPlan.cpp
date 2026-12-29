#include "RailPlan.h"

#include "RailSignal.h"
#include "RoadDeck.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace FactoryArchitect
{
namespace RailGeometry
{
constexpr std::int32_t SingleWidth = 2;
constexpr std::int32_t DoubleWidth = 3;
constexpr double TrackOffset = 4.0;
constexpr double LongestTrack = 100.0;
constexpr double BuriedMeters = 0.3;
constexpr std::int32_t LoopWidth = 5;
constexpr std::int32_t LoopSlices = 6;
constexpr double LoopRadius = 17.0;

struct Heading
{
	double X = 0.0;
	double Y = 0.0;
};

constexpr Heading HeadingOf(Direction direction)
{
	switch (direction)
	{
	case Direction::Back: return {1.0, 0.0};
	case Direction::Front: return {-1.0, 0.0};
	case Direction::Right: return {0.0, 1.0};
	default: return {0.0, -1.0};
	}
}

struct Node
{
	Vector At;
	// 수평 성분의 길이가 1 이다.
	Vector Along;
	// 다음 점까지 가는 곡선의 접선 길이.
	double Reach = 0.0;
	// 굽이의 가운데 점에는 없다.
	std::optional<std::size_t> Bound;
};

std::vector<Node> NodesOf(const RoadLayout& layout, double offset)
{
	const std::vector<RoadSlice>& slices = layout.Slices;
	const std::size_t count = slices.size();
	const std::size_t width = static_cast<std::size_t>(layout.WidthTiles);
	const auto rise = [&](std::size_t slice) { return layout.Levels[slice + 1] - layout.Levels[slice]; };
	const auto edge = [&](std::size_t boundary) {
		const RoadSlice& slice = slices[std::min(boundary, count - 1)];
		const Heading ahead = HeadingOf(slice.Travel);
		const double along = boundary < count ? -TileMeters / 2.0 : TileMeters / 2.0;
		const double slope = boundary == 0 || boundary == count ? 0.0 : (rise(boundary - 1) + rise(boundary)) / (2.0 * TileMeters);
		Node node;
		node.At = {slice.X + ahead.X * along - ahead.Y * offset, slice.Y + ahead.Y * along + ahead.X * offset, static_cast<double>(layout.Levels[boundary])};
		node.Along = {ahead.X, ahead.Y, slope};
		node.Reach = TileMeters;
		node.Bound = boundary;
		return node;
	};

	std::vector<Node> nodes;
	for (std::size_t boundary = 0; boundary <= count; ++boundary)
	{
		const std::size_t exit = boundary + width + 1;
		nodes.push_back(edge(boundary));
		if (exit >= count || slices[exit].Travel == slices[exit - 1].Travel)
		{
			continue;
		}
		const Heading in = HeadingOf(slices[boundary].Travel);
		const Heading out = HeadingOf(slices[exit].Travel);
		const double inward = -in.Y * out.X + in.X * out.Y;
		const double radius = (width / 2.0 + 1.0) * TileMeters - inward * offset;
		const double half = std::numbers::sqrt2 / 2.0;
		Node& start = nodes.back();
		start.Reach = 4.0 * std::tan(std::numbers::pi / 16.0) * radius;
		Node middle;
		middle.At = {start.At.X + out.X * radius + (in.X - out.X) * half * radius, start.At.Y + out.Y * radius + (in.Y - out.Y) * half * radius, start.At.Z};
		middle.Along = {(in.X + out.X) * half, (in.Y + out.Y) * half, 0.0};
		middle.Reach = start.Reach;
		nodes.push_back(middle);
		nodes.push_back(edge(exit + 1));
		boundary = exit + 1;
	}
	return nodes;
}

std::vector<double> OffsetsOf(const RoadLayout& layout) { return layout.WidthTiles == DoubleWidth ? std::vector{-TrackOffset, TrackOffset} : std::vector{0.0}; }

Vector Scaled(const Vector& along, double reach) { return {along.X * reach, along.Y * reach, along.Z * reach}; }

double LengthBetween(const Node& from, const Node& to)
{
	const Vector leave = Scaled(from.Along, from.Reach);
	const Vector arrive = Scaled(to.Along, from.Reach);
	constexpr int Steps = 32;
	double length = 0.0;
	Vector last = from.At;
	for (int step = 1; step <= Steps; ++step)
	{
		const double t = static_cast<double>(step) / Steps;
		const double end = t * t * (3.0 - 2.0 * t);
		const double out = t * (1.0 - t) * (1.0 - t);
		const double in = t * t * (t - 1.0);
		const auto mix = [&](double Vector::* axis) { return from.At.*axis * (1.0 - end) + to.At.*axis * end + leave.*axis * out + arrive.*axis * in; };
		const Vector now{mix(&Vector::X), mix(&Vector::Y), mix(&Vector::Z)};
		length += std::hypot(now.X - last.X, now.Y - last.Y, now.Z - last.Z);
		last = now;
	}
	return length;
}

RailTrack TrackOf(const std::vector<Node>& nodes, std::size_t first, std::size_t last, std::int32_t line)
{
	RailTrack track;
	track.Line = line;
	for (std::size_t index = first; index <= last; ++index)
	{
		const double arrive = nodes[index > first ? index - 1 : index].Reach;
		const double leave = nodes[index < last ? index : index - 1].Reach;
		track.Points.push_back({nodes[index].At, Scaled(nodes[index].Along, arrive), Scaled(nodes[index].Along, leave)});
		track.Length += index < last ? LengthBetween(nodes[index], nodes[index + 1]) : 0.0;
	}
	return track;
}

// 수평으로 도는 원호의 점을 덧붙인다. 마지막 점의 접선 길이는 다음 원호가 정한다.
void AddArc(std::vector<Node>& nodes, double& heading, double turn, int pieces)
{
	const double side = turn > 0.0 ? LoopRadius : -LoopRadius;
	const double step = turn / pieces;
	for (int piece = 0; piece < pieces; ++piece)
	{
		const Vector at = nodes.back().At;
		const Vector center{at.X - side * std::sin(heading), at.Y + side * std::cos(heading), at.Z};
		nodes.back().Reach = 4.0 * std::tan(std::abs(step) / 4.0) * LoopRadius;
		heading += step;
		Node next;
		next.At = {center.X + side * std::sin(heading), center.Y - side * std::cos(heading), at.Z};
		next.Along = {std::cos(heading), std::sin(heading), 0.0};
		nodes.push_back(next);
	}
}
}

void ChooseShape(RailRequest& request, bool raised)
{
	request.Raised = raised;
	request.Asphalt = request.Asphalt || raised;
}

void ChooseFloor(RailRequest& request, bool asphalt)
{
	request.Asphalt = asphalt;
	request.Raised = request.Raised && asphalt;
}

RoadRequest BedOf(const RailRequest& request)
{
	return {request.Double ? RailGeometry::DoubleWidth : RailGeometry::SingleWidth, false, request.Asphalt, false, request.Design};
}

std::vector<RoadSlice> RailSlices(double forward, double right, std::int32_t widthTiles)
{
	const double half = widthTiles * TileMeters / 2.0;
	std::vector<RoadSlice> slices = RoadSlices(std::lround((std::abs(right) - half) / TileMeters) < 1 ? forward : std::max(forward, half + TileMeters), right, widthTiles);
	for (std::size_t index = 1; index < slices.size(); ++index)
	{
		if (slices[index].Travel != slices[index - 1].Travel)
		{
			slices[index].Flat = true;
			slices[index - static_cast<std::size_t>(widthTiles) - 1].Flat = true;
			break;
		}
	}
	slices.front().Flat = true;
	slices.back().Flat = true;
	return slices;
}

std::vector<double> GroundFromRail(const std::vector<RoadSlice>& slices, std::vector<double> ground)
{
	const auto ramp = std::find_if(slices.begin(), slices.end(), [](const RoadSlice& slice) { return !slice.Flat; });
	const std::size_t held = std::min<std::size_t>(slices.size(), ramp - slices.begin() + 1);
	for (std::size_t index = 0; index < ground.size(); ++index)
	{
		const bool isBuried = index < held && ground[index] <= RailGeometry::BuriedMeters + 1e-6;
		ground[index] = isBuried ? std::min(ground[index] + RoadClearance, 0.0) : ground[index] + RoadClearance;
	}
	return ground;
}

std::vector<RailTrack> RailTracks(const RoadLayout& layout, const std::vector<std::size_t>& cuts)
{
	using namespace RailGeometry;
	const std::vector<double> offsets = OffsetsOf(layout);
	std::vector<RailTrack> tracks;
	for (std::size_t line = 0; line < offsets.size(); ++line)
	{
		const std::int32_t number = static_cast<std::int32_t>(line);
		const std::vector<Node> nodes = NodesOf(layout, offsets[line]);
		std::size_t first = 0;
		double length = 0.0;
		for (std::size_t index = 0; index + 1 < nodes.size(); ++index)
		{
			const double next = LengthBetween(nodes[index], nodes[index + 1]);
			const bool isCut = index > first && nodes[index].Bound && std::find(cuts.begin(), cuts.end(), *nodes[index].Bound) != cuts.end();
			if (isCut || length + next > LongestTrack)
			{
				tracks.push_back(TrackOf(nodes, first, index, number));
				first = index;
				length = 0.0;
			}
			length += next;
		}
		tracks.push_back(TrackOf(nodes, first, nodes.size() - 1, number));
	}
	return tracks;
}

std::variant<Plan, Locked> MakeRail(const RoadLayout& layout, const RailRequest& request, const Catalog& catalog, std::optional<double> sinceSignal, bool isFork)
{
	auto made = AlsoNeeds({Part::RailTrack}, catalog, MakeRoad(layout, BedOf(request), catalog));
	if (Plan* plan = std::get_if<Plan>(&made))
	{
		SignalBounds signals;
		if (request.Double && request.SignalTiles > 0)
		{
			for (const Part kind : {Part::PathSignal, Part::RailSignal})
			{
				const bool isUsed = kind == Part::RailSignal || isFork;
				plan->SignalLocked = isUsed && !catalog.Unlocked[SlotOf(0, kind)] ? std::optional(kind) : plan->SignalLocked;
			}
			if (!plan->SignalLocked)
			{
				signals = isFork ? PlaceForkSignals(layout, request.SignalTiles) : PlaceSignals(layout, plan->DesignLocked ? 0 : request.Design, request.SignalTiles, sinceSignal);
				plan->SignalTooShort = isFork && signals.At.empty();
				plan->SignalBlocked = signals.Blocked;
			}
		}
		if (request.Raised && !isFork)
		{
			AddTrackBed(*plan, layout, RailGeometry::OffsetsOf(layout), catalog);
		}
		plan->Tracks = RailTracks(layout, signals.At);
		plan->Signals = SignalPosts(layout, plan->Tracks, signals.At);
		if (isFork && !signals.At.empty())
		{
			EncloseFork(layout, plan->Signals);
		}
	}
	return made;
}

RoadLayout LoopLayout()
{
	using namespace RailGeometry;
	return {LoopWidth, RoadSlices(LoopSlices * TileMeters, 0.0, LoopWidth), std::vector<std::int32_t>(LoopSlices + 1)};
}

std::vector<RailTrack> LoopTracks()
{
	using namespace RailGeometry;
	// 벌어지는 굽이와 크게 도는 굽이는 두 중심을 잇는 선 위에서 만난다.
	const double spread = std::acos((TrackOffset + LoopRadius) / (2.0 * LoopRadius));
	std::vector<Node> nodes(1);
	nodes.front().At = {0.0, LoopWidth * TileMeters / 2.0 + TrackOffset, 0.0};
	nodes.front().Along = {1.0, 0.0, 0.0};
	double heading = 0.0;
	AddArc(nodes, heading, spread, 2);
	AddArc(nodes, heading, -std::numbers::pi / 2.0 - spread, 4);
	const std::size_t farthest = nodes.size() - 1;
	AddArc(nodes, heading, -std::numbers::pi / 2.0 - spread, 4);
	AddArc(nodes, heading, spread, 2);
	return {TrackOf(nodes, 0, farthest, 0), TrackOf(nodes, farthest, nodes.size() - 1, 0)};
}

std::variant<Plan, Locked> MakeLoop(const RailRequest& request, const Catalog& catalog)
{
	auto made = AlsoNeeds({Part::RailTrack}, catalog, MakeRoad(LoopLayout(), {RailGeometry::LoopWidth, false, request.Asphalt, false}, catalog));
	if (Plan* plan = std::get_if<Plan>(&made))
	{
		plan->Tracks = LoopTracks();
	}
	return made;
}
}
