#include "Diagnosis.h"

#include <cmath>

namespace FactoryLens
{
namespace
{
constexpr double SecondsPerMinute = 60.0;
constexpr double FluidUnitsPerCubicMeter = 1000.0;
// 게임의 최소 정지 시간(최대 5초)에 갱신 간격 여유 1초를 더한 값이다.
constexpr double RestartGraceSeconds = 6.0;

struct Finding
{
	BuildingStatus Status;
	std::optional<ItemId> RelatedItem;
};

bool IsPositiveFinite(double value)
{
	return std::isfinite(value) && value > 0.0;
}

std::optional<double> CyclesPerMinute(const BuildingSnapshot& building, const Recipe& recipe)
{
	if (!IsPositiveFinite(recipe.DurationSeconds) || !IsPositiveFinite(building.ManufacturingSpeed)
		|| !IsPositiveFinite(building.ClockMultiplier))
	{
		return std::nullopt;
	}
	return SecondsPerMinute * building.ManufacturingSpeed * building.ClockMultiplier / recipe.DurationSeconds;
}

ItemRate RateOf(const RecipeItem& item, std::optional<double> cyclesPerMinute, double multiplier)
{
	ItemRate rate{item.Id, item.IsFluid, std::nullopt};
	if (cyclesPerMinute && item.AmountPerCycle > 0)
	{
		const double unitsPerDisplayUnit = item.IsFluid ? FluidUnitsPerCubicMeter : 1.0;
		const double perMinute = item.AmountPerCycle * multiplier * *cyclesPerMinute / unitsPerDisplayUnit;
		if (IsPositiveFinite(perMinute))
		{
			rate.PerMinute = perMinute;
		}
	}
	return rate;
}

std::optional<ItemId> FindFullOutput(const Recipe& recipe, double productionBoost)
{
	if (!IsPositiveFinite(productionBoost))
	{
		return std::nullopt;
	}
	for (const OutputItem& output : recipe.Outputs)
	{
		if (output.Item.AmountPerCycle <= 0 || !output.Capacity)
		{
			continue;
		}
		const double produced = std::floor(output.Item.AmountPerCycle * productionBoost);
		if (output.Stock + produced > *output.Capacity)
		{
			return output.Item.Id;
		}
	}
	return std::nullopt;
}

std::optional<ItemId> FindMissingInput(const Recipe& recipe)
{
	for (const InputItem& input : recipe.Inputs)
	{
		if (input.Item.AmountPerCycle > 0 && input.Stock < input.Item.AmountPerCycle)
		{
			return input.Item.Id;
		}
	}
	return std::nullopt;
}

std::optional<Finding> FindKnownStatus(const BuildingSnapshot& building)
{
	if (!building.CurrentRecipe)
	{
		return Finding{BuildingStatus::NoRecipe, std::nullopt};
	}
	if (building.IsPaused)
	{
		return Finding{BuildingStatus::Paused, std::nullopt};
	}
	if (building.IsFuseTriggered)
	{
		return Finding{BuildingStatus::FuseTriggered, std::nullopt};
	}
	if (!building.HasPower)
	{
		return Finding{BuildingStatus::NoPower, std::nullopt};
	}
	if (building.IsProducing)
	{
		return Finding{BuildingStatus::Producing, std::nullopt};
	}
	if (const auto item = FindFullOutput(*building.CurrentRecipe, building.ProductionBoost))
	{
		return Finding{BuildingStatus::OutputFull, item};
	}
	if (const auto item = FindMissingInput(*building.CurrentRecipe))
	{
		return Finding{BuildingStatus::MissingInput, item};
	}
	return std::nullopt;
}
}

Diagnosis Diagnoser::Diagnose(const BuildingSnapshot& snapshot, double nowSeconds)
{
	Diagnosis result;
	if (snapshot.CurrentRecipe)
	{
		const Recipe& recipe = *snapshot.CurrentRecipe;
		const std::optional<double> cyclesPerMinute = CyclesPerMinute(snapshot, recipe);
		for (const InputItem& input : recipe.Inputs)
		{
			result.InputRates.push_back(RateOf(input.Item, cyclesPerMinute, 1.0));
		}
		for (const OutputItem& output : recipe.Outputs)
		{
			result.OutputRates.push_back(RateOf(output.Item, cyclesPerMinute, snapshot.ProductionBoost));
		}
	}

	if (const std::optional<Finding> known = FindKnownStatus(snapshot))
	{
		mUnexplainedStop.reset();
		result.Status = known->Status;
		result.RelatedItem = known->RelatedItem;
		return result;
	}

	if (!mUnexplainedStop || mUnexplainedStop->Building != snapshot.Id || nowSeconds < mUnexplainedStop->SinceSeconds)
	{
		mUnexplainedStop = UnexplainedStop{snapshot.Id, nowSeconds};
	}
	const double elapsedSeconds = nowSeconds - mUnexplainedStop->SinceSeconds;
	result.Status = elapsedSeconds <= RestartGraceSeconds ? BuildingStatus::Restarting : BuildingStatus::Unknown;
	return result;
}
}
