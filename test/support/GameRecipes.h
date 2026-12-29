#pragma once

#include "PlanChecks.h"

#include <map>
#include <string>

// 게임 자료의 레시피와 재료. 유체는 m³ 이고 벨트로 받는 재료가 앞에 온다.
namespace PlanChecks
{
struct GameItem
{
	const char* Name;
	double Amount;
	bool Fluid;
};

struct GameRecipe
{
	RecipeKind Kind;
	double Seconds;
	std::vector<GameItem> In;
	std::vector<GameItem> Out;
};

inline const std::vector<GameRecipe>& GameRecipes()
{
	static const std::vector<GameRecipe> recipes{
		{RecipeKind::IronIngot, 2.0, {{"OreIron", 1.0, false}}, {{"IronIngot", 1.0, false}}},
		{RecipeKind::IronPlate, 6.0, {{"IronIngot", 3.0, false}}, {{"IronPlate", 2.0, false}}},
		{RecipeKind::IronRod, 4.0, {{"IronIngot", 1.0, false}}, {{"IronRod", 1.0, false}}},
		{RecipeKind::Screw, 6.0, {{"IronRod", 1.0, false}}, {{"IronScrew", 4.0, false}}},
		{RecipeKind::CopperIngot, 2.0, {{"OreCopper", 1.0, false}}, {{"CopperIngot", 1.0, false}}},
		{RecipeKind::CopperSheet, 6.0, {{"CopperIngot", 2.0, false}}, {{"CopperSheet", 1.0, false}}},
		{RecipeKind::Wire, 4.0, {{"CopperIngot", 1.0, false}}, {{"Wire", 2.0, false}}},
		{RecipeKind::Cable, 2.0, {{"Wire", 2.0, false}}, {{"Cable", 1.0, false}}},
		{RecipeKind::Concrete, 4.0, {{"Stone", 3.0, false}}, {{"Cement", 1.0, false}}},
		{RecipeKind::ReinforcedPlate, 12.0, {{"IronPlate", 6.0, false}, {"IronScrew", 12.0, false}}, {{"IronPlateReinforced", 1.0, false}}},
		{RecipeKind::Rotor, 15.0, {{"IronRod", 5.0, false}, {"IronScrew", 25.0, false}}, {{"Rotor", 1.0, false}}},
		{RecipeKind::CateriumIngot, 4.0, {{"OreGold", 3.0, false}}, {{"GoldIngot", 1.0, false}}},
		{RecipeKind::Quickwire, 5.0, {{"GoldIngot", 1.0, false}}, {{"HighSpeedWire", 5.0, false}}},
		{RecipeKind::QuartzCrystal, 8.0, {{"RawQuartz", 5.0, false}}, {{"QuartzCrystal", 3.0, false}}},
		{RecipeKind::Silica, 8.0, {{"RawQuartz", 3.0, false}}, {{"Silica", 5.0, false}}},
		{RecipeKind::ModularFrame, 60.0, {{"IronPlateReinforced", 3.0, false}, {"IronRod", 12.0, false}}, {{"ModularFrame", 2.0, false}}},
		{RecipeKind::SteelIngot, 4.0, {{"OreIron", 3.0, false}, {"Coal", 3.0, false}}, {{"SteelIngot", 3.0, false}}},
		{RecipeKind::SteelBeam, 4.0, {{"SteelIngot", 4.0, false}}, {{"SteelPlate", 1.0, false}}},
		{RecipeKind::SteelPipe, 6.0, {{"SteelIngot", 3.0, false}}, {{"SteelPipe", 2.0, false}}},
		{RecipeKind::Stator, 12.0, {{"SteelPipe", 3.0, false}, {"Wire", 8.0, false}}, {{"Stator", 1.0, false}}},
		{RecipeKind::Motor, 12.0, {{"Rotor", 2.0, false}, {"Stator", 2.0, false}}, {{"Motor", 1.0, false}}},
		{RecipeKind::SmartPlating, 30.0, {{"IronPlateReinforced", 1.0, false}, {"Rotor", 1.0, false}}, {{"SpaceElevatorPart_1", 1.0, false}}},
		{RecipeKind::VersatileFramework, 24.0, {{"ModularFrame", 1.0, false}, {"SteelPlate", 12.0, false}}, {{"SpaceElevatorPart_2", 2.0, false}}},
		{RecipeKind::AutomatedWiring, 24.0, {{"Stator", 1.0, false}, {"Cable", 20.0, false}}, {{"SpaceElevatorPart_3", 1.0, false}}},
		{RecipeKind::EncasedBeam, 10.0, {{"SteelPlate", 3.0, false}, {"Cement", 6.0, false}}, {{"SteelPlateReinforced", 1.0, false}}},
		{RecipeKind::CircuitBoard, 8.0, {{"CopperSheet", 2.0, false}, {"Plastic", 4.0, false}}, {{"CircuitBoard", 1.0, false}}},
		{RecipeKind::AiLimiter, 12.0, {{"CopperSheet", 5.0, false}, {"HighSpeedWire", 20.0, false}}, {{"CircuitBoardHighSpeed", 1.0, false}}},
		{RecipeKind::IronAlloyIngot, 12.0, {{"OreIron", 8.0, false}, {"OreCopper", 2.0, false}}, {{"IronIngot", 15.0, false}}},
		{RecipeKind::BasicIronIngot, 12.0, {{"OreIron", 5.0, false}, {"Stone", 8.0, false}}, {{"IronIngot", 10.0, false}}},
		{RecipeKind::CoatedIronPlate, 8.0, {{"IronIngot", 5.0, false}, {"Plastic", 1.0, false}}, {{"IronPlate", 10.0, false}}},
		{RecipeKind::SteelCastPlate, 4.0, {{"IronIngot", 1.0, false}, {"SteelIngot", 1.0, false}}, {{"IronPlate", 3.0, false}}},
		{RecipeKind::SteelRod, 5.0, {{"SteelIngot", 1.0, false}}, {{"IronRod", 4.0, false}}},
		{RecipeKind::AluminumRod, 8.0, {{"AluminumIngot", 1.0, false}}, {{"IronRod", 7.0, false}}},
		{RecipeKind::CastScrew, 24.0, {{"IronIngot", 5.0, false}}, {{"IronScrew", 20.0, false}}},
		{RecipeKind::SteelScrew, 12.0, {{"SteelPlate", 1.0, false}}, {{"IronScrew", 52.0, false}}},
		{RecipeKind::CopperAlloyIngot, 6.0, {{"OreCopper", 5.0, false}, {"OreIron", 5.0, false}}, {{"CopperIngot", 10.0, false}}},
		{RecipeKind::TemperedCopperIngot, 12.0, {{"OreCopper", 5.0, false}, {"PetroleumCoke", 8.0, false}}, {{"CopperIngot", 12.0, false}}},
		{RecipeKind::IronWire, 24.0, {{"IronIngot", 5.0, false}}, {{"Wire", 9.0, false}}},
		{RecipeKind::CateriumWire, 4.0, {{"GoldIngot", 1.0, false}}, {{"Wire", 8.0, false}}},
		{RecipeKind::FusedWire, 20.0, {{"CopperIngot", 4.0, false}, {"GoldIngot", 1.0, false}}, {{"Wire", 30.0, false}}},
		{RecipeKind::InsulatedCable, 12.0, {{"Wire", 9.0, false}, {"Rubber", 6.0, false}}, {{"Cable", 20.0, false}}},
		{RecipeKind::QuickwireCable, 24.0, {{"HighSpeedWire", 3.0, false}, {"Rubber", 2.0, false}}, {{"Cable", 11.0, false}}},
		{RecipeKind::FineConcrete, 12.0, {{"Silica", 3.0, false}, {"Stone", 12.0, false}}, {{"Cement", 10.0, false}}},
		{RecipeKind::RubberConcrete, 6.0, {{"Stone", 10.0, false}, {"Rubber", 2.0, false}}, {{"Cement", 9.0, false}}},
		{RecipeKind::AdheredPlate, 16.0, {{"IronPlate", 3.0, false}, {"Rubber", 1.0, false}}, {{"IronPlateReinforced", 1.0, false}}},
		{RecipeKind::BoltedPlate, 12.0, {{"IronPlate", 18.0, false}, {"IronScrew", 50.0, false}}, {{"IronPlateReinforced", 3.0, false}}},
		{RecipeKind::StitchedPlate, 32.0, {{"IronPlate", 10.0, false}, {"Wire", 20.0, false}}, {{"IronPlateReinforced", 3.0, false}}},
		{RecipeKind::CopperRotor, 16.0, {{"CopperSheet", 6.0, false}, {"IronScrew", 52.0, false}}, {{"Rotor", 3.0, false}}},
		{RecipeKind::SteelRotor, 12.0, {{"SteelPipe", 2.0, false}, {"Wire", 6.0, false}}, {{"Rotor", 1.0, false}}},
		{RecipeKind::BoltedFrame, 24.0, {{"IronPlateReinforced", 3.0, false}, {"IronScrew", 56.0, false}}, {{"ModularFrame", 2.0, false}}},
		{RecipeKind::SteeledFrame, 60.0, {{"IronPlateReinforced", 2.0, false}, {"SteelPipe", 10.0, false}}, {{"ModularFrame", 3.0, false}}},
		{RecipeKind::TemperedCateriumIngot, 8.0, {{"OreGold", 6.0, false}, {"PetroleumCoke", 2.0, false}}, {{"GoldIngot", 3.0, false}}},
		{RecipeKind::FusedQuickwire, 8.0, {{"GoldIngot", 1.0, false}, {"CopperIngot", 5.0, false}}, {{"HighSpeedWire", 12.0, false}}},
		{RecipeKind::FusedQuartzCrystal, 20.0, {{"RawQuartz", 25.0, false}, {"Coal", 12.0, false}}, {{"QuartzCrystal", 18.0, false}}},
		{RecipeKind::CheapSilica, 8.0, {{"RawQuartz", 3.0, false}, {"Stone", 5.0, false}}, {{"Silica", 7.0, false}}},
		{RecipeKind::CokeSteelIngot, 12.0, {{"OreIron", 15.0, false}, {"PetroleumCoke", 15.0, false}}, {{"SteelIngot", 20.0, false}}},
		{RecipeKind::SolidSteelIngot, 3.0, {{"IronIngot", 2.0, false}, {"Coal", 2.0, false}}, {{"SteelIngot", 3.0, false}}},
		{RecipeKind::CompactedSteelIngot, 24.0, {{"OreIron", 2.0, false}, {"CompactedCoal", 1.0, false}}, {{"SteelIngot", 4.0, false}}},
		{RecipeKind::MoldedBeam, 12.0, {{"SteelIngot", 24.0, false}, {"Cement", 16.0, false}}, {{"SteelPlate", 9.0, false}}},
		{RecipeKind::AluminumBeam, 8.0, {{"AluminumIngot", 3.0, false}}, {{"SteelPlate", 3.0, false}}},
		{RecipeKind::IronPipe, 12.0, {{"IronIngot", 20.0, false}}, {{"SteelPipe", 5.0, false}}},
		{RecipeKind::MoldedPipe, 6.0, {{"SteelIngot", 5.0, false}, {"Cement", 3.0, false}}, {{"SteelPipe", 5.0, false}}},
		{RecipeKind::QuickwireStator, 15.0, {{"SteelPipe", 4.0, false}, {"HighSpeedWire", 15.0, false}}, {{"Stator", 2.0, false}}},
		{RecipeKind::ElectricMotor, 16.0, {{"ElectromagneticControlRod", 1.0, false}, {"Rotor", 2.0, false}}, {{"Motor", 2.0, false}}},
		{RecipeKind::EncasedPipe, 15.0, {{"SteelPipe", 6.0, false}, {"Cement", 5.0, false}}, {{"SteelPlateReinforced", 1.0, false}}},
		{RecipeKind::ElectrodeCircuitBoard, 12.0, {{"Rubber", 4.0, false}, {"PetroleumCoke", 8.0, false}}, {{"CircuitBoard", 1.0, false}}},
		{RecipeKind::SiliconCircuitBoard, 24.0, {{"CopperSheet", 11.0, false}, {"Silica", 11.0, false}}, {{"CircuitBoard", 5.0, false}}},
		{RecipeKind::CateriumCircuitBoard, 48.0, {{"Plastic", 10.0, false}, {"HighSpeedWire", 30.0, false}}, {{"CircuitBoard", 7.0, false}}},
		{RecipeKind::PlasticAiLimiter, 15.0, {{"HighSpeedWire", 30.0, false}, {"Plastic", 7.0, false}}, {{"CircuitBoardHighSpeed", 2.0, false}}},
		{RecipeKind::HeavyFrame, 30.0, {{"ModularFrame", 5.0, false}, {"SteelPipe", 20.0, false}, {"SteelPlateReinforced", 5.0, false}, {"IronScrew", 120.0, false}}, {{"ModularFrameHeavy", 1.0, false}}},
		{RecipeKind::Computer, 24.0, {{"CircuitBoard", 4.0, false}, {"Cable", 8.0, false}, {"Plastic", 16.0, false}}, {{"Computer", 1.0, false}}},
		{RecipeKind::ModularEngine, 60.0, {{"Motor", 2.0, false}, {"Rubber", 15.0, false}, {"SpaceElevatorPart_1", 2.0, false}}, {{"SpaceElevatorPart_4", 1.0, false}}},
		{RecipeKind::AdaptiveControlUnit, 60.0, {{"SpaceElevatorPart_3", 5.0, false}, {"CircuitBoard", 5.0, false}, {"ModularFrameHeavy", 1.0, false}, {"Computer", 2.0, false}}, {{"SpaceElevatorPart_5", 1.0, false}}},
		{RecipeKind::CateriumComputer, 16.0, {{"CircuitBoard", 4.0, false}, {"HighSpeedWire", 14.0, false}, {"Rubber", 6.0, false}}, {{"Computer", 1.0, false}}},
		{RecipeKind::EncasedHeavyFrame, 64.0, {{"ModularFrame", 8.0, false}, {"SteelPlateReinforced", 10.0, false}, {"SteelPipe", 36.0, false}, {"Cement", 22.0, false}}, {{"ModularFrameHeavy", 3.0, false}}},
		{RecipeKind::FlexibleHeavyFrame, 16.0, {{"ModularFrame", 5.0, false}, {"SteelPlateReinforced", 3.0, false}, {"Rubber", 20.0, false}, {"IronScrew", 104.0, false}}, {{"ModularFrameHeavy", 1.0, false}}},
		{RecipeKind::RigorMotor, 48.0, {{"Rotor", 3.0, false}, {"Stator", 3.0, false}, {"CrystalOscillator", 1.0, false}}, {{"Motor", 6.0, false}}},
		{RecipeKind::PlasticSmartPlating, 24.0, {{"IronPlateReinforced", 1.0, false}, {"Rotor", 1.0, false}, {"Plastic", 3.0, false}}, {{"SpaceElevatorPart_1", 2.0, false}}},
		{RecipeKind::HighSpeedWiring, 32.0, {{"Stator", 2.0, false}, {"Wire", 40.0, false}, {"HighSpeedConnector", 1.0, false}}, {{"SpaceElevatorPart_3", 4.0, false}}},
		{RecipeKind::FlexibleFramework, 16.0, {{"ModularFrame", 1.0, false}, {"SteelPlate", 6.0, false}, {"Rubber", 8.0, false}}, {{"SpaceElevatorPart_2", 2.0, false}}},
		{RecipeKind::AssemblyDirector, 80.0, {{"SpaceElevatorPart_5", 2.0, false}, {"ComputerSuper", 1.0, false}}, {{"SpaceElevatorPart_7", 1.0, false}}},
		{RecipeKind::MagneticFieldGenerator, 120.0, {{"SpaceElevatorPart_2", 5.0, false}, {"ElectromagneticControlRod", 2.0, false}}, {{"SpaceElevatorPart_6", 2.0, false}}},
		{RecipeKind::ThermalRocket, 120.0, {{"SpaceElevatorPart_4", 5.0, false}, {"MotorLightweight", 2.0, false}, {"CoolingSystem", 6.0, false}, {"ModularFrameFused", 2.0, false}}, {{"SpaceElevatorPart_8", 2.0, false}}},
		{RecipeKind::ElectromagneticControlRod, 30.0, {{"Stator", 3.0, false}, {"CircuitBoardHighSpeed", 2.0, false}}, {{"ElectromagneticControlRod", 2.0, false}}},
		{RecipeKind::HighSpeedConnector, 16.0, {{"HighSpeedWire", 56.0, false}, {"Cable", 10.0, false}, {"CircuitBoard", 1.0, false}}, {{"HighSpeedConnector", 1.0, false}}},
		{RecipeKind::Supercomputer, 32.0, {{"Computer", 4.0, false}, {"CircuitBoardHighSpeed", 2.0, false}, {"HighSpeedConnector", 3.0, false}, {"Plastic", 28.0, false}}, {{"ComputerSuper", 1.0, false}}},
		{RecipeKind::RadioControlUnit, 48.0, {{"AluminumCasing", 32.0, false}, {"CrystalOscillator", 1.0, false}, {"Computer", 2.0, false}}, {{"ModularFrameLightweight", 2.0, false}}},
		{RecipeKind::TurboMotor, 32.0, {{"CoolingSystem", 4.0, false}, {"ModularFrameLightweight", 2.0, false}, {"Motor", 4.0, false}, {"Rubber", 24.0, false}}, {{"MotorLightweight", 1.0, false}}},
		{RecipeKind::ElectromagneticConnectionRod, 15.0, {{"Stator", 2.0, false}, {"HighSpeedConnector", 1.0, false}}, {{"ElectromagneticControlRod", 2.0, false}}},
		{RecipeKind::SiliconConnector, 40.0, {{"HighSpeedWire", 60.0, false}, {"Silica", 25.0, false}, {"CircuitBoard", 2.0, false}}, {{"HighSpeedConnector", 2.0, false}}},
		{RecipeKind::SuperStateComputer, 25.0, {{"Computer", 3.0, false}, {"ElectromagneticControlRod", 1.0, false}, {"Battery", 10.0, false}, {"Wire", 25.0, false}}, {{"ComputerSuper", 1.0, false}}},
		{RecipeKind::OverclockedSupercomputer, 20.0, {{"ModularFrameLightweight", 2.0, false}, {"CoolingSystem", 2.0, false}}, {{"ComputerSuper", 1.0, false}}},
		{RecipeKind::RadioConnectionUnit, 16.0, {{"AluminumPlateReinforced", 4.0, false}, {"HighSpeedConnector", 2.0, false}, {"QuartzCrystal", 12.0, false}}, {{"ModularFrameLightweight", 1.0, false}}},
		{RecipeKind::RadioControlSystem, 40.0, {{"CrystalOscillator", 1.0, false}, {"CircuitBoard", 10.0, false}, {"AluminumCasing", 60.0, false}, {"Rubber", 30.0, false}}, {{"ModularFrameLightweight", 3.0, false}}},
		{RecipeKind::ElectricTurboMotor, 64.0, {{"Motor", 7.0, false}, {"ModularFrameLightweight", 9.0, false}, {"ElectromagneticControlRod", 5.0, false}, {"Rotor", 7.0, false}}, {{"MotorLightweight", 3.0, false}}},
		{RecipeKind::PressureTurboMotor, 32.0, {{"Motor", 4.0, false}, {"PressureConversionCube", 1.0, false}, {"PackagedNitrogenGas", 24.0, false}, {"Stator", 8.0, false}}, {{"MotorLightweight", 2.0, false}}},
		{RecipeKind::CopperPowder, 6.0, {{"CopperIngot", 30.0, false}}, {{"CopperDust", 5.0, false}}},
		{RecipeKind::AluminumIngot, 4.0, {{"AluminumScrap", 6.0, false}, {"Silica", 5.0, false}}, {{"AluminumIngot", 4.0, false}}},
		{RecipeKind::AluminumCasing, 2.0, {{"AluminumIngot", 3.0, false}}, {{"AluminumCasing", 2.0, false}}},
		{RecipeKind::AlcladSheet, 6.0, {{"AluminumIngot", 3.0, false}, {"CopperIngot", 1.0, false}}, {{"AluminumPlate", 3.0, false}}},
		{RecipeKind::HeatSink, 8.0, {{"AluminumPlate", 5.0, false}, {"CopperSheet", 3.0, false}}, {{"AluminumPlateReinforced", 1.0, false}}},
		{RecipeKind::EmptyCanister, 4.0, {{"Plastic", 2.0, false}}, {{"FluidCanister", 4.0, false}}},
		{RecipeKind::EmptyTank, 1.0, {{"AluminumIngot", 1.0, false}}, {{"GasTank", 1.0, false}}},
		{RecipeKind::BlackPowder, 4.0, {{"Coal", 1.0, false}, {"Sulfur", 1.0, false}}, {{"Gunpowder", 2.0, false}}},
		{RecipeKind::CrystalOscillator, 120.0, {{"QuartzCrystal", 36.0, false}, {"Cable", 28.0, false}, {"IronPlateReinforced", 5.0, false}}, {{"CrystalOscillator", 2.0, false}}},
		{RecipeKind::PressureCube, 60.0, {{"ModularFrameFused", 1.0, false}, {"ModularFrameLightweight", 2.0, false}}, {{"PressureConversionCube", 1.0, false}}},
		{RecipeKind::ReanimatedSam, 2.0, {{"SAM", 4.0, false}}, {{"SAMIngot", 1.0, false}}},
		{RecipeKind::SamFluctuator, 6.0, {{"SAMIngot", 6.0, false}, {"Wire", 5.0, false}, {"SteelPipe", 3.0, false}}, {{"SAMFluctuator", 1.0, false}}},
		{RecipeKind::FicsiteTrigon, 6.0, {{"FicsiteIngot", 1.0, false}}, {{"FicsiteMesh", 3.0, false}}},
		{RecipeKind::SingularityCell, 60.0, {{"SpaceElevatorPart_9", 1.0, false}, {"DarkMatter", 20.0, false}, {"IronPlate", 100.0, false}, {"Cement", 200.0, false}}, {{"SingularityCell", 10.0, false}}},
		{RecipeKind::BallisticWarpDrive, 60.0, {{"SpaceElevatorPart_8", 1.0, false}, {"SingularityCell", 5.0, false}, {"QuantumOscillator", 2.0, false}, {"DarkMatter", 40.0, false}}, {{"SpaceElevatorPart_11", 1.0, false}}},
		{RecipeKind::UraniumRod, 150.0, {{"UraniumCell", 50.0, false}, {"SteelPlateReinforced", 3.0, false}, {"ElectromagneticControlRod", 5.0, false}}, {{"NuclearFuelRod", 1.0, false}}},
		{RecipeKind::PlutoniumCell, 12.0, {{"PlutoniumPellet", 2.0, false}, {"Cement", 4.0, false}}, {{"PlutoniumCell", 1.0, false}}},
		{RecipeKind::PlutoniumRod, 240.0, {{"PlutoniumCell", 30.0, false}, {"SteelPlate", 18.0, false}, {"ElectromagneticControlRod", 6.0, false}, {"AluminumPlateReinforced", 10.0, false}}, {{"PlutoniumFuelRod", 1.0, false}}},
		{RecipeKind::PureAluminumIngot, 2.0, {{"AluminumScrap", 2.0, false}}, {{"AluminumIngot", 1.0, false}}},
		{RecipeKind::AlcladCasing, 8.0, {{"AluminumIngot", 20.0, false}, {"CopperIngot", 10.0, false}}, {{"AluminumCasing", 15.0, false}}},
		{RecipeKind::HeatExchanger, 6.0, {{"AluminumCasing", 3.0, false}, {"Rubber", 3.0, false}}, {{"AluminumPlateReinforced", 1.0, false}}},
		{RecipeKind::SteelCanister, 6.0, {{"SteelIngot", 4.0, false}}, {{"FluidCanister", 4.0, false}}},
		{RecipeKind::CoatedIronCanister, 4.0, {{"IronPlate", 2.0, false}, {"CopperSheet", 1.0, false}}, {{"FluidCanister", 4.0, false}}},
		{RecipeKind::FineBlackPowder, 8.0, {{"Sulfur", 1.0, false}, {"CompactedCoal", 2.0, false}}, {{"Gunpowder", 6.0, false}}},
		{RecipeKind::InsulatedOscillator, 32.0, {{"QuartzCrystal", 10.0, false}, {"Rubber", 7.0, false}, {"CircuitBoardHighSpeed", 1.0, false}}, {{"CrystalOscillator", 1.0, false}}},
		{RecipeKind::CrystalComputer, 36.0, {{"CircuitBoard", 3.0, false}, {"CrystalOscillator", 1.0, false}}, {{"Computer", 2.0, false}}},
		{RecipeKind::UraniumUnit, 300.0, {{"UraniumCell", 100.0, false}, {"ElectromagneticControlRod", 10.0, false}, {"CrystalOscillator", 3.0, false}, {"Rotor", 10.0, false}}, {{"NuclearFuelRod", 3.0, false}}},
		{RecipeKind::PlutoniumUnit, 120.0, {{"PlutoniumCell", 20.0, false}, {"PressureConversionCube", 1.0, false}}, {{"PlutoniumFuelRod", 1.0, false}}},
		{RecipeKind::NuclearPasta, 120.0, {{"CopperDust", 200.0, false}, {"PressureConversionCube", 1.0, false}}, {{"SpaceElevatorPart_9", 1.0, false}}},
		{RecipeKind::BiochemicalSculptor, 120.0, {{"SpaceElevatorPart_7", 1.0, false}, {"FicsiteMesh", 80.0, false}, {"Water", 20.0, true}}, {{"SpaceElevatorPart_10", 4.0, false}}},
		{RecipeKind::FusedFrame, 40.0, {{"ModularFrameHeavy", 1.0, false}, {"AluminumCasing", 50.0, false}, {"NitrogenGas", 25.0, true}}, {{"ModularFrameFused", 1.0, false}}},
		{RecipeKind::CoolingSystem, 10.0, {{"AluminumPlateReinforced", 2.0, false}, {"Rubber", 2.0, false}, {"Water", 5.0, true}, {"NitrogenGas", 25.0, true}}, {{"CoolingSystem", 1.0, false}}},
		{RecipeKind::Rubber, 6.0, {{"PolymerResin", 4.0, false}, {"Water", 4.0, true}}, {{"Rubber", 2.0, false}}},
		{RecipeKind::Plastic, 6.0, {{"PolymerResin", 6.0, false}, {"Water", 2.0, true}}, {{"Plastic", 2.0, false}}},
		{RecipeKind::CoolingDevice, 24.0, {{"AluminumPlateReinforced", 4.0, false}, {"Motor", 1.0, false}, {"NitrogenGas", 24.0, true}}, {{"CoolingSystem", 2.0, false}}},
		{RecipeKind::HeatFusedFrame, 20.0, {{"ModularFrameHeavy", 1.0, false}, {"AluminumIngot", 50.0, false}, {"NitricAcid", 8.0, true}, {"LiquidFuel", 10.0, true}}, {{"ModularFrameFused", 1.0, false}}},
		{RecipeKind::RecycledPlastic, 12.0, {{"Rubber", 6.0, false}, {"LiquidFuel", 6.0, true}}, {{"Plastic", 12.0, false}}},
		{RecipeKind::RecycledRubber, 12.0, {{"Plastic", 6.0, false}, {"LiquidFuel", 6.0, true}}, {{"Rubber", 12.0, false}}},
		{RecipeKind::AluminumScrap, 1.0, {{"Coal", 2.0, false}, {"AluminaSolution", 4.0, true}}, {{"AluminumScrap", 6.0, false}, {"Water", 2.0, true}}},
		{RecipeKind::Battery, 3.0, {{"AluminumCasing", 1.0, false}, {"SulfuricAcid", 2.5, true}, {"AluminaSolution", 2.0, true}}, {{"Battery", 1.0, false}, {"Water", 1.5, true}}},
		{RecipeKind::UraniumCell, 12.0, {{"OreUranium", 10.0, false}, {"Cement", 3.0, false}, {"SulfuricAcid", 8.0, true}}, {{"UraniumCell", 5.0, false}, {"SulfuricAcid", 2.0, true}}},
		{RecipeKind::NonFissileUranium, 24.0, {{"NuclearWaste", 15.0, false}, {"Silica", 10.0, false}, {"NitricAcid", 6.0, true}, {"SulfuricAcid", 6.0, true}}, {{"NonFissibleUranium", 20.0, false}, {"Water", 6.0, true}}},
		{RecipeKind::SuperpositionOscillator, 12.0, {{"DarkMatter", 6.0, false}, {"CrystalOscillator", 1.0, false}, {"AluminumPlate", 9.0, false}, {"QuantumEnergy", 25.0, true}}, {{"QuantumOscillator", 1.0, false}, {"DarkEnergy", 25.0, true}}},
		{RecipeKind::NeuralProcessor, 20.0, {{"TimeCrystal", 5.0, false}, {"ComputerSuper", 1.0, false}, {"FicsiteMesh", 15.0, false}, {"QuantumEnergy", 25.0, true}}, {{"TemporalProcessor", 1.0, false}, {"DarkEnergy", 25.0, true}}},
		{RecipeKind::AiExpansionServer, 15.0, {{"SpaceElevatorPart_6", 1.0, false}, {"TemporalProcessor", 1.0, false}, {"QuantumOscillator", 1.0, false}, {"QuantumEnergy", 25.0, true}}, {{"SpaceElevatorPart_12", 1.0, false}, {"DarkEnergy", 25.0, true}}},
		{RecipeKind::CrudePlastic, 6.0, {{"LiquidOil", 3.0, true}}, {{"Plastic", 2.0, false}, {"HeavyOilResidue", 1.0, true}}},
		{RecipeKind::CrudeRubber, 6.0, {{"LiquidOil", 3.0, true}}, {{"Rubber", 2.0, false}, {"HeavyOilResidue", 2.0, true}}},
		{RecipeKind::ElectrodeScrap, 4.0, {{"PetroleumCoke", 4.0, false}, {"AluminaSolution", 12.0, true}}, {{"AluminumScrap", 20.0, false}, {"Water", 7.0, true}}},
		{RecipeKind::InstantScrap, 6.0, {{"OreBauxite", 15.0, false}, {"Coal", 10.0, false}, {"SulfuricAcid", 5.0, true}, {"Water", 6.0, true}}, {{"AluminumScrap", 30.0, false}, {"Water", 5.0, true}}},
		{RecipeKind::FertileUranium, 12.0, {{"OreUranium", 5.0, false}, {"NuclearWaste", 5.0, false}, {"NitricAcid", 3.0, true}, {"SulfuricAcid", 5.0, true}}, {{"NonFissibleUranium", 20.0, false}, {"Water", 8.0, true}}},
		{RecipeKind::Diamond, 2.0, {{"Coal", 20.0, false}}, {{"Diamond", 1.0, false}}},
		{RecipeKind::DarkMatterCrystal, 2.0, {{"Diamond", 1.0, false}, {"DarkEnergy", 5.0, true}}, {{"DarkMatter", 1.0, false}}},
		{RecipeKind::PlutoniumPellet, 60.0, {{"NonFissibleUranium", 100.0, false}, {"NuclearWaste", 25.0, false}}, {{"PlutoniumPellet", 30.0, false}}},
		{RecipeKind::TurboDiamond, 3.0, {{"Coal", 30.0, false}, {"TurboFuel", 2.0, false}}, {{"Diamond", 3.0, false}}},
		{RecipeKind::PetroleumDiamond, 2.0, {{"PetroleumCoke", 24.0, false}}, {{"Diamond", 1.0, false}}},
		{RecipeKind::OilDiamond, 3.0, {{"LiquidOil", 10.0, true}}, {{"Diamond", 2.0, false}}},
		{RecipeKind::CloudyDiamond, 3.0, {{"Coal", 12.0, false}, {"Stone", 24.0, false}}, {{"Diamond", 1.0, false}}},
		{RecipeKind::DarkMatterTrap, 2.0, {{"TimeCrystal", 1.0, false}, {"DarkEnergy", 5.0, true}}, {{"DarkMatter", 2.0, false}}},
		{RecipeKind::DarkMatterCrystallization, 3.0, {{"DarkEnergy", 10.0, true}}, {{"DarkMatter", 1.0, false}}},
		{RecipeKind::WetConcrete, 3.0, {{"Stone", 6.0, false}, {"Water", 5.0, true}}, {{"Cement", 4.0, false}}},
		{RecipeKind::SteamedCopperSheet, 8.0, {{"CopperIngot", 3.0, false}, {"Water", 3.0, true}}, {{"CopperSheet", 3.0, false}}},
		{RecipeKind::PureQuartzCrystal, 8.0, {{"RawQuartz", 9.0, false}, {"Water", 5.0, true}}, {{"QuartzCrystal", 7.0, false}}},
		{RecipeKind::PurifiedQuartz, 12.0, {{"RawQuartz", 24.0, false}, {"NitricAcid", 2.0, true}}, {{"QuartzCrystal", 15.0, false}, {"DissolvedSilica", 12.0, true}}},
		{RecipeKind::CoatedCable, 8.0, {{"Wire", 5.0, false}, {"HeavyOilResidue", 2.0, true}}, {{"Cable", 9.0, false}}},
		{RecipeKind::DistilledSilica, 6.0, {{"Stone", 5.0, false}, {"DissolvedSilica", 12.0, true}, {"Water", 10.0, true}}, {{"Silica", 27.0, false}, {"Water", 8.0, true}}},
		{RecipeKind::InstantPlutoniumCell, 120.0, {{"NonFissibleUranium", 150.0, false}, {"AluminumCasing", 20.0, false}}, {{"PlutoniumCell", 20.0, false}}},
		{RecipeKind::ClassicBattery, 8.0, {{"Sulfur", 6.0, false}, {"AluminumPlate", 7.0, false}, {"Plastic", 8.0, false}, {"Wire", 12.0, false}}, {{"Battery", 4.0, false}}},
		{RecipeKind::InfusedUraniumCell, 12.0, {{"OreUranium", 5.0, false}, {"Silica", 3.0, false}, {"Sulfur", 5.0, false}, {"HighSpeedWire", 15.0, false}}, {{"UraniumCell", 4.0, false}}},
		{RecipeKind::PureIronIngot, 12.0, {{"OreIron", 7.0, false}, {"Water", 4.0, true}}, {{"IronIngot", 13.0, false}}},
		{RecipeKind::PureCopperIngot, 24.0, {{"OreCopper", 6.0, false}, {"Water", 4.0, true}}, {{"CopperIngot", 15.0, false}}},
		{RecipeKind::PureCateriumIngot, 5.0, {{"OreGold", 2.0, false}, {"Water", 2.0, true}}, {{"GoldIngot", 1.0, false}}},
		{RecipeKind::LeachedIronIngot, 6.0, {{"OreIron", 5.0, false}, {"SulfuricAcid", 1.0, true}}, {{"IronIngot", 10.0, false}}},
		{RecipeKind::LeachedCopperIngot, 12.0, {{"OreCopper", 9.0, false}, {"SulfuricAcid", 5.0, true}}, {{"CopperIngot", 22.0, false}}},
		{RecipeKind::LeachedCateriumIngot, 10.0, {{"OreGold", 9.0, false}, {"SulfuricAcid", 5.0, true}}, {{"GoldIngot", 6.0, false}}},
		{RecipeKind::PetroleumCoke, 6.0, {{"HeavyOilResidue", 4.0, true}}, {{"PetroleumCoke", 12.0, false}}},
		{RecipeKind::PolymerResin, 6.0, {{"LiquidOil", 6.0, true}}, {{"PolymerResin", 13.0, false}, {"HeavyOilResidue", 2.0, true}}},
		{RecipeKind::SmokelessPowder, 6.0, {{"Gunpowder", 2.0, false}, {"HeavyOilResidue", 1.0, true}}, {{"GunpowderMK2", 2.0, false}}},
		{RecipeKind::TurboAmmo, 12.0, {{"CartridgeStandard", 25.0, false}, {"AluminumCasing", 3.0, false}, {"LiquidTurboFuel", 3.0, true}}, {{"CartridgeChaos", 50.0, false}}},
		{RecipeKind::PowerShard, 12.0, {{"TimeCrystal", 2.0, false}, {"DarkMatter", 2.0, false}, {"QuartzCrystal", 12.0, false}, {"QuantumEnergy", 12.0, true}}, {{"CrystalShard", 1.0, false}, {"DarkEnergy", 12.0, true}}},
		{RecipeKind::AlienPowerMatrix, 24.0, {{"SAMFluctuator", 5.0, false}, {"CrystalShard", 3.0, false}, {"QuantumOscillator", 3.0, false}, {"QuantumEnergy", 24.0, true}}, {{"AlienPowerFuel", 1.0, false}, {"DarkEnergy", 24.0, true}}},
		{RecipeKind::FicsoniumRod, 24.0, {{"Ficsonium", 2.0, false}, {"ElectromagneticControlRod", 2.0, false}, {"FicsiteMesh", 40.0, false}, {"QuantumEnergy", 20.0, true}}, {{"FicsoniumFuelRod", 1.0, false}, {"DarkEnergy", 20.0, true}}},
		{RecipeKind::CompactedCoal, 12.0, {{"Coal", 5.0, false}, {"Sulfur", 5.0, false}}, {{"CompactedCoal", 5.0, false}}},
		{RecipeKind::Fabric, 4.0, {{"Mycelia", 1.0, false}, {"GenericBiomass", 5.0, false}}, {{"Fabric", 1.0, false}}},
		{RecipeKind::RifleAmmo, 12.0, {{"CopperSheet", 3.0, false}, {"GunpowderMK2", 2.0, false}}, {{"CartridgeStandard", 15.0, false}}},
		{RecipeKind::HomingAmmo, 24.0, {{"CartridgeStandard", 20.0, false}, {"HighSpeedConnector", 1.0, false}}, {{"CartridgeSmartProjectile", 10.0, false}}},
		{RecipeKind::StunRebar, 6.0, {{"SpikedRebar", 1.0, false}, {"HighSpeedWire", 5.0, false}}, {{"Rebar_Stunshot", 1.0, false}}},
		{RecipeKind::ShatterRebar, 12.0, {{"SpikedRebar", 2.0, false}, {"QuartzCrystal", 3.0, false}}, {{"Rebar_Spreadshot", 1.0, false}}},
		{RecipeKind::Nobelisk, 6.0, {{"Gunpowder", 2.0, false}, {"SteelPipe", 2.0, false}}, {{"NobeliskExplosive", 1.0, false}}},
		{RecipeKind::GasNobelisk, 12.0, {{"NobeliskExplosive", 1.0, false}, {"GenericBiomass", 10.0, false}}, {{"NobeliskGas", 1.0, false}}},
		{RecipeKind::PulseNobelisk, 60.0, {{"NobeliskExplosive", 5.0, false}, {"CrystalOscillator", 1.0, false}}, {{"NobeliskShockwave", 5.0, false}}},
		{RecipeKind::ClusterNobelisk, 24.0, {{"NobeliskExplosive", 3.0, false}, {"GunpowderMK2", 4.0, false}}, {{"NobeliskCluster", 1.0, false}}},
		{RecipeKind::GasFilter, 8.0, {{"Fabric", 2.0, false}, {"Coal", 4.0, false}, {"IronPlate", 2.0, false}}, {{"Filter", 1.0, false}}},
		{RecipeKind::HazmatFilter, 16.0, {{"Filter", 1.0, false}, {"HighSpeedWire", 8.0, false}, {"AluminumCasing", 1.0, false}}, {{"HazmatFilter", 1.0, false}}},
		{RecipeKind::ExplosiveRebar, 12.0, {{"SpikedRebar", 2.0, false}, {"GunpowderMK2", 2.0, false}, {"SteelPipe", 2.0, false}}, {{"Rebar_Explosive", 1.0, false}}},
		{RecipeKind::NukeNobelisk, 120.0, {{"NobeliskExplosive", 5.0, false}, {"UraniumCell", 20.0, false}, {"GunpowderMK2", 10.0, false}, {"CircuitBoardHighSpeed", 6.0, false}}, {{"NobeliskNuke", 1.0, false}}},
		{RecipeKind::SolidBiofuel, 4.0, {{"GenericBiomass", 8.0, false}}, {{"Biofuel", 4.0, false}}},
		{RecipeKind::IronRebar, 4.0, {{"IronRod", 1.0, false}}, {{"SpikedRebar", 1.0, false}}},
		{RecipeKind::PolyesterFabric, 2.0, {{"PolymerResin", 1.0, false}, {"Water", 1.0, true}}, {{"Fabric", 1.0, false}}},
		{RecipeKind::TimeCrystal, 10.0, {{"Diamond", 2.0, false}}, {{"TimeCrystal", 1.0, false}}},
		{RecipeKind::FicsiteIngot, 6.0, {{"SAMIngot", 4.0, false}, {"IronIngot", 24.0, false}}, {{"FicsiteIngot", 1.0, false}}},
		{RecipeKind::AluminumFicsiteIngot, 2.0, {{"SAMIngot", 2.0, false}, {"AluminumIngot", 4.0, false}}, {{"FicsiteIngot", 1.0, false}}},
		{RecipeKind::CateriumFicsiteIngot, 4.0, {{"SAMIngot", 3.0, false}, {"GoldIngot", 4.0, false}}, {{"FicsiteIngot", 1.0, false}}},
		{RecipeKind::PinkDiamond, 4.0, {{"Coal", 8.0, false}, {"QuartzCrystal", 3.0, false}}, {{"Diamond", 1.0, false}}},
		{RecipeKind::Charcoal, 4.0, {{"Wood", 1.0, false}}, {{"Coal", 10.0, false}}},
		{RecipeKind::Biocoal, 8.0, {{"GenericBiomass", 5.0, false}}, {{"Coal", 6.0, false}}},
		{RecipeKind::IronOre, 6.0, {{"SAMIngot", 1.0, false}, {"Stone", 24.0, false}}, {{"OreIron", 12.0, false}}},
		{RecipeKind::CopperOre, 6.0, {{"SAMIngot", 1.0, false}, {"RawQuartz", 10.0, false}}, {{"OreCopper", 12.0, false}}},
		{RecipeKind::SulfurCopperOre, 6.0, {{"SAMIngot", 1.0, false}, {"Sulfur", 12.0, false}}, {{"OreCopper", 12.0, false}}},
		{RecipeKind::CateriumOre, 6.0, {{"SAMIngot", 1.0, false}, {"OreCopper", 15.0, false}}, {{"OreGold", 12.0, false}}},
		{RecipeKind::QuartzCateriumOre, 6.0, {{"SAMIngot", 1.0, false}, {"RawQuartz", 12.0, false}}, {{"OreGold", 12.0, false}}},
		{RecipeKind::Coal, 6.0, {{"SAMIngot", 1.0, false}, {"OreIron", 18.0, false}}, {{"Coal", 12.0, false}}},
		{RecipeKind::LimestoneCoal, 6.0, {{"SAMIngot", 1.0, false}, {"Stone", 36.0, false}}, {{"Coal", 12.0, false}}},
		{RecipeKind::Limestone, 6.0, {{"SAMIngot", 1.0, false}, {"Sulfur", 2.0, false}}, {{"Stone", 12.0, false}}},
		{RecipeKind::RawQuartz, 6.0, {{"SAMIngot", 1.0, false}, {"Coal", 24.0, false}}, {{"RawQuartz", 12.0, false}}},
		{RecipeKind::BauxiteRawQuartz, 6.0, {{"SAMIngot", 1.0, false}, {"OreBauxite", 10.0, false}}, {{"RawQuartz", 12.0, false}}},
		{RecipeKind::Sulfur, 6.0, {{"SAMIngot", 1.0, false}, {"Coal", 20.0, false}}, {{"Sulfur", 12.0, false}}},
		{RecipeKind::IronSulfur, 6.0, {{"SAMIngot", 1.0, false}, {"OreIron", 30.0, false}}, {{"Sulfur", 12.0, false}}},
		{RecipeKind::Bauxite, 6.0, {{"SAMIngot", 1.0, false}, {"OreGold", 15.0, false}}, {{"OreBauxite", 12.0, false}}},
		{RecipeKind::CopperBauxite, 6.0, {{"SAMIngot", 1.0, false}, {"OreCopper", 18.0, false}}, {{"OreBauxite", 12.0, false}}},
		{RecipeKind::UraniumOre, 6.0, {{"SAMIngot", 1.0, false}, {"OreBauxite", 48.0, false}}, {{"OreUranium", 12.0, false}}},
		{RecipeKind::PortableMiner, 60.0, {{"SteelPipe", 4.0, false}, {"IronPlate", 4.0, false}}, {{"BP_ItemDescriptorPortableMiner", 1.0, false}}},
		{RecipeKind::Ficsonium, 6.0, {{"PlutoniumWaste", 1.0, false}, {"SingularityCell", 1.0, false}, {"DarkEnergy", 20.0, true}}, {{"Ficsonium", 1.0, false}}},
		{RecipeKind::LiquidFuel, 6.0, {{"LiquidOil", 6.0, true}}, {{"LiquidFuel", 4.0, true}, {"PolymerResin", 3.0, false}}},
		{RecipeKind::ResidualFuel, 6.0, {{"HeavyOilResidue", 6.0, true}}, {{"LiquidFuel", 4.0, true}}},
		{RecipeKind::DilutedFuel, 6.0, {{"HeavyOilResidue", 5.0, true}, {"Water", 10.0, true}}, {{"LiquidFuel", 10.0, true}}},
		{RecipeKind::HeavyOilResidue, 6.0, {{"LiquidOil", 3.0, true}}, {{"HeavyOilResidue", 4.0, true}, {"PolymerResin", 2.0, false}}},
		{RecipeKind::AluminaSolution, 6.0, {{"OreBauxite", 12.0, false}, {"Water", 18.0, true}}, {{"AluminaSolution", 12.0, true}, {"Silica", 5.0, false}}},
		{RecipeKind::SloppyAlumina, 3.0, {{"OreBauxite", 10.0, false}, {"Water", 10.0, true}}, {{"AluminaSolution", 12.0, true}}},
		{RecipeKind::SulfuricAcid, 6.0, {{"Sulfur", 5.0, false}, {"Water", 5.0, true}}, {{"SulfuricAcid", 5.0, true}}},
		{RecipeKind::NitricAcid, 6.0, {{"IronPlate", 1.0, false}, {"NitrogenGas", 12.0, true}, {"Water", 3.0, true}}, {{"NitricAcid", 3.0, true}}},
		{RecipeKind::LiquidBiofuel, 4.0, {{"Biofuel", 6.0, false}, {"Water", 3.0, true}}, {{"LiquidBiofuel", 4.0, true}}},
		{RecipeKind::TurboFuel, 16.0, {{"CompactedCoal", 4.0, false}, {"LiquidFuel", 6.0, true}}, {{"LiquidTurboFuel", 5.0, true}}},
		{RecipeKind::TurboHeavyFuel, 8.0, {{"CompactedCoal", 4.0, false}, {"HeavyOilResidue", 5.0, true}}, {{"LiquidTurboFuel", 4.0, true}}},
		{RecipeKind::TurboBlendFuel, 8.0, {{"Sulfur", 3.0, false}, {"PetroleumCoke", 3.0, false}, {"LiquidFuel", 2.0, true}, {"HeavyOilResidue", 4.0, true}}, {{"LiquidTurboFuel", 6.0, true}}},
		{RecipeKind::RocketFuel, 6.0, {{"LiquidTurboFuel", 6.0, true}, {"NitricAcid", 1.0, true}}, {{"RocketFuel", 10.0, true}, {"CompactedCoal", 1.0, false}}},
		{RecipeKind::NitroRocketFuel, 2.4, {{"Sulfur", 4.0, false}, {"Coal", 2.0, false}, {"LiquidFuel", 4.0, true}, {"NitrogenGas", 3.0, true}}, {{"RocketFuel", 6.0, true}, {"CompactedCoal", 1.0, false}}},
		{RecipeKind::IonizedFuel, 24.0, {{"CrystalShard", 1.0, false}, {"RocketFuel", 16.0, true}}, {{"IonizedFuel", 16.0, true}, {"CompactedCoal", 2.0, false}}},
		{RecipeKind::DarkIonFuel, 3.0, {{"PackagedRocketFuel", 12.0, false}, {"DarkMatter", 4.0, false}}, {{"IonizedFuel", 10.0, true}, {"CompactedCoal", 2.0, false}}},
		{RecipeKind::DarkMatterResidue, 6.0, {{"SAMIngot", 5.0, false}}, {{"DarkEnergy", 10.0, true}}},
		{RecipeKind::PhotonicMatter, 3.0, {}, {{"QuantumEnergy", 10.0, true}}},
		{RecipeKind::NitrogenGas, 6.0, {{"SAMIngot", 1.0, false}, {"OreBauxite", 10.0, false}}, {{"NitrogenGas", 12.0, true}}},
		{RecipeKind::CateriumNitrogenGas, 6.0, {{"SAMIngot", 1.0, false}, {"OreGold", 12.0, false}}, {{"NitrogenGas", 12.0, true}}},
		{RecipeKind::PackagedWater, 2.0, {{"FluidCanister", 2.0, false}, {"Water", 2.0, true}}, {{"PackagedWater", 2.0, false}}},
		{RecipeKind::PackagedOil, 4.0, {{"FluidCanister", 2.0, false}, {"LiquidOil", 2.0, true}}, {{"PackagedOil", 2.0, false}}},
		{RecipeKind::PackagedResidue, 4.0, {{"FluidCanister", 2.0, false}, {"HeavyOilResidue", 2.0, true}}, {{"PackagedOilResidue", 2.0, false}}},
		{RecipeKind::PackagedFuel, 3.0, {{"FluidCanister", 2.0, false}, {"LiquidFuel", 2.0, true}}, {{"Fuel", 2.0, false}}},
		{RecipeKind::DilutedPackagedFuel, 2.0, {{"PackagedWater", 2.0, false}, {"HeavyOilResidue", 1.0, true}}, {{"Fuel", 2.0, false}}},
		{RecipeKind::PackagedBiofuel, 3.0, {{"FluidCanister", 2.0, false}, {"LiquidBiofuel", 2.0, true}}, {{"PackagedBiofuel", 2.0, false}}},
		{RecipeKind::PackagedTurboFuel, 6.0, {{"FluidCanister", 2.0, false}, {"LiquidTurboFuel", 2.0, true}}, {{"TurboFuel", 2.0, false}}},
		{RecipeKind::PackagedAlumina, 1.0, {{"FluidCanister", 2.0, false}, {"AluminaSolution", 2.0, true}}, {{"PackagedAlumina", 2.0, false}}},
		{RecipeKind::PackagedSulfuricAcid, 3.0, {{"FluidCanister", 2.0, false}, {"SulfuricAcid", 2.0, true}}, {{"PackagedSulfuricAcid", 2.0, false}}},
		{RecipeKind::PackagedNitricAcid, 2.0, {{"GasTank", 1.0, false}, {"NitricAcid", 1.0, true}}, {{"PackagedNitricAcid", 1.0, false}}},
		{RecipeKind::PackagedNitrogen, 1.0, {{"GasTank", 1.0, false}, {"NitrogenGas", 4.0, true}}, {{"PackagedNitrogenGas", 1.0, false}}},
		{RecipeKind::PackagedRocketFuel, 1.0, {{"GasTank", 1.0, false}, {"RocketFuel", 2.0, true}}, {{"PackagedRocketFuel", 1.0, false}}},
		{RecipeKind::PackagedIonizedFuel, 3.0, {{"GasTank", 2.0, false}, {"IonizedFuel", 4.0, true}}, {{"PackagedIonizedFuel", 2.0, false}}},
		{RecipeKind::Water, 1.0, {{"PackagedWater", 2.0, false}}, {{"Water", 2.0, true}, {"FluidCanister", 2.0, false}}},
		{RecipeKind::CrudeOil, 2.0, {{"PackagedOil", 2.0, false}}, {{"LiquidOil", 2.0, true}, {"FluidCanister", 2.0, false}}},
		{RecipeKind::UnpackedResidue, 6.0, {{"PackagedOilResidue", 2.0, false}}, {{"HeavyOilResidue", 2.0, true}, {"FluidCanister", 2.0, false}}},
		{RecipeKind::UnpackedFuel, 2.0, {{"Fuel", 2.0, false}}, {{"LiquidFuel", 2.0, true}, {"FluidCanister", 2.0, false}}},
		{RecipeKind::UnpackedBiofuel, 2.0, {{"PackagedBiofuel", 2.0, false}}, {{"LiquidBiofuel", 2.0, true}, {"FluidCanister", 2.0, false}}},
		{RecipeKind::UnpackedTurboFuel, 6.0, {{"TurboFuel", 2.0, false}}, {{"LiquidTurboFuel", 2.0, true}, {"FluidCanister", 2.0, false}}},
		{RecipeKind::UnpackedAlumina, 1.0, {{"PackagedAlumina", 2.0, false}}, {{"AluminaSolution", 2.0, true}, {"FluidCanister", 2.0, false}}},
		{RecipeKind::UnpackedSulfuricAcid, 1.0, {{"PackagedSulfuricAcid", 1.0, false}}, {{"SulfuricAcid", 1.0, true}, {"FluidCanister", 1.0, false}}},
		{RecipeKind::UnpackedNitricAcid, 3.0, {{"PackagedNitricAcid", 1.0, false}}, {{"NitricAcid", 1.0, true}, {"GasTank", 1.0, false}}},
		{RecipeKind::UnpackedNitrogen, 1.0, {{"PackagedNitrogenGas", 1.0, false}}, {{"NitrogenGas", 4.0, true}, {"GasTank", 1.0, false}}},
		{RecipeKind::UnpackedRocketFuel, 1.0, {{"PackagedRocketFuel", 1.0, false}}, {{"RocketFuel", 2.0, true}, {"GasTank", 1.0, false}}},
		{RecipeKind::UnpackedIonizedFuel, 3.0, {{"PackagedIonizedFuel", 2.0, false}}, {{"IonizedFuel", 4.0, true}, {"GasTank", 2.0, false}}},
		{RecipeKind::PackagedTurboAmmo, 12.0, {{"CartridgeStandard", 25.0, false}, {"AluminumCasing", 3.0, false}, {"TurboFuel", 3.0, false}}, {{"CartridgeChaos", 50.0, false}}},
		{RecipeKind::Biomass, 5.0, {{"Leaves", 10.0, false}}, {{"GenericBiomass", 5.0, false}}},
		{RecipeKind::WoodBiomass, 4.0, {{"Wood", 4.0, false}}, {{"GenericBiomass", 20.0, false}}},
		{RecipeKind::MyceliaBiomass, 4.0, {{"Mycelia", 1.0, false}}, {{"GenericBiomass", 10.0, false}}},
		{RecipeKind::ProteinBiomass, 4.0, {{"AlienProtein", 1.0, false}}, {{"GenericBiomass", 100.0, false}}},
		{RecipeKind::HogProtein, 3.0, {{"HogParts", 1.0, false}}, {{"AlienProtein", 1.0, false}}},
		{RecipeKind::SpitterProtein, 3.0, {{"SpitterParts", 1.0, false}}, {{"AlienProtein", 1.0, false}}},
		{RecipeKind::HatcherProtein, 3.0, {{"HatcherParts", 1.0, false}}, {{"AlienProtein", 1.0, false}}},
		{RecipeKind::StingerProtein, 3.0, {{"StingerParts", 1.0, false}}, {{"AlienProtein", 1.0, false}}},
		{RecipeKind::AlienDnaCapsule, 6.0, {{"AlienProtein", 1.0, false}}, {{"AlienDNACapsule", 1.0, false}}},
	};
	return recipes;
}

inline std::map<std::string, ItemId>& ItemIds()
{
	static std::map<std::string, ItemId> ids;
	return ids;
}

inline ItemId IdOf(const std::string& name) { return ItemIds().try_emplace(name, static_cast<ItemId>(100 + ItemIds().size())).first->second; }

// 모든 레시피를 해제했다.
inline Catalog GameCatalog()
{
	Catalog catalog = FullCatalog();
	std::map<RecipeKind, std::string> made;
	for (const GameRecipe& recipe : GameRecipes())
	{
		made[recipe.Kind] = recipe.Out[0].Name;
	}
	for (const GameRecipe& recipe : GameRecipes())
	{
		RecipeItems& items = catalog.Items[Index(recipe.Kind)];
		ProductionRecipe made_by{recipe.Seconds, recipe.In.empty() ? 0.0 : recipe.In[0].Amount, recipe.Out[0].Amount};
		for (std::size_t input = 0; input < recipe.In.size(); ++input)
		{
			const GameItem& one = recipe.In[input];
			items.In[input] = IdOf(one.Name);
			catalog.Sources.resize(std::max<std::size_t>(catalog.Sources.size(), items.In[input] + 1), ItemSource::Crafted);
			const std::string name = one.Name;
			const bool mined = name.starts_with("Ore") || name == "Stone" || name == "Coal" || name == "RawQuartz" || name == "Sulfur" || name == "SAM";
			catalog.Sources[items.In[input]] = name == "Water" ? ItemSource::Water : name == "LiquidOil" || name == "NitrogenGas" ? ItemSource::Fluid : mined ? ItemSource::Mined : ItemSource::Crafted;
			(input == 0 ? made_by.InputPerCycle : input == 1 ? made_by.SecondInputPerCycle : made_by.MoreInputsPerCycle[input - 2]) = one.Amount;
		}
		items.Out = IdOf(recipe.Out[0].Name);
		if (recipe.Out.size() > 1)
		{
			items.Byproduct = IdOf(recipe.Out[1].Name);
			made_by.ByproductPerCycle = recipe.Out[1].Amount;
		}
		if (const std::optional<PartMakers> parts = PartsOf(recipe.Kind); parts && FactsOf(recipe.Kind).OutsideInputs > 1)
		{
			made_by.SidePartFirst = made.at(parts->Side) == recipe.In[0].Name;
		}
		if (const Part machine = FactsOf(recipe.Kind).Machine; recipe.Kind >= RecipeKind::Charcoal && (machine == Part::Converter || machine == Part::ParticleAccelerator))
		{
			made_by.Megawatts = machine == Part::Converter ? 400.0 : 1500.0;
		}
		if (!catalog.Recipes[Index(recipe.Kind)])
		{
			catalog.Recipes[Index(recipe.Kind)] = made_by;
		}
	}
	return catalog;
}
}
