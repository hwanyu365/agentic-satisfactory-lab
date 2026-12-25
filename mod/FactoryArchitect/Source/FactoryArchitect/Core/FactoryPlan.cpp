#include "FactoryPlan.h"

#include <algorithm>
#include <cmath>

namespace FactoryArchitect
{
namespace
{
constexpr double SplitterX = 4.0;
constexpr double SmelterX = 13.0;
constexpr double ConstructorX = 27.0;
constexpr double StageMeters = 14.0;
constexpr double PoleX = 20.0;
constexpr double MergerGap = 9.0;
constexpr double BeltZ = 1.0;
constexpr double MachineIn = 3.0;
constexpr double SmelterOut = 2.0;
constexpr double ConstructorOut = 3.0;
constexpr double JunctionPort = 1.0;
constexpr double BeltOverhang = 2.0;
constexpr double PoleTop = 7.0;
constexpr double WallMeters = 4.0;
constexpr double LowWallMeters = 1.0;
constexpr std::int32_t WallRows = 3;
constexpr std::int32_t DoorRows = 2;
constexpr double RoofRise = 2.0;

std::size_t Index(Part part) { return static_cast<std::size_t>(part); }
std::size_t Index(RecipeKind recipe) { return static_cast<std::size_t>(recipe); }

std::vector<RecipeKind> StagesOf(Product product)
{
	switch (product)
	{
	case Product::IronPlate: return {RecipeKind::IronIngot, RecipeKind::IronPlate};
	case Product::IronRod: return {RecipeKind::IronIngot, RecipeKind::IronRod};
	default: return {RecipeKind::IronIngot, RecipeKind::IronRod, RecipeKind::Screw};
	}
}

struct LineRates
{
	double Product = 0.0;
	double Ore = 0.0;
};

LineRates RatesOf(const std::vector<RecipeKind>& stages, const Catalog& catalog)
{
	double flow = catalog.BeltPerMinute;
	double productPerOre = 1.0;
	for (const RecipeKind stage : stages)
	{
		const ProductionRecipe& recipe = *catalog.Recipes[Index(stage)];
		const double ratio = recipe.OutputPerCycle / recipe.InputPerCycle;
		const double consumed = std::min(flow, 60.0 / recipe.DurationSeconds * recipe.InputPerCycle);
		flow = std::min(catalog.BeltPerMinute, consumed * ratio);
		productPerOre *= ratio;
	}
	return {flow, flow / productPerOre};
}

double Length(const Connection& connection)
{
	const Vector& a = connection.From.Position;
	const Vector& b = connection.To.Position;
	return std::hypot(b.X - a.X, b.Y - a.Y, b.Z - a.Z);
}

void AddCost(std::vector<ItemAmount>& total, const std::vector<ItemAmount>& cost, std::int32_t times)
{
	for (const ItemAmount& item : cost)
	{
		const auto found = std::find_if(total.begin(), total.end(), [&](const ItemAmount& t) { return t.Item == item.Item; });
		if (found != total.end())
		{
			found->Amount += item.Amount * times;
		}
		else if (item.Amount * times > 0)
		{
			total.push_back({item.Item, item.Amount * times});
		}
	}
}

std::int32_t AmountOf(const std::vector<ItemAmount>& items, ItemId id)
{
	std::int32_t amount = 0;
	for (const ItemAmount& item : items)
	{
		amount += item.Item == id ? item.Amount : 0;
	}
	return amount;
}

class Builder
{
public:
	Builder(Plan& plan, const Catalog& catalog, const std::vector<RecipeKind>& stages) : mPlan(plan), mCatalog(catalog), mStages(stages) {}

	void AddEquipment(double orePerLine, double productPerLine)
	{
		const std::int32_t lines = mPlan.Lines;
		std::vector<std::vector<std::size_t>> machines(static_cast<std::size_t>(lines));
		for (std::int32_t line = 0; line < lines; ++line)
		{
			for (std::size_t stage = 0; stage < mStages.size(); ++stage)
			{
				const Part kind = stage == 0 ? Part::Smelter : Part::Constructor;
				machines[static_cast<std::size_t>(line)].push_back(Place(kind, {MachineX(stage), CenterY(line), 0.0}, Direction::Back, mStages[stage]));
			}
		}
		for (const std::vector<std::size_t>& chain : machines)
		{
			for (std::size_t stage = 1; stage < chain.size(); ++stage)
			{
				Belt(OutOf(chain[stage - 1]), Into(chain[stage]));
			}
		}
		AddInlets(machines, LinesPerBelt(Part::Splitter, orePerLine));
		AddOutlets(machines, LinesPerBelt(Part::Merger, productPerLine));
		AddPower(machines);
	}

	void AddShell(bool withWindows)
	{
		if (!Has(Part::Floor))
		{
			return;
		}
		for (std::int32_t x = 0; x < mPlan.DepthTiles; ++x)
		{
			for (std::int32_t y = 0; y < mPlan.WidthTiles; ++y)
			{
				Place(Part::Floor, {CenterY(x), CenterY(y), 0.0});
			}
		}
		if (!Has(Part::Wall))
		{
			return;
		}
		AddWalls(withWindows);
		if (!Has(Part::SlopedRoof))
		{
			return;
		}
		AddRoof();
		if (Has(Part::TriangleHighLeft) && Has(Part::TriangleHighRight) && Has(Part::LowWall))
		{
			AddGable(0.0, Direction::Front);
			AddGable(mPlan.DepthTiles * TileMeters, Direction::Back);
		}
	}

private:
	static double CenterY(std::int32_t tile) { return (tile + 0.5) * TileMeters; }
	static double MachineX(std::size_t stage) { return stage == 0 ? SmelterX : ConstructorX + static_cast<double>(stage - 1) * StageMeters; }

	bool Has(Part part) const { return mCatalog.Unlocked[Index(part)]; }

	std::size_t Place(Part kind, const Vector& position, Direction facing = Direction::Back, std::optional<RecipeKind> recipe = std::nullopt)
	{
		mPlan.Placements.push_back({kind, position, facing, recipe});
		return mPlan.Placements.size() - 1;
	}

	Endpoint At(std::size_t placement, double dx, double dy, double dz) const
	{
		const Vector& p = mPlan.Placements[placement].Position;
		return {placement, {p.X + dx, p.Y + dy, p.Z + dz}};
	}

	Endpoint Into(std::size_t machine) const { return At(machine, -MachineIn, 0.0, BeltZ); }
	Endpoint OutOf(std::size_t machine) const
	{
		return At(machine, mPlan.Placements[machine].Kind == Part::Smelter ? SmelterOut : ConstructorOut, 0.0, BeltZ);
	}

	void Belt(const Endpoint& from, const Endpoint& to) { mPlan.Connections.push_back({Part::Belt, from, to}); }
	void Wire(const Endpoint& from, const Endpoint& to) { mPlan.Connections.push_back({Part::PowerLine, from, to}); }

	std::size_t LinesPerBelt(Part junction, double perLine) const
	{
		return Has(junction) ? static_cast<std::size_t>(std::max(1.0, std::floor(mCatalog.BeltPerMinute / perLine + 1e-9))) : 1;
	}

	void AddInlets(const std::vector<std::vector<std::size_t>>& machines, std::size_t groupSize)
	{
		for (std::size_t first = 0; first < machines.size(); first += groupSize)
		{
			const std::size_t end = std::min(first + groupSize, machines.size());
			const double y = CenterY(static_cast<std::int32_t>(first));
			const Endpoint outside{std::nullopt, {-BeltOverhang, y, BeltZ}};
			mInletTiles.push_back(static_cast<std::int32_t>(first));
			if (end - first == 1)
			{
				Belt(outside, Into(machines[first].front()));
				continue;
			}
			std::size_t previous = 0;
			for (std::size_t line = first; line < end; ++line)
			{
				const bool isFirst = line == first;
				const std::size_t splitter = Place(Part::Splitter, {SplitterX, CenterY(static_cast<std::int32_t>(line)), BeltZ}, isFirst ? Direction::Back : Direction::Right);
				if (isFirst)
				{
					Belt(outside, At(splitter, -JunctionPort, 0.0, 0.0));
				}
				else
				{
					Belt(At(previous, 0.0, JunctionPort, 0.0), At(splitter, 0.0, -JunctionPort, 0.0));
				}
				Belt(At(splitter, JunctionPort, 0.0, 0.0), Into(machines[line].front()));
				previous = splitter;
			}
		}
	}

	void AddOutlets(const std::vector<std::vector<std::size_t>>& machines, std::size_t groupSize)
	{
		const double x = MachineX(mStages.size() - 1) + MergerGap;
		for (std::size_t first = 0; first < machines.size(); first += groupSize)
		{
			const std::size_t end = std::min(first + groupSize, machines.size());
			const double y = CenterY(static_cast<std::int32_t>(first));
			const Endpoint outside{std::nullopt, {mPlan.DepthTiles * TileMeters + BeltOverhang, y, BeltZ}};
			mOutletTiles.push_back(static_cast<std::int32_t>(first));
			if (end - first == 1)
			{
				Belt(OutOf(machines[first].back()), outside);
				continue;
			}
			std::size_t previous = 0;
			for (std::size_t line = first; line < end; ++line)
			{
				const bool isFirst = line == first;
				const std::size_t merger = Place(Part::Merger, {x, CenterY(static_cast<std::int32_t>(line)), BeltZ}, isFirst ? Direction::Back : Direction::Left);
				if (isFirst)
				{
					Belt(At(merger, JunctionPort, 0.0, 0.0), outside);
				}
				else
				{
					Belt(At(merger, 0.0, -JunctionPort, 0.0), At(previous, 0.0, JunctionPort, 0.0));
				}
				Belt(OutOf(machines[line].back()), At(merger, -JunctionPort, 0.0, 0.0));
				previous = merger;
			}
		}
	}

	void AddPower(const std::vector<std::vector<std::size_t>>& machines)
	{
		std::size_t firstOfRow = 0;
		for (std::size_t row = 0; row + 1 < mStages.size(); ++row)
		{
			std::size_t previous = 0;
			for (std::size_t line = 0; line < machines.size(); ++line)
			{
				const double y = static_cast<double>(line + 1) * TileMeters;
				const std::size_t pole = Place(Part::PowerPole, {PoleX + static_cast<double>(row) * StageMeters, y, 0.0});
				if (line > 0)
				{
					Wire(Top(previous), Top(pole));
				}
				else if (row > 0)
				{
					Wire(Top(firstOfRow), Top(pole));
				}
				if (line == 0)
				{
					firstOfRow = pole;
				}
				if (row == 0)
				{
					Wire(Top(pole), At(machines[line][0], 0.0, 0.0, WallMeters));
					mPlan.ExternalPowerPole = pole;
				}
				Wire(Top(pole), At(machines[line][row + 1], 0.0, 0.0, WallMeters));
				previous = pole;
			}
		}
	}

	Endpoint Top(std::size_t pole) const { return At(pole, 0.0, 0.0, PoleTop); }

	void AddWalls(bool withWindows)
	{
		const double depth = mPlan.DepthTiles * TileMeters;
		const double width = mPlan.WidthTiles * TileMeters;
		for (std::int32_t row = 0; row < WallRows; ++row)
		{
			const double z = row * WallMeters;
			const Part kind = row == WallRows - 1 && withWindows ? Part::WindowWall : Part::Wall;
			for (std::int32_t x = 0; x < mPlan.DepthTiles; ++x)
			{
				Place(kind, {CenterY(x), 0.0, z}, Direction::Left);
				Place(kind, {CenterY(x), width, z}, Direction::Right);
			}
			for (std::int32_t y = 0; y < mPlan.WidthTiles; ++y)
			{
				const bool isDoor = y == mPlan.WidthTiles - 1 && row < DoorRows;
				if (!isDoor)
				{
					EndWall(kind, {0.0, CenterY(y), z}, Direction::Front, row == 0 && Contains(mInletTiles, y));
				}
				EndWall(kind, {depth, CenterY(y), z}, Direction::Back, row == 0 && Contains(mOutletTiles, y));
			}
		}
	}

	void EndWall(Part kind, const Vector& position, Direction facing, bool hasBelt)
	{
		if (!hasBelt)
		{
			Place(kind, position, facing);
		}
		else if (Has(Part::BeltWall))
		{
			Place(Part::BeltWall, position, facing);
		}
	}

	static bool Contains(const std::vector<std::int32_t>& tiles, std::int32_t tile)
	{
		return std::find(tiles.begin(), tiles.end(), tile) != tiles.end();
	}

	std::int32_t FromEdge(std::int32_t y) const { return std::min(y, mPlan.WidthTiles - 1 - y); }
	bool IsMiddle(std::int32_t y) const { return y * 2 + 1 == mPlan.WidthTiles; }
	bool IsLeftHalf(std::int32_t y) const { return y * 2 + 1 < mPlan.WidthTiles; }

	void AddRoof()
	{
		for (std::int32_t x = 0; x < mPlan.DepthTiles; ++x)
		{
			for (std::int32_t y = 0; y < mPlan.WidthTiles; ++y)
			{
				const double low = WallRows * WallMeters + FromEdge(y) * RoofRise;
				if (!IsMiddle(y))
				{
					Place(Part::SlopedRoof, {CenterY(x), CenterY(y), low + RoofRise / 2}, IsLeftHalf(y) ? Direction::Right : Direction::Left);
				}
				else if (Has(Part::FlatRoof))
				{
					Place(Part::FlatRoof, {CenterY(x), CenterY(y), low});
				}
			}
		}
	}

	void AddGable(double x, Direction facing)
	{
		for (std::int32_t y = 0; y < mPlan.WidthTiles; ++y)
		{
			const double top = WallRows * WallMeters + FromEdge(y) * RoofRise;
			double z = WallRows * WallMeters;
			for (; z + WallMeters <= top; z += WallMeters)
			{
				Place(Part::Wall, {x, CenterY(y), z}, facing);
			}
			for (; z + LowWallMeters <= top; z += LowWallMeters)
			{
				Place(Part::LowWall, {x, CenterY(y), z}, facing);
			}
			if (!IsMiddle(y))
			{
				const bool isHighRight = IsLeftHalf(y) == (facing == Direction::Front);
				Place(isHighRight ? Part::TriangleHighRight : Part::TriangleHighLeft, {x, CenterY(y), top}, facing);
			}
		}
	}

	Plan& mPlan;
	const Catalog& mCatalog;
	const std::vector<RecipeKind>& mStages;
	std::vector<std::int32_t> mInletTiles;
	std::vector<std::int32_t> mOutletTiles;
};
}

PlanResult MakePlan(const Request& request, const Catalog& catalog, const std::vector<ItemAmount>& owned)
{
	if (!std::isfinite(request.PerMinute) || request.PerMinute <= 0.0)
	{
		return InvalidRate{};
	}
	for (const Part part : {Part::Smelter, Part::Constructor, Part::Belt, Part::PowerPole, Part::PowerLine})
	{
		if (!catalog.Unlocked[Index(part)])
		{
			return Locked{part};
		}
	}
	const std::vector<RecipeKind> stages = StagesOf(request.Item);
	for (const RecipeKind stage : stages)
	{
		if (!catalog.Recipes[Index(stage)])
		{
			return Locked{stage};
		}
	}

	const LineRates rates = RatesOf(stages, catalog);
	const double lines = std::max(1.0, std::ceil(request.PerMinute / rates.Product - 1e-9));
	if (!(lines <= MaxLines))
	{
		return TooLarge{rates.Product * MaxLines};
	}

	Plan plan;
	plan.Lines = static_cast<std::int32_t>(lines);
	plan.MaxPerMinute = rates.Product * lines;
	plan.OrePerMinute = rates.Ore * lines;
	plan.MaxMegawatts = lines * (catalog.SmelterMegawatts + static_cast<double>(stages.size() - 1) * catalog.ConstructorMegawatts);
	plan.WidthTiles = plan.Lines + 1;
	plan.DepthTiles = stages.size() > 2 ? 7 : 5;

	Builder builder(plan, catalog, stages);
	builder.AddEquipment(rates.Ore, rates.Product);
	if (!request.WithBuilding)
	{
		return plan;
	}

	const std::size_t equipment = plan.Placements.size();
	const bool canUseWindows = catalog.Unlocked[Index(Part::WindowWall)];
	builder.AddShell(canUseWindows);
	const bool hasWindows = std::any_of(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return p.Kind == Part::WindowWall; });
	if (hasWindows)
	{
		const std::vector<ItemAmount> shortage = Shortage(TotalCost(plan, catalog, 0), owned);
		const std::vector<ItemAmount>& windowCost = catalog.Cost[Index(Part::WindowWall)];
		if (std::any_of(windowCost.begin(), windowCost.end(), [&](const ItemAmount& item) { return AmountOf(shortage, item.Item) > 0; }))
		{
			plan.Placements.resize(equipment);
			builder.AddShell(false);
			plan.WindowsReplaced = true;
		}
	}
	return plan;
}

std::vector<ItemAmount> TotalCost(const Plan& plan, const Catalog& catalog, std::int32_t pillars)
{
	std::vector<ItemAmount> total;
	for (const Placement& placement : plan.Placements)
	{
		AddCost(total, catalog.Cost[Index(placement.Kind)], 1);
	}
	for (const Connection& connection : plan.Connections)
	{
		const double unit = connection.Kind == Part::Belt ? catalog.BeltMetersPerCost : catalog.PowerLineMetersPerCost;
		AddCost(total, catalog.Cost[Index(connection.Kind)], CostUnits(Length(connection), unit));
	}
	AddCost(total, catalog.Cost[Index(Part::Pillar)], pillars);
	return total;
}

std::vector<ItemAmount> Shortage(const std::vector<ItemAmount>& needed, const std::vector<ItemAmount>& owned)
{
	std::vector<ItemAmount> shortage;
	for (const ItemAmount& item : needed)
	{
		const std::int32_t missing = item.Amount - AmountOf(owned, item.Item);
		if (missing > 0)
		{
			shortage.push_back({item.Item, missing});
		}
	}
	return shortage;
}

std::int32_t CostUnits(double meters, double metersPerCost)
{
	if (metersPerCost <= 0.0)
	{
		return 1;
	}
	return std::max(1, static_cast<std::int32_t>(std::ceil(meters / metersPerCost - 1e-6)));
}
}
