#include "Entrance.h"
#include "Facade.h"
#include "Interior.h"
#include "RecipeChoice.h"
#include "SavedChoice.h"
#include "TestRunner.h"

#include <limits>
#include <string>
#include <utility>

using namespace FactoryArchitect;

namespace
{
const Request Fallback{Product::IronPlate, 40.0, true, 0, 0, 1};
const Request Chosen{Product::Silica, 112.5, false, 2, 5, 3};

bool Same(const Request& a, const Request& b)
{
	return a.Item == b.Item && a.PerMinute == b.PerMinute && a.WithBuilding == b.WithBuilding && a.Style == b.Style && a.Shape == b.Shape && a.Storeys == b.Storeys && a.Recipes == b.Recipes && a.Boosted == b.Boosted && a.Facade == b.Facade;
}

std::string Replaced(std::string text, const std::string& from, const std::string& to)
{
	const std::size_t at = text.find(from);
	CHECK(at != std::string::npos);
	return at == std::string::npos ? text : text.replace(at, from.size(), to);
}
}

TEST_CASE("TC#139 저장한 선택을 그대로 읽는다")
{
	CHECK(Same(ReadChoice(WriteChoice(Chosen), Fallback), Chosen));
	for (std::size_t product = 0; product < ProductCount; ++product)
	{
		for (std::size_t style = 0; style < Styles().size(); ++style)
		{
			for (std::size_t shape = 0; shape < Shapes().size(); ++shape)
			{
				for (std::int32_t storeys = 1; storeys <= MaxStoreys; ++storeys)
				{
					const Request request{static_cast<Product>(product), 100.0 / 3.0 * storeys, storeys != 2, style, shape, storeys};
					CHECK(Same(ReadChoice(WriteChoice(request), Fallback), request));
				}
			}
		}
	}
	CHECK(Same(ReadChoice("storeys=3\r\nshape=5\r\nstyle=2\r\nbuilding=0\r\nrate=112.5\r\nproduct=11", Fallback), Chosen));
}

TEST_CASE("TC#140 읽을 수 없는 값만 처음 값으로 둔다")
{
	const std::string saved = WriteChoice(Chosen);
	CHECK(Same(ReadChoice("", Fallback), Fallback));
	CHECK(Same(ReadChoice("=\n\nproduct\n=3\n한글=1\n", Fallback), Fallback));
	CHECK(Same(ReadChoice(saved + "color=7\n", Fallback), Chosen));

	const auto expectReset = [&](const char* line, std::initializer_list<const char*> values, auto reset) {
		Request expected = Chosen;
		reset(expected);
		const std::string key = std::string(line).substr(0, std::string(line).find('=') + 1);
		CHECK(Same(ReadChoice(Replaced(saved, line, ""), Fallback), expected));
		for (const char* value : values)
		{
			CHECK(Same(ReadChoice(Replaced(saved, line, key + value), Fallback), expected));
		}
	};
	const std::string pastStyles = std::to_string(Styles().size());
	const std::string pastShapes = std::to_string(Shapes().size());
	const std::string pastProducts = std::to_string(ProductCount);
	const std::string pastStoreys = std::to_string(MaxStoreys + 1);
	// 생산량은 품목마다 뜻이 달라 품목을 읽지 못하면 함께 되돌린다.
	expectReset("product=11", {"", "-1", "abc", "1.5", "3x", " 3", "99999999999999999999", pastProducts.c_str()}, [](Request& r) { r.Item = Fallback.Item; r.PerMinute = Fallback.PerMinute; });
	expectReset("rate=112.5", {"", "0", "-5", "nan", "inf", "-inf", "1e999", "12,5", "60x"}, [](Request& r) { r.PerMinute = Fallback.PerMinute; });
	expectReset("building=0", {"", "2", "-1", "true"}, [](Request& r) { r.WithBuilding = Fallback.WithBuilding; });
	expectReset("style=2", {"", "-1", "x", pastStyles.c_str()}, [](Request& r) { r.Style = Fallback.Style; });
	expectReset("shape=5", {"", "-1", "x", pastShapes.c_str()}, [](Request& r) { r.Shape = Fallback.Shape; });
	expectReset("storeys=3", {"", "0", "-1", "x", pastStoreys.c_str()}, [](Request& r) { r.Storeys = Fallback.Storeys; });

	for (std::size_t length = 0; length < saved.size(); ++length)
	{
		const Request cut = ReadChoice(std::string_view(saved).substr(0, length), Fallback);
		CHECK(static_cast<std::size_t>(cut.Item) < ProductCount && cut.PerMinute > 0.0 && cut.Style < Styles().size() && cut.Shape < Shapes().size() && cut.Storeys >= 1 && cut.Storeys <= MaxStoreys);
	}
}

TEST_CASE("TC#272 고른 대체 레시피를 저장하고, 읽을 수 없는 번호만 버린다")
{
	Request request = Chosen;
	request.Recipes = {RecipeKind::CastScrew, RecipeKind::IronAlloyIngot};
	const std::string saved = WriteChoice(request);
	CHECK(Same(ReadChoice(saved, Fallback), request));
	CHECK(Same(ReadChoice(WriteChoice(Chosen), request), Chosen));
	CHECK(ReadChoice("product=0\nrate=20\n", Fallback).Recipes.empty());

	const auto number = [](RecipeKind kind) { return std::to_string(static_cast<std::size_t>(kind)); };
	const auto read = [](const std::string& value) { return ReadChoice("recipes=" + value + "\n", Fallback).Recipes; };
	const std::string cast = number(RecipeKind::CastScrew);
	const std::vector<RecipeKind> only = {RecipeKind::CastScrew};
	CHECK(read(cast) == only);
	for (const std::string& broken : {std::string(), std::string("x"), std::string("-1"), std::string("1.5"), std::to_string(RecipeCount), std::string("99999999999999999999"), number(RecipeKind::Screw), number(RecipeKind::CoalPower), number(RecipeKind::SteelScrew), cast})
	{
		CHECK(read(cast + "," + broken) == only);
	}
	CHECK(read("x," + cast) == only);
	CHECK(read(",,").empty());

	const RecipeKind kinds[] = {RecipeKind::IronIngot, RecipeKind::IronPlate, RecipeKind::IronRod, RecipeKind::Screw, RecipeKind::CopperIngot, RecipeKind::CopperSheet, RecipeKind::Wire, RecipeKind::Cable, RecipeKind::Concrete, RecipeKind::ReinforcedPlate, RecipeKind::Rotor, RecipeKind::CateriumIngot, RecipeKind::Quickwire, RecipeKind::QuartzCrystal, RecipeKind::Silica, RecipeKind::ModularFrame, RecipeKind::SteelIngot, RecipeKind::SteelBeam, RecipeKind::SteelPipe, RecipeKind::Stator, RecipeKind::Motor, RecipeKind::SmartPlating, RecipeKind::VersatileFramework, RecipeKind::AutomatedWiring, RecipeKind::EncasedBeam, RecipeKind::CircuitBoard, RecipeKind::AiLimiter, RecipeKind::CoalPower,
		RecipeKind::IronAlloyIngot, RecipeKind::BasicIronIngot, RecipeKind::CoatedIronPlate, RecipeKind::SteelCastPlate, RecipeKind::SteelRod, RecipeKind::AluminumRod, RecipeKind::CastScrew, RecipeKind::SteelScrew, RecipeKind::CopperAlloyIngot, RecipeKind::TemperedCopperIngot, RecipeKind::IronWire, RecipeKind::CateriumWire, RecipeKind::FusedWire, RecipeKind::InsulatedCable, RecipeKind::QuickwireCable, RecipeKind::FineConcrete, RecipeKind::RubberConcrete, RecipeKind::AdheredPlate, RecipeKind::BoltedPlate, RecipeKind::StitchedPlate, RecipeKind::CopperRotor, RecipeKind::SteelRotor, RecipeKind::BoltedFrame, RecipeKind::SteeledFrame, RecipeKind::TemperedCateriumIngot, RecipeKind::FusedQuickwire, RecipeKind::FusedQuartzCrystal, RecipeKind::CheapSilica, RecipeKind::CokeSteelIngot, RecipeKind::SolidSteelIngot, RecipeKind::CompactedSteelIngot, RecipeKind::MoldedBeam, RecipeKind::AluminumBeam, RecipeKind::IronPipe, RecipeKind::MoldedPipe, RecipeKind::QuickwireStator, RecipeKind::ElectricMotor, RecipeKind::EncasedPipe, RecipeKind::ElectrodeCircuitBoard, RecipeKind::SiliconCircuitBoard, RecipeKind::CateriumCircuitBoard, RecipeKind::PlasticAiLimiter,
		RecipeKind::HeavyFrame, RecipeKind::Computer, RecipeKind::ModularEngine, RecipeKind::AdaptiveControlUnit, RecipeKind::CateriumComputer, RecipeKind::EncasedHeavyFrame, RecipeKind::FlexibleHeavyFrame, RecipeKind::RigorMotor, RecipeKind::PlasticSmartPlating, RecipeKind::HighSpeedWiring, RecipeKind::FlexibleFramework,
		RecipeKind::AssemblyDirector, RecipeKind::MagneticFieldGenerator, RecipeKind::ThermalRocket,
		RecipeKind::ElectromagneticControlRod, RecipeKind::HighSpeedConnector, RecipeKind::Supercomputer, RecipeKind::RadioControlUnit, RecipeKind::TurboMotor, RecipeKind::ElectromagneticConnectionRod, RecipeKind::SiliconConnector, RecipeKind::SuperStateComputer, RecipeKind::OverclockedSupercomputer, RecipeKind::RadioConnectionUnit, RecipeKind::RadioControlSystem, RecipeKind::ElectricTurboMotor, RecipeKind::PressureTurboMotor,
		RecipeKind::CopperPowder, RecipeKind::AluminumIngot, RecipeKind::AluminumCasing, RecipeKind::AlcladSheet, RecipeKind::HeatSink, RecipeKind::EmptyCanister, RecipeKind::EmptyTank, RecipeKind::BlackPowder, RecipeKind::CrystalOscillator, RecipeKind::PressureCube, RecipeKind::ReanimatedSam, RecipeKind::SamFluctuator, RecipeKind::FicsiteTrigon, RecipeKind::SingularityCell, RecipeKind::BallisticWarpDrive, RecipeKind::UraniumRod, RecipeKind::PlutoniumCell, RecipeKind::PlutoniumRod, RecipeKind::PureAluminumIngot, RecipeKind::AlcladCasing, RecipeKind::HeatExchanger, RecipeKind::SteelCanister, RecipeKind::CoatedIronCanister, RecipeKind::FineBlackPowder, RecipeKind::InsulatedOscillator, RecipeKind::CrystalComputer, RecipeKind::UraniumUnit, RecipeKind::PlutoniumUnit, RecipeKind::NuclearPasta, RecipeKind::BiochemicalSculptor, RecipeKind::FusedFrame, RecipeKind::CoolingSystem, RecipeKind::Rubber, RecipeKind::Plastic, RecipeKind::CoolingDevice, RecipeKind::HeatFusedFrame, RecipeKind::RecycledPlastic, RecipeKind::RecycledRubber, RecipeKind::AluminumScrap, RecipeKind::Battery, RecipeKind::UraniumCell, RecipeKind::NonFissileUranium, RecipeKind::SuperpositionOscillator, RecipeKind::NeuralProcessor, RecipeKind::AiExpansionServer, RecipeKind::CrudePlastic, RecipeKind::CrudeRubber, RecipeKind::ElectrodeScrap, RecipeKind::InstantScrap, RecipeKind::FertileUranium,
		RecipeKind::Diamond, RecipeKind::DarkMatterCrystal, RecipeKind::PlutoniumPellet, RecipeKind::TurboDiamond, RecipeKind::PetroleumDiamond, RecipeKind::OilDiamond, RecipeKind::CloudyDiamond, RecipeKind::DarkMatterTrap, RecipeKind::DarkMatterCrystallization,
		RecipeKind::WetConcrete, RecipeKind::SteamedCopperSheet, RecipeKind::PureQuartzCrystal, RecipeKind::PurifiedQuartz, RecipeKind::CoatedCable, RecipeKind::DistilledSilica, RecipeKind::InstantPlutoniumCell, RecipeKind::ClassicBattery, RecipeKind::InfusedUraniumCell, RecipeKind::PureIronIngot, RecipeKind::PureCopperIngot, RecipeKind::PureCateriumIngot, RecipeKind::LeachedIronIngot, RecipeKind::LeachedCopperIngot, RecipeKind::LeachedCateriumIngot, RecipeKind::FuelPower, RecipeKind::BiofuelPower, RecipeKind::TurboFuelPower, RecipeKind::RocketFuelPower, RecipeKind::IonizedFuelPower,
		RecipeKind::PetroleumCoke, RecipeKind::PolymerResin, RecipeKind::SmokelessPowder, RecipeKind::TurboAmmo, RecipeKind::PowerShard, RecipeKind::AlienPowerMatrix, RecipeKind::FicsoniumRod, RecipeKind::CompactedCoal, RecipeKind::Fabric, RecipeKind::RifleAmmo, RecipeKind::HomingAmmo, RecipeKind::StunRebar, RecipeKind::ShatterRebar, RecipeKind::Nobelisk, RecipeKind::GasNobelisk, RecipeKind::PulseNobelisk, RecipeKind::ClusterNobelisk, RecipeKind::GasFilter, RecipeKind::HazmatFilter, RecipeKind::ExplosiveRebar, RecipeKind::NukeNobelisk, RecipeKind::SolidBiofuel, RecipeKind::IronRebar, RecipeKind::PolyesterFabric, RecipeKind::TimeCrystal, RecipeKind::FicsiteIngot, RecipeKind::AluminumFicsiteIngot, RecipeKind::CateriumFicsiteIngot, RecipeKind::PinkDiamond, RecipeKind::NuclearPower, RecipeKind::PlutoniumPower, RecipeKind::FicsoniumPower,
		RecipeKind::Charcoal, RecipeKind::Biocoal, RecipeKind::IronOre, RecipeKind::CopperOre, RecipeKind::SulfurCopperOre, RecipeKind::CateriumOre, RecipeKind::QuartzCateriumOre, RecipeKind::Coal, RecipeKind::LimestoneCoal, RecipeKind::Limestone, RecipeKind::RawQuartz, RecipeKind::BauxiteRawQuartz, RecipeKind::Sulfur, RecipeKind::IronSulfur, RecipeKind::Bauxite, RecipeKind::CopperBauxite, RecipeKind::UraniumOre, RecipeKind::PortableMiner, RecipeKind::Ficsonium, RecipeKind::LiquidFuel, RecipeKind::ResidualFuel, RecipeKind::DilutedFuel, RecipeKind::HeavyOilResidue, RecipeKind::AluminaSolution, RecipeKind::SloppyAlumina, RecipeKind::SulfuricAcid, RecipeKind::NitricAcid, RecipeKind::LiquidBiofuel, RecipeKind::TurboFuel, RecipeKind::TurboHeavyFuel, RecipeKind::TurboBlendFuel, RecipeKind::RocketFuel, RecipeKind::NitroRocketFuel, RecipeKind::IonizedFuel, RecipeKind::DarkIonFuel, RecipeKind::DarkMatterResidue, RecipeKind::PhotonicMatter, RecipeKind::NitrogenGas, RecipeKind::CateriumNitrogenGas, RecipeKind::PackagedWater, RecipeKind::PackagedOil, RecipeKind::PackagedResidue, RecipeKind::PackagedFuel, RecipeKind::DilutedPackagedFuel, RecipeKind::PackagedBiofuel, RecipeKind::PackagedTurboFuel, RecipeKind::PackagedAlumina, RecipeKind::PackagedSulfuricAcid, RecipeKind::PackagedNitricAcid, RecipeKind::PackagedNitrogen, RecipeKind::PackagedRocketFuel, RecipeKind::PackagedIonizedFuel, RecipeKind::Water, RecipeKind::CrudeOil, RecipeKind::UnpackedResidue, RecipeKind::UnpackedFuel, RecipeKind::UnpackedBiofuel, RecipeKind::UnpackedTurboFuel, RecipeKind::UnpackedAlumina, RecipeKind::UnpackedSulfuricAcid, RecipeKind::UnpackedNitricAcid, RecipeKind::UnpackedNitrogen, RecipeKind::UnpackedRocketFuel, RecipeKind::UnpackedIonizedFuel, RecipeKind::PackagedTurboAmmo,
		RecipeKind::Biomass, RecipeKind::WoodBiomass, RecipeKind::MyceliaBiomass, RecipeKind::ProteinBiomass, RecipeKind::HogProtein, RecipeKind::SpitterProtein, RecipeKind::HatcherProtein, RecipeKind::StingerProtein, RecipeKind::AlienDnaCapsule,
		RecipeKind::CompactedCoalPower, RecipeKind::PetroleumCokePower, RecipeKind::BiomassPower, RecipeKind::SolidBiofuelPower,
		RecipeKind::SmallStorage, RecipeKind::LargeStorage};
	CHECK(std::size(kinds) == RecipeCount);
	for (std::size_t index = 0; index < std::size(kinds); ++index)
	{
		CHECK(static_cast<std::size_t>(kinds[index]) == index);
	}
}

TEST_CASE("TC#313 부품을 만드는 선택을 저장하고, 읽을 수 없으면 처음 값으로 둔다")
{
	Request request = Chosen;
	request.MakesParts = true;
	const std::string saved = WriteChoice(request);
	CHECK(ReadChoice(saved, Fallback).MakesParts && !ReadChoice(WriteChoice(Chosen), request).MakesParts);
	CHECK(!ReadChoice("product=0\nrate=20\n", Fallback).MakesParts);
	for (const char* broken : {"parts=", "parts=2", "parts=-1", "parts=true"})
	{
		CHECK(!ReadChoice(Replaced(saved, "parts=1", broken), Fallback).MakesParts);
	}
}

TEST_CASE("TC#280 소머슬룹을 넣을 단계를 저장하고, 읽을 수 없는 번호만 버린다")
{
	Request request = Chosen;
	request.Boosted = {RecipeKind::Screw, RecipeKind::IronIngot};
	CHECK(ReadChoice(WriteChoice(request), Fallback).Boosted == request.Boosted);
	CHECK(ReadChoice(WriteChoice(Chosen), request).Boosted.empty());
	CHECK(ReadChoice("product=0\nrate=20\n", Fallback).Boosted.empty());

	const auto number = [](RecipeKind kind) { return std::to_string(static_cast<std::size_t>(kind)); };
	const auto read = [](const std::string& value) { return ReadChoice("boosted=" + value + "\n", Fallback).Boosted; };
	const std::string screw = number(RecipeKind::Screw);
	const std::vector<RecipeKind> only = {RecipeKind::Screw};
	CHECK(read(screw) == only);
	for (const std::string& broken : {std::string(), std::string("x"), std::string("-1"), std::string("1.5"), std::to_string(RecipeCount), number(RecipeKind::CastScrew), number(RecipeKind::CoalPower), screw})
	{
		CHECK(read(screw + "," + broken) == only);
		CHECK(broken == screw || read(broken).empty());
	}
	CHECK(read(",,").empty());
}

TEST_CASE("TC#430 고른 외벽을 저장하고, 읽을 수 없으면 처음 값으로 둔다")
{
	const std::wstring names[] = {L"기본", L"골조", L"버팀대", L"사선", L"처마"};
	CHECK(Facades().size() == std::size(names));
	for (std::size_t facade = 0; facade < std::size(names); ++facade)
	{
		CHECK(Facades().at(facade).Name == names[facade]);
		Request request = Chosen;
		request.Facade = facade;
		CHECK(Same(ReadChoice(WriteChoice(request), Fallback), request));
	}
	Request first = Fallback;
	first.Facade = 2;
	const std::string saved = WriteChoice(Chosen);
	for (const char* line : {"", "facade=\n", "facade=5\n", "facade=-1\n", "facade=a\n"})
	{
		CHECK(ReadChoice(Replaced(saved, "facade=0\n", line), first).Facade == 2);
	}
	CHECK(ReadChoice(saved, first).Facade == 0);
}

TEST_CASE("TC#522 고른 내부를 저장하고, 읽을 수 없으면 처음 값으로 둔다")
{
	const std::wstring names[] = {L"기본", L"통로"};
	CHECK(Interiors().size() == std::size(names));
	for (std::size_t interior = 0; interior < std::size(names); ++interior)
	{
		CHECK(Interiors().at(interior).Name == names[interior]);
		Request request = Chosen;
		request.Interior = interior;
		CHECK(ReadChoice(WriteChoice(request), Fallback).Interior == interior);
	}
	Request first = Fallback;
	first.Interior = 1;
	const std::string saved = WriteChoice(Chosen);
	for (const char* line : {"", "interior=\n", "interior=2\n", "interior=-1\n", "interior=a\n"})
	{
		CHECK(ReadChoice(Replaced(saved, "interior=0\n", line), first).Interior == 1);
	}
	CHECK(ReadChoice(saved, first).Interior == 0);
	CHECK(Request{}.Interior == 0);
}

TEST_CASE("TC#530 고른 입구를 저장하고, 읽을 수 없으면 처음 값으로 둔다")
{
	const std::wstring names[] = {L"기본", L"앞마당", L"야적장"};
	CHECK(Entrances().size() == std::size(names));
	for (std::size_t entrance = 0; entrance < std::size(names); ++entrance)
	{
		CHECK(Entrances().at(entrance).Name == names[entrance]);
		Request request = Chosen;
		request.Entrance = entrance;
		CHECK(ReadChoice(WriteChoice(request), Fallback).Entrance == entrance);
	}
	Request first = Fallback;
	first.Entrance = 1;
	const std::string saved = WriteChoice(Chosen);
	for (const char* line : {"", "entrance=\n", "entrance=3\n", "entrance=-1\n", "entrance=a\n"})
	{
		CHECK(ReadChoice(Replaced(saved, "entrance=0\n", line), first).Entrance == 1);
	}
	CHECK(ReadChoice(saved, first).Entrance == 0);
	CHECK(Request{}.Entrance == 0);
}

TEST_CASE("TC#141 저장에 쓰는 번호가 가리키는 품목, 스타일, 형태는 바뀌지 않는다")
{
	const Product products[] = {Product::IronPlate, Product::IronRod, Product::Screw, Product::CopperSheet, Product::Wire, Product::Cable, Product::Concrete, Product::ReinforcedPlate, Product::Rotor, Product::Quickwire, Product::QuartzCrystal, Product::Silica, Product::ModularFrame, Product::SteelBeam, Product::SteelPipe, Product::Stator, Product::Motor, Product::SmartPlating, Product::VersatileFramework, Product::AutomatedWiring, Product::CoalPower, Product::EncasedBeam, Product::CircuitBoard, Product::AiLimiter, Product::HeavyFrame, Product::Computer, Product::ModularEngine, Product::AdaptiveControlUnit, Product::AssemblyDirector, Product::MagneticFieldGenerator, Product::ThermalRocket, Product::ElectromagneticControlRod, Product::HighSpeedConnector, Product::Supercomputer, Product::RadioControlUnit, Product::TurboMotor,
		Product::CopperPowder, Product::AluminumIngot, Product::AluminumCasing, Product::AlcladSheet, Product::HeatSink, Product::EmptyCanister, Product::EmptyTank, Product::BlackPowder, Product::CrystalOscillator, Product::PressureCube, Product::ReanimatedSam, Product::SamFluctuator, Product::FicsiteTrigon, Product::SingularityCell, Product::BallisticWarpDrive, Product::UraniumRod, Product::PlutoniumCell, Product::PlutoniumRod, Product::NuclearPasta, Product::BiochemicalSculptor, Product::FusedFrame, Product::CoolingSystem, Product::Rubber, Product::Plastic, Product::AluminumScrap, Product::Battery, Product::UraniumCell, Product::NonFissileUranium, Product::SuperpositionOscillator, Product::NeuralProcessor, Product::AiExpansionServer, Product::Diamond, Product::DarkMatterCrystal, Product::PlutoniumPellet, Product::FuelPower,
		Product::PetroleumCoke, Product::PolymerResin, Product::SmokelessPowder, Product::TurboAmmo, Product::PowerShard, Product::AlienPowerMatrix, Product::FicsoniumRod, Product::CompactedCoal, Product::Fabric, Product::RifleAmmo, Product::HomingAmmo, Product::StunRebar, Product::ShatterRebar, Product::Nobelisk, Product::GasNobelisk, Product::PulseNobelisk, Product::ClusterNobelisk, Product::GasFilter, Product::HazmatFilter, Product::ExplosiveRebar, Product::NukeNobelisk, Product::SolidBiofuel, Product::IronRebar, Product::TimeCrystal, Product::FicsiteIngot, Product::NuclearPower,
		Product::IronIngot, Product::CopperIngot, Product::SteelIngot, Product::CateriumIngot, Product::IronOre, Product::CopperOre, Product::CateriumOre, Product::Coal, Product::Limestone, Product::RawQuartz, Product::Sulfur, Product::Bauxite, Product::UraniumOre, Product::PortableMiner, Product::Ficsonium, Product::LiquidFuel, Product::HeavyOilResidue, Product::AluminaSolution, Product::SulfuricAcid, Product::NitricAcid, Product::LiquidBiofuel, Product::TurboFuel, Product::RocketFuel, Product::IonizedFuel, Product::DarkMatterResidue, Product::PhotonicMatter, Product::NitrogenGas, Product::PackagedWater, Product::PackagedOil, Product::PackagedResidue, Product::PackagedFuel, Product::PackagedBiofuel, Product::PackagedTurboFuel, Product::PackagedAlumina, Product::PackagedSulfuricAcid, Product::PackagedNitricAcid, Product::PackagedNitrogen, Product::PackagedRocketFuel, Product::PackagedIonizedFuel, Product::Water, Product::CrudeOil, Product::Biomass, Product::AlienProtein, Product::AlienDnaCapsule, Product::BiomassPower};
	CHECK(std::size(products) == ProductCount);
	for (std::size_t index = 0; index < std::size(products); ++index)
	{
		CHECK(static_cast<std::size_t>(products[index]) == index);
	}
	const std::wstring styles[] = {L"창고", L"강철", L"유리", L"콘크리트"};
	for (std::size_t index = 0; index < std::size(styles); ++index)
	{
		CHECK(Styles().at(index).Name == styles[index]);
	}
	const std::wstring shapes[] = {L"박공", L"외지붕", L"톱니지붕", L"솟을지붕", L"평지붕", L"나비지붕", L"둥근지붕", L"층진 지붕", L"마천루", L"계단 피라미드", L"성채", L"쌍둥이 탑"};
	for (std::size_t index = 0; index < std::size(shapes); ++index)
	{
		CHECK(Shapes().at(index).Name == shapes[index]);
	}
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
