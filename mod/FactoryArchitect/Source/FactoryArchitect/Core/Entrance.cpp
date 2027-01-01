#include "Entrance.h"

#include "Facade.h"
#include "RecipeChoice.h"

#include <algorithm>
#include <iterator>

namespace FactoryArchitect
{
namespace
{
constexpr double ContainerAside = 5.25;
constexpr double ContainerHeight = 4.0;
constexpr std::int32_t YardTiles = 2;
constexpr double YardAside = 12.0;
constexpr double StackPitch = 12.0;
constexpr double HalfContainer = 5.5;
constexpr std::int32_t StackHeights[] = {2, 3, 1, 3, 2, 1};
constexpr std::int32_t HighestStack = 3;
// 빔은 굵기가 1 m 다. 바닥에 묻어 윗면만 조금 드러낸다.
constexpr double YardLineSink = 0.48;
constexpr double YardLineEnd = 0.5;
constexpr double YardLines[] = {3.5, 8.25};
constexpr double PortSignOut = 0.35;
constexpr double BeltSignZ = 3.4;
constexpr double OverPipe = 1.25;

std::vector<ItemId> RawItems(const Plan& plan, const Catalog& catalog, bool fluid)
{
	std::vector<ItemId> items;
	for (const RawFlow& raw : plan.Raws)
	{
		if (IsFluid(raw) == fluid)
		{
			items.push_back(catalog.Items[static_cast<std::size_t>(raw.Recipe)].In[raw.Input]);
		}
	}
	return items;
}
}

const std::vector<EntranceDefinition>& Entrances()
{
	static const std::vector<EntranceDefinition> entrances = {{L"기본"}, {L"앞마당", true}, {L"야적장", true, true}};
	return entrances;
}

ContainerSpace ContainerSpaceOf(const Plan& plan)
{
	return plan.HasYard ? ContainerSpace{plan.DepthTiles * TileMeters, YardTiles * TileMeters, HighestStack * ContainerHeight} : ContainerSpace{};
}

std::vector<Placement> ContainersOf(const Plan& plan)
{
	if (plan.HasYard)
	{
		std::vector<Placement> stacks;
		std::size_t order = 0;
		for (double x = 0.0; x + HalfContainer <= plan.DepthTiles * TileMeters; x += StackPitch)
		{
			const std::int32_t high = StackHeights[order++ % std::size(StackHeights)];
			for (std::int32_t level = 0; level < high; ++level)
			{
				stacks.push_back({Part::Container, {x, plan.WidthTiles * TileMeters + YardAside, level * ContainerHeight}, Direction::Front});
			}
		}
		return stacks;
	}
	const double y = plan.WidthTiles * TileMeters + ContainerAside;
	return {{Part::Container, {0.0, y, 0.0}, Direction::Front}, {Part::Container, {0.0, y, ContainerHeight}, Direction::Front}};
}

std::vector<Placement> ContainerFloorOf(const Plan& plan)
{
	if (plan.HasYard)
	{
		std::vector<Placement> floors;
		for (std::int32_t x = -1; x < plan.DepthTiles; ++x)
		{
			for (std::int32_t y = 0; y < YardTiles; ++y)
			{
				floors.push_back({Part::ForecourtFloor, {(x + 0.5) * TileMeters, (plan.WidthTiles + y + 0.5) * TileMeters, 0.0}});
			}
		}
		return floors;
	}
	const double y = plan.WidthTiles * TileMeters + ContainerYardMeters / 2.0;
	return {{Part::ForecourtFloor, {-TileMeters / 2.0, y, 0.0}}, {Part::ForecourtFloor, {TileMeters / 2.0, y, 0.0}}};
}

std::vector<BeamLine> YardLinesOf(const Plan& plan)
{
	std::vector<BeamLine> lines;
	if (plan.HasYard)
	{
		for (const double across : YardLines)
		{
			const double y = plan.WidthTiles * TileMeters + across;
			lines.push_back({Part::YellowLine, {YardLineEnd - TileMeters, y, -YardLineSink}, {plan.DepthTiles * TileMeters - YardLineEnd, y, -YardLineSink}});
		}
	}
	return SplitBeams(lines);
}

std::vector<Placement> PortSignsOf(const Plan& plan, const Request& request, const Catalog& catalog)
{
	std::vector<Placement> signs;
	const RecipeItems& made = catalog.Items[static_cast<std::size_t>(RecipeOf(request))];
	const auto add = [&](Part kind, const Vector& port, const Vector& inside, bool isPipe, ItemId item) {
		if (item != NoItem)
		{
			const bool isFront = port.X < 0.0;
			const double wall = isFront ? -PortSignOut : plan.DepthTiles * TileMeters + PortSignOut;
			// 원자력 발전소의 물 파이프는 벽을 비스듬히 지난다.
			const double pipe = port.Z + (inside.Z - port.Z) * (wall - port.X) / (inside.X - port.X);
			Placement sign{kind, {wall, port.Y, isPipe ? pipe + OverPipe : BeltSignZ}, isFront ? Direction::Front : Direction::Back};
			sign.Shows = item;
			signs.push_back(sign);
		}
	};
	for (const Part line : {Part::Belt, Part::Pipe})
	{
		const bool isPipe = line == Part::Pipe;
		std::vector<const Connection*> inlets;
		for (const Connection& link : plan.Connections)
		{
			if (link.Kind != line)
			{
				continue;
			}
			if (!link.From.Placement)
			{
				inlets.push_back(&link);
			}
			else if (!link.To.Placement)
			{
				// 폐기물만 앞으로 나온다.
				const bool isProduct = link.To.Position.X > 0.0 && isPipe == MakesFluid(request.Item);
				add(Part::OutletSign, link.To.Position, link.From.Position, isPipe, isProduct ? made.Out : made.Byproduct);
			}
		}
		std::sort(inlets.begin(), inlets.end(), [](const Connection* a, const Connection* b) { return a->From.Position.Y < b->From.Position.Y; });
		const std::vector<ItemId> raws = RawItems(plan, catalog, isPipe);
		for (std::size_t order = 0; order < inlets.size() && !raws.empty(); ++order)
		{
			add(Part::InletSign, inlets[order]->From.Position, inlets[order]->To.Position, isPipe, raws[order / static_cast<std::size_t>(plan.RepeatedStoreys) % raws.size()]);
		}
	}
	return signs;
}
}
