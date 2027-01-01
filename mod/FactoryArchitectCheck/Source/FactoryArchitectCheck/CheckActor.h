#pragma once

#include "Buildables/FGBuildable.h"
#include "Core/Decoration.h"
#include "Core/RoadPlan.h"
#include "CoreMinimal.h"
#include "Game/FactorySpawner.h"
#include "Game/RailFork.h"
#include "GameFramework/Actor.h"
#include "Ui/ArchitectMenu.h"
#include "CheckActor.generated.h"

class UFGPipeConnectionComponent;
class UFGPowerConnectionComponent;
class UFGPowerInfoComponent;
class UFGFactoryConnectionComponent;
class AFGBuildableStorage;
class AFGBuildableRailroadTrack;
class AFGFreightWagon;
class AFGLocomotive;
class AFGWheeledVehicle;
class APlayActor;
class UBoxComponent;
class ACameraActor;

UCLASS(NotPlaceable, Transient)
class ACheckActor : public AActor
{
	GENERATED_BODY()

public:
	ACheckActor();

	virtual void Tick(float DeltaSeconds) override;

	// 다른 벨트나 승강기와 이어진 벨트에 실린 물건의 수.
	static int32 ItemsOnJoinedBelts(UWorld& World);

	FString Scenario;
	int32 LoadedItems = 0;
	int32 MendedItems = 0;
	int32 MendedJoints = 0;

private:
	struct FInlet
	{
		TWeakObjectPtr<AFGBuildableStorage> Box;
		TSubclassOf<UFGItemDescriptor> Item;
	};

	struct FPipeInlet
	{
		TWeakObjectPtr<UFGPipeConnectionComponent> Port;
		TSubclassOf<UFGItemDescriptor> Item;
		double PerMinute = 0.0;
	};

	struct FFactory
	{
		FString Name;
		FactoryArchitect::Request Request;
		FactoryArchitect::Plan Plan;
		FTransform Site;
		TArray<ArchitectGame::FBuiltPart> Built;
		TArray<FInlet> Inlets;
		TArray<TWeakObjectPtr<AFGBuildableStorage>> Outlets;
		TArray<FPipeInlet> Pipes;
		// 함께 나오는 유체가 건물 밖으로 나가는 파이프.
		TArray<FPipeInlet> Drains;
		double WaterUsed = 0.0;
		double FluidTaken = 0.0;
		int32 IdleSamples = 0;
		int32 MadeBefore = 0;
		int32 Drained = 0;
		// 벨트로만 받은 연료가 가장 적은 발전기의 양.
		int32 LeastFuel = 0;
		int32 ShortHalfway = 0;
		double LitAfter = 0.0;
		TWeakObjectPtr<UFGPowerInfoComponent> Load;
	};

	struct FRoad
	{
		FFactory Place;
		FactoryArchitect::RoadLayout Layout;
		std::size_t Design = 0;
	};

	struct FStation
	{
		FString Name;
		int32 Cars = 1;
		bool bRight = false;
		FactoryArchitect::HallRequest Hall;
		bool bFluid = false;
		FTransform RailSite;
		FTransform Site;
		FactoryArchitect::Plan Plan;
		TArray<ArchitectGame::FBuiltPart> Rail;
		TArray<ArchitectGame::FBuiltPart> Built;
		TArray<ArchitectGame::FBuiltPart> Next;
	};

	struct FYardAsk
	{
		FactoryArchitect::RoadRequest Road;
		int32 Slices = 0;
		double Yaw = 0.0;
		double Along = 0.0;
		double Across = 0.0;
		int32 Stops = 1;
		bool bShut = false;
		FactoryArchitect::HallRequest Hall;
		bool bFluid = false;
	};

	struct FYard
	{
		FString Name;
		FYardAsk Ask;
		FTransform Site;
		FactoryArchitect::Plan Plan;
		TArray<ArchitectGame::FBuiltPart> Built;
	};

	// 창고의 한 줄. 입구에 넣은 물건이 보관함을 지나 출구로 나온다.
	struct FStoreLine
	{
		FString Factory;
		TWeakObjectPtr<UFGFactoryConnectionComponent> Inlet;
		TWeakObjectPtr<UFGFactoryConnectionComponent> Outlet;
		TWeakObjectPtr<AFGBuildableStorage> Box;
		TWeakObjectPtr<AFGBuildableStorage> Sink;
		TSubclassOf<UFGItemDescriptor> Item;
	};

	struct FStep
	{
		double Wait = 0.0;
		TFunction<void()> Run;
		TFunction<bool()> Ready;
	};

	void Start();
	void Then(double Wait, TFunction<void()> Run);
	// Ready 가 되면 바로, 늦어도 Most 초 뒤에 Run 을 한다.
	void Until(double Most, TFunction<bool()> Ready, TFunction<void()> Run);
	bool HasRidden() const;
	bool HasDocked(const FStation& Station, bool bLoads) const;
	bool HasWater();
	void Finish();
	// 실제 땅이 있는 자리에서 땅이 불러와지기를 기다린다.
	void WaitFor(const FVector& At);
	void Report(const FString& Line);
	void Fail(const FString& Line);
	void Add(const FString& Name, const FactoryArchitect::Request& Request);
	void BuildAll();
	TSubclassOf<UFGItemDescriptor> RawInto(const FFactory& Factory, const class AFGBuildableConveyorBelt& Belt) const;
	void Supply(FFactory& Factory);
	void PowerUp(const FFactory& Factory);
	void Refill(const FFactory& Factory) const;
	int32 MadeBy(const FFactory& Factory) const;
	void Look(const FFactory& Factory, const FString& View, const FVector& From, const FVector& To);
	void ShowAll();
	bool bNight = false;
	void Photograph(const FFactory& Factory);
	// 게임의 표시와 함께 찍는다. 화면을 그리지 않으면 아무 단계도 더하지 않는다.
	void ReportForecourt(const FFactory& Factory);
	void Snap(const FString& Name, TFunction<void()> Point);
	void SnapFrom(const FString& Name, const FVector& Eye, const FVector& Aim);
	void StartMeasuring(double Warm, double Measure);
	void MeasureRates();
	void CheckCosts();
	void UnlockBoost();
	void CheckBoost(const FFactory& Factory);
	// 해체할 때 돌려받을 소머슬룹의 수.
	static int32 ShardsIn(AFGBuildable& Building, const ArchitectGame::FGameParts& Parts);
	void StartRoads();
	void StartRails();
	void StartPower();
	void MeasurePower(const FFactory& Factory);
	void LoadFully(FFactory& Factory);
	void MeasureFullLoad(const FFactory& Factory);
	void BurnFirstFuel(FFactory& Factory);
	// 연소기가 태우는 것. 발전소 안에서 만들면 밖에서 받는 원료와 다르다.
	TSubclassOf<UFGItemDescriptor> BurnedBy(const FFactory& Factory) const;
	void DescribeFlow(const FFactory& Factory);
	void PourWater(FFactory& Factory, double DeltaSeconds);
	void DrainFluid(FFactory& Factory, double DeltaSeconds);
	void StartCrossing();
	void PassOver(const FRoad& Below, const FString& Name);
	void JoinRoad(const FVector& From, const FVector& Aim, const FactoryArchitect::RoadRequest& Request, const FString& Name);
	void StartForks();
	// bBreak 면 마지막 신호에서 실패하고 되돌린다.
	void ForkFrom(const FVector& Aim, double Yaw, double Right, bool bDouble, const FString& Name, int32 SignalTiles = 0, bool bBreak = false);
	void CheckFork(int32 Index);
	void StartPlay();
	AActor* Ground(const FVector& Center, const FVector& Size, const FRotator& Turn = FRotator::ZeroRotator);
	void AimAt(const FVector& Target, double Behind = 600.0);
	void PutFloor(const FVector& At);
	void PutBelt(const FVector& From, const FVector& To);
	void ClickBuild(const FString& Name);
	void Stock(int32 Each);
	void Hold(bool bShift, bool bControl);
	void CheckLocks();
	void CheckMenu();
	void CheckClicks();
	void CheckGuide();
	void StartFirst();
	void UnlockWhatIsAsked();
	void CheckBelts();
	void CheckRecipes();
	void CheckBoosts();
	void CheckSupplies();
	void CheckManyRaws();
	void CheckPipedRaws();
	void CheckMixedRaws();
	void CheckParts();
	// 선택 화면에서 넣는 재료와 층수를 골라 통합 공장을 짓는다.
	void StartInsideMenu();
	// 자리를 다 찾은 뒤에 이어 가고, 그동안 가장 길었던 프레임을 잰다.
	void WhenFound(const TCHAR* Name, TFunction<void()> Run);
	void CheckFeeders();
	void CheckPlanning();
	void CheckPlanned();
	void CheckPlannedPower();
	void CheckDigging();
	void StartMine();
	void StartMineReloaded();
	void StartWire();
	void StartDocks();
	void LinkStop();
	void LinkPlatform();
	void LinkFreight();
	AFGBuildable* PutOne(FactoryArchitect::Part Kind, const FTransform& At, FactoryArchitect::RecipeKind Recipe = {});
	void CheckWiring();
	UFGPowerConnectionComponent* PutPole(const FVector& At, double Megawatts, int32 Generators = 1);
	void StartChain();
	void BuildChain();
	void JoinChain();
	void MeasureChain();
	void StartPipe();
	void BuildByPipe();
	void CheckPiping();
	void CheckPipeSplices(UFGPipeConnectionComponent& Near, UFGPipeConnectionComponent& Low);
	void SplicePipe(const FString& Name, const FVector& At, const FString& Told, const FString& Advice, bool bClean = false);
	void ResetFuses();
	void StartPipeReloaded();
	void StartReuse();
	void StartStore();
	void FindStoreLines(const FFactory& Factory);
	void LinkStore();
	void FeedStore();
	void TakeStoreDown();
	void StartFacades();
	void CheckFacadeBeams(const FFactory& Factory);
	void PlaceFacade(std::size_t Facade, const FVector& Aim);
	void BuildReuse();
	void JoinReuse();
	void ReportStocks();
	void EmptyBoxes();
	double Carried = 0.0;
	class UFGPipeConnectionComponent* PumpBelow(const UFGPipeConnectionComponent& Inlet, double Below, double Side);
	void BuildAtMine();
	void CheckLinking();
	bool AreJoined(int32 Wanted) const;
	void CheckReturned(const TCHAR* Name);
	void CheckOutlet();
	void FeedEater();
	// 이어진 출구를 Twin 에 나누고, Other 를 이미 이어진 입구에 모은다.
	void ReportSplice(const TCHAR* Name);
	void CheckSplices(UFGFactoryConnectionComponent& Joined, UFGFactoryConnectionComponent& Other);
	int32 PlatesEaten() const;
	void CheckBurner();
	void CheckSlots();
	void CheckCrossing();
	void ReportPlanning();
	void PutBarrier(const FVector& Center);
	void GiveShards(int32 Count);
	void CheckPlatform();
	void CheckClearance();
	void CheckHeights();
	void StartWays();
	void LooseRail(const FVector& At);
	void StartDrive();
	void KeepPlayer();
	void StartYards();
	void PutYard(const FString& Name, const FYardAsk& Ask);
	void CheckYard(const FYard& Yard);
	void StandAt(int32 Index, int32 Stop);
	void DriveIn(int32 Index, int32 Stop, bool bBack);
	void CheckArrived(int32 Index, int32 Stop, bool bBack);
	void DriveOut(int32 Index, int32 Stop, bool bBack);
	void BuildBend(const TCHAR* Name, std::size_t Design);
	void DriveBend(const TCHAR* Name, TArray<FVector2D> Turns);
	void BuildRound(const TCHAR* Name);
	void DriveRound(const TCHAR* Name);
	void BuildRailTrip();
	void PowerStation(const FStation& Station);
	void SendTrain(const FStation& Station, bool bLoads);
	void CheckTrain(const FStation& Station, bool bLoads);
	TSubclassOf<UFGItemDescriptor> TrainLoad(const FStation& Station) const;
	void Drive(const TCHAR* Name, const TArray<FVector>& Turns, bool bTanker = false);
	FInventoryStack YardLoad(const FYard& Yard) const;
	void PipeStops(int32 Index);
	void Steer();
	void ReportTouching();
	void CheckDriven(const TCHAR* Name);
	void BuildAtWater();
	void MeasureWater();
	bool GivePower(UFGPowerConnectionComponent& Target, double Megawatts = 10000.0);

	struct FDigger
	{
		TWeakObjectPtr<class AFGBuildableResourceExtractor> Miner;
		int32 Purity = 0;
		int32 Grade = 0;
	};
	TArray<FDigger> Diggers;
	TWeakObjectPtr<AActor> Cliff;
	FVector MineMiddle = FVector::ZeroVector;
	// 바라보는 입구와, 광맥을 나눠 받을 모든 입구.
	TWeakObjectPtr<UFGFactoryConnectionComponent> MineInlet;
	TArray<TWeakObjectPtr<UFGFactoryConnectionComponent>> MineInlets;
	TWeakObjectPtr<UFGPipeConnectionComponent> PipeInlet;
	// 물을 쓰지 않는 기계의 입구.
	TWeakObjectPtr<UFGPipeConnectionComponent> WrongPipe;
	TWeakObjectPtr<UFGFactoryConnectionComponent> FedPort;
	TWeakObjectPtr<UFGFactoryConnectionComponent> FreePortOfFed;
	std::vector<FactoryArchitect::ItemAmount> MineCost;
	// 밖에서 구하기로 한 것.
	TArray<TSubclassOf<UFGItemDescriptor>> OutsideItems;
	double ChainGoal = 0.0;
	// 멈춘 공장에서 바깥 전력을 받는 자리.
	TWeakObjectPtr<UFGPowerConnectionComponent> DeadPole;
	// 이은 출구에서 철판을 받는 기계.
	TWeakObjectPtr<class AFGBuildableManufacturer> Eater;
	// Eater 의 벨트를 나누어 받는 기계.
	TWeakObjectPtr<class AFGBuildableManufacturer> Twin;
	int32 EatenBefore = 0;
	TSet<AFGBuildable*> StoodParts;
	// 조준하는 카메라가 바라보는 방위.
	double AimYaw = 0.0;
	void StartReload();
	void StartReloaded();
	int32 CheckBundle(const FString& Name, const TCHAR* When, int32 Wanted);
	ArchitectGame::FBuildOutcome CutBeltOf(const FString& Name);
	ArchitectGame::FBuildOutcome CutLink;
	int32 SplitTracks = 0;
	void StartBundles();
	void StartBundlesReloaded();
	// 모드의 "해체" 단추로 해체 도구를 꺼낸다.
	void PickDismantle(const FString& Name);
	TMap<UClass*, int32> PartsBefore;
	// 저장한 뒤 모드가 없는 게임이 이어서 돌렸는가.
	bool RanWithoutMods() const { return Scenario.StartsWith(TEXT("nomod")); }
	void CheckStock();
	void AskReload();
	void CheckChains(const TCHAR* When, int32 Wanted = 0);
	void SplitChains(const FFactory& Factory);
	void BuildWays();
	void CheckInside(const FFactory& Factory);
	void ClimbStairs(const FFactory& Factory);
	void Walk();
	void Reattach(FFactory& Factory, bool bBoxed);
	void CheckRefunds(const FFactory& Factory);
	void FindPipes(FFactory& Factory);
	void ClickWay(const FString& Name, const FVector& At, bool bBuilds);
	enum class EBreak { InBuild, SplittingRail, AtSeam, InShards };
	void BreakBuild(const FString& Name, bool bClears, EBreak Where = EBreak::InBuild);
	static TArray<FString> Standing(UWorld& World);
	void RefuseWay(const FString& Name, const FVector& At, const FString& Why);
	void OpenWay(ArchitectUi::EMenuPage Page, double Yaw, const FString& Name);
	void CloseWay();
	void CheckPillars(const FString& Name);
	void CheckOrder(const FString& Name, const std::vector<FactoryArchitect::ItemAmount>& Cost, bool bBagFirst, int32 Bag, int32 Stored);
	void CheckPlacing();
	void CheckForecourt();
	void CheckYard();
	void CheckWorldGrid(const FVector& Aim);
	void Give(int32 Each);
	void Expect(bool bGood, const FString& Line);
	void StartStations();
	void StartSignals();
	void TellSignals(const FString& When, int32 Wrong);
	void StartForkSignals();
	void TellAspects();
	void SweepRails(TFunctionRef<bool(const FVector&)> Wanted);
	FString WhyNoForkSignals(const FVector& Aim, bool bAgainst = false);
	bool AddLoop(const FVector& Near, const FString& Name);
	void Ride(AFGBuildableRailroadTrack& Start, const FStation& Station, const TArray<FVector>& Through);
	void CheckRide();
	TArray<ArchitectGame::FBuiltPart> LayRail(const FString& Name, const FTransform& Site);
	void BuildStation(FStation& Station);
	void CheckStation(const FStation& Station);
	void CheckNetwork(const FStation& Station, const TCHAR* When);
	void BuildRail(FRoad& Road);
	void CheckJoined(const FRoad& Before, const FRoad& After);
	void MeasureRail(const FRoad& Road);
	void MeasureRoad(const FRoad& Road);
	void CheckBarriers(const FRoad& Road);
	void CheckDesign(const FRoad& Road);
	void CheckClear(const FRoad& Road);
	void CheckSpace(const FRoad& Before, const FTransform& Next, double Headroom, double Structure = 0.0);
	void CheckPower(const FFactory& Factory);
	void CheckUnits(const FFactory& Factory);
	void CheckSign(const FFactory& Factory);

	UPROPERTY()
	TArray<TObjectPtr<UObject>> KeepAlive;

	UPROPERTY()
	TObjectPtr<ACameraActor> Camera;

	UPROPERTY()
	TObjectPtr<APlayActor> Play;
	TWeakObjectPtr<UClass> FirstMode;

	int32 Frames = 0;
	double StartedAt = 0.0;
	int32 StartedFrame = 0;
	int32 RunningItems = 0;
	UPROPERTY()
	TObjectPtr<AFGLocomotive> Engine;

	UPROPERTY()
	TObjectPtr<AFGFreightWagon> Wagon;

	UPROPERTY()
	TObjectPtr<AFGWheeledVehicle> Car;

	UPROPERTY()
	TObjectPtr<AFGWheeledVehicle> Parked;

	TArray<FYard> Yards;
	int32 PathNodes = 0;
	int32 StopNames = 0;
	TArray<FVector> Turning;
	double CarFloor = 0.0;
	double RoadFloor = 0.0;
	double LastMoved = 0.0;
	double BackUntil = 0.0;
	int32 Backed = 0;
	bool bDocked = false;
	TArray<FVector> Riding;
	double Rode = 0.0;
	int32 LastRise = 0;
	double YardSide = 0.0;
	FString YardReasons;
	TArray<FString> StoodBefore;
	int32 KnownRecipes = 0;
	static constexpr int32 FullBag = 3000;

	ArchitectGame::FGameParts Game;
	TArray<FFactory> Factories;
	TArray<FStoreLine> StoreLines;
	TArray<FRoad> Roads;
	int32 OpenedBarriers = 0;
	TArray<ArchitectGame::FRailFork> Forks;
	TArray<FStation> Stations;
	TArray<ArchitectGame::FBuiltPart> Loose;
	TArray<FStep> Steps;
	int32 NextStep = 0;
	double Due = 0.0;
	double WetSince = -1.0;
	double MeasuredFrom = 0.0;
	double Offset = 0.0;
	double NextHeartbeat = 0.0;
	FString Folder;
	TArray<FString> Lines;
	int32 Failures = 0;
	TArray<FVector> Path;
	bool bWasSaved = false;
	bool bStarted = false;
	bool bFinished = false;
};
