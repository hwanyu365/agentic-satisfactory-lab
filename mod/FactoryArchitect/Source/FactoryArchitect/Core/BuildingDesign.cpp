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

#define WALLS L"Recipes/Buildings/Walls/"
#define BUILDINGS L"Recipes/Buildings/"
#define PILLARS L"Buildable/Building/Pillars/"
#define ROOF L"Recipes/Buildings/Roof/"
#define FOUNDATIONS L"Recipes/Buildings/Foundations/"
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
				{Part::Pier, PILLARS L"Recipe_Pillar_Small_Metal"},
				{Part::Canopy, ROOF L"Recipe_Roof_Orange_01"},
				{Part::Sign, BUILDINGS L"Recipe_StandaloneWidgetSign_Square"},
				{Part::CeilingLight, BUILDINGS L"Recipe_CeilingLight"},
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
				{Part::Canopy, ROOF L"Recipe_Roof_A_01"},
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
	};
	return shapes;
}
}
#undef WALLS
#undef BUILDINGS
#undef PILLARS
#undef ROOF
#undef FOUNDATIONS
#undef STEEL_SET
#undef CONCRETE_SET
