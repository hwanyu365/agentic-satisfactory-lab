#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

namespace FactoryArchitect
{
enum class Product
{
	IronPlate,
	IronRod,
	Screw
};

enum class RecipeKind
{
	IronIngot,
	IronPlate,
	IronRod,
	Screw,
	Count
};

enum class Part
{
	Smelter,
	Constructor,
	Splitter,
	Merger,
	Belt,
	PowerPole,
	PowerLine,
	Floor,
	Wall,
	WindowWall,
	BeltWall,
	LowWall,
	// 건물 밖에서 볼 때 높은 쪽.
	TriangleHighLeft,
	TriangleHighRight,
	SlopedRoof,
	FlatRoof,
	Pillar,
	Count
};

constexpr std::size_t PartCount = static_cast<std::size_t>(Part::Count);
constexpr std::size_t RecipeCount = static_cast<std::size_t>(RecipeKind::Count);

using ItemId = std::uint32_t;

struct ItemAmount
{
	ItemId Item = 0;
	std::int32_t Amount = 0;
};

struct ProductionRecipe
{
	double DurationSeconds = 0.0;
	double InputPerCycle = 0.0;
	double OutputPerCycle = 0.0;
};

struct Request
{
	Product Item = Product::IronPlate;
	double PerMinute = 0.0;
	bool WithBuilding = true;
};

struct Catalog
{
	std::array<bool, PartCount> Unlocked{};
	std::array<std::vector<ItemAmount>, PartCount> Cost;
	// 해제하지 않은 레시피는 비워 둔다.
	std::array<std::optional<ProductionRecipe>, RecipeCount> Recipes;
	double SmelterMegawatts = 0.0;
	double ConstructorMegawatts = 0.0;
	double BeltPerMinute = 0.0;
	double BeltMetersPerCost = 0.0;
	double PowerLineMetersPerCost = 0.0;
};

// 창고 앞면 왼쪽 바닥이 원점이고 x 는 뒤, y 는 오른쪽, z 는 위다. 단위는 m.
struct Vector
{
	double X = 0.0;
	double Y = 0.0;
	double Z = 0.0;
};

enum class Direction
{
	Front,
	Back,
	Left,
	Right
};

struct Placement
{
	Part Kind = Part::Smelter;
	Vector Position;
	// 기계·분배기·병합기는 물건이 흐르는 쪽, 벽은 바깥쪽, 경사 지붕은 높은 쪽.
	Direction Facing = Direction::Back;
	std::optional<RecipeKind> Recipe;
};

struct Endpoint
{
	// 비어 있으면 플레이어가 잇는 바깥쪽 끝이다.
	std::optional<std::size_t> Placement;
	Vector Position;
};

struct Connection
{
	Part Kind = Part::Belt;
	Endpoint From;
	Endpoint To;
};

struct Plan
{
	std::int32_t Lines = 0;
	double MaxPerMinute = 0.0;
	double OrePerMinute = 0.0;
	double MaxMegawatts = 0.0;
	std::int32_t WidthTiles = 0;
	std::int32_t DepthTiles = 0;
	bool WindowsReplaced = false;
	std::vector<Placement> Placements;
	std::vector<Connection> Connections;
	// 외부 전력선을 이을 자리가 남은 전봇대.
	std::size_t ExternalPowerPole = 0;
};

struct InvalidRate
{
};

struct TooLarge
{
	double MaxPerMinute = 0.0;
};

struct Locked
{
	std::variant<Part, RecipeKind> Missing;
};

using PlanResult = std::variant<Plan, InvalidRate, TooLarge, Locked>;

constexpr double TileMeters = 8.0;
constexpr std::int32_t MaxLines = 8;

PlanResult MakePlan(const Request& request, const Catalog& catalog, const std::vector<ItemAmount>& owned);

std::vector<ItemAmount> TotalCost(const Plan& plan, const Catalog& catalog, std::int32_t pillars);

std::vector<ItemAmount> Shortage(const std::vector<ItemAmount>& needed, const std::vector<ItemAmount>& owned);

std::int32_t CostUnits(double meters, double metersPerCost);
}
