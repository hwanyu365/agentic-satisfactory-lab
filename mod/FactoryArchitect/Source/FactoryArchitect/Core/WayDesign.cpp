#include "WayDesign.h"
#include "RoadDeck.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>
#include <utility>

namespace FactoryArchitect
{
namespace WayGeometry
{
// 이어 지을 길에 닿지 않게 양 끝에서 띄운다.
constexpr double MouthInset = 0.8;
constexpr double SideInset = 0.5;
constexpr double RoofMeters = 8.0;
constexpr std::size_t GlassStyle = 2;
constexpr std::int32_t LampTiles = 4;

// 전력 연결구는 등이 뻗은 쪽의 반대편에 있다.
Vector LampPort(const Placement& lamp)
{
	constexpr double Reach = 1.73;
	constexpr double Up = 9.49;
	const double turn = lamp.Turn * std::numbers::pi / 180.0;
	const double x = lamp.Facing == Direction::Back ? -Reach : lamp.Facing == Direction::Front ? Reach : 0.0;
	const double y = lamp.Facing == Direction::Right ? -Reach : lamp.Facing == Direction::Left ? Reach : 0.0;
	return {lamp.Position.X + x * std::cos(turn) - y * std::sin(turn), lamp.Position.Y + x * std::sin(turn) + y * std::cos(turn), lamp.Position.Z + Up};
}

double Mouth(const WayRun& run, double along) { return std::clamp(along, MouthInset, run.Meters() - MouthInset); }

double EdgeOf(const WayRun& run) { return run.Half() - SideInset; }

constexpr double InnerInset = 0.6;

struct Corners
{
	explicit Corners(const WayTurn& turn) : Turn(turn), Edge(turn.Half - SideInset), Inner(turn.Half - InnerInset) {}

	Vector Outside(double up) const { return Turn.At(Edge, -Edge, up); }
	Vector Inside(double up) const { return Turn.At(-Inner, Inner, up); }

	// 바깥쪽 두 변을 모서리에서 meters 만큼 떨어진 자리. 첫 변은 들어온 구간에, 둘째 변은 나가는 구간에 이어진다.
	Vector Beside(bool isFirst, double meters, double up) const
	{
		const double from = std::min(meters, 2.0 * Turn.Half - MouthInset - SideInset);
		return isFirst ? Turn.At(Edge - from, -Edge, up) : Turn.At(Edge, from - Edge, up);
	}

	const WayTurn& Turn;
	double Edge;
	double Inner;
};

constexpr std::array<Direction, 4> LeftOf = {Direction::Right, Direction::Left, Direction::Front, Direction::Back};
constexpr std::array<Direction, 4> BackOf = {Direction::Back, Direction::Front, Direction::Right, Direction::Left};

void TurnLamps(const WayTurn& turn, WayFrame& frame)
{
	const Corners corners(turn);
	const Direction left = LeftOf[static_cast<std::size_t>(turn.In)];
	const Direction right = BackOf[static_cast<std::size_t>(left)];
	const bool isRightInside = turn.Out == right;
	frame.Placements.push_back({Part::StreetLight, isRightInside ? corners.Inside(0.0) : corners.Outside(0.0), left});
	if (turn.Half * 2.0 == MaxRoadWidth * TileMeters)
	{
		frame.Placements.push_back({Part::StreetLight, isRightInside ? corners.Outside(0.0) : corners.Inside(0.0), right});
	}
}

void RaiseLamps(const WayRun& run, WayFrame& frame)
{
	const std::int32_t count = std::max(1, static_cast<std::int32_t>(std::lround(static_cast<double>(run.Tiles) / LampTiles)));
	const double spacing = LampTiles * TileMeters;
	const double start = (run.Meters() - (count - 1) * spacing) / 2.0;
	const bool isWide = run.Layout->WidthTiles == MaxRoadWidth;
	const Direction left = LeftOf[static_cast<std::size_t>(run.Travel())];
	for (std::int32_t lamp = 0; lamp < count; ++lamp)
	{
		const double along = start + lamp * spacing;
		frame.Placements.push_back({Part::StreetLight, run.At(along, EdgeOf(run), 0.0), left});
		if (isWide)
		{
			frame.Placements.push_back({Part::StreetLight, run.At(along, -EdgeOf(run), 0.0), BackOf[static_cast<std::size_t>(left)]});
		}
	}
}

void ArcLamps(const RoadLayout& layout, const DeckArc& arc, WayFrame& frame)
{
	constexpr double Middle = 45.0;
	const double edge = layout.WidthTiles * TileMeters / 2.0 - SideInset;
	const Direction left = LeftOf[static_cast<std::size_t>(arc.In)];
	const auto add = [&](double across, Direction facing) {
		Placement& lamp = frame.Placements.emplace_back(Placement{Part::StreetLight, arc.At(Middle, across), facing});
		lamp.Turn = arc.Sign * Middle;
	};
	add(edge, left);
	if (layout.WidthTiles == MaxRoadWidth)
	{
		add(-edge, BackOf[static_cast<std::size_t>(left)]);
	}
}

// 오른쪽 줄을 끝까지 따라간 뒤 왼쪽 줄로 돌아온다 → 등마다 전력선이 둘을 넘지 않는다.
void WireLamps(const RoadLayout& layout, WayFrame& frame)
{
	std::vector<std::size_t> lamps;
	for (std::size_t index = 0; index < frame.Placements.size(); ++index)
	{
		if (frame.Placements[index].Kind == Part::StreetLight)
		{
			lamps.push_back(index);
		}
	}
	std::vector<std::size_t> order;
	const std::size_t sides = layout.WidthTiles == MaxRoadWidth ? 2 : 1;
	for (std::size_t lamp = 0; lamp < lamps.size(); lamp += sides)
	{
		order.push_back(lamps[lamp]);
	}
	for (std::size_t lamp = lamps.size(); sides == 2 && lamp > 0; lamp -= 2)
	{
		order.push_back(lamps[lamp - 1]);
	}
	for (std::size_t index = 0; index + 1 < order.size(); ++index)
	{
		frame.Wires.push_back({order[index], order[index + 1]});
	}
}

void RaiseGlass(const WayRun& run, WayFrame& frame)
{
	const double edge = EdgeOf(run);
	for (std::int32_t tile = 0; tile < run.Tiles; ++tile)
	{
		const std::size_t slice = run.First + static_cast<std::size_t>(tile);
		const double along = (tile + 0.5) * TileMeters;
		const std::int32_t rise = run.Layout->Levels[slice + 1] - run.Layout->Levels[slice];
		constexpr std::array<Part, 3> Roofs = {Part::FlatRoof, Part::GentleRoof, Part::SlopedRoof};
		const Direction high = rise < 0 ? BackOf[static_cast<std::size_t>(run.Travel())] : run.Travel();
		for (std::int32_t across = 0; across < run.Layout->WidthTiles; ++across)
		{
			frame.Placements.push_back({Roofs[static_cast<std::size_t>(std::abs(rise))], run.At(along, (across + 0.5) * TileMeters - run.Half(), RoofMeters), high, {}, GlassStyle});
		}
		frame.Beams.push_back({Part::Beam, run.At(along, -edge, 0.0), run.At(along, -edge, RoofMeters)});
		frame.Beams.push_back({Part::Beam, run.At(along, edge, 0.0), run.At(along, edge, RoofMeters)});
		frame.Beams.push_back({Part::Beam, run.At(along, -edge, RoofMeters), run.At(along, edge, RoofMeters)});
	}
}

void TurnGlass(const WayTurn& turn, WayFrame& frame)
{
	for (double ahead = TileMeters / 2.0 - turn.Half; ahead < turn.Half; ahead += TileMeters)
	{
		for (double aside = TileMeters / 2.0 - turn.Half; aside < turn.Half; aside += TileMeters)
		{
			frame.Placements.push_back({Part::FlatRoof, turn.At(ahead, aside, RoofMeters), Direction::Back, {}, GlassStyle});
		}
	}
	const Corners corners(turn);
	frame.Beams.push_back({Part::Beam, corners.Outside(0.0), corners.Outside(RoofMeters)});
	frame.Beams.push_back({Part::Beam, corners.Inside(0.0), corners.Inside(RoofMeters)});
	frame.Beams.push_back({Part::Beam, corners.Inside(RoofMeters), corners.Outside(RoofMeters)});
}

// 크게 돌아 나가는 트럭이 바깥쪽 변에 닿으므로 네 귀퉁이에만 기둥을 세우고 위에서 잇는다.
void TurnTruss(const WayTurn& turn, WayFrame& frame)
{
	constexpr double KneeMeters = 2.5;
	const Corners corners(turn);
	const double side = 2.0 * turn.Half;
	const std::array<std::function<Vector(double)>, 4> posts = {
		[&](double up) { return corners.Beside(true, side, up); },
		[&](double up) { return corners.Outside(up); },
		[&](double up) { return corners.Beside(false, side, up); },
		[&](double up) { return corners.Inside(up); },
	};
	for (std::size_t post = 0; post < posts.size(); ++post)
	{
		const Vector top = posts[post](RoofMeters);
		const Vector next = posts[(post + 1) % posts.size()](RoofMeters);
		frame.Beams.push_back({Part::Beam, posts[post](0.0), top});
		frame.Beams.push_back({Part::Beam, top, next});
	}
	const Vector corner = corners.Outside(RoofMeters - KneeMeters);
	for (const bool isFirst : {true, false})
	{
		frame.Beams.push_back({Part::Beam, corner, corners.Beside(isFirst, KneeMeters, RoofMeters)});
	}
	frame.Beams.push_back({Part::Beam, corners.Inside(RoofMeters), corners.Outside(RoofMeters)});
	frame.Beams.push_back({Part::Beam, corners.Beside(true, side, RoofMeters), corners.Beside(false, side, RoofMeters)});
}

// 바깥쪽 두 변에 문처럼 선다. 기차가 굽어 지나는 높이까지 곧게 선 뒤 휜다.
void TurnArch(const WayTurn& turn, WayFrame& frame)
{
	constexpr std::int32_t Pieces = 8;
	constexpr double LegMeters = 7.5;
	constexpr double Rise = 3.0;
	const Corners corners(turn);
	const double side = 2.0 * turn.Half;
	frame.Beams.push_back({Part::ConcreteBeam, corners.Outside(0.0), corners.Outside(LegMeters)});
	for (const bool isFirst : {true, false})
	{
		const Vector far = corners.Beside(isFirst, side, LegMeters);
		const auto joint = [&](std::int32_t piece) {
			const double angle = std::numbers::pi * piece / Pieces;
			const double share = (1.0 - std::cos(angle)) / 2.0;
			const Vector near = corners.Outside(LegMeters);
			return Vector{std::lerp(near.X, far.X, share), std::lerp(near.Y, far.Y, share), far.Z + Rise * std::sin(angle)};
		};
		frame.Beams.push_back({Part::ConcreteBeam, corners.Beside(isFirst, side, 0.0), far});
		for (std::int32_t piece = 0; piece < Pieces; ++piece)
		{
			frame.Beams.push_back({Part::ConcreteBeam, joint(piece), joint(piece + 1)});
		}
	}
}

constexpr double TowerMeters = 28.0;
constexpr double LowestCable = 14.0;

void TurnCables(const WayTurn& turn, WayFrame& frame)
{
	const Corners corners(turn);
	frame.Beams.push_back({Part::ConcreteBeam, corners.Outside(0.0), corners.Outside(TowerMeters)});
	for (const bool isFirst : {true, false})
	{
		frame.Beams.push_back({Part::ConcreteBeam, corners.Beside(isFirst, 2.0 * turn.Half, 0.0), corners.Beside(isFirst, 2.0 * turn.Half, RoofMeters)});
	}
	const std::int32_t cables = static_cast<std::int32_t>(std::lround(2.0 * turn.Half / TileMeters));
	for (std::int32_t cable = 1; cable <= cables; ++cable)
	{
		const Vector from = corners.Outside(LowestCable + (TowerMeters - 1.0 - LowestCable) * cable / cables);
		for (const bool isFirst : {true, false})
		{
			frame.Beams.push_back({Part::CableBeam, from, corners.Beside(isFirst, 2.0 * turn.Half, RoofMeters)});
		}
	}
}

void RaiseTruss(const WayRun& run, WayFrame& frame)
{
	const double edge = EdgeOf(run);
	for (const double side : {-edge, edge})
	{
		const auto low = [&](std::int32_t joint) { return run.At(Mouth(run, joint * TileMeters), side, 0.0); };
		const auto high = [&](std::int32_t joint) { return run.At(joint * TileMeters, side, RoofMeters); };
		// 굽이에 닿은 끝의 빗재는 크게 돌아 나온 트럭이 타고 오른다.
		const auto finish = [&](bool joins, std::int32_t end, std::int32_t next, double beyond) {
			Vector from = low(end);
			if (joins)
			{
				from = run.At(end * TileMeters + beyond, side, 0.0);
				from.Z = high(end).Z;
			}
			frame.Beams.push_back({Part::Beam, from, high(next)});
		};
		finish(run.JoinsBefore, 0, 1, -MouthInset);
		finish(run.JoinsAfter, run.Tiles, run.Tiles - 1, MouthInset);
		for (std::int32_t joint = 1; joint < run.Tiles; ++joint)
		{
			frame.Beams.push_back({Part::Beam, low(joint), high(joint)});
			if (joint + 1 < run.Tiles)
			{
				frame.Beams.push_back({Part::Beam, high(joint), high(joint + 1)});
				frame.Beams.push_back(joint % 2 == 1 ? BeamLine{Part::Beam, high(joint), low(joint + 1)} : BeamLine{Part::Beam, low(joint), high(joint + 1)});
			}
		}
	}
	for (std::int32_t joint = 1; joint < run.Tiles; ++joint)
	{
		frame.Beams.push_back({Part::Beam, run.At(joint * TileMeters, -edge, RoofMeters), run.At(joint * TileMeters, edge, RoofMeters)});
	}
}

void RaiseArches(const WayRun& run, WayFrame& frame)
{
	constexpr double SpanTiles = 8.0;
	constexpr double LowestCrown = 8.5;
	constexpr double HighestCrown = 14.0;
	constexpr double LowestBrace = 7.6;
	constexpr std::int32_t BraceEvery = 4;
	const std::int32_t spans = std::max(1, static_cast<std::int32_t>(std::lround(run.Tiles / SpanTiles)));
	const double length = run.Meters() / spans;
	const std::int32_t half = static_cast<std::int32_t>(std::lround(length / TileMeters));
	const double crown = std::clamp(length / 4.0, LowestCrown, HighestCrown);
	const double edge = EdgeOf(run);
	for (std::int32_t span = 0; span < spans; ++span)
	{
		const double start = Mouth(run, span * length);
		const double end = Mouth(run, (span + 1) * length);
		const auto along = [&](std::int32_t piece) { return std::lerp(start, end, piece / (2.0 * half)); };
		const auto height = [&](std::int32_t piece) { return crown * piece * (2 * half - piece) / (half * half); };
		for (const double side : {-edge, edge})
		{
			for (std::int32_t piece = 0; piece < 2 * half; ++piece)
			{
				frame.Beams.push_back({Part::ConcreteBeam, run.At(along(piece), side, height(piece)), run.At(along(piece + 1), side, height(piece + 1))});
			}
			for (std::int32_t piece = 2; piece < 2 * half; piece += 2)
			{
				frame.Beams.push_back({Part::CableBeam, run.At(along(piece), side, height(piece)), run.At(along(piece), side, 0.0)});
			}
		}
		for (std::int32_t piece = half % BraceEvery; piece < 2 * half; piece += BraceEvery)
		{
			if (height(piece) >= LowestBrace)
			{
				frame.Beams.push_back({Part::ConcreteBeam, run.At(along(piece), -edge, height(piece)), run.At(along(piece), edge, height(piece))});
			}
		}
	}
}

void RaiseCables(const WayRun& run, WayFrame& frame)
{
	constexpr double LowTie = 9.0;
	constexpr double SpanTiles = 12.0;
	const std::int32_t towers = std::max(1, static_cast<std::int32_t>(std::lround(run.Tiles / SpanTiles)));
	const double share = run.Meters() / towers;
	const double edge = EdgeOf(run);
	for (std::int32_t tower = 0; tower < towers; ++tower)
	{
		const double middle = (tower + 0.5) * share;
		const std::int32_t cables = static_cast<std::int32_t>(std::floor((share / 2.0 - MouthInset) / TileMeters));
		for (const double side : {-edge, edge})
		{
			frame.Beams.push_back({Part::ConcreteBeam, run.At(middle, side, 0.0), run.At(middle, side, TowerMeters)});
			for (std::int32_t cable = 1; cable <= cables; ++cable)
			{
				const double top = LowestCable + (TowerMeters - 1.0 - LowestCable) * cable / cables;
				for (const double way : {-1.0, 1.0})
				{
					Vector from = run.At(middle, side, 0.0);
					from.Z += top;
					frame.Beams.push_back({Part::CableBeam, from, run.At(middle + way * cable * TileMeters, side, 0.0)});
				}
			}
		}
		for (const double up : {LowTie, TowerMeters})
		{
			frame.Beams.push_back({Part::ConcreteBeam, run.At(middle, -edge, up), run.At(middle, edge, up)});
		}
	}
}
}

using namespace WayGeometry;

double WayRun::Half() const { return Layout->WidthTiles * TileMeters / 2.0; }

Direction WayRun::Travel() const { return Layout->Slices[First].Travel; }

double WayRun::LevelAt(double along) const
{
	const std::int32_t tile = std::clamp(static_cast<std::int32_t>(std::floor(along / TileMeters)), 0, Tiles - 1);
	const std::size_t slice = First + static_cast<std::size_t>(tile);
	return std::lerp(static_cast<double>(Layout->Levels[slice]), static_cast<double>(Layout->Levels[slice + 1]), along / TileMeters - tile);
}

Vector WayRun::At(double along, double across, double up) const
{
	const RoadSlice& start = Layout->Slices[First];
	const double ahead = along - TileMeters / 2.0;
	const double z = LevelAt(along) + up;
	switch (start.Travel)
	{
	case Direction::Back: return {start.X + ahead, start.Y + across, z};
	case Direction::Front: return {start.X - ahead, start.Y - across, z};
	case Direction::Right: return {start.X - across, start.Y + ahead, z};
	default: return {start.X + across, start.Y - ahead, z};
	}
}

const std::vector<WayDesign>& WayDesigns()
{
	static const std::vector<WayDesign> designs = {
		{L"기본", L"바닥만"},
		{L"가로등 길", L"밤길을 밝힘", 11.0, 1, RaiseLamps, TurnLamps},
		{L"유리 지붕 길", L"덮인 통로", 9.0, 1, RaiseGlass, TurnGlass},
		{L"트러스 다리", L"강철 뼈대", 9.0, 3, RaiseTruss, TurnTruss},
		{L"아치 길", L"바닥을 매단 아치교", 16.0, 3, RaiseArches, TurnArch},
		{L"사장교", L"높은 주탑과 케이블", 29.0, 5, RaiseCables, TurnCables},
	};
	return designs;
}

std::vector<WayRun> RunsOf(const RoadLayout& layout)
{
	if (const std::optional<DeckArc> arc = ArcOf(layout))
	{
		return {{&layout, 0, static_cast<std::int32_t>(arc->First)}, {&layout, arc->End, static_cast<std::int32_t>(layout.Slices.size() - arc->End)}};
	}
	const std::size_t total = layout.Slices.size();
	std::size_t bend = 1;
	while (bend < total && layout.Slices[bend].Travel == layout.Slices[0].Travel)
	{
		++bend;
	}
	const std::size_t corner = bend < total ? std::min(bend, static_cast<std::size_t>(layout.WidthTiles)) : 0;
	std::vector<WayRun> runs;
	for (const auto& [first, end] : {std::pair{std::size_t{0}, bend - corner}, std::pair{bend, total}})
	{
		if (first < end)
		{
			runs.push_back({&layout, first, static_cast<std::int32_t>(end - first)});
		}
	}
	return runs;
}

Vector WayTurn::At(double ahead, double aside, double up) const
{
	const auto step = [](Direction way) -> std::pair<double, double> {
		switch (way)
		{
		case Direction::Back: return {1.0, 0.0};
		case Direction::Front: return {-1.0, 0.0};
		case Direction::Right: return {0.0, 1.0};
		default: return {0.0, -1.0};
		}
	};
	const auto [inX, inY] = step(In);
	const auto [outX, outY] = step(Out);
	return {Center.X + inX * ahead + outX * aside, Center.Y + inY * ahead + outY * aside, Center.Z + up};
}

std::optional<WayTurn> BendOf(const RoadLayout& layout)
{
	const std::vector<RoadSlice>& slices = layout.Slices;
	const std::size_t width = static_cast<std::size_t>(layout.WidthTiles);
	const auto after = std::find_if(slices.begin(), slices.end(), [&](const RoadSlice& slice) { return slice.Travel != slices.front().Travel; });
	const std::size_t bend = static_cast<std::size_t>(after - slices.begin());
	if (after == slices.end() || bend < width || layout.Round)
	{
		return {};
	}
	const RoadSlice& first = slices[bend - width];
	const RoadSlice& last = slices[bend - 1];
	return WayTurn{{(first.X + last.X) / 2.0, (first.Y + last.Y) / 2.0, static_cast<double>(layout.Levels[bend])}, layout.WidthTiles * TileMeters / 2.0, first.Travel, after->Travel};
}

WayFrame FrameOf(const RoadLayout& layout, std::size_t design)
{
	WayFrame frame;
	if (design >= WayDesigns().size() || WayDesigns()[design].Raise == nullptr)
	{
		return frame;
	}
	const WayDesign& chosen = WayDesigns()[design];
	std::vector<WayRun> runs = RunsOf(layout);
	const std::optional<DeckArc> arc = chosen.Raise == RaiseLamps ? ArcOf(layout) : std::nullopt;
	const auto stands = [&](const WayRun& run) { return run.Tiles >= chosen.MinTiles; };
	const std::optional<WayTurn> turn = std::all_of(runs.begin(), runs.end(), stands) ? BendOf(layout) : std::nullopt;
	for (WayRun& run : runs)
	{
		run.JoinsBefore = turn && run.First > 0;
		run.JoinsAfter = turn && run.First == 0;
	}
	// 가로등의 전력선이 길을 따라가도록 지나는 순서대로 세운다.
	for (const WayRun& run : runs)
	{
		if (turn && (run.First > 0 || runs.size() == 1))
		{
			chosen.Turn(*turn, frame);
		}
		if (arc && run.First > 0)
		{
			ArcLamps(layout, *arc, frame);
		}
		if (stands(run))
		{
			chosen.Raise(run, frame);
		}
	}
	frame.Beams = SplitBeams(frame.Beams);
	WireLamps(layout, frame);
	return frame;
}

void AddDesign(Plan& plan, const RoadLayout& layout, std::size_t design, const Catalog& catalog)
{
	if (design == 0 || design >= WayDesigns().size())
	{
		return;
	}
	const WayFrame frame = FrameOf(layout, design);
	const auto lack = [&](std::size_t style, Part kind) {
		if (!plan.DesignLocked && !catalog.Unlocked[SlotOf(style, kind)])
		{
			plan.DesignLocked = SlotOf(style, kind);
		}
	};
	std::for_each(frame.Placements.begin(), frame.Placements.end(), [&](const Placement& one) { lack(one.Style, one.Kind); });
	std::for_each(frame.Beams.begin(), frame.Beams.end(), [&](const BeamLine& one) { lack(0, one.Kind); });
	if (!frame.Wires.empty())
	{
		lack(0, Part::PowerLine);
	}
	plan.DesignTooShort = frame.Placements.empty() && frame.Beams.empty();
	if (plan.DesignLocked)
	{
		return;
	}
	const std::size_t first = plan.Placements.size();
	plan.Placements.insert(plan.Placements.end(), frame.Placements.begin(), frame.Placements.end());
	plan.Beams = frame.Beams;
	for (const auto& [from, to] : frame.Wires)
	{
		const auto end = [&](std::size_t lamp) { return Endpoint{first + lamp, LampPort(frame.Placements[lamp])}; };
		plan.LightWires.push_back({Part::PowerLine, end(from), end(to)});
	}
}
}
