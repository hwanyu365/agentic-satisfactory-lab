#include "RailSignal.h"

#include "WayDesign.h"

#include <algorithm>
#include <cmath>

namespace FactoryArchitect
{
namespace SignalGeometry
{
// 신호가 차지하는 자리. 선로에서 달리는 방향의 오른쪽으로 잰다.
constexpr double Near = 0.9;
constexpr double Far = 5.0;
constexpr double HalfDepth = 1.2;
constexpr double Margin = 0.4;
constexpr double LineOffset = 4.0;
constexpr double MastOffset = 4.5;

bool IsStraight(const RoadLayout& layout, std::size_t bound)
{
	const std::size_t reach = static_cast<std::size_t>(layout.WidthTiles) + 1;
	const Direction travel = layout.Slices[bound].Travel;
	const std::size_t first = bound > 0 ? bound - 1 : 0;
	const std::size_t last = std::min(bound + reach, layout.Slices.size() - 1);
	const bool isPast = std::all_of(layout.Slices.begin() + static_cast<std::ptrdiff_t>(first > 0 ? first - 1 : 0), layout.Slices.begin() + static_cast<std::ptrdiff_t>(bound), [&](const RoadSlice& slice) { return slice.Travel == travel; });
	return isPast && layout.Slices[last].Travel == travel;
}

bool IsClear(const RoadLayout& layout, const WayFrame& frame, std::size_t bound)
{
	const WayRun run{&layout, bound, 1};
	const Vector ahead = run.At(1.0, 0.0, 0.0);
	const Vector aside = run.At(0.0, 1.0, 0.0);
	const Vector middle = run.At(0.0, 0.0, 0.0);
	const auto across = [&](const Vector& at) { return std::abs((at.X - middle.X) * (aside.X - middle.X) + (at.Y - middle.Y) * (aside.Y - middle.Y)); };
	const auto along = [&](const Vector& at) { return std::abs((at.X - middle.X) * (ahead.X - middle.X) + (at.Y - middle.Y) * (ahead.Y - middle.Y)); };
	const auto isBeside = [&](const Vector& at, double depth) { return along(at) < depth && across(at) > LineOffset + Near - Margin && across(at) < LineOffset + Far + Margin; };
	const bool isUnderBeam = std::any_of(frame.Beams.begin(), frame.Beams.end(), [&](const BeamLine& beam) {
		constexpr double Step = 0.25;
		const int steps = static_cast<int>(std::ceil(std::hypot(beam.To.X - beam.From.X, beam.To.Y - beam.From.Y, beam.To.Z - beam.From.Z) / Step));
		for (int step = 0; step <= steps; ++step)
		{
			const double part = steps > 0 ? static_cast<double>(step) / steps : 0.0;
			const Vector at{std::lerp(beam.From.X, beam.To.X, part), std::lerp(beam.From.Y, beam.To.Y, part), std::lerp(beam.From.Z, beam.To.Z, part)};
			if (isBeside(at, HalfDepth + Margin) && at.Z < middle.Z + SignalMeters + Margin)
			{
				return true;
			}
		}
		return false;
	});
	return !isUnderBeam && std::none_of(frame.Placements.begin(), frame.Placements.end(), [&](const Placement& one) {
		return one.Kind == Part::StreetLight ? along(one.Position) < HalfDepth + Margin : along(one.Position) < TileMeters / 2.0 + HalfDepth && across(one.Position) < LineOffset + Far + TileMeters / 2.0;
	});
}
}

SignalBounds PlaceSignals(const RoadLayout& layout, std::size_t design, std::int32_t spacingTiles, std::optional<double> sinceSignal)
{
	using namespace SignalGeometry;
	const WayFrame frame = FrameOf(layout, design);
	const double spacing = spacingTiles * TileMeters;
	const std::size_t count = layout.Slices.size();
	SignalBounds bounds;
	double since = std::min(sinceSignal.value_or(0.0), spacing);
	std::size_t from = 0;
	std::size_t open = sinceSignal ? 0 : 1;
	const auto isFree = [&](std::size_t bound) { return IsStraight(layout, bound) && IsClear(layout, frame, bound); };
	while (since + static_cast<double>(count - from) * TileMeters > spacing)
	{
		const std::size_t wanted = from + static_cast<std::size_t>(std::floor((spacing - since) / TileMeters + 1e-6));
		std::size_t bound = std::min(wanted, count - 1);
		while (bound > open && !isFree(bound))
		{
			--bound;
		}
		if (bound < open || !isFree(bound))
		{
			bound = std::max(wanted + 1, open);
			while (bound < count && !isFree(bound))
			{
				++bound;
			}
		}
		if (bound >= count)
		{
			break;
		}
		bounds.At.push_back(bound);
		since = 0.0;
		from = bound;
		open = bound + 1;
	}
	bounds.Blocked = design != 0 && bounds.At.empty() && !PlaceSignals(layout, 0, spacingTiles, sinceSignal).At.empty();
	return bounds;
}

std::vector<SignalPost> SignalPosts(const RoadLayout& layout, const std::vector<RailTrack>& tracks, const std::vector<std::size_t>& bounds)
{
	const auto back = [](Direction travel) { return travel == Direction::Back ? Direction::Front : travel == Direction::Front ? Direction::Back : travel == Direction::Right ? Direction::Left : Direction::Right; };
	std::vector<SignalPost> posts;
	for (const std::size_t bound : bounds)
	{
		const WayRun run{&layout, bound, 1};
		for (const bool isAhead : {true, false})
		{
			const double side = isAhead ? 1.0 : -1.0;
			const Vector at = run.At(0.0, side * SignalGeometry::LineOffset, 0.0);
			const auto starts = [&](const RailTrack& track) { return std::hypot(track.Points.front().At.X - at.X, track.Points.front().At.Y - at.Y) < 0.01; };
			const auto track = std::find_if(tracks.begin(), tracks.end(), starts);
			posts.push_back({static_cast<std::size_t>(track - tracks.begin()), at, run.At(0.0, side * (SignalGeometry::LineOffset + SignalGeometry::MastOffset), 0.0), isAhead ? run.Travel() : back(run.Travel()), isAhead});
		}
	}
	return posts;
}
}
