#include "Interior.h"
#include "RecipeChoice.h"

#include <algorithm>

namespace FactoryArchitect
{
namespace
{
constexpr double PieceMeters = 4.0;
constexpr double GalleryZ = 4.0;
// 이보다 낮은 벨트는 통로 아래로 지난다.
constexpr double UnderGallery = 2.0;
constexpr double JunctionHalf = 2.0;
// 벽의 절반 두께만큼 안으로 들인 통로의 가운데.
constexpr double GalleryInset = PieceMeters / 2.0 + 0.25;
// 앞뒤 벽의 기둥은 1 m 안까지 들어온다.
constexpr double BackInset = PieceMeters / 2.0 + 1.0;
constexpr double StairsX = 5.0;
constexpr double RailInset = 6.0;
// 통로 쪽으로 튀어나온 기계 옆의 난간.
constexpr double NarrowRailInset = 4.6;
constexpr double BurnerHalf = 4.0;
constexpr double PipeHalf = 0.7;
// 구멍의 가장자리에서 난간의 절반 두께만큼 바닥 쪽으로 물린다.
constexpr double RailEdgeInset = 0.15;
constexpr std::int32_t RailsPerGap = 4;
constexpr std::int32_t OpeningTiles = 2;

double WidthOf(const Plan& plan) { return plan.WidthTiles * TileMeters; }
double DepthOf(const Plan& plan) { return plan.DepthTiles * TileMeters; }

// 기준점에서 몸체의 뒤쪽 끝까지. 통로 아래로 지나는 낮은 것은 없다.
std::optional<double> BackReach(Part part)
{
	switch (part)
	{
	case Part::Smelter:
	case Part::Constructor: return 5.0;
	case Part::Foundry:
	case Part::Packager: return 4.5;
	case Part::Assembler: return 7.5;
	case Part::Manufacturer: return 9.0;
	case Part::Blender:
	case Part::Converter: return 8.0;
	case Part::OilRefinery: return 11.0;
	case Part::ParticleAccelerator: return 12.0;
	case Part::QuantumEncoder: return 22.4;
	case Part::SmallStorage:
	case Part::LargeStorage: return 5.5;
	case Part::PowerPole: return 0.4;
	default: return std::nullopt;
	}
}

bool HasWideMachine(const Plan& plan)
{
	return std::any_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return p.Kind == Part::QuantumEncoder; });
}

// 난간 한 조각의 자리에 연소기나 파이프가 있는지.
bool IsRailBlocked(const Plan& plan, double fromX, double y)
{
	const auto hits = [&](const Vector& a, const Vector& b, double half) {
		return std::min(a.X, b.X) - half < fromX + PieceMeters && std::max(a.X, b.X) + half > fromX && std::min(a.Y, b.Y) - half < y + RailEdgeInset && std::max(a.Y, b.Y) + half > y - RailEdgeInset;
	};
	return std::any_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) { return p.Kind == Part::BiomassGenerator && hits(p.Position, p.Position, BurnerHalf); })
		|| std::any_of(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& link) { return link.Kind == Part::Pipe && hits(link.From.Position, link.To.Position, PipeHalf); });
}

bool IsBackFree(const Plan& plan)
{
	const double from = DepthOf(plan) - BackInset - PieceMeters / 2.0;
	return std::none_of(plan.Placements.begin(), plan.Placements.end(), [&](const Placement& p) {
		const std::optional<double> reach = BackReach(p.Kind);
		const bool isRaised = p.Kind == Part::Lift || ((p.Kind == Part::Merger || p.Kind == Part::Splitter) && p.Position.Z > UnderGallery);
		return Generates(p.Kind) || (reach && p.Position.X + *reach > from) || (isRaised && p.Position.X + JunctionHalf > from);
	}) && std::none_of(plan.Connections.begin(), plan.Connections.end(), [&](const Connection& link) {
		return (link.Kind == Part::Pipe || (link.Kind == Part::Belt && link.From.Position.Z > UnderGallery)) && std::max(link.From.Position.X, link.To.Position.X) > from;
	});
}
}

const std::vector<InteriorDefinition>& Interiors()
{
	static const std::vector<InteriorDefinition> interiors = {
		{L"기본"},
		{L"통로", true},
	};
	return interiors;
}

bool HasGallery(const Plan& plan) { return plan.Storeys == 1 && !HasWideMachine(plan); }

void PaveAisle(Plan& plan, std::size_t style)
{
	const double aisle = WidthOf(plan) - TileMeters;
	for (Placement& part : plan.Placements)
	{
		if (part.Kind == Part::Floor && part.Position.Y > aisle)
		{
			part.Kind = Part::AisleFloor;
			part.Style = style;
		}
	}
}

std::vector<Placement> AisleRailsOf(const Plan& plan)
{
	std::vector<Placement> rails;
	if (plan.Storeys == 1)
	{
		const double y = WidthOf(plan) - (HasWideMachine(plan) ? NarrowRailInset : RailInset);
		for (std::int32_t piece = 1; (piece + 1) * PieceMeters < DepthOf(plan); ++piece)
		{
			if (piece % RailsPerGap != 0 && !IsRailBlocked(plan, piece * PieceMeters, y))
			{
				rails.push_back({Part::AisleRail, {(piece + 0.5) * PieceMeters, y, 0.0}, Direction::Right});
			}
		}
		return rails;
	}
	double top = 0.0;
	for (const Placement& ramp : plan.Placements)
	{
		top = ramp.Kind == Part::Ramp ? std::max(top, ramp.Position.X + TileMeters / 2.0) : top;
	}
	if (top <= 0.0)
	{
		return rails;
	}
	const double front = top - OpeningTiles * TileMeters;
	for (std::int32_t storey = 1; storey < plan.Storeys; ++storey)
	{
		const double z = storey * plan.StoreyMeters;
		for (double x = front + PieceMeters / 2.0; x < top; x += PieceMeters)
		{
			rails.push_back({Part::AisleRail, {x, WidthOf(plan) - TileMeters - RailEdgeInset, z}, Direction::Right});
		}
		// 아래층에서는 위로 가는 비탈이 이 끝을 막고 있다.
		if (storey + 1 == plan.Storeys)
		{
			for (const double inset : {GalleryInset, GalleryInset + PieceMeters})
			{
				rails.push_back({Part::AisleRail, {front - RailEdgeInset, WidthOf(plan) - inset, z}, Direction::Front});
			}
		}
	}
	return rails;
}

std::vector<Placement> GalleryOf(const Plan& plan)
{
	const double side = WidthOf(plan) - GalleryInset;
	const double back = DepthOf(plan) - BackInset;
	const bool turns = IsBackFree(plan);
	std::vector<Placement> parts = {{Part::CatwalkStairs, {StairsX, side, 0.0}, Direction::Back}};
	for (double x = StairsX + PieceMeters; x < back; x += PieceMeters)
	{
		parts.push_back({Part::Catwalk, {x, side, GalleryZ}, Direction::Back});
	}
	if (!turns)
	{
		parts.push_back({Part::Catwalk, {back, side, GalleryZ}, Direction::Back});
		return parts;
	}
	// 기준 방향의 모퉁이는 앞과 오른쪽이 열려 있다. 돌리면 앞과 왼쪽이 열린다.
	parts.push_back({Part::CatwalkTurn, {back, side, GalleryZ}, Direction::Right});
	double y = side - PieceMeters;
	for (; y > GalleryInset; y -= PieceMeters)
	{
		parts.push_back({Part::Catwalk, {back, y, GalleryZ}, Direction::Right});
	}
	parts.push_back({Part::AisleRail, {back, y + PieceMeters / 2.0 + RailEdgeInset, GalleryZ}, Direction::Right});
	return parts;
}
}
