#include "RoadPlan.h"
#include "RoadDeck.h"
#include "SitePlacement.h"
#include "WayDesign.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <set>

namespace FactoryArchitect
{
namespace RoadGeometry
{
constexpr double SlabMeters = 1.0;
constexpr double BarrierInset = 0.3;
constexpr double BarrierMeters = 4.0;
constexpr double PostInset = 2.0;
constexpr double PostHalf = 2.0;
// 길을 따라 나란히 놓는 두 빔이 받침의 가운데에서 떨어진 거리.
constexpr double TwinMeters = 1.2;
constexpr double CapDrop = 0.5;
constexpr double ForkMeters = 4.0;
constexpr double ForkReach = 3.4;
constexpr double LowestFork = 8.0;
constexpr double LowestGate = 6.0;

struct Stride
{
	std::int32_t X = 0;
	std::int32_t Y = 0;
};

constexpr Stride StrideOf(Direction direction)
{
	switch (direction)
	{
	case Direction::Back: return {1, 0};
	case Direction::Front: return {-1, 0};
	case Direction::Right: return {0, 1};
	default: return {0, -1};
	}
}

constexpr Direction Opposite(Direction direction)
{
	switch (direction)
	{
	case Direction::Back: return Direction::Front;
	case Direction::Front: return Direction::Back;
	case Direction::Right: return Direction::Left;
	default: return Direction::Right;
	}
}

using Tile = std::pair<std::int32_t, std::int32_t>;

Tile TileAt(const Vector& at) { return {static_cast<std::int32_t>(std::floor(at.X / TileMeters)), static_cast<std::int32_t>(std::floor(at.Y / TileMeters))}; }

Vector Across(const RoadSlice& slice, double offset, double z)
{
	const Stride ahead = StrideOf(slice.Travel);
	return {slice.X - ahead.Y * offset, slice.Y + ahead.X * offset, z};
}

std::vector<Vector> TilesOf(const RoadSlice& slice, std::int32_t width, double z)
{
	std::vector<Vector> tiles;
	for (std::int32_t index = 0; index < width; ++index)
	{
		tiles.push_back(Across(slice, (index + 0.5 - width / 2.0) * TileMeters, z));
	}
	return tiles;
}
}

using namespace RoadGeometry;

std::int32_t RoadTurns(double forward, double right, std::int32_t widthTiles, bool otherWay)
{
	const bool bends = std::min(std::abs(forward), std::abs(right)) >= (widthTiles + 1) * TileMeters / 2.0;
	const bool along = (std::abs(forward) >= std::abs(right)) != (otherWay && bends);
	if (along)
	{
		return forward >= 0.0 ? 0 : 2;
	}
	return right >= 0.0 ? 1 : 3;
}

std::vector<RoadSlice> RoadSlices(double forward, double right, std::int32_t widthTiles)
{
	const double half = widthTiles * TileMeters / 2.0;
	const auto count = [](double meters) { return static_cast<std::int32_t>(std::lround(meters / TileMeters)); };
	const std::int32_t side = count(std::abs(right) - half);
	std::vector<RoadSlice> slices;
	const auto addAhead = [&](std::int32_t tiles, bool corner) {
		for (std::int32_t index = 0; index < tiles; ++index)
		{
			slices.push_back({(static_cast<double>(slices.size()) + 0.5) * TileMeters, half, Direction::Back, corner});
		}
	};
	if (side < 1)
	{
		addAhead(std::max(1, count(forward)), false);
		return slices;
	}
	addAhead(std::max(0, count(forward - half)), false);
	const double x = static_cast<double>(slices.size()) * TileMeters + half;
	addAhead(widthTiles, true);
	for (std::int32_t index = 0; index < side; ++index)
	{
		const double out = (index + 0.5) * TileMeters;
		slices.push_back({x, right > 0.0 ? 2.0 * half + out : -out, right > 0.0 ? Direction::Right : Direction::Left, false});
	}
	return slices;
}

bool TrimRoad(RoadLayout& layout)
{
	if (layout.Slices.size() <= static_cast<std::size_t>(MaxRoadSlices))
	{
		return false;
	}
	layout.Slices.resize(MaxRoadSlices);
	layout.Levels.resize(MaxRoadSlices + 1);
	return true;
}

std::vector<std::int32_t> RoadLevels(const std::vector<RoadSlice>& slices, const std::vector<double>& ground, std::int32_t maxStep, bool fromFloor, std::optional<std::int32_t> end)
{
	std::vector<std::int32_t> levels(slices.size() + 1, std::numeric_limits<std::int32_t>::min() / 2);
	for (std::size_t slice = 0; slice < slices.size(); ++slice)
	{
		const std::int32_t least = static_cast<std::int32_t>(std::ceil(ground[slice] - 1e-6));
		levels[slice] = std::max(levels[slice], least);
		levels[slice + 1] = std::max(levels[slice + 1], least);
	}
	if (fromFloor)
	{
		levels.front() = std::max(levels.front(), 0);
	}
	levels.back() = std::max(levels.back(), end.value_or(levels.back()));
	const auto drop = [&](std::size_t slice) { return slices[slice].Flat ? 0 : maxStep; };
	for (std::size_t slice = 0; slice < slices.size(); ++slice)
	{
		levels[slice + 1] = std::max(levels[slice + 1], levels[slice] - drop(slice));
	}
	for (std::size_t slice = slices.size(); slice-- > 0;)
	{
		levels[slice] = std::max(levels[slice], levels[slice + 1] - drop(slice));
	}
	return levels;
}

std::variant<Plan, Locked> MakeRoad(const RoadLayout& layout, const RoadRequest& request, const Catalog& catalog)
{
	const Part flat = request.Asphalt ? Part::AsphaltFloor : Part::Floor;
	const std::array<Part, 2> ramps = request.Asphalt ? std::array{Part::AsphaltRamp, Part::SteepAsphaltRamp} : std::array{Part::RoadRamp, Part::SteepRoadRamp};
	Plan plan;
	std::vector<LockedKind> missing;
	std::set<Tile> covered;
	const std::optional<DeckArc> arc = ArcOf(layout);
	const auto onArc = [&](std::size_t slice) { return arc && slice >= arc->First && slice < arc->End; };
	for (std::size_t index = 0; index < layout.Slices.size(); ++index)
	{
		const RoadSlice& slice = layout.Slices[index];
		const std::int32_t rise = layout.Levels[index + 1] - layout.Levels[index];
		const Part part = rise == 0 ? flat : ramps[static_cast<std::size_t>(std::abs(rise) - 1)];
		if (!catalog.Unlocked[SlotOf(0, part)] && std::find(missing.begin(), missing.end(), LockedKind(part)) == missing.end())
		{
			missing.push_back(part);
		}
		for (const Vector& at : TilesOf(slice, layout.WidthTiles, (layout.Levels[index] + layout.Levels[index + 1]) / 2.0))
		{
			covered.insert(TileAt(at));
			if (!onArc(index))
			{
				plan.Placements.push_back({part, at, rise < 0 ? Opposite(slice.Travel) : slice.Travel});
			}
		}
	}
	if (const std::optional<Locked> locked = LockedAmong(missing))
	{
		return *locked;
	}
	const std::vector<Placement> paved = PaveArc(layout, flat);
	plan.Placements.insert(plan.Placements.end(), paved.begin(), paved.end());
	AddDesign(plan, layout, request.Design, catalog);
	if (request.Lanes)
	{
		AddDeck(plan, layout, catalog);
	}
	if (!request.Barriers || !catalog.Unlocked[SlotOf(0, Part::Barrier)])
	{
		return plan;
	}
	const std::vector<Placement> fences = ArcBarriers(layout);
	plan.Placements.insert(plan.Placements.end(), fences.begin(), fences.end());
	for (std::size_t index = 0; index < layout.Slices.size(); ++index)
	{
		if (onArc(index))
		{
			continue;
		}
		const RoadSlice& slice = layout.Slices[index];
		const double from = layout.Levels[index];
		const double rise = layout.Levels[index + 1] - from;
		const Stride ahead = StrideOf(slice.Travel);
		for (const Vector& tile : TilesOf(slice, layout.WidthTiles, 0.0))
		{
			const Tile here = TileAt(tile);
			for (const Direction side : {Direction::Front, Direction::Back, Direction::Left, Direction::Right})
			{
				const Stride out = StrideOf(side);
				const bool isMouth = (index == 0 && side == Direction::Front) || (index + 1 == layout.Slices.size() && side == slice.Travel);
				if (isMouth || covered.contains({here.first + out.X, here.second + out.Y}))
				{
					continue;
				}
				for (const double along : {-BarrierMeters / 2.0, BarrierMeters / 2.0})
				{
					const double edge = TileMeters / 2.0 - BarrierInset;
					const Vector at{tile.X + out.X * edge - out.Y * along, tile.Y + out.Y * edge + out.X * along, 0.0};
					const double progress = ((at.X - slice.X) * ahead.X + (at.Y - slice.Y) * ahead.Y) / TileMeters + 0.5;
					Placement& barrier = plan.Placements.emplace_back(Placement{Part::Barrier, {at.X, at.Y, from + rise * progress}, side});
					barrier.Rise = (out.X * ahead.Y - out.Y * ahead.X) * rise * BarrierMeters / TileMeters;
				}
			}
		}
	}
	return plan;
}

std::vector<RoadSupport> RoadSupports(const RoadLayout& layout)
{
	constexpr double PillarSpacing = 2.0 * TileMeters;
	// 돌리지 않은 기둥의 모서리가 굽은 가장자리를 넘지 않게 한다.
	constexpr double ArcInset = 0.7;
	std::vector<RoadSupport> supports;
	const std::optional<DeckArc> arc = ArcOf(layout);
	for (std::size_t index = 0; index < layout.Slices.size(); ++index)
	{
		if (arc && index == arc->First)
		{
			const double reach = layout.WidthTiles == 1 ? 0.0 : layout.WidthTiles * TileMeters / 2.0 - PostInset - ArcInset;
			const auto count = std::max(1L, std::lround(arc->Radius * std::numbers::pi / 2.0 / PillarSpacing));
			for (long one = 0; one < count; ++one)
			{
				const double turned = (one + 0.5) * 90.0 / count;
				RoadSupport& support = supports.emplace_back(RoadSupport{{}, arc->In, reach, arc->Sign * turned});
				for (const double offset : layout.WidthTiles == 1 ? std::vector{0.0} : std::vector{-reach, reach})
				{
					const Vector at = arc->At(turned, offset);
					support.Posts.push_back({at.X, at.Y, at.Z - SlabMeters});
				}
			}
			index = arc->End - 1;
			continue;
		}
		if (index % 2 == 1 && index + 1 != layout.Slices.size())
		{
			continue;
		}
		const std::int32_t from = layout.Levels[index];
		const std::int32_t to = layout.Levels[index + 1];
		// 경사로는 낮은 쪽 높이까지 속이 차 있다.
		const double under = from == to ? from - SlabMeters : std::min(from, to);
		const double reach = layout.WidthTiles == 1 ? 0.0 : layout.WidthTiles * TileMeters / 2.0 - PostInset;
		const std::vector<double> offsets = layout.WidthTiles == 1 ? std::vector{0.0} : std::vector{-reach, reach};
		RoadSupport& support = supports.emplace_back(RoadSupport{{}, layout.Slices[index].Travel, reach});
		for (const double offset : offsets)
		{
			const Vector at = Across(layout.Slices[index], offset, under);
			support.Posts.push_back({at.X, at.Y, at.Z});
		}
	}
	return supports;
}

std::vector<RoadPost> RoadPosts(const RoadLayout& layout)
{
	std::vector<RoadPost> posts;
	for (const RoadSupport& support : RoadSupports(layout))
	{
		posts.insert(posts.end(), support.Posts.begin(), support.Posts.end());
	}
	return posts;
}

std::optional<Part> SupportBeam(const Catalog& catalog)
{
	for (const Part kind : {Part::ConcreteBeam, Part::Beam})
	{
		if (catalog.Unlocked[SlotOf(0, kind)])
		{
			return kind;
		}
	}
	return {};
}

SupportFrame RaiseSupport(const RoadSupport& support, const std::vector<std::optional<double>>& drops, std::optional<Part> beam)
{
	const bool isFork = support.Posts.size() == 1;
	const bool isShaped = beam && std::all_of(drops.begin(), drops.end(), [&](const std::optional<double>& drop) { return drop && *drop >= (isFork ? LowestFork : LowestGate); });
	const double lowered = isShaped && isFork ? ForkMeters : 0.0;
	SupportFrame frame;
	for (std::size_t post = 0; post < support.Posts.size(); ++post)
	{
		const RoadPost& at = support.Posts[post];
		const std::int32_t levels = drops[post] ? PillarLevels(*drops[post] - lowered) : 0;
		for (std::int32_t level = 0; level < levels; ++level)
		{
			frame.Pillars.push_back({at.X, at.Y, at.Top - lowered - (level + 0.5) * PillarMeters});
		}
	}
	if (!isShaped)
	{
		return frame;
	}
	const Stride travel = StrideOf(support.Travel);
	const double turn = support.Turn * std::numbers::pi / 180.0;
	const Vector ahead{travel.X * std::cos(turn) - travel.Y * std::sin(turn), travel.X * std::sin(turn) + travel.Y * std::cos(turn), 0.0};
	const RoadPost& first = support.Posts.front();
	const RoadPost& last = support.Posts.back();
	const Vector middle{(first.X + last.X) / 2.0, (first.Y + last.Y) / 2.0, first.Top};
	const double face = support.Reach - PostHalf;
	const double knee = std::min(3.0, face * 0.6);
	for (const double along : {-TwinMeters, TwinMeters})
	{
		const auto at = [&](double across, double down) { return Vector{middle.X + ahead.X * along - ahead.Y * across, middle.Y + ahead.Y * along + ahead.X * across, middle.Z - down}; };
		const double end = isFork ? ForkReach : face + CapDrop;
		frame.Beams.push_back({*beam, at(-end, CapDrop), at(end, CapDrop)});
		for (const double side : {-1.0, 1.0})
		{
			frame.Beams.push_back(isFork ? BeamLine{*beam, at(side, ForkMeters + CapDrop), at(side * ForkReach, CapDrop)} : BeamLine{*beam, at(side * (face + CapDrop), ForkMeters), at(side * (face - knee), CapDrop)});
		}
	}
	return frame;
}
}
