#include "Decoration.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace FactoryArchitect
{
namespace
{
constexpr double PierHalf = 1.0;
constexpr double CanopyZ = 8.0;
constexpr double SignX = -0.35;
constexpr double SignZ = 6.0;
constexpr double RoofHalf = 0.25;
constexpr double LightRowMeters = 16.0;
constexpr double FirstLightRow = 12.0;
// 조명의 영역과 연결구는 기준점에서 옆으로 치우쳐 있다.
constexpr double LightLeft = 6.5;
constexpr double LightRight = 5.5;
constexpr double LightPortY = -6.0;
constexpr double LightPortZ = -0.6;

RecipeKind RecipeOf(Product product)
{
	switch (product)
	{
	case Product::IronPlate: return RecipeKind::IronPlate;
	case Product::IronRod: return RecipeKind::IronRod;
	default: return RecipeKind::Screw;
	}
}

double LowestRoof(const std::vector<RoofColumn>& columns, double fromY, double toY)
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
	return EavesMeters + lowest;
}

double PierY(std::size_t tiles, std::int32_t joint) { return std::clamp(joint * TileMeters, PierHalf, static_cast<double>(tiles) * TileMeters - PierHalf); }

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
				const std::int32_t levels = PierLevels(mColumns, joint);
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
			plan.Placements.push_back({Part::Canopy, {0.0, mWidth - TileMeters / 2.0, CanopyZ}, Direction::Back, std::nullopt, style});
		});
	}

	void AddSign()
	{
		Add(Decor::Sign, Part::Sign, true, [this](Plan& plan, std::size_t style) {
			plan.Placements.push_back({Part::Sign, {SignX, TileMeters / 2.0, SignZ}, Direction::Front, RecipeOf(mRequest.Item), style});
		});
	}

	void AddLights()
	{
		Add(Decor::Lights, Part::CeilingLight, mPlan.HasRoof, [this](Plan& plan, std::size_t style) {
			const std::int32_t across = plan.WidthTiles / 2;
			const Vector& pole = plan.Placements[plan.LightPole].Position;
			Endpoint previous{plan.LightPole, {pole.X, pole.Y, pole.Z + PoleTop}};
			bool isForward = true;
			for (double x = FirstLightRow; x < mDepth; x += LightRowMeters, isForward = !isForward)
			{
				for (std::int32_t step = 0; step < across; ++step)
				{
					const std::int32_t column = isForward ? step : across - 1 - step;
					const double y = mWidth * (column + 0.5) / across;
					const double z = LowestRoof(mColumns, y - LightLeft, y + LightRight) - RoofHalf;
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

std::int32_t PierLevels(const std::vector<RoofColumn>& columns, std::int32_t joint)
{
	const double y = PierY(columns.size(), joint);
	return static_cast<std::int32_t>(std::floor(LowestRoof(columns, y - PierHalf, y + PierHalf) / PierMeters));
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
	return decorator.Take();
}
}
