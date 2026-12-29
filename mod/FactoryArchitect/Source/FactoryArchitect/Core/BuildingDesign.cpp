#include "BuildingDesign.h"

#include <algorithm>
#include <array>

namespace FactoryArchitect
{
namespace
{
std::vector<RoofColumn> Ridge(int widthTiles, int rise)
{
	std::vector<RoofColumn> columns;
	for (int tile = 0; tile < widthTiles; ++tile)
	{
		const int mirrored = widthTiles - 1 - tile;
		const int low = std::min(tile, mirrored) * rise;
		columns.push_back({tile <= mirrored ? low : low + rise, tile < mirrored ? low + rise : low});
	}
	return columns;
}

std::vector<RoofColumn> Gable(int widthTiles) { return Ridge(widthTiles, 2); }

std::vector<RoofColumn> Shed(int widthTiles)
{
	std::vector<RoofColumn> columns;
	for (int tile = 0; tile < widthTiles; ++tile)
	{
		columns.push_back({tile, tile + 1});
	}
	return columns;
}

std::vector<RoofColumn> Sawtooth(int widthTiles) { return std::vector<RoofColumn>(static_cast<std::size_t>(widthTiles), RoofColumn{0, 4}); }

std::vector<RoofColumn> Monitor(int widthTiles)
{
	constexpr int Raise = 4;
	if (widthTiles < 3)
	{
		return Ridge(widthTiles, 1);
	}
	const int aisle = std::max(1, widthTiles / 4);
	std::vector<RoofColumn> columns;
	for (int tile = 0; tile < aisle; ++tile)
	{
		columns.push_back({tile, tile + 1});
	}
	for (const RoofColumn& column : Ridge(widthTiles - 2 * aisle, 1))
	{
		columns.push_back({aisle + Raise + column.Left, aisle + Raise + column.Right});
	}
	for (int tile = aisle; tile > 0; --tile)
	{
		columns.push_back({tile, tile - 1});
	}
	return columns;
}

std::vector<RoofColumn> Flat(int widthTiles) { return std::vector<RoofColumn>(static_cast<std::size_t>(widthTiles)); }

std::vector<RoofColumn> Butterfly(int widthTiles)
{
	const int half = widthTiles / 2;
	std::vector<RoofColumn> columns;
	for (int tile = 0; tile < widthTiles; ++tile)
	{
		const auto height = [&](int line) { return std::max(0, half - std::min(line, widthTiles - line)); };
		columns.push_back({height(tile), height(tile + 1)});
	}
	return columns;
}

std::vector<RoofColumn> Barrel(int widthTiles)
{
	constexpr std::array<int, 4> Heights = {0, 4, 6, 7};
	std::vector<RoofColumn> columns;
	for (int tile = 0; tile < widthTiles; ++tile)
	{
		const auto height = [&](int line) { return Heights[static_cast<std::size_t>(std::min({line, widthTiles - line, 3}))]; };
		columns.push_back({height(tile), height(tile + 1)});
	}
	return columns;
}

std::vector<RoofColumn> Terraced(int widthTiles)
{
	constexpr int Steps = 3;
	constexpr int Rise = 4;
	const int half = (widthTiles + 1) / 2;
	std::vector<RoofColumn> columns;
	for (int tile = 0; tile < widthTiles; ++tile)
	{
		const int inward = std::min(tile, widthTiles - 1 - tile);
		const int height = (half > Steps ? inward * Steps / half : inward) * Rise;
		columns.push_back({height, height});
	}
	return columns;
}

Crown EmptyCrown(int widthTiles, int depthTiles) { return {std::vector<std::vector<int>>(static_cast<std::size_t>(widthTiles), std::vector<int>(static_cast<std::size_t>(depthTiles))), {}}; }

struct TileBox
{
	int FromX = 0;
	int ToX = 0;
	int FromY = 0;
	int ToY = 0;
};

void Raise(Crown& crown, const TileBox& box, int rows)
{
	for (int y = box.FromY; y < box.ToY; ++y)
	{
		for (int x = box.FromX; x < box.ToX; ++x)
		{
			crown.Rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] = rows;
		}
	}
}

void AddSpire(Crown& crown, const TileBox& box, int rows) { crown.Spires.push_back({(box.FromX + box.ToX) / 2.0, (box.FromY + box.ToY) / 2.0, rows}); }

// 앞뒤 한가운데에 놓이도록 깊이와 홀짝을 맞춘다.
int CenteredDepth(int wanted, int depthTiles) { return std::max(depthTiles % 2 == 0 ? 2 : 1, std::min(depthTiles - 2, wanted + (depthTiles - wanted) % 2)); }

Crown Skyscraper(int widthTiles, int depthTiles)
{
	constexpr int Tiers = 3;
	constexpr int TierRows = 4;
	Crown crown = EmptyCrown(widthTiles, depthTiles);
	TileBox box;
	for (int tier = 0; tier < Tiers; ++tier)
	{
		const int inset = std::min(tier, (widthTiles - 1) / 2);
		const int depth = CenteredDepth(std::max(1, std::min(depthTiles, widthTiles) - 2 * tier), depthTiles);
		box = {(depthTiles - depth) / 2, (depthTiles + depth) / 2, inset, widthTiles - inset};
		Raise(crown, box, (tier + 1) * TierRows);
	}
	AddSpire(crown, box, Tiers * TierRows);
	return crown;
}

Crown Pyramid(int widthTiles, int depthTiles)
{
	constexpr int StepRows = 2;
	Crown crown = EmptyCrown(widthTiles, depthTiles);
	for (int y = 0; y < widthTiles; ++y)
	{
		for (int x = 0; x < depthTiles; ++x)
		{
			const int along = std::min(x, depthTiles - 1 - x);
			// 두 칸 폭에는 안쪽 칸이 없어 앞뒤로만 오른다.
			const int inward = widthTiles > 2 ? std::min({along, y, widthTiles - 1 - y}) : along;
			Raise(crown, {x, x + 1, y, y + 1}, inward * StepRows);
		}
	}
	return crown;
}

Crown Fortress(int widthTiles, int depthTiles)
{
	constexpr int TowerRows = 3;
	constexpr int KeepRows = 5;
	Crown crown = EmptyCrown(widthTiles, depthTiles);
	const int aside = widthTiles >= 5 ? 2 : widthTiles >= 3 ? 1 : 0;
	const int back = depthTiles >= 6 ? 2 : 1;
	const TileBox keep{back, depthTiles - back, aside, widthTiles - aside};
	Raise(crown, keep, KeepRows);
	for (const int x : {0, depthTiles - 1})
	{
		for (const int y : {0, widthTiles - 1})
		{
			Raise(crown, {x, x + 1, y, y + 1}, TowerRows);
		}
	}
	AddSpire(crown, keep, KeepRows);
	return crown;
}

Crown TwinTowers(int widthTiles, int depthTiles)
{
	constexpr int TowerRows = 10;
	constexpr int LinkRows = 2;
	Crown crown = EmptyCrown(widthTiles, depthTiles);
	std::vector<TileBox> towers;
	if (widthTiles < 3)
	{
		// 두 칸 폭에는 탑 사이를 벌릴 수 없어 앞뒤로 세운다.
		towers = {{0, 1, 0, widthTiles}, {depthTiles - 1, depthTiles, 0, widthTiles}};
	}
	else
	{
		const int across = std::max(1, (widthTiles - 1) / 3);
		const int depth = CenteredDepth(across, depthTiles);
		const int from = (depthTiles - depth) / 2;
		Raise(crown, {from, from + depth, 0, widthTiles}, LinkRows);
		towers = {{from, from + depth, 0, across}, {from, from + depth, widthTiles - across, widthTiles}};
	}
	for (const TileBox& tower : towers)
	{
		Raise(crown, tower, TowerRows);
		AddSpire(crown, tower, TowerRows);
	}
	return crown;
}

Crown SteppedTower(int widthTiles, int depthTiles)
{
	constexpr int Tiers = 3;
	constexpr int TierRows = 4;
	Crown crown = EmptyCrown(widthTiles, depthTiles);
	TileBox box;
	for (int tier = 0; tier < Tiers; ++tier)
	{
		box = {tier * std::max(1, depthTiles / Tiers), depthTiles, std::min(tier * std::max(1, widthTiles / Tiers), widthTiles - 1), widthTiles};
		Raise(crown, box, (tier + 1) * TierRows);
	}
	AddSpire(crown, box, Tiers * TierRows);
	return crown;
}

#define WALLS L"Recipes/Buildings/Walls/"
#define BUILDINGS L"Recipes/Buildings/"
#define CATWALKS L"Recipes/Buildings/Catwalks/"
#define PILLARS L"Buildable/Building/Pillars/"
#define BEAMS L"Prototype/Buildable/Beams/"
#define ROOF L"Recipes/Buildings/Roof/"
#define FOUNDATIONS L"Recipes/Buildings/Foundations/"
#define ASPHALT_SET L"Buildable/Building/Foundation/AsphaltSet/"
#define STEEL_SET L"Buildable/Building/Wall/SteelWallSet/"
#define CONCRETE_SET L"Buildable/Building/Wall/ConcreteWallSet/"
}

const std::vector<StyleDefinition>& Styles()
{
	static const std::vector<StyleDefinition> styles = {
		{L"창고", {0xD9823B, 0xA9D3E6, 0x4A4F57},
			{
				{Part::Floor, FOUNDATIONS L"Recipe_Foundation_8x1_01"},
				{Part::Wall, WALLS L"Recipe_Wall_8x4_01"},
				{Part::WindowWall, WALLS L"Recipe_Wall_Window_8x4_01"},
				{Part::BeltWall, WALLS L"Recipe_Wall_Conveyor_8x4_03"},
				{Part::WideBeltWall, WALLS L"Recipe_Wall_Conveyor_8x4_01"},
				{Part::LowWall, WALLS L"Recipe_Wall_Orange_8x1"},
				{Part::GentleTriangleHighLeft, WALLS L"Recipe_Wall_Orange_Tris_8x1"},
				{Part::GentleTriangleHighRight, WALLS L"Recipe_Wall_Orange_Tris_8x1"},
				{Part::TriangleHighLeft, WALLS L"Recipe_Wall_Orange_Tris_8x2"},
				{Part::TriangleHighRight, WALLS L"Recipe_Wall_Orange_Tris_8x2"},
				{Part::SteepTriangleHighLeft, WALLS L"Recipe_Wall_Orange_Tris_8x4"},
				{Part::SteepTriangleHighRight, WALLS L"Recipe_Wall_Orange_Tris_8x4"},
				{Part::FlatRoof, ROOF L"Recipe_Roof_Orange_01"},
				{Part::GentleRoof, ROOF L"Recipe_Roof_Orange_02"},
				{Part::SlopedRoof, ROOF L"Recipe_Roof_Orange_03"},
				{Part::SteepRoof, ROOF L"Recipe_Roof_Orange_04"},
				{Part::Pillar, FOUNDATIONS L"Recipe_PillarMiddle_Concrete"},
				{Part::Ramp, BUILDINGS L"Ramps/Recipe_Ramp_8x4_01"},
				{Part::RoadRamp, BUILDINGS L"Ramps/Recipe_Ramp_8x1_01"},
				{Part::SteepRoadRamp, BUILDINGS L"Ramps/Recipe_Ramp_8x2_01"},
				{Part::AsphaltFloor, ASPHALT_SET L"Recipe_Foundation_Asphalt_8x1"},
				{Part::AsphaltRamp, ASPHALT_SET L"Recipe_Ramp_Asphalt_8x1"},
				{Part::SteepAsphaltRamp, ASPHALT_SET L"Recipe_Ramp_Asphalt_8x2"},
				{Part::Barrier, BUILDINGS L"Fence/Recipe_Concrete_Barrier_01"},
				{Part::RailTrack, BUILDINGS L"Recipe_RailroadTrack"},
				{Part::RailSignal, L"Buildable/Factory/Train/Signal/Recipe_RailroadBlockSignal"},
				{Part::PathSignal, L"Buildable/Factory/Train/Signal/Recipe_RailroadPathSignal"},
				{Part::StreetLight, L"Recipes/Buildings/Recipe_StreetLight"},
				{Part::Beam, BEAMS L"Recipe_Beam_H"},
				{Part::ConcreteBeam, BEAMS L"Recipe_Beam_Concrete"},
				{Part::CableBeam, BEAMS L"Recipe_Beam_Cable"},
				{Part::FreightPlatform, L"Buildable/Factory/Train/Station/Recipe_TrainDockingStation"},
				{Part::TrainStation, L"Buildable/Factory/Train/Station/Recipe_TrainStation"},
				{Part::TruckStation, BUILDINGS L"Recipe_TruckStation"},
				{Part::FluidPlatform, L"Buildable/Factory/Train/Station/Recipe_TrainDockingStationLiquid"},
				{Part::FluidTruckStation, BUILDINGS L"Recipe_FluidTruckStation"},
				{Part::WhiteLine, BEAMS L"Recipe_Beam_Painted"},
				{Part::YellowLine, BEAMS L"Recipe_Beam_Painted"},
				{Part::Girder, BEAMS L"Recipe_Beam_H"},
				{Part::Kerb, BEAMS L"Recipe_Beam_Painted"},
				{Part::Pier, PILLARS L"Recipe_Pillar_Small_Metal"},
				{Part::Canopy, ROOF L"Recipe_Roof_Orange_01"},
				{Part::Sign, BUILDINGS L"Recipe_StandaloneWidgetSign_Portrait"},
				{Part::CeilingLight, BUILDINGS L"Recipe_CeilingLight"},
				{Part::Spire, PILLARS L"Recipe_Pillar_Small_Metal"},
				{Part::Brace, BEAMS L"Recipe_Beam_Painted"},
				{Part::Floodlight, L"Recipes/Buildings/Recipe_FloodlightWall"},
				{Part::WallOutlet, L"Recipes/Buildings/Recipe_PowerPoleWallDouble"},
				{Part::AisleFloor, ASPHALT_SET L"Recipe_Foundation_Asphalt_8x1"},
				{Part::AisleRail, BUILDINGS L"Fence/Recipe_Railing_01"},
				{Part::Catwalk, CATWALKS L"Recipe_Catwalk_Straight"},
				{Part::CatwalkTurn, CATWALKS L"Recipe_Catwalk_Turn"},
				{Part::CatwalkStairs, CATWALKS L"Recipe_Catwalk_Stairs"},
				{Part::ForecourtFloor, L"Buildable/Building/Foundation/ConcreteSet/Recipe_Foundation_Concrete_8x1"},
				{Part::Gate, L"Buildable/Building/Doors/Recipe_Gate_Automated_8x4"},
				{Part::Container, BUILDINGS L"Recipe_StorageContainerMk1"},
				{Part::InletSign, BUILDINGS L"Recipe_StandaloneWidgetSign_Small"},
				{Part::OutletSign, BUILDINGS L"Recipe_StandaloneWidgetSign_Small"},
			}},
		{L"강철", {0x8E98A4, 0xA9D3E6, 0x3B4149},
			{
				{Part::Wall, WALLS L"Recipe_Wall_8x4_02"},
				{Part::WindowWall, STEEL_SET L"Recipe_SteelWall_8x4_Window_03"},
				{Part::BeltWall, WALLS L"Recipe_Wall_Conveyor_8x4_03_Steel"},
				{Part::WideBeltWall, WALLS L"Recipe_Wall_Conveyor_8x4_01_Steel"},
				{Part::LowWall, WALLS L"Recipe_SteelWall_8x1"},
				{Part::GentleTriangleHighLeft, WALLS L"Recipe_SteelWall_Tris_8x1"},
				{Part::GentleTriangleHighRight, WALLS L"Recipe_SteelWall_Tris_8x1"},
				{Part::TriangleHighLeft, WALLS L"Recipe_SteelWall_Tris_8x2"},
				{Part::TriangleHighRight, WALLS L"Recipe_SteelWall_Tris_8x2"},
				{Part::SteepTriangleHighLeft, WALLS L"Recipe_SteelWall_Tris_8x4"},
				{Part::SteepTriangleHighRight, WALLS L"Recipe_SteelWall_Tris_8x4"},
				{Part::FlatRoof, ROOF L"Recipe_Roof_Tar_01"},
				{Part::GentleRoof, ROOF L"Recipe_Roof_Tar_02"},
				{Part::SlopedRoof, ROOF L"Recipe_Roof_Tar_03"},
				{Part::SteepRoof, ROOF L"Recipe_Roof_Tar_04"},
				{Part::Pier, PILLARS L"Recipe_Pillar_Small_Frame"},
				{Part::Spire, PILLARS L"Recipe_Pillar_Small_Frame"},
				{Part::Brace, BEAMS L"Recipe_Beam_H"},
				{Part::Canopy, ROOF L"Recipe_Roof_Tar_01"},
			}},
		{L"유리", {0x9CCFE6, 0xC4E6F4, 0x6FA9C6},
			{
				{Part::Wall, WALLS L"Recipe_Wall_Window_Thin_8x4_01"},
				{Part::WindowWall, WALLS L"Recipe_Wall_Window_Thin_8x4_01"},
				{Part::BeltWall, WALLS L"Recipe_Wall_Conveyor_8x4_03_Steel"},
				{Part::WideBeltWall, WALLS L"Recipe_Wall_Conveyor_8x4_01_Steel"},
				{Part::LowWall, WALLS L"Recipe_SteelWall_8x1"},
				{Part::GentleTriangleHighLeft, WALLS L"Recipe_SteelWall_Tris_8x1"},
				{Part::GentleTriangleHighRight, WALLS L"Recipe_SteelWall_Tris_8x1"},
				{Part::TriangleHighLeft, WALLS L"Recipe_SteelWall_Tris_8x2"},
				{Part::TriangleHighRight, WALLS L"Recipe_SteelWall_Tris_8x2"},
				{Part::SteepTriangleHighLeft, WALLS L"Recipe_SteelWall_Tris_8x4"},
				{Part::SteepTriangleHighRight, WALLS L"Recipe_SteelWall_Tris_8x4"},
				{Part::FlatRoof, ROOF L"Recipe_Roof_Window_01"},
				{Part::GentleRoof, ROOF L"Recipe_Roof_Window_02"},
				{Part::SlopedRoof, ROOF L"Recipe_Roof_Window_03"},
				{Part::SteepRoof, ROOF L"Recipe_Roof_Window_04"},
				{Part::Pier, PILLARS L"Recipe_Pillar_Small_Frame"},
				{Part::Spire, PILLARS L"Recipe_Pillar_Small_Frame"},
				{Part::Brace, BEAMS L"Recipe_Beam_H"},
				{Part::Canopy, ROOF L"Recipe_Roof_Window_01"},
			}},
		{L"콘크리트", {0xB7B3A9, 0xA9D3E6, 0x737A82},
			{
				{Part::Wall, CONCRETE_SET L"Recipe_Wall_Concrete_8x4"},
				{Part::WindowWall, CONCRETE_SET L"Recipe_Wall_Concrete_8x4_Window_03"},
				{Part::BeltWall, CONCRETE_SET L"Recipe_Wall_Concrete_8x4_ConveyorHole_01"},
				{Part::WideBeltWall, CONCRETE_SET L"Recipe_Wall_Concrete_8x4_ConveyorHole_03"},
				{Part::LowWall, CONCRETE_SET L"Recipe_Wall_Concrete_8x1"},
				{Part::GentleTriangleHighLeft, CONCRETE_SET L"Recipe_Wall_Concrete_Tris_8x1"},
				{Part::GentleTriangleHighRight, CONCRETE_SET L"Recipe_Wall_Concrete_Tris_8x1"},
				{Part::TriangleHighLeft, CONCRETE_SET L"Recipe_Wall_Concrete_Tris_8x2"},
				{Part::TriangleHighRight, CONCRETE_SET L"Recipe_Wall_Concrete_Tris_8x2"},
				{Part::SteepTriangleHighLeft, CONCRETE_SET L"Recipe_Wall_Concrete_Tris_8x4"},
				{Part::SteepTriangleHighRight, CONCRETE_SET L"Recipe_Wall_Concrete_Tris_8x4"},
				{Part::FlatRoof, ROOF L"Recipe_Roof_A_01"},
				{Part::GentleRoof, ROOF L"Recipe_Roof_A_02"},
				{Part::SlopedRoof, ROOF L"Recipe_Roof_A_03"},
				{Part::SteepRoof, ROOF L"Recipe_Roof_A_04"},
				{Part::Pier, PILLARS L"Recipe_Pillar_Small_Concrete"},
				{Part::Spire, PILLARS L"Recipe_Pillar_Small_Concrete"},
				{Part::Brace, BEAMS L"Recipe_Beam_Concrete"},
				{Part::Canopy, ROOF L"Recipe_Roof_A_01"},
			}},
		{L"혼합", {0xB7B3A9, 0xC4E6F4, 0x3B4149},
			{
				{Part::Wall, CONCRETE_SET L"Recipe_Wall_Concrete_8x4"},
				{Part::WindowWall, WALLS L"Recipe_Wall_Window_Thin_8x4_01"},
				{Part::BeltWall, CONCRETE_SET L"Recipe_Wall_Concrete_8x4_ConveyorHole_01"},
				{Part::WideBeltWall, CONCRETE_SET L"Recipe_Wall_Concrete_8x4_ConveyorHole_03"},
				{Part::LowWall, CONCRETE_SET L"Recipe_Wall_Concrete_8x1"},
				{Part::GentleTriangleHighLeft, CONCRETE_SET L"Recipe_Wall_Concrete_Tris_8x1"},
				{Part::GentleTriangleHighRight, CONCRETE_SET L"Recipe_Wall_Concrete_Tris_8x1"},
				{Part::TriangleHighLeft, CONCRETE_SET L"Recipe_Wall_Concrete_Tris_8x2"},
				{Part::TriangleHighRight, CONCRETE_SET L"Recipe_Wall_Concrete_Tris_8x2"},
				{Part::SteepTriangleHighLeft, CONCRETE_SET L"Recipe_Wall_Concrete_Tris_8x4"},
				{Part::SteepTriangleHighRight, CONCRETE_SET L"Recipe_Wall_Concrete_Tris_8x4"},
				{Part::FlatRoof, ROOF L"Recipe_Roof_Tar_01"},
				{Part::GentleRoof, ROOF L"Recipe_Roof_Tar_02"},
				{Part::SlopedRoof, ROOF L"Recipe_Roof_Tar_03"},
				{Part::SteepRoof, ROOF L"Recipe_Roof_Tar_04"},
				{Part::Pier, PILLARS L"Recipe_Pillar_Small_Frame"},
				{Part::Spire, PILLARS L"Recipe_Pillar_Small_Frame"},
				{Part::Brace, BEAMS L"Recipe_Beam_H"},
				{Part::Canopy, ROOF L"Recipe_Roof_Window_01"},
			}},
	};
	return styles;
}

const std::vector<ShapeDefinition>& Shapes()
{
	static const std::vector<ShapeDefinition> shapes = {
		{L"박공", &Gable},
		{L"외지붕", &Shed},
		{L"톱니지붕", &Sawtooth},
		{L"솟을지붕", &Monitor},
		{L"평지붕", &Flat, true},
		{L"나비지붕", &Butterfly},
		{L"둥근지붕", &Barrel},
		{L"층진 지붕", &Terraced, true},
		{L"마천루", &Flat, true, &Skyscraper},
		{L"계단 피라미드", &Flat, true, &Pyramid},
		{L"성채", &Flat, true, &Fortress},
		{L"쌍둥이 탑", &Flat, true, &TwinTowers},
		{L"층계탑", &Flat, true, &SteppedTower},
	};
	return shapes;
}
}
#undef WALLS
#undef BUILDINGS
#undef PILLARS
#undef BEAMS
#undef ROOF
#undef FOUNDATIONS
#undef STEEL_SET
#undef CONCRETE_SET
