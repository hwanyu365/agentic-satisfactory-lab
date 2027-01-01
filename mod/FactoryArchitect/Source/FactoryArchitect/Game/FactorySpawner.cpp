#include "FactorySpawner.h"

#include "MineFinder.h"
#include "PipeFinder.h"
#include "WireFinder.h"
#include "../Core/RoadDeck.h"
#include "../Core/StackLayout.h"

#include "AbstractInstanceManager.h"
#include "Algo/AnyOf.h"
#include "Buildables/FGBuildableAttachmentMerger.h"
#include "Buildables/FGBuildableAttachmentSplitter.h"
#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildableConveyorLift.h"
#include "Buildables/FGBuildableDockingStation.h"
#include "Buildables/FGBuildableFoundation.h"
#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableFloodlight.h"
#include "Buildables/FGBuildableLightSource.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildablePipeline.h"
#include "Buildables/FGBuildablePipelinePump.h"
#include "Buildables/FGBuildablePole.h"
#include "Buildables/FGBuildableRailroadSignal.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "Buildables/FGBuildableResourceExtractor.h"
#include "Buildables/FGBuildableStorage.h"
#include "Buildables/FGBuildableTrainPlatform.h"
#include "Buildables/FGBuildableWaterPump.h"
#include "Buildables/FGBuildableWidgetSign.h"
#include "Buildables/FGBuildableWire.h"
#include "Engine/OverlapResult.h"
#include "FGFactoryColoringTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGBlueprintProxy.h"
#include "FGBuildableBeam.h"
#include "FGBuildableSubsystem.h"
#include "FGCentralStorageSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGConveyorChainActor.h"
#include "FGFactoryConnectionComponent.h"
#include "FGIconDatabaseSubsystem.h"
#include "FGGamePhaseManager.h"
#include "FGInventoryComponent.h"
#include "FGInventoryLibrary.h"
#include "FGLightweightBuildableSubsystem.h"
#include "FGFactorySettings.h"
#include "FGPipeConnectionComponent.h"
#include "FGPlayerState.h"
#include "FGPowerConnectionComponent.h"
#include "Resources/FGItemDescriptorNuclearFuel.h"
#include "FGRailroadSubsystem.h"
#include "FGRailroadTrackConnectionComponent.h"
#include "FGRecipeManager.h"
#include "FGTrainPlatformConnection.h"
#include "FGUnlockSubsystem.h"
#include "Misc/Paths.h"
#include "Resources/FGBuildingDescriptor.h"
#include "Resources/FGPowerShardDescriptor.h"
#include "Resources/FGResourceDescriptor.h"
#include "Resources/FGResourceNode.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY(LogFactoryArchitect);

namespace ArchitectGame
{
using namespace FactoryArchitect;

namespace
{
constexpr double Meter = 100.0;
constexpr double FloorHalfHeight = 50.0;
constexpr double PortTolerance = 5.0;
constexpr double RailTolerance = 10.0;
constexpr double RailSpacing = 800.0;

struct FPartSource
{
	Part Kind;
	const TCHAR* Recipe;
};

const FPartSource EquipmentSources[] = {
	{Part::Smelter, TEXT("Recipes/Buildings/Recipe_SmelterBasicMk1")},
	{Part::Constructor, TEXT("Recipes/Buildings/Recipe_ConstructorMk1")},
	{Part::Assembler, TEXT("Recipes/Buildings/Recipe_AssemblerMk1")},
	// 게임은 주조소의 레시피를 이 이름으로 둔다.
	{Part::Foundry, TEXT("Recipes/Buildings/Recipe_SmelterMk1")},
	{Part::Manufacturer, TEXT("Recipes/Buildings/Recipe_ManufacturerMk1")},
	{Part::ParticleAccelerator, TEXT("Recipes/Buildings/Recipe_HadronCollider")},
	{Part::Blender, TEXT("Recipes/Buildings/Recipe_Blender")},
	{Part::OilRefinery, TEXT("Recipes/Buildings/Recipe_OilRefinery")},
	{Part::QuantumEncoder, TEXT("Recipes/Buildings/Recipe_QuantumEncoder")},
	{Part::Converter, TEXT("Recipes/Buildings/Recipe_Converter")},
	{Part::Packager, TEXT("Recipes/Buildings/Recipe_Packager")},
	{Part::Splitter, TEXT("Recipes/Buildings/Recipe_ConveyorAttachmentSplitter")},
	{Part::Merger, TEXT("Recipes/Buildings/Recipe_ConveyorAttachmentMerger")},
	{Part::Belt, TEXT("Recipes/Buildings/Recipe_ConveyorBeltMk1")},
	{Part::PowerPole, TEXT("Recipes/Buildings/Recipe_PowerPoleMk1")},
	{Part::PowerLine, TEXT("Recipes/Buildings/Recipe_PowerLine")},
	{Part::Lift, TEXT("Recipes/Buildings/Recipe_ConveyorLiftMk1")},
	{Part::CoalGenerator, TEXT("Recipes/Buildings/Recipe_GeneratorCoal")},
	{Part::FuelGenerator, TEXT("Recipes/Buildings/Recipe_GeneratorFuel")},
	{Part::NuclearGenerator, TEXT("Recipes/Buildings/Recipe_GeneratorNuclear")},
	{Part::BiomassGenerator, TEXT("Recipes/Buildings/Recipe_GeneratorBiomass_Automated")},
	{Part::Pipe, TEXT("Recipes/Buildings/Recipe_Pipeline")},
	{Part::PipeJunction, TEXT("Recipes/Buildings/Recipe_PipelineJunction_T")},
	{Part::PipeWallHole, TEXT("Recipes/Buildings/Recipe_PipeSupportWallHole")},
	{Part::SmallStorage, TEXT("Recipes/Buildings/Recipe_StorageContainerMk1")},
	{Part::LargeStorage, TEXT("Recipes/Buildings/Recipe_StorageContainerMk2")},
};
static_assert(UE_ARRAY_COUNT(EquipmentSources) == static_cast<std::size_t>(Part::Floor));

struct FRecipeSource
{
	RecipeKind Kind;
	const TCHAR* Folder;
	const TCHAR* Recipe;
};

const FRecipeSource RecipeSources[] = {
	{RecipeKind::IronIngot, TEXT("Smelter/"), TEXT("Recipe_IngotIron")},
	{RecipeKind::IronPlate, TEXT("Constructor/"), TEXT("Recipe_IronPlate")},
	{RecipeKind::IronRod, TEXT("Constructor/"), TEXT("Recipe_IronRod")},
	{RecipeKind::Screw, TEXT("Constructor/"), TEXT("Recipe_Screw")},
	{RecipeKind::CopperIngot, TEXT("Smelter/"), TEXT("Recipe_IngotCopper")},
	{RecipeKind::CopperSheet, TEXT("Constructor/"), TEXT("Recipe_CopperSheet")},
	{RecipeKind::Wire, TEXT("Constructor/"), TEXT("Recipe_Wire")},
	{RecipeKind::Cable, TEXT("Constructor/"), TEXT("Recipe_Cable")},
	{RecipeKind::Concrete, TEXT("Constructor/"), TEXT("Recipe_Concrete")},
	{RecipeKind::ReinforcedPlate, TEXT("Assembler/"), TEXT("Recipe_IronPlateReinforced")},
	{RecipeKind::Rotor, TEXT("Assembler/"), TEXT("Recipe_Rotor")},
	{RecipeKind::CateriumIngot, TEXT("Smelter/"), TEXT("Recipe_IngotCaterium")},
	{RecipeKind::Quickwire, TEXT("Constructor/"), TEXT("Recipe_Quickwire")},
	{RecipeKind::QuartzCrystal, TEXT("Constructor/"), TEXT("Recipe_QuartzCrystal")},
	{RecipeKind::Silica, TEXT("Constructor/"), TEXT("Recipe_Silica")},
	{RecipeKind::ModularFrame, TEXT("Assembler/"), TEXT("Recipe_ModularFrame")},
	{RecipeKind::SteelIngot, TEXT("Smelter/"), TEXT("Recipe_IngotSteel")},
	{RecipeKind::SteelBeam, TEXT("Constructor/"), TEXT("Recipe_SteelBeam")},
	{RecipeKind::SteelPipe, TEXT("Constructor/"), TEXT("Recipe_SteelPipe")},
	{RecipeKind::Stator, TEXT("Assembler/"), TEXT("Recipe_Stator")},
	{RecipeKind::Motor, TEXT("Assembler/"), TEXT("Recipe_Motor")},
	{RecipeKind::SmartPlating, TEXT("SpaceElevatorParts/"), TEXT("Recipe_SpaceElevatorPart_1")},
	{RecipeKind::VersatileFramework, TEXT("SpaceElevatorParts/"), TEXT("Recipe_SpaceElevatorPart_2")},
	{RecipeKind::AutomatedWiring, TEXT("SpaceElevatorParts/"), TEXT("Recipe_SpaceElevatorPart_3")},
	{RecipeKind::EncasedBeam, TEXT("Assembler/"), TEXT("Recipe_EncasedIndustrialBeam")},
	{RecipeKind::CircuitBoard, TEXT("Assembler/"), TEXT("Recipe_CircuitBoard")},
	{RecipeKind::AiLimiter, TEXT("Assembler/"), TEXT("Recipe_AILimiter")},
	{RecipeKind::IronAlloyIngot, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_IngotIron")},
	{RecipeKind::BasicIronIngot, TEXT("AlternateRecipes/New_Update9_Ingots/"), TEXT("Recipe_Alternate_IronIngot_Basic")},
	{RecipeKind::CoatedIronPlate, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_CoatedIronPlate")},
	{RecipeKind::SteelCastPlate, TEXT("AlternateRecipes/New_Update9/"), TEXT("Recipe_Alternate_SteelCastedPlate")},
	{RecipeKind::SteelRod, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_SteelRod")},
	{RecipeKind::AluminumRod, TEXT("AlternateRecipes/New_Update9/"), TEXT("Recipe_Alternate_AluminumRod")},
	{RecipeKind::CastScrew, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Screw")},
	{RecipeKind::SteelScrew, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Screw_2")},
	{RecipeKind::CopperAlloyIngot, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_CopperAlloyIngot")},
	{RecipeKind::TemperedCopperIngot, TEXT("AlternateRecipes/New_Update9_Ingots/"), TEXT("Recipe_Alternate_CopperIngot_Tempered")},
	{RecipeKind::IronWire, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Wire_1")},
	{RecipeKind::CateriumWire, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Wire_2")},
	{RecipeKind::FusedWire, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_FusedWire")},
	{RecipeKind::InsulatedCable, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Cable_1")},
	{RecipeKind::QuickwireCable, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Cable_2")},
	{RecipeKind::FineConcrete, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Concrete")},
	{RecipeKind::RubberConcrete, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_RubberConcrete")},
	{RecipeKind::AdheredPlate, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_AdheredIronPlate")},
	{RecipeKind::BoltedPlate, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_ReinforcedIronPlate_1")},
	{RecipeKind::StitchedPlate, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_ReinforcedIronPlate_2")},
	{RecipeKind::CopperRotor, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_CopperRotor")},
	{RecipeKind::SteelRotor, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Rotor")},
	{RecipeKind::BoltedFrame, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_BoltedFrame")},
	{RecipeKind::SteeledFrame, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_ModularFrame")},
	{RecipeKind::TemperedCateriumIngot, TEXT("AlternateRecipes/New_Update9_Ingots/"), TEXT("Recipe_Alternate_CateriumIngot_Tempered")},
	{RecipeKind::FusedQuickwire, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Quickwire")},
	{RecipeKind::FusedQuartzCrystal, TEXT("AlternateRecipes/New_Update9_Ingots/"), TEXT("Recipe_Alternate_Quartz_Fused")},
	{RecipeKind::CheapSilica, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Silica")},
	{RecipeKind::CokeSteelIngot, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_CokeSteelIngot")},
	{RecipeKind::SolidSteelIngot, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_IngotSteel_1")},
	{RecipeKind::CompactedSteelIngot, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_IngotSteel_2")},
	{RecipeKind::MoldedBeam, TEXT("AlternateRecipes/New_Update9/"), TEXT("Recipe_Alternate_SteelBeam_Molded")},
	{RecipeKind::AluminumBeam, TEXT("AlternateRecipes/New_Update9/"), TEXT("Recipe_Alternate_SteelBeam_Aluminum")},
	{RecipeKind::IronPipe, TEXT("AlternateRecipes/New_Update9/"), TEXT("Recipe_Alternate_SteelPipe_Iron")},
	{RecipeKind::MoldedPipe, TEXT("AlternateRecipes/New_Update9/"), TEXT("Recipe_Alternate_SteelPipe_Molded")},
	{RecipeKind::QuickwireStator, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Stator")},
	{RecipeKind::ElectricMotor, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_ElectricMotor")},
	{RecipeKind::EncasedPipe, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_EncasedIndustrialBeam")},
	{RecipeKind::ElectrodeCircuitBoard, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_ElectrodeCircuitBoard")},
	{RecipeKind::SiliconCircuitBoard, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_CircuitBoard_1")},
	{RecipeKind::CateriumCircuitBoard, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_CircuitBoard_2")},
	{RecipeKind::PlasticAiLimiter, TEXT("AlternateRecipes/New_Update9/"), TEXT("Recipe_Alternate_AILimiter_Plastic")},
	{RecipeKind::HeavyFrame, TEXT("Manufacturer/"), TEXT("Recipe_ModularFrameHeavy")},
	{RecipeKind::Computer, TEXT("Manufacturer/"), TEXT("Recipe_Computer")},
	{RecipeKind::ModularEngine, TEXT("SpaceElevatorParts/"), TEXT("Recipe_SpaceElevatorPart_4")},
	{RecipeKind::AdaptiveControlUnit, TEXT("SpaceElevatorParts/"), TEXT("Recipe_SpaceElevatorPart_5")},
	{RecipeKind::CateriumComputer, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Computer_1")},
	{RecipeKind::EncasedHeavyFrame, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_ModularFrameHeavy")},
	{RecipeKind::FlexibleHeavyFrame, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_HeavyFlexibleFrame")},
	{RecipeKind::RigorMotor, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Motor_1")},
	{RecipeKind::PlasticSmartPlating, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_PlasticSmartPlating")},
	{RecipeKind::HighSpeedWiring, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_HighSpeedWiring")},
	{RecipeKind::FlexibleFramework, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_FlexibleFramework")},
	{RecipeKind::AssemblyDirector, TEXT("SpaceElevatorParts/"), TEXT("Recipe_SpaceElevatorPart_7")},
	{RecipeKind::MagneticFieldGenerator, TEXT("SpaceElevatorParts/"), TEXT("Recipe_SpaceElevatorPart_6")},
	{RecipeKind::ThermalRocket, TEXT("SpaceElevatorParts/"), TEXT("Recipe_SpaceElevatorPart_8")},
	{RecipeKind::ElectromagneticControlRod, TEXT("Assembler/"), TEXT("Recipe_ElectromagneticControlRod")},
	{RecipeKind::HighSpeedConnector, TEXT("Manufacturer/"), TEXT("Recipe_HighSpeedConnector")},
	{RecipeKind::Supercomputer, TEXT("Manufacturer/"), TEXT("Recipe_ComputerSuper")},
	{RecipeKind::RadioControlUnit, TEXT("Manufacturer/"), TEXT("Recipe_RadioControlUnit")},
	{RecipeKind::TurboMotor, TEXT("Manufacturer/"), TEXT("Recipe_MotorTurbo")},
	{RecipeKind::ElectromagneticConnectionRod, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_ElectromagneticControlRod_1")},
	{RecipeKind::SiliconConnector, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_HighSpeedConnector")},
	{RecipeKind::SuperStateComputer, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_SuperStateComputer")},
	{RecipeKind::OverclockedSupercomputer, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_OCSupercomputer")},
	{RecipeKind::RadioConnectionUnit, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_RadioControlUnit_1")},
	{RecipeKind::RadioControlSystem, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_RadioControlSystem")},
	{RecipeKind::ElectricTurboMotor, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_TurboMotor_1")},
	{RecipeKind::PressureTurboMotor, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_TurboPressureMotor")},
	{RecipeKind::CopperPowder, TEXT("Constructor/"), TEXT("Recipe_CopperDust")},
	{RecipeKind::AluminumIngot, TEXT("Smelter/"), TEXT("Recipe_IngotAluminum")},
	{RecipeKind::AluminumCasing, TEXT("Constructor/"), TEXT("Recipe_AluminumCasing")},
	{RecipeKind::AlcladSheet, TEXT("Constructor/"), TEXT("Recipe_AluminumSheet")},
	{RecipeKind::HeatSink, TEXT("Assembler/"), TEXT("Recipe_HeatSink")},
	{RecipeKind::EmptyCanister, TEXT("Constructor/"), TEXT("Recipe_FluidCanister")},
	{RecipeKind::EmptyTank, TEXT("Constructor/"), TEXT("Recipe_GasTank")},
	{RecipeKind::BlackPowder, TEXT("Equipment/"), TEXT("Recipe_Gunpowder")},
	{RecipeKind::CrystalOscillator, TEXT("Manufacturer/"), TEXT("Recipe_CrystalOscillator")},
	{RecipeKind::PressureCube, TEXT("Assembler/"), TEXT("Recipe_PressureConversionCube")},
	{RecipeKind::ReanimatedSam, TEXT("Smelter/"), TEXT("Recipe_IngotSAM")},
	{RecipeKind::SamFluctuator, TEXT("Assembler/"), TEXT("Recipe_SAMFluctuator")},
	{RecipeKind::FicsiteTrigon, TEXT("Constructor/"), TEXT("Recipe_FicsiteMesh")},
	{RecipeKind::SingularityCell, TEXT("HadronCollider/"), TEXT("Recipe_SingularityCell")},
	{RecipeKind::BallisticWarpDrive, TEXT("SpaceElevatorParts/"), TEXT("Recipe_SpaceElevatorPart_11")},
	{RecipeKind::UraniumRod, TEXT("Constructor/"), TEXT("Recipe_NuclearFuelRod")},
	{RecipeKind::PlutoniumCell, TEXT("Assembler/"), TEXT("Recipe_PlutoniumCell")},
	{RecipeKind::PlutoniumRod, TEXT("Manufacturer/"), TEXT("Recipe_PlutoniumFuelRod")},
	{RecipeKind::PureAluminumIngot, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_PureAluminumIngot")},
	{RecipeKind::AlcladCasing, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_AlcladCasing")},
	{RecipeKind::HeatExchanger, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_HeatSink_1")},
	{RecipeKind::SteelCanister, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_SteelCanister")},
	{RecipeKind::CoatedIronCanister, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_CoatedIronCanister")},
	{RecipeKind::FineBlackPowder, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Gunpowder_1")},
	{RecipeKind::InsulatedOscillator, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_CrystalOscillator")},
	{RecipeKind::CrystalComputer, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Computer_2")},
	{RecipeKind::UraniumUnit, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_NuclearFuelRod_1")},
	{RecipeKind::PlutoniumUnit, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_PlutoniumFuelUnit")},
	{RecipeKind::NuclearPasta, TEXT("SpaceElevatorParts/"), TEXT("Recipe_SpaceElevatorPart_9")},
	{RecipeKind::BiochemicalSculptor, TEXT("SpaceElevatorParts/"), TEXT("Recipe_SpaceElevatorPart_10")},
	{RecipeKind::FusedFrame, TEXT("Blender/"), TEXT("Recipe_FusedModularFrame")},
	{RecipeKind::CoolingSystem, TEXT("Blender/"), TEXT("Recipe_CoolingSystem")},
	{RecipeKind::Rubber, TEXT("OilRefinery/"), TEXT("Recipe_ResidualRubber")},
	{RecipeKind::Plastic, TEXT("OilRefinery/"), TEXT("Recipe_ResidualPlastic")},
	{RecipeKind::CoolingDevice, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_CoolingDevice")},
	{RecipeKind::HeatFusedFrame, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_HeatFusedFrame")},
	{RecipeKind::RecycledPlastic, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Plastic_1")},
	{RecipeKind::RecycledRubber, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_RecycledRubber")},
	{RecipeKind::AluminumScrap, TEXT("OilRefinery/"), TEXT("Recipe_AluminumScrap")},
	{RecipeKind::Battery, TEXT("Manufacturer/"), TEXT("Recipe_Battery")},
	{RecipeKind::UraniumCell, TEXT("Assembler/"), TEXT("Recipe_UraniumCell")},
	{RecipeKind::NonFissileUranium, TEXT("Blender/"), TEXT("Recipe_NonFissileUranium")},
	{RecipeKind::SuperpositionOscillator, TEXT("QuantumEncoder/"), TEXT("Recipe_SuperpositionOscillator")},
	{RecipeKind::NeuralProcessor, TEXT("QuantumEncoder/"), TEXT("Recipe_TemporalProcessor")},
	{RecipeKind::AiExpansionServer, TEXT("SpaceElevatorParts/"), TEXT("Recipe_SpaceElevatorPart_12")},
	{RecipeKind::CrudePlastic, TEXT("OilRefinery/"), TEXT("Recipe_Plastic")},
	{RecipeKind::CrudeRubber, TEXT("OilRefinery/"), TEXT("Recipe_Rubber")},
	{RecipeKind::ElectrodeScrap, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_ElectroAluminumScrap")},
	{RecipeKind::InstantScrap, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_InstantScrap")},
	{RecipeKind::FertileUranium, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_FertileUranium")},
	{RecipeKind::Diamond, TEXT("HadronCollider/"), TEXT("Recipe_Diamond")},
	{RecipeKind::DarkMatterCrystal, TEXT("HadronCollider/"), TEXT("Recipe_DarkMatter")},
	{RecipeKind::PlutoniumPellet, TEXT("HadronCollider/"), TEXT("Recipe_Plutonium")},
	{RecipeKind::TurboDiamond, TEXT("AlternateRecipes/Alt_Tier9/"), TEXT("Recipe_Alternate_Diamond_Turbo")},
	{RecipeKind::PetroleumDiamond, TEXT("AlternateRecipes/Alt_Tier9/"), TEXT("Recipe_Alternate_Diamond_Petroleum")},
	{RecipeKind::OilDiamond, TEXT("AlternateRecipes/Alt_Tier9/"), TEXT("Recipe_Alternate_Diamond_OilBased")},
	{RecipeKind::CloudyDiamond, TEXT("AlternateRecipes/Alt_Tier9/"), TEXT("Recipe_Alternate_Diamond_Cloudy")},
	{RecipeKind::DarkMatterTrap, TEXT("AlternateRecipes/Alt_Tier9/"), TEXT("Recipe_Alternate_DarkMatter_Trap")},
	{RecipeKind::DarkMatterCrystallization, TEXT("AlternateRecipes/Alt_Tier9/"), TEXT("Recipe_Alternate_DarkMatter_Crystallization")},
	{RecipeKind::WetConcrete, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_WetConcrete")},
	{RecipeKind::SteamedCopperSheet, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_SteamedCopperSheet")},
	{RecipeKind::PureQuartzCrystal, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_PureQuartzCrystal")},
	{RecipeKind::PurifiedQuartz, TEXT("AlternateRecipes/New_Update9_Ingots/"), TEXT("Recipe_Alternate_Quartz_Purified")},
	{RecipeKind::CoatedCable, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_CoatedCable")},
	{RecipeKind::DistilledSilica, TEXT("AlternateRecipes/New_Update9_Ingots/"), TEXT("Recipe_Alternate_Silica_Distilled")},
	{RecipeKind::InstantPlutoniumCell, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_InstantPlutoniumCell")},
	{RecipeKind::ClassicBattery, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_ClassicBattery")},
	{RecipeKind::InfusedUraniumCell, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_UraniumCell_1")},
	{RecipeKind::PureIronIngot, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_PureIronIngot")},
	{RecipeKind::PureCopperIngot, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_PureCopperIngot")},
	{RecipeKind::PureCateriumIngot, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_PureCateriumIngot")},
	{RecipeKind::LeachedIronIngot, TEXT("AlternateRecipes/New_Update9_Ingots/"), TEXT("Recipe_Alternate_IronIngot_Leached")},
	{RecipeKind::LeachedCopperIngot, TEXT("AlternateRecipes/New_Update9_Ingots/"), TEXT("Recipe_Alternate_CopperIngot_Leached")},
	{RecipeKind::LeachedCateriumIngot, TEXT("AlternateRecipes/New_Update9_Ingots/"), TEXT("Recipe_Alternate_CateriumIngot_Leached")},
	{RecipeKind::PetroleumCoke, TEXT("OilRefinery/"), TEXT("Recipe_PetroleumCoke")},
	{RecipeKind::PolymerResin, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_PolymerResin")},
	{RecipeKind::SmokelessPowder, TEXT("Equipment/"), TEXT("Recipe_GunpowderMK2")},
	{RecipeKind::TurboAmmo, TEXT("/Equipment/Rifle/Ammo/"), TEXT("Recipe_CartridgeChaos")},
	{RecipeKind::PowerShard, TEXT("QuantumEncoder/"), TEXT("Recipe_SyntheticPowerShard")},
	{RecipeKind::AlienPowerMatrix, TEXT("QuantumEncoder/"), TEXT("Recipe_AlienPowerFuel")},
	{RecipeKind::FicsoniumRod, TEXT("HadronCollider/"), TEXT("Recipe_FicsoniumFuelRod")},
	{RecipeKind::CompactedCoal, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_EnrichedCoal")},
	{RecipeKind::Fabric, TEXT("Constructor/"), TEXT("Recipe_Fabric")},
	{RecipeKind::RifleAmmo, TEXT("Equipment/"), TEXT("Recipe_Cartridge")},
	{RecipeKind::HomingAmmo, TEXT("/Equipment/Rifle/Ammo/"), TEXT("Recipe_CartridgeSmart")},
	{RecipeKind::StunRebar, TEXT("/Equipment/RebarGun/Ammo/"), TEXT("Recipe_Rebar_Stunshot")},
	{RecipeKind::ShatterRebar, TEXT("/Equipment/RebarGun/Ammo/"), TEXT("Recipe_Rebar_Spreadshot")},
	{RecipeKind::Nobelisk, TEXT("Equipment/"), TEXT("Recipe_Nobelisk")},
	{RecipeKind::GasNobelisk, TEXT("/Equipment/NobeliskDetonator/Ammo/"), TEXT("Recipe_NobeliskGas")},
	{RecipeKind::PulseNobelisk, TEXT("/Equipment/NobeliskDetonator/Ammo/"), TEXT("Recipe_NobeliskShockwave")},
	{RecipeKind::ClusterNobelisk, TEXT("/Equipment/NobeliskDetonator/Ammo/"), TEXT("Recipe_NobeliskCluster")},
	{RecipeKind::GasFilter, TEXT("Equipment/"), TEXT("Recipe_FilterGasMask")},
	{RecipeKind::HazmatFilter, TEXT("Equipment/"), TEXT("Recipe_FilterHazmat")},
	{RecipeKind::ExplosiveRebar, TEXT("/Equipment/RebarGun/Ammo/"), TEXT("Recipe_Rebar_Explosive")},
	{RecipeKind::NukeNobelisk, TEXT("/Equipment/NobeliskDetonator/Ammo/"), TEXT("Recipe_NobeliskNuke")},
	{RecipeKind::SolidBiofuel, TEXT("Constructor/"), TEXT("Recipe_Biofuel")},
	{RecipeKind::IronRebar, TEXT("Equipment/"), TEXT("Recipe_SpikedRebar")},
	{RecipeKind::PolyesterFabric, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_PolyesterFabric")},
	{RecipeKind::TimeCrystal, TEXT("Converter/"), TEXT("Recipe_TimeCrystal")},
	{RecipeKind::FicsiteIngot, TEXT("Converter/"), TEXT("Recipe_FicsiteIngot_Iron")},
	{RecipeKind::AluminumFicsiteIngot, TEXT("Converter/"), TEXT("Recipe_FicsiteIngot_AL")},
	{RecipeKind::CateriumFicsiteIngot, TEXT("Converter/"), TEXT("Recipe_FicsiteIngot_CAT")},
	{RecipeKind::PinkDiamond, TEXT("AlternateRecipes/Alt_Tier9/"), TEXT("Recipe_Alternate_Diamond_Pink")},
	{RecipeKind::IronOre, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Iron_Limestone")},
	{RecipeKind::CopperOre, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Copper_Quartz")},
	{RecipeKind::SulfurCopperOre, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Copper_Sulfur")},
	{RecipeKind::CateriumOre, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Caterium_Copper")},
	{RecipeKind::QuartzCateriumOre, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Caterium_Quartz")},
	{RecipeKind::Coal, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Coal_Iron")},
	// 대체 레시피는 기본 레시피가 읽힌 뒤에야 같은 품목인지 안다.
	{RecipeKind::Charcoal, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Coal_1")},
	{RecipeKind::Biocoal, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Coal_2")},
	{RecipeKind::LimestoneCoal, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Coal_Limestone")},
	{RecipeKind::Limestone, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Limestone_Sulfur")},
	{RecipeKind::RawQuartz, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Quartz_Coal")},
	{RecipeKind::BauxiteRawQuartz, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Quartz_Bauxite")},
	{RecipeKind::Sulfur, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Sulfur_Coal")},
	{RecipeKind::IronSulfur, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Sulfur_Iron")},
	{RecipeKind::Bauxite, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Bauxite_Caterium")},
	{RecipeKind::CopperBauxite, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Bauxite_Copper")},
	{RecipeKind::UraniumOre, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Uranium_Bauxite")},
	{RecipeKind::PortableMiner, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_AutomatedMiner")},
	{RecipeKind::Ficsonium, TEXT("Converter/"), TEXT("Recipe_Ficsonium")},
	{RecipeKind::LiquidFuel, TEXT("OilRefinery/"), TEXT("Recipe_LiquidFuel")},
	{RecipeKind::ResidualFuel, TEXT("OilRefinery/"), TEXT("Recipe_ResidualFuel")},
	{RecipeKind::DilutedFuel, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_DilutedFuel")},
	{RecipeKind::HeavyOilResidue, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_HeavyOilResidue")},
	{RecipeKind::AluminaSolution, TEXT("OilRefinery/"), TEXT("Recipe_AluminaSolution")},
	{RecipeKind::SloppyAlumina, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_SloppyAlumina")},
	{RecipeKind::SulfuricAcid, TEXT("OilRefinery/"), TEXT("Recipe_SulfuricAcid")},
	{RecipeKind::NitricAcid, TEXT("Blender/"), TEXT("Recipe_NitricAcid")},
	{RecipeKind::LiquidBiofuel, TEXT("OilRefinery/"), TEXT("Recipe_LiquidBiofuel")},
	{RecipeKind::TurboFuel, TEXT("AlternateRecipes/Parts/"), TEXT("Recipe_Alternate_Turbofuel")},
	{RecipeKind::TurboHeavyFuel, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_TurboHeavyFuel")},
	{RecipeKind::TurboBlendFuel, TEXT("AlternateRecipes/New_Update4/"), TEXT("Recipe_Alternate_TurboBlendFuel")},
	{RecipeKind::RocketFuel, TEXT("Blender/"), TEXT("Recipe_RocketFuel")},
	{RecipeKind::NitroRocketFuel, TEXT("AlternateRecipes/Alt_Tier9/"), TEXT("Recipe_Alternate_RocketFuel_Nitro")},
	{RecipeKind::IonizedFuel, TEXT("OilRefinery/"), TEXT("Recipe_IonizedFuel")},
	{RecipeKind::DarkIonFuel, TEXT("AlternateRecipes/Alt_Tier9/"), TEXT("Recipe_Alternate_IonizedFuel_Dark")},
	{RecipeKind::DarkMatterResidue, TEXT("Converter/"), TEXT("Recipe_DarkEnergy")},
	{RecipeKind::PhotonicMatter, TEXT("Converter/"), TEXT("Recipe_QuantumEnergy")},
	{RecipeKind::NitrogenGas, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Nitrogen_Bauxite")},
	{RecipeKind::CateriumNitrogenGas, TEXT("Converter/ResourceConversion/"), TEXT("Recipe_Nitrogen_Caterium")},
	{RecipeKind::PackagedWater, TEXT("OilRefinery/"), TEXT("Recipe_PackagedWater")},
	{RecipeKind::PackagedOil, TEXT("OilRefinery/"), TEXT("Recipe_PackagedCrudeOil")},
	{RecipeKind::PackagedResidue, TEXT("OilRefinery/"), TEXT("Recipe_PackagedOilResidue")},
	{RecipeKind::PackagedFuel, TEXT("OilRefinery/"), TEXT("Recipe_Fuel")},
	{RecipeKind::DilutedPackagedFuel, TEXT("AlternateRecipes/New_Update3/"), TEXT("Recipe_Alternate_DilutedPackagedFuel")},
	{RecipeKind::PackagedBiofuel, TEXT("OilRefinery/"), TEXT("Recipe_PackagedBiofuel")},
	{RecipeKind::PackagedTurboFuel, TEXT("OilRefinery/"), TEXT("Recipe_PackagedTurboFuel")},
	{RecipeKind::PackagedAlumina, TEXT("Packager/"), TEXT("Recipe_PackagedAlumina")},
	{RecipeKind::PackagedSulfuricAcid, TEXT("Packager/"), TEXT("Recipe_PackagedSulfuricAcid")},
	{RecipeKind::PackagedNitricAcid, TEXT("Packager/"), TEXT("Recipe_PackagedNitricAcid")},
	{RecipeKind::PackagedNitrogen, TEXT("Packager/"), TEXT("Recipe_PackagedNitrogen")},
	{RecipeKind::PackagedRocketFuel, TEXT("Packager/"), TEXT("Recipe_PackagedRocketFuel")},
	{RecipeKind::PackagedIonizedFuel, TEXT("Packager/"), TEXT("Recipe_PackagedIonizedFuel")},
	{RecipeKind::Water, TEXT("OilRefinery/"), TEXT("Recipe_UnpackageWater")},
	{RecipeKind::CrudeOil, TEXT("OilRefinery/"), TEXT("Recipe_UnpackageOil")},
	{RecipeKind::UnpackedResidue, TEXT("OilRefinery/"), TEXT("Recipe_UnpackageOilResidue")},
	{RecipeKind::UnpackedFuel, TEXT("OilRefinery/"), TEXT("Recipe_UnpackageFuel")},
	{RecipeKind::UnpackedBiofuel, TEXT("OilRefinery/"), TEXT("Recipe_UnpackageBioFuel")},
	{RecipeKind::UnpackedTurboFuel, TEXT("OilRefinery/"), TEXT("Recipe_UnpackageTurboFuel")},
	{RecipeKind::UnpackedAlumina, TEXT("Packager/"), TEXT("Recipe_UnpackageAlumina")},
	{RecipeKind::UnpackedSulfuricAcid, TEXT("Packager/"), TEXT("Recipe_UnpackageSulfuricAcid")},
	{RecipeKind::UnpackedNitricAcid, TEXT("Packager/"), TEXT("Recipe_UnpackageNitricAcid")},
	{RecipeKind::UnpackedNitrogen, TEXT("Packager/"), TEXT("Recipe_UnpackageNitrogen")},
	{RecipeKind::UnpackedRocketFuel, TEXT("Packager/"), TEXT("Recipe_UnpackageRocketFuel")},
	{RecipeKind::UnpackedIonizedFuel, TEXT("Packager/"), TEXT("Recipe_UnpackageIonizedFuel")},
	{RecipeKind::PackagedTurboAmmo, TEXT("/Equipment/Rifle/Ammo/"), TEXT("Recipe_CartridgeChaos_Packaged")},
	{RecipeKind::Biomass, TEXT("Constructor/"), TEXT("Recipe_Biomass_Leaves")},
	{RecipeKind::WoodBiomass, TEXT("Constructor/"), TEXT("Recipe_Biomass_Wood")},
	{RecipeKind::MyceliaBiomass, TEXT("Constructor/"), TEXT("Recipe_Biomass_Mycelia")},
	{RecipeKind::ProteinBiomass, TEXT("Constructor/"), TEXT("Recipe_Biomass_AlienProtein")},
	{RecipeKind::HogProtein, TEXT("Constructor/"), TEXT("Recipe_Protein_Hog")},
	{RecipeKind::SpitterProtein, TEXT("Constructor/"), TEXT("Recipe_Protein_Spitter")},
	{RecipeKind::HatcherProtein, TEXT("Constructor/"), TEXT("Recipe_Protein_Crab")},
	{RecipeKind::StingerProtein, TEXT("Constructor/"), TEXT("Recipe_Protein_Stinger")},
	{RecipeKind::AlienDnaCapsule, TEXT("Constructor/"), TEXT("Recipe_AlienDNACapsule")},
};

struct FFuelSource
{
	RecipeKind Kind;
	const TCHAR* Item;
};

const FFuelSource FuelSources[] = {
	{RecipeKind::FuelPower, TEXT("Resource/Parts/Fuel/Desc_LiquidFuel")},
	{RecipeKind::BiofuelPower, TEXT("Resource/Parts/BioFuel/Desc_LiquidBiofuel")},
	{RecipeKind::TurboFuelPower, TEXT("Resource/Parts/Turbofuel/Desc_LiquidTurboFuel")},
	{RecipeKind::RocketFuelPower, TEXT("Resource/Parts/RocketFuel/Desc_RocketFuel")},
	{RecipeKind::IonizedFuelPower, TEXT("Resource/Parts/IonizedFuel/Desc_IonizedFuel")},
};

// 석탄 말고 석탄 발전기에 넣는 연료.
struct FCoalSource
{
	RecipeKind Kind;
	// 연료를 만드는 레시피. 해제하지 않았으면 발전도 고를 수 없다.
	RecipeKind Maker;
};

const FCoalSource CoalSources[] = {
	{RecipeKind::CompactedCoalPower, RecipeKind::CompactedCoal},
	{RecipeKind::PetroleumCokePower, RecipeKind::PetroleumCoke},
};

struct FRodSource
{
	RecipeKind Kind;
	const TCHAR* Item;
	// 연료봉을 만드는 레시피. 해제하지 않았으면 발전도 고를 수 없다.
	RecipeKind Maker;
};

const FRodSource RodSources[] = {
	{RecipeKind::NuclearPower, TEXT("Resource/Parts/NuclearFuelRod/Desc_NuclearFuelRod"), RecipeKind::UraniumRod},
	{RecipeKind::PlutoniumPower, TEXT("Resource/Parts/PlutoniumFuelRods/Desc_PlutoniumFuelRod"), RecipeKind::PlutoniumRod},
	{RecipeKind::FicsoniumPower, TEXT("Resource/Parts/FicsoniumFuelRod/Desc_FicsoniumFuelRod"), RecipeKind::FicsoniumRod},
};
struct FBurnerSource
{
	RecipeKind Kind;
	const TCHAR* Item;
	// 연료를 만드는 레시피. 없으면 해제를 묻지 않는다.
	std::optional<RecipeKind> Maker;
};

const FBurnerSource BurnerSources[] = {
	{RecipeKind::BiomassPower, TEXT("Resource/Parts/GenericBiomass/Desc_GenericBiomass"), std::nullopt},
	{RecipeKind::SolidBiofuelPower, TEXT("Resource/Parts/BioFuel/Desc_Biofuel"), RecipeKind::SolidBiofuel},
};
struct FStorageSource
{
	RecipeKind Kind;
	Part Building;
};

const FStorageSource StorageSources[] = {
	{RecipeKind::SmallStorage, Part::SmallStorage},
	{RecipeKind::LargeStorage, Part::LargeStorage},
};
// 발전과 보관은 게임에 레시피가 없어 건물에서 읽는다. 하나는 석탄 발전이다.
static_assert(UE_ARRAY_COUNT(RecipeSources) + UE_ARRAY_COUNT(FuelSources) + UE_ARRAY_COUNT(CoalSources) + UE_ARRAY_COUNT(RodSources) + UE_ARRAY_COUNT(BurnerSources) + UE_ARRAY_COUNT(StorageSources) + 1 == RecipeCount);

// 없으면 그 부품을 쓰는 것만 짓지 못한다.
bool IsOptional(Part Kind)
{
	return IsDecor(Kind) || IsRoad(Kind) || Kind == Part::Lift || Generates(Kind) || Kind == Part::Pipe || Kind == Part::PipeJunction || Kind == Part::PipeWallHole || Stores(Kind);
}

// 게임은 유체를 리터로 센다.
constexpr double Litres = 1000.0;

bool IsPoured(TSubclassOf<UFGItemDescriptor> Item)
{
	const EResourceForm Form = UFGItemDescriptor::GetForm(Item);
	return Form == EResourceForm::RF_LIQUID || Form == EResourceForm::RF_GAS;
}

template <typename T>
bool SizeMatches()
{
	const int32 Expected = static_cast<int32>(sizeof(T));
	const int32 Actual = T::StaticClass()->GetStructureSize();
	Step(FString::Printf(TEXT("layout %s header=%d game=%d %s"), *T::StaticClass()->GetName(), Expected, Actual, Expected == Actual ? TEXT("OK") : TEXT("MISMATCH")));
	return Expected == Actual;
}

bool StructMatches(const UScriptStruct& Struct, int32 Expected)
{
	const int32 Actual = Struct.GetStructureSize();
	Step(FString::Printf(TEXT("layout %s header=%d game=%d %s"), *Struct.GetName(), Expected, Actual, Expected == Actual ? TEXT("OK") : TEXT("MISMATCH")));
	return Expected == Actual;
}

bool SignLayoutMatches()
{
	bool bMatches = SizeMatches<AFGBuildableWidgetSign>();
	bMatches &= SizeMatches<UFGSignTypeDescriptor>();
	bMatches &= SizeMatches<AFGIconDatabaseSubsystem>();
	return bMatches && StructMatches(*FPrefabSignData::StaticStruct(), static_cast<int32>(sizeof(FPrefabSignData)));
}

template <typename T>
TSubclassOf<T> LoadGameClass(const FString& Path)
{
	UClass* Class = LoadClass<T>(nullptr, *FString::Printf(TEXT("/Game/FactoryGame/%s.%s_C"), *Path, *FPaths::GetBaseFilename(Path)));
	if (Class == nullptr)
	{
		Step(FString::Printf(TEXT("MISSING CLASS %s"), *Path));
	}
	return Class;
}

// 건물 클래스를 레시피의 산출물에서 얻어야 해체할 때 돌려받는 재료가 실제 건물과 어긋나지 않는다.
FPart LoadPart(const FString& RecipePath)
{
	FPart Result;
	Result.Recipe = LoadGameClass<UFGRecipe>(RecipePath);
	if (Result.Recipe)
	{
		const TArray<FItemAmount> Products = UFGRecipe::GetProducts(Result.Recipe);
		if (Products.Num() > 0 && Products[0].ItemClass && Products[0].ItemClass->IsChildOf<UFGBuildingDescriptor>())
		{
			Result.Class = UFGBuildingDescriptor::GetBuildableClass(TSubclassOf<UFGBuildingDescriptor>(Products[0].ItemClass.Get()));
			Result.Name = UFGItemDescriptor::GetItemName(Products[0].ItemClass);
		}
	}
	if (!Result.IsValid())
	{
		Step(FString::Printf(TEXT("MISSING PART %s"), *RecipePath));
	}
	return Result;
}

double YawOf(Direction Facing)
{
	switch (Facing)
	{
	case Direction::Back: return 0.0;
	case Direction::Right: return 90.0;
	case Direction::Front: return 180.0;
	default: return -90.0;
	}
}

// 에셋마다 앞쪽으로 삼은 축이 다르다.
double AssetYaw(Part Kind)
{
	switch (Kind)
	{
	case Part::Smelter:
	case Part::Constructor:
	case Part::Assembler:
	case Part::Foundry:
	case Part::Manufacturer:
	case Part::ParticleAccelerator:
	case Part::Blender:
	case Part::QuantumEncoder:
	case Part::Converter:
	case Part::Packager:
	case Part::SmallStorage:
	case Part::LargeStorage:
	case Part::Container:
	case Part::Sign:
	case Part::InletSign:
	case Part::OutletSign:
	case Part::StreetLight: return -90.0;
	case Part::GentleRoof:
	case Part::SlopedRoof:
	case Part::SteepRoof:
	case Part::Ramp:
	case Part::RoadRamp:
	case Part::SteepRoadRamp:
	case Part::AsphaltRamp:
	case Part::SteepAsphaltRamp:
	case Part::GentleTriangleHighRight:
	case Part::TriangleHighRight:
	case Part::SteepTriangleHighRight:
	case Part::TrainStation: return 180.0;
	case Part::FreightPlatform:
	case Part::FluidPlatform: return -90.0;
	case Part::OilRefinery:
	case Part::CoalGenerator:
	case Part::NuclearGenerator:
	case Part::BiomassGenerator:
	case Part::PipeJunction: return 90.0;
	case Part::FuelGenerator: return -90.0;
	default: return 0.0;
	}
}

FVector ToLocal(const Vector& Position) { return FVector(Position.X, Position.Y, Position.Z) * Meter; }

FTransform LocalTransform(const Placement& Item)
{
	FVector Local = ToLocal(Item.Position);
	if (Item.Kind == Part::Floor || Item.Kind == Part::AsphaltFloor || Item.Kind == Part::AisleFloor || Item.Kind == Part::ForecourtFloor)
	{
		Local.Z -= FloorHalfHeight;
	}
	const FQuat Turned = FRotator(0.0, YawOf(Item.Facing) + Item.Turn + AssetYaw(Item.Kind), 0.0).Quaternion();
	if (Item.Kind == Part::Barrier)
	{
		constexpr double Long = 4.0;
		return FTransform(FRotationMatrix::MakeFromXY(Turned.GetAxisX(), Turned.GetAxisY() * Long + FVector(0.0, 0.0, Item.Rise)).ToQuat(), Local);
	}
	return FTransform(Turned, Local);
}

// 부품에 직접 칠한 색은 플레이어가 기본 색을 바꿔도 남는다.
void PaintLine(AFGBuildable& Line, Part Kind)
{
	if (Kind != Part::WhiteLine && Kind != Part::YellowLine && Kind != Part::Kerb)
	{
		return;
	}
	const FLinearColor Tint = Kind == Part::WhiteLine ? FLinearColor(0.75f, 0.75f, 0.75f) : Kind == Part::Kerb ? FLinearColor(0.36f, 0.35f, 0.32f) : FLinearColor(0.85f, 0.45f, 0.01f);
	FFactoryCustomizationData Paint;
	Paint.SwatchDesc = LoadClass<UFGFactoryCustomizationDescriptor_Swatch>(nullptr, TEXT("/Game/FactoryGame/Buildable/-Shared/Customization/Swatches/SwatchDesc_Custom.SwatchDesc_Custom_C"));
	Paint.OverrideColorData = FFactoryCustomizationColorSlot(Tint, Tint);
	Line.SetCustomizationData_Native(Paint);
}

FQuat BeamRotation(const FVector& Along)
{
	const bool bUpright = FVector::Parallel(Along.GetSafeNormal(), FVector::UpVector);
	return FRotationMatrix::MakeFromXZ(Along, bUpright ? FVector::ForwardVector : FVector::UpVector).ToQuat();
}

// 모서리 경사로와 곡면 토대도 클래스와 크기 값이 평평한 토대와 같아 이름으로만 가려진다.
bool IsFlatFloor(const UClass& Class)
{
	const FString Name = Class.GetName();
	return Class.IsChildOf<AFGBuildableFoundation>() && (Name.StartsWith(TEXT("Build_Foundation")) || Name.StartsWith(TEXT("Build_Flat_Frame")));
}

// 공개된 함수가 없어 이름으로 찾는 승강기의 값.
struct FLiftFields
{
	explicit FLiftFields(const UClass* Class)
		: Top(FindFProperty<FStructProperty>(Class, TEXT("mTopTransform"))), Snapped(FindFProperty<FArrayProperty>(Class, TEXT("mSnappedPassthroughs"))), MeshHeight(FindFProperty<FFloatProperty>(Class, TEXT("mMeshHeight")))
	{
	}
	bool IsValid() const { return Top != nullptr && Top->Struct == TBaseStructure<FTransform>::Get() && Snapped != nullptr && MeshHeight != nullptr; }

	const FStructProperty* Top;
	const FArrayProperty* Snapped;
	const FFloatProperty* MeshHeight;
};

// 공개된 함수가 없어 이름으로 찾는 플랫폼의 값.
struct FPlatformFields
{
	explicit FPlatformFields(const UClass* Class)
		: Track(FindFProperty<FObjectPropertyBase>(Class, TEXT("mRailroadTrack"))), First(FindFProperty<FObjectPropertyBase>(Class, TEXT("mPlatformConnection0"))), Second(FindFProperty<FObjectPropertyBase>(Class, TEXT("mPlatformConnection1"))), Reversed(FindFProperty<FBoolProperty>(Class, TEXT("mIsOrientationReversed")))
	{
	}
	bool IsValid() const { return Track != nullptr && First != nullptr && Second != nullptr && Reversed != nullptr; }
	UFGTrainPlatformConnection* End(const AFGBuildableTrainPlatform& Platform, bool bSecond) const { return Cast<UFGTrainPlatformConnection>((bSecond ? Second : First)->GetObjectPropertyValue_InContainer(&Platform)); }

	const FObjectPropertyBase* Track;
	const FObjectPropertyBase* First;
	const FObjectPropertyBase* Second;
	const FBoolProperty* Reversed;
};

struct FSignalFields
{
	explicit FSignalFields(const UClass* Class) : Guarded(FindFProperty<FArrayProperty>(Class, TEXT("mGuardedConnections"))), Observed(FindFProperty<FArrayProperty>(Class, TEXT("mObservedConnections"))) {}
	bool IsValid() const { return Holds(Guarded) && Holds(Observed); }
	void Set(AFGBuildableRailroadSignal& Signal, UFGRailroadTrackConnectionComponent& Before, UFGRailroadTrackConnectionComponent& After) const
	{
		Put(*Guarded, Signal, Before);
		Put(*Observed, Signal, After);
	}

private:
	static bool Holds(const FArrayProperty* Field)
	{
		const FObjectPropertyBase* Inner = Field != nullptr ? CastField<FObjectPropertyBase>(Field->Inner) : nullptr;
		return Inner != nullptr && Inner->PropertyClass != nullptr && UFGRailroadTrackConnectionComponent::StaticClass()->IsChildOf(Inner->PropertyClass);
	}
	static void Put(const FArrayProperty& Field, AFGBuildableRailroadSignal& Signal, UFGRailroadTrackConnectionComponent& Joint)
	{
		FScriptArrayHelper Array(&Field, Field.ContainerPtrToValuePtr<void>(&Signal));
		Array.Resize(1);
		CastFieldChecked<FObjectPropertyBase>(Field.Inner)->SetObjectPropertyValue(Array.GetRawPtr(0), &Joint);
	}

	const FArrayProperty* Guarded;
	const FArrayProperty* Observed;
};

bool IsPlatform(Part Kind) { return Kind == Part::TrainStation || IsCargoPlatform(Kind); }

class FSpawner
{
public:
	AFGBlueprintProxy* Bundle = nullptr;

	FSpawner(UWorld& InWorld, const FGameParts& InGame, const FTransform& InSite, FBuildOutcome& InOutcome) : World(InWorld), Game(InGame), Site(InSite), Outcome(InOutcome) {}

	bool Fail(const FString& Problem)
	{
		Step(FString::Printf(TEXT("FAIL %s"), *Problem));
		if (Outcome.Problem.IsEmpty())
		{
			Outcome.Problem = Problem;
		}
		return false;
	}

	// 게임은 건물이 나타날 때 소속된 묶음에 등록한다 → 그 전에 정해야 한다.
	AFGBuildable* Begin(TSubclassOf<AFGBuildable> Class, const FTransform& Transform)
	{
		AFGBuildable* Building = AFGBuildableSubsystem::Get(&World)->BeginSpawnBuildable(Class, Transform);
		if (Building != nullptr && Bundle != nullptr)
		{
			Building->SetBlueprintProxy(Bundle);
		}
		return Building;
	}

	AFGBuildable* Spawn(const FPart& What, const FTransform& Transform, TArray<FBuiltPart>& Into, TFunctionRef<void(AFGBuildable&)> Prepare = [](AFGBuildable&) {})
	{
		AFGBuildable* Building = Begin(What.Class, Transform);
		if (Building == nullptr)
		{
			Fail(FString::Printf(TEXT("spawn %s"), *What.Class->GetName()));
			return nullptr;
		}
		Building->SetBuiltWithRecipe(What.Recipe);
		Into.Add({Building, What.Class, What.Recipe, Transform});
		Prepare(*Building);
		Building->FinishSpawning(Transform);
		return Building;
	}

	FTransform WorldTransform(const FVector& Local, double Yaw) const { return FTransform(FRotator(0.0, Yaw, 0.0), Local) * Site; }

	UFGFactoryConnectionComponent* FindPort(const AFGBuildable& Building, const FVector& WorldPosition, EFactoryConnectionDirection Direction)
	{
		TInlineComponentArray<UFGFactoryConnectionComponent*> Ports(&Building);
		for (UFGFactoryConnectionComponent* Port : Ports)
		{
			if (Port->GetDirection() == Direction && !Port->IsConnected() && FVector::Dist(Port->GetConnectorLocation(), WorldPosition) <= PortTolerance)
			{
				return Port;
			}
		}
		for (const UFGFactoryConnectionComponent* Port : Ports)
		{
			Step(FString::Printf(TEXT("port %s direction=%d connected=%d at=%s wanted=%s"), *Port->GetName(), static_cast<int32>(Port->GetDirection()), Port->IsConnected(),
				*Site.InverseTransformPosition(Port->GetConnectorLocation()).ToString(), *Site.InverseTransformPosition(WorldPosition).ToString()));
		}
		Fail(FString::Printf(TEXT("no port on %s"), *Building.GetName()));
		return nullptr;
	}

	AFGBuildableConveyorBelt* Belt(const FPart& What, const FVector& Start, const FVector& End, AFGBuildable* From, AFGBuildable* To, TArray<FBuiltPart>& Into)
	{
		UFGFactoryConnectionComponent* Out = From != nullptr ? FindPort(*From, Start, EFactoryConnectionDirection::FCD_OUTPUT) : nullptr;
		UFGFactoryConnectionComponent* In = To != nullptr ? FindPort(*To, End, EFactoryConnectionDirection::FCD_INPUT) : nullptr;
		if ((From != nullptr && Out == nullptr) || (To != nullptr && In == nullptr))
		{
			return nullptr;
		}

		// 게임은 잰 길이를 반올림해 세는데 긴 벨트는 조금 짧게 잰다 → 반올림 경계에 걸리면 끝을 1 mm 늘려 계획과 같게 센다.
		FVector Span = End - Start;
		if (const double PerCost = Game.Catalog.BeltMetersPerCost * Meter; PerCost > 0.0 && FMath::Abs(FMath::Frac(Span.Size() / PerCost) - 0.5) < 0.001)
		{
			Span += Span.GetSafeNormal() * 0.1;
		}
		return Lay(What, Start, Span, Span, Span, Out, In, Into);
	}

	// Leave 와 Arrive 는 양 끝에서 곡선이 나아가는 방향이다.
	AFGBuildableConveyorBelt* Lay(const FPart& What, const FVector& Start, const FVector& Span, const FVector& Leave, const FVector& Arrive, UFGFactoryConnectionComponent* Out, UFGFactoryConnectionComponent* In, TArray<FBuiltPart>& Into)
	{
		const FTransform Transform(Start);
		AFGBuildableConveyorBelt* Line = Cast<AFGBuildableConveyorBelt>(Begin(What.Class, Transform));
		if (Line == nullptr)
		{
			Fail(TEXT("spawn belt"));
			return nullptr;
		}
		Line->SetBuiltWithRecipe(What.Recipe);
		Into.Add({Line, What.Class, What.Recipe, Transform});
		TArray<FSplinePointData>& Points = *Line->GetMutableSplinePointData();
		Points.Reset();
		Points.Add(FSplinePointData(FVector::ZeroVector, Leave));
		Points.Add(FSplinePointData(Span, Arrive));
		Line->FinishSpawning(Transform);

		if ((Out != nullptr && !Join(*Out, *Line->GetConnection0())) || (In != nullptr && !Join(*Line->GetConnection1(), *In)))
		{
			return nullptr;
		}
		const auto IsBelt = [](const UFGFactoryConnectionComponent* Port) { return Port != nullptr && Port->GetOwner()->IsA<AFGBuildableConveyorBase>(); };
		if (IsBelt(Out) || IsBelt(In))
		{
			// 게임은 벨트가 들어올 때의 이음만 보고 한 줄로 묶는다.
			Rechain(*Line);
		}
		return Line;
	}

	UFGPipeConnectionComponent* FindPipePort(const AFGBuildable& Building, const FVector& WorldPosition)
	{
		TInlineComponentArray<UFGPipeConnectionComponent*> Ports(&Building);
		for (UFGPipeConnectionComponent* Port : Ports)
		{
			if (!Port->IsConnected() && FVector::Dist(Port->GetConnectorLocation(), WorldPosition) <= PortTolerance)
			{
				return Port;
			}
		}
		Fail(FString::Printf(TEXT("no pipe port on %s at %s"), *Building.GetName(), *Site.InverseTransformPosition(WorldPosition).ToString()));
		return nullptr;
	}

	AFGBuildablePipeline* Pipe(const FVector& Start, const FVector& End, AFGBuildable* From, AFGBuildable* To, TArray<FBuiltPart>& Into)
	{
		UFGPipeConnectionComponent* Out = From != nullptr ? FindPipePort(*From, Start) : nullptr;
		UFGPipeConnectionComponent* In = To != nullptr ? FindPipePort(*To, End) : nullptr;
		if ((From != nullptr && Out == nullptr) || (To != nullptr && In == nullptr))
		{
			return nullptr;
		}
		// 연결구가 모두 부지의 축을 보므로, 옆으로 비껴 가는 파이프도 양 끝은 그 축으로 들고 난다.
		const FVector Span = End - Start;
		const FVector Local = Site.InverseTransformVectorNoScale(Span);
		const FVector Axis = FMath::Abs(Local.X) >= FMath::Abs(Local.Y) ? FVector(FMath::Sign(Local.X), 0.0, 0.0) : FVector(0.0, FMath::Sign(Local.Y), 0.0);
		const FVector Way = Site.TransformVectorNoScale(Axis) * Span.Size();
		return LayPipe(Game.PartOf(Part::Pipe), Start, Span, Way, Way, Out, In, Into);
	}

	// Leave 와 Arrive 는 양 끝에서 곡선이 나아가는 방향이다.
	AFGBuildablePipeline* LayPipe(const FPart& What, const FVector& Start, const FVector& Span, const FVector& Leave, const FVector& Arrive, UFGPipeConnectionComponent* Out, UFGPipeConnectionComponent* In, TArray<FBuiltPart>& Into)
	{
		const FTransform Transform(Start);
		AFGBuildablePipeline* Line = Cast<AFGBuildablePipeline>(Begin(What.Class, Transform));
		if (Line == nullptr)
		{
			Fail(TEXT("spawn pipe"));
			return nullptr;
		}
		Line->SetBuiltWithRecipe(What.Recipe);
		Into.Add({Line, What.Class, What.Recipe, Transform});
		TArray<FSplinePointData>& Points = *Line->GetMutableSplinePointData();
		Points.Reset();
		Points.Add(FSplinePointData(FVector::ZeroVector, Leave));
		Points.Add(FSplinePointData(Span, Arrive));
		Line->FinishSpawning(Transform);
		if ((Out != nullptr && !JoinPipes(*Line->GetPipeConnection0(), *Out)) || (In != nullptr && !JoinPipes(*Line->GetPipeConnection1(), *In)))
		{
			return nullptr;
		}
		return Line;
	}

	// 게임은 유체를 내놓는 연결구에 물으면 파이프도 거절한다.
	bool JoinPipes(UFGPipeConnectionComponent& Pipe, UFGPipeConnectionComponent& Port)
	{
		if (!Pipe.CanConnectTo(&Port))
		{
			return Fail(FString::Printf(TEXT("cannot connect %s (type %d) to %s (type %d)"), *Pipe.GetPathName(), static_cast<int32>(Pipe.GetPipeConnectionType()), *Port.GetPathName(), static_cast<int32>(Port.GetPipeConnectionType())));
		}
		Pipe.SetConnection(&Port);
		return Pipe.IsConnected() && Port.IsConnected() ? true : Fail(TEXT("pipe connection did not hold"));
	}

	// Start 는 물건이 들어오는 끝이고, 물건은 부지에서 Yaw 쪽으로 들어와 Turn 만큼 돌아 나간다.
	AFGBuildableConveyorLift* Lift(const FPart& What, const FVector& Start, double Rise, TArray<FBuiltPart>& Into, double Yaw = 0.0, double Turn = 0.0)
	{
		const FTransform Transform = WorldTransform(Start, Yaw + 180.0);
		AFGBuildableConveyorLift* Line = Cast<AFGBuildableConveyorLift>(Begin(What.Class, Transform));
		if (Line == nullptr)
		{
			Fail(TEXT("spawn lift"));
			return nullptr;
		}
		Line->SetBuiltWithRecipe(What.Recipe);
		Into.Add({Line, What.Class, What.Recipe, Transform});
		const FLiftFields Fields(What.Class.Get());
		*Fields.Top->ContainerPtrToValuePtr<FTransform>(Line) = FTransform(FRotator(0.0, 180.0 + Turn, 0.0), FVector(0.0, 0.0, Rise));
		// 게임은 위아래 끝에 하나씩 자리가 있다고 보고 읽는다.
		FScriptArrayHelper Holes(Fields.Snapped, Fields.Snapped->ContainerPtrToValuePtr<void>(Line));
		if (Holes.Num() < 2)
		{
			Holes.Resize(2);
		}
		Line->FinishSpawning(Transform);
		if (Line->GetConnection0() == nullptr || Line->GetConnection1() == nullptr)
		{
			Fail(TEXT("lift port"));
			return nullptr;
		}
		Step(FString::Printf(TEXT("lift height=%.0f wanted=%.0f upwards=%d"), Line->GetHeight(), FMath::Abs(Rise), Line->IsFlowUpwards()));
		return Line;
	}

	AFGBuildableRailroadTrack* Track(const RailTrack& Plan, TArray<FBuiltPart>& Into)
	{
		const FPart& What = Game.PartOf(Part::RailTrack);
		const FTransform Transform(Site.TransformPosition(ToLocal(Plan.Points.front().At)));
		AFGBuildableRailroadTrack* Line = Cast<AFGBuildableRailroadTrack>(Begin(What.Class, Transform));
		if (Line == nullptr)
		{
			Fail(TEXT("spawn track"));
			return nullptr;
		}
		Line->SetBuiltWithRecipe(What.Recipe);
		Into.Add({Line, What.Class, What.Recipe, Transform});
		TArray<FSplinePointData>& Points = *Line->GetMutableSplinePointData();
		Points.Reset();
		for (const RailPoint& Point : Plan.Points)
		{
			Points.Add(FSplinePointData(Site.TransformPosition(ToLocal(Point.At)) - Transform.GetLocation(), Site.TransformVector(ToLocal(Point.Arrive)), Site.TransformVector(ToLocal(Point.Leave))));
		}
		Line->FinishSpawning(Transform);
		if (Line->GetConnection(0) == nullptr || Line->GetConnection(1) == nullptr)
		{
			Fail(TEXT("track connection"));
			return nullptr;
		}
		return Line;
	}

	// After 는 이음매에서 시작하는 토막이다.
	bool Signal(const SignalPost& Post, const AFGBuildableRailroadTrack& After, TArray<FBuiltPart>& Into)
	{
		UFGRailroadTrackConnectionComponent* Start = After.GetConnection(0);
		if (!Start->IsConnected())
		{
			return Fail(TEXT("signal is not between two tracks"));
		}
		UFGRailroadTrackConnectionComponent* End = Start->GetConnection();
		return PlaceSignal(World, Game, Post.Path, WorldTransform(ToLocal(Post.At), YawOf(Post.Facing)), Post.Ahead ? *End : *Start, Post.Ahead ? *Start : *End, Bundle, Into) ? true : Fail(TEXT("spawn signal"));
	}

	// 배치 도구가 하는 일을 대신한다: 플랫폼의 첫 연결구에서 둘째 연결구로 선로를 깔아 플랫폼에 맡긴다.
	AFGBuildable* Platform(const FPart& What, const FTransform& Transform, bool bReversed, TArray<FBuiltPart>& Into)
	{
		const FPart& Rail = Game.PlatformTrack;
		const FPlatformFields Fields(What.Class);
		AFGBuildableTrainPlatform* Building = Cast<AFGBuildableTrainPlatform>(Begin(What.Class, Transform));
		const UFGTrainPlatformConnection* First = Building != nullptr ? Fields.End(*Building, false) : nullptr;
		const UFGTrainPlatformConnection* Second = Building != nullptr ? Fields.End(*Building, true) : nullptr;
		if (First == nullptr || Second == nullptr)
		{
			if (Building != nullptr)
			{
				Building->Destroy();
			}
			Fail(FString::Printf(TEXT("spawn %s"), *What.Class->GetName()));
			return nullptr;
		}
		const FVector Local = First->GetRelativeLocation();
		const FTransform From(Transform.TransformPosition(Local));
		const FVector Along = Transform.TransformVectorNoScale(Second->GetRelativeLocation() - Local);
		AFGBuildableRailroadTrack* Line = Cast<AFGBuildableRailroadTrack>(AFGBuildableSubsystem::Get(&World)->BeginSpawnBuildable(Rail.Class, From));
		if (Line == nullptr)
		{
			Building->Destroy();
			Fail(TEXT("spawn platform track"));
			return nullptr;
		}
		// 묶음에 넣으면 해체 도구가 해체할 수 없는 조각으로 보고 남긴다. 넣지 않으면 플랫폼과 함께 치운다.
		Line->SetBuiltWithRecipe(Rail.Recipe);
		Line->SetIsOwnedByPlatform(true);
		TArray<FSplinePointData>& Points = *Line->GetMutableSplinePointData();
		Points = {FSplinePointData(FVector::ZeroVector, Along, Along), FSplinePointData(Along, Along, Along)};
		// 치울 때는 거꾸로 돌아 플랫폼이 선로보다 먼저 사라진다.
		Into.Add({Line, Rail.Class, Rail.Recipe, From});
		Line->FinishSpawning(From);
		Building->SetBuiltWithRecipe(What.Recipe);
		Fields.Track->SetObjectPropertyValue_InContainer(Building, Line);
		Fields.Reversed->SetPropertyValue_InContainer(Building, bReversed);
		Into.Add({Building, What.Class, What.Recipe, Transform});
		Building->FinishSpawning(Transform);
		for (const bool bSecond : {false, true})
		{
			const UFGTrainPlatformConnection* End = Fields.End(*Building, bSecond);
			if (End == nullptr || End->GetRailroadConnectionReference() == nullptr)
			{
				Fail(TEXT("platform track"));
				return nullptr;
			}
		}
		return Building;
	}

	// 앞뒤로 맞닿은 두 플랫폼. 선로망은 놓은 순간에만 합쳐지므로 놓자마자 잇는다.
	bool JoinPlatforms(const AFGBuildable& Before, const AFGBuildable& After)
	{
		const auto EndNear = [](const AFGBuildable& Platform, const FVector& Other) {
			const FPlatformFields Fields(Platform.GetClass());
			const AFGBuildableTrainPlatform& Mine = *CastChecked<AFGBuildableTrainPlatform>(&Platform);
			UFGTrainPlatformConnection *First = Fields.End(Mine, false), *Second = Fields.End(Mine, true);
			return FVector::DistSquared(First->GetComponentLocation(), Other) < FVector::DistSquared(Second->GetComponentLocation(), Other) ? First : Second;
		};
		UFGTrainPlatformConnection* From = EndNear(Before, After.GetActorLocation());
		UFGTrainPlatformConnection* To = EndNear(After, Before.GetActorLocation());
		if (!JoinRails(*From->GetRailroadConnectionReference(), *To->GetRailroadConnectionReference()))
		{
			return false;
		}
		// 게임의 함수는 한쪽만 바꾼다.
		From->AttachToConnection(To);
		To->SetConnectedTo(From);
		return From->GetConnectedTo() == To && To->GetConnectedTo() == From ? true : Fail(TEXT("platform connection did not hold"));
	}

	bool JoinRails(UFGRailroadTrackConnectionComponent& From, UFGRailroadTrackConnectionComponent& To)
	{
		const double Gap = FVector::Dist(From.GetConnectorLocation(), To.GetConnectorLocation());
		if (Gap > RailTolerance)
		{
			return Fail(FString::Printf(TEXT("track ends are %.1f cm apart"), Gap));
		}
		From.AddConnection(&To);
		return From.IsConnected() && To.IsConnected() ? true : Fail(TEXT("track connection did not hold"));
	}

	bool Join(UFGFactoryConnectionComponent& From, UFGFactoryConnectionComponent& To)
	{
		if (!From.CanConnectTo(&To))
		{
			return Fail(FString::Printf(TEXT("cannot connect %s to %s"), *From.GetPathName(), *To.GetPathName()));
		}
		From.SetConnection(&To);
		return From.IsConnected() && To.IsConnected() ? true : Fail(TEXT("belt connection did not hold"));
	}

	// 갈라진 채 저장하면 불러올 때 게임이 멈춘다.
	void Rechain(AFGBuildableConveyorBase& Line)
	{
		AFGBuildableSubsystem* Subsystem = AFGBuildableSubsystem::Get(&World);
		Subsystem->RemoveConveyor(&Line);
		Subsystem->AddConveyor(&Line);
	}

	// 이어진 벨트의 가운데를 비우고 Device 를 끼운다.
	bool Cut(const FSplice& Splice, AFGBuildable& Device)
	{
		AFGBuildableConveyorBelt* Belt = Splice.Belt.Get();
		if (Belt == nullptr)
		{
			return Fail(TEXT("belt to cut is gone"));
		}
		AFGBlueprintProxy* Owner = Belt->GetBlueprintProxy();
		const TArray<AFGBuildableConveyorBelt*> Halves = AFGBuildableConveyorBelt::Split(Belt, static_cast<float>((Splice.Offset - SpliceGap / 2.0) * Meter), false);
		if (Halves.Num() != 2 || Halves[0] == nullptr || Halves[1] == nullptr)
		{
			return Fail(TEXT("belt does not split"));
		}
		const int32 Index = Outcome.Cuts.Add({Halves[0], Halves[1]});
		Rebundle(Owner, Halves[0]);
		Rebundle(Owner, Halves[1]);
		const TArray<AFGBuildableConveyorBelt*> Rest = AFGBuildableConveyorBelt::Split(Halves[1], static_cast<float>(SpliceGap * Meter), false);
		if (Rest.Num() != 2 || Rest[0] == nullptr || Rest[1] == nullptr)
		{
			return Fail(TEXT("belt does not split twice"));
		}
		Outcome.Cuts[Index].After = Rest[1];
		Rebundle(Owner, Rest[1]);
		IFGDismantleInterface::Execute_Dismantle(Rest[0]);
		const FVector Ahead = Splice.Site().GetRotation().GetForwardVector() * SplitterPort * Meter;
		const FVector Center = Splice.Site().GetLocation();
		UFGFactoryConnectionComponent* In = FindPort(Device, Center - Ahead, EFactoryConnectionDirection::FCD_INPUT);
		UFGFactoryConnectionComponent* Out = FindPort(Device, Center + Ahead, EFactoryConnectionDirection::FCD_OUTPUT);
		if (In == nullptr || Out == nullptr || !Join(*Halves[0]->GetConnection1(), *In) || !Join(*Out, *Rest[1]->GetConnection0()))
		{
			return false;
		}
		Rechain(*Halves[0]);
		Rechain(*Rest[1]);
		return true;
	}

	bool Cut(const FPipeSplice& Splice, AFGBuildable& Junction)
	{
		AFGBuildablePipeline* Pipe = Splice.Pipe.Get();
		if (Pipe == nullptr)
		{
			return Fail(TEXT("pipe to cut is gone"));
		}
		AFGBlueprintProxy* Owner = Pipe->GetBlueprintProxy();
		const TArray<AFGBuildablePipeline*> Halves = AFGBuildablePipeline::Split(Pipe, static_cast<float>((Splice.Offset - SpliceGap / 2.0) * Meter), false);
		if (Halves.Num() != 2 || Halves[0] == nullptr || Halves[1] == nullptr)
		{
			return Fail(TEXT("pipe does not split"));
		}
		const int32 Index = Outcome.CutPipes.Add({Halves[0], Halves[1]});
		Rebundle(Owner, Halves[0]);
		Rebundle(Owner, Halves[1]);
		const TArray<AFGBuildablePipeline*> Rest = AFGBuildablePipeline::Split(Halves[1], static_cast<float>(SpliceGap * Meter), false);
		if (Rest.Num() != 2 || Rest[0] == nullptr || Rest[1] == nullptr)
		{
			return Fail(TEXT("pipe does not split twice"));
		}
		Outcome.CutPipes[Index].After = Rest[1];
		Rebundle(Owner, Rest[1]);
		IFGDismantleInterface::Execute_Dismantle(Rest[0]);
		const FVector Ahead = Splice.Along() * SplitterPort * Meter;
		const FVector Center = Splice.Site().GetLocation();
		UFGPipeConnectionComponent* First = FindPipePort(Junction, Center - Ahead);
		UFGPipeConnectionComponent* Second = FindPipePort(Junction, Center + Ahead);
		return First != nullptr && Second != nullptr && JoinPipes(*Halves[0]->GetPipeConnection1(), *First) && JoinPipes(*Rest[1]->GetPipeConnection0(), *Second);
	}

	bool Beam(const BeamLine& Item, TArray<FBuiltPart>& Into)
	{
		const FVector From = ToLocal(Item.From);
		const FVector Along = ToLocal(Item.To) - From;
		const FPart& What = Game.PartOf(Item.Kind, Item.Style);
		const FTransform Transform = FTransform(BeamRotation(Along), From) * Site;
		AFGBuildableBeam* Line = Cast<AFGBuildableBeam>(Begin(What.Class, Transform));
		if (Line == nullptr)
		{
			return Fail(TEXT("spawn beam"));
		}
		Line->SetBuiltWithRecipe(What.Recipe);
		Line->SetLength(Along.Size());
		PaintLine(*Line, Item.Kind);
		Into.Add({Line, What.Class, What.Recipe, Transform});
		Line->FinishSpawning(Transform);
		return true;
	}

	// 양면 콘센트에는 연결구가 둘이다.
	static UFGPowerConnectionComponent* PowerPortOf(const AActor& Building, const FVector& Near)
	{
		TInlineComponentArray<UFGPowerConnectionComponent*> Ports(&Building);
		UFGPowerConnectionComponent* Best = nullptr;
		for (UFGPowerConnectionComponent* Port : Ports)
		{
			Best = Best == nullptr || FVector::DistSquared(Port->GetComponentLocation(), Near) < FVector::DistSquared(Best->GetComponentLocation(), Near) ? Port : Best;
		}
		return Best;
	}

	bool Wire(const AActor& From, const AActor& To, const FVector& Start, const FVector& End, TArray<FBuiltPart>& Into)
	{
		UFGPowerConnectionComponent* First = PowerPortOf(From, Start);
		UFGPowerConnectionComponent* Second = PowerPortOf(To, End);
		if (First == nullptr || Second == nullptr || First->GetNumFreeConnections() < 1 || Second->GetNumFreeConnections() < 1)
		{
			return Fail(FString::Printf(TEXT("no free power connection %s -> %s"), *From.GetName(), *To.GetName()));
		}
		const FPart& What = Game.PartOf(Part::PowerLine);
		const FTransform Transform(First->GetComponentLocation());
		AFGBuildableWire* Line = Cast<AFGBuildableWire>(Begin(What.Class, Transform));
		if (Line == nullptr)
		{
			return Fail(TEXT("spawn wire"));
		}
		Line->SetBuiltWithRecipe(What.Recipe);
		Into.Add({Line, What.Class, What.Recipe, Transform});
		const bool bConnected = Line->Connect(First, Second);
		Line->FinishSpawning(Transform);
		return bConnected ? true : Fail(TEXT("wire did not connect"));
	}

	bool LayWire(UFGPowerConnectionComponent& First, UFGPowerConnectionComponent& Second, TArray<FBuiltPart>& Into)
	{
		if (First.GetNumFreeConnections() < 1 || Second.GetNumFreeConnections() < 1)
		{
			return Fail(TEXT("no free power connection"));
		}
		bool bConnected = false;
		Spawn(Game.PartOf(Part::PowerLine), FTransform(First.GetComponentLocation()), Into, [&](AFGBuildable& One) { bConnected = CastChecked<AFGBuildableWire>(&One)->Connect(&First, &Second); });
		return bConnected ? true : Fail(TEXT("power line did not connect"));
	}

	UWorld& World;
	const FGameParts& Game;
	const FTransform Site;
	FBuildOutcome& Outcome;
};

TSoftClassPtr<UFGSignPrefabWidget> LayoutWithNameAndIcon(const TArray<TSoftClassPtr<UFGSignPrefabWidget>>& Layouts)
{
	const TSoftClassPtr<UFGSignPrefabWidget>* Found = Layouts.FindByPredicate([](const TSoftClassPtr<UFGSignPrefabWidget>& Layout) {
		const UClass* Loaded = Layout.LoadSynchronous();
		const UFGSignPrefabWidget* Look = Loaded != nullptr ? Loaded->GetDefaultObject<UFGSignPrefabWidget>() : nullptr;
		return Look != nullptr && Look->bContainsIcon && Look->GetCachedBoundTextElements().Contains(TEXT("Name"));
	});
	return Found != nullptr ? *Found : Layouts[0];
}

struct FSignColors
{
	FLinearColor Text;
	FLinearColor Back;
};

// 아이콘 번호는 세이브마다 다를 수 있어 그림으로 찾는다.
void WriteSign(UWorld& World, AFGBuildable& Building, TSubclassOf<UFGItemDescriptor> Item, const TOptional<FSignColors>& Colors = {})
{
	AFGBuildableWidgetSign* Sign = Cast<AFGBuildableWidgetSign>(&Building);
	const AFGIconDatabaseSubsystem* Icons = AFGIconDatabaseSubsystem::Get(static_cast<const UWorld*>(&World));
	const TSubclassOf<UFGSignTypeDescriptor> Type = Sign != nullptr ? IFGSignInterface::Execute_GetSignTypeDescriptor(Sign) : nullptr;
	const int32 Icon = Icons != nullptr ? Icons->GetIconIDForTexture(UFGItemDescriptor::GetBigIcon(Item)) : INDEX_NONE;
	const TArray<TSoftClassPtr<UFGSignPrefabWidget>> Layouts = Type ? Type.GetDefaultObject()->GetPrefabArray() : TArray<TSoftClassPtr<UFGSignPrefabWidget>>();
	if (Icon == INDEX_NONE || Layouts.IsEmpty())
	{
		Step(FString::Printf(TEXT("sign not written icon=%d layouts=%d"), Icon, Layouts.Num()));
		return;
	}
	const UFGSignTypeDescriptor* Defaults = Type.GetDefaultObject();
	FPrefabSignData Data;
	Sign->GetSignPrefabData(Data);
	Data.PrefabLayout = LayoutWithNameAndIcon(Layouts);
	Data.SignTypeDesc = Type;
	Data.TextElementData.Add(TEXT("Name"), UFGItemDescriptor::GetItemName(Item).ToString());
	Data.TextElementData.Add(TEXT("Other_Text"), FString());
	Data.IconElementData.Add(TEXT("Icon"), Icon);
	Data.ForegroundColor = Colors ? Colors->Text : Defaults->GetDefaultForegroundColor();
	Data.BackgroundColor = Colors ? Colors->Back : Defaults->GetDefaultBackgroundColor();
	Data.AuxiliaryColor = Defaults->GetDefaultAuxiliaryColor();
	Sign->SetPrefabSignData(Data);
	Step(FString::Printf(TEXT("sign written icon=%d layout=%s"), Icon, *Data.PrefabLayout.ToString()));
}

FBox BoundsOf(const Plan& Plan)
{
	FBox Bounds(ForceInit);
	for (const Placement& One : Plan.Placements)
	{
		Bounds += ToLocal(One.Position);
	}
	const double Half = TileMeters / 2.0 * Meter;
	Bounds = Bounds.ExpandBy(FVector(Half, Half, 0.0));
	Bounds.Max.Z = FMath::Max(Bounds.Max.Z, Plan.HeightMeters * Meter);
	return Bounds;
}

AFGBlueprintProxy* MakeBundle(UWorld& World, const FString& Name, const FTransform& Site, const FBox& Bounds)
{
	const FTextProperty* Title = FindFProperty<FTextProperty>(AFGBlueprintProxy::StaticClass(), TEXT("mBlueprintName"));
	const FStructProperty* Size = FindFProperty<FStructProperty>(AFGBlueprintProxy::StaticClass(), TEXT("mLocalBounds"));
	AFGBlueprintProxy* Bundle = Title != nullptr && Size != nullptr ? World.SpawnActorDeferred<AFGBlueprintProxy>(AFGBlueprintProxy::StaticClass(), Site, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn) : nullptr;
	if (Bundle != nullptr)
	{
		Title->SetPropertyValue_InContainer(Bundle, FText::FromString(Name));
		*Size->ContainerPtrToValuePtr<FBox>(Bundle) = Bounds;
		Bundle->FinishSpawning(Site);
	}
	return Bundle;
}

const TArray<FRuntimeBuildableInstanceData>* LightweightsOf(UWorld& World, TSubclassOf<AFGBuildable> Class)
{
	const AFGLightweightBuildableSubsystem* Subsystem = AFGLightweightBuildableSubsystem::Get(&World);
	return Subsystem != nullptr ? Subsystem->GetAllLightweightBuildableInstances().Find(Class) : nullptr;
}

// 한 점에서 갈라지는 빔은 방향으로만 가려진다.
bool IsSamePlace(const FTransform& A, const FTransform& B)
{
	return A.GetLocation().Equals(B.GetLocation(), 0.5) && A.GetRotation().AngularDistance(B.GetRotation()) < 0.01;
}

int32 FindLightweight(UWorld& World, const FBuiltPart& Built)
{
	const TArray<FRuntimeBuildableInstanceData>* Instances = LightweightsOf(World, Built.Class);
	return Instances == nullptr ? INDEX_NONE : Instances->IndexOfByPredicate([&](const FRuntimeBuildableInstanceData& Data) {
		return Data.BuiltWithRecipe != nullptr && IsSamePlace(Data.Transform, Built.Transform);
	});
}

bool IsLiveActor(const FBuiltPart& Built)
{
	return Built.Actor.IsValid() && !Built.Actor->IsActorBeingDestroyed();
}
}

bool FPart::IsValid() const { return Recipe && Class; }

void Step(const FString& Text)
{
	UE_LOG(LogFactoryArchitect, Display, TEXT("%s"), *Text);
	GLog->Flush();
}

bool LayoutMatches()
{
	bool bMatches = SizeMatches<AFGBuildable>();
	bMatches &= SizeMatches<AFGBuildableManufacturer>();
	bMatches &= SizeMatches<AFGBuildableConveyorBelt>();
	bMatches &= SizeMatches<AFGBuildableAttachmentSplitter>();
	bMatches &= SizeMatches<AFGBuildableAttachmentMerger>();
	bMatches &= SizeMatches<AFGBuildableWire>();
	bMatches &= SizeMatches<AFGBuildableFactory>();
	bMatches &= SizeMatches<AFGBuildableFoundation>();
	bMatches &= SizeMatches<AFGBuildableSubsystem>();
	bMatches &= SizeMatches<AFGBlueprintProxy>();
	bMatches &= SizeMatches<AFGLightweightBuildableSubsystem>();
	bMatches &= StructMatches(*FRuntimeBuildableInstanceData::StaticStruct(), static_cast<int32>(sizeof(FRuntimeBuildableInstanceData)));
	bMatches &= SizeMatches<UFGFactoryConnectionComponent>();
	bMatches &= SizeMatches<UFGPowerConnectionComponent>();
	bMatches &= SizeMatches<UFGInventoryComponent>();
	bMatches &= SizeMatches<UFGRecipe>();
	bMatches &= SizeMatches<AFGCentralStorageSubsystem>();
	bMatches &= SizeMatches<AFGRecipeManager>();
	bMatches &= SizeMatches<AFGCharacterPlayer>();
	bMatches &= SizeMatches<AFGPlayerState>();
	return bMatches;
}

bool FGameParts::Load(UWorld& World)
{
	Items.Reset();
	Catalog = FactoryArchitect::Catalog();
	bool bLoaded = true;
	const auto ItemIdOf = [&](TSubclassOf<UFGItemDescriptor> Item) { return static_cast<ItemId>(Items.AddUnique(Item)); };

	Parts.Reset();
	Parts.SetNum(static_cast<int32>(Styles().size() * PartCount));
	const bool bUseSign = SignLayoutMatches();
	const bool bUseLight = SizeMatches<AFGBuildableLightSource>();
	const bool bUseFloodlight = bUseLight && SizeMatches<AFGBuildableFloodlight>();
	const bool bUseLift = SizeMatches<AFGBuildableConveyorLift>();
	const bool bUsePower = SizeMatches<AFGBuildableGeneratorFuel>() && SizeMatches<AFGBuildablePipeline>() && SizeMatches<UFGPipeConnectionComponent>();
	const bool bUseRail = SizeMatches<AFGBuildableRailroadTrack>() && SizeMatches<UFGRailroadTrackConnectionComponent>();
	const bool bUseSignal = bUseRail && SizeMatches<AFGBuildableRailroadSignal>();
	const bool bUseBeam = SizeMatches<AFGBuildableBeam>() && StructMatches(*FBuildableBeamLightweightData::StaticStruct(), static_cast<int32>(sizeof(FBuildableBeamLightweightData)));
	const bool bUseStation = bUseRail && SizeMatches<AFGBuildableTrainPlatform>() && SizeMatches<UFGTrainPlatformConnection>();
	const auto IsBeam = [](Part Kind) { return Kind == Part::Beam || Kind == Part::ConcreteBeam || Kind == Part::CableBeam || Kind == Part::Brace || Kind == Part::WhiteLine || Kind == Part::YellowLine || Kind == Part::Girder || Kind == Part::Kerb; };
	const bool bUsePaint = StructMatches(*FFactoryCustomizationData::StaticStruct(), static_cast<int32>(sizeof(FFactoryCustomizationData)));
	const auto LoadInto = [&](std::size_t Style, Part Kind, const TCHAR* Recipe) {
		const std::size_t Slot = SlotOf(Style, Kind);
		FPart& Target = Parts[static_cast<int32>(Slot)];
		const bool bUsable = ((Kind != Part::Sign && Kind != Part::InletSign && Kind != Part::OutletSign) || bUseSign) && (Kind != Part::CeilingLight || bUseLight) && (Kind != Part::Floodlight || bUseFloodlight) && (Kind != Part::Lift || bUseLift) && (Kind != Part::RailTrack || bUseRail) && ((Kind != Part::RailSignal && Kind != Part::PathSignal) || bUseSignal) && (!IsBeam(Kind) || bUseBeam) && ((Kind != Part::WhiteLine && Kind != Part::YellowLine && Kind != Part::Kerb) || bUsePaint) && ((Kind != Part::CoalGenerator && Kind != Part::NuclearGenerator && Kind != Part::BiomassGenerator && Kind != Part::Pipe && Kind != Part::PipeJunction) || bUsePower);
		Target = bUsable ? LoadPart(Recipe) : FPart();
		if (!Target.IsValid())
		{
			Target = FPart();
			bLoaded &= Style != 0 || IsOptional(Kind);
			return;
		}
		for (const FItemAmount& Cost : UFGRecipe::GetIngredients(&World, Target.Recipe))
		{
			Catalog.Cost[Slot].push_back({ItemIdOf(Cost.ItemClass), Cost.Amount});
			Step(FString::Printf(TEXT("cost %s %s x%d"), Recipe, *Cost.ItemClass->GetName(), Cost.Amount));
		}
	};
	for (const FPartSource& Source : EquipmentSources)
	{
		LoadInto(0, Source.Kind, Source.Recipe);
	}
	for (std::size_t Style = 0; Style < Styles().size(); ++Style)
	{
		for (const StylePart& Source : Styles()[Style].Parts)
		{
			LoadInto(Style, Source.Kind, Source.Recipe);
		}
	}
	// 조립 레시피의 재료 순서는 레인 순서와 다를 수 있어 품목으로 맞추고, 재료와 양의 짝이 어긋나지 않게 재료도 같은 순서로 놓는다.
	const auto InputsOf = [this](RecipeKind Kind, TArray<FItemAmount>& In) -> TArray<double> {
		const auto AmountMadeBy = [&](RecipeKind Maker) {
			const TSubclassOf<UFGItemDescriptor> Item = Made[static_cast<std::size_t>(Maker)];
			const FItemAmount* Found = In.FindByPredicate([&](const FItemAmount& Each) { return Item && Each.ItemClass == Item; });
			return Found != nullptr ? static_cast<double>(Found->Amount) : 0.0;
		};
		for (std::size_t Item = 0; Item < ProductCount; ++Item)
		{
			const FactoryArchitect::Production Making = ProductionOf({static_cast<Product>(Item)});
			const auto Assembly = std::find(Making.Assemblies.begin(), Making.Assemblies.end(), Kind);
			if (Assembly != Making.Assemblies.end())
			{
				const auto [Before, Side] = IngredientsOf(Making, static_cast<std::size_t>(Assembly - Making.Assemblies.begin()));
				const TArray<double> Amounts = {AmountMadeBy(Before), AmountMadeBy(Side)};
				if (In.Num() != 2 || Amounts[0] <= 0.0 || Amounts[1] <= 0.0)
				{
					return {};
				}
				if (In[0].ItemClass != Made[static_cast<std::size_t>(Before)])
				{
					In.Swap(0, 1);
				}
				return Amounts;
			}
		}
		TArray<double> Amounts;
		if (In.Num() == FactsOf(Kind).OutsideInputs)
		{
			for (const FItemAmount& Each : In)
			{
				if (IsPoured(Each.ItemClass) != IsFluid({Kind, static_cast<std::size_t>(Amounts.Num()), 0.0}))
				{
					return {};
				}
				Amounts.Add(IsPoured(Each.ItemClass) ? Each.Amount / Litres : Each.Amount);
			}
		}
		return Amounts;
	};
	// 표는 기계와 재료를 만드는 단계를 정해 두었다 → 게임의 값이 다르면 배치와 맞지 않는다.
	const auto MatchesFacts = [this](RecipeKind Kind, const TArray<FItemAmount>& In, TSubclassOf<UFGItemDescriptor> Out) {
		const RecipeFacts& Facts = FactsOf(Kind);
		const bool bSameItem = Out == Made[static_cast<std::size_t>(Facts.Base)];
		const bool bFed = !Facts.Before || In[0].ItemClass == Made[static_cast<std::size_t>(*Facts.Before)];
		return bSameItem && bFed && UFGRecipe::GetProducedIn(Recipes[static_cast<std::size_t>(Kind)]).Contains(PartOf(Facts.Machine).Class.Get());
	};
	const auto MatchesParts = [this](RecipeKind Kind, const TArray<FItemAmount>& In) {
		const std::optional<PartMakers> Makers = PartsOf(Kind);
		const auto IsUsed = [&](RecipeKind Maker) { return In.ContainsByPredicate([&](const FItemAmount& Each) { return Each.ItemClass == Made[static_cast<std::size_t>(Maker)]; }); };
		return !Makers || (In.Num() == 2 && IsUsed(Makers->Front) && IsUsed(Makers->Side));
	};
	for (const FRecipeSource& Source : RecipeSources)
	{
		const std::size_t Index = static_cast<std::size_t>(Source.Kind);
		Production[Index] = {};
		Recipes[Index] = LoadGameClass<UFGRecipe>((*Source.Folder == TEXT('/') ? FString(Source.Folder + 1) : TEXT("Recipes/") + FString(Source.Folder)) + Source.Recipe);
		if (!Recipes[Index])
		{
			bLoaded &= IsAlternate(Source.Kind);
			continue;
		}
		TArray<FItemAmount> In = UFGRecipe::GetIngredients(&World, Recipes[Index]);
		// 게임은 유체를 먼저 적기도 한다. 벨트 입구가 왼쪽에 오는 배치에 맞춘다.
		In.StableSort([](const FItemAmount& A, const FItemAmount& B) { return !IsPoured(A.ItemClass) && IsPoured(B.ItemClass); });
		const TArray<FItemAmount> Out = UFGRecipe::GetProducts(Recipes[Index]);
		const TArray<double> Amounts = InputsOf(Source.Kind, In);
		const RecipeFacts& Facts = FactsOf(Source.Kind);
		const auto CountOf = [](const FItemAmount& One) { return IsPoured(One.ItemClass) ? One.Amount / Litres : One.Amount; };
		const bool bMatchesOut = Out.Num() == (Facts.GivesByproduct ? 2 : 1) && IsPoured(Out[0].ItemClass) == Facts.MakesFluid && (!Facts.GivesByproduct || IsPoured(Out[1].ItemClass) != Facts.MakesFluid);
		if (In.IsEmpty() != (Facts.OutsideInputs == 0) || Amounts.IsEmpty() != In.IsEmpty() || !bMatchesOut || !MatchesParts(Source.Kind, In) || (IsAlternate(Source.Kind) && !MatchesFacts(Source.Kind, In, Out[0].ItemClass)))
		{
			Step(FString::Printf(TEXT("unexpected recipe %s"), Source.Recipe));
			Recipes[Index] = nullptr;
			bLoaded &= IsAlternate(Source.Kind);
			continue;
		}
		Made[Index] = Out[0].ItemClass;
		Used[Index] = In.IsEmpty() ? nullptr : In[0].ItemClass;
		if (In.Num() > 1)
		{
			UsedSecond[Index] = In[1].ItemClass;
		}
		const auto AmountAt = [&](int32 Input) { return Amounts.IsValidIndex(Input) ? Amounts[Input] : 0.0; };
		UsedMore[Index].Reset();
		for (int32 Input = 2; Input < Amounts.Num(); ++Input)
		{
			UsedMore[Index].Add(In[Input].ItemClass);
		}
		Production[Index] = ProductionRecipe{UFGRecipe::GetManufacturingDuration(Recipes[Index]), AmountAt(0), CountOf(Out[0]), AmountAt(1), {AmountAt(2), AmountAt(3)}};
		if (const Part Machine = Facts.Machine; Machine == Part::ParticleAccelerator || Machine == Part::QuantumEncoder || Machine == Part::Converter)
		{
			const UFGRecipe* Recipe = Recipes[Index].GetDefaultObject();
			Production[Index].Megawatts = Recipe->GetPowerConsumptionConstant() + Recipe->GetPowerConsumptionFactor();
		}
		if (Facts.GivesByproduct)
		{
			Byproducts[Index] = Out[1].ItemClass;
			Production[Index].ByproductPerCycle = CountOf(Out[1]);
		}
		if (const std::optional<PartMakers> Makers = PartsOf(Source.Kind); Makers && Facts.OutsideInputs > 1)
		{
			Production[Index].SidePartFirst = In[0].ItemClass == Made[static_cast<std::size_t>(Makers->Side)];
		}
	}
	if (!bLoaded)
	{
		return false;
	}

	const auto MegawattsOf = [&](Part Kind) {
		const AFGBuildableFactory* Machine = Cast<AFGBuildableFactory>(PartOf(Kind).Class.GetDefaultObject());
		return Machine != nullptr ? Machine->GetProducingPowerConsumptionBase() : 0.0f;
	};
	Catalog.SmelterMegawatts = MegawattsOf(Part::Smelter);
	Catalog.ConstructorMegawatts = MegawattsOf(Part::Constructor);
	Catalog.AssemblerMegawatts = MegawattsOf(Part::Assembler);
	Catalog.FoundryMegawatts = MegawattsOf(Part::Foundry);
	Catalog.ManufacturerMegawatts = MegawattsOf(Part::Manufacturer);
	Catalog.BlenderMegawatts = MegawattsOf(Part::Blender);
	Catalog.RefineryMegawatts = MegawattsOf(Part::OilRefinery);
	Catalog.PackagerMegawatts = MegawattsOf(Part::Packager);
	LoadBoosts(World);
	for (const auto& [Kind, Megawatts] : {std::pair(Part::CeilingLight, &Catalog.LightMegawatts), std::pair(Part::Floodlight, &Catalog.FloodlightMegawatts)})
	{
		FPart& Light = Parts[static_cast<int32>(SlotOf(0, Kind))];
		if (!Light.IsValid())
		{
			continue;
		}
		if (const FFloatProperty* Power = FindFProperty<FFloatProperty>(Light.Class, TEXT("mPowerConsumption")))
		{
			*Megawatts = Power->GetPropertyValue_InContainer(Light.Class.GetDefaultObject());
		}
		else
		{
			Step(TEXT("light power is unknown"));
			Light = FPart();
		}
	}
	if (FPart& Lift = Parts[static_cast<int32>(SlotOf(0, Part::Lift))]; Lift.IsValid())
	{
		const FLiftFields Fields(Lift.Class.Get());
		if (Lift.Class->IsChildOf<AFGBuildableConveyorLift>() && Fields.IsValid())
		{
			Catalog.LiftMetersPerCost = Fields.MeshHeight->GetPropertyValue_InContainer(Lift.Class.GetDefaultObject()) / Meter;
		}
		else
		{
			Step(TEXT("lift structure is unknown"));
			Lift = FPart();
		}
	}
	if (FPart& Rail = Parts[static_cast<int32>(SlotOf(0, Part::RailTrack))]; Rail.IsValid())
	{
		const AFGBuildableRailroadTrack* Track = Cast<AFGBuildableRailroadTrack>(Rail.Class.GetDefaultObject());
		Catalog.RailMetersPerCost = Track != nullptr ? Track->GetMeshLength() / Meter : 0.0;
		if (Catalog.RailMetersPerCost <= 0.0)
		{
			Step(TEXT("track structure is unknown"));
			Rail = FPart();
		}
	}
	for (const Part Kind : {Part::RailSignal, Part::PathSignal})
	{
		if (FPart& Signal = Parts[static_cast<int32>(SlotOf(0, Kind))]; Signal.IsValid() && (!Signal.Class->IsChildOf<AFGBuildableRailroadSignal>() || !FSignalFields(Signal.Class).IsValid()))
		{
			Step(TEXT("signal structure is unknown"));
			Signal = FPart();
		}
	}
	LoadStation(bUseStation);
	std::vector<std::size_t> BeamSlots = {SlotOf(0, Part::Beam), SlotOf(0, Part::ConcreteBeam), SlotOf(0, Part::CableBeam), SlotOf(0, Part::WhiteLine), SlotOf(0, Part::YellowLine), SlotOf(0, Part::Girder), SlotOf(0, Part::Kerb)};
	for (std::size_t Style = 0; Style < Styles().size(); ++Style)
	{
		BeamSlots.push_back(SlotOf(Style, Part::Brace));
	}
	for (const std::size_t Slot : BeamSlots)
	{
		FPart& Beam = Parts[static_cast<int32>(Slot)];
		const FFloatProperty* Unit = Beam.IsValid() && Beam.Class->IsChildOf<AFGBuildableBeam>() ? FindFProperty<FFloatProperty>(Beam.Class, TEXT("mLengthPerCost")) : nullptr;
		const double Meters = Unit != nullptr ? Unit->GetPropertyValue_InContainer(Beam.Class.GetDefaultObject()) / Meter : 0.0;
		// 재료는 한 단위 길이로 세므로 단위가 다른 빔은 쓰지 않는다.
		if (Meters <= 0.0 || (Catalog.BeamMetersPerCost > 0.0 && Meters != Catalog.BeamMetersPerCost))
		{
			Step(TEXT("beam structure is unknown"));
			Beam = FPart();
			continue;
		}
		Catalog.BeamMetersPerCost = Meters;
	}
	LoadPipe();
	LoadPower();
	LoadFuelPower();
	LoadNuclearPower();
	LoadBiomassPower();
	LoadStorage();
	LoadRecipeItems();
	const AFGBuildableConveyorBelt* Belt = Cast<AFGBuildableConveyorBelt>(PartOf(Part::Belt).Class.GetDefaultObject());
	const AFGBuildableWire* Line = Cast<AFGBuildableWire>(PartOf(Part::PowerLine).Class.GetDefaultObject());
	if (Belt == nullptr || Line == nullptr)
	{
		return false;
	}
	// 벨트 속력은 분당 운반량의 두 배로 저장된다.
	Catalog.BeltPerMinute = Belt->GetSpeed() / 2.0;
	Catalog.BeltMetersPerCost = Belt->GetMeshLength() / Meter;
	LoadFasterBelts(World);
	LoadMiners(World);
	LoadPoles(World);
	LoadPurities(World);
	LoadGuide(World);
	Catalog.PowerLineMetersPerCost = Line->mLengthPerCost / Meter;
	WireMeters = Line->mMaxLength / Meter;
	Step(FString::Printf(TEXT("catalog smelter=%.1fMW constructor=%.1fMW assembler=%.1fMW foundry=%.1fMW manufacturer=%.1fMW light=%.1fMW belt=%.1f/min beltUnit=%.1fm wireUnit=%.1fm liftUnit=%.1fm"), Catalog.SmelterMegawatts, Catalog.ConstructorMegawatts, Catalog.AssemblerMegawatts, Catalog.FoundryMegawatts, Catalog.ManufacturerMegawatts, Catalog.LightMegawatts, Catalog.BeltPerMinute,
		Catalog.BeltMetersPerCost, Catalog.PowerLineMetersPerCost, Catalog.LiftMetersPerCost));
	return true;
}

void FGameParts::LoadRecipeItems()
{
	const TSubclassOf<UFGItemDescriptor> Water = LoadGameClass<UFGItemDescriptor>(TEXT("Resource/RawResources/Water/Desc_Water"));
	const auto IdOf = [&](TSubclassOf<UFGItemDescriptor> Item) {
		if (!Item)
		{
			return NoItem;
		}
		const ItemId Id = static_cast<ItemId>(Items.AddUnique(Item));
		if (Catalog.Sources.size() <= Id)
		{
			Catalog.Sources.resize(Id + 1, ItemSource::Crafted);
		}
		Catalog.Sources[Id] = IsMined(Item) ? ItemSource::Mined : Item == Water ? ItemSource::Water : IsPoured(Item) && Item->IsChildOf<UFGResourceDescriptor>() ? ItemSource::Fluid : ItemSource::Crafted;
		return Id;
	};
	for (std::size_t Index = 0; Index < RecipeCount; ++Index)
	{
		RecipeItems& One = Catalog.Items[Index];
		One = {{IdOf(Used[Index]), IdOf(UsedSecond[Index]), NoItem, NoItem}, IdOf(Made[Index]), IdOf(Byproducts[Index] ? Byproducts[Index] : Waste[Index])};
		for (int32 More = 0; More < FMath::Min(UsedMore[Index].Num(), 2); ++More)
		{
			One.In[More + 2] = IdOf(UsedMore[Index][More]);
		}
	}
}

void FGameParts::LoadStation(bool bUsable)
{
	PlatformTrack = bUsable ? LoadPart(TEXT("Recipes/Buildings/Recipe_RailroadTrackIntegrated")) : FPart();
	const bool bTrack = PlatformTrack.IsValid() && PlatformTrack.Class->IsChildOf<AFGBuildableRailroadTrack>();
	for (const Part Kind : {Part::TrainStation, Part::FreightPlatform, Part::FluidPlatform})
	{
		FPart& Platform = Parts[static_cast<int32>(SlotOf(0, Kind))];
		if (Platform.IsValid() && (!bTrack || !Platform.Class->IsChildOf<AFGBuildableTrainPlatform>() || !FPlatformFields(Platform.Class).IsValid()))
		{
			Step(TEXT("platform structure is unknown"));
			Platform = FPart();
		}
	}
}

void FGameParts::LoadPipe()
{
	FPart& Pipe = Parts[static_cast<int32>(SlotOf(0, Part::Pipe))];
	if (!Pipe.IsValid())
	{
		return;
	}
	const AFGBuildablePipeline* Line = Cast<AFGBuildablePipeline>(Pipe.Class.GetDefaultObject());
	Catalog.PipeMetersPerCost = Line != nullptr ? Line->GetMeshLength() * AFGBuildablePipeBase::PIPE_COST_LENGTH_MULTIPLIER / Meter : 0.0;
	Catalog.PipePerMinute = Line != nullptr ? Line->GetFlowLimit() * 60.0 : 0.0;
	if (Catalog.PipeMetersPerCost <= 0.0 || Catalog.PipePerMinute <= 0.0)
	{
		Step(TEXT("pipe structure is unknown"));
		Pipe = FPart();
		return;
	}
	const UFGFactorySettings* Settings = SizeMatches<UFGFactorySettings>() ? UFGFactorySettings::Get() : nullptr;
	PipeLift = Settings != nullptr ? Settings->mAddedPipeProductionPressure : 0.0;
	bPipeLinks = SizeMatches<AFGBuildablePipelinePump>() && SizeMatches<AFGBuildableResourceExtractor>();
	Step(FString::Printf(TEXT("pipe %.1f/min unit %.1fm lift %.1fm"), Catalog.PipePerMinute, Catalog.PipeMetersPerCost, PipeLift));
}

void FGameParts::LoadPower()
{
	const std::size_t Index = static_cast<std::size_t>(RecipeKind::CoalPower);
	Production[Index] = ProductionRecipe();
	for (const FCoalSource& Source : CoalSources)
	{
		Production[static_cast<std::size_t>(Source.Kind)] = {};
		Recipes[static_cast<std::size_t>(Source.Kind)] = nullptr;
	}
	ExtractorPerMinute = 0.0;
	FPart& Generator = Parts[static_cast<int32>(SlotOf(0, Part::CoalGenerator))];
	if (!Generator.IsValid())
	{
		return;
	}
	const AFGBuildableGeneratorFuel* Burner = Cast<AFGBuildableGeneratorFuel>(Generator.Class.GetDefaultObject());
	const TSubclassOf<UFGItemDescriptor> Coal = LoadGameClass<UFGItemDescriptor>(TEXT("Resource/RawResources/Coal/Desc_Coal"));
	const TSubclassOf<AFGBuildableWaterPump> Extractor = LoadGameClass<AFGBuildableWaterPump>(TEXT("Buildable/Factory/WaterPump/Build_WaterPump"));
	const FFloatProperty* Ratio = FindFProperty<FFloatProperty>(Generator.Class, TEXT("mSupplementalToPowerRatio"));
	const double Megawatts = Burner != nullptr ? Burner->GetDefaultPowerProductionCapacity() : 0.0;
	const double Energy = Coal ? UFGItemDescriptor::GetEnergyValue(Coal) : 0.0;
	const double PumpSeconds = Extractor ? Extractor.GetDefaultObject()->GetDefaultExtractCycleTime() : 0.0;
	if (Ratio == nullptr || Megawatts <= 0.0 || Energy <= 0.0 || !PartOf(Part::Pipe).IsValid() || PumpSeconds <= 0.0 || !Burner->GetSupplementalResourceClass())
	{
		Step(TEXT("generator structure is unknown"));
		Generator = FPart();
		return;
	}
	Used[Index] = Coal;
	UsedSecond[Index] = Burner->GetSupplementalResourceClass();
	Made[Index] = UFGRecipe::GetProducts(Generator.Recipe)[0].ItemClass;
	const double WaterPerEnergy = Ratio->GetPropertyValue_InContainer(Burner) / Litres;
	Production[Index] = ProductionRecipe{Energy / Megawatts, 1.0, Megawatts, Energy * WaterPerEnergy};
	for (const FCoalSource& Source : CoalSources)
	{
		const std::size_t Other = static_cast<std::size_t>(Source.Kind);
		const std::size_t Maker = static_cast<std::size_t>(Source.Maker);
		const TSubclassOf<UFGItemDescriptor> Fuel = Recipes[Maker] ? Made[Maker] : nullptr;
		const double Heat = Fuel ? UFGItemDescriptor::GetEnergyValue(Fuel) : 0.0;
		if (Heat <= 0.0 || IsPoured(Fuel) || !Burner->GetDefaultFuelClasses().Contains(TSoftClassPtr<UFGItemDescriptor>(Fuel)))
		{
			Step(FString::Printf(TEXT("unexpected coal generator fuel %d"), static_cast<int32>(Source.Kind)));
			continue;
		}
		Used[Other] = Fuel;
		UsedSecond[Other] = UsedSecond[Index];
		Made[Other] = Made[Index];
		Recipes[Other] = Recipes[Maker];
		Production[Other] = ProductionRecipe{Heat / Megawatts, 1.0, Megawatts, Heat * WaterPerEnergy};
		Step(FString::Printf(TEXT("coal generator fuel %s every %.2fs water %.2f"), *Fuel->GetName(), Production[Other].DurationSeconds, Production[Other].SecondInputPerCycle));
	}
	ExtractorPerMinute = Extractor.GetDefaultObject()->GetNumExtractedItemsPerCycle() / Litres / PumpSeconds * 60.0;
	Step(FString::Printf(TEXT("power %.1fMW coal every %.2fs water %.2f extractor %.1f/min pipeUnit=%.1fm"), Megawatts, Production[Index].DurationSeconds, Production[Index].SecondInputPerCycle, ExtractorPerMinute, Catalog.PipeMetersPerCost));
}

void FGameParts::LoadFuelPower()
{
	FPart& Generator = Parts[static_cast<int32>(SlotOf(0, Part::FuelGenerator))];
	const AFGBuildableGeneratorFuel* Burner = Generator.IsValid() ? Cast<AFGBuildableGeneratorFuel>(Generator.Class.GetDefaultObject()) : nullptr;
	const double Megawatts = Burner != nullptr ? Burner->GetDefaultPowerProductionCapacity() : 0.0;
	for (const FFuelSource& Source : FuelSources)
	{
		const std::size_t Index = static_cast<std::size_t>(Source.Kind);
		Production[Index] = {};
		const TSubclassOf<UFGItemDescriptor> Fuel = LoadGameClass<UFGItemDescriptor>(Source.Item);
		const double Energy = Fuel ? UFGItemDescriptor::GetEnergyValue(Fuel) * Litres : 0.0;
		if (Megawatts <= 0.0 || Energy <= 0.0 || !IsPoured(Fuel) || !Burner->GetDefaultFuelClasses().Contains(TSoftClassPtr<UFGItemDescriptor>(Fuel)) || Burner->GetSupplementalResourceClass())
		{
			Step(FString::Printf(TEXT("unexpected fuel %s"), Source.Item));
			continue;
		}
		Used[Index] = Fuel;
		Made[Index] = UFGRecipe::GetProducts(Generator.Recipe)[0].ItemClass;
		Production[Index] = ProductionRecipe{Energy / Megawatts, 1.0, Megawatts};
		Step(FString::Printf(TEXT("fuel %s %.1fMW one m3 every %.2fs"), *Fuel->GetName(), Megawatts, Production[Index].DurationSeconds));
	}
	if (Production[static_cast<std::size_t>(RecipeKind::FuelPower)].DurationSeconds <= 0.0)
	{
		Generator = FPart();
	}
}

void FGameParts::LoadNuclearPower()
{
	FPart& Generator = Parts[static_cast<int32>(SlotOf(0, Part::NuclearGenerator))];
	const AFGBuildableGeneratorFuel* Burner = Generator.IsValid() ? Cast<AFGBuildableGeneratorFuel>(Generator.Class.GetDefaultObject()) : nullptr;
	const FFloatProperty* Ratio = Burner != nullptr ? FindFProperty<FFloatProperty>(Generator.Class, TEXT("mSupplementalToPowerRatio")) : nullptr;
	const double Megawatts = Burner != nullptr ? Burner->GetDefaultPowerProductionCapacity() : 0.0;
	for (const FRodSource& Source : RodSources)
	{
		const std::size_t Index = static_cast<std::size_t>(Source.Kind);
		const std::size_t Maker = static_cast<std::size_t>(Source.Maker);
		Production[Index] = {};
		Recipes[Index] = nullptr;
		Waste[Index] = nullptr;
		const TSubclassOf<UFGItemDescriptor> Rod = LoadGameClass<UFGItemDescriptor>(Source.Item);
		const double Energy = Rod ? UFGItemDescriptor::GetEnergyValue(Rod) : 0.0;
		if (Ratio == nullptr || Megawatts <= 0.0 || Energy <= 0.0 || !Rod->IsChildOf<UFGItemDescriptorNuclearFuel>() || !Recipes[Maker] || Made[Maker] != Rod || !Burner->GetDefaultFuelClasses().Contains(TSoftClassPtr<UFGItemDescriptor>(Rod)) || !Burner->GetSupplementalResourceClass())
		{
			Step(FString::Printf(TEXT("unexpected fuel rod %s"), Source.Item));
			continue;
		}
		const TSubclassOf<UFGItemDescriptorNuclearFuel> Fuel(Rod.Get());
		const TSubclassOf<UFGItemDescriptor> Spent = UFGItemDescriptorNuclearFuel::GetSpentFuelClass(Fuel);
		Used[Index] = Rod;
		UsedSecond[Index] = Burner->GetSupplementalResourceClass();
		Made[Index] = UFGRecipe::GetProducts(Generator.Recipe)[0].ItemClass;
		Recipes[Index] = Recipes[Maker];
		Production[Index] = ProductionRecipe{Energy / Megawatts, 1.0, Megawatts, Energy * Ratio->GetPropertyValue_InContainer(Burner) / Litres};
		if (Spent)
		{
			Waste[Index] = Spent;
			Production[Index].WastePerCycle = UFGItemDescriptorNuclearFuel::GetAmountWasteCreated(Fuel);
		}
		Step(FString::Printf(TEXT("rod %s %.1fMW every %.1fs water %.1f waste %.0f"), *Rod->GetName(), Megawatts, Production[Index].DurationSeconds, Production[Index].SecondInputPerCycle, Production[Index].WastePerCycle));
	}
	if (!Algo::AnyOf(RodSources, [this](const FRodSource& Source) { return Production[static_cast<std::size_t>(Source.Kind)].DurationSeconds > 0.0; }))
	{
		Generator = FPart();
	}
}

void FGameParts::LoadBiomassPower()
{
	FPart& Generator = Parts[static_cast<int32>(SlotOf(0, Part::BiomassGenerator))];
	const AFGBuildableGeneratorFuel* Burner = Generator.IsValid() ? Cast<AFGBuildableGeneratorFuel>(Generator.Class.GetDefaultObject()) : nullptr;
	const double Megawatts = Burner != nullptr ? Burner->GetDefaultPowerProductionCapacity() : 0.0;
	for (const FBurnerSource& Source : BurnerSources)
	{
		const std::size_t Index = static_cast<std::size_t>(Source.Kind);
		Production[Index] = {};
		Recipes[Index] = nullptr;
		const TSubclassOf<UFGItemDescriptor> Fuel = LoadGameClass<UFGItemDescriptor>(Source.Item);
		const double Energy = Fuel ? UFGItemDescriptor::GetEnergyValue(Fuel) : 0.0;
		const bool bMakeable = !Source.Maker || (Recipes[static_cast<std::size_t>(*Source.Maker)] && Made[static_cast<std::size_t>(*Source.Maker)] == Fuel);
		if (Megawatts <= 0.0 || Energy <= 0.0 || IsPoured(Fuel) || !bMakeable || !Burner->GetDefaultFuelClasses().Contains(TSoftClassPtr<UFGItemDescriptor>(Fuel)) || Burner->GetSupplementalResourceClass())
		{
			Step(FString::Printf(TEXT("unexpected biomass burner fuel %s"), Source.Item));
			continue;
		}
		Used[Index] = Fuel;
		Made[Index] = UFGRecipe::GetProducts(Generator.Recipe)[0].ItemClass;
		if (Source.Maker)
		{
			Recipes[Index] = Recipes[static_cast<std::size_t>(*Source.Maker)];
		}
		Production[Index] = ProductionRecipe{Energy / Megawatts, 1.0, Megawatts};
		Step(FString::Printf(TEXT("biomass burner fuel %s %.1fMW one every %.2fs"), *Fuel->GetName(), Megawatts, Production[Index].DurationSeconds));
	}
	if (Production[static_cast<std::size_t>(RecipeKind::BiomassPower)].DurationSeconds <= 0.0)
	{
		Generator = FPart();
	}
}

void FGameParts::LoadStorage()
{
	for (const FStorageSource& Source : StorageSources)
	{
		const std::size_t Index = static_cast<std::size_t>(Source.Kind);
		FPart& Box = Parts[static_cast<int32>(SlotOf(0, Source.Building))];
		if (Box.IsValid() && !Box.Class->IsChildOf<AFGBuildableStorage>())
		{
			Step(FString::Printf(TEXT("unexpected storage %s"), *Box.Class->GetName()));
			Box = FPart();
		}
		// 줄 하나가 분당 1 이라 생산량이 곧 줄 수다. 보관함이 없어도 채워야 해제할 것이 보관함으로 나온다.
		Production[Index] = ProductionRecipe{60.0, 1.0, 1.0};
		Recipes[Index] = nullptr;
		Made[Index] = Box.IsValid() ? UFGRecipe::GetProducts(Box.Recipe)[0].ItemClass : nullptr;
	}
}

int32 FGameParts::SlotsOf(Product Storage) const
{
	const FPart& Box = PartOf(FactsOf(RecipeOf({Storage})).Machine);
	const FIntProperty* Across = Box.IsValid() ? FindFProperty<FIntProperty>(Box.Class, TEXT("mInventorySizeX")) : nullptr;
	const FIntProperty* Down = Box.IsValid() ? FindFProperty<FIntProperty>(Box.Class, TEXT("mInventorySizeY")) : nullptr;
	const AFGBuildable* Default = Box.IsValid() ? Box.Class.GetDefaultObject() : nullptr;
	return Across != nullptr && Down != nullptr ? Across->GetPropertyValue_InContainer(Default) * Down->GetPropertyValue_InContainer(Default) : 0;
}

void FGameParts::LoadBoosts(UWorld& World)
{
	const TSubclassOf<UFGPowerShardDescriptor> Shard = LoadGameClass<UFGPowerShardDescriptor>(TEXT("Prototype/WAT/Desc_WAT1"));
	const AFGBuildableSubsystem* Buildables = AFGBuildableSubsystem::Get(&World);
	const FBoolProperty* Overrides = FindFProperty<FBoolProperty>(AFGBuildableFactory::StaticClass(), TEXT("mOverrideProductionShardSlotSize"));
	const FIntProperty* OwnSize = FindFProperty<FIntProperty>(AFGBuildableFactory::StaticClass(), TEXT("mProductionShardSlotSize"));
	const FIntProperty* CommonSize = FindFProperty<FIntProperty>(AFGBuildableSubsystem::StaticClass(), TEXT("mDefaultProductionShardSlotSize"));
	const FFloatProperty* PerShard = FindFProperty<FFloatProperty>(AFGBuildableFactory::StaticClass(), TEXT("mProductionShardBoostMultiplier"));
	if (!SizeMatches<AFGUnlockSubsystem>() || !Shard || UFGPowerShardDescriptor::GetPowerShardType(Shard) != EPowerShardType::PST_ProductionBoost || Buildables == nullptr || Overrides == nullptr || OwnSize == nullptr || CommonSize == nullptr || PerShard == nullptr)
	{
		Step(TEXT("production boost is unknown"));
		return;
	}
	Catalog.BoostItem = static_cast<ItemId>(Items.AddUnique(Shard));
	for (const Part Kind : {Part::Smelter, Part::Constructor, Part::Assembler, Part::Foundry, Part::Manufacturer, Part::ParticleAccelerator, Part::Blender, Part::OilRefinery, Part::QuantumEncoder, Part::Converter})
	{
		const AFGBuildableFactory* Machine = Cast<AFGBuildableFactory>(PartOf(Kind).Class.GetDefaultObject());
		if (Machine == nullptr || !Machine->CanChangeProductionBoost())
		{
			continue;
		}
		// 기계가 따로 정하지 않은 수는 월드에 놓일 때 채워진다.
		const int32 Shards = Overrides->GetPropertyValue_InContainer(Machine) ? OwnSize->GetPropertyValue_InContainer(Machine) : CommonSize->GetPropertyValue_InContainer(Buildables);
		const float Output = Machine->GetMinProductionBoost() + Shards * UFGPowerShardDescriptor::GetBoostValue(Shard) * PerShard->GetPropertyValue_InContainer(Machine);
		const float Power = AFGBuildableFactory::CalcProductionBoostPowerConsumption(1.0f, Output, Machine->mProductionBoostPowerConsumptionExponent);
		if (Shards > 0 && Output > 1.0f && Power > 0.0f)
		{
			Catalog.Boosts[static_cast<std::size_t>(Kind)] = {Shards, Output, Power};
		}
		Step(FString::Printf(TEXT("boost %s shards=%d output=%.2f power=%.2f"), *Machine->GetClass()->GetName(), Shards, Output, Power));
	}
}

std::vector<ItemAmount> FGameParts::CostOf(UWorld& World, const FPart& One)
{
	std::vector<ItemAmount> Cost;
	for (const FItemAmount& Each : UFGRecipe::GetIngredients(&World, One.Recipe))
	{
		Cost.push_back({static_cast<ItemId>(Items.AddUnique(Each.ItemClass)), Each.Amount});
	}
	return Cost;
}

void FGameParts::LoadFasterBelts(UWorld& World)
{
	FasterBelts.Reset();
	if (!PartOf(Part::Lift).IsValid())
	{
		return;
	}
	double Slower = Catalog.BeltPerMinute;
	for (int32 Mark = 2; Mark <= 6; ++Mark)
	{
		FFasterBelt One{LoadPart(FString::Printf(TEXT("Recipes/Buildings/Recipe_ConveyorBeltMk%d"), Mark)), LoadPart(FString::Printf(TEXT("Recipes/Buildings/Recipe_ConveyorLiftMk%d"), Mark))};
		if (!One.Belt.IsValid() || !One.Lift.IsValid())
		{
			continue;
		}
		const AFGBuildableConveyorBelt* Belt = Cast<AFGBuildableConveyorBelt>(One.Belt.Class.GetDefaultObject());
		const AFGBuildableConveyorLift* Lift = Cast<AFGBuildableConveyorLift>(One.Lift.Class.GetDefaultObject());
		const FLiftFields Fields(One.Lift.Class.Get());
		const double PerMinute = Belt != nullptr ? Belt->GetSpeed() / 2.0 : 0.0;
		// 재료는 기본 벨트의 단위 길이로 세므로 단위가 다른 등급은 쓰지 않는다.
		if (Lift == nullptr || !Fields.IsValid() || PerMinute <= Slower || Belt->GetMeshLength() / Meter != Catalog.BeltMetersPerCost || Fields.MeshHeight->GetPropertyValue_InContainer(Lift) / Meter != Catalog.LiftMetersPerCost)
		{
			Step(FString::Printf(TEXT("belt grade %d is unusable"), Mark));
			continue;
		}
		Slower = PerMinute;
		Catalog.FasterBelts.push_back({false, PerMinute, CostOf(World, One.Belt), CostOf(World, One.Lift)});
		Step(FString::Printf(TEXT("belt grade %d carries %.1f/min"), Mark, PerMinute));
		FasterBelts.Add(MoveTemp(One));
	}
}

void FGameParts::LoadMiners(UWorld& World)
{
	Miners.Reset();
	Catalog.Miners.clear();
	if (!SizeMatches<AFGBuildableResourceExtractor>())
	{
		return;
	}
	double Slower = 0.0;
	for (int32 Mark = 1; Mark <= 3; ++Mark)
	{
		FPart One = LoadPart(FString::Printf(TEXT("Recipes/Buildings/Recipe_MinerMk%d"), Mark));
		const AFGBuildableResourceExtractor* Miner = One.IsValid() ? Cast<AFGBuildableResourceExtractor>(One.Class.GetDefaultObject()) : nullptr;
		const double Seconds = Miner != nullptr ? Miner->GetDefaultExtractCycleTime() : 0.0;
		const double PerMinute = Seconds > 0.0 ? Miner->GetNumExtractedItemsPerCycle() / Seconds * 60.0 : 0.0;
		Step(FString::Printf(TEXT("miner %d digs %.1f/min"), Mark, PerMinute));
		if (PerMinute <= Slower)
		{
			continue;
		}
		Slower = PerMinute;
		Catalog.Miners.push_back({false, PerMinute, CostOf(World, One)});
		Miners.Add(MoveTemp(One));
	}
}

void FGameParts::LoadPoles(UWorld& World)
{
	const auto Load = [&](const TCHAR* Recipe, FPart& Pole, TArray<double>& Heights, std::vector<ItemAmount>& Cost) {
		Pole = SizeMatches<AFGBuildablePole>() ? LoadPart(Recipe) : FPart();
		Heights.Reset();
		const AFGBuildablePole* Stand = Pole.IsValid() ? Cast<AFGBuildablePole>(Pole.Class.GetDefaultObject()) : nullptr;
		if (Stand == nullptr)
		{
			Step(FString::Printf(TEXT("%s is unknown"), Recipe));
			Pole = FPart();
			return;
		}
		for (const FPoleVariation& Each : Stand->GetPoleVariations())
		{
			Heights.Add(Each.Height);
		}
		Heights.Sort();
		Cost = CostOf(World, Pole);
		Step(FString::Printf(TEXT("%s has %d heights up to %.0f"), Recipe, Heights.Num(), Heights.IsEmpty() ? 0.0 : Heights.Last()));
	};
	Load(TEXT("Recipes/Buildings/Recipe_ConveyorPole"), BeltPole, BeltPoleHeights, Catalog.BeltPoleCost);
	Load(TEXT("Recipes/Buildings/Recipe_PipeSupport"), PipePole, PipePoleHeights, Catalog.PipePoleCost);
}

FNodePurity PurityOf(const AFGResourceNode& Node)
{
	static const TCHAR* const Names[RP_MAX] = {TEXT("순도 낮음"), TEXT("순도 보통"), TEXT("순도 높음")};
	const EResourcePurity Purity = Node.GetResourcePurity();
	// 이름과 달리 한 번 캐는 시간에 곱하는 값이다.
	const double Slowness = Node.GetExtractionSpeedMultiplier();
	return {FText::FromString(Purity < RP_MAX ? Names[Purity] : TEXT("")), Slowness > 0.0 ? 1.0 / Slowness : 0.0};
}

void FGameParts::LoadPurities(UWorld& World)
{
	Purities.Reset();
	if (!SizeMatches<AFGResourceNode>())
	{
		return;
	}
	FNodePurity Found[RP_MAX];
	for (TActorIterator<AFGResourceNode> Node(&World); Node; ++Node)
	{
		if (const EResourcePurity Purity = Node->GetResourcePurity(); Purity < RP_MAX && Node->GetResourceNodeType() == EResourceNodeType::Node)
		{
			Found[Purity] = PurityOf(**Node);
		}
	}
	for (int32 Purity = 0; Purity < RP_MAX; ++Purity)
	{
		Step(FString::Printf(TEXT("purity %d digs at %.2f"), Purity, Found[Purity].Speed));
		if (Found[Purity].Speed > 0.0)
		{
			Purities.Add(Found[Purity]);
		}
	}
}

void FGameParts::UpdateUnlocks(UWorld& World)
{
	const AFGRecipeManager* Manager = AFGRecipeManager::Get(&World);
	const AFGUnlockSubsystem* Unlocks = AFGUnlockSubsystem::Get(&World);
	Catalog.BoostUnlocked = Unlocks != nullptr && Unlocks->GetIsBuildingProductionBoostUnlocked();
	for (int32 Index = 0; Index < FasterBelts.Num(); ++Index)
	{
		Catalog.FasterBelts[static_cast<std::size_t>(Index)].Unlocked = Manager != nullptr && Manager->IsRecipeAvailable(FasterBelts[Index].Belt.Recipe) && Manager->IsRecipeAvailable(FasterBelts[Index].Lift.Recipe);
	}
	for (int32 Index = 0; Index < Miners.Num(); ++Index)
	{
		Catalog.Miners[static_cast<std::size_t>(Index)].Unlocked = Manager != nullptr && Manager->IsRecipeAvailable(Miners[Index].Recipe);
	}
	Guide.Update(World);
	bBeltPole = BeltPole.IsValid() && Manager != nullptr && Manager->IsRecipeAvailable(BeltPole.Recipe);
	bPipePole = PipePole.IsValid() && Manager != nullptr && Manager->IsRecipeAvailable(PipePole.Recipe);
	for (int32 Slot = 0; Slot < Parts.Num(); ++Slot)
	{
		Catalog.Unlocked[static_cast<std::size_t>(Slot)] = Manager != nullptr && Parts[Slot].IsValid() && Manager->IsRecipeAvailable(Parts[Slot].Recipe);
	}
	for (std::size_t Index = 0; Index < RecipeCount; ++Index)
	{
		Catalog.Recipes[Index].reset();
		// 레시피가 없는 발전과 보관은 건물의 해제만 본다.
		const bool bAvailable = Recipes[Index] ? Manager != nullptr && Manager->IsRecipeAvailable(Recipes[Index]) : Production[Index].DurationSeconds > 0.0;
		if (bAvailable)
		{
			Catalog.Recipes[Index] = Production[Index];
		}
	}
}

std::vector<ItemAmount> FGameParts::Owned(const AFGCharacterPlayer& Player) const
{
	const AFGCentralStorageSubsystem* Central = AFGCentralStorageSubsystem::Get(Player.GetWorld());
	std::vector<ItemAmount> Result;
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		const int32 Carried = Player.GetInventory() != nullptr ? Player.GetInventory()->GetNumItems(Items[Index]) : 0;
		const int32 Stored = Central != nullptr ? Central->GetNumItemsFromCentralStorage(Items[Index]) : 0;
		Result.push_back({static_cast<ItemId>(Index), Carried + Stored});
	}
	return Result;
}

void FGameParts::Consume(const AFGCharacterPlayer& Player, const std::vector<ItemAmount>& Cost) const
{
	UFGInventoryComponent* Inventory = Player.GetInventory();
	const AFGPlayerState* State = Player.GetPlayerState<AFGPlayerState>();
	if (Inventory == nullptr || Inventory->GetNoBuildCost())
	{
		return;
	}
	const bool bInventoryFirst = State == nullptr || State->GetTakeFromInventoryBeforeCentralStorage();
	const std::vector<ItemAmount> Before = Owned(Player);
	for (const ItemAmount& Item : Cost)
	{
		UFGInventoryLibrary::GrabItemsFromInventoryAndCentralStorage(Inventory, AFGCentralStorageSubsystem::Get(Player.GetWorld()), bInventoryFirst, Items[static_cast<int32>(Item.Item)], Item.Amount);
	}
	const std::vector<ItemAmount> After = Owned(Player);
	for (const ItemAmount& Item : Cost)
	{
		Step(FString::Printf(TEXT("consume %s x%d owned %d -> %d"), *Items[static_cast<int32>(Item.Item)]->GetName(), Item.Amount, Before[Item.Item].Amount, After[Item.Item].Amount));
	}
}

TSubclassOf<UFGItemDescriptor> FGameParts::ProductOf(Product Item) const
{
	return Made[static_cast<std::size_t>(RecipeOf({Item}))];
}

FText FGameParts::NameOf(Product Item) const { return Stores(Item) ? NameOf(RecipeOf({Item})) : MakesPower(Item) ? FText::FromString(Item == Product::NuclearPower ? TEXT("원자력 발전") : Item == Product::FuelPower ? TEXT("연료 발전") : Item == Product::BiomassPower ? TEXT("바이오매스 발전") : TEXT("석탄 발전")) : UFGItemDescriptor::GetItemName(ProductOf(Item)); }

FText FGameParts::RawNameOf(const Request& Wanted) const 
{
	const TArray<TSubclassOf<UFGItemDescriptor>> Raws = RawsOf(Wanted);
	return Raws.IsEmpty() ? FText::GetEmpty() : UFGItemDescriptor::GetItemName(Raws[0]);
}

FText FGameParts::SecondRawNameOf(const Request& Wanted) const
{
	const TArray<TSubclassOf<UFGItemDescriptor>> Raws = RawsOf(Wanted);
	const TSubclassOf<UFGItemDescriptor>* Second = Raws.FindByPredicate([&](const TSubclassOf<UFGItemDescriptor>& Raw) { return Raw != Raws[0]; });
	return Second != nullptr ? UFGItemDescriptor::GetItemName(*Second) : FText::GetEmpty();
}

TArray<TSubclassOf<UFGItemDescriptor>> FGameParts::RawsOf(const Request& Wanted) const
{
	TArray<TSubclassOf<UFGItemDescriptor>> Raws;
	if (BuildsInside(Wanted))
	{
		const std::optional<StackPick> Flow = FlowFor(Wanted, Catalog);
		for (const ItemFlow& Raw : Flow ? Flow->Tree.Outside : std::vector<ItemFlow>())
		{
			Raws.Add(Items[static_cast<int32>(Raw.Item)]);
		}
		return Raws;
	}
	for (const RawInlet& Inlet : InletsOf(ProductionOf(Wanted)))
	{
		Raws.Add(InputOf(Inlet.Recipe, Inlet.Input));
	}
	return Raws;
}

TSubclassOf<UFGItemDescriptor> FGameParts::InputOf(RecipeKind Kind, std::size_t Input) const
{
	const std::size_t Recipe = static_cast<std::size_t>(Kind);
	const int32 More = static_cast<int32>(Input) - 2;
	return Input == 0 ? Used[Recipe] : Input == 1 ? UsedSecond[Recipe] : UsedMore[Recipe].IsValidIndex(More) ? UsedMore[Recipe][More] : nullptr;
}

TSubclassOf<UFGItemDescriptor> FGameParts::ByproductOf(const Request& Wanted) const { return Byproducts[static_cast<std::size_t>(RecipeOf(Wanted))]; }

TSubclassOf<UFGItemDescriptor> FGameParts::WasteOf(const Request& Wanted) const { return Waste[static_cast<std::size_t>(RecipeOf(Wanted))]; }

bool FGameParts::IsMined(TSubclassOf<UFGItemDescriptor> Item)
{
	return Item && Item->IsChildOf<UFGResourceDescriptor>() && UFGItemDescriptor::GetForm(Item) == EResourceForm::RF_SOLID;
}

int32 FGameParts::ElevatorNeed(UWorld& World, Product Item) const
{
	AFGGamePhaseManager* Phases = AFGGamePhaseManager::Get(&World);
	if (Phases == nullptr || FRemainingPhaseCost::StaticStruct()->GetStructureSize() != static_cast<int32>(sizeof(FRemainingPhaseCost)))
	{
		return 0;
	}
	TArray<FRemainingPhaseCost> Costs;
	Phases->GetRemainingPhaseCosts(Costs);
	const FRemainingPhaseCost* Found = Costs.FindByPredicate([Wanted = ProductOf(Item)](const FRemainingPhaseCost& Cost) { return Cost.ItemClass == Wanted; });
	return Found != nullptr ? Found->RemainingCost : 0;
}

FText FGameParts::NameOf(const LockedKind& Locked) const
{
	if (const Part* Kind = std::get_if<Part>(&Locked))
	{
		const FText& Name = PartOf(*Kind).Name;
		const TCHAR* Unloaded = *Kind == Part::Lift ? TEXT("컨베이어 승강기") : *Kind == Part::CoalGenerator ? TEXT("석탄 발전기") : *Kind == Part::FuelGenerator ? TEXT("연료 발전기") : *Kind == Part::NuclearGenerator ? TEXT("원자력 발전소") : *Kind == Part::BiomassGenerator ? TEXT("바이오매스 연소기") : *Kind == Part::Pipe ? TEXT("파이프") : *Kind == Part::PipeJunction ? TEXT("파이프 분기") : *Kind == Part::TrainStation ? TEXT("기차역") : *Kind == Part::FreightPlatform ? TEXT("화물 플랫폼") : *Kind == Part::TruckStation ? TEXT("트럭 정류장") : *Kind == Part::FluidPlatform ? TEXT("유체 화물 플랫폼") : *Kind == Part::FluidTruckStation ? TEXT("유체 트럭 정류장") : *Kind == Part::SmallStorage ? TEXT("저장 컨테이너") : *Kind == Part::LargeStorage ? TEXT("산업용 저장 컨테이너") : TEXT("");
		return Name.IsEmpty() ? FText::FromString(Unloaded) : Name;
	}
	return NameOf(std::get<RecipeKind>(Locked));
}

TSubclassOf<UFGRecipe> FGameParts::UnlockerOf(const LockedKind& Locked) const
{
	const Part* Kind = std::get_if<Part>(&Locked);
	return Kind != nullptr ? PartOf(*Kind).Recipe : Recipes[static_cast<std::size_t>(std::get<RecipeKind>(Locked))];
}

std::vector<LockedKind> FGameParts::AllOf(const Locked& Locked)
{
	std::vector<LockedKind> All{Locked.Missing};
	All.insert(All.end(), Locked.Rest.begin(), Locked.Rest.end());
	return All;
}

FText FGameParts::NameOf(RecipeKind Recipe) const
{
	const std::size_t Index = static_cast<std::size_t>(Recipe);
	const Part Machine = FactsOf(Recipe).Machine;
	return Stores(Machine) ? NameOf(LockedKind(Machine)) : Generates(Machine) ? UFGItemDescriptor::GetItemName(Used[Index]) : UFGRecipe::GetRecipeName(Recipes[Index]);
}

void FGameParts::LoadGuide(UWorld& World)
{
	TArray<TSubclassOf<UFGRecipe>> Wanted;
	for (const TArray<FPart>* Each : {&Parts, &Miners})
	{
		for (const FPart& One : *Each)
		{
			if (One.Recipe)
			{
				Wanted.AddUnique(One.Recipe);
			}
		}
	}
	for (const TSubclassOf<UFGRecipe>& One : Recipes)
	{
		if (One)
		{
			Wanted.AddUnique(One);
		}
	}
	Guide.Load(World, Wanted);
}

FString FGameParts::LockedText(const Locked& Locked) const
{
	TArray<FString> Names;
	TArray<TSubclassOf<UFGRecipe>> Asked;
	for (const LockedKind& One : AllOf(Locked))
	{
		Names.AddUnique(NameOf(One).ToString());
		Asked.Add(UnlockerOf(One));
	}
	return FString::Join(Names, TEXT(", ")) + Guide.Hint(Asked);
}

FString FGameParts::LockedText(const std::vector<std::size_t>& Slots) const
{
	TArray<FString> Names;
	TArray<TSubclassOf<UFGRecipe>> Locked;
	for (const std::size_t Slot : Slots)
	{
		const FPart& One = Parts[static_cast<int32>(Slot)];
		// 고른 스타일의 부품을 읽지 못했으면 같은 역할의 이름을 쓴다.
		const FString Name = (One.IsValid() ? One : Parts[static_cast<int32>(Slot % PartCount)]).Name.ToString();
		if (!Name.IsEmpty())
		{
			Names.AddUnique(Name);
		}
		Locked.Add(One.Recipe);
	}
	return FString::Join(Names, TEXT(", ")) + Guide.Hint(Locked);
}

FString FGameParts::LockedText(const std::vector<Part>& Kinds, std::size_t Style) const
{
	std::vector<std::size_t> Slots;
	for (const Part Kind : Kinds)
	{
		Slots.push_back(SlotOf(Style, Kind));
	}
	return LockedText(Slots);
}

bool IsBuilding(const AActor* Actor)
{
	return Actor != nullptr && (Actor->IsA<AFGBuildable>() || Actor->IsA<AAbstractInstanceManager>() || Actor->IsA<AFGLightweightBuildableSubsystem>());
}

namespace
{
// 물체 종류로 찾으면 몸이 지나갈 수 있는 감지 영역도 나온다.
bool IsSolid(const FOverlapResult& Overlap)
{
	const UPrimitiveComponent* Component = Overlap.GetComponent();
	return Component == nullptr || Overlap.GetActor()->IsA<AAbstractInstanceManager>() || Component->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block || Component->GetCollisionResponseToChannel(ECC_WorldStatic) == ECR_Block;
}

TArray<FOverlapResult> OverlapsIn(const UWorld& World, const FTransform& Site, const FBox& Local)
{
	constexpr double TouchDepth = 30.0;
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	TArray<FOverlapResult> Overlaps;
	World.OverlapMultiByObjectType(Overlaps, Site.TransformPosition(Local.GetCenter()), Site.GetRotation(), Objects, FCollisionShape::MakeBox(Local.GetExtent() - FVector(TouchDepth)), FCollisionQueryParams(FName(TEXT("FactoryArchitect")), false));
	Overlaps.RemoveAll([](const FOverlapResult& Overlap) { return !IsBuilding(Overlap.GetActor()) || !IsSolid(Overlap); });
	return Overlaps;
}

// 토대와 벽은 건물마다의 액터가 없고, 여러 건물이 충돌 부품 하나를 함께 쓴다.
FBlocker Describe(const AActor* Actor, const UPrimitiveComponent* Component, const FInstanceHandle* Instance)
{
	FBlocker Found;
	const AFGBuildable* Building = Cast<AFGBuildable>(Actor);
	FLightweightBuildableInstanceRef Light;
	if (Instance != nullptr)
	{
		Building = AFGLightweightBuildableSubsystem::ResolveLightweightInstance(*Instance, Light) && Light.GetBuildableClass() != nullptr ? Light.GetBuildableClass()->GetDefaultObject<AFGBuildable>() : Instance->GetOwner<AFGBuildable>();
		const UInstancedStaticMeshComponent* Mesh = Instance->GetInstanceComponent();
		if (Mesh != nullptr && Mesh->GetStaticMesh() != nullptr)
		{
			Found.Bounds = Mesh->GetStaticMesh()->GetBoundingBox().TransformBy(Instance->GetWorldTransform());
		}
	}
	else if (Component != nullptr && Building != nullptr)
	{
		Found.Bounds = Component->Bounds.GetBox();
	}
	Found.Name = Building != nullptr && !Building->mDisplayName.IsEmpty() ? Building->mDisplayName.ToString() : FString(TEXT("건물"));
	Found.bFoundation = Building != nullptr && Building->IsA<AFGBuildableFoundation>();
	Found.Detail = FString::Printf(TEXT("%s class=%s component=%s profile=%s at=%s"), *Found.Name, *GetNameSafe(Building != nullptr ? Building->GetClass() : nullptr), *GetNameSafe(Component), Component != nullptr ? *Component->GetCollisionProfileName().ToString() : TEXT(""), *(Found.Bounds.IsValid ? Found.Bounds.GetCenter() : FVector::ZeroVector).ToCompactString());
	return Found;
}
}

FBlocker BlockerOf(const FHitResult& Hit)
{
	FInstanceHandle Instance;
	AAbstractInstanceManager* Manager = Cast<AAbstractInstanceManager>(Hit.GetActor());
	return Describe(Hit.GetActor(), Hit.GetComponent(), Manager != nullptr && Manager->ResolveHit(Hit, Instance) ? &Instance : nullptr);
}

TOptional<FBlocker> FindBeltBlocker(const UWorld& World, const FTransform& Site, const FBox& Local)
{
	const TOptional<FBeltCrossing> Crossing = BeltThrough(World, Site, Local);
	if (!Crossing)
	{
		return {};
	}
	constexpr double Around = 100.0;
	FBlocker Found = Describe(Crossing->Belt, nullptr, nullptr);
	Found.Bounds = FBox::BuildAABB(Crossing->At, FVector(Around));
	return Found;
}

TOptional<FBlocker> FindBlocker(const UWorld& World, const FTransform& Site, const FBox& Local)
{
	const TArray<FOverlapResult> Overlaps = OverlapsIn(World, Site, Local);
	if (Overlaps.IsEmpty())
	{
		return {};
	}
	FInstanceHandle Instance;
	AAbstractInstanceManager* Manager = Cast<AAbstractInstanceManager>(Overlaps[0].GetActor());
	return Describe(Overlaps[0].GetActor(), Overlaps[0].GetComponent(), Manager != nullptr && Manager->ResolveOverlap(Overlaps[0], Instance) ? &Instance : nullptr);
}

bool OverlapsBuilding(const UWorld& World, const FTransform& Site, const FBox& Local, bool bCountsRails, const AActor* Except)
{
	return OverlapsIn(World, Site, Local).ContainsByPredicate([&](const FOverlapResult& Overlap) { return Overlap.GetActor() != Except && (bCountsRails || !Overlap.GetActor()->IsA<AFGBuildableRailroadTrack>()); });
}

bool RoadOverlaps(const UWorld& World, const FTransform& Site, const RoadLayout& Layout, double Headroom, double Structure)
{
	constexpr double Slab = 100.0;
	// 지붕은 바닥의 끝보다 조금 튀어나온다.
	constexpr double Eaves = 50.0;
	constexpr double Tile = TileMeters * Meter;
	for (std::size_t Index = 0; Index < Layout.Slices.size(); ++Index)
	{
		const RoadSlice& Slice = Layout.Slices[Index];
		const bool bAlong = Slice.Travel == Direction::Back;
		const FVector Half((bAlong ? 0.5 : Layout.WidthTiles / 2.0) * Tile, (bAlong ? Layout.WidthTiles / 2.0 : 0.5) * Tile, 0.0);
		const FVector Center(Slice.X * Meter, Slice.Y * Meter, 0.0);
		const double Low = FMath::Min(Layout.Levels[Index], Layout.Levels[Index + 1]) * Meter - Slab - (Index < Layout.Raised.size() && Layout.Raised[Index] ? GirderMeters * Meter : 0.0);
		const double Top = FMath::Max(Layout.Levels[Index], Layout.Levels[Index + 1]) * Meter;
		if (OverlapsBuilding(World, Site, FBox(Center - Half + FVector(0, 0, Low), Center + Half + FVector(0, 0, Top + Headroom))))
		{
			return true;
		}
		const FVector Ahead = FRotator(0.0, YawOf(Slice.Travel), 0.0).Vector() * Eaves;
		FBox Above(Center - Half + FVector(0, 0, Top + Headroom - Slab), Center + Half + FVector(0, 0, Top + Structure));
		Above = Index == 0 ? Above.Overlap(Above.ShiftBy(Ahead)) : Above;
		Above = Index + 1 == Layout.Slices.size() ? Above.Overlap(Above.ShiftBy(-Ahead)) : Above;
		if (Structure > Headroom && OverlapsBuilding(World, Site, Above))
		{
			return true;
		}
	}
	if (const std::optional<RoadSlice> Inner = InnerCorner(Layout))
	{
		const std::int32_t Level = Layout.Levels[ArcOf(Layout)->First];
		return RoadOverlaps(World, Site, {1, {*Inner}, {Level, Level}, false, {!Layout.Raised.empty() && Layout.Raised[ArcOf(Layout)->First]}}, Headroom, Structure);
	}
	return false;
}

bool YardOverlaps(const UWorld& World, const FTransform& Site, const RoadLayout& Layout, double Height)
{
	// 도로에 선 가로등이 도로에 붙은 칸 위로 뻗는다. 그 칸은 차가 지나는 높이만 비면 된다.
	constexpr double CarTall = 500.0;
	constexpr double StopTall = 1250.0;
	const FVector Far(Layout.Slices.size() * TileMeters * Meter, Layout.WidthTiles * TileMeters * Meter, FMath::Max(StopTall, Height));
	return RoadOverlaps(World, Site, Layout, CarTall) || OverlapsBuilding(World, Site, FBox(FVector(TileMeters * Meter, 0.0, 0.0), Far));
}

bool IsBehindYard(const UWorld& World, const FTransform& Site, const RoadLayout& Layout)
{
	constexpr double Deep = 16.0;
	const FBox Behind(FVector(-Deep, 0.0, 1.0) * Meter, FVector(0.0, Layout.WidthTiles * TileMeters, 5.0) * Meter);
	TArray<FOverlapResult> Overlaps;
	World.OverlapMultiByObjectType(Overlaps, Site.TransformPosition(Behind.GetCenter()), Site.GetRotation(), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(Behind.GetExtent()));
	return Overlaps.ContainsByPredicate([](const FOverlapResult& Overlap) { return Cast<AFGBuildableDockingStation>(Overlap.GetActor()) != nullptr; });
}

TArray<FBuiltPart> BarriersIn(UWorld& World, const FGameParts& Game, const FTransform& Site, const RoadMouth& Mouth, std::int32_t WidthTiles)
{
	TArray<FBuiltPart> Found;
	const FPart& What = Game.PartOf(Part::Barrier);
	const TArray<FRuntimeBuildableInstanceData>* Instances = What.Class ? LightweightsOf(World, What.Class) : nullptr;
	if (Instances == nullptr)
	{
		return Found;
	}
	for (const FRuntimeBuildableInstanceData& Data : *Instances)
	{
		const FVector At = Site.InverseTransformPosition(Data.Transform.GetLocation()) / Meter;
		if (Data.BuiltWithRecipe != nullptr && InMouth(Mouth, WidthTiles, {At.X, At.Y, At.Z}))
		{
			Found.Add({nullptr, What.Class, Data.BuiltWithRecipe, Data.Transform});
		}
	}
	return Found;
}

bool IsMouthBlocked(const UWorld& World, const FTransform& Site, const RoadMouth& Mouth, std::int32_t WidthTiles)
{
	constexpr double Deep = 2.0;
	constexpr double AboveBarrier = 1.0;
	constexpr double Tall = 5.0;
	const FTransform Edge(FRotator(0.0, YawOf(Mouth.Into), 0.0), ToLocal(Mouth.At));
	const double Half = MouthHalfWidth(WidthTiles);
	return OverlapsBuilding(World, Edge * Site, FBox(FVector(0.0, -Half, AboveBarrier) * Meter, FVector(Deep, Half, Tall) * Meter));
}

std::optional<Obstacle> ObstacleOn(UWorld& World, const FTransform& Site, const RoadLayout& Layout, std::size_t Index, double Ground, double Headroom)
{
	constexpr double Buried = 80.0;
	constexpr double Thin = 5.0;
	constexpr double Beside = 30.0;
	const RoadSlice& Slice = Layout.Slices[Index];
	const bool bAlong = Slice.Travel == Direction::Back;
	const FVector Half = FVector((bAlong ? 0.5 : Layout.WidthTiles / 2.0) * TileMeters, (bAlong ? Layout.WidthTiles / 2.0 : 0.5) * TileMeters, 0.0) * Meter;
	const FVector Center = Site.TransformPosition(FVector(Slice.X, Slice.Y, 0.0) * Meter);
	const FTransform Here(Site.GetRotation(), FVector(Center.X, Center.Y, Ground));
	if (!OverlapsBuilding(World, Here, FBox(-Half - FVector(0, 0, Buried), Half + FVector(0, 0, Headroom))))
	{
		return {};
	}
	Obstacle Found{Ground, Ground, false};
	const FVector Highest = Here.GetLocation() + FVector(0, 0, (MaxObstacleMeters + 1.0) * Meter);
	const FCollisionShape Shape = FCollisionShape::MakeBox(FVector(Half.X - Beside, Half.Y - Beside, Thin));
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	const FCollisionQueryParams Params(FName(TEXT("FactoryArchitect")), false);
	TArray<FOverlapResult> Above;
	World.OverlapMultiByObjectType(Above, Highest, Site.GetRotation(), Objects, Shape, Params);
	if (Above.ContainsByPredicate([](const FOverlapResult& One) { return IsBuilding(One.GetActor()); }))
	{
		Found.Top = Highest.Z;
	}
	TArray<FHitResult> Hits;
	World.SweepMultiByObjectType(Hits, Highest, Here.GetLocation(), Site.GetRotation(), Objects, Shape, Params);
	for (const FHitResult& Hit : Hits)
	{
		Found.Top = IsBuilding(Hit.GetActor()) ? FMath::Max(Found.Top, static_cast<double>(Hit.Location.Z) - Thin) : Found.Top;
	}
	for (TActorIterator<AFGBuildableRailroadTrack> Track(&World); Track && !Found.Rail; ++Track)
	{
		constexpr float Step = 200.0f;
		const double Reach = Half.Size() + Highest.Z - Ground + Step * 2.0;
		// 선로 액터의 자리는 선로의 한쪽 끝이다.
		if (FVector::Dist(Track->GetActorLocation(), Here.GetLocation()) > Track->GetLength() + Reach)
		{
			continue;
		}
		for (float Along = 0.0f; Along <= Track->GetLength() && !Found.Rail; Along += Step)
		{
			FVector At;
			FVector Ahead;
			Track->GetWorldLocationAndDirectionAtDistance(Along, At, Ahead);
			const FVector Local = Here.InverseTransformPosition(At);
			Found.Rail = FMath::Abs(Local.X) <= Half.X + Step && FMath::Abs(Local.Y) <= Half.Y + Step && At.Z >= Ground - Meter && At.Z <= Found.Top + Meter;
		}
	}
	return Found;
}

std::vector<FloorTile> NearbyFloors(UWorld& World, const FVector& Center, double Radius)
{
	std::vector<FloorTile> Floors;
	const AFGLightweightBuildableSubsystem* Subsystem = AFGLightweightBuildableSubsystem::Get(&World);
	if (Subsystem == nullptr)
	{
		return Floors;
	}
	for (const auto& Entry : Subsystem->GetAllLightweightBuildableInstances())
	{
		const UClass* Class = Entry.Key.Get();
		if (Class == nullptr || !IsFlatFloor(*Class))
		{
			continue;
		}
		const AFGBuildableFoundation* Defaults = Class->GetDefaultObject<AFGBuildableFoundation>();
		if (Defaults->mWidth != TileMeters * Meter || Defaults->mDepth != TileMeters * Meter)
		{
			continue;
		}
		for (const FRuntimeBuildableInstanceData& Data : Entry.Value)
		{
			const FVector Location = Data.Transform.GetLocation();
			if (Data.BuiltWithRecipe == nullptr || FVector::DistSquared(Location, Center) > Radius * Radius)
			{
				continue;
			}
			Floors.push_back({Location.X / Meter, Location.Y / Meter, (Location.Z + Defaults->mHeight / 2.0) / Meter, Data.Transform.Rotator().Yaw});
		}
	}
	return WithoutTurned(Floors);
}

// 선로 끝의 방향은 선로 밖을 향한다.
template <typename T>
void ForEachOpenRail(UWorld& World, const T& Visit)
{
	for (TActorIterator<AFGBuildableRailroadTrack> Track(&World); Track; ++Track)
	{
		for (const int32 End : {0, 1})
		{
			UFGRailroadTrackConnectionComponent* Rail = Track->GetConnection(End);
			if (Rail != nullptr && !Rail->IsConnected())
			{
				Visit(*Rail);
			}
		}
	}
}

TOptional<FTransform> OpenRailEnd(UWorld& World, const FVector& Near, double Radius, bool bDouble)
{
	constexpr double Level = 0.02;
	TArray<TPair<FVector, FVector>> Ends;
	ForEachOpenRail(World, [&](const UFGRailroadTrackConnectionComponent& Rail) {
		const FVector Out = Rail.GetConnectorNormal();
		if (FMath::Abs(Out.Z) < Level && FVector::Dist(Rail.GetConnectorLocation(), Near) < Radius + RailSpacing)
		{
			Ends.Emplace(Rail.GetConnectorLocation(), Out.GetSafeNormal2D());
		}
	});
	Ends.Sort([&](const TPair<FVector, FVector>& A, const TPair<FVector, FVector>& B) { return FVector::DistSquared(A.Key, Near) < FVector::DistSquared(B.Key, Near); });
	if (Ends.IsEmpty() || FVector::Dist(Ends[0].Key, Near) > Radius)
	{
		return {};
	}
	const auto& [At, Out] = Ends[0];
	FVector Middle = At;
	if (bDouble)
	{
		const FVector Right(-Out.Y, Out.X, 0.0);
		const auto* Left = Ends.FindByPredicate([&](const TPair<FVector, FVector>& Other) { return FVector::Dist(Other.Key, At - Right * RailSpacing) < RailTolerance && (Other.Value | Out) > 1.0 - Level; });
		Middle += Right * RailSpacing * (Left != nullptr ? -0.5 : 0.5);
	}
	return FTransform(Out.Rotation(), Middle);
}

std::vector<std::size_t> CoveredWalls(UWorld& World, const FGameParts& Game, const Plan& Plan, const FTransform& Site)
{
	constexpr double SamePlace = 10.0;
	const auto IsWhole = [](Part Kind) { return Kind == Part::Wall || Kind == Part::WindowWall; };
	std::vector<std::size_t> Covered;
	for (std::size_t Index = 0; Index < Plan.Placements.size(); ++Index)
	{
		const Placement& Item = Plan.Placements[Index];
		if (!IsWhole(Item.Kind) && Item.Kind != Part::LowWall)
		{
			continue;
		}
		const FTransform Wanted = LocalTransform(Item) * Site;
		const auto StandsWith = [&](Part Existing, std::size_t Style) {
			const TSubclassOf<AFGBuildable> Class = Game.PartOf(Existing, Style).Class;
			const TArray<FRuntimeBuildableInstanceData>* Instances = Class ? LightweightsOf(World, Class) : nullptr;
			return Instances != nullptr && Instances->ContainsByPredicate([&](const FRuntimeBuildableInstanceData& Data) {
				return Data.BuiltWithRecipe != nullptr && FVector::DistSquared(Data.Transform.GetLocation(), Wanted.GetLocation()) < SamePlace * SamePlace
					&& FMath::Abs(FVector::DotProduct(Data.Transform.GetUnitAxis(EAxis::X), Wanted.GetUnitAxis(EAxis::X))) > 0.99;
			});
		};
		const auto StandsIn = [&](Part Existing) {
			for (std::size_t Style = 0; Style < Styles().size(); ++Style)
			{
				if (StandsWith(Existing, Style))
				{
					return true;
				}
			}
			return false;
		};
		if (IsWhole(Item.Kind) ? StandsIn(Part::Wall) || StandsIn(Part::WindowWall) : StandsIn(Item.Kind))
		{
			Covered.push_back(Index);
		}
	}
	return Covered;
}

namespace
{
bool InsertShards(AFGBuildableFactory& Machine, const TSubclassOf<UFGItemDescriptor>& Shard, int32 Count, double Output)
{
	UFGInventoryComponent* Slots = Machine.GetPotentialInventory();
	for (int32 Slot = 0; Slots != nullptr && Slot < Slots->GetSizeLinear(); ++Slot)
	{
		if (!Slots->IsItemAllowed(Shard, Slot))
		{
			continue;
		}
		Slots->AddStackToIndex(Slot, FInventoryStack(Count, Shard), true);
		// 증폭은 게임이 다음 갱신 때 켠다. 지금은 켜질 배율만 알 수 있다.
		return Slots->GetNumItems(Shard) == Count && FMath::IsNearlyEqual(Machine.GetCurrentMaxProductionBoost(), static_cast<float>(Output), 0.01f);
	}
	return false;
}
}

FBuildOutcome Build(UWorld& World, const FGameParts& Game, const Plan& Plan, const FTransform& Site, const TArray<FVector>& Pillars, const FString& BundleName)
{
	FBuildOutcome Outcome;
	FSpawner Spawner(World, Game, Site, Outcome);
	Spawner.Bundle = BundleName.IsEmpty() ? nullptr : MakeBundle(World, BundleName, Site, BoundsOf(Plan));
	Outcome.Bundle = Spawner.Bundle;
	if (!BundleName.IsEmpty() && Spawner.Bundle == nullptr)
	{
		Step(TEXT("MISSING BUNDLE the building cannot be dismantled at once"));
	}
	Step(FString::Printf(TEXT("build start lines=%d storeys=%d placements=%d connections=%d pillars=%d site=%s"), Plan.Lines, Plan.Storeys, static_cast<int32>(Plan.Placements.size()), static_cast<int32>(Plan.Connections.size()), Pillars.Num(), *Site.ToString()));

	std::vector<AFGBuildable*> Actors(Plan.Placements.size(), nullptr);
	TArray<AFGBuildable*> Platforms;
	const auto AimAtWall = [](AFGBuildable& Building) {
		if (AFGBuildableFloodlight* Light = Cast<AFGBuildableFloodlight>(&Building))
		{
			Light->SetFixtureAngle(0);
			FLightSourceControlData Data = Light->GetLightControlData();
			Data.IsTimeOfDayAware = true;
			Light->SetLightControlData(Data);
		}
	};
	const auto PlaceAll = [&](bool bShell) {
		for (std::size_t Index = 0; Index < Plan.Placements.size(); ++Index)
		{
			const Placement& Item = Plan.Placements[Index];
			if ((Item.Kind >= Part::Floor) != bShell)
			{
				continue;
			}
			AFGBuildable* Building = Item.Kind == Part::Lift ? Spawner.Lift(Game.LiftOf(Plan.BeltGrade), ToLocal(Item.Position), Item.Rise * Meter, Outcome.Built, YawOf(Item.Facing), YawOf(Item.Leaves.value_or(Item.Facing)) - YawOf(Item.Facing)) : IsPlatform(Item.Kind) ? Spawner.Platform(Game.PartOf(Item.Kind), LocalTransform(Item) * Site, Item.Facing == Direction::Right, Outcome.Built) : Spawner.Spawn(Game.PartOf(Item.Kind, Item.Style), LocalTransform(Item) * Site, Outcome.Built, AimAtWall);
			if (Building == nullptr)
			{
				return false;
			}
			Actors[Index] = Building;
			if (IsPlatform(Item.Kind))
			{
				Platforms.Add(Building);
			}
			if (Item.Kind == Part::Sign)
			{
				if (Item.Recipe)
				{
					WriteSign(World, *Building, Game.Made[static_cast<std::size_t>(*Item.Recipe)]);
				}
			}
			else if (Item.Kind == Part::InletSign || Item.Kind == Part::OutletSign)
			{
				const bool bInlet = Item.Kind == Part::InletSign;
				WriteSign(World, *Building, Game.Items[static_cast<int32>(Item.Shows)], FSignColors{bInlet ? FLinearColor::White : FLinearColor::Black, bInlet ? FLinearColor(0.01f, 0.09f, 0.45f) : FLinearColor(0.9f, 0.45f, 0.0f)});
			}
			else if (Item.Recipe && !Generates(Item.Kind))
			{
				AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Building);
				if (Machine == nullptr)
				{
					return Spawner.Fail(TEXT("machine class"));
				}
				Machine->SetRecipe(Game.Recipes[static_cast<std::size_t>(*Item.Recipe)]);
			}
		}
		return true;
	};
	const auto ActorOf = [&](const Endpoint& End) { return End.Placement ? Actors[*End.Placement] : nullptr; };
	const auto ConnectAll = [&](const std::vector<Connection>& Links, Part Kind) {
		for (const Connection& Link : Links)
		{
			if (Link.Kind != Kind)
			{
				continue;
			}
			const FVector Start = Site.TransformPosition(ToLocal(Link.From.Position));
			const FVector End = Site.TransformPosition(ToLocal(Link.To.Position));
			const bool bConnected = Kind == Part::Belt ? Spawner.Belt(Game.BeltOf(Plan.BeltGrade), Start, End, ActorOf(Link.From), ActorOf(Link.To), Outcome.Built) != nullptr
				: Kind == Part::Pipe ? Spawner.Pipe(Start, End, ActorOf(Link.From), ActorOf(Link.To), Outcome.Built) != nullptr
				: Spawner.Wire(*ActorOf(Link.From), *ActorOf(Link.To), Start, End, Outcome.Built);
			if (!bConnected)
			{
				return false;
			}
		}
		return true;
	};

	Step(TEXT("build equipment"));
	bool bBuilt = PlaceAll(false);
	Step(TEXT("build belts"));
	bBuilt = bBuilt && ConnectAll(Plan.Connections, Part::Belt);
	Step(TEXT("build pipes"));
	bBuilt = bBuilt && ConnectAll(Plan.Connections, Part::Pipe);
	Step(TEXT("build wires"));
	bBuilt = bBuilt && ConnectAll(Plan.Connections, Part::PowerLine);
	Step(TEXT("build shell"));
	bBuilt = bBuilt && PlaceAll(true);
	Step(TEXT("build beams"));
	for (std::size_t Index = 0; bBuilt && Index < Plan.Beams.size(); ++Index)
	{
		bBuilt = Spawner.Beam(Plan.Beams[Index], Outcome.Built);
	}
	Step(TEXT("build light wires"));
	bBuilt = bBuilt && ConnectAll(Plan.LightWires, Part::PowerLine);
	TArray<UFGRailroadTrackConnectionComponent*> OpenRails;
	if (bBuilt && (!Plan.Tracks.empty() || !Platforms.IsEmpty()))
	{
		Step(TEXT("build tracks"));
		ForEachOpenRail(World, [&](UFGRailroadTrackConnectionComponent& Rail) { OpenRails.Add(&Rail); });
	}
	const auto JoinOld = [&](UFGRailroadTrackConnectionComponent& Mine) {
		UFGRailroadTrackConnectionComponent** Old = OpenRails.FindByPredicate([&](const UFGRailroadTrackConnectionComponent* Rail) {
			return !Rail->IsConnected() && FVector::Dist(Rail->GetConnectorLocation(), Mine.GetConnectorLocation()) < RailTolerance && (Rail->GetConnectorNormal() | Mine.GetConnectorNormal()) < -0.99;
		});
		return Old == nullptr || Spawner.JoinRails(Mine, **Old);
	};
	for (int32 Index = 0; bBuilt && Index < Platforms.Num(); ++Index)
	{
		bBuilt = Index == 0 || Spawner.JoinPlatforms(*Platforms[Index - 1], *Platforms[Index]);
	}
	for (AFGBuildable* Platform : Platforms)
	{
		AFGBuildableRailroadTrack* Own = CastChecked<AFGBuildableTrainPlatform>(Platform)->GetTrackPosition().Track.Get();
		for (const int32 End : {0, 1})
		{
			bBuilt = bBuilt && Own != nullptr && (Own->GetConnection(End)->IsConnected() || JoinOld(*Own->GetConnection(End)));
		}
	}
	if (bBuilt && !Platforms.IsEmpty())
	{
		const AFGBuildableRailroadTrack* First = CastChecked<AFGBuildableTrainPlatform>(Platforms[0])->GetTrackPosition().Track.Get();
		bBuilt = First->GetConnection(0)->IsConnected() && First->GetConnection(1)->IsConnected() ? true : Spawner.Fail(TEXT("station is not joined to the rail"));
	}
	AFGBuildableRailroadTrack* Before = nullptr;
	TArray<AFGBuildableRailroadTrack*> Laid;
	for (std::size_t Index = 0; bBuilt && Index < Plan.Tracks.size(); ++Index)
	{
		const RailTrack& Item = Plan.Tracks[Index];
		const bool bFirst = Index == 0 || Plan.Tracks[Index - 1].Line != Item.Line;
		const bool bLast = Index + 1 == Plan.Tracks.size() || Plan.Tracks[Index + 1].Line != Item.Line;
		AFGBuildableRailroadTrack* Track = Spawner.Track(Item, Outcome.Built);
		bBuilt = Track != nullptr && (bFirst ? JoinOld(*Track->GetConnection(0)) : Spawner.JoinRails(*Before->GetConnection(1), *Track->GetConnection(0))) && (!bLast || JoinOld(*Track->GetConnection(1)));
		Before = Track;
		Laid.Add(Track);
	}
	// 게임은 선로를 놓을 때 겹치는 선로를 찾는데, 그때는 옆 토막과 이어지기 전이라 비탈에서는 그 토막도 겹친 것으로 센다 → 신호가 가른 두 구간이 하나로 합쳐진다.
	TSet<AFGBuildableRailroadTrack*> Touched;
	for (AFGBuildableRailroadTrack* Track : Laid)
	{
		for (const int32 End : {0, 1})
		{
			for (int32 One = 0; bBuilt && One < Track->GetConnection(End)->GetConnections().Num(); ++One)
			{
				Touched.Add(Track->GetConnection(End)->GetConnections()[One]->GetTrack());
			}
		}
		Touched.Add(Track);
	}
	Touched.Remove(nullptr);
	for (AFGBuildableRailroadTrack* Track : Touched)
	{
		Track->UpdateOverlappingTracks();
	}
	for (std::size_t Index = 0; bBuilt && Index < Plan.Signals.size(); ++Index)
	{
		bBuilt = Plan.Signals[Index].OnMain || Spawner.Signal(Plan.Signals[Index], *Laid[static_cast<int32>(Plan.Signals[Index].Track)], Outcome.Built);
	}
	for (int32 Index = 0; bBuilt && Index < Pillars.Num(); ++Index)
	{
		bBuilt = Spawner.Spawn(Game.PartOf(Part::Pillar), Spawner.WorldTransform(Pillars[Index], 0.0), Outcome.Built) != nullptr;
	}
	if (!Laid.IsEmpty() || !Platforms.IsEmpty())
	{
		RenewSignalBlocks(World);
	}
	for (std::size_t Index = 0; bBuilt && Index < Plan.Placements.size(); ++Index)
	{
		if (const Placement& One = Plan.Placements[Index]; One.Shards > 0)
		{
			AFGBuildableFactory* Machine = Cast<AFGBuildableFactory>(Actors[Index]);
			const bool bFilled = Machine != nullptr && InsertShards(*Machine, Game.Items[static_cast<int32>(Game.Catalog.BoostItem)], One.Shards, Game.Catalog.Boosts[static_cast<std::size_t>(One.Kind)].Output);
			bBuilt = bFilled || Spawner.Fail(TEXT("production boost"));
		}
	}
	// 하나라도 놓았으면 그것이 모두 사라질 때 게임이 묶음도 지운다.
	if (Spawner.Bundle != nullptr && Outcome.Built.IsEmpty())
	{
		Spawner.Bundle->Destroy();
	}
	Outcome.bSucceeded = bBuilt;
	Step(FString::Printf(TEXT("build end success=%d built=%d"), bBuilt, Outcome.Built.Num()));
	return Outcome;
}

FBuildOutcome LinkMine(UWorld& World, const FGameParts& Game, const FMineLink& Link)
{
	FBuildOutcome Outcome;
	FSpawner Spawner(World, Game, FTransform::Identity, Outcome);
	const auto Lay = [&] {
		AFGResourceNode* Node = Link.Node.Get();
		UFGFactoryConnectionComponent* Source = Link.Outlet.Get();
		const bool bFree = Link.Fork ? Link.Fork->Owner() != nullptr : Source != nullptr ? !Source->IsConnected() : Node != nullptr && !Node->IsOccupied();
		if (!bFree || Link.Route.Joints.empty() || Link.Share.Branches.empty())
		{
			return Spawner.Fail(TEXT("link source"));
		}
		// 끼울 것을 먼저 놓고, 새 벨트를 모두 이은 뒤에 기존 벨트를 나눈다.
		AFGBuildable* Devices[2] = {};
		const auto SidePort = [&](const FSplice& Splice, int32 Index, Part Kind, EFactoryConnectionDirection Direction) -> UFGFactoryConnectionComponent* {
			if (Splice.Port.IsValid())
			{
				return Splice.Port->IsConnected() ? nullptr : Splice.Port.Get();
			}
			Devices[Index] = Spawner.Spawn(Game.PartOf(Kind), Splice.Site(), Outcome.Built);
			return Devices[Index] != nullptr ? Spawner.FindPort(*Devices[Index], ToLocal(Splice.Outlet().At), Direction) : nullptr;
		};
		if (Link.Fork)
		{
			Source = SidePort(*Link.Fork, 0, Part::Splitter, EFactoryConnectionDirection::FCD_OUTPUT);
		}
		UFGFactoryConnectionComponent* Side = Link.Join ? SidePort(*Link.Join, 1, Part::Merger, EFactoryConnectionDirection::FCD_INPUT) : nullptr;
		if ((Link.Fork && Source == nullptr) || (Link.Join && Side == nullptr))
		{
			return Spawner.Fail(TEXT("no side port"));
		}
		if (Source == nullptr)
		{
			const FPart& Miner = Game.Miners[static_cast<int32>(Link.Grades.Miner)];
			AFGBuildable* Digger = Spawner.Spawn(Miner, MinerTransform(*Node, Link.Route), Outcome.Built, [&](AFGBuildable& One) { CastChecked<AFGBuildableResourceExtractor>(&One)->SetExtractableResource(Node); });
			Source = Digger != nullptr ? Spawner.FindPort(*Digger, ToLocal(Link.Route.Joints.front()), EFactoryConnectionDirection::FCD_OUTPUT) : nullptr;
			if (Source == nullptr)
			{
				return false;
			}
		}
		// 플레이어의 입구에 잇는 벨트보다 먼저 놓는다.
		for (const FBeltPole& Pole : Link.Poles)
		{
			if (Spawner.Spawn(Game.BeltPole, Pole.Transform, Outcome.Built, [&](AFGBuildable& One) { CastChecked<AFGBuildablePole>(&One)->SetPoleHeight(static_cast<float>(Pole.Height)); }) == nullptr)
			{
				return false;
			}
		}
		const std::vector<ShareBranch>& Branches = Link.Share.Branches;
		const FRotator Facing = FacingOf(Link.Share);
		const FVector Ahead = Facing.Vector() * Meter;
		TArray<AFGBuildable*> Splitters;
		TArray<AFGBuildableConveyorLift*> Lifts;
		for (const ShareBranch& Branch : Branches)
		{
			Splitters.Add(Branch.Splitter ? Spawner.Spawn(Game.PartOf(Part::Splitter), FTransform(Facing, ToLocal(*Branch.Splitter)), Outcome.Built) : nullptr);
			Lifts.Add(Branch.Lift ? Spawner.Lift(Game.LiftOf(Branch.Grade), ToLocal(*Branch.Lift), -Link.Share.Rise * Meter, Outcome.Built, Facing.Yaw) : nullptr);
			if ((Branch.Splitter && Splitters.Last() == nullptr) || (Branch.Lift && Lifts.Last() == nullptr))
			{
				return false;
			}
		}
		const auto Follow = [&](const std::vector<LinkBelt>& Belts, std::size_t Grade, UFGFactoryConnectionComponent* Out, UFGFactoryConnectionComponent* In) {
			if (In == nullptr)
			{
				return Spawner.Fail(TEXT("inlet"));
			}
			for (std::size_t Index = 0; Out != nullptr && Index < Belts.size(); ++Index)
			{
				const LinkBelt& One = Belts[Index];
				const AFGBuildableConveyorBelt* Line = Spawner.Lay(Game.BeltOf(Grade), ToLocal(One.From), ToLocal(One.To) - ToLocal(One.From), ToLocal(One.Leave), ToLocal(One.Arrive), Out, Index + 1 == Belts.size() ? In : nullptr, Outcome.Built);
				Out = Line != nullptr ? Line->GetConnection1() : nullptr;
			}
			return Out != nullptr;
		};
		// 갈래가 끝나는 자리: 승강기가 있으면 그 위, 없으면 입구.
		const auto Arrival = [&](int32 Index) { return Side != nullptr ? Side : Lifts[Index] != nullptr ? Lifts[Index]->GetConnection0() : Link.Inlets[static_cast<int32>(Branches[static_cast<std::size_t>(Index)].Inlet)].Get(); };
		const auto IntoSplitter = [&](int32 Index) { return Spawner.FindPort(*Splitters[Index], ToLocal(*Branches[static_cast<std::size_t>(Index)].Splitter) - Ahead, EFactoryConnectionDirection::FCD_INPUT); };
		const std::vector<LinkBelt> Trunk = BeltsOf(Link.Route);
		if (!Follow(Trunk, Link.Grades.Belt, Source, Splitters[0] != nullptr ? IntoSplitter(0) : Arrival(0)))
		{
			return false;
		}
		for (int32 Index = 0; Index < Splitters.Num(); ++Index)
		{
			const ShareBranch& Branch = Branches[static_cast<std::size_t>(Index)];
			if (Splitters[Index] != nullptr)
			{
				const FVector Center = ToLocal(*Branch.Splitter);
				if (Index + 1 < Splitters.Num())
				{
					const ShareBranch& Next = Branches[static_cast<std::size_t>(Index) + 1];
					const LinkBelt Onward = StraightBelt(Moved(*Branch.Splitter, Link.Share.Entry, SplitterPort), Moved(*Next.Splitter, Link.Share.Entry, -SplitterPort));
					if (!Follow({Onward}, Branch.Onward, Spawner.FindPort(*Splitters[Index], Center + Ahead, EFactoryConnectionDirection::FCD_OUTPUT), IntoSplitter(Index + 1)))
					{
						return false;
					}
				}
				const std::vector<LinkBelt> Belts = BeltsOf(Branch.Route);
				if (!Follow(Belts, Branch.Grade, Spawner.FindPort(*Splitters[Index], ToLocal(Belts.front().From), EFactoryConnectionDirection::FCD_OUTPUT), Arrival(Index)))
				{
					return false;
				}
			}
			if (Lifts[Index] != nullptr && !Follow({StraightBelt({Branch.Lift->X, Branch.Lift->Y, Branch.End.Z}, Branch.End)}, Branch.Grade, Lifts[Index]->GetConnection1(), Link.Inlets[static_cast<int32>(Branch.Inlet)].Get()))
			{
				return false;
			}
		}
		return (Devices[0] == nullptr || Spawner.Cut(*Link.Fork, *Devices[0])) && (Devices[1] == nullptr || Spawner.Cut(*Link.Join, *Devices[1]));
	};
	Step(FString::Printf(TEXT("mine start belts=%d poles=%d inlets=%d rise=%.0f"), static_cast<int32>(Link.Route.Joints.size()) - 1, Link.Poles.Num(), static_cast<int32>(Link.Share.Branches.size()), Link.Share.Rise));
	Outcome.bSucceeded = Lay();
	Step(FString::Printf(TEXT("mine end success=%d built=%d"), Outcome.bSucceeded, Outcome.Built.Num()));
	return Outcome;
}

int32 RejoinBelts(UWorld& World, const FGameParts& Game, const FBuildOutcome& Outcome)
{
	int32 Broken = 0;
	for (int32 Index = Outcome.Cuts.Num() - 1; Index >= 0; --Index)
	{
		AFGBuildableConveyorBelt* Before = Outcome.Cuts[Index].Before.Get();
		AFGBuildableConveyorBelt* After = Outcome.Cuts[Index].After.Get();
		if (Before == nullptr || After == nullptr)
		{
			Step(TEXT("FAIL a half of a cut belt is gone"));
			++Broken;
			continue;
		}
		AFGBlueprintProxy* Owner = Before->GetBlueprintProxy();
		Before->GetConnection1()->ClearConnection();
		After->GetConnection0()->ClearConnection();
		FBuildOutcome Mended;
		FSpawner Spawner(World, Game, FTransform::Identity, Mended);
		const FVector From = Before->GetConnection1()->GetConnectorLocation();
		const FVector Span = After->GetConnection0()->GetConnectorLocation() - From;
		TArray<AFGBuildableConveyorBelt*> Parts{Before, After};
		if (Span.Size() > PortTolerance)
		{
			AFGBuildableConveyorBelt* Middle = Spawner.Lay({Before->GetBuiltWithRecipe(), Before->GetClass()}, From, Span, Span, Span, Before->GetConnection1(), After->GetConnection0(), Mended.Built);
			if (Middle == nullptr)
			{
				++Broken;
				continue;
			}
			Parts.Insert(Middle, 1);
		}
		else if (!Spawner.Join(*Before->GetConnection1(), *After->GetConnection0()))
		{
			++Broken;
			continue;
		}
		Rebundle(Owner, Parts[1]);
		AFGBuildableConveyorBelt* Whole = AFGBuildableConveyorBelt::Merge(Parts);
		Rebundle(Owner, Whole);
		Step(FString::Printf(TEXT("rejoined a belt from %d parts, merged=%d"), Parts.Num(), Whole != nullptr));
		if (Whole != nullptr)
		{
			Spawner.Rechain(*Whole);
		}
	}
	return Broken;
}

int32 RejoinPipes(UWorld& World, const FGameParts& Game, const FBuildOutcome& Outcome)
{
	int32 Broken = 0;
	for (int32 Index = Outcome.CutPipes.Num() - 1; Index >= 0; --Index)
	{
		AFGBuildablePipeline* Before = Outcome.CutPipes[Index].Before.Get();
		AFGBuildablePipeline* After = Outcome.CutPipes[Index].After.Get();
		if (Before == nullptr || After == nullptr)
		{
			Step(TEXT("FAIL a half of a cut pipe is gone"));
			++Broken;
			continue;
		}
		AFGBlueprintProxy* Owner = Before->GetBlueprintProxy();
		Before->GetPipeConnection1()->ClearConnection();
		After->GetPipeConnection0()->ClearConnection();
		FBuildOutcome Mended;
		FSpawner Spawner(World, Game, FTransform::Identity, Mended);
		const FVector From = Before->GetPipeConnection1()->GetConnectorLocation();
		const FVector Span = After->GetPipeConnection0()->GetConnectorLocation() - From;
		TArray<AFGBuildablePipeline*> Parts{Before, After};
		if (Span.Size() > PortTolerance)
		{
			AFGBuildablePipeline* Middle = Spawner.LayPipe({Before->GetBuiltWithRecipe(), Before->GetClass()}, From, Span, Span, Span, Before->GetPipeConnection1(), After->GetPipeConnection0(), Mended.Built);
			if (Middle == nullptr)
			{
				++Broken;
				continue;
			}
			Parts.Insert(Middle, 1);
		}
		else if (!Spawner.JoinPipes(*Before->GetPipeConnection1(), *After->GetPipeConnection0()))
		{
			++Broken;
			continue;
		}
		Rebundle(Owner, Parts[1]);
		AFGBuildablePipeline* Whole = AFGBuildablePipeline::Merge(Parts);
		Rebundle(Owner, Whole);
		Step(FString::Printf(TEXT("rejoined a pipe from %d parts, merged=%d"), Parts.Num(), Whole != nullptr));
	}
	return Broken;
}

FBuildOutcome LinkPipe(UWorld& World, const FGameParts& Game, const FPipeLink& Link)
{
	FBuildOutcome Outcome;
	FSpawner Spawner(World, Game, FTransform::Identity, Outcome);
	const auto Lay = [&] {
		UFGPipeConnectionComponent* Out = Link.Outlet.Get();
		UFGPipeConnectionComponent* In = Link.Inlet.Get();
		// 접합부를 먼저 놓고, 새 파이프를 모두 이은 뒤에 기존 파이프를 나눈다.
		AFGBuildable* Junctions[2] = {};
		const auto SidePort = [&](const FPipeSplice& Splice, int32 Index) -> UFGPipeConnectionComponent* {
			if (Splice.Port.IsValid())
			{
				return Splice.Port.Get();
			}
			Junctions[Index] = Spawner.Spawn(Game.PartOf(Part::PipeJunction), Splice.Site(), Outcome.Built);
			return Junctions[Index] != nullptr ? Spawner.FindPipePort(*Junctions[Index], ToLocal(Splice.Outlet().At)) : nullptr;
		};
		Out = Link.Fork ? SidePort(*Link.Fork, 0) : Out;
		In = Link.Join ? SidePort(*Link.Join, 1) : In;
		if (Out == nullptr || In == nullptr || Out->IsConnected() || In->IsConnected() || Link.Route.Joints.empty())
		{
			return Spawner.Fail(TEXT("pipe ends"));
		}
		for (const FBeltPole& Pole : Link.Poles)
		{
			if (Spawner.Spawn(Game.PipePole, Pole.Transform, Outcome.Built, [&](AFGBuildable& One) { CastChecked<AFGBuildablePole>(&One)->SetPoleHeight(static_cast<float>(Pole.Height)); }) == nullptr)
			{
				return false;
			}
		}
		const std::vector<LinkBelt> Pipes = BeltsOf(Link.Route);
		for (std::size_t Index = 0; Index < Pipes.size(); ++Index)
		{
			const LinkBelt& One = Pipes[Index];
			const AFGBuildablePipeline* Line = Spawner.LayPipe(Game.PartOf(Part::Pipe), ToLocal(One.From), ToLocal(One.To) - ToLocal(One.From), ToLocal(One.Leave), ToLocal(One.Arrive), Out, Index + 1 == Pipes.size() ? In : nullptr, Outcome.Built);
			if (Line == nullptr)
			{
				return false;
			}
			Out = Line->GetPipeConnection1();
		}
		return (Junctions[0] == nullptr || Spawner.Cut(*Link.Fork, *Junctions[0])) && (Junctions[1] == nullptr || Spawner.Cut(*Link.Join, *Junctions[1]));
	};
	Outcome.bSucceeded = Lay();
	Step(FString::Printf(TEXT("pipe link pipes=%d poles=%d success=%d built=%d"), static_cast<int32>(Link.Route.Joints.size()) - 1, Link.Poles.Num(), Outcome.bSucceeded, Outcome.Built.Num()));
	return Outcome;
}

FBuildOutcome LinkWire(UWorld& World, const FGameParts& Game, const FWireLink& Link)
{
	FBuildOutcome Outcome;
	FSpawner Spawner(World, Game, FTransform::Identity, Outcome);
	const auto Lay = [&] {
		UFGPowerConnectionComponent* Last = Link.From.Get();
		UFGPowerConnectionComponent* To = Link.To.Get();
		if (Last == nullptr || To == nullptr)
		{
			return Spawner.Fail(TEXT("power line ends"));
		}
		const double Yaw = (To->GetComponentLocation() - Last->GetComponentLocation()).Rotation().Yaw;
		for (const Vector& Foot : Link.Feet)
		{
			const AFGBuildable* Pole = Spawner.Spawn(Game.PartOf(Part::PowerPole), FTransform(FRotator(0.0, Yaw, 0.0), ToLocal(Foot)), Outcome.Built);
			UFGPowerConnectionComponent* Next = Pole != nullptr ? Pole->FindComponentByClass<UFGPowerConnectionComponent>() : nullptr;
			if (Next == nullptr || !Spawner.LayWire(*Last, *Next, Outcome.Built))
			{
				return Next != nullptr ? false : Spawner.Fail(TEXT("power pole"));
			}
			Last = Next;
		}
		return Spawner.LayWire(*Last, *To, Outcome.Built);
	};
	Outcome.bSucceeded = Lay();
	Step(FString::Printf(TEXT("power link poles=%d success=%d built=%d"), static_cast<int32>(Link.Feet.size()), Outcome.bSucceeded, Outcome.Built.Num()));
	return Outcome;
}

void RenewSignalBlocks(UWorld& World, int32 Tries)
{
	constexpr double LookSeconds = 0.5;
	AFGRailroadSubsystem* Railroads = AFGRailroadSubsystem::Get(&World);
	if (Railroads == nullptr)
	{
		return;
	}
	// 게임이 공개한 함수 가운데 구간을 다시 나누게 하는 것은 이것뿐이다.
	Railroads->Debug_MarkAllGraphsAsChanged();
	if (Tries <= 0)
	{
		return;
	}
	// 게임은 철도망을 다음 프레임부터 정리한다 → 지금 표시한 것이 그때 사라질 수 있다.
	FTimerHandle Timer;
	World.GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(Railroads, [Railroads, Tries] {
		for (TActorIterator<AFGBuildableRailroadSignal> Signal(Railroads->GetWorld()); Signal; ++Signal)
		{
			if (!Signal->IsActorBeingDestroyed() && !Signal->GetObservedBlock().IsValid())
			{
				Step(FString::Printf(TEXT("signals lost their blocks, tries left %d"), Tries));
				RenewSignalBlocks(*Railroads->GetWorld(), Tries - 1);
				return;
			}
		}
	}), LookSeconds, false);
}

void Rebundle(AFGBlueprintProxy* Owner, AFGBuildable* Line)
{
	if (Owner != nullptr && Line != nullptr && Line->GetBlueprintProxy() != Owner)
	{
		Line->SetBlueprintProxy(Owner);
		Owner->RegisterBuildable(Line);
	}
}

bool PlaceSignal(UWorld& World, const FGameParts& Game, bool bPath, const FTransform& Transform, UFGRailroadTrackConnectionComponent& Before, UFGRailroadTrackConnectionComponent& After, AFGBlueprintProxy* Bundle, TArray<FBuiltPart>& Into)
{
	const FPart& What = Game.PartOf(bPath ? Part::PathSignal : Part::RailSignal);
	AFGBuildableRailroadSignal* Building = Cast<AFGBuildableRailroadSignal>(AFGBuildableSubsystem::Get(&World)->BeginSpawnBuildable(What.Class, Transform));
	if (Building == nullptr)
	{
		return false;
	}
	if (Bundle != nullptr)
	{
		Building->SetBlueprintProxy(Bundle);
	}
	Building->SetBuiltWithRecipe(What.Recipe);
	Into.Add({Building, What.Class, What.Recipe, Transform});
	FSignalFields(What.Class).Set(*Building, Before, After);
	Building->FinishSpawning(Transform);
	return true;
}

void Remove(UWorld& World, const TArray<FBuiltPart>& Built)
{
	int32 Actors = 0;
	int32 Lightweights = 0;
	int32 Missing = 0;
	for (int32 Index = Built.Num() - 1; Index >= 0; --Index)
	{
		const FBuiltPart& Item = Built[Index];
		const int32 Lightweight = FindLightweight(World, Item);
		if (Lightweight != INDEX_NONE)
		{
			FLightweightBuildableInstanceRef Reference;
			Reference.Initialize(AFGLightweightBuildableSubsystem::Get(&World), Item.Class, Lightweight);
			Lightweights += Reference.Remove() ? 1 : 0;
		}
		else if (IsLiveActor(Item))
		{
			// 파이프가 저절로 세운 흐름 표시기는 파이프를 해체해도 남을 수 있다.
			const FObjectProperty* Shows = Item.Class->IsChildOf<AFGBuildablePipeline>() ? FindFProperty<FObjectProperty>(Item.Class, TEXT("mFlowIndicator")) : nullptr;
			const TWeakObjectPtr<AActor> Indicator = Shows != nullptr ? Cast<AActor>(Shows->GetObjectPropertyValue_InContainer(Item.Actor.Get())) : nullptr;
			IFGDismantleInterface::Execute_Dismantle(Item.Actor.Get());
			if (Indicator.IsValid() && !Indicator->IsActorBeingDestroyed())
			{
				Indicator->Destroy();
			}
			++Actors;
		}
		else
		{
			++Missing;
		}
	}
	if (Built.ContainsByPredicate([](const FBuiltPart& Item) { return Item.Class != nullptr && (Item.Class->IsChildOf<AFGBuildableRailroadTrack>() || Item.Class->IsChildOf<AFGBuildableTrainPlatform>()); }))
	{
		RenewSignalBlocks(World);
	}
	Step(FString::Printf(TEXT("remove total=%d actors=%d lightweights=%d missing=%d"), Built.Num(), Actors, Lightweights, Missing));
}

int32 MendBeltChains(UWorld& World)
{
	TSet<AFGConveyorChainActor*> Torn;
	TArray<AFGBuildableConveyorBase*> Joints;
	for (TActorIterator<AFGBuildableConveyorBase> One(&World); One; ++One)
	{
		const UFGFactoryConnectionComponent* Out = One->GetConnection1();
		const AFGBuildableConveyorBase* Next = Out != nullptr && Out->IsConnected() ? Cast<AFGBuildableConveyorBase>(Out->GetConnection()->GetOwner()) : nullptr;
		if (Next != nullptr && One->GetConveyorBucketID() == Next->GetConveyorBucketID() && One->GetConveyorChainActor() != Next->GetConveyorChainActor())
		{
			Torn.Add(One->GetConveyorChainActor());
			Torn.Add(Next->GetConveyorChainActor());
			Joints.Add(*One);
		}
	}
	Torn.Remove(nullptr);
	AFGBuildableSubsystem* Subsystem = AFGBuildableSubsystem::Get(&World);
	for (AFGConveyorChainActor* Chain : Torn)
	{
		Subsystem->ForceDestroyChainActor(Chain);
	}
	// 줄을 지우기만 하면 게임이 새 줄을 만들지 않는다.
	for (AFGBuildableConveyorBase* Belt : Joints)
	{
		Subsystem->RemoveConveyor(Belt);
		Subsystem->AddConveyor(Belt);
	}
	if (!Joints.IsEmpty())
	{
		Step(FString::Printf(TEXT("mended belt joints %d, chains %d"), Joints.Num(), Torn.Num()));
	}
	return Joints.Num();
}

int32 CountRemaining(UWorld& World, const TArray<FBuiltPart>& Built)
{
	int32 Remaining = 0;
	for (const FBuiltPart& Item : Built)
	{
		if (IsLiveActor(Item) || FindLightweight(World, Item) != INDEX_NONE)
		{
			Step(FString::Printf(TEXT("remaining %s at %s"), *Item.Class->GetName(), *Item.Transform.GetLocation().ToString()));
			++Remaining;
		}
	}
	return Remaining;
}
}
