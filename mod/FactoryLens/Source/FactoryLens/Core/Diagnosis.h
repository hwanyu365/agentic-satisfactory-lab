#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace FactoryLens
{
using ItemId = std::uint32_t;
using BuildingId = std::uint64_t;

struct RecipeItem
{
	ItemId Id = 0;
	std::int32_t AmountPerCycle = 0;
	bool IsFluid = false;
};

struct InputItem
{
	// 게임이 현재 월드의 재료 배율을 적용해 준 양이어야 한다.
	RecipeItem Item;
	std::int32_t Stock = 0;
};

struct OutputItem
{
	RecipeItem Item;
	std::int32_t Stock = 0;
	std::optional<std::int32_t> Capacity;
};

struct Recipe
{
	double DurationSeconds = 0.0;
	std::vector<InputItem> Inputs;
	std::vector<OutputItem> Outputs;
};

struct BuildingSnapshot
{
	BuildingId Id = 0;
	std::optional<Recipe> CurrentRecipe;
	double ManufacturingSpeed = 1.0;
	double ClockMultiplier = 1.0;
	double ProductionBoost = 1.0;
	bool IsProducing = false;
	bool IsPaused = false;
	bool HasPower = false;
	bool IsFuseTriggered = false;
};

enum class BuildingStatus
{
	NoRecipe,
	Paused,
	FuseTriggered,
	NoPower,
	Producing,
	OutputFull,
	MissingInput,
	Restarting,
	Unknown
};

struct ItemRate
{
	ItemId Id = 0;
	bool IsFluid = false;
	// 유체는 m³/분, 그 밖은 개/분.
	std::optional<double> PerMinute;
};

struct Diagnosis
{
	BuildingStatus Status = BuildingStatus::Unknown;
	std::optional<ItemId> RelatedItem;
	std::vector<ItemRate> InputRates;
	std::vector<ItemRate> OutputRates;
};

class Diagnoser
{
public:
	Diagnosis Diagnose(const BuildingSnapshot& snapshot, double nowSeconds);

private:
	struct UnexplainedStop
	{
		BuildingId Building = 0;
		double SinceSeconds = 0.0;
	};

	std::optional<UnexplainedStop> mUnexplainedStop;
};
}
