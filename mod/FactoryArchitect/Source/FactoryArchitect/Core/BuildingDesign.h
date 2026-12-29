#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace FactoryArchitect
{
enum class Part
{
	Smelter,
	Constructor,
	Assembler,
	Foundry,
	Manufacturer,
	ParticleAccelerator,
	Blender,
	OilRefinery,
	QuantumEncoder,
	Converter,
	Packager,
	Splitter,
	Merger,
	Belt,
	PowerPole,
	PowerLine,
	Lift,
	CoalGenerator,
	FuelGenerator,
	NuclearGenerator,
	BiomassGenerator,
	Pipe,
	PipeJunction,
	PipeWallHole,
	SmallStorage,
	LargeStorage,
	Floor,
	Wall,
	WindowWall,
	BeltWall,
	// 구멍 셋이 가운데와 양옆 2 m 에 있다.
	WideBeltWall,
	LowWall,
	// 건물 밖에서 볼 때 높은 쪽.
	GentleTriangleHighLeft,
	GentleTriangleHighRight,
	TriangleHighLeft,
	TriangleHighRight,
	SteepTriangleHighLeft,
	SteepTriangleHighRight,
	FlatRoof,
	GentleRoof,
	SlopedRoof,
	SteepRoof,
	Pillar,
	Ramp,
	RoadRamp,
	SteepRoadRamp,
	AsphaltFloor,
	AsphaltRamp,
	SteepAsphaltRamp,
	Barrier,
	RailTrack,
	RailSignal,
	PathSignal,
	StreetLight,
	Beam,
	ConcreteBeam,
	CableBeam,
	FreightPlatform,
	TrainStation,
	TruckStation,
	FluidPlatform,
	FluidTruckStation,
	WhiteLine,
	YellowLine,
	Girder,
	Kerb,
	// 여기부터는 장식이다. 놓지 못해도 공장은 짓는다.
	Pier,
	Canopy,
	Sign,
	CeilingLight,
	Spire,
	Brace,
	Floodlight,
	WallOutlet,
	AisleFloor,
	AisleRail,
	Catwalk,
	CatwalkTurn,
	CatwalkStairs,
	ForecourtFloor,
	Gate,
	Container,
	InletSign,
	OutletSign,
	Count
};

constexpr std::size_t PartCount = static_cast<std::size_t>(Part::Count);

constexpr bool IsRoad(Part part) { return part > Part::Ramp && part < Part::Pier; }

constexpr bool IsCargoPlatform(Part part) { return part == Part::FreightPlatform || part == Part::FluidPlatform; }

constexpr bool IsTruckStop(Part part) { return part == Part::TruckStation || part == Part::FluidTruckStation; }

constexpr bool IsDecor(Part part) { return part >= Part::Pier && part < Part::Count; }

struct StylePart
{
	Part Kind;
	// /Game/FactoryGame/ 아래 경로.
	const wchar_t* Recipe;
};

// 0xRRGGBB. 선택 화면의 건물 그림에 쓴다.
struct StyleColors
{
	std::uint32_t Wall;
	std::uint32_t Window;
	std::uint32_t Roof;
};

struct StyleDefinition
{
	const wchar_t* Name;
	StyleColors Colors;
	std::vector<StylePart> Parts;
};

// 벽 위에서 잰 지붕 높이. 단위는 m.
struct RoofColumn
{
	int Left = 0;
	int Right = 0;
};

// 단위는 칸이고, 처마 위에 얹은 탑의 꼭대기에 선다.
struct SpireSpot
{
	double X = 0.0;
	double Y = 0.0;
	int Row = 0;
};

// 평지붕 위에 얹는 탑.
struct Crown
{
	// Rows[y][x] 는 그 칸의 처마 위 벽 단 수다.
	std::vector<std::vector<int>> Rows;
	std::vector<SpireSpot> Spires;
};

struct ShapeDefinition
{
	const wchar_t* Name;
	std::vector<RoofColumn> (*Columns)(int widthTiles);
	bool Parapet = false;
	// 있으면 랜드마크형이다. Columns 는 평지붕이어야 한다.
	Crown (*CrownOf)(int widthTiles, int depthTiles) = nullptr;
};

// 첫 스타일은 모든 역할을 갖고, 다른 스타일에 없거나 해제하지 않은 역할을 대신한다.
const std::vector<StyleDefinition>& Styles();
const std::vector<ShapeDefinition>& Shapes();

constexpr std::size_t SlotOf(std::size_t style, Part part) { return style * PartCount + static_cast<std::size_t>(part); }
}
