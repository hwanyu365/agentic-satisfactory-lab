#include "FactoryPlan.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace FactoryArchitect
{
namespace
{
constexpr double SplitterX = 4.0;
constexpr double FirstMachineX = 13.0;
constexpr double StageMeters = 14.0;
constexpr double PoleX = 20.0;
constexpr double MergerGap = 9.0;
constexpr double TurnX = 48.0;
constexpr double AssemblerX = 58.5;
constexpr double CollectorX = 68.0;
// 주조소와 조립기의 두 투입구가 가운데에서 떨어진 거리.
constexpr double PairSide = 2.0;
constexpr double AssemblerIn = 6.0;
constexpr double AssemblerOut = 5.0;
constexpr double AssemblyMeters = 20.0;
constexpr double PairedAssemblerX = 14.5;
constexpr double PairedCollectorX = 24.0;
constexpr std::int32_t AssemblyDepthTiles[] = {9, 12};
// 화면은 생산량을 소수 한 자리까지 보여 준다.
constexpr double ShownRateSlack = 0.05;
constexpr double BeltZ = 1.0;
constexpr double MachineIn = 3.0;
constexpr double SmelterOut = 2.0;
constexpr double ConstructorOut = 3.0;
constexpr double JunctionPort = 1.0;
constexpr double BeltOverhang = 2.0;
constexpr double LowWallMeters = 1.0;
constexpr std::int32_t DoorRows = 2;
constexpr double StoreyMeters = 12.0;
constexpr double AssemblyStoreyMeters = 16.0;
constexpr double LiftX = TileMeters / 2.0;
// 층마다 1층 벽의 다른 구멍을 쓰게 하는 간격이다.
constexpr double StoreyAside[MaxStoreys] = {0.0, 2.0, 6.0};
// 층의 전봇대가 가장 멀리 비켜난 자리와 겹치지 않는 값이다.
constexpr double TrunkX = 29.0;
constexpr double TrunkY = 7.0;
constexpr std::int32_t FirstRampTile = 1;
constexpr std::int32_t OpenRampTiles = 2;
// 석탄과 물의 입구가 건물 앞을 보게 돌린 석탄 발전기. 앞의 셋은 기준점에서 잰 거리다.
constexpr double GeneratorX = 21.0;
constexpr double GeneratorIn = 11.0;
constexpr double GeneratorWaterIn = 11.42;
constexpr double GeneratorPortSide = 2.0;
constexpr double GeneratorWaterZ = 1.75;
constexpr double GeneratorPowerX = 13.12;
constexpr double GeneratorPowerY = -2.67;
constexpr double GeneratorPowerZ = 9.38;
constexpr double GeneratorPoleX = 37.0;
constexpr double ChimneyTop = 32.0;
constexpr std::int32_t ChimneyTileX = 1;
// 석탄 벨트 위를 지나는 높이다.
constexpr double WaterZ = 3.0;
constexpr std::int32_t PowerDepthTiles = 5;

std::size_t Index(Part part) { return static_cast<std::size_t>(part); }
std::size_t Index(RecipeKind recipe) { return static_cast<std::size_t>(recipe); }

Part MachineOf(RecipeKind recipe)
{
	switch (recipe)
	{
	case RecipeKind::IronIngot:
	case RecipeKind::CopperIngot:
	case RecipeKind::CateriumIngot: return Part::Smelter;
	case RecipeKind::ReinforcedPlate:
	case RecipeKind::Rotor:
	case RecipeKind::ModularFrame:
	case RecipeKind::Stator:
	case RecipeKind::Motor:
	case RecipeKind::SmartPlating:
	case RecipeKind::VersatileFramework:
	case RecipeKind::AutomatedWiring: return Part::Assembler;
	case RecipeKind::SteelIngot: return Part::Foundry;
	case RecipeKind::CoalPower: return Part::CoalGenerator;
	default: return Part::Constructor;
	}
}

bool MakesPower(const Production& production) { return production.Lanes.front().front() == RecipeKind::CoalPower; }

bool TakesTwoInputs(const Production& production) { return TakesTwoInputs(production.Lanes.front().front()); }

std::int32_t TilesPerLine(const Production& production) { return TakesTwoInputs(production) || MakesPower(production) ? 2 : static_cast<std::int32_t>(production.Lanes.size()); }

std::int32_t DepthTilesOf(const Production& production)
{
	constexpr std::int32_t Depths[] = {4, 5, 7};
	if (MakesPower(production))
	{
		return PowerDepthTiles;
	}
	return !production.Assemblies.empty() ? AssemblyDepthTiles[production.Assemblies.size() - 1] : Depths[production.Lanes.front().size() - 1];
}

struct LineRates
{
	double Product = 0.0;
	double Ore = 0.0;
	double SecondOre = 0.0;
};

LineRates LaneRates(const std::vector<RecipeKind>& stages, const Catalog& catalog)
{
	double flow = catalog.BeltPerMinute;
	double productPerOre = 1.0;
	double secondPerOre = 0.0;
	for (const RecipeKind stage : stages)
	{
		const ProductionRecipe& recipe = *catalog.Recipes[Index(stage)];
		const double ratio = recipe.OutputPerCycle / recipe.InputPerCycle;
		double consumed = std::min(flow, 60.0 / recipe.DurationSeconds * recipe.InputPerCycle);
		if (recipe.SecondInputPerCycle > 0.0)
		{
			secondPerOre = recipe.SecondInputPerCycle / recipe.InputPerCycle;
			consumed = std::min(consumed, catalog.BeltPerMinute / secondPerOre);
		}
		flow = std::min(catalog.BeltPerMinute, consumed * ratio);
		productPerOre *= ratio;
	}
	return {flow, flow / productPerOre, flow / productPerOre * secondPerOre};
}

LineRates RatesOf(const Production& production, const Catalog& catalog)
{
	if (MakesPower(production))
	{
		const ProductionRecipe& recipe = *catalog.Recipes[Index(RecipeKind::CoalPower)];
		const double cycles = 60.0 / recipe.DurationSeconds;
		return {recipe.OutputPerCycle, cycles * recipe.InputPerCycle, cycles * recipe.SecondInputPerCycle};
	}
	LineRates made = LaneRates(production.Lanes.front(), catalog);
	for (std::size_t assembly = 0; assembly < production.Assemblies.size(); ++assembly)
	{
		const LineRates lane = LaneRates(production.Lanes[assembly + 1], catalog);
		const ProductionRecipe& recipe = *catalog.Recipes[Index(production.Assemblies[assembly])];
		const double cycles = std::min({60.0 / recipe.DurationSeconds, made.Product / recipe.InputPerCycle, lane.Product / recipe.SecondInputPerCycle, catalog.BeltPerMinute / recipe.OutputPerCycle});
		const double madeUse = cycles * recipe.InputPerCycle / made.Product;
		const double laneUse = cycles * recipe.SecondInputPerCycle / lane.Product;
		made = {cycles * recipe.OutputPerCycle, made.Ore * madeUse + lane.Ore * laneUse};
	}
	return made;
}

double MegawattsOf(Part machine, const Catalog& catalog)
{
	switch (machine)
	{
	case Part::Smelter: return catalog.SmelterMegawatts;
	case Part::Constructor: return catalog.ConstructorMegawatts;
	case Part::Foundry: return catalog.FoundryMegawatts;
	case Part::CoalGenerator: return 0.0;
	default: return catalog.AssemblerMegawatts;
	}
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
	Builder(Plan& plan, const Catalog& catalog, const Production& production, const Request& request)
		: mPlan(plan), mCatalog(catalog), mProduction(production), mStyle(request.Style), mShape(Shapes()[request.Shape]), mColumns(mShape.Columns(plan.WidthTiles)), mEaves(EavesOf(plan))
	{
	}

	void AddPowerPlant(double coalPerLine)
	{
		std::vector<std::vector<std::size_t>> generators;
		for (std::int32_t line = 0; line < mPlan.Lines; ++line)
		{
			const double y = (line * 2 + 1) * TileMeters;
			generators.push_back({Place(Part::CoalGenerator, {GeneratorX, y, 0.0}, Direction::Back, RecipeKind::CoalPower)});
			mPlan.Openings.push_back({ChimneyTileX, line * 2});
		}
		AddCoal(generators, LinesPerBelt(Part::Splitter, coalPerLine));
		AddWater(generators);
		std::optional<std::size_t> previous;
		for (const std::vector<std::size_t>& generator : generators)
		{
			const std::size_t pole = Place(Part::PowerPole, {GeneratorPoleX, mPlan.Placements[generator.front()].Position.Y, 0.0});
			Wire(Top(pole), At(generator.front(), GeneratorPowerX, GeneratorPowerY, GeneratorPowerZ));
			if (previous)
			{
				Wire(Top(*previous), Top(pole));
			}
			else
			{
				mPlan.LightPoles.push_back(pole);
			}
			previous = pole;
		}
		mPlan.ExternalPowerPole = *previous;
	}

	void AddEquipment(double orePerLine, double productPerLine)
	{
		for (std::int32_t storey = 0; storey < mPlan.Storeys; ++storey)
		{
			mOrigin = {mPlan.Storeys > 1 ? TileMeters : 0.0, StoreyAside[storey], storey * mPlan.StoreyMeters};
			mAssemblers.clear();
			AddStorey(orePerLine, productPerLine);
			if (mPlan.Storeys > 1)
			{
				AddTrunk();
			}
		}
		if (!mTrunk.empty())
		{
			mPlan.ExternalPowerPole = mTrunk.front();
		}
	}

	std::optional<std::size_t> StyleFor(Part part) const { return UsableStyle(mCatalog, mStyle, part); }

	void AddShell(bool withWindows)
	{
		mPlan.HeightMeters = 0.0;
		mPlan.Substituted.clear();
		mPlan.Missing.clear();
		mPlan.HasWalls = false;
		mPlan.HasRoof = false;
		if (!Use(Part::Floor))
		{
			return;
		}
		mPlan.HeightMeters = mEaves;
		AddFloors();
		if (!Use(Part::Wall))
		{
			return;
		}
		mWindow = withWindows && Use(Part::WindowWall) ? Part::WindowWall : Part::Wall;
		mPlan.HasWalls = true;
		AddWalls();
		AddPipeHoles();
		if (!UseRoof())
		{
			return;
		}
		mPlan.HasRoof = std::all_of(mColumns.begin(), mColumns.end(), [this](const RoofColumn& column) { return StyleFor(RoofFor(column)).has_value(); });
		AddRoof();
		AddRaisedSides();
		if (UseGable())
		{
			AddGable(0.0, Direction::Front);
			AddGable(mPlan.DepthTiles * TileMeters, Direction::Back);
		}
		if (mShape.CrownOf != nullptr)
		{
			AddCrown(mShape.CrownOf(mPlan.WidthTiles, mPlan.DepthTiles), Use(Part::LowWall));
		}
		else if (mShape.Parapet && Use(Part::LowWall))
		{
			AddParapet();
		}
	}

private:
	void AddStorey(double orePerLine, double productPerLine)
	{
		const std::size_t branches = mProduction.Lanes.size();
		std::vector<std::vector<std::size_t>> machines(static_cast<std::size_t>(mPlan.Lines / mPlan.Storeys) * branches);
		for (std::size_t lane = 0; lane < machines.size(); ++lane)
		{
			const std::vector<RecipeKind>& stages = mProduction.Lanes[lane % branches];
			for (std::size_t stage = 0; stage < stages.size(); ++stage)
			{
				const Part machine = MachineOf(stages[stage]);
				const double x = machine == Part::Assembler ? PairedAssemblerX : MachineX(stage);
				machines[lane].push_back(Place(machine, {x, LaneY(lane) - (TakesTwoInputs(stages[stage]) ? PairSide : 0.0), 0.0}, Direction::Back, stages[stage]));
				if (stage > 0)
				{
					Belt(OutOf(machines[lane][stage - 1]), Into(machines[lane][stage]));
				}
			}
		}
		if (TakesTwoInputs(mProduction))
		{
			AddPairedInlets(machines);
		}
		else
		{
			AddInlets(machines, Has(Part::Splitter) ? LinesPerBelt(Part::Splitter, orePerLine) * branches : 1);
		}
		if (!mProduction.Assemblies.empty())
		{
			AddAssembly(machines, LinesPerBelt(Part::Merger, productPerLine));
		}
		else if (mPlan.Placements[machines.front().back()].Kind == Part::Assembler)
		{
			AddPairedOutlets(machines, LinesPerBelt(Part::Merger, productPerLine));
		}
		else
		{
			AddOutlets(machines, LinesPerBelt(Part::Merger, productPerLine));
		}
		AddPower(machines);
	}

	void AddCoal(const std::vector<std::vector<std::size_t>>& generators, std::size_t groupSize)
	{
		const auto in = [this](std::size_t generator) { return At(generator, -GeneratorIn, GeneratorPortSide, BeltZ); };
		std::size_t previous = 0;
		for (std::size_t line = 0; line < generators.size(); ++line)
		{
			const std::size_t generator = generators[line].front();
			const double y = mPlan.Placements[generator].Position.Y + GeneratorPortSide;
			if (generators.size() == 1)
			{
				BringIn(y, in(generator));
				return;
			}
			const bool isFirst = line % groupSize == 0;
			const std::size_t splitter = Place(Part::Splitter, {SplitterX, y, BeltZ}, isFirst ? Direction::Back : Direction::Right);
			if (isFirst)
			{
				BringIn(y, At(splitter, -JunctionPort, 0.0, 0.0));
			}
			else
			{
				Belt(At(previous, 0.0, JunctionPort, 0.0), At(splitter, 0.0, -JunctionPort, 0.0));
			}
			Belt(At(splitter, JunctionPort, 0.0, 0.0), in(generator));
			previous = splitter;
		}
	}

	void AddWater(const std::vector<std::vector<std::size_t>>& generators)
	{
		const auto in = [this](std::size_t generator) { return At(generator, -GeneratorWaterIn, -GeneratorPortSide, GeneratorWaterZ); };
		std::size_t previous = 0;
		for (std::size_t line = 0; line < generators.size(); ++line)
		{
			const std::size_t generator = generators[line].front();
			const double y = mPlan.Placements[generator].Position.Y - GeneratorPortSide;
			const Endpoint outside{std::nullopt, {-BeltOverhang, y, WaterZ}};
			if (generators.size() == 1)
			{
				Pipe(outside, in(generator));
				return;
			}
			// 갈라지는 쪽을 본다. 첫 분기는 옆 발전기로, 나머지는 제 발전기로 가른다.
			const bool isFirst = line == 0;
			const std::size_t junction = Place(Part::PipeJunction, {SplitterX, y, WaterZ}, isFirst ? Direction::Right : Direction::Back);
			Pipe(isFirst ? outside : At(previous, 0.0, JunctionPort, 0.0), isFirst ? At(junction, -JunctionPort, 0.0, 0.0) : At(junction, 0.0, -JunctionPort, 0.0));
			Pipe(At(junction, JunctionPort, 0.0, 0.0), in(generator));
			previous = junction;
		}
	}

	void AddTrunk()
	{
		const double y = LanesPerStorey() * TileMeters + TrunkY - mOrigin.Y;
		const std::size_t trunk = Place(Part::PowerPole, {TrunkX - mOrigin.X, y, 0.0});
		Wire(Top(trunk), Top(mPlan.ExternalPowerPole));
		if (!mTrunk.empty())
		{
			Wire(Top(mTrunk.back()), Top(trunk));
		}
		mTrunk.push_back(trunk);
	}

	std::int32_t LanesPerStorey() const { return mPlan.Lines / mPlan.Storeys * TilesPerLine(mProduction); }

	// 원료가 둘인 줄은 두 칸을 쓰고, 기계의 출력구가 있는 오른쪽 칸에서 이어진다.
	std::int32_t LaneTile(std::size_t lane) const { return static_cast<std::int32_t>(lane) * (TakesTwoInputs(mProduction) ? 2 : 1) + (TakesTwoInputs(mProduction) ? 1 : 0); }
	double LaneY(std::size_t lane) const { return CenterY(LaneTile(lane)); }

	void AddFloors()
	{
		const std::int32_t ramps = mPlan.Storeys > 1 && Use(Part::Ramp) ? static_cast<std::int32_t>(mPlan.StoreyMeters / WallMeters) : 0;
		const std::int32_t afterRamps = FirstRampTile + ramps;
		for (std::int32_t storey = 0; storey < mPlan.Storeys; ++storey)
		{
			const double z = storey * mPlan.StoreyMeters;
			for (std::int32_t x = 0; x < mPlan.DepthTiles; ++x)
			{
				for (std::int32_t y = 0; y < mPlan.WidthTiles; ++y)
				{
					const bool isOpen = storey > 0 && ramps > 0 && y == mPlan.WidthTiles - 1 && x >= afterRamps - OpenRampTiles && x < afterRamps;
					if (!isOpen)
					{
						PlaceShell(Part::Floor, {CenterY(x), CenterY(y), z});
					}
				}
			}
			for (std::int32_t step = 0; storey + 1 < mPlan.Storeys && step < ramps; ++step)
			{
				PlaceShell(Part::Ramp, {CenterY(FirstRampTile + step), CenterY(mPlan.WidthTiles - 1), z + (step + 0.5) * WallMeters});
			}
		}
	}

	static double CenterY(std::int32_t tile) { return (tile + 0.5) * TileMeters; }
	static double MachineX(std::size_t stage) { return FirstMachineX + static_cast<double>(stage) * StageMeters; }

	bool Has(Part part) const { return mCatalog.Unlocked[Index(part)]; }

	bool Use(Part part)
	{
		const std::optional<std::size_t> style = StyleFor(part);
		std::vector<Part>* noted = !style ? &mPlan.Missing : OwnsPart(mStyle, part) && *style != mStyle ? &mPlan.Substituted : nullptr;
		if (noted != nullptr && std::find(noted->begin(), noted->end(), part) == noted->end())
		{
			noted->push_back(part);
		}
		return style.has_value();
	}

	void PlaceShell(Part kind, const Vector& position, Direction facing = Direction::Back)
	{
		mPlan.Placements.push_back({kind, position, facing, std::nullopt, *StyleFor(kind)});
	}

	std::size_t Place(Part kind, const Vector& position, Direction facing = Direction::Back, std::optional<RecipeKind> recipe = std::nullopt)
	{
		mPlan.Placements.push_back({kind, {position.X + mOrigin.X, position.Y + mOrigin.Y, position.Z + mOrigin.Z}, facing, recipe});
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
		switch (mPlan.Placements[machine].Kind)
		{
		case Part::Smelter: return At(machine, SmelterOut, 0.0, BeltZ);
		case Part::Foundry: return At(machine, SmelterOut, PairSide, BeltZ);
		case Part::Assembler: return At(machine, AssemblerOut, 0.0, BeltZ);
		default: return At(machine, ConstructorOut, 0.0, BeltZ);
		}
	}

	// 위층의 원료와 제품은 승강기로 1층 높이의 벨트에 잇는다.
	void BringIn(double laneY, const Endpoint& to)
	{
		const double y = laneY + mOrigin.Y;
		mInletYs.push_back(y);
		Endpoint from{std::nullopt, {-BeltOverhang, y, BeltZ}};
		if (mOrigin.Z > 0.0)
		{
			const std::size_t lift = Lift({LiftX, y, BeltZ}, mOrigin.Z);
			Belt(from, At(lift, 0.0, 0.0, 0.0));
			from = At(lift, 0.0, 0.0, mOrigin.Z);
		}
		Belt(from, to);
	}

	void SendOut(const Endpoint& from, double laneY)
	{
		const double depth = mPlan.DepthTiles * TileMeters;
		const double y = laneY + mOrigin.Y;
		mOutletYs.push_back(y);
		Endpoint last = from;
		if (mOrigin.Z > 0.0)
		{
			const std::size_t lift = Lift({depth - LiftX, y, mOrigin.Z + BeltZ}, -mOrigin.Z);
			Belt(from, At(lift, 0.0, 0.0, 0.0));
			last = At(lift, 0.0, 0.0, -mOrigin.Z);
		}
		Belt(last, {std::nullopt, {depth + BeltOverhang, y, BeltZ}});
	}

	std::size_t Lift(const Vector& position, double rise)
	{
		mPlan.Placements.push_back({Part::Lift, position, Direction::Back, std::nullopt, 0, rise});
		return mPlan.Placements.size() - 1;
	}

	void Belt(const Endpoint& from, const Endpoint& to) { mPlan.Connections.push_back({Part::Belt, from, to}); }
	void Pipe(const Endpoint& from, const Endpoint& to) { mPlan.Connections.push_back({Part::Pipe, from, to}); }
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
			if (end - first == 1)
			{
				BringIn(y, Into(machines[first].front()));
				continue;
			}
			std::size_t previous = 0;
			for (std::size_t line = first; line < end; ++line)
			{
				const bool isFirst = line == first;
				const std::size_t splitter = Place(Part::Splitter, {SplitterX, CenterY(static_cast<std::int32_t>(line)), BeltZ}, isFirst ? Direction::Back : Direction::Right);
				if (isFirst)
				{
					BringIn(y, At(splitter, -JunctionPort, 0.0, 0.0));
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

	// 두 재료가 섞이지 않게 입구를 나누지 않고 기계마다 따로 받는다.
	void AddPairedInlets(const std::vector<std::vector<std::size_t>>& machines)
	{
		for (std::size_t lane = 0; lane < machines.size(); ++lane)
		{
			const std::size_t machine = machines[lane].front();
			const double in = mPlan.Placements[machine].Kind == Part::Assembler ? AssemblerIn : MachineIn;
			const double second = LaneY(lane);
			const double first = second - TileMeters;
			const std::size_t turn = Place(Part::Merger, {SplitterX, first, BeltZ}, Direction::Right);
			const std::size_t entry = Place(Part::Merger, {SplitterX, second - 2.0 * PairSide, BeltZ}, Direction::Back);
			BringIn(first, At(turn, -JunctionPort, 0.0, 0.0));
			Belt(At(turn, 0.0, JunctionPort, 0.0), At(entry, 0.0, -JunctionPort, 0.0));
			Belt(At(entry, JunctionPort, 0.0, 0.0), At(machine, -in, -PairSide, BeltZ));
			BringIn(second, At(machine, -in, PairSide, BeltZ));
		}
	}

	void AddOutlets(const std::vector<std::vector<std::size_t>>& machines, std::size_t groupSize)
	{
		const double x = MachineX(mProduction.Lanes.front().size() - 1) + MergerGap;
		for (std::size_t first = 0; first < machines.size(); first += groupSize)
		{
			const std::size_t end = std::min(first + groupSize, machines.size());
			const double y = LaneY(first);
			if (end - first == 1)
			{
				SendOut(OutOf(machines[first].back()), y);
				continue;
			}
			std::size_t previous = 0;
			for (std::size_t line = first; line < end; ++line)
			{
				const bool isFirst = line == first;
				const std::size_t merger = Place(Part::Merger, {x, LaneY(line), BeltZ}, isFirst ? Direction::Back : Direction::Left);
				if (isFirst)
				{
					SendOut(At(merger, JunctionPort, 0.0, 0.0), y);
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

	void AddAssembly(const std::vector<std::vector<std::size_t>>& machines, std::size_t groupSize)
	{
		const std::size_t branches = mProduction.Lanes.size();
		const double collectorX = CollectorX + static_cast<double>(mProduction.Assemblies.size() - 1) * AssemblyMeters;
		std::optional<std::size_t> previous;
		for (std::size_t line = 0; line * branches < machines.size(); ++line)
		{
			const std::size_t lane = line * branches;
			const double y = CenterY(static_cast<std::int32_t>(lane));
			Endpoint made = OutOf(machines[lane].back());
			double madeY = y;
			for (std::size_t assembly = 0; assembly < mProduction.Assemblies.size(); ++assembly)
			{
				const std::size_t side = lane + assembly + 1;
				const double shift = static_cast<double>(assembly) * AssemblyMeters;
				const double middle = CenterY(static_cast<std::int32_t>(side)) - PairSide;
				const std::size_t assembler = Place(Part::Assembler, {AssemblerX + shift, middle, 0.0}, Direction::Back, mProduction.Assemblies[assembly]);
				mAssemblers.push_back({assembler, TurnX + shift, side});

				const std::size_t turn = Place(Part::Merger, {TurnX + shift, madeY, BeltZ}, Direction::Right);
				const std::size_t entry = Place(Part::Merger, {TurnX + shift, middle - PairSide, BeltZ}, Direction::Back);
				Belt(made, At(turn, -JunctionPort, 0.0, 0.0));
				Belt(At(turn, 0.0, JunctionPort, 0.0), At(entry, 0.0, -JunctionPort, 0.0));
				Belt(At(entry, JunctionPort, 0.0, 0.0), At(assembler, -AssemblerIn, -PairSide, BeltZ));
				Belt(OutOf(machines[side].back()), At(assembler, -AssemblerIn, PairSide, BeltZ));
				made = At(assembler, AssemblerOut, 0.0, BeltZ);
				madeY = middle;
			}

			previous = Collect(made, {collectorX, madeY, BeltZ}, y, line % groupSize == 0 ? std::nullopt : previous);
		}
	}

	void AddPairedOutlets(const std::vector<std::vector<std::size_t>>& machines, std::size_t groupSize)
	{
		std::optional<std::size_t> previous;
		for (std::size_t line = 0; line < machines.size(); ++line)
		{
			previous = Collect(OutOf(machines[line].back()), {PairedCollectorX, LaneY(line) - PairSide, BeltZ}, LaneY(line) - TileMeters, line % groupSize == 0 ? std::nullopt : previous);
		}
	}

	// 앞에 모으던 줄이 없으면 벽 구멍을 낼 수 있는 자리까지 옮겨 내보낸다.
	std::size_t Collect(const Endpoint& made, const Vector& position, double exitY, std::optional<std::size_t> previous)
	{
		const std::size_t collector = Place(Part::Merger, position, Direction::Left);
		Belt(made, At(collector, -JunctionPort, 0.0, 0.0));
		if (previous)
		{
			Belt(At(collector, 0.0, -JunctionPort, 0.0), At(*previous, 0.0, JunctionPort, 0.0));
			return collector;
		}
		const std::size_t exit = Place(Part::Merger, {position.X, exitY, BeltZ}, Direction::Back);
		Belt(At(collector, 0.0, -JunctionPort, 0.0), At(exit, 0.0, JunctionPort, 0.0));
		SendOut(At(exit, JunctionPort, 0.0, 0.0), exitY);
		return collector;
	}

	struct AssemblerSpot
	{
		std::size_t Placement = 0;
		double PoleX = 0.0;
		std::size_t SideLane = 0;
	};

	struct PoleRow
	{
		double X = 0.0;
		// 전봇대마다 놓이는 y 와 맡는 기계.
		std::vector<std::pair<double, std::vector<std::size_t>>> Poles;
	};

	std::vector<PoleRow> PoleRowsOf(const std::vector<std::vector<std::size_t>>& machines) const
	{
		const auto rightOf = [this](std::size_t lane) { return static_cast<double>(LaneTile(lane) + 1) * TileMeters; };
		std::vector<PoleRow> rows = {{PoleX, {}}};
		PoleRow third{PoleX + StageMeters, {}};
		for (std::size_t lane = 0; lane < machines.size(); ++lane)
		{
			const std::vector<std::size_t>& chain = machines[lane];
			rows[0].Poles.push_back({rightOf(lane), {chain.begin(), chain.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(2, chain.size()))}});
			if (chain.size() > 2)
			{
				third.Poles.push_back({rightOf(lane), {chain[2]}});
			}
		}
		if (!third.Poles.empty())
		{
			rows.push_back(third);
		}
		for (std::size_t assembly = 0; assembly < mProduction.Assemblies.size(); ++assembly)
		{
			PoleRow row;
			for (std::size_t index = assembly; index < mAssemblers.size(); index += mProduction.Assemblies.size())
			{
				const AssemblerSpot& assembler = mAssemblers[index];
				row.X = assembler.PoleX;
				row.Poles.push_back({rightOf(assembler.SideLane), {assembler.Placement}});
			}
			rows.push_back(row);
		}
		return rows;
	}

	void AddPower(const std::vector<std::vector<std::size_t>>& machines)
	{
		std::size_t lastRow = 0;
		for (const PoleRow& row : PoleRowsOf(machines))
		{
			const bool isFirstRow = row.X == PoleX;
			std::size_t previous = 0;
			for (std::size_t i = 0; i < row.Poles.size(); ++i)
			{
				const std::size_t pole = Place(Part::PowerPole, {row.X, row.Poles[i].first, 0.0});
				if (i > 0)
				{
					Wire(Top(previous), Top(pole));
				}
				else
				{
					if (!isFirstRow)
					{
						Wire(Top(lastRow), Top(pole));
					}
					lastRow = pole;
				}
				if (isFirstRow)
				{
					mPlan.ExternalPowerPole = pole;
				}
				for (const std::size_t machine : row.Poles[i].second)
				{
					Wire(Top(pole), At(machine, 0.0, 0.0, WallMeters));
				}
				previous = pole;
			}
		}
		mPlan.LightPoles.push_back(lastRow);
	}

	Endpoint Top(std::size_t pole) const { return At(pole, 0.0, 0.0, PoleTop); }

	void AddWalls()
	{
		const double depth = mPlan.DepthTiles * TileMeters;
		const double width = mPlan.WidthTiles * TileMeters;
		const std::int32_t rowsPerStorey = mPlan.Storeys > 1 ? static_cast<std::int32_t>(mPlan.StoreyMeters / WallMeters) : WallRows;
		const std::int32_t rows = static_cast<std::int32_t>(mEaves / WallMeters);
		for (std::int32_t row = 0; row < rows; ++row)
		{
			const double z = row * WallMeters;
			const bool isUnderCeiling = row == rows - 1 || (row + 1) % rowsPerStorey == 0;
			const Part kind = isUnderCeiling ? mWindow : Part::Wall;
			for (std::int32_t x = 0; x < mPlan.DepthTiles; ++x)
			{
				PlaceShell(kind, {CenterY(x), 0.0, z}, Direction::Left);
				PlaceShell(kind, {CenterY(x), width, z}, Direction::Right);
			}
			for (std::int32_t y = 0; y < mPlan.WidthTiles; ++y)
			{
				const bool isDoor = y == mPlan.WidthTiles - 1 && row < DoorRows;
				if (!isDoor)
				{
					EndWall(kind, {0.0, CenterY(y), z}, Direction::Front, row == 0 ? HoleFor(mInletYs, y) : std::nullopt);
				}
				EndWall(kind, {depth, CenterY(y), z}, Direction::Back, row == 0 ? HoleFor(mOutletYs, y) : std::nullopt);
			}
		}
	}

	void AddPipeHoles()
	{
		for (const Connection& pipe : mPlan.Connections)
		{
			if (pipe.Kind == Part::Pipe && !pipe.From.Placement && Use(Part::PipeWallHole))
			{
				PlaceShell(Part::PipeWallHole, {0.0, pipe.From.Position.Y, pipe.From.Position.Z});
			}
		}
	}

	void EndWall(Part kind, const Vector& position, Direction facing, std::optional<Part> hole)
	{
		if (!hole)
		{
			PlaceShell(kind, position, facing);
		}
		else if (Use(*hole))
		{
			PlaceShell(*hole, position, facing);
		}
	}

	static std::optional<Part> HoleFor(const std::vector<double>& belts, std::int32_t tile)
	{
		std::optional<Part> hole;
		for (const double y : belts)
		{
			const double aside = y - CenterY(tile);
			if (std::abs(aside) < TileMeters / 2.0)
			{
				hole = aside != 0.0 || hole == Part::WideBeltWall ? Part::WideBeltWall : Part::BeltWall;
			}
		}
		return hole;
	}

	static int RiseOf(const RoofColumn& column) { return column.Right - column.Left; }

	static Part RoofFor(const RoofColumn& column)
	{
		switch (std::abs(RiseOf(column)))
		{
		case 0: return Part::FlatRoof;
		case 1: return Part::GentleRoof;
		case 2: return Part::SlopedRoof;
		default: return Part::SteepRoof;
		}
	}

	static Part TriangleFor(const RoofColumn& column, bool isHighRight)
	{
		switch (std::abs(RiseOf(column)))
		{
		case 1: return isHighRight ? Part::GentleTriangleHighRight : Part::GentleTriangleHighLeft;
		case 2: return isHighRight ? Part::TriangleHighRight : Part::TriangleHighLeft;
		default: return isHighRight ? Part::SteepTriangleHighRight : Part::SteepTriangleHighLeft;
		}
	}

	bool UseRoof()
	{
		const bool isFlat = std::all_of(mColumns.begin(), mColumns.end(), [](const RoofColumn& c) { return RiseOf(c) == 0; });
		bool canUse = true;
		for (const RoofColumn& column : mColumns)
		{
			const bool canUseThis = Use(RoofFor(column));
			canUse = canUse && (canUseThis || (RiseOf(column) == 0 && !isFlat));
		}
		return canUse;
	}

	bool UseGable()
	{
		bool canUse = true;
		for (const RoofColumn& column : mColumns)
		{
			if (std::min(column.Left, column.Right) % static_cast<int>(WallMeters) != 0)
			{
				canUse = Use(Part::LowWall) && canUse;
			}
			if (RiseOf(column) != 0)
			{
				canUse = Use(TriangleFor(column, false)) && canUse;
				canUse = Use(TriangleFor(column, true)) && canUse;
			}
		}
		return canUse;
	}

	void AddRoof()
	{
		for (std::size_t y = 0; y < mColumns.size(); ++y)
		{
			const RoofColumn& column = mColumns[y];
			mPlan.HeightMeters = std::max(mPlan.HeightMeters, mEaves + std::max(column.Left, column.Right));
			const Part kind = RoofFor(column);
			if (!StyleFor(kind))
			{
				continue;
			}
			const double middle = mEaves + (column.Left + column.Right) / 2.0;
			for (std::int32_t x = 0; x < mPlan.DepthTiles; ++x)
			{
				if (IsOpen(x, static_cast<std::int32_t>(y)))
				{
					continue;
				}
				PlaceShell(kind, {CenterY(x), CenterY(static_cast<std::int32_t>(y)), middle}, RiseOf(column) >= 0 ? Direction::Right : Direction::Left);
			}
		}
	}

	bool IsOpen(std::int32_t x, std::int32_t y) const
	{
		return std::any_of(mPlan.Openings.begin(), mPlan.Openings.end(), [&](const RoofOpening& opening) { return opening.X == x && opening.Y == y; });
	}

	void AddRaisedSides()
	{
		for (std::size_t edge = 0; edge <= mColumns.size(); ++edge)
		{
			const int left = edge > 0 ? mColumns[edge - 1].Right : 0;
			const int right = edge < mColumns.size() ? mColumns[edge].Left : 0;
			for (std::int32_t x = 0; x < mPlan.DepthTiles; ++x)
			{
				Fill({CenterY(x), static_cast<double>(edge) * TileMeters, mEaves}, std::min(left, right), std::max(left, right), left > right ? Direction::Right : Direction::Left, mWindow);
			}
		}
	}

	void Fill(const Vector& base, int from, int to, Direction facing, Part tall)
	{
		double z = from;
		for (; z + WallMeters <= to; z += WallMeters)
		{
			PlaceShell(tall, {base.X, base.Y, base.Z + z}, facing);
		}
		for (; z + LowWallMeters <= to; z += LowWallMeters)
		{
			if (Use(Part::LowWall))
			{
				PlaceShell(Part::LowWall, {base.X, base.Y, base.Z + z}, facing);
			}
		}
	}

	void AddGable(double x, Direction facing)
	{
		for (std::size_t y = 0; y < mColumns.size(); ++y)
		{
			const RoofColumn& column = mColumns[y];
			const int low = std::min(column.Left, column.Right);
			const Vector base{x, CenterY(static_cast<std::int32_t>(y)), mEaves};
			Fill(base, 0, low, facing, Part::Wall);
			if (RiseOf(column) != 0)
			{
				PlaceShell(TriangleFor(column, (RiseOf(column) > 0) == (facing == Direction::Front)), {base.X, base.Y, base.Z + low}, facing);
			}
		}
	}

	void AddCrown(const Crown& crown, bool hasParapet)
	{
		// 부지 밖은 난간도 없는 바닥이다.
		const auto rowOf = [&](std::int32_t x, std::int32_t y) { return x < 0 || y < 0 || x >= mPlan.DepthTiles || y >= mPlan.WidthTiles ? -1 : IsOpen(x, y) ? 0 : crown.Rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)]; };
		const auto addEdge = [&](int before, int after, const Vector& base, Direction towardAfter, Direction towardBefore) {
			if (before == after)
			{
				return;
			}
			const Direction facing = before > after ? towardAfter : towardBefore;
			const int high = std::max(before, after);
			for (int row = std::max(0, std::min(before, after)); row < high; ++row)
			{
				PlaceShell(row % 2 == 0 ? mWindow : Part::Wall, {base.X, base.Y, base.Z + row * WallMeters}, facing);
			}
			if (hasParapet)
			{
				PlaceShell(Part::LowWall, {base.X, base.Y, base.Z + high * WallMeters}, facing);
			}
		};
		int highest = 0;
		for (std::int32_t x = 0; x <= mPlan.DepthTiles; ++x)
		{
			for (std::int32_t y = 0; y <= mPlan.WidthTiles; ++y)
			{
				if (x < mPlan.DepthTiles)
				{
					addEdge(rowOf(x, y - 1), rowOf(x, y), {CenterY(x), y * TileMeters, mEaves}, Direction::Right, Direction::Left);
				}
				if (y < mPlan.WidthTiles)
				{
					addEdge(rowOf(x - 1, y), rowOf(x, y), {x * TileMeters, CenterY(y), mEaves}, Direction::Back, Direction::Front);
				}
				if (const int row = rowOf(x, y); row > 0)
				{
					PlaceShell(Part::FlatRoof, {CenterY(x), CenterY(y), mEaves + row * WallMeters}, Direction::Right);
					highest = std::max(highest, row);
				}
			}
		}
		mPlan.HeightMeters = mEaves + highest * WallMeters + (hasParapet ? LowWallMeters : 0.0);
	}

	void AddParapet()
	{
		mPlan.HeightMeters += LowWallMeters;
		const double depth = mPlan.DepthTiles * TileMeters;
		const double width = mPlan.WidthTiles * TileMeters;
		for (std::int32_t x = 0; x < mPlan.DepthTiles; ++x)
		{
			PlaceShell(Part::LowWall, {CenterY(x), 0.0, mEaves + mColumns.front().Left}, Direction::Left);
			PlaceShell(Part::LowWall, {CenterY(x), width, mEaves + mColumns.back().Right}, Direction::Right);
		}
		for (std::int32_t y = 0; y < mPlan.WidthTiles; ++y)
		{
			const double z = mEaves + mColumns[static_cast<std::size_t>(y)].Left;
			PlaceShell(Part::LowWall, {0.0, CenterY(y), z}, Direction::Front);
			PlaceShell(Part::LowWall, {depth, CenterY(y), z}, Direction::Back);
		}
	}

	Plan& mPlan;
	const Catalog& mCatalog;
	const Production& mProduction;
	const std::size_t mStyle;
	const ShapeDefinition& mShape;
	const std::vector<RoofColumn> mColumns;
	const double mEaves;
	Vector mOrigin;
	std::vector<std::size_t> mTrunk;
	Part mWindow = Part::Wall;
	std::vector<AssemblerSpot> mAssemblers;
	std::vector<double> mInletYs;
	std::vector<double> mOutletYs;
};
}

Production ProductionOf(Product product)
{
	const std::vector<RecipeKind> ironPlate = {RecipeKind::IronIngot, RecipeKind::IronPlate};
	const std::vector<RecipeKind> ironRod = {RecipeKind::IronIngot, RecipeKind::IronRod};
	const std::vector<RecipeKind> screw = {RecipeKind::IronIngot, RecipeKind::IronRod, RecipeKind::Screw};
	switch (product)
	{
	case Product::IronPlate: return {{ironPlate}, {}};
	case Product::IronRod: return {{ironRod}, {}};
	case Product::Screw: return {{screw}, {}};
	case Product::CopperSheet: return {{{RecipeKind::CopperIngot, RecipeKind::CopperSheet}}, {}};
	case Product::Wire: return {{{RecipeKind::CopperIngot, RecipeKind::Wire}}, {}};
	case Product::Cable: return {{{RecipeKind::CopperIngot, RecipeKind::Wire, RecipeKind::Cable}}, {}};
	case Product::ReinforcedPlate: return {{ironPlate, screw}, {RecipeKind::ReinforcedPlate}};
	case Product::Rotor: return {{ironRod, screw}, {RecipeKind::Rotor}};
	case Product::Quickwire: return {{{RecipeKind::CateriumIngot, RecipeKind::Quickwire}}, {}};
	case Product::QuartzCrystal: return {{std::vector<RecipeKind>{RecipeKind::QuartzCrystal}}, {}};
	case Product::Silica: return {{std::vector<RecipeKind>{RecipeKind::Silica}}, {}};
	case Product::ModularFrame: return {{ironPlate, screw, ironRod}, {RecipeKind::ReinforcedPlate, RecipeKind::ModularFrame}};
	case Product::SteelBeam: return {{{RecipeKind::SteelIngot, RecipeKind::SteelBeam}}, {}};
	case Product::SteelPipe: return {{{RecipeKind::SteelIngot, RecipeKind::SteelPipe}}, {}};
	case Product::Stator: return {{std::vector<RecipeKind>{RecipeKind::Stator}}, {}};
	case Product::Motor: return {{std::vector<RecipeKind>{RecipeKind::Motor}}, {}};
	case Product::SmartPlating: return {{std::vector<RecipeKind>{RecipeKind::SmartPlating}}, {}};
	case Product::VersatileFramework: return {{std::vector<RecipeKind>{RecipeKind::VersatileFramework}}, {}};
	case Product::AutomatedWiring: return {{std::vector<RecipeKind>{RecipeKind::AutomatedWiring}}, {}};
	case Product::CoalPower: return {{std::vector<RecipeKind>{RecipeKind::CoalPower}}, {}};
	default: return {{std::vector<RecipeKind>{RecipeKind::Concrete}}, {}};
	}
}

RecipeKind RecipeOf(Product product)
{
	const Production production = ProductionOf(product);
	return production.Assemblies.empty() ? production.Lanes.front().back() : production.Assemblies.back();
}

bool TakesTwoInputs(RecipeKind recipe)
{
	switch (recipe)
	{
	case RecipeKind::SteelIngot:
	case RecipeKind::Stator:
	case RecipeKind::Motor:
	case RecipeKind::SmartPlating:
	case RecipeKind::VersatileFramework:
	case RecipeKind::AutomatedWiring: return true;
	default: return false;
	}
}

bool MakesPower(Product product) { return MakesPower(ProductionOf(product)); }

std::int32_t MaxStoreysOf(Product product) { return MakesPower(product) ? 1 : MaxStoreys; }

std::int32_t ExtractorsFor(double waterPerMinute, double perExtractor) { return static_cast<std::int32_t>(std::ceil(waterPerMinute / perExtractor - 1e-9)); }

std::int32_t MinutesToMake(std::int32_t amount, double perMinute) { return static_cast<std::int32_t>(std::ceil(amount / perMinute - 1e-9)); }

std::array<RecipeKind, 2> IngredientsOf(const Production& production, std::size_t assembly)
{
	return {assembly == 0 ? production.Lanes.front().back() : production.Assemblies[assembly - 1], production.Lanes[assembly + 1].back()};
}

double StoreyMetersOf(Product product) { return MachineOf(RecipeOf(product)) == Part::Assembler ? AssemblyStoreyMeters : StoreyMeters; }

std::int32_t MaxLinesOf(Product product) { return MaxLanes / TilesPerLine(ProductionOf(product)); }

bool OwnsPart(std::size_t style, Part part)
{
	const std::vector<StylePart>& own = Styles()[style].Parts;
	return std::any_of(own.begin(), own.end(), [&](const StylePart& p) { return p.Kind == part; });
}

std::optional<std::size_t> UsableStyle(const Catalog& catalog, std::size_t style, Part part)
{
	if (OwnsPart(style, part) && catalog.Unlocked[SlotOf(style, part)])
	{
		return style;
	}
	return catalog.Unlocked[Index(part)] ? std::optional<std::size_t>(0) : std::nullopt;
}

PlanResult MakePlan(const Request& request, const Catalog& catalog, const std::vector<ItemAmount>& owned)
{
	if (!std::isfinite(request.PerMinute) || request.PerMinute <= 0.0)
	{
		return InvalidRate{};
	}
	const Production production = ProductionOf(request.Item);
	std::vector<RecipeKind> recipes;
	for (const std::vector<RecipeKind>& lane : production.Lanes)
	{
		recipes.insert(recipes.end(), lane.begin(), lane.end());
	}
	recipes.insert(recipes.end(), production.Assemblies.begin(), production.Assemblies.end());
	const std::int32_t storeys = request.WithBuilding ? std::clamp(request.Storeys, 1, MaxStoreysOf(request.Item)) : 1;
	const auto needs = [&](Part part) {
		if (part == Part::Lift || part == Part::Floor)
		{
			return storeys > 1;
		}
		if (part == Part::Pipe)
		{
			return MakesPower(request.Item);
		}
		const bool isMachine = part == Part::Smelter || part == Part::Constructor || part == Part::Assembler || part == Part::Foundry || part == Part::CoalGenerator;
		return isMachine ? std::any_of(recipes.begin(), recipes.end(), [&](RecipeKind recipe) { return MachineOf(recipe) == part; }) : part != Part::Merger || !production.Assemblies.empty() || TakesTwoInputs(production);
	};
	for (const Part part : {Part::Smelter, Part::Constructor, Part::Assembler, Part::Foundry, Part::CoalGenerator, Part::Merger, Part::Belt, Part::Pipe, Part::PowerPole, Part::PowerLine, Part::Lift, Part::Floor})
	{
		if (!catalog.Unlocked[Index(part)] && needs(part))
		{
			return Locked{part};
		}
	}
	for (const RecipeKind recipe : recipes)
	{
		if (!catalog.Recipes[Index(recipe)])
		{
			return Locked{recipe};
		}
	}

	const LineRates rates = RatesOf(production, catalog);
	const std::int32_t most = MaxLinesOf(request.Item);
	const double linesPerStorey = std::max(1.0, std::ceil((request.PerMinute - ShownRateSlack) / (rates.Product * storeys) - 1e-9));
	if (!(linesPerStorey <= most))
	{
		return TooLarge{rates.Product * most * storeys};
	}
	const double lines = linesPerStorey * storeys;
	for (const Part part : {Part::PipeJunction, Part::Splitter})
	{
		if (MakesPower(request.Item) && lines > 1.0 && !catalog.Unlocked[Index(part)])
		{
			return Locked{part};
		}
	}

	Plan plan;
	plan.Lines = static_cast<std::int32_t>(lines);
	plan.Storeys = storeys;
	plan.StoreyMeters = StoreyMetersOf(request.Item);
	plan.MaxPerMinute = rates.Product * lines;
	plan.OrePerMinute = rates.Ore * lines;
	plan.SecondOrePerMinute = rates.SecondOre * lines;
	for (const RecipeKind recipe : recipes)
	{
		plan.MaxMegawatts += lines * MegawattsOf(MachineOf(recipe), catalog);
	}
	const bool isStacked = storeys > 1;
	plan.WidthTiles = static_cast<std::int32_t>(linesPerStorey) * TilesPerLine(production) + (isStacked ? 2 : 1);
	plan.DepthTiles = DepthTilesOf(production) + (isStacked ? 2 : 0);

	Builder builder(plan, catalog, production, request);
	if (MakesPower(request.Item))
	{
		builder.AddPowerPlant(rates.Ore);
	}
	else
	{
		builder.AddEquipment(rates.Ore, rates.Product);
	}
	if (!request.WithBuilding)
	{
		return plan;
	}

	const std::size_t equipment = plan.Placements.size();
	builder.AddShell(true);
	const auto window = std::find_if(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return p.Kind == Part::WindowWall; });
	if (window != plan.Placements.end())
	{
		const std::vector<ItemAmount> shortage = Shortage(TotalCost(plan, catalog, 0), owned);
		const std::vector<ItemAmount>& windowCost = catalog.Cost[SlotOf(window->Style, Part::WindowWall)];
		const std::vector<ItemAmount>& wallCost = catalog.Cost[SlotOf(*builder.StyleFor(Part::Wall), Part::Wall)];
		const auto isShort = [&](const ItemAmount& item) { return AmountOf(shortage, item.Item) > 0; };
		if (std::any_of(windowCost.begin(), windowCost.end(), isShort)
			&& std::none_of(wallCost.begin(), wallCost.end(), [&](const ItemAmount& item) { return isShort(item) && AmountOf(windowCost, item.Item) > 0; }))
		{
			plan.Placements.resize(equipment);
			builder.AddShell(false);
			plan.WindowsReplaced = true;
		}
	}
	return plan;
}

OutsideBelts OutsideBeltsOf(const Plan& plan)
{
	OutsideBelts belts;
	for (const Connection& connection : plan.Connections)
	{
		if (connection.Kind == Part::Belt)
		{
			belts.Ore += connection.From.Placement ? 0 : 1;
			belts.Product += connection.To.Placement ? 0 : 1;
		}
		belts.Water += connection.Kind == Part::Pipe && !connection.From.Placement ? 1 : 0;
	}
	if (plan.SecondOrePerMinute > 0.0 && belts.Water == 0)
	{
		belts.SecondOre = belts.Ore / 2;
		belts.Ore -= belts.SecondOre;
	}
	return belts;
}

std::vector<ItemAmount> TotalCost(const Plan& plan, const Catalog& catalog, std::int32_t pillars)
{
	std::vector<ItemAmount> total;
	for (const Placement& placement : plan.Placements)
	{
		const std::int32_t units = placement.Kind == Part::Lift ? CostUnits(std::abs(placement.Rise), catalog.LiftMetersPerCost) : 1;
		AddCost(total, catalog.Cost[SlotOf(placement.Style, placement.Kind)], units);
	}
	for (const Connection& connection : plan.Connections)
	{
		const double meters = Length(connection);
		const std::int32_t units = connection.Kind == Part::Belt ? RoundedUnits(meters, catalog.BeltMetersPerCost) : connection.Kind == Part::Pipe ? RoundedUnits(meters, catalog.PipeMetersPerCost) : RoundedUnits(meters, catalog.PowerLineMetersPerCost);
		AddCost(total, catalog.Cost[Index(connection.Kind)], units);
	}
	for (const RailTrack& track : plan.Tracks)
	{
		AddCost(total, catalog.Cost[Index(Part::RailTrack)], RoundedUnits(track.Length, catalog.RailMetersPerCost));
	}
	for (const BeamLine& beam : plan.Beams)
	{
		AddCost(total, catalog.Cost[Index(beam.Kind)], BeamUnits(Length({Part::Beam, {{}, beam.From}, {{}, beam.To}}), catalog.BeamMetersPerCost));
	}
	for (const Connection& wire : plan.LightWires)
	{
		AddCost(total, catalog.Cost[Index(Part::PowerLine)], RoundedUnits(Length(wire), catalog.PowerLineMetersPerCost));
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

std::optional<double> LineRateOf(Product product, const Catalog& catalog)
{
	constexpr double smallest = 0.001;
	const PlanResult single = MakePlan({product, smallest}, catalog, {});
	const Plan* line = std::get_if<Plan>(&single);
	return line != nullptr ? std::optional<double>(line->MaxPerMinute) : std::nullopt;
}

double LimitedRate(const Request& request, const Catalog& catalog)
{
	const std::optional<double> line = LineRateOf(request.Item, catalog);
	const std::int32_t storeys = request.WithBuilding ? std::min(request.Storeys, MaxStoreysOf(request.Item)) : 1;
	return line ? std::min(request.PerMinute, *line * MaxLinesOf(request.Item) * storeys) : request.PerMinute;
}

double EavesOf(const Plan& plan) { return (plan.Storeys - 1) * plan.StoreyMeters + EavesMeters; }

double OccupiedHeightMeters(const Plan& plan)
{
	double height = plan.HeightMeters;
	for (const Placement& placement : plan.Placements)
	{
		switch (placement.Kind)
		{
		case Part::Smelter:
		case Part::Foundry:
		case Part::Constructor: height = std::max(height, 9.0); break;
		case Part::Assembler: height = std::max(height, 11.0); break;
		case Part::CoalGenerator: height = std::max(height, ChimneyTop); break;
		default: break;
		}
	}
	return height;
}

std::int32_t BeamUnits(double meters, double metersPerCost)
{
	// 게임은 단위 길이를 10 cm 까지 넘긴 빔을 한 단위 적게 센다.
	constexpr double Slack = 0.1;
	constexpr double Rounding = 1e-6;
	return metersPerCost > 0.0 ? std::max(1, static_cast<std::int32_t>(std::ceil((meters - Slack) / metersPerCost - Rounding))) : 1;
}

std::int32_t RoundedUnits(double meters, double metersPerCost)
{
	return metersPerCost > 0.0 ? std::max(1, static_cast<std::int32_t>(std::lround(meters / metersPerCost))) : 1;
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
