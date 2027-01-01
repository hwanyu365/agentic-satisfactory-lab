#include "FactoryPlan.h"
#include "Entrance.h"

#include "BuildingShell.h"
#include "FlowTree.h"
#include "ProductionBoost.h"
#include "RawSupply.h"
#include "RecipeChoice.h"
#include "StackLayout.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>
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
constexpr double ManufacturerX = 21.0;
constexpr double ManufacturerIn = 8.75;
constexpr double ManufacturerOut = 8.0;
constexpr double ManufacturerCollectorX = 33.0;
// 이웃 줄과 잇는 전선이 기계를 지나지 않게 기계 뒤에 선다.
constexpr double ManufacturerPoleX = 37.0;
constexpr double ManufacturerPoleY = 4.0;
constexpr double ManufacturerPowerX = 4.95;
constexpr double ManufacturerPowerY = -8.4;
constexpr double ManufacturerPowerZ = 10.15;
constexpr std::int32_t ManufacturerTiles = 4;
constexpr std::int32_t ManufacturerDepthTiles = 5;
// 입자 가속기의 입구, 출구, 전기 연결구가 모두 왼쪽 끝에 몰려 있다. 거리는 기준점에서 잰다.
constexpr double AcceleratorX = 19.0;
constexpr double AcceleratorIn = 11.0;
constexpr double AcceleratorFirstIn = 16.0;
constexpr double AcceleratorSecondIn = 12.0;
constexpr double AcceleratorPipeIn = 11.9;
constexpr double AcceleratorPipeSide = 8.0;
constexpr double AcceleratorOut = 11.1;
constexpr double AcceleratorOutSide = 14.0;
constexpr double AcceleratorCollectorX = 34.0;
constexpr double AcceleratorPoleX = 4.0;
constexpr double AcceleratorPoleY = 1.0;
constexpr double AcceleratorPowerX = 8.75;
constexpr double AcceleratorPowerY = 18.33;
constexpr double AcceleratorPowerZ = 6.17;
constexpr double AcceleratorTopMeters = 36.0;
// 벨트 둘과 파이프가 함께 들어오면 파이프가 병합기 뒤에서 비껴 들어갈 자리를 둔다.
constexpr double AcceleratorCrowdedPipeShift = 8.0;
constexpr std::int32_t AcceleratorTiles = 5;
constexpr std::int32_t AcceleratorDepthTiles = 5;
// 파이프는 벨트 위를 지나는 높이로 벽을 지나 기계의 연결구로 내려간다. y 는 줄의 왼쪽 끝에서 잰다.
constexpr double PipeEntryZ = 3.0;
constexpr double PipePortZ = 1.75;
constexpr std::int32_t RefineryChimneyTileX = 1;
constexpr std::int32_t RefineryChimneyTileY = 1;
// 정제소 뒤에 잇는 첫 제작기와 전봇대. 전봇대끼리 잇는 전선이 제작기를 지나지 않게 옆으로 비켜 선다.
constexpr double RefinedMakerX = 43.0;
constexpr double RefinedPoleY = 7.0;
constexpr std::int32_t AssemblyDepthTiles[] = {9, 12};
// 화면은 생산량을 소수 한 자리까지 보여 준다.
constexpr double ShownRateSlack = 0.05;
constexpr double BeltZ = 1.0;
constexpr double MachineIn = 3.0;
constexpr double SmelterOut = 2.0;
constexpr double ConstructorOut = 3.0;
// 뒤의 전봇대에서 앞쪽 조명으로 가는 전선이 산업용 보관함의 윗모서리를 지나지 않는 자리다.
constexpr double StorageX = 11.0;
constexpr double StoragePort = 4.0;
constexpr double JunctionPort = 1.0;
constexpr double BeltOverhang = 2.0;
constexpr std::int32_t DoorRows = 2;
constexpr double StoreyMeters = 12.0;
constexpr double AssemblyStoreyMeters = 16.0;
constexpr double ManufacturerStoreyMeters = 20.0;
constexpr double ManufacturerTopMeters = 16.0;
constexpr double LiftX = TileMeters / 2.0;
// 승강기와 분배기가 맞닿는 자리까지 설비를 당긴다.
constexpr double DeckStackedX = 4.0;
// 통로가 없는 공장의 맨 오른쪽 전봇대를 토대 안에 세운다.
constexpr double PoleInset = 0.5;
// 층마다 1층 벽의 다른 구멍을 쓰게 하는 간격이다.
constexpr double StoreyAside[MaxStoreys] = {0.0, 2.0, 6.0};
// 층의 전봇대가 가장 멀리 비켜난 자리와 겹치지 않는 값이다.
constexpr double TrunkX = 29.0;
constexpr double TrunkY = 7.0;
constexpr std::int32_t FirstRampTile = 1;
constexpr std::int32_t OpenRampTiles = 2;
constexpr double CoalIn = 11.0;
constexpr double CoalSide = 2.0;
constexpr double GeneratorPoleX = 37.0;
// 원자력 발전기의 두 벨트 연결구와 전봇대.
constexpr double ReactorBeltIn = 19.88;
constexpr double ReactorBeltSide = 2.0;
constexpr double ReactorPoleX = 59.0;
constexpr double ReactorPoleY = 14.0;
// 발전기의 옆으로 비켜난 자리 → 천장으로 가는 전선이 발전기를 지나지 않는다.
constexpr double ReactorCornerX = 60.0;
constexpr double ReactorCornerY = 1.0;
constexpr double ReactorTopMeters = 40.0;
constexpr std::int32_t ReactorDepthTiles = 8;
constexpr std::int32_t PowerDepthTiles = 5;
constexpr double BurnerIn = 3.0;
// 받침이 벽에 닿지 않게 칸 가운데에서 비켜난다.
constexpr double BurnerAside = 2.0;
constexpr double BurnerPoleX = 6.5;
constexpr double BurnerPoleSide = -5.0;
// 연소기 뒤의 자리 → 조명으로 가는 전선이 연소기 위를 지나지 않는다.
constexpr double BurnerCornerX = 28.0;
constexpr std::int32_t BurnerDepthTiles = 4;
// 연료를 만드는 제작기가 한 단계마다 쓰는 깊이.
constexpr std::int32_t FuelStageTiles = 2;
constexpr double FuelMakerX = 8.0;
// 두 제작기의 사이.
constexpr double FuelPoleX = 15.0;
// 가장 느린 벨트 하나가 바이오매스를 대는 수.
constexpr std::int32_t MaxBurners = 6;

std::size_t Index(Part part) { return static_cast<std::size_t>(part); }
std::size_t Index(RecipeKind recipe) { return static_cast<std::size_t>(recipe); }

Part MachineOf(RecipeKind recipe) { return FactsOf(recipe).Machine; }

bool Stores(const Production& production) { return FactoryArchitect::Stores(MachineOf(production.Lanes.front().front())); }

bool MakesPower(const Production& production) { return Generates(MachineOf(production.Lanes.front().front())); }

// 입구가 건물 앞을 보게 돌린 발전기. 파이프와 전기의 자리는 기준점에서 잰다.
struct GeneratorLayout
{
	double X;
	std::int32_t Tiles;
	double PipeIn;
	double PipeSide;
	double PipeZ;
	Vector Power;
	// 굴뚝이 지나는 칸.
	std::int32_t ChimneyTileX;
	std::int32_t ChimneyTileY;
	double ChimneySide;
	// 굴뚝이 없으면 몸체의 높이다.
	double ChimneyTop;
};

const GeneratorLayout& GeneratorOf(Part machine)
{
	static const GeneratorLayout Coal{21.0, 2, 11.42, -2.0, PipePortZ, {13.12, -2.67, 9.38}, 1, 0, -2.79, 32.0};
	static const GeneratorLayout Fuel{20.0, 3, 8.6, 0.0, PipePortZ, {5.38, 0.0, 9.2}, 2, 1, 0.0, 26.6};
	static const GeneratorLayout Nuclear{32.0, 5, 20.65, 0.0, 5.75, {18.99, -6.62, 8.89}, 0, 0, 0.0, 38.52};
	static const GeneratorLayout Biomass{14.0, 1, 0.0, 0.0, 0.0, {-3.16, 1.57, 6.4}, 0, 0, 0.0, 10.0};
	switch (machine)
	{
	case Part::NuclearGenerator: return Nuclear;
	case Part::FuelGenerator: return Fuel;
	case Part::BiomassGenerator: return Biomass;
	default: return Coal;
	}
}

std::int32_t OutsideInputs(const std::vector<RecipeKind>& lane) { return FactsOf(lane.front()).OutsideInputs; }

bool SplitsAtoms(const Production& production) { return MachineOf(production.Lanes.front().front()) == Part::NuclearGenerator; }

bool BurnsBiomass(const Production& production) { return MachineOf(production.Lanes.front().front()) == Part::BiomassGenerator; }

bool Manufactures(const Production& production) { return MachineOf(production.Lanes.front().front()) == Part::Manufacturer; }

bool Accelerates(const Production& production) { return MachineOf(production.Lanes.front().front()) == Part::ParticleAccelerator; }

// 파이프 연결구가 있는 기계의 연결구는 투입구가 앞을 보게 돌린 기계의 기준점에서 잰다.
struct PipedMachine
{
	// 기준점에서 앞뒤와 옆으로 잰 거리.
	struct Port
	{
		double Along;
		double Side;
	};
	double X;
	double Y;
	std::int32_t Tiles;
	std::int32_t DepthTiles;
	double TopMeters;
	std::array<Port, 3> Belts;
	std::array<Port, 2> Pipes;
	// 파이프가 벽에서 연결구까지 옆으로 비껴 가는 거리.
	double PipeShift;
	Port Made;
	Port FluidOut;
	// 파이프가 연결구에서 뒤쪽 벽까지 옆으로 비껴 가는 거리.
	double FluidOutShift;
	double CollectorX;
	Vector Pole;
	Vector Power;
	double PipeZ = PipePortZ;
};

const PipedMachine* PipedMachineOf(Part machine)
{
	static const PipedMachine Blender{15.0, 16.0, 3, 4, 16.0, {{{-7.0, -6.0}, {-7.0, -2.0}, {}}}, {{{-7.0, 2.0}, {-7.0, 6.0}}}, 0.0, {7.0, 2.0}, {7.4, 6.0}, 4.0, 27.0, {30.0, 27.0, 0.0}, {-6.9, 8.81, 10.94}};
	static const PipedMachine Refinery{21.0, 10.0, 2, 5, 24.0, {{{-9.0, 2.0}, {}, {}}}, {{{-9.0, -2.0}, {}}}, 2.0, {9.0, 2.0}, {9.0, -2.0}, -2.0, 34.0, {37.0, 9.0, 0.0}, {9.69, 0.0, 18.72}};
	static const PipedMachine Encoder{30.0, 16.0, 3, 7, 16.0, {{{-24.6, -2.0}, {-24.6, 2.0}, {-21.0, 6.0}}}, {{{-20.9, -6.0}, {}}}, 4.0, {21.0, 2.0}, {21.6, -2.0}, 0.0, 0.0, {16.0, 4.0, 0.0}, {-20.3, -8.58, 4.79}};
	static const PipedMachine Converter{15.0, 16.0, 3, 4, 20.0, {{{-6.8, -2.0}, {-6.8, 2.0}, {}}}, {{{}, {}}}, 0.0, {6.6, -2.0}, {7.0, 2.0}, 0.0, 27.0, {4.0, 4.0, 0.0}, {-7.67, -5.25, 5.08}};
	static const PipedMachine Packager{15.0, 12.0, 2, 4, 16.0, {{{-3.0, 0.0}, {}, {}}}, {{{-3.8, 0.0}, {}}}, 6.0, {3.0, 0.0}, {3.5, 0.0}, -6.0, 24.0, {22.0, 3.0, 0.0}, {-0.48, -2.19, 10.74}, 3.75};
	switch (machine)
	{
	case Part::Blender: return &Blender;
	case Part::OilRefinery: return &Refinery;
	case Part::QuantumEncoder: return &Encoder;
	case Part::Converter: return &Converter;
	case Part::Packager: return &Packager;
	default: return nullptr;
	}
}

bool TakesSolids(RecipeKind recipe) { return FactsOf(recipe).OutsideInputs > FactsOf(recipe).Fluids; }
bool SendsBelt(RecipeKind recipe) { return !FactsOf(recipe).MakesFluid || FactsOf(recipe).GivesByproduct; }
bool SendsPipe(RecipeKind recipe) { return FactsOf(recipe).MakesFluid || FactsOf(recipe).GivesByproduct; }

// 벨트 둘과 파이프가 함께 들어오는 입자 가속기는 한 칸 뒤로 물러난다.
bool IsCrowded(RecipeKind recipe) { return MachineOf(recipe) == Part::ParticleAccelerator && FactsOf(recipe).OutsideInputs > 2; }

bool UsesPipedMachine(const Production& production) { return PipedMachineOf(MachineOf(production.Lanes.front().front())) != nullptr; }

// 이 기계들은 제 칸보다 오른쪽으로 나와 있다.
bool NeedsAisle(Product product)
{
	const Part machine = MachineOf(RecipeOf({product}));
	return MakesPower(product) || machine == Part::Blender || machine == Part::QuantumEncoder;
}

// 재료마다 벽 한 칸을 쓴다.
std::int32_t TilesOf(const std::vector<RecipeKind>& lane)
{
	if (MachineOf(lane.front()) == Part::Manufacturer)
	{
		return ManufacturerTiles;
	}
	if (MachineOf(lane.front()) == Part::ParticleAccelerator)
	{
		return AcceleratorTiles;
	}
	if (const PipedMachine* layout = PipedMachineOf(MachineOf(lane.front())))
	{
		return layout->Tiles;
	}
	if (Generates(MachineOf(lane.front())))
	{
		return GeneratorOf(MachineOf(lane.front())).Tiles;
	}
	return OutsideInputs(lane) > 1 ? 2 : 1;
}

std::int32_t TilesPerLine(const Production& production)
{
	return std::accumulate(production.Lanes.begin(), production.Lanes.end(), 0, [](std::int32_t tiles, const std::vector<RecipeKind>& lane) { return tiles + TilesOf(lane); });
}

std::int32_t DepthTilesOf(const Production& production)
{
	constexpr std::int32_t Depths[] = {4, 5, 7};
	if (MakesPower(production))
	{
		return SplitsAtoms(production) ? ReactorDepthTiles : BurnsBiomass(production) ? BurnerDepthTiles + FuelStageTiles * static_cast<std::int32_t>(production.Fuel.size()) : PowerDepthTiles;
	}
	if (Manufactures(production))
	{
		return ManufacturerDepthTiles;
	}
	if (Accelerates(production))
	{
		return AcceleratorDepthTiles + (IsCrowded(production.Lanes.front().front()) ? 1 : 0);
	}
	if (const PipedMachine* layout = PipedMachineOf(MachineOf(production.Lanes.front().front())))
	{
		return layout->DepthTiles + 2 * static_cast<std::int32_t>(production.Lanes.front().size() - 1);
	}
	return !production.Assemblies.empty() ? AssemblyDepthTiles[production.Assemblies.size() - 1] : Depths[production.Lanes.front().size() - 1];
}

// 기계 하나로 끝나는 줄은 뒤의 한 칸이 빈다.
std::int32_t DeckDepthTilesOf(const Production& production)
{
	constexpr std::int32_t ShortTiles = 3;
	const bool isLaned = !MakesPower(production) && !Manufactures(production) && !Accelerates(production) && !UsesPipedMachine(production);
	const bool isShort = isLaned && production.Assemblies.empty() && production.Lanes.front().size() == 1 && MachineOf(production.Lanes.front().front()) != Part::Assembler;
	return isShort ? ShortTiles : DepthTilesOf(production);
}

struct LineRates
{
	double Product = 0.0;
	std::vector<RawFlow> Raws;
	double Byproduct = 0.0;
	double Waste = 0.0;
};

double PerMinuteOf(const Catalog& catalog, std::size_t beltGrade) { return beltGrade == 0 ? catalog.BeltPerMinute : catalog.FasterBelts[beltGrade - 1].PerMinute; }

LineRates LaneRates(const std::vector<RecipeKind>& stages, const Catalog& catalog, double beltPerMinute)
{
	if (OutsideInputs(stages) == 0)
	{
		const ProductionRecipe& recipe = *catalog.Recipes[Index(stages.front())];
		return {std::min(FactsOf(stages.front()).MakesFluid ? catalog.PipePerMinute : beltPerMinute, 60.0 / recipe.DurationSeconds * recipe.OutputPerCycle), {}};
	}
	double flow = IsFluid({stages.front(), 0, 0.0}) ? catalog.PipePerMinute : beltPerMinute;
	double productPerOre = 1.0;
	double byproductPerOre = 0.0;
	double secondPerOre = 0.0;
	std::array<double, 2> morePerOre{};
	for (const RecipeKind stage : stages)
	{
		const ProductionRecipe& recipe = *catalog.Recipes[Index(stage)];
		const double ratio = recipe.OutputPerCycle / recipe.InputPerCycle;
		const auto limitOf = [&](std::size_t input) { return IsFluid({stage, input, 0.0}) ? catalog.PipePerMinute : beltPerMinute; };
		double consumed = std::min(flow, 60.0 / recipe.DurationSeconds * recipe.InputPerCycle);
		if (recipe.SecondInputPerCycle > 0.0)
		{
			secondPerOre = recipe.SecondInputPerCycle / recipe.InputPerCycle;
			consumed = std::min(consumed, limitOf(1) / secondPerOre);
		}
		for (std::size_t more = 0; more < morePerOre.size(); ++more)
		{
			if (recipe.MoreInputsPerCycle[more] > 0.0)
			{
				morePerOre[more] = recipe.MoreInputsPerCycle[more] / recipe.InputPerCycle;
				consumed = std::min(consumed, limitOf(more + 2) / morePerOre[more]);
			}
		}
		if (recipe.ByproductPerCycle > 0.0)
		{
			byproductPerOre = recipe.ByproductPerCycle / recipe.InputPerCycle;
			consumed = std::min(consumed, (FactsOf(stage).MakesFluid ? beltPerMinute : catalog.PipePerMinute) / byproductPerOre);
		}
		flow = std::min(FactsOf(stage).MakesFluid ? catalog.PipePerMinute : beltPerMinute, consumed * ratio);
		productPerOre *= ratio;
	}
	const double ore = flow / productPerOre;
	const double raws[] = {ore, ore * secondPerOre, ore * morePerOre[0], ore * morePerOre[1]};
	LineRates rates{flow, {}, ore * byproductPerOre};
	for (std::size_t input = 0; input < static_cast<std::size_t>(OutsideInputs(stages)); ++input)
	{
		rates.Raws.push_back({stages.front(), input, raws[input]});
	}
	return rates;
}

double FuelPerMinute(RecipeKind power, const Catalog& catalog)
{
	const ProductionRecipe& recipe = *catalog.Recipes[Index(power)];
	return 60.0 / recipe.DurationSeconds * recipe.InputPerCycle;
}

// 기본 벨트로 원료를 받는 연료 제작기 한 줄이 대는 연소기의 수.
std::size_t BurnersPerMaker(const Production& production, const Catalog& catalog)
{
	const double made = LaneRates(production.Fuel, catalog, catalog.BeltPerMinute).Product;
	return static_cast<std::size_t>(std::max(1.0, std::floor(made / FuelPerMinute(production.Lanes.front().front(), catalog) + 1e-9)));
}

LineRates RatesOf(const Production& production, const Catalog& catalog, double beltPerMinute)
{
	if (MakesPower(production))
	{
		const RecipeKind kind = production.Lanes.front().front();
		const ProductionRecipe& recipe = *catalog.Recipes[Index(kind)];
		const double cycles = 60.0 / recipe.DurationSeconds;
		LineRates rates{recipe.OutputPerCycle, {{kind, 0, cycles * recipe.InputPerCycle}}, 0.0, cycles * recipe.WastePerCycle};
		if (FactsOf(kind).OutsideInputs > 1)
		{
			rates.Raws.push_back({kind, 1, cycles * recipe.SecondInputPerCycle});
		}
		if (!production.Fuel.empty())
		{
			const LineRates maker = LaneRates(production.Fuel, catalog, catalog.BeltPerMinute);
			rates.Raws = {{production.Fuel.front(), 0, rates.Raws.front().PerMinute * maker.Raws.front().PerMinute / maker.Product}};
		}
		return rates;
	}
	LineRates made = LaneRates(production.Lanes.front(), catalog, beltPerMinute);
	for (std::size_t assembly = 0; assembly < production.Assemblies.size(); ++assembly)
	{
		LineRates lane = LaneRates(production.Lanes[assembly + 1], catalog, beltPerMinute);
		const ProductionRecipe& recipe = *catalog.Recipes[Index(production.Assemblies[assembly])];
		const double front = recipe.SidePartFirst ? recipe.SecondInputPerCycle : recipe.InputPerCycle;
		const double side = recipe.SidePartFirst ? recipe.InputPerCycle : recipe.SecondInputPerCycle;
		const double cycles = std::min({60.0 / recipe.DurationSeconds, made.Product / front, lane.Product / side, beltPerMinute / recipe.OutputPerCycle});
		const auto slowTo = [](LineRates& rates, double use) { std::for_each(rates.Raws.begin(), rates.Raws.end(), [&](RawFlow& raw) { raw.PerMinute *= use; }); };
		slowTo(made, cycles * front / made.Product);
		slowTo(lane, cycles * side / lane.Product);
		made.Product = cycles * recipe.OutputPerCycle;
		made.Raws.insert(made.Raws.end(), lane.Raws.begin(), lane.Raws.end());
	}
	if (SharesInlets(production))
	{
		const double total = std::accumulate(made.Raws.begin(), made.Raws.end(), 0.0, [](double sum, const RawFlow& raw) { return sum + raw.PerMinute; });
		// 레인을 모두 합친 원료가 한 줄의 입구 하나로 들어온다.
		const double use = std::min(1.0, (IsFluid(made.Raws.front()) ? catalog.PipePerMinute : beltPerMinute) / total);
		made.Product *= use;
		made.Raws = {{production.Lanes.front().front(), 0, total * use}};
	}
	return made;
}

std::size_t BeltGradeFor(const Production& production, const Catalog& catalog)
{
	if (Stores(production))
	{
		// 얼마나 들어올지 몰라 들어오는 벨트를 늦추지 않게 한다.
		const auto fastest = std::find_if(catalog.FasterBelts.rbegin(), catalog.FasterBelts.rend(), [](const FasterBelt& belt) { return belt.Unlocked; });
		return static_cast<std::size_t>(catalog.FasterBelts.rend() - fastest);
	}
	std::size_t chosen = 0;
	double most = RatesOf(production, catalog, catalog.BeltPerMinute).Product;
	for (std::size_t grade = 1; grade <= catalog.FasterBelts.size(); ++grade)
	{
		const double product = catalog.FasterBelts[grade - 1].Unlocked ? RatesOf(production, catalog, PerMinuteOf(catalog, grade)).Product : 0.0;
		if (product > most + 1e-9)
		{
			chosen = grade;
			most = product;
		}
	}
	return chosen;
}

double MegawattsOf(RecipeKind recipe, const Catalog& catalog)
{
	switch (MachineOf(recipe))
	{
	case Part::Smelter: return catalog.SmelterMegawatts;
	case Part::Constructor: return catalog.ConstructorMegawatts;
	case Part::Foundry: return catalog.FoundryMegawatts;
	case Part::Manufacturer: return catalog.ManufacturerMegawatts;
	case Part::Blender: return catalog.BlenderMegawatts;
	case Part::OilRefinery: return catalog.RefineryMegawatts;
	case Part::Packager: return catalog.PackagerMegawatts;
	case Part::ParticleAccelerator:
	case Part::QuantumEncoder:
	case Part::Converter: return catalog.Recipes[Index(recipe)]->Megawatts;
	case Part::SmallStorage:
	case Part::LargeStorage:
	case Part::CoalGenerator:
	case Part::FuelGenerator:
	case Part::NuclearGenerator:
	case Part::BiomassGenerator: return 0.0;
	default: return catalog.AssemblerMegawatts;
	}
}

double Length(const Connection& connection)
{
	const Vector& a = connection.From.Position;
	const Vector& b = connection.To.Position;
	return std::hypot(b.X - a.X, b.Y - a.Y, b.Z - a.Z);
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
		: mPlan(plan), mCatalog(catalog), mProduction(production), mWithBuilding(request.WithBuilding), mStackedX(request.WithBuilding ? TileMeters : DeckStackedX), mHasForecourt(Entrances()[request.Entrance].HasForecourt), mHasYard(Entrances()[request.Entrance].HasYard), mFuelMeters(FuelStageTiles * TileMeters * static_cast<double>(production.Fuel.size())), mShell(plan, catalog, request.Style, request.Shape, EavesOf(plan))
	{
	}

	void AddPowerPlant()
	{
		const RecipeKind recipe = mProduction.Lanes.front().front();
		const double fuelPerLine = FuelPerMinute(recipe, mCatalog);
		const GeneratorLayout& layout = GeneratorOf(MachineOf(recipe));
		if (SplitsAtoms(mProduction))
		{
			AddReactor(recipe, layout);
			return;
		}
		if (BurnsBiomass(mProduction))
		{
			AddBurners(recipe, layout, fuelPerLine);
			return;
		}
		std::vector<std::vector<std::size_t>> generators;
		for (std::int32_t line = 0; line < mPlan.Lines; ++line)
		{
			const double y = (line + 0.5) * layout.Tiles * TileMeters;
			generators.push_back({Place(MachineOf(recipe), {layout.X, y, 0.0}, Direction::Back, recipe)});
			mPlan.Openings.push_back({layout.ChimneyTileX, line * layout.Tiles + layout.ChimneyTileY, y + layout.ChimneySide});
		}
		if (MachineOf(recipe) == Part::CoalGenerator)
		{
			AddSolidFuel(generators, LinesPerBelt(Part::Splitter, fuelPerLine), CoalIn, CoalSide);
		}
		AddGeneratorPipes(generators, layout);
		std::optional<std::size_t> previous;
		for (const std::vector<std::size_t>& generator : generators)
		{
			const std::size_t pole = Place(Part::PowerPole, {GeneratorPoleX, mPlan.Placements[generator.front()].Position.Y, 0.0});
			Wire(Top(pole), At(generator.front(), layout.Power.X, layout.Power.Y, layout.Power.Z));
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
			mOrigin = {mPlan.Storeys > 1 ? mStackedX : 0.0, StoreyAside[storey], storey * mPlan.StoreyMeters};
			mAssemblers.clear();
			AddStorey(orePerLine, productPerLine);
			if (mPlan.Storeys > 1 && !mPlan.LightPoles.empty())
			{
				AddTrunk();
			}
		}
		if (!mTrunk.empty())
		{
			mPlan.ExternalPowerPole = mTrunk.front();
		}
	}

	void AddStack(const StackLayout& layout)
	{
		mPlan.Placements = layout.Placements;
		mPlan.Connections = layout.Connections;
		mPlan.LightPoles = layout.StoreyPoles;
		mPlan.ExternalPowerPole = layout.StoreyPoles.front();
		std::transform(layout.Inlets.begin(), layout.Inlets.end(), std::back_inserter(mInletYs), [](const StackInlet& inlet) { return inlet.Y; });
		mOutletYs = layout.OutletYs;
	}

	// 토대는 이음이 가리키지 않는 맨 뒤의 부품이라 빼도 번호가 어긋나지 않는다.
	void AddDeck(bool ownGround)
	{
		if (mShell.Use(Part::Floor))
		{
			AddFloors();
		}
		if (ownGround)
		{
			std::erase_if(mPlan.Placements, [](const Placement& p) { return p.Kind == Part::Floor && p.Position.Z == 0.0; });
		}
		mPlan.HeightMeters = OccupiedHeightMeters(mPlan);
	}

	void AddShell(bool withWindows)
	{
		mPlan.HeightMeters = 0.0;
		mPlan.Substituted.clear();
		mPlan.Missing.clear();
		mPlan.HasWalls = false;
		mPlan.HasRoof = false;
		mPlan.ForecourtMeters = 0.0;
		mPlan.HasYard = false;
		if (!mShell.Use(Part::Floor))
		{
			return;
		}
		mPlan.HeightMeters = EavesOf(mPlan);
		AddFloors();
		AddForecourt();
		const std::int32_t rowsPerStorey = mPlan.Storeys > 1 ? static_cast<std::int32_t>(mPlan.StoreyMeters / WallMeters) : static_cast<std::int32_t>(WindowStepMeters(mPlan.TopMeters) / WallMeters);
		if (!mShell.AddWalls(withWindows, rowsPerStorey, [this](Direction facing, std::int32_t tile, std::int32_t row, Part usual) { return WallAt(facing, tile, row, usual); }))
		{
			return;
		}
		AddPipeHoles();
		mShell.AddRoof();
	}

private:
	void AddReactor(RecipeKind recipe, const GeneratorLayout& layout)
	{
		const double y = layout.Tiles * TileMeters / 2.0;
		const std::size_t reactor = Place(Part::NuclearGenerator, {layout.X, y, 0.0}, Direction::Back, recipe);
		BringIn(y - ReactorBeltSide, At(reactor, -ReactorBeltIn, -ReactorBeltSide, BeltZ));
		if (mPlan.WastePerMinute > 0.0)
		{
			const Endpoint waste = At(reactor, -ReactorBeltIn, ReactorBeltSide, BeltZ);
			mInletYs.push_back(waste.Position.Y);
			Belt(waste, {std::nullopt, {-BeltOverhang, waste.Position.Y, BeltZ}});
		}
		AddGeneratorPipes({{reactor}}, layout);
		const std::size_t pole = Place(Part::PowerPole, {ReactorPoleX, ReactorPoleY, 0.0});
		const std::size_t corner = Place(Part::PowerPole, {ReactorCornerX, ReactorCornerY, 0.0});
		Wire(Top(pole), At(reactor, layout.Power.X, layout.Power.Y, layout.Power.Z));
		Wire(Top(pole), Top(corner));
		mPlan.LightPoles.push_back(corner);
		mPlan.ExternalPowerPole = corner;
	}

	void AddBurners(RecipeKind recipe, const GeneratorLayout& layout, double fuelPerLine)
	{
		std::vector<std::vector<std::size_t>> burners;
		for (std::int32_t line = 0; line < mPlan.Lines; ++line)
		{
			burners.push_back({Place(Part::BiomassGenerator, {layout.X + mFuelMeters, CenterY(line) + BurnerAside, 0.0}, Direction::Back, recipe)});
		}
		const std::size_t perBelt = LinesPerBelt(Part::Splitter, fuelPerLine);
		const std::size_t groupSize = mProduction.Fuel.empty() ? perBelt : std::min(perBelt, BurnersPerMaker(mProduction, mCatalog));
		AddSolidFuel(burners, groupSize, BurnerIn, 0.0);
		const double cornerY = mPlan.Placements[burners.front().front()].Position.Y + BurnerPoleSide;
		std::size_t previous = Place(Part::PowerPole, {BurnerCornerX + mFuelMeters, cornerY, 0.0});
		mPlan.LightPoles.push_back(previous);
		for (const std::vector<std::size_t>& burner : burners)
		{
			const std::size_t pole = Place(Part::PowerPole, {BurnerPoleX + mFuelMeters, mPlan.Placements[burner.front()].Position.Y + BurnerPoleSide, 0.0});
			Wire(Top(pole), At(burner.front(), layout.Power.X, layout.Power.Y, layout.Power.Z));
			Wire(Top(previous), Top(pole));
			previous = pole;
			const auto maker = std::find_if(mFuelMakers.begin(), mFuelMakers.end(), [&](const std::vector<std::size_t>& one) { return mPlan.Placements[one.front()].Position.Y == mPlan.Placements[burner.front()].Position.Y; });
			if (maker == mFuelMakers.end())
			{
				continue;
			}
			const std::size_t feeder = Place(Part::PowerPole, {FuelPoleX, mPlan.Placements[pole].Position.Y, 0.0});
			Wire(Top(pole), Top(feeder));
			for (const std::size_t machine : *maker)
			{
				Wire(Top(feeder), PowerOf(machine));
			}
		}
		mPlan.ExternalPowerPole = previous;
	}

	// 연료를 안에서 만들면 원료를 제작기로 받고, 다 만든 연료를 넘긴다.
	void BringFuel(double y, const Endpoint& to)
	{
		if (mProduction.Fuel.empty())
		{
			BringIn(y, to);
			return;
		}
		std::vector<std::size_t> makers;
		for (const RecipeKind recipe : mProduction.Fuel)
		{
			const std::size_t maker = Place(MachineOf(recipe), {FuelMakerX + static_cast<double>(makers.size()) * StageMeters, y, 0.0}, Direction::Back, recipe);
			if (makers.empty())
			{
				BringIn(y, Into(maker));
			}
			else
			{
				Belt(OutOf(makers.back()), Into(maker));
			}
			makers.push_back(maker);
		}
		Belt(OutOf(makers.back()), to);
		mFuelMakers.push_back(std::move(makers));
	}

	void AddAccelerator()
	{
		const RecipeKind recipe = mProduction.Lanes.front().front();
		const double back = IsCrowded(recipe) ? TileMeters : 0.0;
		const std::size_t machine = Place(Part::ParticleAccelerator, {AcceleratorX + back, AcceleratorTiles * TileMeters / 2.0, 0.0}, Direction::Back, recipe);
		const double firstY = CenterY(0);
		const double aside = CenterY(1);
		const std::int32_t fluids = FactsOf(recipe).Fluids;
		const std::int32_t solids = FactsOf(recipe).OutsideInputs - fluids;
		if (solids > 0)
		{
			BringIn(firstY, At(machine, -AcceleratorIn, -AcceleratorFirstIn, BeltZ));
		}
		if (solids > 1)
		{
			const Endpoint second = At(machine, -AcceleratorIn, -AcceleratorSecondIn, BeltZ);
			const std::size_t turn = Place(Part::Merger, {SplitterX, aside, BeltZ}, Direction::Left);
			const std::size_t entry = Place(Part::Merger, {SplitterX, second.Position.Y, BeltZ}, Direction::Back);
			BringIn(aside, At(turn, -JunctionPort, 0.0, 0.0));
			Belt(At(turn, 0.0, -JunctionPort, 0.0), At(entry, 0.0, JunctionPort, 0.0));
			Belt(At(entry, JunctionPort, 0.0, 0.0), second);
		}
		if (fluids > 0)
		{
			const Endpoint in = At(machine, -AcceleratorPipeIn, -AcceleratorPipeSide, PipePortZ);
			Pipe({std::nullopt, {-BeltOverhang, in.Position.Y + (IsCrowded(recipe) ? AcceleratorCrowdedPipeShift : 0.0), PipeEntryZ}}, in);
		}

		const Endpoint made = OutOf(machine);
		const std::size_t collector = Place(Part::Merger, {AcceleratorCollectorX + back, made.Position.Y, BeltZ}, Direction::Right);
		const std::size_t exit = Place(Part::Merger, {AcceleratorCollectorX + back, aside, BeltZ}, Direction::Back);
		Belt(made, At(collector, -JunctionPort, 0.0, 0.0));
		Belt(At(collector, 0.0, JunctionPort, 0.0), At(exit, 0.0, -JunctionPort, 0.0));
		SendOut(At(exit, JunctionPort, 0.0, 0.0), aside);

		const std::size_t pole = Place(Part::PowerPole, {AcceleratorPoleX + back, AcceleratorPoleY, 0.0});
		Wire(Top(pole), At(machine, -AcceleratorPowerX, -AcceleratorPowerY, AcceleratorPowerZ));
		mPlan.ExternalPowerPole = pole;
		mPlan.LightPoles.push_back(pole);
	}

	void AddPiped(double productPerLine)
	{
		const RecipeKind recipe = mProduction.Lanes.front().front();
		const PipedMachine& layout = *PipedMachineOf(MachineOf(recipe));
		const auto fluids = static_cast<std::size_t>(FactsOf(recipe).Fluids);
		const std::size_t solids = static_cast<std::size_t>(FactsOf(recipe).OutsideInputs) - fluids;
		std::vector<std::vector<std::size_t>> machines;
		for (std::int32_t line = 0; line < mPlan.Lines; ++line)
		{
			const double y = line * TilesPerLine(mProduction) * TileMeters + layout.Y;
			const std::size_t machine = Place(MachineOf(recipe), {layout.X, y, 0.0}, Direction::Back, recipe);
			machines.push_back({machine});
			const std::vector<RecipeKind>& stages = mProduction.Lanes.front();
			for (std::size_t stage = 1; stage < stages.size(); ++stage)
			{
				const std::size_t maker = Place(MachineOf(stages[stage]), {RefinedMakerX + static_cast<double>(stage - 1) * StageMeters, y + layout.Made.Side, 0.0}, Direction::Back, stages[stage]);
				Belt(OutOf(machines.back().back()), Into(maker));
				machines.back().push_back(maker);
			}
			for (std::size_t input = 0; input < solids; ++input)
			{
				BringIn(y + layout.Belts[input].Side, At(machine, layout.Belts[input].Along, layout.Belts[input].Side, BeltZ));
			}
			for (std::size_t input = 0; input < fluids; ++input)
			{
				Pipe({std::nullopt, {-BeltOverhang, y + layout.Pipes[input].Side - layout.PipeShift, PipeEntryZ}}, At(machine, layout.Pipes[input].Along, layout.Pipes[input].Side, layout.PipeZ));
			}
			if (SendsPipe(recipe))
			{
				Pipe(At(machine, layout.FluidOut.Along, layout.FluidOut.Side, layout.PipeZ), {std::nullopt, {layout.DepthTiles * TileMeters + BeltOverhang, y + layout.FluidOut.Side + layout.FluidOutShift, PipeEntryZ}});
			}
			if (MachineOf(recipe) == Part::OilRefinery)
			{
				mPlan.Openings.push_back({RefineryChimneyTileX, line * layout.Tiles + RefineryChimneyTileY, y});
			}
		}
		if (SendsBelt(recipe))
		{
			const std::size_t makers = mProduction.Lanes.front().size() - 1;
			const double collectorX = makers > 0 ? RefinedMakerX + static_cast<double>(makers - 1) * StageMeters + MergerGap : layout.CollectorX;
			// 나가는 파이프가 모으는 벨트를 건너지 않게 한다.
			AddOutlets(machines, SendsPipe(recipe) ? 1 : LinesPerBelt(Part::Merger, productPerLine), collectorX);
		}
		AddPower(machines);
	}

	void AddStorey(double orePerLine, double productPerLine)
	{
		if (Accelerates(mProduction))
		{
			AddAccelerator();
			return;
		}
		if (UsesPipedMachine(mProduction))
		{
			AddPiped(productPerLine);
			return;
		}
		if (Stores(mProduction))
		{
			AddStorages();
			return;
		}
		const std::size_t branches = mProduction.Lanes.size();
		std::vector<std::vector<std::size_t>> machines(static_cast<std::size_t>(mPlan.Lines / mPlan.Storeys) * branches);
		for (std::size_t lane = 0; lane < machines.size(); ++lane)
		{
			const std::vector<RecipeKind>& stages = mProduction.Lanes[lane % branches];
			for (std::size_t stage = 0; stage < stages.size(); ++stage)
			{
				const Part machine = MachineOf(stages[stage]);
				const double x = machine == Part::Assembler ? PairedAssemblerX : machine == Part::Manufacturer ? ManufacturerX : MachineX(stage + SkippedStages(lane % branches));
				// 주조소의 출력구는 레인 가운데에, 조립기와 제조기의 출력구는 기계 가운데에 있다.
				const bool isAside = FactsOf(stages[stage]).OutsideInputs > 1 || MachineOf(stages.front()) == Part::Assembler;
				machines[lane].push_back(Place(machine, {x, LaneY(lane) - (isAside ? PairSide : 0.0), 0.0}, Direction::Back, stages[stage]));
				if (stage > 0)
				{
					Belt(OutOf(machines[lane][stage - 1]), Into(machines[lane][stage]));
				}
			}
		}
		if (Manufactures(mProduction))
		{
			AddManufacturerInlets(machines);
		}
		else if (!SharesInlets(mProduction))
		{
			AddOwnInlets(machines);
		}
		else
		{
			AddInlets(machines, Has(Part::Splitter) ? LinesPerBelt(Part::Splitter, orePerLine) * branches : 1);
		}
		if (!mProduction.Assemblies.empty())
		{
			AddAssembly(machines, LinesPerBelt(Part::Merger, productPerLine));
		}
		else if (mPlan.Placements[machines.front().front()].Kind == Part::Assembler || Manufactures(mProduction))
		{
			AddPairedOutlets(machines, LinesPerBelt(Part::Merger, productPerLine));
		}
		else
		{
			AddOutlets(machines, LinesPerBelt(Part::Merger, productPerLine), MachineX(mProduction.Lanes.front().size() - 1) + MergerGap);
		}
		AddPower(machines);
	}

	void AddStorages()
	{
		const Part body = MachineOf(mProduction.Lanes.front().front());
		const std::size_t lines = static_cast<std::size_t>(mPlan.Lines / mPlan.Storeys);
		for (std::size_t line = 0; line < lines; ++line)
		{
			const double y = LaneY(line);
			const std::size_t storage = Place(body, {StorageX, y, 0.0});
			BringIn(y, At(storage, -StoragePort, 0.0, BeltZ));
			SendOut(At(storage, StoragePort, 0.0, BeltZ), y);
		}
		// 전력은 건물의 조명만 쓴다.
		if (mWithBuilding)
		{
			AddPower(std::vector<std::vector<std::size_t>>(lines));
		}
	}

	void AddSolidFuel(const std::vector<std::vector<std::size_t>>& generators, std::size_t groupSize, double along, double side)
	{
		const auto in = [&](std::size_t generator) { return At(generator, -along, side, BeltZ); };
		std::size_t previous = 0;
		for (std::size_t line = 0; line < generators.size(); ++line)
		{
			const std::size_t generator = generators[line].front();
			const double y = mPlan.Placements[generator].Position.Y + side;
			if (generators.size() == 1)
			{
				BringFuel(y, in(generator));
				return;
			}
			const bool isFirst = line % groupSize == 0;
			const std::size_t splitter = Place(Part::Splitter, {SplitterX + mFuelMeters, y, BeltZ}, isFirst ? Direction::Back : Direction::Right);
			if (isFirst)
			{
				BringFuel(y, At(splitter, -JunctionPort, 0.0, 0.0));
			}
			else
			{
				Belt(At(previous, 0.0, JunctionPort, 0.0), At(splitter, 0.0, -JunctionPort, 0.0));
			}
			Belt(At(splitter, JunctionPort, 0.0, 0.0), in(generator));
			previous = splitter;
		}
	}

	void AddGeneratorPipes(const std::vector<std::vector<std::size_t>>& generators, const GeneratorLayout& layout)
	{
		const auto in = [&](std::size_t generator) { return At(generator, -layout.PipeIn, layout.PipeSide, layout.PipeZ); };
		std::size_t previous = 0;
		for (std::size_t line = 0; line < generators.size(); ++line)
		{
			const std::size_t generator = generators[line].front();
			const double y = mPlan.Placements[generator].Position.Y + layout.PipeSide;
			const Endpoint outside{std::nullopt, {-BeltOverhang, y, PipeEntryZ}};
			if (generators.size() == 1)
			{
				Pipe(outside, in(generator));
				return;
			}
			// 갈라지는 쪽을 본다. 첫 분기는 옆 발전기로, 나머지는 제 발전기로 가른다.
			const bool isFirst = line == 0;
			const std::size_t junction = Place(Part::PipeJunction, {SplitterX, y, PipeEntryZ}, isFirst ? Direction::Right : Direction::Back);
			Pipe(isFirst ? outside : At(previous, 0.0, JunctionPort, 0.0), isFirst ? At(junction, -JunctionPort, 0.0, 0.0) : At(junction, 0.0, -JunctionPort, 0.0));
			Pipe(At(junction, JunctionPort, 0.0, 0.0), in(generator));
			previous = junction;
		}
	}

	void AddTrunk()
	{
		const double y = LanesPerStorey() * TileMeters + TrunkY - mOrigin.Y;
		const std::size_t trunk = Place(Part::PowerPole, {Manufactures(mProduction) ? ManufacturerPoleX : TrunkX - mOrigin.X, y, 0.0});
		Wire(Top(trunk), Top(mPlan.ExternalPowerPole));
		if (!mTrunk.empty())
		{
			Wire(Top(mTrunk.back()), Top(trunk));
		}
		mTrunk.push_back(trunk);
	}

	std::int32_t LanesPerStorey() const { return mPlan.Lines / mPlan.Storeys * TilesPerLine(mProduction); }

	std::int32_t FirstTile(std::size_t lane) const
	{
		const std::size_t branches = mProduction.Lanes.size();
		std::int32_t tile = static_cast<std::int32_t>(lane / branches) * TilesPerLine(mProduction);
		for (std::size_t before = 0; before < lane % branches; ++before)
		{
			tile += TilesOf(mProduction.Lanes[before]);
		}
		return tile;
	}
	// 원료가 여럿인 레인은 여러 칸을 쓰고, 기계의 출력구가 있는 칸에서 이어진다.
	std::int32_t LaneTile(std::size_t lane) const { return FirstTile(lane) + TilesOf(mProduction.Lanes[lane % mProduction.Lanes.size()]) / 2; }
	double LaneY(std::size_t lane) const { return CenterY(LaneTile(lane)); }

	void AddFloors()
	{
		const std::int32_t ramps = mPlan.Storeys > 1 && mShell.Use(Part::Ramp) ? static_cast<std::int32_t>(mPlan.StoreyMeters / WallMeters) : 0;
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
						mShell.Place(Part::Floor, {CenterY(x), CenterY(y), z});
					}
				}
			}
			for (std::int32_t step = 0; storey + 1 < mPlan.Storeys && step < ramps; ++step)
			{
				mShell.Place(Part::Ramp, {CenterY(FirstRampTile + step), CenterY(mPlan.WidthTiles - 1), z + (step + 0.5) * WallMeters});
			}
		}
	}

	void AddForecourt()
	{
		if (!mHasForecourt || !mShell.Use(Part::ForecourtFloor))
		{
			return;
		}
		mPlan.ForecourtMeters = TileMeters;
		mPlan.HasYard = mHasYard;
		for (std::int32_t y = 0; y < mPlan.WidthTiles; ++y)
		{
			mShell.Place(Part::ForecourtFloor, {-TileMeters / 2.0, CenterY(y), 0.0});
		}
	}

	// 제작기 하나나 셋째 레인의 주조소 하나를 첫 자리에 두면 둘째 조립기까지 벨트 하나로 닿지 않고, 제작기에서 첫째 조립기까지는 게임이 재료를 적게 세는 31 m 가 된다.
	std::size_t SkippedStages(std::size_t branch) const
	{
		if (mProduction.Lanes.size() == 1 || mProduction.Lanes[branch].size() > 1)
		{
			return 0;
		}
		const Part machine = MachineOf(mProduction.Lanes[branch].front());
		return machine == Part::Constructor || (machine == Part::Foundry && branch > 1) ? 1 : 0;
	}

	static double MachineX(std::size_t stage) { return FirstMachineX + static_cast<double>(stage) * StageMeters; }

	bool Has(Part part) const { return mCatalog.Unlocked[Index(part)]; }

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
		case Part::Manufacturer: return At(machine, ManufacturerOut, 0.0, BeltZ);
		case Part::ParticleAccelerator: return At(machine, AcceleratorOut, -AcceleratorOutSide, BeltZ);
		case Part::Blender:
		case Part::OilRefinery:
		case Part::QuantumEncoder:
		case Part::Converter:
		case Part::Packager:
		{
			const PipedMachine& layout = *PipedMachineOf(mPlan.Placements[machine].Kind);
			return At(machine, layout.Made.Along, layout.Made.Side, BeltZ);
		}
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
		return Has(junction) ? static_cast<std::size_t>(std::max(1.0, std::floor(PerMinuteOf(mCatalog, mPlan.BeltGrade) / perLine + 1e-9))) : 1;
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

	// 재료가 섞이지 않게 입구를 나누지 않고 기계마다 따로 받는다.
	void AddOwnInlets(const std::vector<std::vector<std::size_t>>& machines)
	{
		for (std::size_t lane = 0; lane < machines.size(); ++lane)
		{
			const std::size_t machine = machines[lane].front();
			if (TilesOf(mProduction.Lanes[lane % mProduction.Lanes.size()]) == 1)
			{
				BringIn(LaneY(lane), Into(machine));
				continue;
			}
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

	void AddManufacturerInlets(const std::vector<std::vector<std::size_t>>& machines)
	{
		struct Inlet
		{
			double Outside;
			double Port;
			double TurnX;
		};
		// 줄의 왼쪽 끝에서 잰 거리. 투입구보다 재료가 적으면 앞의 것을 비운다.
		constexpr Inlet Inlets[] = {{4.0, 12.0, 8.0}, {12.0, 16.0, 4.0}, {20.0, 20.0, 0.0}, {28.0, 24.0, 4.0}};
		for (std::size_t lane = 0; lane < machines.size(); ++lane)
		{
			const std::size_t machine = machines[lane].front();
			const double left = static_cast<double>(lane) * ManufacturerTiles * TileMeters;
			for (std::size_t index = std::size(Inlets) - static_cast<std::size_t>(OutsideInputs(mProduction.Lanes.front())); index < std::size(Inlets); ++index)
			{
				const Inlet& inlet = Inlets[index];
				const Endpoint port = At(machine, -ManufacturerIn, left + inlet.Port - (LaneY(lane) - PairSide), BeltZ);
				if (inlet.Outside == inlet.Port)
				{
					BringIn(left + inlet.Outside, port);
					continue;
				}
				const bool isRight = inlet.Port > inlet.Outside;
				const double side = isRight ? JunctionPort : -JunctionPort;
				const std::size_t turn = Place(Part::Merger, {inlet.TurnX, left + inlet.Outside, BeltZ}, isRight ? Direction::Right : Direction::Left);
				const std::size_t entry = Place(Part::Merger, {inlet.TurnX, left + inlet.Port, BeltZ}, Direction::Back);
				BringIn(left + inlet.Outside, At(turn, -JunctionPort, 0.0, 0.0));
				Belt(At(turn, 0.0, side, 0.0), At(entry, 0.0, -side, 0.0));
				Belt(At(entry, JunctionPort, 0.0, 0.0), port);
			}
		}
	}

	void AddOutlets(const std::vector<std::vector<std::size_t>>& machines, std::size_t groupSize, double x)
	{
		const auto outY = [&](std::size_t line) { return OutOf(machines[line].back()).Position.Y - mOrigin.Y; };
		for (std::size_t first = 0; first < machines.size(); first += groupSize)
		{
			const std::size_t end = std::min(first + groupSize, machines.size());
			const double y = outY(first);
			if (end - first == 1)
			{
				SendOut(OutOf(machines[first].back()), y);
				continue;
			}
			std::size_t previous = 0;
			for (std::size_t line = first; line < end; ++line)
			{
				const bool isFirst = line == first;
				const std::size_t merger = Place(Part::Merger, {x, outY(line), BeltZ}, isFirst ? Direction::Back : Direction::Left);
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
			const double y = CenterY(FirstTile(lane));
			Endpoint made = OutOf(machines[lane].back());
			double madeY = made.Position.Y - mOrigin.Y;
			for (std::size_t assembly = 0; assembly < mProduction.Assemblies.size(); ++assembly)
			{
				const std::size_t side = lane + assembly + 1;
				const double shift = static_cast<double>(assembly) * AssemblyMeters;
				const Endpoint joined = OutOf(machines[side].back());
				const double middle = joined.Position.Y - mOrigin.Y - PairSide;
				const std::size_t assembler = Place(Part::Assembler, {AssemblerX + shift, middle, 0.0}, Direction::Back, mProduction.Assemblies[assembly]);
				mAssemblers.push_back({assembler, TurnX + shift, side});

				const std::size_t turn = Place(Part::Merger, {TurnX + shift, madeY, BeltZ}, Direction::Right);
				const std::size_t entry = Place(Part::Merger, {TurnX + shift, middle - PairSide, BeltZ}, Direction::Back);
				Belt(made, At(turn, -JunctionPort, 0.0, 0.0));
				Belt(At(turn, 0.0, JunctionPort, 0.0), At(entry, 0.0, -JunctionPort, 0.0));
				Belt(At(entry, JunctionPort, 0.0, 0.0), At(assembler, -AssemblerIn, -PairSide, BeltZ));
				Belt(joined, At(assembler, -AssemblerIn, PairSide, BeltZ));
				made = At(assembler, AssemblerOut, 0.0, BeltZ);
				madeY = middle;
			}

			previous = Collect(made, {collectorX, madeY, BeltZ}, y, line % groupSize == 0 ? std::nullopt : previous);
		}
	}

	void AddPairedOutlets(const std::vector<std::vector<std::size_t>>& machines, std::size_t groupSize)
	{
		const std::size_t stages = mProduction.Lanes.front().size();
		const double x = Manufactures(mProduction) ? ManufacturerCollectorX : stages == 1 ? PairedCollectorX : MachineX(stages - 1) + MergerGap;
		std::optional<std::size_t> previous;
		for (std::size_t line = 0; line < machines.size(); ++line)
		{
			previous = Collect(OutOf(machines[line].back()), {x, LaneY(line) - PairSide, BeltZ}, LaneY(line) - TileMeters, line % groupSize == 0 ? std::nullopt : previous);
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
		const double rightmost = mPlan.WidthTiles * TileMeters - PoleInset;
		const auto rightOf = [this, rightmost](std::size_t lane) { return std::min(static_cast<double>(LaneTile(lane) + 1) * TileMeters, rightmost); };
		if (Manufactures(mProduction))
		{
			PoleRow row{ManufacturerPoleX, {}};
			for (std::size_t lane = 0; lane < machines.size(); ++lane)
			{
				row.Poles.push_back({static_cast<double>(lane) * ManufacturerTiles * TileMeters + ManufacturerPoleY, machines[lane]});
			}
			return {row};
		}
		if (UsesPipedMachine(mProduction))
		{
			const PipedMachine& layout = *PipedMachineOf(MachineOf(mProduction.Lanes.front().front()));
			const bool isRefined = machines.front().size() > 1;
			PoleRow row{layout.Pole.X, {}};
			PoleRow last{layout.Pole.X + StageMeters, {}};
			for (std::size_t line = 0; line < machines.size(); ++line)
			{
				const std::vector<std::size_t>& chain = machines[line];
				const double y = static_cast<double>(line) * TilesPerLine(mProduction) * TileMeters + (isRefined ? RefinedPoleY : layout.Pole.Y);
				row.Poles.push_back({y, {chain.begin(), chain.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(2, chain.size()))}});
				if (chain.size() > 2)
				{
					last.Poles.push_back({y, {chain[2]}});
				}
			}
			return last.Poles.empty() ? std::vector<PoleRow>{row} : std::vector<PoleRow>{row, last};
		}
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
		const std::vector<PoleRow> rows = PoleRowsOf(machines);
		for (const PoleRow& row : rows)
		{
			const bool isFirstRow = &row == &rows.front();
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
					Wire(Top(pole), PowerOf(machine));
				}
				previous = pole;
			}
		}
		mPlan.LightPoles.push_back(lastRow);
	}

	Endpoint PowerOf(std::size_t machine) const
	{
		if (const PipedMachine* layout = PipedMachineOf(mPlan.Placements[machine].Kind))
		{
			return At(machine, layout->Power.X, layout->Power.Y, layout->Power.Z);
		}
		return mPlan.Placements[machine].Kind == Part::Manufacturer ? At(machine, ManufacturerPowerX, ManufacturerPowerY, ManufacturerPowerZ) : At(machine, 0.0, 0.0, WallMeters);
	}

	Endpoint Top(std::size_t pole) const { return At(pole, 0.0, 0.0, PoleTop); }

	std::optional<Part> WallAt(Direction facing, std::int32_t tile, std::int32_t row, Part usual) const
	{
		if (facing == Direction::Front && tile == mPlan.WidthTiles - 1 && row < DoorRows)
		{
			return {};
		}
		const bool isEnd = facing == Direction::Front || facing == Direction::Back;
		return isEnd && row == 0 ? HoleFor(facing == Direction::Front ? mInletYs : mOutletYs, tile).value_or(usual) : usual;
	}

	void AddPipeHoles()
	{
		for (const Connection& pipe : mPlan.Connections)
		{
			if (pipe.Kind != Part::Pipe || (pipe.From.Placement && pipe.To.Placement) || !mShell.Use(Part::PipeWallHole))
			{
				continue;
			}
			const Vector& outside = pipe.From.Placement ? pipe.To.Position : pipe.From.Position;
			mShell.Place(Part::PipeWallHole, {pipe.From.Placement ? mPlan.DepthTiles * TileMeters : 0.0, outside.Y, outside.Z});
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

	Plan& mPlan;
	const Catalog& mCatalog;
	const Production& mProduction;
	bool mWithBuilding;
	double mStackedX;
	bool mHasForecourt;
	bool mHasYard;
	double mFuelMeters;
	Shell mShell;
	Vector mOrigin;
	std::vector<std::size_t> mTrunk;
	std::vector<AssemblerSpot> mAssemblers;
	std::vector<std::vector<std::size_t>> mFuelMakers;
	std::vector<double> mInletYs;
	std::vector<double> mOutletYs;
};
}

bool MakesPower(Product product) { return product == Product::CoalPower || product == Product::FuelPower || product == Product::NuclearPower || product == Product::BiomassPower; }

bool Stores(Product product) { return product == Product::SmallStorage || product == Product::LargeStorage; }
bool Stores(Part machine) { return machine == Part::SmallStorage || machine == Part::LargeStorage; }

bool HasStoreys(const Request& request) { return request.WithBuilding || request.Deck; }

std::int32_t StoreysOf(const Request& request) { return HasStoreys(request) ? std::clamp(request.Storeys, 1, MaxStoreysOf(request)) : 1; }

// 위층으로 올리는 유체에는 펌프가 든다.
std::int32_t MaxStoreysOf(const Request& request)
{
	const Production production = ProductionOf(request);
	return MakesPower(production) || Accelerates(production) || UsesPipedMachine(production) ? 1 : MaxStoreys;
}

std::int32_t ExtractorsFor(double waterPerMinute, double perExtractor) { return static_cast<std::int32_t>(std::ceil(waterPerMinute / perExtractor - 1e-9)); }

std::int32_t MinutesToMake(std::int32_t amount, double perMinute) { return static_cast<std::int32_t>(std::ceil(amount / perMinute - 1e-9)); }

double StoreyMetersOf(const Request& request)
{
	if (BuildsInside(request))
	{
		return StackStoreyMeters;
	}
	const Production production = ProductionOf(request);
	if (Manufactures(production))
	{
		return ManufacturerStoreyMeters;
	}
	if (Accelerates(production))
	{
		return AcceleratorTopMeters;
	}
	if (UsesPipedMachine(production) || SplitsAtoms(production))
	{
		return TopMetersOf(request);
	}
	const std::vector<RecipeKind> recipes = RecipesIn(production);
	return std::any_of(recipes.begin(), recipes.end(), [](RecipeKind recipe) { return MachineOf(recipe) == Part::Assembler; }) ? AssemblyStoreyMeters : StoreyMeters;
}

double TopMetersOf(const Request& request)
{
	if (BuildsInside(request))
	{
		return StackStoreyMeters;
	}
	const Production production = ProductionOf(request);
	if (const PipedMachine* layout = PipedMachineOf(MachineOf(production.Lanes.front().front())))
	{
		return layout->TopMeters;
	}
	return SplitsAtoms(production) ? ReactorTopMeters : Accelerates(production) ? AcceleratorTopMeters : Manufactures(production) ? ManufacturerTopMeters : EavesMeters;
}

std::vector<double> RawsPerMinute(const Plan& plan)
{
	std::vector<double> raws;
	std::transform(plan.Raws.begin(), plan.Raws.end(), std::back_inserter(raws), [](const RawFlow& raw) { return raw.PerMinute; });
	return raws;
}

std::int32_t MaxLinesOf(const Request& request)
{
	const Production production = ProductionOf(request);
	return BurnsBiomass(production) ? MaxBurners : MaxLanes / TilesPerLine(production);
}

std::int32_t MaxLinesOf(const Request& request, const Catalog& catalog) { return BuildsInside(request) ? MostInsideLines(request, catalog) : MaxLinesOf(request); }

std::int32_t RepeatedStoreysOf(const Request& request) { return BuildsInside(request) ? 1 : StoreysOf(request); }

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

std::optional<Locked> LockedAmong(const std::vector<LockedKind>& missing)
{
	return missing.empty() ? std::nullopt : std::optional<Locked>({missing.front(), {missing.begin() + 1, missing.end()}});
}

std::variant<Plan, Locked> AlsoNeeds(const std::vector<Part>& parts, const Catalog& catalog, std::variant<Plan, Locked> made)
{
	std::vector<LockedKind> missing;
	std::copy_if(parts.begin(), parts.end(), std::back_inserter(missing), [&](Part part) { return !catalog.Unlocked[Index(part)]; });
	if (const Locked* locked = std::get_if<Locked>(&made))
	{
		missing.push_back(locked->Missing);
		missing.insert(missing.end(), locked->Rest.begin(), locked->Rest.end());
	}
	const std::optional<Locked> all = LockedAmong(missing);
	return all ? *all : std::move(made);
}

namespace
{
void Enclose(Builder& builder, Plan& plan, const Request& request, const Catalog& catalog, const std::vector<ItemAmount>& owned)
{
	const std::size_t equipment = plan.Placements.size();
	builder.AddShell(true);
	const auto window = std::find_if(plan.Placements.begin(), plan.Placements.end(), [](const Placement& p) { return p.Kind == Part::WindowWall; });
	if (window != plan.Placements.end())
	{
		const std::vector<ItemAmount> shortage = Shortage(TotalCost(plan, catalog, 0), owned);
		const std::vector<ItemAmount>& windowCost = catalog.Cost[SlotOf(window->Style, Part::WindowWall)];
		const std::vector<ItemAmount>& wallCost = catalog.Cost[SlotOf(*UsableStyle(catalog, request.Style, Part::Wall), Part::Wall)];
		const auto isShort = [&](const ItemAmount& item) { return AmountOf(shortage, item.Item) > 0; };
		if (std::any_of(windowCost.begin(), windowCost.end(), isShort)
			&& std::none_of(wallCost.begin(), wallCost.end(), [&](const ItemAmount& item) { return isShort(item) && AmountOf(windowCost, item.Item) > 0; }))
		{
			plan.Placements.resize(equipment);
			builder.AddShell(false);
			plan.WindowsReplaced = true;
		}
	}
}

std::vector<LockedKind> MissingInside(const Request& request, const Catalog& catalog)
{
	const std::vector<RecipeKind> recipes = FlowRecipesOf(request, request.InsideSteps, catalog);
	std::vector<LockedKind> missing;
	for (const Part part : {Part::Smelter, Part::Constructor, Part::Assembler, Part::Foundry, Part::Splitter, Part::Merger, Part::Belt, Part::PowerPole, Part::PowerLine, Part::Lift, Part::Floor})
	{
		const bool isMachine = part == Part::Smelter || part == Part::Constructor || part == Part::Assembler || part == Part::Foundry;
		const bool isNeeded = isMachine ? std::any_of(recipes.begin(), recipes.end(), [&](RecipeKind recipe) { return MachineOf(recipe) == part; }) : part != Part::Floor || StoreysOf(request) > 1 || (request.Deck && !request.WithBuilding && !request.OwnGround);
		if (isNeeded && !catalog.Unlocked[Index(part)])
		{
			missing.push_back(part);
		}
	}
	std::copy_if(recipes.begin(), recipes.end(), std::back_inserter(missing), [&](RecipeKind recipe) { return !catalog.Recipes[Index(recipe)]; });
	return missing;
}

PlanResult PlanInside(const Request& request, const Catalog& catalog, const std::vector<ItemAmount>& owned)
{
	if (const std::optional<Locked> locked = LockedAmong(MissingInside(request, catalog)))
	{
		return *locked;
	}
	const std::variant<StackPick, TooLarge> picked = PickStack(request, catalog);
	if (const TooLarge* large = std::get_if<TooLarge>(&picked))
	{
		return *large;
	}
	const StackPick& pick = std::get<StackPick>(picked);
	Plan plan;
	plan.Lines = pick.Tree.Steps.front().Machines * pick.Tree.Copies;
	plan.Storeys = pick.Storeys;
	plan.BeltGrade = pick.BeltGrade;
	std::vector<RecipeKind> built;
	for (const FlowStep& step : pick.Tree.Steps)
	{
		built.push_back(step.Recipe);
	}
	plan.StoreyMeters = StackStoreyMetersOf(built);
	plan.TopMeters = plan.StoreyMeters;
	plan.MaxPerMinute = request.PerMinute * pick.Scale;
	plan.WidthTiles = pick.Layout.WidthTiles;
	plan.DepthTiles = pick.Layout.DepthTiles;
	for (const StackInlet& inlet : pick.Layout.Inlets)
	{
		plan.Raws.push_back({inlet.Recipe, inlet.Input, inlet.PerMinute * pick.Scale});
	}
	plan.OrePerMinute = plan.Raws.front().PerMinute;
	plan.SecondOrePerMinute = plan.Raws.size() > 1 ? plan.Raws[1].PerMinute : 0.0;
	for (const FlowStep& step : pick.Tree.Steps)
	{
		plan.MaxMegawatts += step.Machines * pick.Tree.Copies * MegawattsOf(step.Recipe, catalog);
	}
	const Production production = ProductionOf(request);
	Builder builder(plan, catalog, production, request);
	builder.AddStack(pick.Layout);
	if (request.WithBuilding)
	{
		Enclose(builder, plan, request, catalog, owned);
	}
	else if (request.Deck && !(request.OwnGround && plan.Storeys == 1))
	{
		builder.AddDeck(request.OwnGround);
	}
	return plan;
}

// boosted 의 단계는 증폭한 레시피로 계산한다.
PlanResult PlanWith(const Request& request, const Catalog& catalog, const std::vector<ItemAmount>& owned, const std::vector<RecipeKind>& boosted)
{
	if (!std::isfinite(request.PerMinute) || request.PerMinute <= 0.0)
	{
		return InvalidRate{};
	}
	if (BuildsInside(request))
	{
		return PlanInside(request, catalog, owned);
	}
	const Production production = ProductionOf(request);
	const std::vector<RecipeKind> recipes = RecipesIn(production);
	const std::int32_t storeys = StoreysOf(request);
	const bool isDeck = request.Deck && !request.WithBuilding && !(request.OwnGround && storeys == 1);
	const auto needs = [&](Part part) {
		if (part == Part::Lift || part == Part::Floor)
		{
			return storeys > 1 || (isDeck && part == Part::Floor);
		}
		if ((part == Part::PowerPole || part == Part::PowerLine) && Stores(production))
		{
			return request.WithBuilding;
		}
		if (part == Part::Pipe)
		{
			const RecipeKind first = production.Lanes.front().front();
			return FactsOf(first).Fluids > 0 || SendsPipe(first);
		}
		if (part == Part::Belt)
		{
			const RecipeKind first = production.Lanes.front().front();
			return TakesSolids(first) || (!Generates(MachineOf(first)) && SendsBelt(first));
		}
		const bool isMachine = part == Part::Smelter || part == Part::Constructor || part == Part::Assembler || part == Part::Foundry || part == Part::Manufacturer || part == Part::ParticleAccelerator || part == Part::Blender || part == Part::OilRefinery || part == Part::QuantumEncoder || part == Part::Converter || part == Part::Packager || Generates(part) || FactoryArchitect::Stores(part);
		return isMachine ? std::any_of(recipes.begin(), recipes.end(), [&](RecipeKind recipe) { return MachineOf(recipe) == part; }) : part != Part::Merger || !production.Assemblies.empty() || Accelerates(production) || (OutsideInputs(production.Lanes.front()) > 1 && !UsesPipedMachine(production) && !MakesPower(production));
	};
	std::vector<LockedKind> missing;
	for (const Part part : {Part::Smelter, Part::Constructor, Part::Assembler, Part::Foundry, Part::Manufacturer, Part::ParticleAccelerator, Part::Blender, Part::OilRefinery, Part::QuantumEncoder, Part::Converter, Part::Packager, Part::CoalGenerator, Part::FuelGenerator, Part::NuclearGenerator, Part::BiomassGenerator, Part::SmallStorage, Part::LargeStorage, Part::Merger, Part::Belt, Part::Pipe, Part::PowerPole, Part::PowerLine, Part::Lift, Part::Floor})
	{
		if (!catalog.Unlocked[Index(part)] && needs(part))
		{
			missing.push_back(part);
		}
	}
	for (const RecipeKind recipe : recipes)
	{
		if (!catalog.Recipes[Index(recipe)] && std::find(missing.begin(), missing.end(), LockedKind(recipe)) == missing.end())
		{
			missing.push_back(recipe);
		}
	}
	// 레시피의 수치를 모르면 줄 수를 정할 수 없다.
	if (std::any_of(recipes.begin(), recipes.end(), [&](RecipeKind recipe) { return !catalog.Recipes[Index(recipe)]; }))
	{
		return *LockedAmong(missing);
	}

	const auto boostOf = [&](RecipeKind recipe) { return std::find(boosted.begin(), boosted.end(), recipe) != boosted.end() ? catalog.Boosts[Index(MachineOf(recipe))] : MachineBoost(); };
	Catalog running = catalog;
	for (const RecipeKind recipe : boosted)
	{
		running.Recipes[Index(recipe)]->OutputPerCycle *= boostOf(recipe).Output;
		running.Recipes[Index(recipe)]->ByproductPerCycle *= boostOf(recipe).Output;
	}
	const std::size_t beltGrade = BeltGradeFor(production, running);
	const LineRates rates = RatesOf(production, running, PerMinuteOf(running, beltGrade));
	const std::int32_t most = MaxLinesOf(request);
	const double linesPerStorey = std::max(1.0, std::ceil((request.PerMinute - ShownRateSlack) / (rates.Product * storeys) - 1e-9));
	if (!(linesPerStorey <= most) && missing.empty())
	{
		return TooLarge{rates.Product * most * storeys};
	}
	const double lines = linesPerStorey * storeys;
	for (const Part part : {Part::PipeJunction, Part::Splitter})
	{
		const RecipeKind first = production.Lanes.front().front();
		const bool isUsed = part == Part::PipeJunction ? FactsOf(first).Fluids > 0 : TakesSolids(first);
		if (MakesPower(request.Item) && isUsed && lines > 1.0 && !catalog.Unlocked[Index(part)])
		{
			missing.push_back(part);
		}
	}
	if (const std::optional<Locked> locked = LockedAmong(missing))
	{
		return *locked;
	}

	Plan plan;
	plan.Lines = static_cast<std::int32_t>(lines);
	plan.Storeys = storeys;
	plan.RepeatedStoreys = storeys;
	plan.BeltGrade = MakesPower(request.Item) && !IsFluid(rates.Raws.front()) ? SlowestBelt(rates.Raws.front().PerMinute * lines, catalog) : beltGrade;
	plan.StoreyMeters = StoreyMetersOf(request);
	plan.TopMeters = TopMetersOf(request);
	plan.MaxPerMinute = rates.Product * lines;
	plan.ByproductPerMinute = rates.Byproduct * lines;
	plan.WastePerMinute = rates.Waste * lines;
	plan.Raws = rates.Raws;
	std::for_each(plan.Raws.begin(), plan.Raws.end(), [&](RawFlow& raw) { raw.PerMinute *= lines; });
	plan.OrePerMinute = !plan.Raws.empty() ? plan.Raws[0].PerMinute : 0.0;
	plan.SecondOrePerMinute = plan.Raws.size() > 1 ? plan.Raws[1].PerMinute : 0.0;
	for (const RecipeKind recipe : recipes)
	{
		const bool isFuel = std::find(production.Fuel.begin(), production.Fuel.end(), recipe) != production.Fuel.end();
		const double machines = isFuel ? std::ceil(lines / static_cast<double>(BurnersPerMaker(production, catalog))) : lines;
		plan.MaxMegawatts += machines * MegawattsOf(recipe, catalog) * boostOf(recipe).Power;
	}
	const bool isStacked = storeys > 1;
	const bool hasAisle = !isDeck || isStacked || NeedsAisle(request.Item);
	plan.WidthTiles = static_cast<std::int32_t>(linesPerStorey) * TilesPerLine(production) + (hasAisle ? 1 : 0) + (isStacked ? 1 : 0);
	const std::int32_t landingTiles = FirstRampTile + static_cast<std::int32_t>(plan.StoreyMeters / WallMeters) + 1;
	const std::int32_t deckTiles = DeckDepthTilesOf(production) + (isStacked ? 1 : 0);
	plan.DepthTiles = !isDeck ? DepthTilesOf(production) + (isStacked ? 2 : 0) : isStacked ? std::max(deckTiles, landingTiles) : deckTiles;

	Builder builder(plan, catalog, production, request);
	if (MakesPower(request.Item))
	{
		builder.AddPowerPlant();
	}
	else
	{
		builder.AddEquipment(!rates.Raws.empty() ? rates.Raws[0].PerMinute : 0.0, rates.Product);
	}
	for (Placement& machine : plan.Placements)
	{
		machine.Shards = machine.Recipe ? boostOf(*machine.Recipe).Shards : 0;
		plan.Shards += machine.Shards;
	}
	plan.Boost = plan.Shards > 0 ? BoostState::Applied : BoostState::Unused;
	if (!request.WithBuilding)
	{
		if (isDeck)
		{
			builder.AddDeck(request.OwnGround);
		}
		return plan;
	}

	Enclose(builder, plan, request, catalog, owned);
	return plan;
}

}

PlanResult MakePlan(const Request& request, const Catalog& catalog, const std::vector<ItemAmount>& owned)
{
	std::vector<RecipeKind> boosted = BoostStepsOf(request, catalog);
	std::erase_if(boosted, [&](RecipeKind recipe) { return !IsBoosted(request, recipe); });
	std::int32_t missing = 0;
	if (boosted.empty() || catalog.BoostUnlocked)
	{
		PlanResult result = PlanWith(request, catalog, owned, boosted);
		const Plan* plan = std::get_if<Plan>(&result);
		missing = plan != nullptr ? plan->Shards - AmountOf(owned, catalog.BoostItem) : 0;
		if (plan == nullptr || plan->Shards == 0 || missing <= 0)
		{
			return result;
		}
	}
	Request plain = request;
	plain.Boosted.clear();
	plain.PerMinute = LimitedRate(plain, catalog);
	PlanResult result = PlanWith(plain, catalog, owned, {});
	if (Plan* plan = std::get_if<Plan>(&result))
	{
		plan->Boost = catalog.BoostUnlocked ? BoostState::Short : BoostState::Locked;
		plan->MissingShards = missing;
	}
	return result;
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
		belts.FluidOut += connection.Kind == Part::Pipe && !connection.To.Placement ? 1 : 0;
	}
	const auto solids = static_cast<std::int32_t>(std::count_if(plan.Raws.begin(), plan.Raws.end(), [](const RawFlow& raw) { return !IsFluid(raw); }));
	if (solids > 1)
	{
		belts.Ore /= solids;
		belts.SecondOre = belts.Ore;
	}
	return belts;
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

std::vector<ItemAmount> TotalCost(const Plan& plan, const Catalog& catalog, std::int32_t pillars)
{
	std::vector<ItemAmount> total;
	const FasterBelt* faster = plan.BeltGrade > 0 ? &catalog.FasterBelts[plan.BeltGrade - 1] : nullptr;
	for (const Placement& placement : plan.Placements)
	{
		const std::int32_t units = placement.Kind == Part::Lift ? CostUnits(std::abs(placement.Rise), catalog.LiftMetersPerCost) : 1;
		AddCost(total, faster != nullptr && placement.Kind == Part::Lift ? faster->LiftCost : catalog.Cost[SlotOf(placement.Style, placement.Kind)], units);
	}
	AddCost(total, {{catalog.BoostItem, plan.Shards}}, 1);
	for (const Connection& connection : plan.Connections)
	{
		const double meters = Length(connection);
		const std::int32_t units = connection.Kind == Part::Belt ? RoundedUnits(meters, catalog.BeltMetersPerCost) : connection.Kind == Part::Pipe ? RoundedUnits(meters, catalog.PipeMetersPerCost) : RoundedUnits(meters, catalog.PowerLineMetersPerCost);
		AddCost(total, faster != nullptr && connection.Kind == Part::Belt ? faster->BeltCost : catalog.Cost[Index(connection.Kind)], units);
	}
	for (const RailTrack& track : plan.Tracks)
	{
		AddCost(total, catalog.Cost[Index(Part::RailTrack)], RoundedUnits(track.Length, catalog.RailMetersPerCost));
	}
	for (const SignalPost& post : plan.Signals)
	{
		AddCost(total, catalog.Cost[Index(post.Path ? Part::PathSignal : Part::RailSignal)], 1);
	}
	for (const BeamLine& beam : plan.Beams)
	{
		AddCost(total, catalog.Cost[SlotOf(beam.Style, beam.Kind)], BeamUnits(Length({Part::Beam, {{}, beam.From}, {{}, beam.To}}), catalog.BeamMetersPerCost));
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

std::optional<double> LineRateOf(const Request& request, const Catalog& catalog)
{
	if (BuildsInside(request))
	{
		return MissingInside(request, catalog).empty() ? std::optional(MachineRateOf(RecipeOf(request), catalog)) : std::nullopt;
	}
	constexpr double smallest = 0.001;
	Request one{request.Item, smallest, false};
	one.MakesParts = request.MakesParts;
	one.Recipes = request.Recipes;
	one.Boosted = request.Boosted;
	const PlanResult single = MakePlan(one, catalog, EnoughShards(catalog));
	const Plan* line = std::get_if<Plan>(&single);
	return line != nullptr ? std::optional<double>(line->MaxPerMinute) : std::nullopt;
}

double WholeRate(const Request& request)
{
	if (!Stores(request.Item))
	{
		return request.PerMinute;
	}
	const std::int32_t storeys = StoreysOf(request);
	return std::ceil((request.PerMinute - ShownRateSlack) / storeys) * storeys;
}

double LimitedRate(const Request& request, const Catalog& catalog)
{
	const std::optional<double> line = LineRateOf(request, catalog);
	return line ? std::min(WholeRate(request), *line * MaxLinesOf(request, catalog) * RepeatedStoreysOf(request)) : WholeRate(request);
}

double EavesOf(const Plan& plan) { return (plan.Storeys - 1) * plan.StoreyMeters + plan.TopMeters; }

double OccupiedHeightMeters(const Plan& plan)
{
	double height = plan.HeightMeters;
	for (const Placement& placement : plan.Placements)
	{
		switch (placement.Kind)
		{
		case Part::SmallStorage: height = std::max(height, placement.Position.Z + 4.0); break;
		case Part::LargeStorage: height = std::max(height, placement.Position.Z + 8.0); break;
		case Part::Smelter:
		case Part::Foundry:
		case Part::Constructor: height = std::max(height, placement.Position.Z + 9.0); break;
		case Part::Assembler: height = std::max(height, placement.Position.Z + 11.0); break;
		case Part::Packager: height = std::max(height, placement.Position.Z + 12.0); break;
		case Part::Blender:
		case Part::QuantumEncoder:
		case Part::Manufacturer: height = std::max(height, placement.Position.Z + 15.0); break;
		case Part::Converter: height = std::max(height, placement.Position.Z + 18.0); break;
		case Part::OilRefinery: height = std::max(height, placement.Position.Z + 31.0); break;
		case Part::ParticleAccelerator: height = std::max(height, placement.Position.Z + 33.0); break;
		case Part::CoalGenerator:
		case Part::FuelGenerator:
		case Part::NuclearGenerator:
		case Part::BiomassGenerator: height = std::max(height, placement.Position.Z + GeneratorOf(placement.Kind).ChimneyTop); break;
		default: break;
		}
	}
	return height;
}

std::vector<BeamLine> SplitBeams(const std::vector<BeamLine>& beams)
{
	constexpr double MaxMeters = 40.0;
	std::vector<BeamLine> pieces;
	for (const BeamLine& beam : beams)
	{
		const Vector way{beam.To.X - beam.From.X, beam.To.Y - beam.From.Y, beam.To.Z - beam.From.Z};
		const auto count = static_cast<std::int32_t>(std::ceil(std::hypot(way.X, way.Y, way.Z) / MaxMeters));
		const auto at = [&](std::int32_t piece) {
			const double part = static_cast<double>(piece) / count;
			return Vector{beam.From.X + way.X * part, beam.From.Y + way.Y * part, beam.From.Z + way.Z * part};
		};
		for (std::int32_t piece = 0; piece < count; ++piece)
		{
			pieces.push_back({beam.Kind, at(piece), at(piece + 1), beam.Style});
		}
	}
	return pieces;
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

std::int32_t CostUnits(double meters, double metersPerCost) { return RoundedUnits(meters, metersPerCost); }
}
