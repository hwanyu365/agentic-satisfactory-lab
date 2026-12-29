#include "RoadDeck.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace FactoryArchitect
{
namespace DeckGeometry
{
// 빔은 굵기가 1 m 다. 바닥에 묻어 윗면만 조금 드러낸다.
constexpr double LineSink = 0.48;
constexpr double LineInset = 1.4;
constexpr double TrimSink = 0.52;
constexpr double TrimInset = 0.25;
// 8 m 토대의 모서리는 좁은 굽이의 바깥쪽 테두리 밖까지 나온다.
constexpr double CornerCover = 0.3;
constexpr double DashMeters = 4.0;
constexpr double DashStart = 2.0;
constexpr double SideLane = 4.0;
constexpr double GirderSink = 1.5;
constexpr double GirderInset = 1.5;
constexpr double BallastReach = 2.8;
constexpr double BallastSink = 0.25;
constexpr double StepReach = 3.7;
constexpr double StepSink = 0.38;
constexpr double CurbSink = 0.1;
constexpr double LongestBeam = 32.0;
constexpr double HalfBeam = 0.5;
constexpr double FenceMeters = 4.0;
constexpr double FenceInset = 0.3;
// 같은 높이로 겹친 면은 깜빡인다.
constexpr double OverlapSink = 0.01;

double DegreesOf(Direction way)
{
	switch (way)
	{
	case Direction::Back: return 0.0;
	case Direction::Right: return 90.0;
	case Direction::Front: return 180.0;
	default: return 270.0;
	}
}

double ToRadians(double degrees) { return degrees * std::numbers::pi / 180.0; }

Vector RightAt(double degrees) { return {-std::sin(ToRadians(degrees)), std::cos(ToRadians(degrees)), 0.0}; }

Vector Beyond(const Vector& at, const Vector& way, double meters) { return {at.X + way.X * meters, at.Y + way.Y * meters, at.Z + way.Z * meters}; }

Vector Aside(const DeckPoint& point, double across, double up)
{
	const Vector at = Beyond(point.At, point.Right, across);
	return {at.X, at.Y, at.Z + up};
}

// 굽이 바로 뒤의 조각. 굽지 않으면 조각의 수다.
std::size_t AfterBend(const RoadLayout& layout)
{
	const auto after = std::find_if(layout.Slices.begin(), layout.Slices.end(), [&](const RoadSlice& slice) { return slice.Travel != layout.Slices.front().Travel; });
	return static_cast<std::size_t>(after - layout.Slices.begin());
}

struct Segment
{
	Vector From;
	Vector To;
	bool Raised = false;
};

Vector WayOf(const Segment& one)
{
	const Vector way{one.To.X - one.From.X, one.To.Y - one.From.Y, one.To.Z - one.From.Z};
	const double meters = std::hypot(way.X, way.Y, way.Z);
	return {way.X / meters, way.Y / meters, way.Z / meters};
}

double Meters(const Vector& a, const Vector& b) { return std::hypot(a.X - b.X, a.Y - b.Y, a.Z - b.Z); }

std::vector<Segment> SegmentsAt(const std::vector<DeckPoint>& line, double across, double up)
{
	std::vector<Segment> segments;
	for (std::size_t index = 1; index < line.size(); ++index)
	{
		segments.push_back({Aside(line[index - 1], across, up), Aside(line[index], across, up), line[index].Raised});
	}
	return segments;
}

// 방향이 같은 토막은 한 빔으로 잇고, 꺾이는 자리는 바깥쪽이 벌어지지 않게 조금 겹친다.
void LayLine(std::vector<BeamLine>& beams, const std::vector<Segment>& segments, Part kind)
{
	std::vector<Segment> runs;
	for (const Segment& next : segments)
	{
		const bool joins = !runs.empty() && Meters(runs.back().To, next.From) < 1e-6 && Meters(WayOf(runs.back()), WayOf(next)) < 1e-6 && Meters(runs.back().From, next.To) <= LongestBeam + 1e-6;
		joins ? void(runs.back().To = next.To) : runs.push_back(next);
	}
	std::vector<double> kinks(runs.size() + 1, 0.0);
	for (std::size_t index = 1; index < runs.size(); ++index)
	{
		if (Meters(runs[index - 1].To, runs[index].From) < 1e-6)
		{
			const Vector before = WayOf(runs[index - 1]);
			const Vector after = WayOf(runs[index]);
			const double turned = std::abs(std::atan2(before.X * after.Y - before.Y * after.X, before.X * after.X + before.Y * after.Y));
			kinks[index] = HalfBeam * std::tan(turned / 2.0);
		}
	}
	for (std::size_t index = 0; index < runs.size(); ++index)
	{
		const Vector way = WayOf(runs[index]);
		beams.push_back({kind, Beyond(runs[index].From, way, -kinks[index]), Beyond(runs[index].To, way, kinks[index + 1])});
	}
}

void LayDashes(std::vector<BeamLine>& beams, const std::vector<Segment>& segments)
{
	constexpr double Period = DashMeters * 2.0;
	constexpr double Shortest = 0.3;
	double begin = 0.0;
	for (const Segment& one : segments)
	{
		const double end = begin + Meters(one.From, one.To);
		const Vector way = WayOf(one);
		for (double dash = std::floor((begin - DashStart) / Period) * Period + DashStart; dash < end; dash += Period)
		{
			const double from = std::max(dash, begin);
			const double to = std::min(dash + DashMeters, end);
			if (to - from > Shortest)
			{
				beams.push_back({Part::YellowLine, Beyond(one.From, way, from - begin), Beyond(one.From, way, to - begin)});
			}
		}
		begin = end;
	}
}

void LayGirders(std::vector<BeamLine>& beams, const std::vector<DeckPoint>& line, std::int32_t widthTiles)
{
	const double reach = widthTiles * TileMeters / 2.0 - GirderInset;
	for (std::int32_t girder = 0; girder <= widthTiles; ++girder)
	{
		std::vector<Segment> segments = SegmentsAt(line, std::lerp(-reach, reach, static_cast<double>(girder) / widthTiles), -GirderSink);
		std::erase_if(segments, [](const Segment& one) { return !one.Raised; });
		LayLine(beams, segments, Part::Girder);
	}
}

void AddUnlocked(Plan& plan, const std::vector<BeamLine>& beams, const Catalog& catalog)
{
	for (const BeamLine& beam : beams)
	{
		if (catalog.Unlocked[SlotOf(0, beam.Kind)])
		{
			plan.Beams.push_back(beam);
		}
		else if (!plan.DeckLocked)
		{
			plan.DeckLocked = beam.Kind;
		}
	}
}

bool AllRaised(const RoadLayout& layout, std::size_t first, std::size_t end)
{
	return end <= layout.Raised.size() && std::all_of(layout.Raised.begin() + static_cast<std::ptrdiff_t>(first), layout.Raised.begin() + static_cast<std::ptrdiff_t>(end), [](bool raised) { return raised; });
}
}

using namespace DeckGeometry;

Vector DeckArc::At(double turned, double across) const
{
	const Vector right = RightAt(DegreesOf(In) + Sign * turned);
	return Beyond(Pivot, right, across - Sign * Radius);
}

bool HasBend(const RoadLayout& layout) { return AfterBend(layout) < layout.Slices.size(); }

bool RoundCorner(RoadLayout& layout)
{
	constexpr std::size_t Straight = 2;
	const std::size_t after = AfterBend(layout);
	const std::size_t width = static_cast<std::size_t>(layout.WidthTiles);
	if (after >= layout.Slices.size() || after < width + Straight || after + Straight > layout.Slices.size())
	{
		return false;
	}
	for (std::size_t index = after - width - Straight; index < after + Straight; ++index)
	{
		layout.Slices[index].Flat = true;
	}
	layout.Round = true;
	return true;
}

std::optional<DeckArc> ArcOf(const RoadLayout& layout)
{
	if (!layout.Round)
	{
		return {};
	}
	const std::size_t after = AfterBend(layout);
	const double half = layout.WidthTiles * TileMeters / 2.0;
	DeckArc arc;
	arc.First = after - static_cast<std::size_t>(layout.WidthTiles) - 1;
	arc.End = after + 1;
	arc.Radius = half + TileMeters;
	const RoadSlice& start = layout.Slices[arc.First];
	arc.In = start.Travel;
	arc.Sign = layout.Slices[after].Travel == Direction::Right ? 1.0 : -1.0;
	const Vector right = RightAt(DegreesOf(arc.In));
	const Vector ahead{right.Y, -right.X, 0.0};
	arc.Pivot = Beyond(Beyond({start.X, start.Y, static_cast<double>(layout.Levels[arc.First])}, ahead, -TileMeters / 2.0), right, arc.Sign * arc.Radius);
	const double widest = std::asin(TileMeters / 2.0 / (arc.Radius + half));
	const std::int32_t least = static_cast<std::int32_t>(std::ceil(std::numbers::pi / 4.0 / widest));
	// 양 끝의 칸이 모두 곧은 칸보다 낮도록 홀수로 나눈다.
	arc.Pieces = least + 1 - least % 2;
	return arc;
}

std::optional<RoadSlice> InnerCorner(const RoadLayout& layout)
{
	const std::optional<DeckArc> arc = ArcOf(layout);
	if (!arc)
	{
		return {};
	}
	const RoadSlice& first = layout.Slices[arc->First];
	const RoadSlice& last = layout.Slices[arc->End - 1];
	return RoadSlice{first.X, last.Y, first.Travel, true};
}

std::vector<DeckPoint> DeckLine(const RoadLayout& layout)
{
	const std::optional<DeckArc> arc = ArcOf(layout);
	const std::size_t after = AfterBend(layout);
	const std::size_t corner = after < layout.Slices.size() ? after - static_cast<std::size_t>(layout.WidthTiles) : after;
	std::vector<DeckPoint> line;
	const auto add = [&](std::size_t slice, double ahead, std::size_t level, bool raised) {
		const RoadSlice& at = layout.Slices[slice];
		const Vector right = RightAt(DegreesOf(at.Travel));
		line.push_back({{at.X + right.Y * ahead, at.Y - right.X * ahead, static_cast<double>(layout.Levels[level])}, right, raised});
	};
	add(0, -TileMeters / 2.0, 0, false);
	for (std::size_t slice = 0; slice < layout.Slices.size(); ++slice)
	{
		if (arc && slice == arc->First)
		{
			const bool raised = AllRaised(layout, arc->First, arc->End);
			for (std::int32_t piece = 1; piece <= arc->Pieces; ++piece)
			{
				const double turned = 90.0 * piece / arc->Pieces;
				line.push_back({arc->At(turned, 0.0), RightAt(DegreesOf(arc->In) + arc->Sign * turned), raised});
			}
			slice = arc->End - 1;
		}
		else if (!arc && slice == corner && after < layout.Slices.size())
		{
			const bool raised = AllRaised(layout, corner, after);
			const RoadSlice& first = layout.Slices[corner];
			const RoadSlice& last = layout.Slices[after - 1];
			const RoadSlice& next = layout.Slices[after];
			const Vector in = RightAt(DegreesOf(first.Travel));
			const Vector out = RightAt(DegreesOf(next.Travel));
			const double level = layout.Levels[after];
			line.push_back({{(first.X + last.X) / 2.0, (first.Y + last.Y) / 2.0, level}, {in.X + out.X, in.Y + out.Y, 0.0}, raised});
			add(after, -TileMeters / 2.0, after, raised);
			slice = after - 1;
		}
		else
		{
			add(slice, TileMeters / 2.0, slice + 1, AllRaised(layout, slice, slice + 1));
		}
	}
	return line;
}

std::vector<Placement> PaveArc(const RoadLayout& layout, Part floor)
{
	std::vector<Placement> tiles;
	const std::optional<DeckArc> arc = ArcOf(layout);
	if (!arc)
	{
		return tiles;
	}
	const double step = 90.0 / arc->Pieces;
	const double outer = (arc->Radius + layout.WidthTiles * TileMeters / 2.0) * std::cos(ToRadians(step / 2.0));
	for (std::int32_t piece = 0; piece < arc->Pieces; ++piece)
	{
		const double turned = (piece + 0.5) * step;
		for (std::int32_t lane = 0; lane < layout.WidthTiles; ++lane)
		{
			Placement& tile = tiles.emplace_back(Placement{floor, arc->At(turned, arc->Sign * (arc->Radius - outer + (lane + 0.5) * TileMeters)), arc->In});
			tile.Position.Z -= piece % 2 == 0 ? OverlapSink : 0.0;
			tile.Turn = arc->Sign * turned;
		}
	}
	return tiles;
}

std::vector<Placement> ArcBarriers(const RoadLayout& layout)
{
	std::vector<Placement> fences;
	const std::optional<DeckArc> arc = ArcOf(layout);
	if (!arc)
	{
		return fences;
	}
	const Direction right = arc->In == Direction::Back ? Direction::Right : arc->In == Direction::Right ? Direction::Front : arc->In == Direction::Front ? Direction::Left : Direction::Back;
	const Direction left = right == Direction::Right ? Direction::Left : right == Direction::Left ? Direction::Right : right == Direction::Front ? Direction::Back : Direction::Front;
	for (const double side : {-1.0, 1.0})
	{
		const double across = side * (layout.WidthTiles * TileMeters / 2.0 - FenceInset);
		const double radius = std::abs(arc->Sign * arc->Radius - across);
		const std::int32_t count = static_cast<std::int32_t>(std::ceil(std::numbers::pi / 4.0 / std::asin(FenceMeters / 2.0 / radius)));
		for (std::int32_t fence = 0; fence < count; ++fence)
		{
			const double turned = (fence + 0.5) * 90.0 / count;
			// 두 끝이 호 위에 놓이게 가운데를 안으로 당긴다.
			const double pulled = radius * (1.0 - std::cos(std::numbers::pi / 4.0 / count));
			Placement& one = fences.emplace_back(Placement{Part::Barrier, arc->At(turned, across + arc->Sign * pulled), side > 0.0 ? right : left});
			one.Turn = arc->Sign * turned;
		}
	}
	return fences;
}

std::vector<BeamLine> DeckBeams(const RoadLayout& layout)
{
	const std::vector<DeckPoint> line = DeckLine(layout);
	const double edge = layout.WidthTiles * TileMeters / 2.0;
	std::vector<BeamLine> beams;
	for (const double side : {-1.0, 1.0})
	{
		LayLine(beams, SegmentsAt(line, side * (edge - LineInset), -LineSink), Part::WhiteLine);
		LayLine(beams, SegmentsAt(line, side * (edge - TrimInset), -TrimSink), Part::YellowLine);
	}
	if (const std::optional<DeckArc> arc = ArcOf(layout); arc && layout.WidthTiles == 1)
	{
		const double trim = -arc->Sign * (edge - TrimInset);
		std::vector<Segment> cover;
		for (std::int32_t piece = 0; piece < arc->Pieces; ++piece)
		{
			const auto at = [&](std::int32_t joint) {
				const bool isEnd = joint == 0 || joint == arc->Pieces;
				Vector spot = arc->At(90.0 * joint / arc->Pieces, trim - (isEnd ? 0.0 : arc->Sign * CornerCover));
				spot.Z -= TrimSink + OverlapSink;
				return spot;
			};
			cover.push_back({at(piece), at(piece + 1)});
		}
		LayLine(beams, cover, Part::YellowLine);
	}
	for (std::int32_t lane = 1; lane < layout.WidthTiles; ++lane)
	{
		LayDashes(beams, SegmentsAt(line, (lane - layout.WidthTiles / 2.0) * SideLane * 2.0, -LineSink));
	}
	LayGirders(beams, line, layout.WidthTiles);
	return beams;
}

std::vector<BeamLine> TrackBedBeams(const RoadLayout& layout, const std::vector<double>& offsets)
{
	// 선로는 바닥이 직각으로 꺾여도 둥글게 돈다.
	RoadLayout bent = layout;
	bent.Round = HasBend(layout);
	const std::vector<DeckPoint> way = DeckLine(bent);
	std::vector<BeamLine> beams;
	const auto lay = [&](double across, double sink) {
		LayLine(beams, SegmentsAt(way, across, -sink), Part::Kerb);
	};
	for (const double offset : offsets)
	{
		for (const double side : {-1.0, 1.0})
		{
			lay(offset + side * BallastReach, BallastSink);
			// 두 선로 사이는 배수로로 비운다.
			if (offset * side >= 0.0)
			{
				lay(offset + side * StepReach, StepSink);
			}
		}
	}
	const std::vector<DeckPoint> line = DeckLine(layout);
	const double edge = layout.WidthTiles * TileMeters / 2.0 - TrimInset;
	for (const double side : {-1.0, 1.0})
	{
		LayLine(beams, SegmentsAt(line, side * edge, -CurbSink), Part::Kerb);
	}
	LayGirders(beams, line, layout.WidthTiles);
	return beams;
}

void AddDeck(Plan& plan, const RoadLayout& layout, const Catalog& catalog) { AddUnlocked(plan, DeckBeams(layout), catalog); }

void AddTrackBed(Plan& plan, const RoadLayout& layout, const std::vector<double>& offsets, const Catalog& catalog) { AddUnlocked(plan, TrackBedBeams(layout, offsets), catalog); }
}
