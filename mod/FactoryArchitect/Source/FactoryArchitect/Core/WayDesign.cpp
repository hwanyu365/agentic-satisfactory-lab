#include "WayDesign.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace FactoryArchitect
{
namespace WayGeometry
{
// 이어 지을 길에 닿지 않게 양 끝에서 띄운다.
constexpr double MouthInset = 0.8;
constexpr double SideInset = 0.9;
constexpr double RoofMeters = 8.0;
constexpr std::size_t GlassStyle = 2;
constexpr std::int32_t LampTiles = 4;
// 게임이 빔 하나에 허락하는 길이.
constexpr double MaxBeamMeters = 40.0;

// 전력 연결구는 등이 뻗은 쪽의 반대편에 있다.
Vector LampPort(const Placement& lamp)
{
	constexpr double Reach = 1.73;
	constexpr double Up = 9.49;
	Vector at = lamp.Position;
	(lamp.Facing == Direction::Back || lamp.Facing == Direction::Front ? at.X : at.Y) += lamp.Facing == Direction::Back || lamp.Facing == Direction::Right ? -Reach : Reach;
	at.Z += Up;
	return at;
}

void SplitBeams(std::vector<BeamLine>& beams)
{
	std::vector<BeamLine> pieces;
	for (const BeamLine& beam : beams)
	{
		const Vector way{beam.To.X - beam.From.X, beam.To.Y - beam.From.Y, beam.To.Z - beam.From.Z};
		const auto count = static_cast<std::int32_t>(std::ceil(std::hypot(way.X, way.Y, way.Z) / MaxBeamMeters));
		const auto at = [&](std::int32_t piece) {
			const double part = static_cast<double>(piece) / count;
			return Vector{beam.From.X + way.X * part, beam.From.Y + way.Y * part, beam.From.Z + way.Z * part};
		};
		for (std::int32_t piece = 0; piece < count; ++piece)
		{
			pieces.push_back({beam.Kind, at(piece), at(piece + 1)});
		}
	}
	beams = std::move(pieces);
}

double Mouth(const WayRun& run, double along) { return std::clamp(along, MouthInset, run.Meters() - MouthInset); }

double EdgeOf(const WayRun& run) { return run.Half() - SideInset; }

void RaiseLamps(const WayRun& run, WayFrame& frame)
{
	const std::int32_t count = std::max(1, static_cast<std::int32_t>(std::lround(static_cast<double>(run.Tiles) / LampTiles)));
	const double spacing = LampTiles * TileMeters;
	const double start = (run.Meters() - (count - 1) * spacing) / 2.0;
	const bool isWide = run.Layout->WidthTiles == MaxRoadWidth;
	const std::array<Direction, 4> leftOf = {Direction::Right, Direction::Left, Direction::Front, Direction::Back};
	const Direction left = leftOf[static_cast<std::size_t>(run.Travel())];
	const std::array<Direction, 4> back = {Direction::Back, Direction::Front, Direction::Right, Direction::Left};
	for (std::int32_t lamp = 0; lamp < count; ++lamp)
	{
		const double along = start + lamp * spacing;
		frame.Placements.push_back({Part::StreetLight, run.At(along, EdgeOf(run), 0.0), left});
		if (isWide)
		{
			frame.Placements.push_back({Part::StreetLight, run.At(along, -EdgeOf(run), 0.0), back[static_cast<std::size_t>(left)]});
		}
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
		const std::array<Direction, 4> back = {Direction::Back, Direction::Front, Direction::Right, Direction::Left};
		const Direction high = rise < 0 ? back[static_cast<std::size_t>(run.Travel())] : run.Travel();
		for (std::int32_t across = 0; across < run.Layout->WidthTiles; ++across)
		{
			frame.Placements.push_back({Roofs[static_cast<std::size_t>(std::abs(rise))], run.At(along, (across + 0.5) * TileMeters - run.Half(), RoofMeters), high, {}, GlassStyle});
		}
		frame.Beams.push_back({Part::Beam, run.At(along, -edge, 0.0), run.At(along, -edge, RoofMeters)});
		frame.Beams.push_back({Part::Beam, run.At(along, edge, 0.0), run.At(along, edge, RoofMeters)});
		frame.Beams.push_back({Part::Beam, run.At(along, -edge, RoofMeters), run.At(along, edge, RoofMeters)});
	}
}

void CoverCorner(const Vector& tile, WayFrame& frame) { frame.Placements.push_back({Part::FlatRoof, {tile.X, tile.Y, tile.Z + RoofMeters}, Direction::Back, {}, GlassStyle}); }

void RaiseTruss(const WayRun& run, WayFrame& frame)
{
	const double edge = EdgeOf(run);
	for (const double side : {-edge, edge})
	{
		const auto low = [&](std::int32_t joint) { return run.At(Mouth(run, joint * TileMeters), side, 0.0); };
		const auto high = [&](std::int32_t joint) { return run.At(joint * TileMeters, side, RoofMeters); };
		frame.Beams.push_back({Part::Beam, low(0), high(1)});
		frame.Beams.push_back({Part::Beam, low(run.Tiles), high(run.Tiles - 1)});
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
	constexpr std::int32_t Pieces = 8;
	constexpr double Spacing = 2.0 * TileMeters;
	constexpr double LegMeters = 5.5;
	constexpr double Rise = 6.0;
	const std::int32_t count = run.Tiles / 2;
	const double start = (run.Meters() - (count - 1) * Spacing) / 2.0;
	const double edge = EdgeOf(run);
	for (std::int32_t arch = 0; arch < count; ++arch)
	{
		const double along = start + arch * Spacing;
		const auto joint = [&](std::int32_t piece) {
			const double turn = std::numbers::pi * piece / Pieces;
			return run.At(along, -edge * std::cos(turn), LegMeters + Rise * std::sin(turn));
		};
		for (const double side : {-edge, edge})
		{
			frame.Beams.push_back({Part::ConcreteBeam, run.At(along, side, 0.0), run.At(along, side, LegMeters)});
		}
		for (std::int32_t piece = 0; piece < Pieces; ++piece)
		{
			frame.Beams.push_back({Part::ConcreteBeam, joint(piece), joint(piece + 1)});
		}
		if (arch > 0)
		{
			frame.Beams.push_back({Part::ConcreteBeam, run.At(along - Spacing, 0.0, LegMeters + Rise), run.At(along, 0.0, LegMeters + Rise)});
		}
	}
}

void RaiseCables(const WayRun& run, WayFrame& frame)
{
	constexpr double TowerMeters = 28.0;
	constexpr double LowTie = 9.0;
	constexpr double LowestCable = 14.0;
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
		{L"가로등 길", L"밤길을 밝힘", 11.0, 1, RaiseLamps},
		{L"유리 지붕 길", L"덮인 통로", 9.0, 1, RaiseGlass, CoverCorner},
		{L"트러스 다리", L"강철 뼈대", 9.0, 3, RaiseTruss},
		{L"아치 길", L"콘크리트 아치", 14.0, 2, RaiseArches},
		{L"사장교", L"높은 주탑과 케이블", 29.0, 5, RaiseCables},
	};
	return designs;
}

std::vector<WayRun> RunsOf(const RoadLayout& layout)
{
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

WayFrame FrameOf(const RoadLayout& layout, std::size_t design)
{
	WayFrame frame;
	if (design >= WayDesigns().size() || WayDesigns()[design].Raise == nullptr)
	{
		return frame;
	}
	const WayDesign& chosen = WayDesigns()[design];
	std::vector<bool> isStraight(layout.Slices.size());
	for (const WayRun& run : RunsOf(layout))
	{
		std::fill_n(isStraight.begin() + static_cast<std::ptrdiff_t>(run.First), run.Tiles, true);
		if (run.Tiles >= chosen.MinTiles)
		{
			chosen.Raise(run, frame);
		}
	}
	for (std::size_t slice = 0; chosen.Corner != nullptr && slice < layout.Slices.size(); ++slice)
	{
		for (std::int32_t across = 0; !isStraight[slice] && across < layout.WidthTiles; ++across)
		{
			const WayRun one{&layout, slice, 1};
			chosen.Corner(one.At(TileMeters / 2.0, (across + 0.5) * TileMeters - one.Half(), 0.0), frame);
		}
	}
	SplitBeams(frame.Beams);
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
