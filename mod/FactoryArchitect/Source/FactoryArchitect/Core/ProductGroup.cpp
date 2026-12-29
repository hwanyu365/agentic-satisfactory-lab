#include "ProductGroup.h"

#include <algorithm>

namespace FactoryArchitect
{
const std::vector<ProductGroup>& ProductGroups()
{
	static const std::vector<ProductGroup> groups = {
		{L"광석", {Product::IronOre, Product::CopperOre, Product::Limestone, Product::Coal, Product::CateriumOre, Product::RawQuartz, Product::Sulfur, Product::Bauxite}},
		{L"주괴", {Product::IronIngot, Product::CopperIngot, Product::SteelIngot, Product::CateriumIngot}},
		{L"소재", {Product::IronPlate, Product::IronRod, Product::Screw, Product::CopperSheet, Product::Concrete, Product::QuartzCrystal, Product::Silica, Product::CopperPowder}},
		{L"화학", {Product::Rubber, Product::Plastic, Product::PolymerResin, Product::BlackPowder, Product::Battery}},
		{L"골조", {Product::SteelBeam, Product::SteelPipe, Product::EncasedBeam, Product::ReinforcedPlate, Product::ModularFrame, Product::HeavyFrame, Product::FusedFrame}},
		{L"알루미늄", {Product::AluminumScrap, Product::AluminumIngot, Product::AlcladSheet, Product::AluminumCasing, Product::HeatSink, Product::EmptyTank, Product::EmptyCanister}},
		{L"전자", {Product::Wire, Product::Cable, Product::Quickwire, Product::CircuitBoard, Product::AiLimiter, Product::HighSpeedConnector, Product::Computer, Product::Supercomputer}},
		{L"기계", {Product::Rotor, Product::Stator, Product::Motor, Product::TurboMotor, Product::ElectromagneticControlRod, Product::RadioControlUnit, Product::CrystalOscillator, Product::CoolingSystem}},
		{L"엘리베이터", {Product::SmartPlating, Product::VersatileFramework, Product::AutomatedWiring, Product::ModularEngine, Product::AdaptiveControlUnit, Product::AssemblyDirector, Product::MagneticFieldGenerator, Product::ThermalRocket}},
		{L"5단계", {Product::BallisticWarpDrive, Product::NuclearPasta, Product::BiochemicalSculptor, Product::AiExpansionServer, Product::SingularityCell, Product::SuperpositionOscillator, Product::NeuralProcessor, Product::SamFluctuator}},
		{L"변환", {Product::ReanimatedSam, Product::FicsiteIngot, Product::FicsiteTrigon, Product::Diamond, Product::TimeCrystal, Product::DarkMatterCrystal, Product::PressureCube, Product::Ficsonium}},
		{L"유체", {Product::Water, Product::NitrogenGas, Product::AluminaSolution, Product::SulfuricAcid, Product::NitricAcid, Product::DarkMatterResidue, Product::PhotonicMatter}},
		{L"유류", {Product::CrudeOil, Product::HeavyOilResidue, Product::LiquidFuel, Product::LiquidBiofuel, Product::TurboFuel, Product::RocketFuel, Product::IonizedFuel}},
		{L"액체통", {Product::PackagedWater, Product::PackagedOil, Product::PackagedResidue, Product::PackagedFuel, Product::PackagedBiofuel, Product::PackagedTurboFuel, Product::PackagedAlumina, Product::PackagedSulfuricAcid}},
		{L"가스통", {Product::PackagedNitrogen, Product::PackagedNitricAcid, Product::PackagedRocketFuel, Product::PackagedIonizedFuel}},
		{L"발전", {Product::CoalPower, Product::FuelPower, Product::NuclearPower, Product::BiomassPower, Product::PetroleumCoke, Product::CompactedCoal, Product::PowerShard, Product::AlienPowerMatrix}},
		{L"핵연료", {Product::UraniumOre, Product::UraniumCell, Product::UraniumRod, Product::NonFissileUranium, Product::PlutoniumPellet, Product::PlutoniumCell, Product::PlutoniumRod, Product::FicsoniumRod}},
		{L"보급", {Product::GasFilter, Product::HazmatFilter, Product::Fabric, Product::PortableMiner, Product::Biomass, Product::SolidBiofuel, Product::AlienProtein, Product::AlienDnaCapsule}},
		{L"탄약", {Product::RifleAmmo, Product::HomingAmmo, Product::TurboAmmo, Product::IronRebar, Product::StunRebar, Product::ShatterRebar, Product::ExplosiveRebar}},
		{L"폭약", {Product::SmokelessPowder, Product::Nobelisk, Product::GasNobelisk, Product::PulseNobelisk, Product::ClusterNobelisk, Product::NukeNobelisk}},
		{L"보관", {Product::SmallStorage, Product::LargeStorage}},
	};
	return groups;
}

std::size_t GroupOf(Product item)
{
	const auto& groups = ProductGroups();
	const auto found = std::find_if(groups.begin(), groups.end(), [item](const ProductGroup& group) { return std::find(group.Products.begin(), group.Products.end(), item) != group.Products.end(); });
	return found == groups.end() ? 0 : static_cast<std::size_t>(found - groups.begin());
}
}
