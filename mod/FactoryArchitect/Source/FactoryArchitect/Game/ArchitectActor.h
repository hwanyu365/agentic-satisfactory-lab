#pragma once

#include "../Core/Decoration.h"
#include "../Core/NoticeQueue.h"
#include "../Core/RailPlan.h"
#include "../Core/StationPlan.h"
#include "../Core/SupplyPlan.h"
#include "RailFork.h"
#include "Async/Future.h"
#include "CoreMinimal.h"
#include "FactorySpawner.h"
#include "MineFinder.h"
#include "PipeFinder.h"
#include "WholeDismantle.h"
#include "WireFinder.h"
#include "GameFramework/Actor.h"
#include "ArchitectActor.generated.h"

class IInputProcessor;
class ULineBatchComponent;
class UTexture2D;
struct FKey;

namespace ArchitectUi
{
class SArchitectHud;
class SArchitectMenu;
enum class EMenuPage;
struct FHudState;
struct FMenuState;
struct FBoostCard;
struct FMenuActions;
struct FRecipeCard;
struct FRecipeRow;
struct FTheme;
}

UCLASS(NotPlaceable, Transient)
class AArchitectActor : public AActor
{
	GENERATED_BODY()

public:
	AArchitectActor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	void OpenMenu();

	// 처리한 입력은 게임에 넘기지 않는다.
	bool HandleKey(const FKey& Key, bool bRepeat);
	bool HandleMouse(const FKey& Button);
	bool HandleWheel(float Delta);

private:
	enum class EMode
	{
		Idle,
		Menu,
		Preview,
		Road
	};

	enum class ESnap
	{
		None,
		Floor,
		Grid
	};

	struct FSpot
	{
		FactoryArchitect::SitePose Pose;
		FactoryArchitect::FloorHeight Height;
		double NearZ = 0.0;
		ESnap Snap = ESnap::None;
	};

	enum class ESurface
	{
		Ground,
		Building,
		Ignored
	};

	struct FSiteCheck
	{
		FTransform Site = FTransform::Identity;
		TArray<FVector> Pillars;
		std::vector<std::size_t> CoveredWalls;
		std::vector<std::size_t> CoveredFloors;
		// 받침으로 쓰는, 이미 깔린 토대.
		std::vector<FactoryArchitect::FloorTile> Standing;
		// 부지에서 가장 높은 땅.
		TOptional<double> Ground;
		TOptional<ArchitectGame::FBlocker> Blocker;
		FString Problem;
		FString Advice;
		std::vector<FactoryArchitect::Decor> BlockedDecor;
		bool bHasSite = false;
	};

	struct FRoadCheck
	{
		bool bPlanned = false;
		bool bSnapped = false;
		TOptional<FTransform> RailEnd;
		TOptional<ArchitectGame::FRailFork> Fork;
		FTransform Site = FTransform::Identity;
		FactoryArchitect::RoadLayout Layout;
		FactoryArchitect::Plan Chosen;
		TArray<FVector> Pillars;
		TArray<ArchitectGame::FBuiltPart> Cleared;
		std::vector<FactoryArchitect::ItemAmount> Cost;
		FString Problem;
		FString Advice;
	};

	struct FMineCheck
	{
		ArchitectGame::FMineLink Link;
		// 바라본 입구.
		TWeakObjectPtr<UFGFactoryConnectionComponent> Inlet;
		ArchitectGame::FNodePurity Purity;
		TSubclassOf<UFGItemDescriptor> Item;
		// 해제한 등급으로 이 광맥에서 캘 수 있는 가장 많은 양이나, 출구에서 나오는 양.
		double Most = 0.0;
		std::optional<double> Need;
		// 이미 이어진 곳이 있을 때의 양. 그 벨트를 나누어 쓰거나 모을 때만 Flow 가 있다.
		FactoryArchitect::SpliceLoad Load;
		std::optional<FactoryArchitect::SpliceFlow> Flow;
		// 고른 입구의 앞 벨트에 이미 지나는 양.
		double Passing = 0.0;
		// 하역장의 출구라 얼마나 나올지 알 수 없다. Most 는 벨트의 한도다.
		bool bDock = false;
	};

	struct FPipeCheck
	{
		ArchitectGame::FPipeLink Link;
		TSubclassOf<UFGItemDescriptor> Item;
		// 출구에서 나오는 양(m³).
		double Given = 0.0;
		std::optional<double> Need;
		FactoryArchitect::PipeFlow Flow;
		double LiftShort = 0.0;
		bool bFeedsGenerator = false;
		// 남는 만큼 파이프가 차면 이 유체를 함께 내는 기계가 멈춘다.
		bool bBacksUp = false;
		// 하역장의 출구라 얼마나 나올지 알 수 없다. Given 은 입구에 필요한 양이다.
		bool bDock = false;
		// 출구에 이미 이어진 곳이 쓰는 양.
		double Used = 0.0;
	};

	// 여러 프레임에 나누어 보는 접합부 자리.
	struct FPipeSearch
	{
		TWeakObjectPtr<UFGPipeConnectionComponent> Outlet;
		TWeakObjectPtr<UFGPipeConnectionComponent> Inlet;
		int32 Candidates = 0;
		// 다음에 볼 후보. 0 이면 이어서 볼 것이 없다.
		int32 Next = 0;
		FPipeCheck Shown;
		FString First;
	};

	struct FWireCheck
	{
		ArchitectGame::FWireLink Link;
		// 두 곳을 모두 골랐으면 합이다.
		FactoryArchitect::PowerLoad Load;
		double Short = 0.0;
		bool bTripped = false;
	};

	// 여러 프레임에 나누어 보는 배선 후보.
	struct FMineSearch
	{
		TWeakObjectPtr<AFGResourceNode> Node;
		TWeakObjectPtr<UFGFactoryConnectionComponent> Outlet;
		TWeakObjectPtr<UFGFactoryConnectionComponent> Inlet;
		int32 Candidates = 0;
		// 다음에 볼 후보. 0 이면 이어서 볼 것이 없다.
		int32 Next = 0;
		FMineCheck Shown;
		FString First;
	};

	struct FSharedInlet
	{
		ArchitectGame::FMineInlet Inlet;
		double PerMinute = 0.0;
	};

	void StartRoad();
	void UpdateRoad();
	void PlanRoad();
	void DrawRoad();
	void ClickRoad();
	void BackFromRoad();
	bool OnRail() const;
	bool OnDock() const;
	bool OnYard() const;
	bool OnMine() const;
	// Seconds 를 넘기면 멈추고 다음 부름에서 이어 본다.
	void PlanMine(double Seconds = MAX_dbl);
	// 첫째가 바라본 입구다.
	TArray<FSharedInlet> SharedInlets(const ArchitectGame::FMineInlet& Aimed, const ArchitectGame::FInletUse& Use) const;
	// MineCheck.Link.Share 까지 길을 놓는다. 놓을 수 없으면 이유를 낸다.
	FString FitMine();
	// 이을 수 있는 광맥이나 출구를 MineCheck 에 채운다. 쓸 수 없으면 이유를 낸다.
	FString AimAtNode(AFGResourceNode& Node);
	FString AimAtOutlet(UFGFactoryConnectionComponent& Outlet);
	// 이어진 입구에 모을 수 있으면 이미 들어오는 양을 MineCheck 에 채운다. 모을 수 없으면 이유를 낸다.
	FString AimAtJoined(const UFGFactoryConnectionComponent& Inlet, const std::optional<double>& Need);
	void AddSpliceCost();
	FString SharedAdvice() const;
	bool IsAboveGround(const std::vector<FactoryArchitect::LinkBelt>& Belts) const;
	bool CrossesRock(const std::vector<FactoryArchitect::LinkBelt>& Belts) const;
	void PlaceBeltPoles();
	void PlacePoles(const FactoryArchitect::LinkRoute& Route, const TArray<double>& Heights, TArray<ArchitectGame::FBeltPole>& Poles) const;
	bool IsTaken(const TArray<ArchitectGame::FBeltBox>& Boxes) const;
	// 땅을 넘을 수 없으면 이유를 낸다. What 은 놓는 것의 이름이다.
	// 다른 벨트나 파이프에 막힌 길이면 그 위로 넘긴다. 넘을 수 없으면 거짓이고 Route 를 바꾸지 않는다.
	bool RaiseOverBelts(FactoryArchitect::LinkRoute& Route, TFunctionRef<TArray<ArchitectGame::FBeltBox>()> Boxes) const;
	FString RaiseOverGround(FactoryArchitect::LinkRoute& Route, const TCHAR* What) const;
	void DrawRing(const FVector& Center, double Radius, const FLinearColor& Tint);
	void DrawBelts(const std::vector<FactoryArchitect::LinkBelt>& Belts, const FLinearColor& Tint);
	void DrawPoles(const TArray<ArchitectGame::FBeltPole>& Poles, const FLinearColor& Tint);
	bool OnPipe() const;
	// 정한 때를 넘기면 멈추고 Hold 로 앞의 것을 보인다.
	void PlanPipe(const FVector& Eye, UFGPipeConnectionComponent& Outlet, double Until, TFunctionRef<void(const UFGPipeConnectionComponent&, const UFGPipeConnectionComponent&)> Hold);
	void PricePipe(const ArchitectGame::FPipeSide& From, const ArchitectGame::FPipeSide& Into);
	FString AimAtPipe(const UFGPipeConnectionComponent& Outlet, const ArchitectGame::FPipeSide& From);
	FString FitPipe();
	void DrawPipe();
	void ClickPipe();
	ArchitectUi::FHudState PipeHudState() const;
	static FString PumpText(double Short);
	// 다른 종류의 자리에서 시작했던 것을 잊는다.
	void ForgetStart();
	bool OnWire() const;
	void PlanWire(const FVector& Eye, UFGPowerConnectionComponent& From);
	// 전력선을 걸 수 없으면 이유를 낸다.
	FString AimAtSocket(const UFGPowerConnectionComponent& Port) const;
	FString FitWire();
	void DrawWire();
	void ClickWire();
	ArchitectUi::FHudState WireHudState() const;
	static FString PowerWarning(const FWireCheck& Check);
	void DrawMine();
	void ClickMine();
	double MinerMegawatts(std::size_t Grade) const;
	ArchitectUi::FHudState MineHudState() const;
	void FillMineMenu(ArchitectUi::FMenuState& State) const;
	bool OnLoop() const;
	// 시작점을 고르지 않고 한 번에 놓는다.
	bool InOneClick() const;
	void PlaceSupports(const std::vector<FactoryArchitect::RoadSupport>& Supports, bool bShaped);
	void CheckShortage();
	void PlanDock();
	void PlanLoop();
	void CheckLevelSite(double Headroom);
	void PlanYard();
	void DropBlockedFacade(FactoryArchitect::HallRequest Hall, const TFunction<std::variant<FactoryArchitect::Plan, FactoryArchitect::Locked>(const FactoryArchitect::HallRequest&)>& Make);
	double GroundAbove(double Length, double Width) const;
	void DrawDock();
	void BuildDock();
	ArchitectUi::FHudState DockHudState() const;
	void FillDockMenu(ArchitectUi::FMenuState& State) const;
	void FillWayMaterials(ArchitectUi::FMenuState& State, const std::vector<FactoryArchitect::ItemAmount>& Costs) const;
	FactoryArchitect::RoadRequest BedRequest() const;
	ArchitectUi::FHudState RoadHudState() const;
	void FillRoadMenu(ArchitectUi::FMenuState& State) const;
	void FillSupplies(ArchitectUi::FMenuState& State, const FactoryArchitect::Plan& Chosen) const;
	void FillFeeders(ArchitectUi::FMenuState& State, const FactoryArchitect::Plan& Chosen) const;

	bool OnPlan() const;
	// 한 채로 만들 수 없는 양도 담는다.
	bool CanPlan() const;
	FString SessionName() const;
	void LoadSupply(const FString& Session);
	void SaveSupply();
	// 바뀐 것이 없으면 다시 계산하지 않는다.
	void RefreshSupply();
	const FactoryArchitect::SupplyFactory* PickedFactory() const;
	void AddToSupply();
	void PlaceFromSupply();
	void CountBuilt(const FactoryArchitect::Plan& Chosen);
	void FillPlanMenu(ArchitectUi::FMenuState& State) const;
	void BindPlan(ArchitectUi::FMenuActions& Actions);

	bool Prepare();
	void CloseMenu();
	void StartDismantle();
	void StartPreview();
	void StopPreview();
	void UpdatePreview();
	bool RefreshPreview();
	void MoveTo(const FSpot& Next);
	FSpot FindSpot(const FVector& Aim);
	FactoryArchitect::SiteSize SizeOfSite() const;
	void Turn(int32 Quarters);
	void NudgeBy(double Forward, double Right);
	void RaiseBy(double Up);
	FactoryArchitect::Plan ChosenPlan() const;
	std::vector<std::size_t> FloorsCoveredIn(const FactoryArchitect::Plan& Chosen) const;
	void DrawPreview();
	void BuildHere();
	void Replan();
	// 통합 공장의 자리를 모르면 다른 스레드에서 찾기 시작한다.
	bool KnowsLayout();
	void Notify(FactoryArchitect::NoticeKind Kind, const FString& Title, const FString& Body = FString());
	void UndoBuild(const ArchitectGame::FBuildOutcome& Outcome);

	FString WhyBlocked() const;
	FString FasterBeltAdvice(std::size_t Grade) const;
	FString StorageBeltAdvice(std::size_t Grade) const;
	double BeltPerMinuteOf(std::size_t Grade) const;
	ArchitectUi::FMenuState MenuState() const;
	ArchitectUi::FHudState HudState() const;
	void RefreshMenu();
	UTexture2D* IconOf(FactoryArchitect::ItemId Item) const;
	FString DescribeShortage(const FactoryArchitect::Plan& Chosen) const;
	std::vector<FactoryArchitect::ItemAmount> Owned() const;
	bool CanPlace() const;
	FSiteCheck CheckSite(const FSpot& At);
	bool IsYardBlocked(const FSiteCheck& Check, const FactoryArchitect::Plan& Chosen) const;
	void ScanFloors(const FVector& At);
	static bool IsOnFloor(const FSiteCheck& Check, const FVector& Point);
	// 이미 깔린 토대가 없는 칸의 바닥 아래에 건물이 있다. Low 와 High 는 칸의 경계다.
	TOptional<ArchitectGame::FBlocker> UnderfootBlocker(const FSiteCheck& Check, const FVector2D& Low, const FVector2D& High, double Bottom) const;
	bool TraceSurface(const FVector& Start, const FVector& End, FVector& OutPoint, ESurface& OutSurface, bool bThroughBuildings = false, ArchitectGame::FBlocker* OutBlocker = nullptr) const;
	ESurface Classify(const FHitResult& Hit) const;

	TSharedRef<ArchitectUi::SArchitectMenu> MakeMenu();
	void SetProduct(FactoryArchitect::Product Product);
	void PickFeeder(FactoryArchitect::Product Item);
	void LeaveFeeder();
	void PickRecipe(FactoryArchitect::RecipeKind Recipe);
	void SetParts(bool bMade);
	void SetInside(int32 Steps);
	// 넣는 재료마다 카드 하나. 고를 수 없는 품목이면 카드가 없다.
	ArchitectUi::FRecipeRow InsideRow() const;
	// 통합 공장의 기계 수와 밖에서 받는 양.
	ArchitectUi::FRecipeCard InsideCardOf(const FactoryArchitect::Request& One, int32 Choice, const FText& Name) const;
	// 줄의 수를 되도록 그대로 두고 만드는 방법을 바꾼다.
	void Remake(const FactoryArchitect::Request& Wanted);
	void ToggleBoost(FactoryArchitect::RecipeKind Recipe);
	ArchitectUi::FBoostCard BoostCardOf(FactoryArchitect::RecipeKind Recipe) const;
	FString BoostItemName() const;
	// 증폭했거나 켜지 않았으면 비어 있다.
	FString WhyNotBoosted(const FactoryArchitect::Plan& Chosen) const;
	// 고를 것이 있는 단계만. 해제하지 않은 대체 레시피의 수를 낸다.
	int32 AddRecipeRows(const FactoryArchitect::Request& Wanted, ArchitectUi::FRecipeRow& PartsRow, TArray<ArchitectUi::FRecipeRow>& Rows) const;
	// 그렇게 만들 때 한 줄의 생산량과 원료.
	ArchitectUi::FRecipeCard CardOf(FactoryArchitect::Request One, int32 Choice, const FText& Name) const;
	int32 StoreysToBuild() const;
	void LimitRate();
	class AFGCharacterPlayer* GetCharacter() const;
	APlayerController* GetController() const;

	UPROPERTY()
	TObjectPtr<ULineBatchComponent> Lines;

	// 화면과 배치 목록은 GC 가 모르는 구조체로 클래스를 들고 있다.
	UPROPERTY()
	TArray<TObjectPtr<UObject>> KeepAlive;

	ArchitectGame::FGameParts Game;
	// 월드를 다시 불러와도 마지막에 고른 값을 기억한다.
	static FactoryArchitect::Request Request;
	FactoryArchitect::PlanResult Result;
	bool bFinding = false;
	TFuture<void> Finding;
	FSiteCheck Current;
	FSpot Spot;
	bool bLocked = false;
	static FactoryArchitect::RoadRequest Road;
	static FactoryArchitect::RailRequest Rail;
	static FactoryArchitect::DockRequest Dock;
	static ArchitectUi::EMenuPage Page;
	static FactoryArchitect::SupplyRequest SupplyWanted;
	static FString SupplyPath;
	static std::string SupplyText;
	static FactoryArchitect::Product SupplyPick;
	FactoryArchitect::SupplyPlan Supplied;
	std::string SuppliedFor;
	TOptional<FVector> RoadStart;
	// 방금 지은 길이나 기존 선로의 끝. 이어 지을 때 이 자리와 방향에서 떠난다.
	TOptional<FTransform> RoadJoin;
	bool bRoadFromRail = false;
	// 기존 선로에서 갈라져 시작했을 때만 있다.
	TOptional<ArchitectGame::FRailFork> RoadFork;
	FVector RoadAim = FVector::ZeroVector;
	FRoadCheck RoadCheck;
	// 먼저 고른 광맥이나 출구, 전력을 잇는 자리. 하나만 있다.
	TWeakObjectPtr<AFGResourceNode> MineNode;
	TWeakObjectPtr<UFGFactoryConnectionComponent> MineOutlet;
	TWeakObjectPtr<UFGPipeConnectionComponent> PipeOutlet;
	TWeakObjectPtr<UFGPowerConnectionComponent> PowerFrom;
	FMineCheck MineCheck;
	FPipeCheck PipeCheck;
	FWireCheck WireCheck;
	FMineSearch MineSearch;
	FPipeSearch PipeSearch;
	bool bRoadOtherWay = false;
	std::vector<FactoryArchitect::FloorTile> Floors;
	FVector FloorsAt = FVector::ZeroVector;
	double NextFloorScan = 0.0;
	double BaseYaw = 0.0;
	int32 Turns = 0;
	double LineRate = 20.0;
	// 재료를 누르기 직전에 고른 공장들. 마지막 것으로 돌아간다.
	TArray<FactoryArchitect::Request> Users;
	EMode Mode = EMode::Idle;
	ArchitectGame::FWholeDismantle Dismantling;
	bool bReady = false;
	bool bAiming = false;
	FString ShortageText;
	FString DecorText;
	bool bHasCanopy = false;
	bool bHasContainers = false;
	std::vector<FactoryArchitect::BeamLine> FacadeBeams;
	double NextShortageCheck = 0.0;
	FactoryArchitect::NoticeQueue Notices;
	TSharedPtr<ArchitectUi::FTheme> Theme;
	TSharedPtr<ArchitectUi::SArchitectMenu> Menu;
	TSharedPtr<ArchitectUi::SArchitectHud> Hud;
	TSharedPtr<IInputProcessor> Input;
};
