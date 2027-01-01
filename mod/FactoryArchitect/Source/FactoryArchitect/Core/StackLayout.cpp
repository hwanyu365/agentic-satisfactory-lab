#include "StackLayout.h"

#include "BeltRouter.h"
#include "RecipeChoice.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <mutex>
#include <numeric>
#include <utility>

namespace FactoryArchitect
{
namespace
{
constexpr double StackSlack = 1e-9;
constexpr double PortZ = 1.0;
constexpr double PowerZ = 4.0;
constexpr double OutsideMeters = 2.0;
constexpr double WallGap = 2.0;
constexpr double PoleHigh = 7.6;
constexpr double PoleHalf = 0.4;
// 앞벽과 첫 줄 사이, 마지막 줄과 뒷벽 사이에 벨트와 승강기가 지날 자리.
constexpr double StackFrontMeters = 6.0;
constexpr double StackBackMeters = 4.0;
// 재료가 둘인 기계 앞에서 두 벨트가 서로 넘을 자리. 들어가는 가장 넓은 것을 쓴다.
constexpr double Spares[] = {12.0, 8.0, 6.0, 4.0, 2.0, 0.0};
constexpr std::int32_t MostDepthTiles = 14;
constexpr std::int32_t MostWidthTiles = 12;
// 가장 좁은 것보다 이만큼 넓은 것까지 본다.
constexpr std::int32_t MoreWidthTiles = 5;
constexpr std::int32_t FirstOrders = 10;
constexpr std::int32_t MostOrders = 10;
// 길을 찾으며 살필 자리의 한도. 처음 하나를 찾을 때까지와, 더 좁은 것을 찾는 동안.
constexpr std::int64_t FindEffort = 8'000'000;
constexpr std::int64_t ShrinkEffort = 2'000'000;
// 첫 길들에서 이만큼 막히면 기계의 자리가 막은 것이라 순서를 바꿔도 나지 않는다.
constexpr std::int32_t MostHopeless = 4;
constexpr double FirstHold = 8.0;
constexpr double MoreHold = 3.0;
// 이보다 크면 고른 것을 바꿀 때마다 기다리게 된다.
constexpr std::int32_t MostMachines = 40;
constexpr std::size_t MostKept = 256;

// 줄 앞의 분배기 자리를 0 으로 보고 잰 거리.
struct MachineShape
{
	double Center;
	double Front;
	double Back;
	double Side;
	double Height;
	double In;
	double Out;
	double OutSide;
	double Pitch;
	// 줄 뒤의 병합기 자리까지.
	double Deep;
};

// 투입구가 줄 가운데에서 옆으로 떨어진 거리. 투입구보다 재료가 적으면 앞의 것을 비운다.
double InOffsetOf(Part machine, std::size_t inputs, std::size_t input)
{
	if (machine == Part::Manufacturer)
	{
		return -6.0 + 4.0 * static_cast<double>(4 - inputs + input);
	}
	return inputs > 1 ? (input == 0 ? -2.0 : 2.0) : 0.0;
}

MachineShape ShapeOf(Part machine)
{
	switch (machine)
	{
	case Part::Smelter: return {8.0, 5.0, 5.0, 2.5, 9.0, 3.0, 2.0, 0.0, 6.0, 16.0};
	case Part::Foundry: return {8.0, 5.5, 4.5, 5.0, 9.0, 3.0, 2.0, 2.0, 10.0, 16.0};
	case Part::Assembler: return {10.5, 8.5, 7.5, 4.5, 10.75, 6.0, 5.0, 0.0, 10.0, 20.0};
	case Part::Manufacturer: return {13.0, 11.0, 9.0, 9.0, 14.6, 8.75, 8.0, 0.0, 18.0, 24.0};
	default: return {8.0, 5.0, 5.0, 4.0, 8.0, 3.0, 3.0, 0.0, 8.0, 16.0};
	}
}

// 투입구가 격자에 놓이는 가운데.
double CenterAfter(double used, double pitch) { return std::ceil((used + pitch / 2.0) / BeltRouter::GridMeters - 1e-9) * BeltRouter::GridMeters; }

struct Unit
{
	std::size_t Step = 0;
	std::int32_t Copy = 0;
	std::int32_t Level = 0;
	double X = 0.0;
	double Y = 0.0;
	std::int32_t Storey = 0;
	std::size_t Placement = 0;
};

struct Column
{
	double X = 0.0;
	double Deep = 0.0;
	double Used = 0.0;
	std::vector<std::size_t> Units;
};

std::int32_t CopiesPerOutlet(const FlowTree& tree, double beltPerMinute);

std::vector<RecipeKind> RecipesOf(const FlowTree& tree)
{
	std::vector<RecipeKind> recipes;
	for (const FlowStep& step : tree.Steps)
	{
		recipes.push_back(step.Recipe);
	}
	return recipes;
}

class Stacker
{
public:
	Stacker(const FlowTree& tree, std::int32_t storeys, bool hasAisle, double beltPerMinute, std::int32_t mostTiles)
		: mTree(tree), mStoreyMeters(StackStoreyMetersOf(RecipesOf(tree))), mStoreys(storeys), mHasAisle(hasAisle), mBeltPerMinute(beltPerMinute), mMostTiles(mostTiles), mLevels(tree.Steps.size(), 0)
	{
		for (std::size_t step = tree.Steps.size(); step-- > 0;)
		{
			for (const FlowInput& input : tree.Steps[step].Inputs)
			{
				mLevels[step] = std::max(mLevels[step], input.Step ? mLevels[*input.Step] + 1 : 0);
			}
		}
		for (std::int32_t copy = 0; copy < tree.Copies; ++copy)
		{
			for (std::size_t step = 0; step < tree.Steps.size(); ++step)
			{
				mUnits.insert(mUnits.end(), static_cast<std::size_t>(tree.Steps[step].Machines), {step, copy, mLevels[step]});
			}
		}
		std::stable_sort(mUnits.begin(), mUnits.end(), [](const Unit& a, const Unit& b) { return a.Level < b.Level; });
	}

	std::optional<StackLayout> Run()
	{
		struct Size
		{
			std::int32_t Depth;
			std::int32_t Width;
		};
		const std::int32_t aisle = mHasAisle ? 1 : 0;
		// 계단은 1 m 마다 오르막이 있는 네 칸이고, 앞뒤로 설 자리가 있어야 한다.
		const std::int32_t leastDepth = mStoreys > 1 ? 2 + static_cast<std::int32_t>(mStoreyMeters / 4.0) : 3;
		std::vector<Size> sizes;
		for (std::int32_t depth = leastDepth; depth <= MostDepthTiles; ++depth)
		{
			for (std::int32_t width = std::max(2, OpeningsNeeded()); width <= MostWidthTiles; ++width)
			{
				if (Fill(depth, width))
				{
					sizes.push_back({depth, width});
					break;
				}
			}
			for (std::int32_t more = 1; more <= MoreWidthTiles && !sizes.empty() && sizes.back().Depth == depth && sizes.back().Width < MostWidthTiles; ++more)
			{
				sizes.push_back({depth, sizes.back().Width + 1});
			}
		}
		const auto costOf = [&](const Size& size) {
			const double sides[] = {static_cast<double>(size.Depth), static_cast<double>(size.Width + aisle)};
			return std::pair(size.Depth * (size.Width + aisle), std::abs(sides[0] - sides[1]));
		};
		std::stable_sort(sizes.begin(), sizes.end(), [&](const Size& a, const Size& b) { return costOf(a) < costOf(b); });
		std::erase_if(sizes, [&](const Size& size) { return costOf(size).first > mMostTiles; });
		const auto make = [&](const Size& size, std::int32_t orders) { return Fill(size.Depth, size.Width) ? Link(size.Depth, size.Width, orders) : std::nullopt; };
		// 한도의 절반을 쓰고도 못 찾으면 점점 크게 건너뛴다.
		std::optional<StackLayout> best;
		std::size_t found = 0;
		for (std::size_t skip = 1; found < sizes.size() && mEffort < FindEffort; found += skip, skip = mEffort * 2 < FindEffort ? 1 : skip * 2)
		{
			if (best = make(sizes[found], FirstOrders); best)
			{
				break;
			}
		}
		if (!best)
		{
			return std::nullopt;
		}
		const std::int64_t most = mEffort + ShrinkEffort;
		for (std::size_t index = 0; index < found && mEffort < most; ++index)
		{
			if (costOf(sizes[index]).first >= costOf(sizes[found]).first)
			{
				break;
			}
			if (std::optional<StackLayout> made = make(sizes[index], MostOrders))
			{
				return made;
			}
		}
		return best;
	}

private:
	const FlowStep& StepOf(const Unit& unit) const { return mTree.Steps[unit.Step]; }
	MachineShape ShapeOfUnit(const Unit& unit) const { return ShapeOf(FactsOf(StepOf(unit).Recipe).Machine); }

	// 벽 한 칸에 벨트 하나가 지난다.
	std::int32_t OpeningsNeeded() const
	{
		const std::vector<Wanted> wants = Wants(0.0, 1);
		const auto count = [&](bool Wanted::*isOpen) { return static_cast<std::int32_t>(std::count_if(wants.begin(), wants.end(), [&](const Wanted& want) { return want.*isOpen; })); };
		return std::max(count(&Wanted::FromAny), count(&Wanted::ToAny));
	}

	// 재료가 먼저 만들어지는 순서로 줄을 채운다.
	bool Fill(std::int32_t depthTiles, std::int32_t widthTiles)
	{
		return std::any_of(std::begin(Spares), std::end(Spares), [&](double spare) { return FillWith(depthTiles, widthTiles, spare); });
	}

	bool FillWith(std::int32_t depthTiles, std::int32_t widthTiles, double spare)
	{
		const double depth = depthTiles * TileMeters;
		const double width = widthTiles * TileMeters;
		mColumns.assign(static_cast<std::size_t>(mStoreys), {});
		std::int32_t storey = 0;
		for (std::size_t index = 0; index < mUnits.size();)
		{
			std::vector<Column>& columns = mColumns[static_cast<std::size_t>(storey)];
			Column column{columns.empty() ? StackFrontMeters : columns.back().X + columns.back().Deep + 2.0 * BeltRouter::GridMeters, 0.0, 0.0, {}};
			bool isSpared = false;
			while (index < mUnits.size())
			{
				const MachineShape shape = ShapeOfUnit(mUnits[index]);
				const double deep = std::max(column.Deep, shape.Deep);
				const double used = CenterAfter(column.Used, shape.Pitch) + shape.Pitch / 2.0;
				const bool needsSpare = !isSpared && StepOf(mUnits[index]).Inputs.size() > 1;
				const double x = column.X + (needsSpare ? spare : 0.0);
				if (used > width + StackSlack || x + deep + StackBackMeters > depth + StackSlack)
				{
					break;
				}
				isSpared = isSpared || needsSpare;
				column.X = x;
				column.Deep = deep;
				column.Used = used;
				column.Units.push_back(index++);
			}
			if (column.Units.empty())
			{
				if (++storey >= mStoreys)
				{
					return false;
				}
				continue;
			}
			columns.push_back(std::move(column));
		}
		for (std::int32_t level = 0; level < mStoreys; ++level)
		{
			for (const Column& column : mColumns[static_cast<std::size_t>(level)])
			{
				const double first = std::floor((width - column.Used) / 4.0) * 2.0;
				double used = 0.0;
				for (const std::size_t index : column.Units)
				{
					Unit& unit = mUnits[index];
					const MachineShape shape = ShapeOfUnit(unit);
					unit.X = column.X + shape.Center;
					const double center = CenterAfter(used, shape.Pitch);
					unit.Y = first + center;
					unit.Storey = level;
					used = center + shape.Pitch / 2.0;
				}
			}
		}
		return true;
	}

	struct Wanted
	{
		std::vector<GridPort> From;
		std::vector<GridPort> To;
		bool FromAny = false;
		bool ToAny = false;
		ItemId Item = NoItem;
		// To 마다의 양. 밖에서 받는 길에만 있다.
		std::vector<double> Loads;
		RecipeKind Recipe = RecipeKind::IronIngot;
		std::size_t Input = 0;
		double PerMinute() const { return std::accumulate(Loads.begin(), Loads.end(), 0.0); }
	};

	GridPoint GridAt(double x, double y, std::int32_t storey) const { return {static_cast<std::int32_t>(std::lround(x / BeltRouter::GridMeters)), static_cast<std::int32_t>(std::lround(y / BeltRouter::GridMeters)), storey * BeltRouter::LayersPerStorey}; }

	GridPort InOf(const Unit& unit, std::size_t input) const
	{
		const MachineShape shape = ShapeOfUnit(unit);
		const double y = unit.Y + InOffsetOf(FactsOf(StepOf(unit).Recipe).Machine, StepOf(unit).Inputs.size(), input);
		const double edge = std::floor((unit.X - shape.Front - 1.0) / BeltRouter::GridMeters) * BeltRouter::GridMeters;
		return {GridAt(edge, y, unit.Storey), Direction::Back, {unit.Placement, {unit.X - shape.In, y, unit.Storey * mStoreyMeters + PortZ}}};
	}

	GridPort OutOf(const Unit& unit) const
	{
		const MachineShape shape = ShapeOfUnit(unit);
		const double y = unit.Y + shape.OutSide;
		const double edge = std::ceil((unit.X + shape.Back + 1.0) / BeltRouter::GridMeters) * BeltRouter::GridMeters;
		return {GridAt(edge, y, unit.Storey), Direction::Back, {unit.Placement, {unit.X + shape.Out, y, unit.Storey * mStoreyMeters + PortZ}}};
	}

	std::vector<GridPort> Outside(double x, double end, std::int32_t widthTiles) const
	{
		std::vector<GridPort> ports;
		for (std::int32_t tile = 0; tile < widthTiles; ++tile)
		{
			const double y = (tile + 0.5) * TileMeters;
			ports.push_back({GridAt(x, y, 0), Direction::Back, {std::nullopt, {end, y, PortZ}}});
		}
		return ports;
	}

	std::vector<Wanted> Wants(double depth, std::int32_t widthTiles) const
	{
		std::vector<Wanted> made;
		std::vector<Wanted> outside;
		for (std::int32_t copy = 0; copy < mTree.Copies; ++copy)
		{
			for (std::size_t step = 0; step < mTree.Steps.size(); ++step)
			{
				for (std::size_t input = 0; input < mTree.Steps[step].Inputs.size(); ++input)
				{
					const FlowInput& need = mTree.Steps[step].Inputs[input];
					std::vector<GridPort> into;
					std::vector<GridPort> from;
					for (const Unit& unit : mUnits)
					{
						if (unit.Copy == copy && unit.Step == step)
						{
							into.push_back(InOf(unit, input));
						}
						else if (unit.Copy == copy && need.Step && unit.Step == *need.Step)
						{
							from.push_back(OutOf(unit));
						}
					}
					if (need.Step)
					{
						made.push_back({std::move(from), std::move(into), false, false, need.Item, {}});
						continue;
					}
					const auto shared = std::find_if(outside.begin(), outside.end(), [&](const Wanted& one) { return one.Item == need.Item && one.PerMinute() + need.PerMinute <= mBeltPerMinute + StackSlack; });
					Wanted& target = shared != outside.end() ? *shared : outside.emplace_back(Wanted{Outside(WallGap, -OutsideMeters, widthTiles), {}, true, false, need.Item, {}, mTree.Steps[step].Recipe, need.Slot});
					target.To.insert(target.To.end(), into.begin(), into.end());
					target.Loads.insert(target.Loads.end(), into.size(), need.PerMinute / static_cast<double>(into.size()));
				}
			}
		}
		std::vector<Wanted> out;
		const std::int32_t perBelt = CopiesPerOutlet(mTree, mBeltPerMinute);
		for (std::int32_t copy = 0; copy < mTree.Copies; ++copy)
		{
			if (copy % perBelt == 0)
			{
				out.push_back({{}, Outside(depth - WallGap, depth + OutsideMeters, widthTiles), false, true, NoItem, {}});
			}
			for (const Unit& unit : mUnits)
			{
				if (unit.Copy == copy && unit.Step == 0)
				{
					out.back().From.push_back(OutOf(unit));
				}
			}
		}
		outside.insert(outside.end(), std::make_move_iterator(made.rbegin()), std::make_move_iterator(made.rend()));
		outside.insert(outside.end(), std::make_move_iterator(out.begin()), std::make_move_iterator(out.end()));
		return outside;
	}

	std::optional<StackLayout> Link(std::int32_t depthTiles, std::int32_t widthTiles, std::int32_t orders)
	{
		const double depth = depthTiles * TileMeters;
		const double width = widthTiles * TileMeters;
		StackLayout base;
		base.DepthTiles = depthTiles;
		base.WidthTiles = widthTiles + (mHasAisle ? 1 : 0);
		std::vector<RouteBox> bodies;
		for (Unit& unit : mUnits)
		{
			const MachineShape shape = ShapeOfUnit(unit);
			const double z = unit.Storey * mStoreyMeters;
			unit.Placement = base.Placements.size();
			base.Placements.push_back({FactsOf(StepOf(unit).Recipe).Machine, {unit.X, unit.Y, z}, Direction::Back, StepOf(unit).Recipe});
			bodies.push_back({unit.X - shape.Front, unit.X + shape.Back, unit.Y - shape.Side, unit.Y + shape.Side, z, z + shape.Height});
		}
		AddPower(base, bodies, width);
		const double high = mStoreys * mStoreyMeters;
		constexpr double Thick = 4.0;
		bodies.push_back({-Thick, 0.0, -Thick, width + Thick, 0.0, high});
		bodies.push_back({depth, depth + Thick, -Thick, width + Thick, 0.0, high});
		bodies.push_back({-Thick, depth + Thick, -Thick, 0.0, 0.0, high});
		bodies.push_back({-Thick, depth + Thick, width, width + Thick, 0.0, high});
		std::vector<Wanted> wants = Wants(depth, widthTiles);
		// 앞의 크기에서 막혔던 길은 다음 크기에서도 먼저 낸다.
		std::vector<std::size_t>& order = mOrder;
		std::erase_if(order, [&](std::size_t index) { return index >= wants.size(); });
		for (std::size_t index = order.size(); index < wants.size(); ++index)
		{
			order.push_back(index);
		}
		std::vector<double> holds(wants.size(), FirstHold);
		std::int32_t hopeless = 0;
		for (std::int32_t round = 0; round < orders && hopeless < MostHopeless; ++round)
		{
			BeltRouter router(depth, width, mStoreys, mStoreyMeters);
			for (const RouteBox& body : bodies)
			{
				router.Block(body);
			}
			StackLayout made = base;
			std::size_t failed = order.size();
			for (std::size_t place = 0; place < order.size(); ++place)
			{
				Wanted& want = wants[order[place]];
				std::vector<PortHold> held;
				for (std::size_t later = place + 1; later < order.size(); ++later)
				{
					const Wanted& other = wants[order[later]];
					for (const GridPort& port : other.FromAny ? std::vector<GridPort>{} : other.From)
					{
						held.push_back({port.At, Direction::Back, holds[order[later]]});
					}
					for (const GridPort& port : other.ToAny ? std::vector<GridPort>{} : other.To)
					{
						held.push_back({port.At, Direction::Front, holds[order[later]]});
					}
				}
				router.Hold(held);
				const std::optional<std::size_t> chosen = router.Connect(want.From, want.To, want.FromAny, want.ToAny);
				if (!chosen)
				{
					failed = place;
					break;
				}
				if (want.FromAny)
				{
					const double y = want.From[*chosen].Port.Position.Y;
					made.Inlets.push_back({want.Item, want.Recipe, want.Input, want.PerMinute(), y});
				}
				if (want.ToAny)
				{
					made.OutletYs.push_back(want.To[*chosen].Port.Position.Y);
				}
			}
			mEffort += router.Effort();
			if (failed == order.size())
			{
				if (!router.Emit(made.Placements, made.Connections))
				{
					return std::nullopt;
				}
				std::sort(made.Inlets.begin(), made.Inlets.end(), [](const StackInlet& a, const StackInlet& b) { return a.Y < b.Y; });
				return made;
			}
			hopeless += failed <= 1 ? 1 : 0;
			Wanted& stuck = wants[order[failed]];
			// 아무것도 없는 자리에서도 갈라지지 못하면 입구를 나눈다.
			if (failed == 0 && stuck.FromAny && stuck.To.size() > 1)
			{
				const std::ptrdiff_t half = static_cast<std::ptrdiff_t>(stuck.To.size() / 2);
				Wanted rest{stuck.From, {stuck.To.begin() + half, stuck.To.end()}, true, false, stuck.Item, {stuck.Loads.begin() + half, stuck.Loads.end()}, stuck.Recipe, stuck.Input};
				stuck.To.resize(static_cast<std::size_t>(half));
				stuck.Loads.resize(static_cast<std::size_t>(half));
				order.insert(order.begin() + 1, wants.size());
				wants.push_back(std::move(rest));
				holds.push_back(FirstHold);
				continue;
			}
			// 막힌 길을 먼저 내고, 그 앞을 더 비운다.
			holds[order[failed]] *= MoreHold;
			std::rotate(order.begin(), order.begin() + static_cast<std::ptrdiff_t>(failed), order.begin() + static_cast<std::ptrdiff_t>(failed) + 1);
		}
		return std::nullopt;
	}

	void AddPower(StackLayout& layout, std::vector<RouteBox>& bodies, double width) const
	{
		std::optional<std::size_t> previous;
		const auto top = [&](std::size_t pole) {
			const Vector& at = layout.Placements[pole].Position;
			return Endpoint{pole, {at.X, at.Y, at.Z + PoleTop}};
		};
		const auto add = [&](double x, double y, double z) {
			const std::size_t pole = layout.Placements.size();
			layout.Placements.push_back({Part::PowerPole, {x, y, z}});
			bodies.push_back({x - PoleHalf, x + PoleHalf, y - PoleHalf, y + PoleHalf, z, z + PoleHigh});
			if (previous)
			{
				layout.Connections.push_back({Part::PowerLine, top(*previous), top(pole)});
			}
			previous = pole;
			return pole;
		};
		for (std::int32_t storey = 0; storey < mStoreys; ++storey)
		{
			const double z = storey * mStoreyMeters;
			previous = storey > 0 ? std::optional(layout.StoreyPoles.back()) : std::nullopt;
			layout.StoreyPoles.push_back(add(PoleHalf + 0.1, width - PoleHalf - 0.1, z));
			bool isUpward = false;
			for (const Column& column : mColumns[static_cast<std::size_t>(storey)])
			{
				std::vector<std::vector<std::size_t>> groups;
				for (std::size_t index = 0; index < column.Units.size(); ++index)
				{
					if (index % 2 == 0)
					{
						groups.emplace_back();
					}
					groups.back().push_back(column.Units[index]);
				}
				if (!isUpward)
				{
					std::reverse(groups.begin(), groups.end());
				}
				isUpward = !isUpward;
				for (const std::vector<std::size_t>& group : groups)
				{
					const Unit& first = mUnits[group.front()];
					const MachineShape shape = ShapeOfUnit(first);
					double back = 0.0;
					for (const std::size_t index : group)
					{
						back = std::max(back, mUnits[index].X + ShapeOfUnit(mUnits[index]).Back);
					}
					const std::size_t pole = add(back + PoleHalf, std::min(first.Y + shape.Side, width - PoleHalf - 0.1), z);
					for (const std::size_t index : group)
					{
						const Unit& unit = mUnits[index];
						// 제조기의 전력 연결구는 한쪽 옆에 있다.
						const bool isManufacturer = FactsOf(StepOf(unit).Recipe).Machine == Part::Manufacturer;
						const Vector socket = isManufacturer ? Vector{unit.X + 4.95, unit.Y - 8.4, z + 10.15} : Vector{unit.X, unit.Y, z + PowerZ};
						layout.Connections.push_back({Part::PowerLine, top(pole), {unit.Placement, socket}});
					}
				}
			}
		}
	}

	const FlowTree& mTree;
	double mStoreyMeters;
	std::int32_t mStoreys;
	bool mHasAisle;
	double mBeltPerMinute;
	std::int32_t mMostTiles;
	std::vector<std::int32_t> mLevels;
	std::vector<Unit> mUnits;
	std::vector<std::vector<Column>> mColumns;
	std::int64_t mEffort = 0;
	std::vector<std::size_t> mOrder;
};

std::int32_t CopiesPerOutlet(const FlowTree& tree, double beltPerMinute) { return std::clamp(static_cast<std::int32_t>(std::floor(beltPerMinute / tree.Steps.front().PerMinute + StackSlack)), 1, tree.Copies); }

// 가장 먼저 막히는 기계나 벨트까지.
double ScaleOf(const StackPick& pick, const Catalog& catalog)
{
	double scale = pick.BeltPerMinute / (pick.Tree.Steps.front().PerMinute * CopiesPerOutlet(pick.Tree, pick.BeltPerMinute));
	for (const FlowStep& step : pick.Tree.Steps)
	{
		scale = std::min({scale, step.Machines * MachineRateOf(step.Recipe, catalog) / step.PerMinute, pick.BeltPerMinute / step.PerMinute});
		for (const FlowInput& input : step.Inputs)
		{
			scale = std::min(scale, pick.BeltPerMinute / input.PerMinute);
		}
	}
	for (const StackInlet& inlet : pick.Layout.Inlets)
	{
		scale = std::min(scale, pick.BeltPerMinute / inlet.PerMinute);
	}
	return std::max(1.0, scale);
}
}

namespace
{
std::vector<double> KeyOf(const FlowTree& tree, std::int32_t storeys, bool hasAisle, double beltPerMinute, std::int32_t mostTiles)
{
	std::vector<double> key{static_cast<double>(storeys), hasAisle ? 1.0 : 0.0, beltPerMinute, static_cast<double>(mostTiles), static_cast<double>(tree.Copies)};
	for (const FlowStep& step : tree.Steps)
	{
		key.insert(key.end(), {static_cast<double>(step.Recipe), step.PerMinute, static_cast<double>(step.Machines), static_cast<double>(step.Inputs.size())});
		for (const FlowInput& input : step.Inputs)
		{
			key.insert(key.end(), {static_cast<double>(input.Item), input.PerMinute, static_cast<double>(input.Slot), input.Step ? static_cast<double>(*input.Step) : -1.0});
		}
	}
	return key;
}
// 화면을 고칠 때마다 같은 것을 여러 번 묻고, 큰 공장은 한 번에 1초가 넘게 걸린다.
class KeptLayouts
{
public:
	// 바깥이 비어 있으면 찾은 적이 없고, 안이 비어 있으면 찾았지만 자리가 없다.
	std::optional<std::optional<StackLayout>> Find(const std::vector<double>& key)
	{
		const std::scoped_lock lock(mMutex);
		const auto known = std::find_if(mLayouts.begin(), mLayouts.end(), [&](const auto& one) { return one.first == key; });
		if (known == mLayouts.end())
		{
			return std::nullopt;
		}
		return std::optional<std::optional<StackLayout>>(std::in_place, known->second);
	}

	void Add(std::vector<double> key, const std::optional<StackLayout>& layout)
	{
		const std::scoped_lock lock(mMutex);
		if (mLayouts.size() >= MostKept)
		{
			mLayouts.pop_front();
		}
		mLayouts.emplace_back(std::move(key), layout);
	}

private:
	std::mutex mMutex;
	std::deque<std::pair<std::vector<double>, std::optional<StackLayout>>> mLayouts;
};

KeptLayouts& Kept()
{
	static KeptLayouts kept;
	return kept;
}
}

double StackStoreyMetersOf(const std::vector<RecipeKind>& recipes)
{
	const bool isManufacturing = std::any_of(recipes.begin(), recipes.end(), [](RecipeKind recipe) { return FactsOf(recipe).Machine == Part::Manufacturer; });
	return isManufacturing ? ManufacturerStackStoreyMeters : StackStoreyMeters;
}

std::optional<StackLayout> StackLayoutOf(const FlowTree& tree, std::int32_t storeys, bool hasAisle, double beltPerMinute, std::int32_t mostTiles)
{
	std::vector<double> key = KeyOf(tree, storeys, hasAisle, beltPerMinute, mostTiles);
	if (std::optional<std::optional<StackLayout>> known = Kept().Find(key))
	{
		return std::move(*known);
	}
	std::optional<StackLayout> layout = Stacker(tree, storeys, hasAisle, beltPerMinute, mostTiles).Run();
	Kept().Add(std::move(key), layout);
	return layout;
}

double MachineRateOf(RecipeKind recipe, const Catalog& catalog)
{
	const ProductionRecipe& facts = *catalog.Recipes[static_cast<std::size_t>(recipe)];
	return facts.OutputPerCycle * 60.0 / facts.DurationSeconds;
}

std::optional<StackPick> FlowFor(const Request& request, const Catalog& catalog)
{
	std::optional<StackPick> best;
	for (std::size_t grade = 0; grade <= catalog.FasterBelts.size(); ++grade)
	{
		if (grade > 0 && !catalog.FasterBelts[grade - 1].Unlocked)
		{
			continue;
		}
		const double perMinute = grade == 0 ? catalog.BeltPerMinute : catalog.FasterBelts[grade - 1].PerMinute;
		std::optional<FlowTree> tree = FlowTreeOf(request, request.InsideSteps, catalog, perMinute);
		if (tree && (!best || tree->Copies < best->Tree.Copies))
		{
			best = StackPick{std::move(*tree), grade, perMinute};
		}
	}
	return best;
}

std::int32_t MostInsideLines(const Request& request, const Catalog& catalog)
{
	const RecipeKind last = RecipeOf(request);
	if (!catalog.Recipes[static_cast<std::size_t>(last)])
	{
		return 1;
	}
	Request one = request;
	std::int32_t lines = 1;
	for (; lines < MostMachines; ++lines)
	{
		one.PerMinute = MachineRateOf(last, catalog) * (lines + 1);
		const std::optional<StackPick> flow = FlowFor(one, catalog);
		if (!flow || flow->Tree.Machines > MostMachines)
		{
			break;
		}
	}
	return lines;
}

namespace
{
// find 는 StackLayoutOf 와 같은 것을 받는다.
std::variant<StackPick, TooLarge> PickWith(const Request& request, const Catalog& catalog, const auto& find)
{
	const auto pickAt = [&](double perMinute) {
		Request one = request;
		one.PerMinute = perMinute;
		std::optional<StackPick> pick = FlowFor(one, catalog);
		if (!pick || pick->Tree.Machines > MostMachines)
		{
			return std::optional<StackPick>();
		}
		std::int32_t tiles = std::numeric_limits<std::int32_t>::max();
		bool isFound = false;
		// 높은 것부터 찾으면 낮은 것은 그보다 넓은 크기를 보지 않아도 된다.
		for (std::int32_t storeys = StoreysOf(request); storeys >= 1; --storeys)
		{
			if (std::optional<StackLayout> layout = find(pick->Tree, storeys, request.WithBuilding || storeys > 1, pick->BeltPerMinute, tiles))
			{
				pick->Storeys = storeys;
				pick->Layout = std::move(*layout);
				tiles = pick->Layout.DepthTiles * pick->Layout.WidthTiles;
				isFound = true;
			}
		}
		if (!isFound)
		{
			return std::optional<StackPick>();
		}
		pick->Scale = ScaleOf(*pick, catalog);
		return pick;
	};
	if (std::optional<StackPick> pick = pickAt(request.PerMinute))
	{
		return std::move(*pick);
	}
	const double line = MachineRateOf(RecipeOf(request), catalog);
	std::int32_t lines = std::min(MostInsideLines(request, catalog), static_cast<std::int32_t>(std::min(std::ceil(request.PerMinute / line - StackSlack) - 1.0, static_cast<double>(MostMachines))));
	for (; lines > 0; lines -= std::max(1, lines / 4))
	{
		if (pickAt(line * lines))
		{
			return TooLarge{line * lines};
		}
	}
	for (double part = std::min(line, request.PerMinute) / 2.0; part > line / 16.0; part /= 2.0)
	{
		if (pickAt(part))
		{
			return TooLarge{part};
		}
	}
	return TooLarge{};
}
}

std::variant<StackPick, TooLarge> PickStack(const Request& request, const Catalog& catalog) { return PickWith(request, catalog, StackLayoutOf); }

bool IsStackKnown(const Request& request, const Catalog& catalog)
{
	bool isKnown = true;
	PickWith(request, catalog, [&](const FlowTree& tree, std::int32_t storeys, bool hasAisle, double beltPerMinute, std::int32_t mostTiles) {
		const std::optional<std::optional<StackLayout>> known = isKnown ? Kept().Find(KeyOf(tree, storeys, hasAisle, beltPerMinute, mostTiles)) : std::nullopt;
		isKnown = known.has_value();
		return known.value_or(std::nullopt);
	});
	return isKnown;
}
}
