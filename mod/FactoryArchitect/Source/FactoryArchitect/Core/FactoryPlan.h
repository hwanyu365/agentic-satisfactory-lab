#pragma once

#include "BuildingDesign.h"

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
	Screw,
	CopperSheet,
	Wire,
	Cable,
	Concrete,
	ReinforcedPlate,
	Rotor,
	Quickwire,
	QuartzCrystal,
	Silica,
	ModularFrame,
	SteelBeam,
	SteelPipe,
	Stator,
	Motor,
	SmartPlating,
	VersatileFramework,
	AutomatedWiring,
	CoalPower,
	EncasedBeam,
	CircuitBoard,
	AiLimiter,
	HeavyFrame,
	Computer,
	ModularEngine,
	AdaptiveControlUnit,
	AssemblyDirector,
	MagneticFieldGenerator,
	ThermalRocket,
	ElectromagneticControlRod,
	HighSpeedConnector,
	Supercomputer,
	RadioControlUnit,
	TurboMotor,
	CopperPowder,
	AluminumIngot,
	AluminumCasing,
	AlcladSheet,
	HeatSink,
	EmptyCanister,
	EmptyTank,
	BlackPowder,
	CrystalOscillator,
	PressureCube,
	ReanimatedSam,
	SamFluctuator,
	FicsiteTrigon,
	SingularityCell,
	BallisticWarpDrive,
	UraniumRod,
	PlutoniumCell,
	PlutoniumRod,
	NuclearPasta,
	BiochemicalSculptor,
	FusedFrame,
	CoolingSystem,
	Rubber,
	Plastic,
	AluminumScrap,
	Battery,
	UraniumCell,
	NonFissileUranium,
	SuperpositionOscillator,
	NeuralProcessor,
	AiExpansionServer,
	Diamond,
	DarkMatterCrystal,
	PlutoniumPellet,
	FuelPower,
	PetroleumCoke,
	PolymerResin,
	SmokelessPowder,
	TurboAmmo,
	PowerShard,
	AlienPowerMatrix,
	FicsoniumRod,
	CompactedCoal,
	Fabric,
	RifleAmmo,
	HomingAmmo,
	StunRebar,
	ShatterRebar,
	Nobelisk,
	GasNobelisk,
	PulseNobelisk,
	ClusterNobelisk,
	GasFilter,
	HazmatFilter,
	ExplosiveRebar,
	NukeNobelisk,
	SolidBiofuel,
	IronRebar,
	TimeCrystal,
	FicsiteIngot,
	NuclearPower,
	IronIngot,
	CopperIngot,
	SteelIngot,
	CateriumIngot,
	IronOre,
	CopperOre,
	CateriumOre,
	Coal,
	Limestone,
	RawQuartz,
	Sulfur,
	Bauxite,
	UraniumOre,
	PortableMiner,
	Ficsonium,
	LiquidFuel,
	HeavyOilResidue,
	AluminaSolution,
	SulfuricAcid,
	NitricAcid,
	LiquidBiofuel,
	TurboFuel,
	RocketFuel,
	IonizedFuel,
	DarkMatterResidue,
	PhotonicMatter,
	NitrogenGas,
	PackagedWater,
	PackagedOil,
	PackagedResidue,
	PackagedFuel,
	PackagedBiofuel,
	PackagedTurboFuel,
	PackagedAlumina,
	PackagedSulfuricAcid,
	PackagedNitricAcid,
	PackagedNitrogen,
	PackagedRocketFuel,
	PackagedIonizedFuel,
	Water,
	CrudeOil,
	Biomass,
	AlienProtein,
	AlienDnaCapsule,
	BiomassPower,
	Count,
	// 만드는 것이 없어 품목을 모두 도는 자리에 들지 않는다. 저장에 쓰는 번호라 품목이 늘어도 그대로여야 한다.
	SmallStorage = 1000,
	LargeStorage
};

constexpr std::size_t ProductCount = static_cast<std::size_t>(Product::Count);

// 저장한 선택이 번호를 쓴다. 새 레시피는 맨 뒤에 더한다.
enum class RecipeKind
{
	IronIngot,
	IronPlate,
	IronRod,
	Screw,
	CopperIngot,
	CopperSheet,
	Wire,
	Cable,
	Concrete,
	ReinforcedPlate,
	Rotor,
	CateriumIngot,
	Quickwire,
	QuartzCrystal,
	Silica,
	ModularFrame,
	SteelIngot,
	SteelBeam,
	SteelPipe,
	Stator,
	Motor,
	SmartPlating,
	VersatileFramework,
	AutomatedWiring,
	EncasedBeam,
	CircuitBoard,
	AiLimiter,
	CoalPower,
	IronAlloyIngot,
	BasicIronIngot,
	CoatedIronPlate,
	SteelCastPlate,
	SteelRod,
	AluminumRod,
	CastScrew,
	SteelScrew,
	CopperAlloyIngot,
	TemperedCopperIngot,
	IronWire,
	CateriumWire,
	FusedWire,
	InsulatedCable,
	QuickwireCable,
	FineConcrete,
	RubberConcrete,
	AdheredPlate,
	BoltedPlate,
	StitchedPlate,
	CopperRotor,
	SteelRotor,
	BoltedFrame,
	SteeledFrame,
	TemperedCateriumIngot,
	FusedQuickwire,
	FusedQuartzCrystal,
	CheapSilica,
	CokeSteelIngot,
	SolidSteelIngot,
	CompactedSteelIngot,
	MoldedBeam,
	AluminumBeam,
	IronPipe,
	MoldedPipe,
	QuickwireStator,
	ElectricMotor,
	EncasedPipe,
	ElectrodeCircuitBoard,
	SiliconCircuitBoard,
	CateriumCircuitBoard,
	PlasticAiLimiter,
	HeavyFrame,
	Computer,
	ModularEngine,
	AdaptiveControlUnit,
	CateriumComputer,
	EncasedHeavyFrame,
	FlexibleHeavyFrame,
	RigorMotor,
	PlasticSmartPlating,
	HighSpeedWiring,
	FlexibleFramework,
	AssemblyDirector,
	MagneticFieldGenerator,
	ThermalRocket,
	ElectromagneticControlRod,
	HighSpeedConnector,
	Supercomputer,
	RadioControlUnit,
	TurboMotor,
	ElectromagneticConnectionRod,
	SiliconConnector,
	SuperStateComputer,
	OverclockedSupercomputer,
	RadioConnectionUnit,
	RadioControlSystem,
	ElectricTurboMotor,
	PressureTurboMotor,
	CopperPowder,
	AluminumIngot,
	AluminumCasing,
	AlcladSheet,
	HeatSink,
	EmptyCanister,
	EmptyTank,
	BlackPowder,
	CrystalOscillator,
	PressureCube,
	ReanimatedSam,
	SamFluctuator,
	FicsiteTrigon,
	SingularityCell,
	BallisticWarpDrive,
	UraniumRod,
	PlutoniumCell,
	PlutoniumRod,
	PureAluminumIngot,
	AlcladCasing,
	HeatExchanger,
	SteelCanister,
	CoatedIronCanister,
	FineBlackPowder,
	InsulatedOscillator,
	CrystalComputer,
	UraniumUnit,
	PlutoniumUnit,
	NuclearPasta,
	BiochemicalSculptor,
	FusedFrame,
	CoolingSystem,
	Rubber,
	Plastic,
	CoolingDevice,
	HeatFusedFrame,
	RecycledPlastic,
	RecycledRubber,
	AluminumScrap,
	Battery,
	UraniumCell,
	NonFissileUranium,
	SuperpositionOscillator,
	NeuralProcessor,
	AiExpansionServer,
	CrudePlastic,
	CrudeRubber,
	ElectrodeScrap,
	InstantScrap,
	FertileUranium,
	Diamond,
	DarkMatterCrystal,
	PlutoniumPellet,
	TurboDiamond,
	PetroleumDiamond,
	OilDiamond,
	CloudyDiamond,
	DarkMatterTrap,
	DarkMatterCrystallization,
	WetConcrete,
	SteamedCopperSheet,
	PureQuartzCrystal,
	PurifiedQuartz,
	CoatedCable,
	DistilledSilica,
	InstantPlutoniumCell,
	ClassicBattery,
	InfusedUraniumCell,
	PureIronIngot,
	PureCopperIngot,
	PureCateriumIngot,
	LeachedIronIngot,
	LeachedCopperIngot,
	LeachedCateriumIngot,
	FuelPower,
	BiofuelPower,
	TurboFuelPower,
	RocketFuelPower,
	IonizedFuelPower,
	PetroleumCoke,
	PolymerResin,
	SmokelessPowder,
	TurboAmmo,
	PowerShard,
	AlienPowerMatrix,
	FicsoniumRod,
	CompactedCoal,
	Fabric,
	RifleAmmo,
	HomingAmmo,
	StunRebar,
	ShatterRebar,
	Nobelisk,
	GasNobelisk,
	PulseNobelisk,
	ClusterNobelisk,
	GasFilter,
	HazmatFilter,
	ExplosiveRebar,
	NukeNobelisk,
	SolidBiofuel,
	IronRebar,
	PolyesterFabric,
	TimeCrystal,
	FicsiteIngot,
	AluminumFicsiteIngot,
	CateriumFicsiteIngot,
	PinkDiamond,
	NuclearPower,
	PlutoniumPower,
	FicsoniumPower,
	Charcoal,
	Biocoal,
	IronOre,
	CopperOre,
	SulfurCopperOre,
	CateriumOre,
	QuartzCateriumOre,
	Coal,
	LimestoneCoal,
	Limestone,
	RawQuartz,
	BauxiteRawQuartz,
	Sulfur,
	IronSulfur,
	Bauxite,
	CopperBauxite,
	UraniumOre,
	PortableMiner,
	Ficsonium,
	LiquidFuel,
	ResidualFuel,
	DilutedFuel,
	HeavyOilResidue,
	AluminaSolution,
	SloppyAlumina,
	SulfuricAcid,
	NitricAcid,
	LiquidBiofuel,
	TurboFuel,
	TurboHeavyFuel,
	TurboBlendFuel,
	RocketFuel,
	NitroRocketFuel,
	IonizedFuel,
	DarkIonFuel,
	DarkMatterResidue,
	PhotonicMatter,
	NitrogenGas,
	CateriumNitrogenGas,
	PackagedWater,
	PackagedOil,
	PackagedResidue,
	PackagedFuel,
	DilutedPackagedFuel,
	PackagedBiofuel,
	PackagedTurboFuel,
	PackagedAlumina,
	PackagedSulfuricAcid,
	PackagedNitricAcid,
	PackagedNitrogen,
	PackagedRocketFuel,
	PackagedIonizedFuel,
	Water,
	CrudeOil,
	UnpackedResidue,
	UnpackedFuel,
	UnpackedBiofuel,
	UnpackedTurboFuel,
	UnpackedAlumina,
	UnpackedSulfuricAcid,
	UnpackedNitricAcid,
	UnpackedNitrogen,
	UnpackedRocketFuel,
	UnpackedIonizedFuel,
	PackagedTurboAmmo,
	Biomass,
	WoodBiomass,
	MyceliaBiomass,
	ProteinBiomass,
	HogProtein,
	SpitterProtein,
	HatcherProtein,
	StingerProtein,
	AlienDnaCapsule,
	CompactedCoalPower,
	PetroleumCokePower,
	BiomassPower,
	SolidBiofuelPower,
	SmallStorage,
	LargeStorage,
	Count
};

constexpr std::size_t RecipeCount = static_cast<std::size_t>(RecipeKind::Count);

using ItemId = std::uint32_t;

struct ItemAmount
{
	ItemId Item = 0;
	std::int32_t Amount = 0;
};

constexpr ItemId NoItem = 0xffffffff;

// 순서는 ProductionRecipe 의 재료와 같다.
struct RecipeItems
{
	std::array<ItemId, 4> In{NoItem, NoItem, NoItem, NoItem};
	ItemId Out = NoItem;
	// 발전에서는 폐기물이다.
	ItemId Byproduct = NoItem;
};

enum class ItemSource
{
	Crafted,
	Mined,
	Water,
	Fluid
};

struct ProductionRecipe
{
	double DurationSeconds = 0.0;
	double InputPerCycle = 0.0;
	// 발전에서는 태우는 동안의 발전량(MW)이다.
	double OutputPerCycle = 0.0;
	// 조립 레시피에서는 뒤에 오는 레인의 품목, 재료를 모두 밖에서 받는 레시피에서는 둘째 재료, 발전에서는 물(m³)이다. 다른 레시피는 0 이다.
	double SecondInputPerCycle = 0.0;
	// 제조기의 셋째와 넷째 재료.
	std::array<double, 2> MoreInputsPerCycle{};
	// 첫째 재료가 뒤에 오는 레인의 품목이다.
	bool SidePartFirst = false;
	// 제품과 함께 나오는 것.
	double ByproductPerCycle = 0.0;
	// 쓰는 전력이 레시피마다 다르고 오르내리는 기계에서 가장 클 때의 값.
	double Megawatts = 0.0;
	// 발전에서 태운 뒤 남는 폐기물의 수.
	double WastePerCycle = 0.0;
};

struct Request
{
	Product Item = Product::IronPlate;
	double PerMinute = 0.0;
	bool WithBuilding = true;
	std::size_t Style = 0;
	std::size_t Shape = 0;
	std::int32_t Storeys = 1;
	// 밖에서 받을 수 있는 두 부품을 앞 레인에서, 연료를 연소기 앞에서 만든다.
	bool MakesParts = false;
	// 고른 대체 레시피. 품목마다 하나까지다.
	std::vector<RecipeKind> Recipes;
	// 소머슬룹을 넣을 단계의 기본 레시피.
	std::vector<RecipeKind> Boosted;
	std::size_t Facade = 0;
	std::size_t Interior = 0;
	std::size_t Entrance = 0;
	// 벽과 지붕 없이 층마다 토대만 깐다. 건물을 짓지 않을 때만 쓴다.
	bool Deck = false;
	// 1층은 이미 있는 바닥이나 땅을 쓴다. Deck 과 함께 쓴다.
	bool OwnGround = false;
	// 완제품에서 몇 단계까지 한 건물에서 만드는가. 0 이면 품목마다 정해진 배치다.
	std::int32_t InsideSteps = 0;
};

// 증폭용 아이템을 가득 넣은 기계 한 대.
struct MachineBoost
{
	// 0 이면 증폭할 수 없는 기계다.
	std::int32_t Shards = 0;
	double Output = 1.0;
	double Power = 1.0;
};

struct FasterBelt
{
	bool Unlocked = false;
	double PerMinute = 0.0;
	std::vector<ItemAmount> BeltCost;
	std::vector<ItemAmount> LiftCost;
};

struct MinerGrade
{
	bool Unlocked = false;
	// 배율이 1 인 순도에서 캐는 양.
	double PerMinute = 0.0;
	std::vector<ItemAmount> Cost;
};

struct Catalog
{
	// 두 목록 모두 SlotOf 로 찾는다. 기계와 벨트는 첫 스타일 자리에만 있다.
	std::vector<bool> Unlocked = std::vector<bool>(Styles().size() * PartCount);
	std::vector<std::vector<ItemAmount>> Cost = std::vector<std::vector<ItemAmount>>(Styles().size() * PartCount);
	// 해제하지 않은 레시피는 비워 둔다.
	std::array<std::optional<ProductionRecipe>, RecipeCount> Recipes;
	// 해제하지 않은 레시피의 것도 있다.
	std::array<RecipeItems, RecipeCount> Items;
	// ItemId 로 찾는다. 자리가 없는 품목은 Crafted 다.
	std::vector<ItemSource> Sources;
	double SmelterMegawatts = 0.0;
	double ConstructorMegawatts = 0.0;
	double AssemblerMegawatts = 0.0;
	double FoundryMegawatts = 0.0;
	double ManufacturerMegawatts = 0.0;
	double BlenderMegawatts = 0.0;
	double RefineryMegawatts = 0.0;
	double PackagerMegawatts = 0.0;
	double LightMegawatts = 0.0;
	// 0 이면 외벽 조명을 달지 않는다.
	double FloodlightMegawatts = 0.0;
	double BeltPerMinute = 0.0;
	double PipePerMinute = 0.0;
	// 느린 것부터. 재료를 세는 길이는 기본 벨트와 같다.
	std::vector<FasterBelt> FasterBelts;
	// 느린 것부터.
	std::vector<MinerGrade> Miners;
	std::vector<ItemAmount> BeltPoleCost;
	std::vector<ItemAmount> PipePoleCost;
	bool BoostUnlocked = false;
	ItemId BoostItem = 0;
	std::array<MachineBoost, PartCount> Boosts;
	double BeltMetersPerCost = 0.0;
	double RailMetersPerCost = 0.0;
	double BeamMetersPerCost = 0.0;
	double PowerLineMetersPerCost = 0.0;
	double LiftMetersPerCost = 0.0;
	double PipeMetersPerCost = 0.0;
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
	// 기계·분배기·병합기·승강기는 물건이 흐르는 쪽, 벽과 간판은 바깥쪽, 경사 지붕과 경사로는 높은 쪽.
	Direction Facing = Direction::Back;
	std::optional<RecipeKind> Recipe;
	std::size_t Style = 0;
	// 승강기는 자리가 투입구이고, 출력구는 이만큼 위나 아래(음수)에 있다.
	// 난간은 바깥쪽을 볼 때 오른쪽 끝이 왼쪽 끝보다 이만큼 높다.
	double Rise = 0.0;
	// 기계에 넣을 증폭용 아이템의 수.
	std::int32_t Shards = 0;
	// 입출구 간판이 보이는 품목.
	ItemId Shows = NoItem;
	// Facing 에서 오른쪽으로 더 돌린 각도(도).
	double Turn = 0.0;
	// 승강기에서 물건이 나가는 쪽. 비어 있으면 들어온 쪽 그대로다.
	std::optional<Direction> Leaves;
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

enum class Decor
{
	Piers,
	Canopy,
	Sign,
	Lights,
	Spires,
	Facade,
	Floodlights,
	AisleFloor,
	AisleRails,
	Gallery,
	Gate,
	Containers,
	PortSigns
};

enum class DecorState
{
	Placed,
	Locked,
	Short,
	Blocked
};

struct DecorResult
{
	Decor Kind = Decor::Piers;
	DecorState State = DecorState::Placed;
};

// 게임의 곡선 점. 들어오고 나가는 접선의 길이는 이웃한 점까지의 거리와 같은 크기다.
struct RailPoint
{
	Vector At;
	Vector Arrive;
	Vector Leave;
};

struct RailTrack
{
	// 복선의 왼쪽 선로가 0, 오른쪽 선로가 1 이다.
	std::int32_t Line = 0;
	std::vector<RailPoint> Points;
	double Length = 0.0;
};

// 기차는 두 토막의 이음매를 At 에서 Facing 으로 지난다.
struct SignalPost
{
	// 이음매에서 시작하는 토막.
	std::size_t Track = 0;
	Vector At;
	// 신호의 기둥이 서는 바닥.
	Vector Foot;
	Direction Facing = Direction::Back;
	// 선로를 지은 방향으로 지나는 기차를 위한 신호.
	bool Ahead = true;
	bool Path = false;
	// 이미 지은 선로에 선다 → Track 을 쓰지 않는다.
	bool OnMain = false;
};

// 굴뚝이 지나 지붕을 비우는 칸.
struct RoofOpening
{
	std::int32_t X = 0;
	std::int32_t Y = 0;
	// 굴뚝의 가운데.
	double Chimney = 0.0;
};

// 두 점 사이에 곧게 놓이는 부품.
struct BeamLine
{
	Part Kind = Part::Beam;
	Vector From;
	Vector To;
	std::size_t Style = 0;
};

constexpr double TileMeters = 8.0;
constexpr double WallMeters = 4.0;
constexpr std::int32_t WallRows = 3;
constexpr double EavesMeters = WallRows * WallMeters;

enum class BoostState
{
	Unused,
	Applied,
	Locked,
	Short
};

struct RawFlow
{
	RecipeKind Recipe = RecipeKind::IronIngot;
	// 그 레시피의 몇째 재료인가.
	std::size_t Input = 0;
	double PerMinute = 0.0;
};

struct Plan
{
	// 모든 층의 합.
	std::int32_t Lines = 0;
	std::int32_t Storeys = 1;
	// 같은 줄과 입구를 되풀이한 층의 수. 한 줄이 여러 층에 걸치면 1 이다.
	std::int32_t RepeatedStoreys = 1;
	// 0 은 기본 벨트, n 은 FasterBelts 의 n 번째.
	std::size_t BeltGrade = 0;
	// 증폭하지 못했으면 증폭 없는 계획이고, 그 이유다.
	BoostState Boost = BoostState::Unused;
	std::int32_t Shards = 0;
	std::int32_t MissingShards = 0;
	double StoreyMeters = 0.0;
	// 맨 위층 바닥에서 지붕이 시작하는 곳까지.
	double TopMeters = EavesMeters;
	double MaxPerMinute = 0.0;
	// 한 줄의 입구마다 하나씩 왼쪽부터. 레인마다 입구가 따로면 같은 원료가 여러 번 나온다.
	std::vector<RawFlow> Raws;
	double OrePerMinute = 0.0;
	// 입구가 한 가지인 품목은 0 이다.
	double SecondOrePerMinute = 0.0;
	double ByproductPerMinute = 0.0;
	double WastePerMinute = 0.0;
	double MaxMegawatts = 0.0;
	std::int32_t WidthTiles = 0;
	std::int32_t DepthTiles = 0;
	// 앞벽에서 앞으로 나온 바닥의 깊이. 없으면 0 이다.
	double ForecourtMeters = 0.0;
	bool HasYard = false;
	double HeightMeters = 0.0;
	bool WindowsReplaced = false;
	// 고른 건물에 드는 부품 중 첫 스타일로 대신한 것과 대신할 것도 없어 빠진 것. 빠진 장식은 Decorations 에 담는다.
	std::vector<Part> Substituted;
	std::vector<Part> Missing;
	std::vector<Placement> Placements;
	std::vector<Connection> Connections;
	std::vector<RailTrack> Tracks;
	std::vector<SignalPost> Signals;
	std::vector<BeamLine> Beams;
	std::vector<RoofOpening> Openings;
	// 외부 전력선을 이을 자리가 남은 전봇대.
	std::size_t ExternalPowerPole = 0;
	// 층마다 하나.
	std::vector<std::size_t> LightPoles;
	bool HasWalls = false;
	// 빈 칸이 하나라도 있으면 거짓이다.
	bool HasRoof = false;
	// Decorate 가 채운다.
	std::vector<DecorResult> Decorations;
	std::vector<Connection> LightWires;
	// 고른 길 디자인이 빠졌으면 그 이유다. 해제하지 않은 부품은 SlotOf 의 값이다.
	std::optional<std::size_t> DesignLocked;
	bool DesignTooShort = false;
	// 차선이나 거더가 빠졌으면 해제하지 않은 부품이다.
	std::optional<Part> DeckLocked;
	// 고른 신호가 빠진 이유다.
	std::optional<Part> SignalLocked;
	bool SignalBlocked = false;
	bool SignalTooShort = false;
};

struct InvalidRate
{
};

struct TooLarge
{
	double MaxPerMinute = 0.0;
};

using LockedKind = std::variant<Part, RecipeKind>;

struct Locked
{
	LockedKind Missing;
	// Missing 다음에 해제해야 하는 나머지.
	std::vector<LockedKind> Rest = {};
};

std::optional<Locked> LockedAmong(const std::vector<LockedKind>& missing);

using PlanResult = std::variant<Plan, InvalidRate, TooLarge, Locked>;

// parts 가운데 해제하지 않은 것을 made 가 알리는 것보다 앞에 더한다.
std::variant<Plan, Locked> AlsoNeeds(const std::vector<Part>& parts, const Catalog& catalog, std::variant<Plan, Locked> made);

constexpr double PoleTop = 7.0;
constexpr std::int32_t MaxLanes = 8;
constexpr std::int32_t MaxStoreys = 3;

// 물건 대신 전력을 만드는 품목. 생산량의 단위가 MW 다.
bool MakesPower(Product product);
// 물건을 만들지 않고 쌓아 두는 창고. 생산량의 단위가 줄이다.
bool Stores(Product product);
bool Stores(Part machine);
std::int32_t MaxStoreysOf(const Request& request);
bool HasStoreys(const Request& request);
// 실제로 짓는 층수.
std::int32_t StoreysOf(const Request& request);
std::int32_t ExtractorsFor(double waterPerMinute, double perExtractor);

// 한 층에 놓을 수 있는 줄 수.
std::int32_t MaxLinesOf(const Request& request);
// 통합 공장은 해제한 레시피와 벨트에 따라 달라진다.
std::int32_t MaxLinesOf(const Request& request, const Catalog& catalog);
// 층마다 같은 줄을 되풀이하면 층수, 통합 공장처럼 한 줄이 여러 층에 걸치면 1.
std::int32_t RepeatedStoreysOf(const Request& request);

// 벽이 아주 높으면 창문을 여러 단으로 나눈다.
constexpr double WindowStepMeters(double topMeters) { return topMeters > 36.0 ? 20.0 : topMeters > 20.0 ? 12.0 : topMeters; }
// 줄 하나의 생산량. 해제하지 않은 품목은 알 수 없다.
std::optional<double> LineRateOf(const Request& request, const Catalog& catalog);
// 창고면 층마다 같은 수의 줄이 되게 올린다.
double WholeRate(const Request& request);
// 고른 층수의 최대 생산량으로 줄인 값.
double LimitedRate(const Request& request, const Catalog& catalog);

double EavesOf(const Plan& plan);

double StoreyMetersOf(const Request& request);
double TopMetersOf(const Request& request);

std::vector<double> RawsPerMinute(const Plan& plan);

PlanResult MakePlan(const Request& request, const Catalog& catalog, const std::vector<ItemAmount>& owned);

std::int32_t MinutesToMake(std::int32_t amount, double perMinute);

bool OwnsPart(std::size_t style, Part part);

// 고른 스타일에서 쓸 수 없으면 첫 스타일로 대신한다.
std::optional<std::size_t> UsableStyle(const Catalog& catalog, std::size_t style, Part part);

// 플레이어가 바깥에서 이을 벨트 수.
struct OutsideBelts
{
	// Plan 의 Raws 하나마다 이만큼이다.
	std::int32_t Ore = 0;
	std::int32_t Product = 0;
	std::int32_t SecondOre = 0;
	std::int32_t Water = 0;
	std::int32_t FluidOut = 0;
};

OutsideBelts OutsideBeltsOf(const Plan& plan);

void AddCost(std::vector<ItemAmount>& total, const std::vector<ItemAmount>& cost, std::int32_t times);

std::vector<ItemAmount> TotalCost(const Plan& plan, const Catalog& catalog, std::int32_t pillars);

std::vector<ItemAmount> Shortage(const std::vector<ItemAmount>& needed, const std::vector<ItemAmount>& owned);

double OccupiedHeightMeters(const Plan& plan);

std::int32_t CostUnits(double meters, double metersPerCost);
// 게임은 벨트, 승강기, 선로, 파이프, 전선을 반올림해 센다.
std::int32_t RoundedUnits(double meters, double metersPerCost);
std::int32_t BeamUnits(double meters, double metersPerCost);
// 게임이 빔 하나에 허락하는 길이로 나눈다.
std::vector<BeamLine> SplitBeams(const std::vector<BeamLine>& beams);
}
