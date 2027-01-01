#pragma once

#include "FactoryPlan.h"
#include "RecipeChoice.h"
#include "TestRunner.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>
#include <vector>

// 배치를 검사하는 시험들이 함께 쓰는 게임 수치와 부품의 모양.
namespace PlanChecks
{
using namespace FactoryArchitect;
using TestRunner::Near;

constexpr ItemId Rod = 1;
constexpr ItemId WireItem = 2;
constexpr ItemId ReinforcedPlate = 3;
constexpr ItemId Cable = 4;
constexpr ItemId Plate = 5;
constexpr ItemId Cement = 6;
constexpr ItemId Silica = 7;

inline std::size_t Index(Part part) { return static_cast<std::size_t>(part); }
inline std::size_t Index(RecipeKind recipe) { return static_cast<std::size_t>(recipe); }

inline Catalog FullCatalog()
{
	Catalog catalog;
	std::fill(catalog.Unlocked.begin(), catalog.Unlocked.end(), true);
	const auto cost = [&](Part part, std::vector<ItemAmount> items) { catalog.Cost[Index(part)] = std::move(items); };
	cost(Part::Smelter, {{Rod, 5}, {WireItem, 8}});
	cost(Part::Constructor, {{ReinforcedPlate, 2}, {Cable, 8}});
	cost(Part::Assembler, {{ReinforcedPlate, 8}, {Cable, 10}});
	cost(Part::Manufacturer, {{ReinforcedPlate, 20}, {Cable, 50}});
	cost(Part::Splitter, {{Plate, 2}, {Cable, 2}});
	cost(Part::Merger, {{Plate, 2}, {Rod, 2}});
	cost(Part::PowerPole, {{WireItem, 3}, {Rod, 1}, {Cement, 1}});
	cost(Part::Floor, {{Cement, 5}});
	cost(Part::Wall, {{Cement, 2}});
	cost(Part::WindowWall, {{Silica, 2}});
	cost(Part::BeltWall, {{Cement, 2}});
	cost(Part::LowWall, {{Cement, 2}});
	cost(Part::TriangleHighLeft, {{Cement, 2}});
	cost(Part::TriangleHighRight, {{Cement, 2}});
	cost(Part::SlopedRoof, {{Cement, 3}});
	cost(Part::FlatRoof, {{Cement, 3}});
	cost(Part::Pillar, {{Cement, 5}});
	catalog.Recipes[Index(RecipeKind::IronIngot)] = ProductionRecipe{2.0, 1.0, 1.0};
	catalog.Recipes[Index(RecipeKind::IronPlate)] = ProductionRecipe{6.0, 3.0, 2.0};
	catalog.Recipes[Index(RecipeKind::IronRod)] = ProductionRecipe{4.0, 1.0, 1.0};
	catalog.Recipes[Index(RecipeKind::Screw)] = ProductionRecipe{6.0, 1.0, 4.0};
	catalog.Recipes[Index(RecipeKind::CopperIngot)] = ProductionRecipe{2.0, 1.0, 1.0};
	catalog.Recipes[Index(RecipeKind::CopperSheet)] = ProductionRecipe{6.0, 2.0, 1.0};
	catalog.Recipes[Index(RecipeKind::Wire)] = ProductionRecipe{4.0, 1.0, 2.0};
	catalog.Recipes[Index(RecipeKind::Cable)] = ProductionRecipe{2.0, 2.0, 1.0};
	catalog.Recipes[Index(RecipeKind::Concrete)] = ProductionRecipe{4.0, 3.0, 1.0};
	catalog.Recipes[Index(RecipeKind::ReinforcedPlate)] = ProductionRecipe{12.0, 6.0, 1.0, 12.0};
	catalog.Recipes[Index(RecipeKind::Rotor)] = ProductionRecipe{15.0, 5.0, 1.0, 25.0};
	catalog.Recipes[Index(RecipeKind::CateriumIngot)] = ProductionRecipe{4.0, 3.0, 1.0};
	catalog.Recipes[Index(RecipeKind::Quickwire)] = ProductionRecipe{5.0, 1.0, 5.0};
	catalog.Recipes[Index(RecipeKind::QuartzCrystal)] = ProductionRecipe{8.0, 5.0, 3.0};
	catalog.Recipes[Index(RecipeKind::Silica)] = ProductionRecipe{8.0, 3.0, 5.0};
	catalog.Recipes[Index(RecipeKind::ModularFrame)] = ProductionRecipe{60.0, 3.0, 2.0, 12.0};
	catalog.Recipes[Index(RecipeKind::SteelIngot)] = ProductionRecipe{4.0, 3.0, 3.0, 3.0};
	catalog.Recipes[Index(RecipeKind::SteelBeam)] = ProductionRecipe{4.0, 4.0, 1.0};
	catalog.Recipes[Index(RecipeKind::SteelPipe)] = ProductionRecipe{6.0, 3.0, 2.0};
	catalog.Recipes[Index(RecipeKind::Stator)] = ProductionRecipe{12.0, 3.0, 1.0, 8.0};
	catalog.Recipes[Index(RecipeKind::Motor)] = ProductionRecipe{12.0, 2.0, 1.0, 2.0};
	catalog.Recipes[Index(RecipeKind::SmartPlating)] = ProductionRecipe{30.0, 1.0, 1.0, 1.0};
	catalog.Recipes[Index(RecipeKind::VersatileFramework)] = ProductionRecipe{24.0, 1.0, 2.0, 12.0};
	catalog.Recipes[Index(RecipeKind::AutomatedWiring)] = ProductionRecipe{24.0, 1.0, 1.0, 20.0};
	catalog.Recipes[Index(RecipeKind::EncasedBeam)] = ProductionRecipe{10.0, 3.0, 1.0, 6.0};
	catalog.Recipes[Index(RecipeKind::CircuitBoard)] = ProductionRecipe{8.0, 2.0, 1.0, 4.0};
	catalog.Recipes[Index(RecipeKind::AiLimiter)] = ProductionRecipe{12.0, 5.0, 1.0, 20.0};
	catalog.Recipes[Index(RecipeKind::HeavyFrame)] = ProductionRecipe{30.0, 5.0, 1.0, 20.0, {5.0, 120.0}};
	catalog.Recipes[Index(RecipeKind::Computer)] = ProductionRecipe{24.0, 4.0, 1.0, 8.0, {16.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::ModularEngine)] = ProductionRecipe{60.0, 2.0, 1.0, 15.0, {2.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::AdaptiveControlUnit)] = ProductionRecipe{60.0, 5.0, 1.0, 5.0, {1.0, 2.0}};
	catalog.Recipes[Index(RecipeKind::AssemblyDirector)] = ProductionRecipe{80.0, 2.0, 1.0, 1.0};
	catalog.Recipes[Index(RecipeKind::MagneticFieldGenerator)] = ProductionRecipe{120.0, 5.0, 2.0, 2.0};
	catalog.Recipes[Index(RecipeKind::ThermalRocket)] = ProductionRecipe{120.0, 5.0, 2.0, 2.0, {6.0, 2.0}};
	catalog.Recipes[Index(RecipeKind::ElectromagneticControlRod)] = ProductionRecipe{30.0, 3.0, 2.0, 2.0};
	catalog.Recipes[Index(RecipeKind::HighSpeedConnector)] = ProductionRecipe{16.0, 56.0, 1.0, 10.0, {1.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::Supercomputer)] = ProductionRecipe{32.0, 4.0, 1.0, 2.0, {3.0, 28.0}};
	catalog.Recipes[Index(RecipeKind::RadioControlUnit)] = ProductionRecipe{48.0, 32.0, 2.0, 1.0, {2.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::TurboMotor)] = ProductionRecipe{32.0, 4.0, 1.0, 2.0, {4.0, 24.0}};
	catalog.Recipes[Index(RecipeKind::CopperPowder)] = ProductionRecipe{6.0, 30.0, 5.0};
	catalog.Recipes[Index(RecipeKind::AluminumIngot)] = ProductionRecipe{4.0, 6.0, 4.0, 5.0};
	catalog.Recipes[Index(RecipeKind::AluminumCasing)] = ProductionRecipe{2.0, 3.0, 2.0};
	catalog.Recipes[Index(RecipeKind::AlcladSheet)] = ProductionRecipe{6.0, 3.0, 3.0, 1.0};
	catalog.Recipes[Index(RecipeKind::HeatSink)] = ProductionRecipe{8.0, 5.0, 1.0, 3.0};
	catalog.Recipes[Index(RecipeKind::EmptyCanister)] = ProductionRecipe{4.0, 2.0, 4.0};
	catalog.Recipes[Index(RecipeKind::EmptyTank)] = ProductionRecipe{1.0, 1.0, 1.0};
	catalog.Recipes[Index(RecipeKind::BlackPowder)] = ProductionRecipe{4.0, 1.0, 2.0, 1.0};
	catalog.Recipes[Index(RecipeKind::CrystalOscillator)] = ProductionRecipe{120.0, 36.0, 2.0, 28.0, {5.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::PressureCube)] = ProductionRecipe{60.0, 1.0, 1.0, 2.0};
	catalog.Recipes[Index(RecipeKind::ReanimatedSam)] = ProductionRecipe{2.0, 4.0, 1.0};
	catalog.Recipes[Index(RecipeKind::SamFluctuator)] = ProductionRecipe{6.0, 6.0, 1.0, 5.0, {3.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::FicsiteTrigon)] = ProductionRecipe{6.0, 1.0, 3.0};
	catalog.Recipes[Index(RecipeKind::SingularityCell)] = ProductionRecipe{60.0, 1.0, 10.0, 20.0, {100.0, 200.0}};
	catalog.Recipes[Index(RecipeKind::BallisticWarpDrive)] = ProductionRecipe{60.0, 1.0, 1.0, 5.0, {2.0, 40.0}};
	catalog.Recipes[Index(RecipeKind::UraniumRod)] = ProductionRecipe{150.0, 50.0, 1.0, 3.0, {5.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::PlutoniumCell)] = ProductionRecipe{12.0, 2.0, 1.0, 4.0};
	catalog.Recipes[Index(RecipeKind::PlutoniumRod)] = ProductionRecipe{240.0, 30.0, 1.0, 18.0, {6.0, 10.0}};
	catalog.Recipes[Index(RecipeKind::NuclearPasta)] = ProductionRecipe{120.0, 200.0, 1.0, 1.0, {}, false, 0.0, 1500.0};
	catalog.Recipes[Index(RecipeKind::Diamond)] = ProductionRecipe{2.0, 20.0, 1.0, 0.0, {}, false, 0.0, 750.0};
	catalog.Recipes[Index(RecipeKind::DarkMatterCrystal)] = ProductionRecipe{2.0, 1.0, 1.0, 5.0, {}, false, 0.0, 1500.0};
	catalog.Recipes[Index(RecipeKind::PlutoniumPellet)] = ProductionRecipe{60.0, 100.0, 30.0, 25.0, {}, false, 0.0, 750.0};
	catalog.Recipes[Index(RecipeKind::BiochemicalSculptor)] = ProductionRecipe{120.0, 1.0, 4.0, 80.0, {20.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::FusedFrame)] = ProductionRecipe{40.0, 1.0, 1.0, 50.0, {25.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::CoolingSystem)] = ProductionRecipe{10.0, 2.0, 1.0, 2.0, {5.0, 25.0}};
	catalog.Recipes[Index(RecipeKind::Rubber)] = ProductionRecipe{6.0, 4.0, 2.0, 4.0};
	catalog.Recipes[Index(RecipeKind::Plastic)] = ProductionRecipe{6.0, 6.0, 2.0, 2.0};
	catalog.Recipes[Index(RecipeKind::AluminumScrap)] = ProductionRecipe{1.0, 2.0, 6.0, 4.0, {}, false, 2.0};
	catalog.Recipes[Index(RecipeKind::Battery)] = ProductionRecipe{3.0, 1.0, 1.0, 2.5, {2.0, 0.0}, false, 1.5};
	catalog.Recipes[Index(RecipeKind::UraniumCell)] = ProductionRecipe{12.0, 10.0, 5.0, 3.0, {8.0, 0.0}, false, 2.0};
	catalog.Recipes[Index(RecipeKind::NonFissileUranium)] = ProductionRecipe{24.0, 15.0, 20.0, 10.0, {6.0, 6.0}, false, 6.0};
	catalog.Recipes[Index(RecipeKind::SuperpositionOscillator)] = ProductionRecipe{12.0, 6.0, 1.0, 1.0, {9.0, 25.0}, false, 25.0, 2000.0};
	catalog.Recipes[Index(RecipeKind::NeuralProcessor)] = ProductionRecipe{20.0, 5.0, 1.0, 1.0, {15.0, 25.0}, false, 25.0, 2000.0};
	catalog.Recipes[Index(RecipeKind::AiExpansionServer)] = ProductionRecipe{15.0, 1.0, 1.0, 1.0, {1.0, 25.0}, false, 25.0, 2000.0};
	catalog.Recipes[Index(RecipeKind::CoalPower)] = ProductionRecipe{4.0, 1.0, 75.0, 3.0};
	catalog.Recipes[Index(RecipeKind::CompactedCoalPower)] = ProductionRecipe{8.4, 1.0, 75.0, 6.3};
	catalog.Recipes[Index(RecipeKind::PetroleumCokePower)] = ProductionRecipe{2.4, 1.0, 75.0, 1.8};
	catalog.Recipes[Index(RecipeKind::BiomassPower)] = ProductionRecipe{6.0, 1.0, 30.0};
	catalog.Recipes[Index(RecipeKind::SolidBiofuelPower)] = ProductionRecipe{15.0, 1.0, 30.0};
	catalog.Recipes[Index(RecipeKind::FuelPower)] = ProductionRecipe{3.0, 1.0, 250.0};
	catalog.Recipes[Index(RecipeKind::NuclearPower)] = ProductionRecipe{300.0, 1.0, 2500.0, 1200.0};
	catalog.Recipes[Index(RecipeKind::PetroleumCoke)] = ProductionRecipe{6.0, 4.0, 12.0, 0.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::PolymerResin)] = ProductionRecipe{6.0, 6.0, 13.0, 0.0, {0.0, 0.0}, false, 2.0};
	catalog.Recipes[Index(RecipeKind::SmokelessPowder)] = ProductionRecipe{6.0, 2.0, 2.0, 1.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::TurboAmmo)] = ProductionRecipe{12.0, 25.0, 50.0, 3.0, {3.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::PowerShard)] = ProductionRecipe{12.0, 2.0, 1.0, 2.0, {12.0, 12.0}, false, 12.0, 2000.0};
	catalog.Recipes[Index(RecipeKind::AlienPowerMatrix)] = ProductionRecipe{24.0, 5.0, 1.0, 3.0, {3.0, 24.0}, false, 24.0, 2000.0};
	catalog.Recipes[Index(RecipeKind::FicsoniumRod)] = ProductionRecipe{24.0, 2.0, 1.0, 2.0, {40.0, 20.0}, false, 20.0, 2000.0};
	catalog.Recipes[Index(RecipeKind::CompactedCoal)] = ProductionRecipe{12.0, 5.0, 5.0, 5.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::Fabric)] = ProductionRecipe{4.0, 1.0, 1.0, 5.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::RifleAmmo)] = ProductionRecipe{12.0, 3.0, 15.0, 2.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::HomingAmmo)] = ProductionRecipe{24.0, 20.0, 10.0, 1.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::StunRebar)] = ProductionRecipe{6.0, 1.0, 1.0, 5.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::ShatterRebar)] = ProductionRecipe{12.0, 2.0, 1.0, 3.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::Nobelisk)] = ProductionRecipe{6.0, 2.0, 1.0, 2.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::GasNobelisk)] = ProductionRecipe{12.0, 1.0, 1.0, 10.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::PulseNobelisk)] = ProductionRecipe{60.0, 5.0, 5.0, 1.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::ClusterNobelisk)] = ProductionRecipe{24.0, 3.0, 1.0, 4.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::GasFilter)] = ProductionRecipe{8.0, 2.0, 1.0, 4.0, {2.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::HazmatFilter)] = ProductionRecipe{16.0, 1.0, 1.0, 8.0, {1.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::ExplosiveRebar)] = ProductionRecipe{12.0, 2.0, 1.0, 2.0, {2.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::NukeNobelisk)] = ProductionRecipe{120.0, 5.0, 1.0, 20.0, {10.0, 6.0}};
	catalog.Recipes[Index(RecipeKind::SolidBiofuel)] = ProductionRecipe{4.0, 8.0, 4.0, 0.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::TimeCrystal)] = ProductionRecipe{10.0, 2.0, 1.0, 0.0, {}, false, 0.0, 400.0};
	catalog.Recipes[Index(RecipeKind::FicsiteIngot)] = ProductionRecipe{6.0, 4.0, 1.0, 24.0, {}, false, 0.0, 400.0};
	catalog.Recipes[Index(RecipeKind::IronRebar)] = ProductionRecipe{4.0, 1.0, 1.0, 0.0, {0.0, 0.0}};
	catalog.Recipes[Index(RecipeKind::SmallStorage)] = ProductionRecipe{60.0, 1.0, 1.0};
	catalog.Recipes[Index(RecipeKind::LargeStorage)] = ProductionRecipe{60.0, 1.0, 1.0};
	catalog.SmelterMegawatts = 4.0;
	catalog.ConstructorMegawatts = 4.0;
	catalog.AssemblerMegawatts = 15.0;
	catalog.FoundryMegawatts = 16.0;
	catalog.ManufacturerMegawatts = 55.0;
	catalog.BlenderMegawatts = 75.0;
	catalog.RefineryMegawatts = 30.0;
	catalog.PackagerMegawatts = 10.0;
	catalog.PipePerMinute = 300.0;
	catalog.BeltPerMinute = 60.0;
	catalog.BeltMetersPerCost = 2.0;
	catalog.PowerLineMetersPerCost = 25.0;
	catalog.LiftMetersPerCost = 2.0;
	return catalog;
}

// 아무것도 해제하지 않은 자료에서 시작해, 알린 것이 필요한 전부이고 필요한 것뿐인지 본다.
template <typename Make>
bool TellsAllLocked(const Catalog& open, Make make)
{
	Catalog none = open;
	std::fill(none.Unlocked.begin(), none.Unlocked.end(), false);
	for (std::size_t index = 0; index < RecipeCount; ++index)
	{
		// 게임에 레시피가 없는 발전과 보관은 잠기지 않는다.
		const Part machine = FactsOf(static_cast<RecipeKind>(index)).Machine;
		if (machine != Part::CoalGenerator && machine != Part::FuelGenerator && machine != Part::BiomassGenerator && !Stores(machine))
		{
			none.Recipes[index].reset();
		}
	}
	const auto first = make(none);
	const Locked* locked = std::get_if<Locked>(&first);
	if (locked == nullptr)
	{
		return false;
	}
	std::vector<std::variant<Part, RecipeKind>> kinds{locked->Missing};
	kinds.insert(kinds.end(), locked->Rest.begin(), locked->Rest.end());
	const auto without = [&](std::size_t skipped) {
		Catalog some = none;
		for (std::size_t index = 0; index < kinds.size(); ++index)
		{
			if (index == skipped)
			{
				continue;
			}
			if (const Part* part = std::get_if<Part>(&kinds[index]))
			{
				some.Unlocked[SlotOf(0, *part)] = true;
				continue;
			}
			const auto recipe = static_cast<std::size_t>(std::get<RecipeKind>(kinds[index]));
			some.Recipes[recipe] = open.Recipes[recipe];
		}
		return make(some);
	};
	for (std::size_t index = 0; index < kinds.size(); ++index)
	{
		const auto result = without(index);
		const Locked* left = std::get_if<Locked>(&result);
		if (left == nullptr || left->Missing != kinds[index] || !left->Rest.empty())
		{
			return false;
		}
	}
	return std::holds_alternative<Plan>(without(kinds.size()));
}

inline std::vector<ItemAmount> Plenty()
{
	std::vector<ItemAmount> items;
	for (ItemId item = Rod; item <= Silica; ++item)
	{
		items.push_back({item, 100000});
	}
	return items;
}

inline Vector Unit(Direction direction)
{
	switch (direction)
	{
	case Direction::Front: return {-1, 0, 0};
	case Direction::Back: return {1, 0, 0};
	case Direction::Left: return {0, -1, 0};
	default: return {0, 1, 0};
	}
}

inline double Dot(const Vector& a, const Vector& b) { return a.X * b.X + a.Y * b.Y + a.Z * b.Z; }

struct PortSpec
{
	Vector Position;
	Vector Normal;
	bool Output = false;
};

inline std::vector<PortSpec> PortsOf(const Placement& p)
{
	const Vector flow = Unit(p.Facing);
	const Vector side{-flow.Y, flow.X, 0};
	const auto port = [&](double along, double across, double height, bool output) {
		const Vector offset{flow.X * along + side.X * across, flow.Y * along + side.Y * across, height};
		const double length = std::abs(along) + std::abs(across);
		return PortSpec{{p.Position.X + offset.X, p.Position.Y + offset.Y, p.Position.Z + height}, {offset.X / length, offset.Y / length, 0}, output};
	};
	// 옆으로 비켜 있어도 앞뒤를 보는 연결구.
	const auto facing = [&](double along, double across, double height, bool output) {
		const double sign = along < 0 ? -1.0 : 1.0;
		return PortSpec{{p.Position.X + flow.X * along + side.X * across, p.Position.Y + flow.Y * along + side.Y * across, p.Position.Z + height}, {flow.X * sign, flow.Y * sign, 0}, output};
	};
	switch (p.Kind)
	{
	case Part::Smelter: return {port(-3, 0, 1, false), port(2, 0, 1, true)};
	case Part::Constructor: return {port(-3, 0, 1, false), port(3, 0, 1, true)};
	case Part::Assembler: return {facing(-6, 2, 1, false), facing(-6, -2, 1, false), facing(5, 0, 1, true)};
	case Part::Foundry: return {facing(-3, 2, 1, false), facing(-3, -2, 1, false), facing(2, 2, 1, true)};
	case Part::Manufacturer: return {facing(-8.75, -6, 1, false), facing(-8.75, -2, 1, false), facing(-8.75, 2, 1, false), facing(-8.75, 6, 1, false), facing(8, 0, 1, true)};
	case Part::ParticleAccelerator: return {facing(-11, -16, 1, false), facing(-11, -12, 1, false), facing(11.1, -14, 1, true)};
	case Part::Blender: return {facing(-7, -6, 1, false), facing(-7, -2, 1, false), facing(7, 2, 1, true)};
	case Part::OilRefinery: return {facing(-9, 2, 1, false), facing(9, 2, 1, true)};
	case Part::Converter: return {facing(-6.8, -2, 1, false), facing(-6.8, 2, 1, false), facing(6.6, -2, 1, true)};
	case Part::QuantumEncoder: return {facing(-24.6, -2, 1, false), facing(-24.6, 2, 1, false), facing(-21, 6, 1, false), facing(21, 2, 1, true)};
	case Part::Packager: return {port(-3, 0, 1, false), port(3, 0, 1, true)};
	case Part::SmallStorage:
	case Part::LargeStorage: return {port(-4, 0, 1, false), port(4, 0, 1, true)};
	case Part::Lift: return {{p.Position, {-flow.X, -flow.Y, 0}, false}, {{p.Position.X, p.Position.Y, p.Position.Z + p.Rise}, Unit(p.Leaves.value_or(p.Facing)), true}};
	case Part::Splitter: return {port(-1, 0, 0, false), port(1, 0, 0, true), port(0, 1, 0, true), port(0, -1, 0, true)};
	case Part::Merger: return {port(-1, 0, 0, false), port(0, 1, 0, false), port(0, -1, 0, false), port(1, 0, 0, true)};
	default: return {};
	}
}

inline const PortSpec* FindPort(const std::vector<PortSpec>& ports, const Vector& position)
{
	for (const PortSpec& port : ports)
	{
		if (Near(port.Position.X, position.X) && Near(port.Position.Y, position.Y) && Near(port.Position.Z, position.Z))
		{
			return &port;
		}
	}
	return nullptr;
}

struct Solid
{
	double MinX, MaxX, MinY, MaxY, MinZ, MaxZ;
};

inline bool Clash(const Solid& a, const Solid& b)
{
	constexpr double Slack = 1e-6;
	return a.MinX < b.MaxX - Slack && b.MinX < a.MaxX - Slack && a.MinY < b.MaxY - Slack && b.MinY < a.MaxY - Slack && a.MinZ < b.MaxZ - Slack && b.MinZ < a.MaxZ - Slack;
}

inline std::optional<Solid> SolidOf(const Placement& p)
{
	const auto around = [&](double front, double back, double side, double down, double up) {
		return Solid{p.Position.X - front, p.Position.X + back, p.Position.Y - side, p.Position.Y + side, p.Position.Z - down, p.Position.Z + up};
	};
	switch (p.Kind)
	{
	case Part::Smelter: return around(5.0, 5.0, 2.5, 0.0, 9.0);
	case Part::Constructor: return around(5.0, 5.0, 4.0, 0.0, 8.0);
	case Part::Assembler: return around(8.5, 7.5, 4.5, 0.0, 10.75);
	case Part::Foundry: return around(5.5, 4.5, 5.0, 0.0, 9.0);
	// 표시등이 몸체보다 높이 솟는다.
	case Part::Manufacturer: return around(11.0, 9.0, 9.0, 0.0, 14.6);
	case Part::ParticleAccelerator: return around(12.5, 12.0, 18.6, 0.0, 32.3);
	case Part::Blender: return around(8.0, 8.0, 9.0, 0.0, 14.9);
	case Part::OilRefinery: return around(11.0, 11.0, 5.0, 0.0, 30.3);
	case Part::Converter: return around(8.0, 8.0, 8.0, 0.0, 17.5);
	case Part::QuantumEncoder: return around(26.0, 22.4, 11.0, 0.0, 14.0);
	case Part::Packager: return around(4.5, 4.5, 4.05, 0.0, 12.0);
	case Part::SmallStorage: return around(5.5, 5.5, 2.5, 0.0, 4.0);
	case Part::LargeStorage: return around(5.5, 5.5, 2.5, 0.0, 8.0);
	case Part::Splitter:
	case Part::Merger: return around(2.0, 2.0, 2.0, 1.0, 1.0);
	case Part::PowerPole: return around(0.4, 0.4, 0.4, 0.0, 7.6);
	case Part::Lift: return around(p.Leaves || Unit(p.Facing).X != 0.0 ? 2.0 : 1.0, p.Leaves || Unit(p.Facing).X != 0.0 ? 2.0 : 1.0, p.Leaves || Unit(p.Facing).Y != 0.0 ? 2.0 : 1.0, std::max(0.0, -p.Rise) + 1.0, std::max(0.0, p.Rise) + 1.0);
	case Part::Ramp: return around(4.0, 4.0, 4.0, 2.0, 2.0);
	default: return std::nullopt;
	}
}

struct Groups
{
	explicit Groups(std::size_t size) : Parent(size) { std::iota(Parent.begin(), Parent.end(), std::size_t{0}); }
	std::size_t Find(std::size_t i) { return Parent[i] == i ? i : Parent[i] = Find(Parent[i]); }
	void Join(std::size_t a, std::size_t b) { Parent[Find(a)] = Find(b); }
	std::vector<std::size_t> Parent;
};

// FullCatalog 에 레시피의 수치가 있는 품목.
inline std::vector<Product> CountedProducts()
{
	const Catalog catalog = FullCatalog();
	std::vector<Product> products;
	for (std::size_t index = 0; index < ProductCount; ++index)
	{
		if (catalog.Recipes[Index(RecipeOf({static_cast<Product>(index)}))])
		{
			products.push_back(static_cast<Product>(index));
		}
	}
	return products;
}

inline std::vector<Product> AllFactoryProducts()
{
	std::vector<Product> products = CountedProducts();
	std::erase_if(products, [](Product product) { return MakesPower(product); });
	return products;
}

inline bool IsMachine(Part part) { return part == Part::Smelter || part == Part::Constructor || part == Part::Assembler || part == Part::Foundry || part == Part::Manufacturer || part == Part::ParticleAccelerator || part == Part::Blender || part == Part::OilRefinery || part == Part::QuantumEncoder || part == Part::Converter || part == Part::Packager; }

inline bool IsBuildingPart(Part part) { return part >= Part::Floor; }
}
