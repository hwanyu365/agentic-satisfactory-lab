#include "Decoration.h"
#include "RecipeChoice.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace FactoryArchitect
{
namespace
{
constexpr double PierHalf = 1.0;
// 옆벽의 절반 두께 0.25 에 틈 0.25 를 더한다.
constexpr double SideInset = 0.5;
constexpr double PierInset = PierHalf + SideInset;
constexpr double CanopyZ = 8.0;
constexpr double SignX = -0.35;
constexpr double SignZ = 6.0;
constexpr double RoofHalf = 0.25;
constexpr double CeilingThickness = 1.0;
constexpr double LightRowMeters = 16.0;
// 조명의 영역과 연결구는 기준점에서 옆으로 치우쳐 있다.
constexpr double LightLeft = 6.5;
constexpr double LightRight = 5.5;
constexpr double LightPortY = -6.0;
constexpr double LightPortZ = -0.6;
constexpr double RelayAside = 1.25;
constexpr std::int32_t SpireLevels = 4;

double LowestRoof(const std::vector<RoofColumn>& columns, double fromY, double toY, double eaves)
{
	double lowest = std::numeric_limits<double>::max();
	for (std::size_t tile = 0; tile < columns.size(); ++tile)
	{
		const double left = static_cast<double>(tile) * TileMeters;
		const double from = std::max(fromY, left);
		const double to = std::min(toY, left + TileMeters);
		if (from >= to)
		{
			continue;
		}
		const RoofColumn& column = columns[tile];
		const double slope = (column.Right - column.Left) / TileMeters;
		lowest = std::min({lowest, column.Left + (from - left) * slope, column.Left + (to - left) * slope});
	}
	return eaves + lowest;
}

class Decorator
{
public:
	Decorator(const Plan& plan, const Request& request, const Catalog& catalog, const std::vector<ItemAmount>& owned, std::int32_t pillars, const std::vector<Decor>& blocked)
		: mPlan(plan), mRequest(request), mCatalog(catalog), mOwned(owned), mPillars(pillars), mBlocked(blocked), mColumns(Shapes()[request.Shape].Columns(plan.WidthTiles)),
		  mDepth(plan.DepthTiles * TileMeters), mWidth(plan.WidthTiles * TileMeters), mShortage(ShortageOf(mPlan))
	{
		mPlan.Decorations.clear();
		mPlan.LightWires.clear();
	}

	template <typename AddParts>
	void Add(Decor kind, Part part, bool canUse, AddParts addParts)
	{
		const std::optional<std::size_t> style = UsableStyle(mCatalog, mRequest.Style, part);
		if (!style || !canUse)
		{
			Note(kind, DecorState::Locked);
			return;
		}
		if (std::find(mBlocked.begin(), mBlocked.end(), kind) != mBlocked.end())
		{
			Note(kind, DecorState::Blocked);
			return;
		}
		Plan candidate = mPlan;
		addParts(candidate, *style);
		std::vector<ItemAmount> shortage = ShortageOf(candidate);
		if (!Shortage(shortage, mShortage).empty())
		{
			Note(kind, DecorState::Short);
			return;
		}
		mPlan = std::move(candidate);
		if (*style != mRequest.Style && OwnsPart(mRequest.Style, part))
		{
			mPlan.Substituted.push_back(part);
		}
		Note(kind, DecorState::Placed);
	}

	void Note(Decor kind, DecorState state) { mPlan.Decorations.push_back({kind, state}); }

	void AddPiers()
	{
		Add(Decor::Piers, Part::Pier, true, [this](Plan& plan, std::size_t style) {
			for (std::int32_t joint = 0; joint <= plan.WidthTiles; ++joint)
			{
				const double y = PierY(mColumns.size(), joint);
				const std::int32_t levels = PierLevels(mColumns, joint, EavesOf(mPlan));
				for (std::int32_t level = 0; level < levels; ++level)
				{
					const double z = (level + 0.5) * PierMeters;
					plan.Placements.push_back({Part::Pier, {0.0, y, z}, Direction::Front, std::nullopt, style});
					plan.Placements.push_back({Part::Pier, {mDepth, y, z}, Direction::Back, std::nullopt, style});
				}
			}
		});
	}

	void AddCanopy()
	{
		Add(Decor::Canopy, Part::Canopy, true, [this](Plan& plan, std::size_t style) {
			plan.Placements.push_back({Part::Canopy, {0.0, CanopyY(mColumns.size()), CanopyZ}, Direction::Back, std::nullopt, style});
		});
	}

	void AddSign()
	{
		Add(Decor::Sign, Part::Sign, true, [this](Plan& plan, std::size_t style) {
			plan.Placements.push_back({Part::Sign, {SignX, TileMeters / 2.0, SignZ}, Direction::Front, RecipeOf(mRequest), style});
		});
	}

	void AddSpires()
	{
		const ShapeDefinition& shape = Shapes()[mRequest.Shape];
		const std::vector<SpireSpot> spots = shape.CrownOf != nullptr ? shape.CrownOf(mPlan.WidthTiles, mPlan.DepthTiles).Spires : std::vector<SpireSpot>();
		if (spots.empty())
		{
			return;
		}
		Add(Decor::Spires, Part::Spire, mPlan.HasRoof, [&](Plan& plan, std::size_t style) {
			for (const SpireSpot& spot : spots)
			{
				const double roof = EavesOf(plan) + spot.Row * PierMeters;
				for (std::int32_t level = 0; level < SpireLevels; ++level)
				{
					plan.Placements.push_back({Part::Spire, {spot.X * TileMeters, spot.Y * TileMeters, roof + (level + 0.5) * PierMeters}, Direction::Front, std::nullopt, style});
				}
				plan.HeightMeters = std::max(plan.HeightMeters, roof + SpireLevels * PierMeters);
			}
		});
	}

	void AddLights()
	{
		Add(Decor::Lights, Part::CeilingLight, mPlan.HasRoof, [this](Plan& plan, std::size_t style) {
			// 여러 층이면 앞뒤 승강기 칸과 계단 칸을 비운다.
			const bool isStacked = plan.Storeys > 1;
			const std::int32_t across = (plan.WidthTiles - (isStacked ? 1 : 0)) / 2;
			// 지붕이 뚫린 칸 뒤쪽에만 단다.
			std::int32_t front = 0;
			for (const RoofOpening& opening : plan.Openings)
			{
				front = std::max(front, opening.X + 1);
			}
			const std::int32_t rows = (plan.DepthTiles - (isStacked ? 2 : 0) - front) / 2;
			const double width = mWidth - (isStacked ? TileMeters : 0.0);
			for (std::int32_t storey = 0; storey < plan.Storeys; ++storey)
			{
				const std::size_t first = plan.LightPoles[static_cast<std::size_t>(storey)];
				const Vector pole = plan.Placements[first].Position;
				Endpoint previous{first, {pole.X, pole.Y, pole.Z + PoleTop}};
				bool isFromBack = true;
				for (std::int32_t index = 0; index < rows * across; ++index)
				{
					const std::int32_t column = index / rows;
					const std::int32_t step = index % rows;
					isFromBack = step == 0 && column > 0 ? !isFromBack : isFromBack;
					const auto xOf = [&](std::int32_t row) { return (mDepth + front * TileMeters) / 2.0 + (row - (rows - 1) / 2.0) * LightRowMeters; };
					double x = xOf(isFromBack ? rows - 1 - step : step);
					const double y = width * (column + 0.5) / across;
					const bool isTop = storey + 1 == plan.Storeys;
					const double z = isTop ? LowestRoof(mColumns, y - LightLeft, y + LightRight, EavesOf(plan)) - RoofHalf : (storey + 1) * plan.StoreyMeters - CeilingThickness;
					const Vector port{x, y + LightPortY, z + LightPortZ};
					if (isTop && !IsUnderRoof(previous.Position, port))
					{
						if (const std::optional<Vector> spot = RelaySpot(plan, pole, previous.Position, port))
						{
							plan.Placements.push_back({Part::PowerPole, *spot});
							const Endpoint relay{plan.Placements.size() - 1, {spot->X, spot->Y, spot->Z + PoleTop}};
							plan.LightWires.push_back({Part::PowerLine, previous, relay});
							previous = relay;
							// 먼 끝부터 이으면 전선이 기계 위를 비스듬히 지난다.
							const double other = xOf(isFromBack ? 0 : rows - 1);
							if (std::abs(other - spot->X) < std::abs(x - spot->X))
							{
								isFromBack = !isFromBack;
								x = other;
							}
						}
					}
					plan.Placements.push_back({Part::CeilingLight, {x, y, z}, Direction::Back, std::nullopt, style});
					const Endpoint light{plan.Placements.size() - 1, {x, y + LightPortY, z + LightPortZ}};
					plan.LightWires.push_back({Part::PowerLine, previous, light});
					plan.MaxMegawatts += mCatalog.LightMegawatts;
					previous = light;
				}
			}
		});
	}

	Plan Take() { return std::move(mPlan); }

private:
	// 지붕은 칸 안에서 곧으므로 칸 경계만 보면 된다.
	bool IsUnderRoof(const Vector& from, const Vector& to) const
	{
		for (std::size_t edge = 1; edge < mColumns.size(); ++edge)
		{
			const double y = static_cast<double>(edge) * TileMeters;
			if (y <= std::min(from.Y, to.Y) || y >= std::max(from.Y, to.Y))
			{
				continue;
			}
			const double z = from.Z + (to.Z - from.Z) * (y - from.Y) / (to.Y - from.Y);
			if (z >= EavesOf(mPlan) + std::min(mColumns[edge - 1].Right, mColumns[edge].Left) - RoofHalf)
			{
				return false;
			}
		}
		return true;
	}

	std::optional<Vector> RelaySpot(const Plan& plan, const Vector& firstPole, const Vector& from, const Vector& to) const
	{
		const auto distance = [](const Vector& a, const Vector& b) { return std::hypot(a.X - b.X, a.Y - b.Y, a.Z - b.Z); };
		// 혼합기의 전봇대는 뒤에 있다 → 앞쪽 조명에서 거기로 이으면 전선이 몸체를 지난다.
		const bool isBlended = std::any_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return p.Kind == Part::Blender; });
		std::optional<Vector> best;
		double shortest = std::numeric_limits<double>::max();
		for (const Placement& pole : mPlan.Placements)
		{
			if (pole.Kind != Part::PowerPole || pole.Position.X != firstPole.X || pole.Position.Z != firstPole.Z)
			{
				continue;
			}
			for (const double aside : {-RelayAside, RelayAside})
			{
				const Vector spot{isBlended ? mDepth - pole.Position.X : pole.Position.X, pole.Position.Y + aside, pole.Position.Z};
				const Vector top{spot.X, spot.Y, spot.Z + PoleTop};
				const bool isTaken = std::any_of(plan.Placements.begin(), plan.Placements.end(),
					[&](const Placement& p) { return p.Kind == Part::PowerPole && p.Position.X == spot.X && p.Position.Y == spot.Y && p.Position.Z == spot.Z; });
				const double length = distance(from, top) + distance(top, to);
				if (spot.Y > firstPole.Y && !isTaken && length < shortest && IsUnderRoof(from, top) && IsUnderRoof(top, to))
				{
					best = spot;
					shortest = length;
				}
			}
		}
		return best;
	}

	std::vector<ItemAmount> ShortageOf(const Plan& plan) const { return Shortage(TotalCost(plan, mCatalog, mPillars), mOwned); }

	Plan mPlan;
	const Request& mRequest;
	const Catalog& mCatalog;
	const std::vector<ItemAmount>& mOwned;
	const std::int32_t mPillars;
	const std::vector<Decor>& mBlocked;
	const std::vector<RoofColumn> mColumns;
	const double mDepth;
	const double mWidth;
	const std::vector<ItemAmount> mShortage;
};
}

double CanopyY(std::size_t tiles) { return (static_cast<double>(tiles) - 0.5) * TileMeters - SideInset; }

double PierY(std::size_t tiles, std::int32_t joint) { return std::clamp(joint * TileMeters, PierInset, static_cast<double>(tiles) * TileMeters - PierInset); }

std::int32_t PierLevels(const std::vector<RoofColumn>& columns, std::int32_t joint, double eaves)
{
	const double y = PierY(columns.size(), joint);
	return static_cast<std::int32_t>(std::floor(LowestRoof(columns, y - PierHalf, y + PierHalf, eaves) / PierMeters));
}

Plan Decorate(const Plan& plan, const Request& request, const Catalog& catalog, const std::vector<ItemAmount>& owned, std::int32_t pillars, const std::vector<Decor>& blocked)
{
	if (!plan.HasWalls)
	{
		return plan;
	}
	Decorator decorator(plan, request, catalog, owned, pillars, blocked);
	decorator.AddPiers();
	decorator.AddCanopy();
	decorator.AddSign();
	decorator.AddLights();
	decorator.AddSpires();
	return decorator.Take();
}
}
