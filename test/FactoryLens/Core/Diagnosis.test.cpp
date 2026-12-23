#include "Diagnosis.h"
#include "TestRunner.h"

#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <set>
#include <string>

using namespace FactoryLens;
using TestRunner::Near;

namespace
{
constexpr ItemId Plate = 1;
constexpr ItemId Screw = 2;
constexpr ItemId ReinforcedPlate = 3;
constexpr ItemId Oil = 4;
constexpr ItemId Plastic = 5;
constexpr ItemId Residue = 6;

const double InvalidNumbers[] = {
	0.0,
	-1.0,
	std::numeric_limits<double>::quiet_NaN(),
	std::numeric_limits<double>::infinity(),
};

BuildingSnapshot IdleAssembler()
{
	BuildingSnapshot building;
	building.Id = 100;
	building.HasPower = true;
	building.CurrentRecipe = Recipe{
		12.0,
		{{{Plate, 6, false}, 6}, {{Screw, 12, false}, 12}},
		{{{ReinforcedPlate, 1, false}, 0, 50}},
	};
	return building;
}

using Change = std::function<void(BuildingSnapshot&)>;

const Change NoRecipe = [](BuildingSnapshot& b) { b.CurrentRecipe.reset(); };
const Change Paused = [](BuildingSnapshot& b) { b.IsPaused = true; };
const Change FuseTriggered = [](BuildingSnapshot& b) { b.IsFuseTriggered = true; };
const Change NoPower = [](BuildingSnapshot& b) { b.HasPower = false; };
const Change Producing = [](BuildingSnapshot& b) { b.IsProducing = true; };
const Change OutputFull = [](BuildingSnapshot& b) { b.CurrentRecipe->Outputs[0].Stock = 50; };
const Change MissingScrew = [](BuildingSnapshot& b) { b.CurrentRecipe->Inputs[1].Stock = 0; };

Diagnosis DiagnoseOnce(const BuildingSnapshot& building)
{
	return Diagnoser{}.Diagnose(building, 0.0);
}

Diagnosis DiagnoseWith(std::initializer_list<Change> changes)
{
	BuildingSnapshot building = IdleAssembler();
	for (const Change& change : changes)
	{
		change(building);
	}
	return DiagnoseOnce(building);
}

bool HasRate(const std::vector<ItemRate>& rates, std::size_t index, ItemId id, double perMinute, bool isFluid = false)
{
	return index < rates.size() && rates[index].Id == id && rates[index].IsFluid == isFluid
		&& rates[index].PerMinute.has_value() && Near(*rates[index].PerMinute, perMinute);
}

bool HasNoRate(const std::vector<ItemRate>& rates, std::size_t index, ItemId id)
{
	return index < rates.size() && rates[index].Id == id && !rates[index].PerMinute.has_value();
}
}

TEST_CASE("TC#1 보강된 철판 100% 의 분당 정격 입출력")
{
	const Diagnosis result = DiagnoseOnce(IdleAssembler());
	CHECK(result.InputRates.size() == 2);
	CHECK(HasRate(result.InputRates, 0, Plate, 30.0));
	CHECK(HasRate(result.InputRates, 1, Screw, 60.0));
	CHECK(result.OutputRates.size() == 1);
	CHECK(HasRate(result.OutputRates, 0, ReinforcedPlate, 5.0));
}

TEST_CASE("TC#2 클럭 250% 는 입력과 출력을 2.5배로 한다")
{
	BuildingSnapshot building = IdleAssembler();
	building.ClockMultiplier = 2.5;
	const Diagnosis result = DiagnoseOnce(building);
	CHECK(HasRate(result.InputRates, 0, Plate, 75.0));
	CHECK(HasRate(result.InputRates, 1, Screw, 150.0));
	CHECK(HasRate(result.OutputRates, 0, ReinforcedPlate, 12.5));

	building.ManufacturingSpeed = 2.0;
	CHECK(HasRate(DiagnoseOnce(building).InputRates, 0, Plate, 150.0));
}

TEST_CASE("TC#3 생산 증폭은 출력만 늘린다")
{
	BuildingSnapshot building = IdleAssembler();
	building.ProductionBoost = 2.0;
	const Diagnosis result = DiagnoseOnce(building);
	CHECK(HasRate(result.InputRates, 0, Plate, 30.0));
	CHECK(HasRate(result.InputRates, 1, Screw, 60.0));
	CHECK(HasRate(result.OutputRates, 0, ReinforcedPlate, 10.0));
}

TEST_CASE("TC#4 유체는 세제곱미터로 계산한다")
{
	BuildingSnapshot building = IdleAssembler();
	building.CurrentRecipe = Recipe{
		6.0,
		{{{Oil, 3000, true}, 3000}},
		{{{Plastic, 2, false}, 0, 100}, {{Residue, 1000, true}, 0, 50000}},
	};
	const Diagnosis result = DiagnoseOnce(building);
	CHECK(HasRate(result.InputRates, 0, Oil, 30.0, true));
	CHECK(HasRate(result.OutputRates, 0, Plastic, 20.0));
	CHECK(HasRate(result.OutputRates, 1, Residue, 10.0, true));
}

TEST_CASE("TC#5 제작 시간·속도·클럭이 올바르지 않으면 모든 분당 양이 없다")
{
	for (const double invalid : InvalidNumbers)
	{
		BuildingSnapshot badDuration = IdleAssembler();
		badDuration.CurrentRecipe->DurationSeconds = invalid;
		BuildingSnapshot badSpeed = IdleAssembler();
		badSpeed.ManufacturingSpeed = invalid;
		BuildingSnapshot badClock = IdleAssembler();
		badClock.ClockMultiplier = invalid;
		for (const BuildingSnapshot& building : {badDuration, badSpeed, badClock})
		{
			const Diagnosis result = DiagnoseOnce(building);
			CHECK(HasNoRate(result.InputRates, 0, Plate));
			CHECK(HasNoRate(result.InputRates, 1, Screw));
			CHECK(HasNoRate(result.OutputRates, 0, ReinforcedPlate));
		}
	}

	BuildingSnapshot bothNegative = IdleAssembler();
	bothNegative.ManufacturingSpeed = -1.0;
	bothNegative.ClockMultiplier = -1.0;
	CHECK(HasNoRate(DiagnoseOnce(bothNegative).InputRates, 0, Plate));

	BuildingSnapshot overflowing = IdleAssembler();
	overflowing.ManufacturingSpeed = 1e308;
	overflowing.ClockMultiplier = 1e308;
	CHECK(HasNoRate(DiagnoseOnce(overflowing).InputRates, 0, Plate));
}

TEST_CASE("TC#6 증폭 배수나 주기당 양이 올바르지 않으면 해당 분당 양만 없다")
{
	for (const double invalid : InvalidNumbers)
	{
		BuildingSnapshot building = IdleAssembler();
		building.ProductionBoost = invalid;
		const Diagnosis result = DiagnoseOnce(building);
		CHECK(HasRate(result.InputRates, 0, Plate, 30.0));
		CHECK(HasNoRate(result.OutputRates, 0, ReinforcedPlate));
	}
	for (const std::int32_t invalid : {0, -6})
	{
		BuildingSnapshot building = IdleAssembler();
		building.CurrentRecipe->Inputs[0].Item.AmountPerCycle = invalid;
		const Diagnosis result = DiagnoseOnce(building);
		CHECK(HasNoRate(result.InputRates, 0, Plate));
		CHECK(HasRate(result.InputRates, 1, Screw, 60.0));
		CHECK(HasRate(result.OutputRates, 0, ReinforcedPlate, 5.0));

		building = IdleAssembler();
		building.CurrentRecipe->Outputs[0].Item.AmountPerCycle = invalid;
		CHECK(HasNoRate(DiagnoseOnce(building).OutputRates, 0, ReinforcedPlate));
		building.ProductionBoost = -2.0;
		CHECK(HasNoRate(DiagnoseOnce(building).OutputRates, 0, ReinforcedPlate));
	}
}

TEST_CASE("TC#7 조건이 하나만 성립하면 그 상태가 나온다")
{
	CHECK(DiagnoseWith({NoRecipe}).Status == BuildingStatus::NoRecipe);
	CHECK(DiagnoseWith({Paused}).Status == BuildingStatus::Paused);
	CHECK(DiagnoseWith({FuseTriggered}).Status == BuildingStatus::FuseTriggered);
	CHECK(DiagnoseWith({NoPower}).Status == BuildingStatus::NoPower);
	CHECK(DiagnoseWith({Producing}).Status == BuildingStatus::Producing);
	for (const Change& change : {NoRecipe, Paused, FuseTriggered, NoPower, Producing})
	{
		CHECK(!DiagnoseWith({change}).RelatedItem.has_value());
	}
	for (const Change& change : {Paused, FuseTriggered, NoPower, Producing, OutputFull, MissingScrew})
	{
		const Diagnosis result = DiagnoseWith({change});
		CHECK(HasRate(result.InputRates, 0, Plate, 30.0));
		CHECK(HasRate(result.OutputRates, 0, ReinforcedPlate, 5.0));
	}

	const Diagnosis full = DiagnoseWith({OutputFull});
	CHECK(full.Status == BuildingStatus::OutputFull);
	CHECK(full.RelatedItem == ReinforcedPlate);

	const Diagnosis missing = DiagnoseWith({MissingScrew});
	CHECK(missing.Status == BuildingStatus::MissingInput);
	CHECK(missing.RelatedItem == Screw);
}

TEST_CASE("TC#8 조건이 둘 성립하면 앞선 상태가 나온다")
{
	CHECK(DiagnoseWith({NoRecipe, Paused}).Status == BuildingStatus::NoRecipe);
	CHECK(DiagnoseWith({Paused, FuseTriggered}).Status == BuildingStatus::Paused);
	CHECK(DiagnoseWith({FuseTriggered, NoPower}).Status == BuildingStatus::FuseTriggered);
	CHECK(DiagnoseWith({NoPower, Producing}).Status == BuildingStatus::NoPower);
	CHECK(DiagnoseWith({FuseTriggered, Producing}).Status == BuildingStatus::FuseTriggered);
	CHECK(DiagnoseWith({Paused, Producing}).Status == BuildingStatus::Paused);
	CHECK(DiagnoseWith({FuseTriggered, MissingScrew}).Status == BuildingStatus::FuseTriggered);
	CHECK(!DiagnoseWith({FuseTriggered, MissingScrew}).RelatedItem.has_value());
	CHECK(DiagnoseWith({NoPower, OutputFull}).Status == BuildingStatus::NoPower);
	CHECK(DiagnoseWith({Producing, OutputFull}).Status == BuildingStatus::Producing);
	CHECK(DiagnoseWith({Producing, MissingScrew}).Status == BuildingStatus::Producing);
	CHECK(DiagnoseWith({OutputFull, MissingScrew}).Status == BuildingStatus::OutputFull);
}

TEST_CASE("TC#9 재고와 용량의 경계")
{
	BuildingSnapshot building = IdleAssembler();
	building.CurrentRecipe->Outputs[0].Stock = 49;
	CHECK(DiagnoseOnce(building).Status == BuildingStatus::Restarting);
	building.CurrentRecipe->Outputs[0].Stock = 50;
	CHECK(DiagnoseOnce(building).Status == BuildingStatus::OutputFull);

	building = IdleAssembler();
	building.CurrentRecipe->Inputs[1].Stock = 11;
	CHECK(DiagnoseOnce(building).Status == BuildingStatus::MissingInput);
}

TEST_CASE("TC#10 증폭 산출량의 소수는 내린다")
{
	BuildingSnapshot building = IdleAssembler();
	building.ProductionBoost = 1.5;
	building.CurrentRecipe->Outputs[0].Stock = 49;
	CHECK(DiagnoseOnce(building).Status == BuildingStatus::Restarting);
	building.CurrentRecipe->Outputs[0].Stock = 50;
	CHECK(DiagnoseOnce(building).Status == BuildingStatus::OutputFull);

	building.ProductionBoost = 2.0;
	building.CurrentRecipe->Outputs[0].Stock = 49;
	CHECK(DiagnoseOnce(building).Status == BuildingStatus::OutputFull);
}

TEST_CASE("TC#11 가득 찼는지 알 수 없으면 다음 조건을 본다")
{
	BuildingSnapshot unknownCapacity = IdleAssembler();
	OutputFull(unknownCapacity);
	MissingScrew(unknownCapacity);
	unknownCapacity.CurrentRecipe->Outputs[0].Capacity.reset();
	CHECK(DiagnoseOnce(unknownCapacity).Status == BuildingStatus::MissingInput);

	for (const double invalid : InvalidNumbers)
	{
		BuildingSnapshot building = IdleAssembler();
		OutputFull(building);
		building.CurrentRecipe->Outputs[0].Stock = 51;
		MissingScrew(building);
		building.ProductionBoost = invalid;
		CHECK(DiagnoseOnce(building).Status == BuildingStatus::MissingInput);
	}

	BuildingSnapshot invalidAmounts = IdleAssembler();
	invalidAmounts.CurrentRecipe->Outputs[0].Item.AmountPerCycle = 0;
	invalidAmounts.CurrentRecipe->Outputs[0].Stock = 51;
	invalidAmounts.CurrentRecipe->Inputs[0].Item.AmountPerCycle = 0;
	invalidAmounts.CurrentRecipe->Inputs[0].Stock = -1;
	CHECK(DiagnoseOnce(invalidAmounts).Status == BuildingStatus::Restarting);
}

TEST_CASE("TC#12 해당 품목이 여럿이면 레시피의 첫 품목이 나온다")
{
	BuildingSnapshot building = IdleAssembler();
	building.CurrentRecipe->Inputs[0].Stock = 0;
	building.CurrentRecipe->Inputs[1].Stock = 0;
	CHECK(DiagnoseOnce(building).RelatedItem == Plate);

	building.CurrentRecipe->Outputs = {{{Plastic, 2, false}, 100, 100}, {{Residue, 1000, true}, 50000, 50000}};
	CHECK(DiagnoseOnce(building).RelatedItem == Plastic);
}

TEST_CASE("TC#13 이유 없는 정지는 6초까지 재가동 대기다")
{
	Diagnoser diagnoser;
	const BuildingSnapshot building = IdleAssembler();
	CHECK(diagnoser.Diagnose(building, 100.0).Status == BuildingStatus::Restarting);
	CHECK(diagnoser.Diagnose(building, 106.0).Status == BuildingStatus::Restarting);
	const Diagnosis result = diagnoser.Diagnose(building, 106.1);
	CHECK(result.Status == BuildingStatus::Unknown);
	CHECK(!result.RelatedItem.has_value());
}

TEST_CASE("TC#14 다른 상태를 거치거나 건물이 바뀌면 6초를 다시 센다")
{
	for (const Change& interruption : {Producing, MissingScrew, Paused})
	{
		Diagnoser diagnoser;
		BuildingSnapshot interrupted = IdleAssembler();
		interruption(interrupted);
		diagnoser.Diagnose(IdleAssembler(), 0.0);
		diagnoser.Diagnose(interrupted, 5.0);
		CHECK(diagnoser.Diagnose(IdleAssembler(), 7.0).Status == BuildingStatus::Restarting);
		CHECK(diagnoser.Diagnose(IdleAssembler(), 13.0).Status == BuildingStatus::Restarting);
		CHECK(diagnoser.Diagnose(IdleAssembler(), 13.1).Status == BuildingStatus::Unknown);
	}

	Diagnoser diagnoser;
	BuildingSnapshot other = IdleAssembler();
	other.Id = 200;
	diagnoser.Diagnose(IdleAssembler(), 0.0);
	CHECK(diagnoser.Diagnose(other, 7.0).Status == BuildingStatus::Restarting);
	CHECK(diagnoser.Diagnose(IdleAssembler(), 8.0).Status == BuildingStatus::Restarting);

	Diagnoser rewound;
	rewound.Diagnose(IdleAssembler(), 10000.0);
	CHECK(rewound.Diagnose(IdleAssembler(), 100.0).Status == BuildingStatus::Restarting);
	CHECK(rewound.Diagnose(IdleAssembler(), 106.0).Status == BuildingStatus::Restarting);
	CHECK(rewound.Diagnose(IdleAssembler(), 106.1).Status == BuildingStatus::Unknown);
}

TEST_CASE("TC#15 핵심 로직은 표준 라이브러리와 자기 파일만 포함한다")
{
	const std::set<std::string> standardHeaders = {"cmath", "cstdint", "optional", "vector"};
	const std::filesystem::path root = CORE_SOURCE_DIR;
	int files = 0;
	for (const auto& entry : std::filesystem::recursive_directory_iterator(root))
	{
		if (!entry.is_regular_file())
		{
			continue;
		}
		++files;
		std::ifstream stream(entry.path());
		CHECK(stream.good());
		for (std::string line; std::getline(stream, line);)
		{
			const std::size_t hash = line.find_first_not_of(" \t");
			if (hash == std::string::npos || line[hash] != '#' || line.find("include", hash) == std::string::npos)
			{
				continue;
			}
			const std::size_t open = line.find_first_of("<\"", hash);
			const std::size_t close = open == std::string::npos ? open : line.find_first_of(">\"", open + 1);
			CHECK(close != std::string::npos);
			if (close == std::string::npos)
			{
				continue;
			}
			const std::string name = line.substr(open + 1, close - open - 1);
			const bool isOwnFile = name.find("..") == std::string::npos && std::filesystem::exists(root / name);
			CHECK(line[open] == '<' ? standardHeaders.contains(name) : isOwnFile);
		}
	}
	CHECK(files >= 2);
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
