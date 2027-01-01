#include "Decoration.h"
#include "Entrance.h"
#include "Facade.h"
#include "Interior.h"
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
// 앞벽의 기둥에 닿지 않는 첫 조명의 자리와, 굴뚝에서 옆으로 떨어진 거리.
constexpr double FrontLightX = 6.75;
constexpr double ChimneyAside = 7.5;
constexpr double FrontPoleX = 3.5;
constexpr double LightPortZ = -0.6;
constexpr double RelayAside = 1.25;
constexpr std::int32_t SpireLevels = 4;
constexpr double EavesThickness = 1.0;
// 외벽 조명의 기준점에서 몸체의 윗면과 연결구까지.
constexpr double FloodlightTop = 0.75;
constexpr double FloodlightPortOut = 0.275;
// 받침을 벽에 조금 묻어 한 칸 떨어진 공장의 외벽에 닿지 않게 한다.
constexpr double FloodlightOut = 0.15;
constexpr double FloodlightPortZ = -0.94;
constexpr double OutletPort = 0.7;
constexpr double OutletDrop = 1.25;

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

// 승강기가 이 자리의 천장을 뚫고 올라가는가.
bool IsPierced(const Plan& plan, const Vector& ceiling)
{
	constexpr double Reach = 3.0;
	return std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) {
		return p.Kind == Part::Lift && std::abs(p.Position.X - ceiling.X) < Reach && std::abs(p.Position.Y - ceiling.Y) < Reach && std::min(p.Position.Z, p.Position.Z + p.Rise) < ceiling.Z && std::max(p.Position.Z, p.Position.Z + p.Rise) > ceiling.Z;
	});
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
		mPlan.Beams.clear();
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

	void AddFacade()
	{
		if (Facades()[mRequest.Facade].Raise == nullptr)
		{
			return;
		}
		Add(Decor::Facade, Part::Brace, true, [this](Plan& plan, std::size_t style) {
			plan.Beams = SplitBeams(Facades()[mRequest.Facade].Raise(plan, mColumns, GroundFoot));
			for (BeamLine& beam : plan.Beams)
			{
				beam.Style = style;
			}
		});
	}

	void AddLights()
	{
		Add(Decor::Lights, Part::CeilingLight, mPlan.HasRoof, [this](Plan& plan, std::size_t style) {
			// 여러 층이면 앞뒤 승강기 칸과 계단 칸을 비운다.
			const bool isStacked = plan.Storeys > 1;
			const std::int32_t across = (plan.WidthTiles - (isStacked ? 1 : 0)) / 2;
			// 지붕이 뚫린 칸의 앞과 뒤에 따로 단다.
			const std::int32_t ahead = plan.Openings.empty() ? 0 : plan.Openings.front().X;
			const std::int32_t front = plan.Openings.empty() ? 0 : ahead + 1;
			const std::int32_t rows = (plan.DepthTiles - (isStacked ? 2 : 0) - front) / 2;
			const double width = mWidth - (isStacked ? TileMeters : 0.0);
			// 처마 바로 밑까지 차는 기계는 조명에서 바닥으로 내린 전선이 지난다 → 줄마다 뒤쪽 바닥의 전봇대에서 올린다.
			const bool isTall = std::any_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return p.Kind == Part::NuclearGenerator || p.Kind == Part::BiomassGenerator; });
			std::vector<Vector> spots;
			for (std::int32_t index = across * (ahead / 2) - 1; index >= 0; --index)
			{
				spots.push_back({(index % (ahead / 2) + 0.5) * LightRowMeters, width * (index / (ahead / 2) + 0.5) / across, 0.0});
			}
			for (std::size_t index = ahead == 1 ? plan.Openings.size() : 0; index > 0; --index)
			{
				spots.push_back({FrontLightX, plan.Openings[index - 1].Chimney + ChimneyAside, 0.0});
			}
			for (std::int32_t storey = 0; storey < plan.Storeys; ++storey)
			{
				const std::size_t first = plan.LightPoles[static_cast<std::size_t>(storey)];
				const Vector pole = plan.Placements[first].Position;
				Endpoint previous{first, {pole.X, pole.Y, pole.Z + PoleTop}};
				Endpoint ground = previous;
				bool isFromBack = true;
				const bool isTop = storey + 1 == plan.Storeys;
				const auto roofAt = [&](double y, bool isTurned) { return LowestRoof(mColumns, y - (isTurned ? LightRight : LightLeft), y + (isTurned ? LightLeft : LightRight), EavesOf(plan)) - RoofHalf; };
				const auto relayTo = [&](const Vector& port, bool isAhead) {
					const std::optional<Vector> spot = !isTop || IsUnderRoof(previous.Position, port) ? std::nullopt : isTall ? std::optional<Vector>({pole.X, port.Y, pole.Z}) : isAhead ? FrontSpot(plan, previous.Position, port) : RelaySpot(plan, pole, previous.Position, port);
					if (spot)
					{
						plan.Placements.push_back({Part::PowerPole, *spot});
						const Endpoint relay{plan.Placements.size() - 1, {spot->X, spot->Y, spot->Z + PoleTop}};
						plan.LightWires.push_back({Part::PowerLine, isTall ? ground : previous, relay});
						previous = ground = relay;
					}
					return spot;
				};
				const auto hang = [&](const Vector& at, bool isTurned) {
					plan.Placements.push_back({Part::CeilingLight, at, isTurned ? Direction::Front : Direction::Back, std::nullopt, style});
					const Endpoint light{plan.Placements.size() - 1, {at.X, at.Y + (isTurned ? -LightPortY : LightPortY), at.Z + LightPortZ}};
					plan.LightWires.push_back({Part::PowerLine, previous, light});
					plan.MaxMegawatts += mCatalog.LightMegawatts;
					previous = light;
				};
				for (std::int32_t index = 0; index < rows * across; ++index)
				{
					const std::int32_t column = index / rows;
					const std::int32_t step = index % rows;
					isFromBack = step == 0 && column > 0 ? !isFromBack : isFromBack;
					const auto xOf = [&](std::int32_t row) { return (mDepth + front * TileMeters) / 2.0 + (row - (rows - 1) / 2.0) * LightRowMeters; };
					double x = xOf(isFromBack ? rows - 1 - step : step);
					const double y = width * (column + 0.5) / across;
					const double z = isTop ? roofAt(y, false) : (storey + 1) * plan.StoreyMeters - CeilingThickness;
					if (!isTop && IsPierced(plan, {x, y, z}))
					{
						continue;
					}
					if (const std::optional<Vector> spot = relayTo({x, y + LightPortY, z + LightPortZ}, false))
					{
						// 먼 끝부터 이으면 전선이 기계 위를 비스듬히 지난다.
						const double other = xOf(isFromBack ? 0 : rows - 1);
						if (std::abs(other - spot->X) < std::abs(x - spot->X))
						{
							isFromBack = !isFromBack;
							x = other;
						}
					}
					hang({x, y, z}, false);
				}
				for (const Vector& spot : spots)
				{
					// 연결구가 굴뚝의 반대쪽을 보게 돌려야 전선이 굴뚝을 비켜 간다.
					const bool isTurned = ahead == 1;
					const double z = roofAt(spot.Y, isTurned);
					relayTo({spot.X, spot.Y + (isTurned ? -LightPortY : LightPortY), z + LightPortZ}, true);
					hang({spot.X, spot.Y, z}, isTurned);
				}
			}
		});
	}

	void AddFloodlights()
	{
		const bool isRaised = std::any_of(mPlan.Decorations.begin(), mPlan.Decorations.end(), [](const DecorResult& one) { return one.Kind == Decor::Facade && one.State == DecorState::Placed; });
		// 외벽 조명은 연소기 한 대의 발전량을 거의 다 쓴다 → 연료가 한 대씩 차는 동안 차단기가 내려간다.
		if (!isRaised || !Facades()[mRequest.Facade].HasLights || mRequest.Item == Product::BiomassPower)
		{
			return;
		}
		const std::optional<std::size_t> outletStyle = UsableStyle(mCatalog, mRequest.Style, Part::WallOutlet);
		Add(Decor::Floodlights, Part::Floodlight, outletStyle && mCatalog.FloodlightMegawatts > 0.0, [&](Plan& plan, std::size_t style) {
			const std::size_t pole = plan.LightPoles.back();
			const Vector& foot = plan.Placements[pole].Position;
			const Endpoint source = plan.LightWires.empty() ? Endpoint{pole, {foot.X, foot.Y, foot.Z + PoleTop}} : plan.LightWires.back().To;
			const double x = OutletX(plan, source.Position.X);
			double z = EavesOf(plan) - OutletDrop;
			while (z > OutletDrop && !IsUnderRoof(source.Position, {x, mWidth - OutletPort, z}))
			{
				z -= 1.0;
			}
			Endpoint inside = source;
			for (const bool isRight : {true, false})
			{
				const double wall = isRight ? mWidth : 0.0;
				const double out = isRight ? 1.0 : -1.0;
				const Direction facing = isRight ? Direction::Right : Direction::Left;
				plan.Placements.push_back({Part::WallOutlet, {x, wall, z}, facing, std::nullopt, *outletStyle});
				const std::size_t outlet = plan.Placements.size() - 1;
				const Endpoint entry{outlet, {x, wall - out * OutletPort, z}};
				plan.LightWires.push_back({Part::PowerLine, inside, entry});
				inside = entry;

				const double top = SideMeters(mColumns, isRight, EavesOf(plan)) - EavesThickness - FloodlightTop;
				const auto hang = [&](const Endpoint& from, std::int32_t tile) {
					const double along = (tile + 0.5) * TileMeters;
					plan.Placements.push_back({Part::Floodlight, {along, wall + out * FloodlightOut, top}, facing, std::nullopt, style});
					const Endpoint light{plan.Placements.size() - 1, {along, wall + out * (FloodlightOut + FloodlightPortOut), top + FloodlightPortZ}};
					plan.LightWires.push_back({Part::PowerLine, from, light});
					plan.MaxMegawatts += mCatalog.FloodlightMegawatts;
					return light;
				};
				const Endpoint exit{outlet, {x, wall + out * OutletPort, z}};
				const std::int32_t middle = static_cast<std::int32_t>(x / TileMeters);
				Endpoint previous = exit;
				for (std::int32_t tile = middle - 1; tile > 0; tile -= 2)
				{
					previous = hang(previous, tile);
				}
				previous = exit;
				for (std::int32_t tile = middle + 1; tile < plan.DepthTiles; tile += 2)
				{
					previous = hang(previous, tile);
				}
			}
		});
	}

	void AddInterior()
	{
		if (!Interiors()[mRequest.Interior].HasAisle)
		{
			return;
		}
		const auto place = [](Plan& plan, const std::vector<Placement>& parts, std::size_t style) {
			for (Placement part : parts)
			{
				part.Style = style;
				plan.Placements.push_back(part);
			}
		};
		Add(Decor::AisleFloor, Part::AisleFloor, true, [](Plan& plan, std::size_t style) { PaveAisle(plan, style); });
		Add(Decor::AisleRails, Part::AisleRail, true, [&](Plan& plan, std::size_t style) { place(plan, AisleRailsOf(plan), style); });
		if (!HasGallery(mPlan))
		{
			return;
		}
		const auto isOpen = [this](Part part) { return UsableStyle(mCatalog, mRequest.Style, part).has_value(); };
		Add(Decor::Gallery, Part::Catwalk, isOpen(Part::CatwalkTurn) && isOpen(Part::CatwalkStairs) && isOpen(Part::AisleRail), [&](Plan& plan, std::size_t style) { place(plan, GalleryOf(plan), style); });
	}

	void AddEntrance()
	{
		if (!Entrances()[mRequest.Entrance].HasForecourt)
		{
			return;
		}
		const std::optional<std::size_t> wall = UsableStyle(mCatalog, mRequest.Style, Part::Wall);
		Add(Decor::Gate, Part::Gate, wall.has_value(), [&](Plan& plan, std::size_t style) {
			const double y = mWidth - TileMeters / 2.0;
			plan.Placements.push_back({Part::Gate, {0.0, y, 0.0}, Direction::Front, std::nullopt, style});
			plan.Placements.push_back({Part::Wall, {0.0, y, WallMeters}, Direction::Front, std::nullopt, *wall});
		});
		const auto place = [](Plan& plan, std::vector<Placement> parts, std::size_t style) {
			for (Placement& part : parts)
			{
				part.Style = style;
				plan.Placements.push_back(part);
			}
		};
		Add(Decor::Containers, Part::Container, mPlan.ForecourtMeters > 0.0, [&](Plan& plan, std::size_t style) {
			place(plan, ContainersOf(plan), style);
			place(plan, ContainerFloorOf(plan), 0);
			if (mCatalog.Unlocked[SlotOf(0, Part::YellowLine)])
			{
				const std::vector<BeamLine> lines = YardLinesOf(plan);
				plan.Beams.insert(plan.Beams.end(), lines.begin(), lines.end());
			}
		});
		const std::vector<Placement> signs = PortSignsOf(mPlan, mRequest, mCatalog);
		if (!signs.empty())
		{
			Add(Decor::PortSigns, Part::InletSign, UsableStyle(mCatalog, mRequest.Style, Part::OutletSign).has_value(), [&](Plan& plan, std::size_t style) { place(plan, signs, style); });
		}
	}

	Plan Take() { return std::move(mPlan); }

private:
	// 조명이 없는 칸 가운데 굴뚝을 비켜 가는 가장 가까운 칸.
	double OutletX(const Plan& plan, double near) const
	{
		double best = TileMeters / 2.0;
		double shortest = std::numeric_limits<double>::max();
		for (std::int32_t tile = 0; tile < plan.DepthTiles; tile += 2)
		{
			const double x = (tile + 0.5) * TileMeters;
			const bool isOpen = std::any_of(plan.Openings.begin(), plan.Openings.end(), [&](const RoofOpening& hole) { return hole.X == tile; });
			if (!isOpen && std::abs(x - near) < shortest)
			{
				best = x;
				shortest = std::abs(x - near);
			}
		}
		return best;
	}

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

	// 굴뚝 앞쪽의 바닥에서 벨트와 파이프를 피한 자리.
	std::optional<Vector> FrontSpot(const Plan& plan, const Vector& from, const Vector& to) const
	{
		constexpr double Step = 0.5;
		constexpr double Clear = 1.5;
		std::optional<Vector> best;
		double shortest = std::numeric_limits<double>::max();
		for (double y = Clear; y < mWidth - TileMeters; y += Step)
		{
			const Vector top{FrontPoleX, y, PoleTop};
			const auto isNear = [&](const Connection& link) {
				const Vector& a = link.From.Position;
				const Vector& b = link.To.Position;
				const double length = std::hypot(b.X - a.X, b.Y - a.Y);
				const double share = length > 0.0 ? std::clamp(((top.X - a.X) * (b.X - a.X) + (y - a.Y) * (b.Y - a.Y)) / (length * length), 0.0, 1.0) : 0.0;
				return link.Kind != Part::PowerLine && std::hypot(a.X + (b.X - a.X) * share - top.X, a.Y + (b.Y - a.Y) * share - y) < Clear;
			};
			const double length = std::hypot(from.X - top.X, from.Y - y, from.Z - top.Z) + std::hypot(to.X - top.X, to.Y - y, to.Z - top.Z);
			if (length < shortest && IsUnderRoof(from, top) && IsUnderRoof(top, to) && std::none_of(plan.Connections.begin(), plan.Connections.end(), isNear))
			{
				best = Vector{top.X, y, 0.0};
				shortest = length;
			}
		}
		return best;
	}

	std::optional<Vector> RelaySpot(const Plan& plan, const Vector& firstPole, const Vector& from, const Vector& to) const
	{
		const auto distance = [](const Vector& a, const Vector& b) { return std::hypot(a.X - b.X, a.Y - b.Y, a.Z - b.Z); };
		// 혼합기와 포장기의 전봇대는 뒤에 있다 → 앞쪽 조명에서 거기로 이으면 전선이 몸체를 지난다.
		const bool isBehind = std::any_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return p.Kind == Part::Blender || p.Kind == Part::Packager; });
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
				const Vector spot{isBehind ? mDepth - pole.Position.X : pole.Position.X, pole.Position.Y + aside, pole.Position.Z};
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
	decorator.AddFacade();
	decorator.AddFloodlights();
	decorator.AddInterior();
	decorator.AddEntrance();
	return decorator.Take();
}
}
