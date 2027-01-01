#include "RecipeChoice.h"

#include "FlowTree.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace FactoryArchitect
{
namespace
{
// RecipeKind 의 순서와 같다.
constexpr RecipeFacts RecipeTable[] = {
	{RecipeKind::IronIngot, Part::Smelter, 1, RecipeKind::IronIngot, std::nullopt},
	{RecipeKind::IronPlate, Part::Constructor, 1, RecipeKind::IronPlate, RecipeKind::IronIngot},
	{RecipeKind::IronRod, Part::Constructor, 1, RecipeKind::IronRod, RecipeKind::IronIngot},
	{RecipeKind::Screw, Part::Constructor, 1, RecipeKind::Screw, RecipeKind::IronRod},
	{RecipeKind::CopperIngot, Part::Smelter, 1, RecipeKind::CopperIngot, std::nullopt},
	{RecipeKind::CopperSheet, Part::Constructor, 1, RecipeKind::CopperSheet, RecipeKind::CopperIngot},
	{RecipeKind::Wire, Part::Constructor, 1, RecipeKind::Wire, RecipeKind::CopperIngot},
	{RecipeKind::Cable, Part::Constructor, 1, RecipeKind::Cable, RecipeKind::Wire},
	{RecipeKind::Concrete, Part::Constructor, 1, RecipeKind::Concrete, std::nullopt},
	{RecipeKind::ReinforcedPlate, Part::Assembler, 1, RecipeKind::ReinforcedPlate, std::nullopt},
	{RecipeKind::Rotor, Part::Assembler, 1, RecipeKind::Rotor, std::nullopt},
	{RecipeKind::CateriumIngot, Part::Smelter, 1, RecipeKind::CateriumIngot, std::nullopt},
	{RecipeKind::Quickwire, Part::Constructor, 1, RecipeKind::Quickwire, RecipeKind::CateriumIngot},
	{RecipeKind::QuartzCrystal, Part::Constructor, 1, RecipeKind::QuartzCrystal, std::nullopt},
	{RecipeKind::Silica, Part::Constructor, 1, RecipeKind::Silica, std::nullopt},
	{RecipeKind::ModularFrame, Part::Assembler, 1, RecipeKind::ModularFrame, std::nullopt},
	{RecipeKind::SteelIngot, Part::Foundry, 2, RecipeKind::SteelIngot, std::nullopt},
	{RecipeKind::SteelBeam, Part::Constructor, 1, RecipeKind::SteelBeam, RecipeKind::SteelIngot},
	{RecipeKind::SteelPipe, Part::Constructor, 1, RecipeKind::SteelPipe, RecipeKind::SteelIngot},
	{RecipeKind::Stator, Part::Assembler, 2, RecipeKind::Stator, std::nullopt},
	{RecipeKind::Motor, Part::Assembler, 2, RecipeKind::Motor, std::nullopt},
	{RecipeKind::SmartPlating, Part::Assembler, 2, RecipeKind::SmartPlating, std::nullopt},
	{RecipeKind::VersatileFramework, Part::Assembler, 2, RecipeKind::VersatileFramework, std::nullopt},
	{RecipeKind::AutomatedWiring, Part::Assembler, 2, RecipeKind::AutomatedWiring, std::nullopt},
	{RecipeKind::EncasedBeam, Part::Assembler, 2, RecipeKind::EncasedBeam, std::nullopt},
	{RecipeKind::CircuitBoard, Part::Assembler, 2, RecipeKind::CircuitBoard, std::nullopt},
	{RecipeKind::AiLimiter, Part::Assembler, 2, RecipeKind::AiLimiter, std::nullopt},
	{RecipeKind::CoalPower, Part::CoalGenerator, 2, RecipeKind::CoalPower, std::nullopt, 1},
	{RecipeKind::IronAlloyIngot, Part::Foundry, 2, RecipeKind::IronIngot, std::nullopt},
	{RecipeKind::BasicIronIngot, Part::Foundry, 2, RecipeKind::IronIngot, std::nullopt},
	{RecipeKind::CoatedIronPlate, Part::Assembler, 2, RecipeKind::IronPlate, std::nullopt},
	{RecipeKind::SteelCastPlate, Part::Foundry, 2, RecipeKind::IronPlate, std::nullopt},
	{RecipeKind::SteelRod, Part::Constructor, 1, RecipeKind::IronRod, RecipeKind::SteelIngot},
	{RecipeKind::AluminumRod, Part::Constructor, 1, RecipeKind::IronRod, std::nullopt},
	{RecipeKind::CastScrew, Part::Constructor, 1, RecipeKind::Screw, RecipeKind::IronIngot},
	{RecipeKind::SteelScrew, Part::Constructor, 1, RecipeKind::Screw, RecipeKind::SteelBeam},
	{RecipeKind::CopperAlloyIngot, Part::Foundry, 2, RecipeKind::CopperIngot, std::nullopt},
	{RecipeKind::TemperedCopperIngot, Part::Foundry, 2, RecipeKind::CopperIngot, std::nullopt},
	{RecipeKind::IronWire, Part::Constructor, 1, RecipeKind::Wire, RecipeKind::IronIngot},
	{RecipeKind::CateriumWire, Part::Constructor, 1, RecipeKind::Wire, RecipeKind::CateriumIngot},
	{RecipeKind::FusedWire, Part::Assembler, 2, RecipeKind::Wire, std::nullopt},
	{RecipeKind::InsulatedCable, Part::Assembler, 2, RecipeKind::Cable, std::nullopt},
	{RecipeKind::QuickwireCable, Part::Assembler, 2, RecipeKind::Cable, std::nullopt},
	{RecipeKind::FineConcrete, Part::Assembler, 2, RecipeKind::Concrete, std::nullopt},
	{RecipeKind::RubberConcrete, Part::Assembler, 2, RecipeKind::Concrete, std::nullopt},
	{RecipeKind::AdheredPlate, Part::Assembler, 2, RecipeKind::ReinforcedPlate, std::nullopt},
	{RecipeKind::BoltedPlate, Part::Assembler, 2, RecipeKind::ReinforcedPlate, std::nullopt},
	{RecipeKind::StitchedPlate, Part::Assembler, 2, RecipeKind::ReinforcedPlate, std::nullopt},
	{RecipeKind::CopperRotor, Part::Assembler, 2, RecipeKind::Rotor, std::nullopt},
	{RecipeKind::SteelRotor, Part::Assembler, 2, RecipeKind::Rotor, std::nullopt},
	{RecipeKind::BoltedFrame, Part::Assembler, 2, RecipeKind::ModularFrame, std::nullopt},
	{RecipeKind::SteeledFrame, Part::Assembler, 2, RecipeKind::ModularFrame, std::nullopt},
	{RecipeKind::TemperedCateriumIngot, Part::Foundry, 2, RecipeKind::CateriumIngot, std::nullopt},
	{RecipeKind::FusedQuickwire, Part::Assembler, 2, RecipeKind::Quickwire, std::nullopt},
	{RecipeKind::FusedQuartzCrystal, Part::Foundry, 2, RecipeKind::QuartzCrystal, std::nullopt},
	{RecipeKind::CheapSilica, Part::Assembler, 2, RecipeKind::Silica, std::nullopt},
	{RecipeKind::CokeSteelIngot, Part::Foundry, 2, RecipeKind::SteelIngot, std::nullopt},
	{RecipeKind::SolidSteelIngot, Part::Foundry, 2, RecipeKind::SteelIngot, std::nullopt},
	{RecipeKind::CompactedSteelIngot, Part::Foundry, 2, RecipeKind::SteelIngot, std::nullopt},
	{RecipeKind::MoldedBeam, Part::Foundry, 2, RecipeKind::SteelBeam, std::nullopt},
	{RecipeKind::AluminumBeam, Part::Constructor, 1, RecipeKind::SteelBeam, std::nullopt},
	{RecipeKind::IronPipe, Part::Constructor, 1, RecipeKind::SteelPipe, RecipeKind::IronIngot},
	{RecipeKind::MoldedPipe, Part::Foundry, 2, RecipeKind::SteelPipe, std::nullopt},
	{RecipeKind::QuickwireStator, Part::Assembler, 2, RecipeKind::Stator, std::nullopt},
	{RecipeKind::ElectricMotor, Part::Assembler, 2, RecipeKind::Motor, std::nullopt},
	{RecipeKind::EncasedPipe, Part::Assembler, 2, RecipeKind::EncasedBeam, std::nullopt},
	{RecipeKind::ElectrodeCircuitBoard, Part::Assembler, 2, RecipeKind::CircuitBoard, std::nullopt},
	{RecipeKind::SiliconCircuitBoard, Part::Assembler, 2, RecipeKind::CircuitBoard, std::nullopt},
	{RecipeKind::CateriumCircuitBoard, Part::Assembler, 2, RecipeKind::CircuitBoard, std::nullopt},
	{RecipeKind::PlasticAiLimiter, Part::Assembler, 2, RecipeKind::AiLimiter, std::nullopt},
	{RecipeKind::HeavyFrame, Part::Manufacturer, 4, RecipeKind::HeavyFrame, std::nullopt},
	{RecipeKind::Computer, Part::Manufacturer, 3, RecipeKind::Computer, std::nullopt},
	{RecipeKind::ModularEngine, Part::Manufacturer, 3, RecipeKind::ModularEngine, std::nullopt},
	{RecipeKind::AdaptiveControlUnit, Part::Manufacturer, 4, RecipeKind::AdaptiveControlUnit, std::nullopt},
	{RecipeKind::CateriumComputer, Part::Manufacturer, 3, RecipeKind::Computer, std::nullopt},
	{RecipeKind::EncasedHeavyFrame, Part::Manufacturer, 4, RecipeKind::HeavyFrame, std::nullopt},
	{RecipeKind::FlexibleHeavyFrame, Part::Manufacturer, 4, RecipeKind::HeavyFrame, std::nullopt},
	{RecipeKind::RigorMotor, Part::Manufacturer, 3, RecipeKind::Motor, std::nullopt},
	{RecipeKind::PlasticSmartPlating, Part::Manufacturer, 3, RecipeKind::SmartPlating, std::nullopt},
	{RecipeKind::HighSpeedWiring, Part::Manufacturer, 3, RecipeKind::AutomatedWiring, std::nullopt},
	{RecipeKind::FlexibleFramework, Part::Manufacturer, 3, RecipeKind::VersatileFramework, std::nullopt},
	{RecipeKind::AssemblyDirector, Part::Assembler, 2, RecipeKind::AssemblyDirector, std::nullopt},
	{RecipeKind::MagneticFieldGenerator, Part::Assembler, 2, RecipeKind::MagneticFieldGenerator, std::nullopt},
	{RecipeKind::ThermalRocket, Part::Manufacturer, 4, RecipeKind::ThermalRocket, std::nullopt},
	{RecipeKind::ElectromagneticControlRod, Part::Assembler, 2, RecipeKind::ElectromagneticControlRod, std::nullopt},
	{RecipeKind::HighSpeedConnector, Part::Manufacturer, 3, RecipeKind::HighSpeedConnector, std::nullopt},
	{RecipeKind::Supercomputer, Part::Manufacturer, 4, RecipeKind::Supercomputer, std::nullopt},
	{RecipeKind::RadioControlUnit, Part::Manufacturer, 3, RecipeKind::RadioControlUnit, std::nullopt},
	{RecipeKind::TurboMotor, Part::Manufacturer, 4, RecipeKind::TurboMotor, std::nullopt},
	{RecipeKind::ElectromagneticConnectionRod, Part::Assembler, 2, RecipeKind::ElectromagneticControlRod, std::nullopt},
	{RecipeKind::SiliconConnector, Part::Manufacturer, 3, RecipeKind::HighSpeedConnector, std::nullopt},
	{RecipeKind::SuperStateComputer, Part::Manufacturer, 4, RecipeKind::Supercomputer, std::nullopt},
	{RecipeKind::OverclockedSupercomputer, Part::Assembler, 2, RecipeKind::Supercomputer, std::nullopt},
	{RecipeKind::RadioConnectionUnit, Part::Manufacturer, 3, RecipeKind::RadioControlUnit, std::nullopt},
	{RecipeKind::RadioControlSystem, Part::Manufacturer, 4, RecipeKind::RadioControlUnit, std::nullopt},
	{RecipeKind::ElectricTurboMotor, Part::Manufacturer, 4, RecipeKind::TurboMotor, std::nullopt},
	{RecipeKind::PressureTurboMotor, Part::Manufacturer, 4, RecipeKind::TurboMotor, std::nullopt},
	{RecipeKind::CopperPowder, Part::Constructor, 1, RecipeKind::CopperPowder, RecipeKind::CopperIngot},
	{RecipeKind::AluminumIngot, Part::Foundry, 2, RecipeKind::AluminumIngot, std::nullopt},
	{RecipeKind::AluminumCasing, Part::Constructor, 1, RecipeKind::AluminumCasing, RecipeKind::AluminumIngot},
	{RecipeKind::AlcladSheet, Part::Assembler, 2, RecipeKind::AlcladSheet, std::nullopt},
	{RecipeKind::HeatSink, Part::Assembler, 2, RecipeKind::HeatSink, std::nullopt},
	{RecipeKind::EmptyCanister, Part::Constructor, 1, RecipeKind::EmptyCanister, std::nullopt},
	{RecipeKind::EmptyTank, Part::Constructor, 1, RecipeKind::EmptyTank, std::nullopt},
	{RecipeKind::BlackPowder, Part::Assembler, 2, RecipeKind::BlackPowder, std::nullopt},
	{RecipeKind::CrystalOscillator, Part::Manufacturer, 3, RecipeKind::CrystalOscillator, std::nullopt},
	{RecipeKind::PressureCube, Part::Assembler, 2, RecipeKind::PressureCube, std::nullopt},
	{RecipeKind::ReanimatedSam, Part::Constructor, 1, RecipeKind::ReanimatedSam, std::nullopt},
	{RecipeKind::SamFluctuator, Part::Manufacturer, 3, RecipeKind::SamFluctuator, std::nullopt},
	{RecipeKind::FicsiteTrigon, Part::Constructor, 1, RecipeKind::FicsiteTrigon, std::nullopt},
	{RecipeKind::SingularityCell, Part::Manufacturer, 4, RecipeKind::SingularityCell, std::nullopt},
	{RecipeKind::BallisticWarpDrive, Part::Manufacturer, 4, RecipeKind::BallisticWarpDrive, std::nullopt},
	{RecipeKind::UraniumRod, Part::Manufacturer, 3, RecipeKind::UraniumRod, std::nullopt},
	{RecipeKind::PlutoniumCell, Part::Assembler, 2, RecipeKind::PlutoniumCell, std::nullopt},
	{RecipeKind::PlutoniumRod, Part::Manufacturer, 4, RecipeKind::PlutoniumRod, std::nullopt},
	{RecipeKind::PureAluminumIngot, Part::Smelter, 1, RecipeKind::AluminumIngot, std::nullopt},
	{RecipeKind::AlcladCasing, Part::Assembler, 2, RecipeKind::AluminumCasing, std::nullopt},
	{RecipeKind::HeatExchanger, Part::Assembler, 2, RecipeKind::HeatSink, std::nullopt},
	{RecipeKind::SteelCanister, Part::Constructor, 1, RecipeKind::EmptyCanister, RecipeKind::SteelIngot},
	{RecipeKind::CoatedIronCanister, Part::Assembler, 2, RecipeKind::EmptyCanister, std::nullopt},
	{RecipeKind::FineBlackPowder, Part::Assembler, 2, RecipeKind::BlackPowder, std::nullopt},
	{RecipeKind::InsulatedOscillator, Part::Manufacturer, 3, RecipeKind::CrystalOscillator, std::nullopt},
	{RecipeKind::CrystalComputer, Part::Assembler, 2, RecipeKind::Computer, std::nullopt},
	{RecipeKind::UraniumUnit, Part::Manufacturer, 4, RecipeKind::UraniumRod, std::nullopt},
	{RecipeKind::PlutoniumUnit, Part::Assembler, 2, RecipeKind::PlutoniumRod, std::nullopt},
	{RecipeKind::NuclearPasta, Part::ParticleAccelerator, 2, RecipeKind::NuclearPasta, std::nullopt},
	{RecipeKind::BiochemicalSculptor, Part::Blender, 3, RecipeKind::BiochemicalSculptor, std::nullopt, 1},
	{RecipeKind::FusedFrame, Part::Blender, 3, RecipeKind::FusedFrame, std::nullopt, 1},
	{RecipeKind::CoolingSystem, Part::Blender, 4, RecipeKind::CoolingSystem, std::nullopt, 2},
	{RecipeKind::Rubber, Part::OilRefinery, 2, RecipeKind::Rubber, std::nullopt, 1},
	{RecipeKind::Plastic, Part::OilRefinery, 2, RecipeKind::Plastic, std::nullopt, 1},
	{RecipeKind::CoolingDevice, Part::Blender, 3, RecipeKind::CoolingSystem, std::nullopt, 1},
	{RecipeKind::HeatFusedFrame, Part::Blender, 4, RecipeKind::FusedFrame, std::nullopt, 2},
	{RecipeKind::RecycledPlastic, Part::OilRefinery, 2, RecipeKind::Plastic, std::nullopt, 1},
	{RecipeKind::RecycledRubber, Part::OilRefinery, 2, RecipeKind::Rubber, std::nullopt, 1},
	{RecipeKind::AluminumScrap, Part::OilRefinery, 2, RecipeKind::AluminumScrap, std::nullopt, 1, true},
	{RecipeKind::Battery, Part::Blender, 3, RecipeKind::Battery, std::nullopt, 2, true},
	{RecipeKind::UraniumCell, Part::Blender, 3, RecipeKind::UraniumCell, std::nullopt, 1, true},
	{RecipeKind::NonFissileUranium, Part::Blender, 4, RecipeKind::NonFissileUranium, std::nullopt, 2, true},
	{RecipeKind::SuperpositionOscillator, Part::QuantumEncoder, 4, RecipeKind::SuperpositionOscillator, std::nullopt, 1, true},
	{RecipeKind::NeuralProcessor, Part::QuantumEncoder, 4, RecipeKind::NeuralProcessor, std::nullopt, 1, true},
	{RecipeKind::AiExpansionServer, Part::QuantumEncoder, 4, RecipeKind::AiExpansionServer, std::nullopt, 1, true},
	{RecipeKind::CrudePlastic, Part::OilRefinery, 1, RecipeKind::Plastic, std::nullopt, 1, true},
	{RecipeKind::CrudeRubber, Part::OilRefinery, 1, RecipeKind::Rubber, std::nullopt, 1, true},
	{RecipeKind::ElectrodeScrap, Part::OilRefinery, 2, RecipeKind::AluminumScrap, std::nullopt, 1, true},
	{RecipeKind::InstantScrap, Part::Blender, 4, RecipeKind::AluminumScrap, std::nullopt, 2, true},
	{RecipeKind::FertileUranium, Part::Blender, 4, RecipeKind::NonFissileUranium, std::nullopt, 2, true},
	{RecipeKind::Diamond, Part::ParticleAccelerator, 1, RecipeKind::Diamond, std::nullopt},
	{RecipeKind::DarkMatterCrystal, Part::ParticleAccelerator, 2, RecipeKind::DarkMatterCrystal, std::nullopt, 1},
	{RecipeKind::PlutoniumPellet, Part::ParticleAccelerator, 2, RecipeKind::PlutoniumPellet, std::nullopt},
	{RecipeKind::TurboDiamond, Part::ParticleAccelerator, 2, RecipeKind::Diamond, std::nullopt},
	{RecipeKind::PetroleumDiamond, Part::ParticleAccelerator, 1, RecipeKind::Diamond, std::nullopt},
	{RecipeKind::OilDiamond, Part::ParticleAccelerator, 1, RecipeKind::Diamond, std::nullopt, 1},
	{RecipeKind::CloudyDiamond, Part::ParticleAccelerator, 2, RecipeKind::Diamond, std::nullopt},
	{RecipeKind::DarkMatterTrap, Part::ParticleAccelerator, 2, RecipeKind::DarkMatterCrystal, std::nullopt, 1},
	{RecipeKind::DarkMatterCrystallization, Part::ParticleAccelerator, 1, RecipeKind::DarkMatterCrystal, std::nullopt, 1},
	{RecipeKind::WetConcrete, Part::OilRefinery, 2, RecipeKind::Concrete, std::nullopt, 1},
	{RecipeKind::SteamedCopperSheet, Part::OilRefinery, 2, RecipeKind::CopperSheet, std::nullopt, 1},
	{RecipeKind::PureQuartzCrystal, Part::OilRefinery, 2, RecipeKind::QuartzCrystal, std::nullopt, 1},
	{RecipeKind::PurifiedQuartz, Part::OilRefinery, 2, RecipeKind::QuartzCrystal, std::nullopt, 1, true},
	{RecipeKind::CoatedCable, Part::OilRefinery, 2, RecipeKind::Cable, std::nullopt, 1},
	{RecipeKind::DistilledSilica, Part::Blender, 3, RecipeKind::Silica, std::nullopt, 2, true},
	{RecipeKind::InstantPlutoniumCell, Part::ParticleAccelerator, 2, RecipeKind::PlutoniumCell, std::nullopt},
	{RecipeKind::ClassicBattery, Part::Manufacturer, 4, RecipeKind::Battery, std::nullopt},
	{RecipeKind::InfusedUraniumCell, Part::Manufacturer, 4, RecipeKind::UraniumCell, std::nullopt},
	{RecipeKind::PureIronIngot, Part::OilRefinery, 2, RecipeKind::IronIngot, std::nullopt, 1},
	{RecipeKind::PureCopperIngot, Part::OilRefinery, 2, RecipeKind::CopperIngot, std::nullopt, 1},
	{RecipeKind::PureCateriumIngot, Part::OilRefinery, 2, RecipeKind::CateriumIngot, std::nullopt, 1},
	{RecipeKind::LeachedIronIngot, Part::OilRefinery, 2, RecipeKind::IronIngot, std::nullopt, 1},
	{RecipeKind::LeachedCopperIngot, Part::OilRefinery, 2, RecipeKind::CopperIngot, std::nullopt, 1},
	{RecipeKind::LeachedCateriumIngot, Part::OilRefinery, 2, RecipeKind::CateriumIngot, std::nullopt, 1},
	{RecipeKind::FuelPower, Part::FuelGenerator, 1, RecipeKind::FuelPower, std::nullopt, 1},
	{RecipeKind::BiofuelPower, Part::FuelGenerator, 1, RecipeKind::FuelPower, std::nullopt, 1},
	{RecipeKind::TurboFuelPower, Part::FuelGenerator, 1, RecipeKind::FuelPower, std::nullopt, 1},
	{RecipeKind::RocketFuelPower, Part::FuelGenerator, 1, RecipeKind::FuelPower, std::nullopt, 1},
	{RecipeKind::IonizedFuelPower, Part::FuelGenerator, 1, RecipeKind::FuelPower, std::nullopt, 1},
	{RecipeKind::PetroleumCoke, Part::OilRefinery, 1, RecipeKind::PetroleumCoke, std::nullopt, 1},
	{RecipeKind::PolymerResin, Part::OilRefinery, 1, RecipeKind::PolymerResin, std::nullopt, 1, true},
	{RecipeKind::SmokelessPowder, Part::OilRefinery, 2, RecipeKind::SmokelessPowder, std::nullopt, 1},
	{RecipeKind::TurboAmmo, Part::Blender, 3, RecipeKind::TurboAmmo, std::nullopt, 1},
	{RecipeKind::PowerShard, Part::QuantumEncoder, 4, RecipeKind::PowerShard, std::nullopt, 1, true},
	{RecipeKind::AlienPowerMatrix, Part::QuantumEncoder, 4, RecipeKind::AlienPowerMatrix, std::nullopt, 1, true},
	{RecipeKind::FicsoniumRod, Part::QuantumEncoder, 4, RecipeKind::FicsoniumRod, std::nullopt, 1, true},
	{RecipeKind::CompactedCoal, Part::Assembler, 2, RecipeKind::CompactedCoal, std::nullopt},
	{RecipeKind::Fabric, Part::Assembler, 2, RecipeKind::Fabric, std::nullopt},
	{RecipeKind::RifleAmmo, Part::Assembler, 2, RecipeKind::RifleAmmo, std::nullopt},
	{RecipeKind::HomingAmmo, Part::Assembler, 2, RecipeKind::HomingAmmo, std::nullopt},
	{RecipeKind::StunRebar, Part::Assembler, 2, RecipeKind::StunRebar, std::nullopt},
	{RecipeKind::ShatterRebar, Part::Assembler, 2, RecipeKind::ShatterRebar, std::nullopt},
	{RecipeKind::Nobelisk, Part::Assembler, 2, RecipeKind::Nobelisk, std::nullopt},
	{RecipeKind::GasNobelisk, Part::Assembler, 2, RecipeKind::GasNobelisk, std::nullopt},
	{RecipeKind::PulseNobelisk, Part::Assembler, 2, RecipeKind::PulseNobelisk, std::nullopt},
	{RecipeKind::ClusterNobelisk, Part::Assembler, 2, RecipeKind::ClusterNobelisk, std::nullopt},
	{RecipeKind::GasFilter, Part::Manufacturer, 3, RecipeKind::GasFilter, std::nullopt},
	{RecipeKind::HazmatFilter, Part::Manufacturer, 3, RecipeKind::HazmatFilter, std::nullopt},
	{RecipeKind::ExplosiveRebar, Part::Manufacturer, 3, RecipeKind::ExplosiveRebar, std::nullopt},
	{RecipeKind::NukeNobelisk, Part::Manufacturer, 4, RecipeKind::NukeNobelisk, std::nullopt},
	{RecipeKind::SolidBiofuel, Part::Constructor, 1, RecipeKind::SolidBiofuel, std::nullopt},
	{RecipeKind::IronRebar, Part::Constructor, 1, RecipeKind::IronRebar, std::nullopt},
	{RecipeKind::PolyesterFabric, Part::OilRefinery, 2, RecipeKind::Fabric, std::nullopt, 1},
	{RecipeKind::TimeCrystal, Part::Converter, 1, RecipeKind::TimeCrystal, std::nullopt},
	{RecipeKind::FicsiteIngot, Part::Converter, 2, RecipeKind::FicsiteIngot, std::nullopt},
	{RecipeKind::AluminumFicsiteIngot, Part::Converter, 2, RecipeKind::FicsiteIngot, std::nullopt},
	{RecipeKind::CateriumFicsiteIngot, Part::Converter, 2, RecipeKind::FicsiteIngot, std::nullopt},
	{RecipeKind::PinkDiamond, Part::Converter, 2, RecipeKind::Diamond, std::nullopt},
	{RecipeKind::NuclearPower, Part::NuclearGenerator, 2, RecipeKind::NuclearPower, std::nullopt, 1},
	{RecipeKind::PlutoniumPower, Part::NuclearGenerator, 2, RecipeKind::NuclearPower, std::nullopt, 1},
	{RecipeKind::FicsoniumPower, Part::NuclearGenerator, 2, RecipeKind::NuclearPower, std::nullopt, 1},
	{RecipeKind::Charcoal, Part::Constructor, 1, RecipeKind::Coal, std::nullopt},
	{RecipeKind::Biocoal, Part::Constructor, 1, RecipeKind::Coal, std::nullopt},
	{RecipeKind::IronOre, Part::Converter, 2, RecipeKind::IronOre, std::nullopt},
	{RecipeKind::CopperOre, Part::Converter, 2, RecipeKind::CopperOre, std::nullopt},
	{RecipeKind::SulfurCopperOre, Part::Converter, 2, RecipeKind::CopperOre, std::nullopt},
	{RecipeKind::CateriumOre, Part::Converter, 2, RecipeKind::CateriumOre, std::nullopt},
	{RecipeKind::QuartzCateriumOre, Part::Converter, 2, RecipeKind::CateriumOre, std::nullopt},
	{RecipeKind::Coal, Part::Converter, 2, RecipeKind::Coal, std::nullopt},
	{RecipeKind::LimestoneCoal, Part::Converter, 2, RecipeKind::Coal, std::nullopt},
	{RecipeKind::Limestone, Part::Converter, 2, RecipeKind::Limestone, std::nullopt},
	{RecipeKind::RawQuartz, Part::Converter, 2, RecipeKind::RawQuartz, std::nullopt},
	{RecipeKind::BauxiteRawQuartz, Part::Converter, 2, RecipeKind::RawQuartz, std::nullopt},
	{RecipeKind::Sulfur, Part::Converter, 2, RecipeKind::Sulfur, std::nullopt},
	{RecipeKind::IronSulfur, Part::Converter, 2, RecipeKind::Sulfur, std::nullopt},
	{RecipeKind::Bauxite, Part::Converter, 2, RecipeKind::Bauxite, std::nullopt},
	{RecipeKind::CopperBauxite, Part::Converter, 2, RecipeKind::Bauxite, std::nullopt},
	{RecipeKind::UraniumOre, Part::Converter, 2, RecipeKind::UraniumOre, std::nullopt},
	{RecipeKind::PortableMiner, Part::Assembler, 2, RecipeKind::PortableMiner, std::nullopt},
	{RecipeKind::Ficsonium, Part::ParticleAccelerator, 3, RecipeKind::Ficsonium, std::nullopt, 1},
	{RecipeKind::LiquidFuel, Part::OilRefinery, 1, RecipeKind::LiquidFuel, std::nullopt, 1, true, true},
	{RecipeKind::ResidualFuel, Part::OilRefinery, 1, RecipeKind::LiquidFuel, std::nullopt, 1, false, true},
	{RecipeKind::DilutedFuel, Part::Blender, 2, RecipeKind::LiquidFuel, std::nullopt, 2, false, true},
	{RecipeKind::HeavyOilResidue, Part::OilRefinery, 1, RecipeKind::HeavyOilResidue, std::nullopt, 1, true, true},
	{RecipeKind::AluminaSolution, Part::OilRefinery, 2, RecipeKind::AluminaSolution, std::nullopt, 1, true, true},
	{RecipeKind::SloppyAlumina, Part::OilRefinery, 2, RecipeKind::AluminaSolution, std::nullopt, 1, false, true},
	{RecipeKind::SulfuricAcid, Part::OilRefinery, 2, RecipeKind::SulfuricAcid, std::nullopt, 1, false, true},
	{RecipeKind::NitricAcid, Part::Blender, 3, RecipeKind::NitricAcid, std::nullopt, 2, false, true},
	{RecipeKind::LiquidBiofuel, Part::OilRefinery, 2, RecipeKind::LiquidBiofuel, std::nullopt, 1, false, true},
	{RecipeKind::TurboFuel, Part::OilRefinery, 2, RecipeKind::TurboFuel, std::nullopt, 1, false, true},
	{RecipeKind::TurboHeavyFuel, Part::OilRefinery, 2, RecipeKind::TurboFuel, std::nullopt, 1, false, true},
	{RecipeKind::TurboBlendFuel, Part::Blender, 4, RecipeKind::TurboFuel, std::nullopt, 2, false, true},
	{RecipeKind::RocketFuel, Part::Blender, 2, RecipeKind::RocketFuel, std::nullopt, 2, true, true},
	{RecipeKind::NitroRocketFuel, Part::Blender, 4, RecipeKind::RocketFuel, std::nullopt, 2, true, true},
	{RecipeKind::IonizedFuel, Part::OilRefinery, 2, RecipeKind::IonizedFuel, std::nullopt, 1, true, true},
	{RecipeKind::DarkIonFuel, Part::Converter, 2, RecipeKind::IonizedFuel, std::nullopt, 0, true, true},
	{RecipeKind::DarkMatterResidue, Part::Converter, 1, RecipeKind::DarkMatterResidue, std::nullopt, 0, false, true},
	{RecipeKind::PhotonicMatter, Part::Converter, 0, RecipeKind::PhotonicMatter, std::nullopt, 0, false, true},
	{RecipeKind::NitrogenGas, Part::Converter, 2, RecipeKind::NitrogenGas, std::nullopt, 0, false, true},
	{RecipeKind::CateriumNitrogenGas, Part::Converter, 2, RecipeKind::NitrogenGas, std::nullopt, 0, false, true},
	{RecipeKind::PackagedWater, Part::Packager, 2, RecipeKind::PackagedWater, std::nullopt, 1},
	{RecipeKind::PackagedOil, Part::Packager, 2, RecipeKind::PackagedOil, std::nullopt, 1},
	{RecipeKind::PackagedResidue, Part::Packager, 2, RecipeKind::PackagedResidue, std::nullopt, 1},
	{RecipeKind::PackagedFuel, Part::Packager, 2, RecipeKind::PackagedFuel, std::nullopt, 1},
	{RecipeKind::DilutedPackagedFuel, Part::OilRefinery, 2, RecipeKind::PackagedFuel, std::nullopt, 1},
	{RecipeKind::PackagedBiofuel, Part::Packager, 2, RecipeKind::PackagedBiofuel, std::nullopt, 1},
	{RecipeKind::PackagedTurboFuel, Part::Packager, 2, RecipeKind::PackagedTurboFuel, std::nullopt, 1},
	{RecipeKind::PackagedAlumina, Part::Packager, 2, RecipeKind::PackagedAlumina, std::nullopt, 1},
	{RecipeKind::PackagedSulfuricAcid, Part::Packager, 2, RecipeKind::PackagedSulfuricAcid, std::nullopt, 1},
	{RecipeKind::PackagedNitricAcid, Part::Packager, 2, RecipeKind::PackagedNitricAcid, std::nullopt, 1},
	{RecipeKind::PackagedNitrogen, Part::Packager, 2, RecipeKind::PackagedNitrogen, std::nullopt, 1},
	{RecipeKind::PackagedRocketFuel, Part::Packager, 2, RecipeKind::PackagedRocketFuel, std::nullopt, 1},
	{RecipeKind::PackagedIonizedFuel, Part::Packager, 2, RecipeKind::PackagedIonizedFuel, std::nullopt, 1},
	{RecipeKind::Water, Part::Packager, 1, RecipeKind::Water, std::nullopt, 0, true, true},
	{RecipeKind::CrudeOil, Part::Packager, 1, RecipeKind::CrudeOil, std::nullopt, 0, true, true},
	{RecipeKind::UnpackedResidue, Part::Packager, 1, RecipeKind::HeavyOilResidue, std::nullopt, 0, true, true},
	{RecipeKind::UnpackedFuel, Part::Packager, 1, RecipeKind::LiquidFuel, std::nullopt, 0, true, true},
	{RecipeKind::UnpackedBiofuel, Part::Packager, 1, RecipeKind::LiquidBiofuel, std::nullopt, 0, true, true},
	{RecipeKind::UnpackedTurboFuel, Part::Packager, 1, RecipeKind::TurboFuel, std::nullopt, 0, true, true},
	{RecipeKind::UnpackedAlumina, Part::Packager, 1, RecipeKind::AluminaSolution, std::nullopt, 0, true, true},
	{RecipeKind::UnpackedSulfuricAcid, Part::Packager, 1, RecipeKind::SulfuricAcid, std::nullopt, 0, true, true},
	{RecipeKind::UnpackedNitricAcid, Part::Packager, 1, RecipeKind::NitricAcid, std::nullopt, 0, true, true},
	{RecipeKind::UnpackedNitrogen, Part::Packager, 1, RecipeKind::NitrogenGas, std::nullopt, 0, true, true},
	{RecipeKind::UnpackedRocketFuel, Part::Packager, 1, RecipeKind::RocketFuel, std::nullopt, 0, true, true},
	{RecipeKind::UnpackedIonizedFuel, Part::Packager, 1, RecipeKind::IonizedFuel, std::nullopt, 0, true, true},
	{RecipeKind::PackagedTurboAmmo, Part::Manufacturer, 3, RecipeKind::TurboAmmo, std::nullopt},
	{RecipeKind::Biomass, Part::Constructor, 1, RecipeKind::Biomass, std::nullopt},
	{RecipeKind::WoodBiomass, Part::Constructor, 1, RecipeKind::Biomass, std::nullopt},
	{RecipeKind::MyceliaBiomass, Part::Constructor, 1, RecipeKind::Biomass, std::nullopt},
	{RecipeKind::ProteinBiomass, Part::Constructor, 1, RecipeKind::Biomass, std::nullopt},
	{RecipeKind::HogProtein, Part::Constructor, 1, RecipeKind::HogProtein, std::nullopt},
	{RecipeKind::SpitterProtein, Part::Constructor, 1, RecipeKind::HogProtein, std::nullopt},
	{RecipeKind::HatcherProtein, Part::Constructor, 1, RecipeKind::HogProtein, std::nullopt},
	{RecipeKind::StingerProtein, Part::Constructor, 1, RecipeKind::HogProtein, std::nullopt},
	{RecipeKind::AlienDnaCapsule, Part::Constructor, 1, RecipeKind::AlienDnaCapsule, std::nullopt},
	{RecipeKind::CompactedCoalPower, Part::CoalGenerator, 2, RecipeKind::CoalPower, std::nullopt, 1},
	{RecipeKind::PetroleumCokePower, Part::CoalGenerator, 2, RecipeKind::CoalPower, std::nullopt, 1},
	{RecipeKind::BiomassPower, Part::BiomassGenerator, 1, RecipeKind::BiomassPower, std::nullopt},
	{RecipeKind::SolidBiofuelPower, Part::BiomassGenerator, 1, RecipeKind::BiomassPower, std::nullopt},
	{RecipeKind::SmallStorage, Part::SmallStorage, 0, RecipeKind::SmallStorage, std::nullopt},
	{RecipeKind::LargeStorage, Part::LargeStorage, 0, RecipeKind::LargeStorage, std::nullopt},
};
static_assert(std::size(RecipeTable) == RecipeCount);

// 품목을 만드는 기본 레시피.
RecipeKind BaseOf(Product product)
{
	switch (product)
	{
	case Product::IronPlate: return RecipeKind::IronPlate;
	case Product::IronRod: return RecipeKind::IronRod;
	case Product::Screw: return RecipeKind::Screw;
	case Product::CopperSheet: return RecipeKind::CopperSheet;
	case Product::Wire: return RecipeKind::Wire;
	case Product::Cable: return RecipeKind::Cable;
	case Product::ReinforcedPlate: return RecipeKind::ReinforcedPlate;
	case Product::Rotor: return RecipeKind::Rotor;
	case Product::Quickwire: return RecipeKind::Quickwire;
	case Product::QuartzCrystal: return RecipeKind::QuartzCrystal;
	case Product::Silica: return RecipeKind::Silica;
	case Product::ModularFrame: return RecipeKind::ModularFrame;
	case Product::SteelBeam: return RecipeKind::SteelBeam;
	case Product::SteelPipe: return RecipeKind::SteelPipe;
	case Product::Stator: return RecipeKind::Stator;
	case Product::Motor: return RecipeKind::Motor;
	case Product::SmartPlating: return RecipeKind::SmartPlating;
	case Product::VersatileFramework: return RecipeKind::VersatileFramework;
	case Product::AutomatedWiring: return RecipeKind::AutomatedWiring;
	case Product::EncasedBeam: return RecipeKind::EncasedBeam;
	case Product::CircuitBoard: return RecipeKind::CircuitBoard;
	case Product::AiLimiter: return RecipeKind::AiLimiter;
	case Product::HeavyFrame: return RecipeKind::HeavyFrame;
	case Product::Computer: return RecipeKind::Computer;
	case Product::ModularEngine: return RecipeKind::ModularEngine;
	case Product::AdaptiveControlUnit: return RecipeKind::AdaptiveControlUnit;
	case Product::AssemblyDirector: return RecipeKind::AssemblyDirector;
	case Product::MagneticFieldGenerator: return RecipeKind::MagneticFieldGenerator;
	case Product::ThermalRocket: return RecipeKind::ThermalRocket;
	case Product::ElectromagneticControlRod: return RecipeKind::ElectromagneticControlRod;
	case Product::HighSpeedConnector: return RecipeKind::HighSpeedConnector;
	case Product::Supercomputer: return RecipeKind::Supercomputer;
	case Product::RadioControlUnit: return RecipeKind::RadioControlUnit;
	case Product::TurboMotor: return RecipeKind::TurboMotor;
	case Product::CopperPowder: return RecipeKind::CopperPowder;
	case Product::AluminumIngot: return RecipeKind::AluminumIngot;
	case Product::AluminumCasing: return RecipeKind::AluminumCasing;
	case Product::AlcladSheet: return RecipeKind::AlcladSheet;
	case Product::HeatSink: return RecipeKind::HeatSink;
	case Product::EmptyCanister: return RecipeKind::EmptyCanister;
	case Product::EmptyTank: return RecipeKind::EmptyTank;
	case Product::BlackPowder: return RecipeKind::BlackPowder;
	case Product::CrystalOscillator: return RecipeKind::CrystalOscillator;
	case Product::PressureCube: return RecipeKind::PressureCube;
	case Product::ReanimatedSam: return RecipeKind::ReanimatedSam;
	case Product::SamFluctuator: return RecipeKind::SamFluctuator;
	case Product::FicsiteTrigon: return RecipeKind::FicsiteTrigon;
	case Product::SingularityCell: return RecipeKind::SingularityCell;
	case Product::BallisticWarpDrive: return RecipeKind::BallisticWarpDrive;
	case Product::UraniumRod: return RecipeKind::UraniumRod;
	case Product::PlutoniumCell: return RecipeKind::PlutoniumCell;
	case Product::PlutoniumRod: return RecipeKind::PlutoniumRod;
	case Product::NuclearPasta: return RecipeKind::NuclearPasta;
	case Product::BiochemicalSculptor: return RecipeKind::BiochemicalSculptor;
	case Product::FusedFrame: return RecipeKind::FusedFrame;
	case Product::CoolingSystem: return RecipeKind::CoolingSystem;
	case Product::Rubber: return RecipeKind::Rubber;
	case Product::Plastic: return RecipeKind::Plastic;
	case Product::AluminumScrap: return RecipeKind::AluminumScrap;
	case Product::Battery: return RecipeKind::Battery;
	case Product::UraniumCell: return RecipeKind::UraniumCell;
	case Product::NonFissileUranium: return RecipeKind::NonFissileUranium;
	case Product::SuperpositionOscillator: return RecipeKind::SuperpositionOscillator;
	case Product::NeuralProcessor: return RecipeKind::NeuralProcessor;
	case Product::AiExpansionServer: return RecipeKind::AiExpansionServer;
	case Product::Diamond: return RecipeKind::Diamond;
	case Product::DarkMatterCrystal: return RecipeKind::DarkMatterCrystal;
	case Product::PlutoniumPellet: return RecipeKind::PlutoniumPellet;
	case Product::CoalPower: return RecipeKind::CoalPower;
	case Product::FuelPower: return RecipeKind::FuelPower;
	case Product::NuclearPower: return RecipeKind::NuclearPower;
	case Product::PetroleumCoke: return RecipeKind::PetroleumCoke;
	case Product::PolymerResin: return RecipeKind::PolymerResin;
	case Product::SmokelessPowder: return RecipeKind::SmokelessPowder;
	case Product::TurboAmmo: return RecipeKind::TurboAmmo;
	case Product::PowerShard: return RecipeKind::PowerShard;
	case Product::AlienPowerMatrix: return RecipeKind::AlienPowerMatrix;
	case Product::FicsoniumRod: return RecipeKind::FicsoniumRod;
	case Product::CompactedCoal: return RecipeKind::CompactedCoal;
	case Product::Fabric: return RecipeKind::Fabric;
	case Product::RifleAmmo: return RecipeKind::RifleAmmo;
	case Product::HomingAmmo: return RecipeKind::HomingAmmo;
	case Product::StunRebar: return RecipeKind::StunRebar;
	case Product::ShatterRebar: return RecipeKind::ShatterRebar;
	case Product::Nobelisk: return RecipeKind::Nobelisk;
	case Product::GasNobelisk: return RecipeKind::GasNobelisk;
	case Product::PulseNobelisk: return RecipeKind::PulseNobelisk;
	case Product::ClusterNobelisk: return RecipeKind::ClusterNobelisk;
	case Product::GasFilter: return RecipeKind::GasFilter;
	case Product::HazmatFilter: return RecipeKind::HazmatFilter;
	case Product::ExplosiveRebar: return RecipeKind::ExplosiveRebar;
	case Product::NukeNobelisk: return RecipeKind::NukeNobelisk;
	case Product::SolidBiofuel: return RecipeKind::SolidBiofuel;
	case Product::IronRebar: return RecipeKind::IronRebar;
	case Product::TimeCrystal: return RecipeKind::TimeCrystal;
	case Product::FicsiteIngot: return RecipeKind::FicsiteIngot;
	case Product::IronIngot: return RecipeKind::IronIngot;
	case Product::CopperIngot: return RecipeKind::CopperIngot;
	case Product::SteelIngot: return RecipeKind::SteelIngot;
	case Product::CateriumIngot: return RecipeKind::CateriumIngot;
	case Product::IronOre: return RecipeKind::IronOre;
	case Product::CopperOre: return RecipeKind::CopperOre;
	case Product::CateriumOre: return RecipeKind::CateriumOre;
	case Product::Coal: return RecipeKind::Coal;
	case Product::Limestone: return RecipeKind::Limestone;
	case Product::RawQuartz: return RecipeKind::RawQuartz;
	case Product::Sulfur: return RecipeKind::Sulfur;
	case Product::Bauxite: return RecipeKind::Bauxite;
	case Product::UraniumOre: return RecipeKind::UraniumOre;
	case Product::PortableMiner: return RecipeKind::PortableMiner;
	case Product::Ficsonium: return RecipeKind::Ficsonium;
	case Product::LiquidFuel: return RecipeKind::LiquidFuel;
	case Product::HeavyOilResidue: return RecipeKind::HeavyOilResidue;
	case Product::AluminaSolution: return RecipeKind::AluminaSolution;
	case Product::SulfuricAcid: return RecipeKind::SulfuricAcid;
	case Product::NitricAcid: return RecipeKind::NitricAcid;
	case Product::LiquidBiofuel: return RecipeKind::LiquidBiofuel;
	case Product::TurboFuel: return RecipeKind::TurboFuel;
	case Product::RocketFuel: return RecipeKind::RocketFuel;
	case Product::IonizedFuel: return RecipeKind::IonizedFuel;
	case Product::DarkMatterResidue: return RecipeKind::DarkMatterResidue;
	case Product::PhotonicMatter: return RecipeKind::PhotonicMatter;
	case Product::NitrogenGas: return RecipeKind::NitrogenGas;
	case Product::PackagedWater: return RecipeKind::PackagedWater;
	case Product::PackagedOil: return RecipeKind::PackagedOil;
	case Product::PackagedResidue: return RecipeKind::PackagedResidue;
	case Product::PackagedFuel: return RecipeKind::PackagedFuel;
	case Product::PackagedBiofuel: return RecipeKind::PackagedBiofuel;
	case Product::PackagedTurboFuel: return RecipeKind::PackagedTurboFuel;
	case Product::PackagedAlumina: return RecipeKind::PackagedAlumina;
	case Product::PackagedSulfuricAcid: return RecipeKind::PackagedSulfuricAcid;
	case Product::PackagedNitricAcid: return RecipeKind::PackagedNitricAcid;
	case Product::PackagedNitrogen: return RecipeKind::PackagedNitrogen;
	case Product::PackagedRocketFuel: return RecipeKind::PackagedRocketFuel;
	case Product::PackagedIonizedFuel: return RecipeKind::PackagedIonizedFuel;
	case Product::Water: return RecipeKind::Water;
	case Product::CrudeOil: return RecipeKind::CrudeOil;
	case Product::Biomass: return RecipeKind::Biomass;
	case Product::AlienProtein: return RecipeKind::HogProtein;
	case Product::AlienDnaCapsule: return RecipeKind::AlienDnaCapsule;
	case Product::BiomassPower: return RecipeKind::BiomassPower;
	case Product::SmallStorage: return RecipeKind::SmallStorage;
	case Product::LargeStorage: return RecipeKind::LargeStorage;
	default: return RecipeKind::Concrete;
	}
}

RecipeKind Picked(RecipeKind base, const std::vector<RecipeKind>& picks)
{
	const auto found = std::find_if(picks.begin(), picks.end(), [&](RecipeKind pick) { return FactsOf(pick).Base == base; });
	return found != picks.end() ? *found : base;
}

std::vector<RecipeKind> ChainOf(RecipeKind last, const std::vector<RecipeKind>& picks)
{
	std::vector<RecipeKind> chain = {last};
	while (const std::optional<RecipeKind> before = FactsOf(chain.front()).Before)
	{
		chain.insert(chain.begin(), Picked(*before, picks));
	}
	return chain;
}

// 기본 레시피의 부품은 늘 함께 만든다.
bool AlwaysMakesParts(RecipeKind recipe) { return recipe == RecipeKind::ReinforcedPlate || recipe == RecipeKind::Rotor || recipe == RecipeKind::ModularFrame; }

void AddAssembled(Production& production, RecipeKind recipe, const std::vector<RecipeKind>& picks)
{
	const PartMakers parts = *PartsOf(recipe);
	const bool isAssembled = PartsOf(parts.Front).has_value();
	const RecipeKind front = Picked(parts.Front, picks);
	if (isAssembled)
	{
		// 부품을 만들 수 없는 레시피는 앞 조립에 쓸 수 없다.
		AddAssembled(production, PartsOf(front) ? front : parts.Front, picks);
	}
	else
	{
		production.Lanes.push_back(ChainOf(front, picks));
	}
	production.Lanes.push_back(ChainOf(Picked(parts.Side, picks), picks));
	production.Assemblies.push_back(recipe);
}

bool Contains(const std::vector<RecipeKind>& recipes, RecipeKind recipe) { return std::find(recipes.begin(), recipes.end(), recipe) != recipes.end(); }
}

const RecipeFacts& FactsOf(RecipeKind recipe) { return RecipeTable[static_cast<std::size_t>(recipe)]; }

bool MakesFluid(Product product) { return FactsOf(RecipeOf({product})).MakesFluid; }

bool Generates(Part machine) { return machine == Part::CoalGenerator || machine == Part::FuelGenerator || machine == Part::NuclearGenerator || machine == Part::BiomassGenerator; }

bool IsAlternate(RecipeKind recipe) { return FactsOf(recipe).Base != recipe; }

Production ProductionOf(const Request& request)
{
	const RecipeKind last = Picked(BaseOf(request.Item), request.Recipes);
	if (request.MakesParts && request.Item == Product::BiomassPower)
	{
		Production production{{std::vector<RecipeKind>{last}}, {}, {Picked(RecipeKind::Biomass, request.Recipes)}};
		if (last == RecipeKind::SolidBiofuelPower)
		{
			production.Fuel.push_back(RecipeKind::SolidBiofuel);
		}
		return production;
	}
	if (!AlwaysMakesParts(last) && !(request.MakesParts && PartsOf(last)))
	{
		return {{ChainOf(last, request.Recipes)}, {}, {}};
	}
	// 조립기로 모으는 레인에는 정제소와 혼합기의 자리가 없다.
	std::vector<RecipeKind> dry = request.Recipes;
	std::erase_if(dry, [](RecipeKind pick) { return FactsOf(pick).Fluids > 0; });
	Production production;
	AddAssembled(production, last, dry);
	return production;
}

bool CanChooseParts(const Request& request)
{
	const RecipeKind last = Picked(BaseOf(request.Item), request.Recipes);
	return request.Item == Product::BiomassPower || (PartsOf(last) && !AlwaysMakesParts(last));
}

std::vector<RecipeKind> RecipesIn(const Production& production)
{
	std::vector<RecipeKind> recipes = production.Fuel;
	for (const std::vector<RecipeKind>& lane : production.Lanes)
	{
		recipes.insert(recipes.end(), lane.begin(), lane.end());
	}
	recipes.insert(recipes.end(), production.Assemblies.begin(), production.Assemblies.end());
	return recipes;
}

std::optional<PartMakers> PartsOf(RecipeKind recipe)
{
	switch (recipe)
	{
	case RecipeKind::ReinforcedPlate:
	case RecipeKind::BoltedPlate: return PartMakers{RecipeKind::IronPlate, RecipeKind::Screw};
	case RecipeKind::StitchedPlate: return PartMakers{RecipeKind::IronPlate, RecipeKind::Wire};
	case RecipeKind::Rotor: return PartMakers{RecipeKind::IronRod, RecipeKind::Screw};
	case RecipeKind::CopperRotor: return PartMakers{RecipeKind::CopperSheet, RecipeKind::Screw};
	case RecipeKind::SteelRotor:
	case RecipeKind::Stator: return PartMakers{RecipeKind::SteelPipe, RecipeKind::Wire};
	case RecipeKind::QuickwireStator: return PartMakers{RecipeKind::SteelPipe, RecipeKind::Quickwire};
	case RecipeKind::ModularFrame: return PartMakers{RecipeKind::ReinforcedPlate, RecipeKind::IronRod};
	case RecipeKind::BoltedFrame: return PartMakers{RecipeKind::ReinforcedPlate, RecipeKind::Screw};
	case RecipeKind::SteeledFrame: return PartMakers{RecipeKind::ReinforcedPlate, RecipeKind::SteelPipe};
	case RecipeKind::EncasedBeam: return PartMakers{RecipeKind::SteelBeam, RecipeKind::Concrete};
	case RecipeKind::EncasedPipe: return PartMakers{RecipeKind::SteelPipe, RecipeKind::Concrete};
	case RecipeKind::AiLimiter: return PartMakers{RecipeKind::CopperSheet, RecipeKind::Quickwire};
	case RecipeKind::AutomatedWiring: return PartMakers{RecipeKind::Stator, RecipeKind::Cable};
	default: return std::nullopt;
	}
}

bool SharesInlets(const Production& production)
{
	const RecipeKind first = production.Lanes.front().front();
	return FactsOf(first).OutsideInputs == 1 && std::all_of(production.Lanes.begin(), production.Lanes.end(), [&](const std::vector<RecipeKind>& lane) { return lane.front() == first; });
}

bool IsFluid(const RawFlow& raw) { return static_cast<int>(raw.Input) >= FactsOf(raw.Recipe).OutsideInputs - FactsOf(raw.Recipe).Fluids; }

std::vector<RawInlet> InletsOf(const Production& production)
{
	if (!production.Fuel.empty())
	{
		return {{production.Fuel.front(), 0}};
	}
	std::vector<RawInlet> inlets;
	for (std::size_t lane = 0; lane < (SharesInlets(production) ? 1 : production.Lanes.size()); ++lane)
	{
		const RecipeKind first = production.Lanes[lane].front();
		for (std::size_t input = 0; input < static_cast<std::size_t>(FactsOf(first).OutsideInputs); ++input)
		{
			inlets.push_back({first, input});
		}
	}
	return inlets;
}

std::array<RecipeKind, 2> IngredientsOf(const Production& production, std::size_t assembly)
{
	return {assembly == 0 ? production.Lanes.front().back() : production.Assemblies[assembly - 1], production.Lanes[assembly + 1].back()};
}

RecipeKind RecipeOf(const Request& request) { return RecipesIn(ProductionOf(request)).back(); }

Request WithRecipe(Request request, RecipeKind recipe)
{
	std::erase_if(request.Recipes, [&](RecipeKind pick) { return FactsOf(pick).Base == FactsOf(recipe).Base; });
	if (IsAlternate(recipe))
	{
		request.Recipes.push_back(recipe);
	}
	return request;
}

void DropLockedRecipes(Request& request, const Catalog& catalog)
{
	std::erase_if(request.Recipes, [&](RecipeKind pick) { return !catalog.Recipes[static_cast<std::size_t>(pick)]; });
}

std::vector<RecipeStep> RecipeStepsOf(const Request& request, const Catalog& catalog)
{
	const auto usedBy = [&](const Request& one) { return BuildsInside(one) ? FlowRecipesOf(one, one.InsideSteps, catalog) : RecipesIn(ProductionOf(one)); };
	std::vector<RecipeStep> steps;
	for (const RecipeKind chosen : usedBy(request))
	{
		if (std::any_of(steps.begin(), steps.end(), [&](const RecipeStep& step) { return step.Chosen == chosen; }))
		{
			continue;
		}
		RecipeStep step{chosen, {FactsOf(chosen).Base}};
		for (const RecipeFacts& facts : RecipeTable)
		{
			if (facts.Base != FactsOf(chosen).Base || !IsAlternate(facts.Kind) || !Contains(usedBy(WithRecipe(request, facts.Kind)), facts.Kind))
			{
				continue;
			}
			if (catalog.Recipes[static_cast<std::size_t>(facts.Kind)])
			{
				step.Choices.push_back(facts.Kind);
			}
			else
			{
				++step.Locked;
			}
		}
		steps.push_back(std::move(step));
	}
	return steps;
}
}
