#pragma once

#include "../Core/RailPlan.h"
#include "../Core/StationPlan.h"
#include "ArchitectShapes.h"
#include "Framework/Text/TextLayout.h"
#include "Widgets/SCompoundWidget.h"

class SScrollBox;
class SUniformGridPanel;
class SVerticalBox;
class UTexture2D;

namespace ArchitectUi
{
// 도로 화면이 재료를 어림해 보이는 길이.
constexpr int32 RoadSampleSlices = 12;

constexpr float PanelWidth = 1160.0f;
constexpr float ChoicesWidth = 640.0f;
// 화면 배율이 0.67 배여도 한 픽셀이 남는 굵기.
constexpr float Hairline = 1.5f;
constexpr float NearEdge = 28.0f;
constexpr float FarEdge = 24.0f;
// 고르는 쪽과 결과 쪽에서 글이 쓰는 폭.
constexpr float ChoiceTextWidth = ChoicesWidth - NearEdge - FarEdge;
constexpr float ResultTextWidth = PanelWidth - ChoicesWidth - Hairline - NearEdge - FarEdge;

enum class EMenuPage
{
	Factory,
	Road,
	Rail,
	Dock,
	Mine,
	Plan
};

struct FMinerRow
{
	FText Name;
	bool bLocked = false;
	// MinePurities 와 순서가 같다.
	TArray<FText> Rates;
};

struct FProductCard
{
	FText Name;
	UTexture2D* Icon = nullptr;
	bool bLocked = false;
};

struct FMaterialRow
{
	FText Name;
	UTexture2D* Icon = nullptr;
	int32 Needed = 0;
	int32 Owned = 0;
};

struct FUnlockRow
{
	FText Name;
	// 해제하는 곳. 알 수 없으면 비어 있다.
	FText Where;
};

struct FRecipeCard
{
	int32 Recipe = 0;
	FText Name;
	FText Rate;
	FText Raw;
};

// 대체 레시피를 고를 수 있는 생산 단계.
struct FRecipeRow
{
	FText Name;
	UTexture2D* Icon = nullptr;
	int32 Chosen = 0;
	TArray<FRecipeCard> Cards;
};

// 소머슬룹을 넣을 수 있는 생산 단계.
struct FBoostCard
{
	int32 Recipe = 0;
	FText Name;
	UTexture2D* Icon = nullptr;
	bool bOn = false;
	FText Shards;
	FText Effect;
};

struct FSupplyCell
{
	FText Nodes;
	FText Belt;
};

struct FSupplyRow
{
	FText Raw;
	// SupplyPurities 와 순서가 같다.
	TArray<FSupplyCell> Cells;
};

// 재료를 만드는 공장으로 이어 고르는 자리.
struct FFeederRow
{
	int32 Product = 0;
	FText Name;
	UTexture2D* Icon = nullptr;
	double PerMinute = 0.0;
	// 해제하지 않아 정할 수 없으면 0 이다.
	int32 Factories = 0;
};

struct FPlanGoal
{
	int32 Product = 0;
	FText Name;
	UTexture2D* Icon = nullptr;
	double PerMinute = 0.0;
};

// 계획에 드는 공장 하나.
struct FPlanRow
{
	int32 Product = 0;
	FText Name;
	UTexture2D* Icon = nullptr;
	// 이미 만드는 양과 부산물로 모두 채웠으면 0 이다.
	int32 Factories = 0;
	double Need = 0.0;
	double Made = 0.0;
	double Stock = 0.0;
	double Built = 0.0;
	// 다른 공장의 부산물로 채우는 양.
	double Reused = 0.0;
};

// 밖에서 구할 것이나 함께 나오는 것.
struct FPlanFlow
{
	FText Name;
	UTexture2D* Icon = nullptr;
	FText Amount;
	FText Detail;
	bool bLocked = false;
};

struct FPlanMenu
{
	TArray<FPlanGoal> Goals;
	bool bSavesRaw = false;
	bool bReuses = true;
	bool bMeetsPower = false;
	// 전력을 맞출 발전소의 품목.
	int32 Plant = static_cast<int32>(FactoryArchitect::Product::CoalPower);
	// 전력을 맞출 수 없는 이유. 맞췄으면 비어 있다.
	FText PowerNote;
	TArray<FPlanRow> Rows;
	// Rows 의 자리. 고른 것이 없으면 INDEX_NONE 이다.
	int32 Picked = INDEX_NONE;
	FText PickedFacts;
	bool bPinned = false;
	FRecipeRow Parts;
	TArray<FRecipeRow> Recipes;
	TArray<FPlanFlow> Outside;
	TArray<FPlanFlow> Byproducts;
	int32 Factories = 0;
	double Megawatts = 0.0;
	// 계획한 발전소와 이미 있는 발전소가 내는 전력.
	double Generated = 0.0;
	TArray<FMaterialRow> Materials;
	FText Blocked;
};

struct FMenuState
{
	TArray<FProductCard> Products;
	// 보관함과 산업용 보관함.
	TArray<FProductCard> Storages;
	int32 Product = 0;
	const FProductCard& CardOf(int32 Item) const { return FactoryArchitect::Stores(static_cast<FactoryArchitect::Product>(Item)) ? Storages[Item - static_cast<int32>(FactoryArchitect::Product::SmallStorage)] : Products[Item]; }
	// 넣는 재료를 고르는 선택. 번호는 안에서 만드는 단계의 수이고 0 은 기존 배치다.
	FRecipeRow Inside;
	// 두 부품을 밖에서 받거나(0) 만드는(1) 선택. 고를 수 없으면 카드가 없다.
	FRecipeRow Parts;
	TArray<FRecipeRow> Recipes;
	// 이 공장에 쓸 수 있지만 해제하지 않은 대체 레시피의 수.
	int32 LockedRecipes = 0;
	// 발전소에서 해제하지 않은 연료와 해제하는 곳.
	FText LockedFuels;
	TArray<FBoostCard> Boosts;
	bool bBoostLocked = false;
	FText BoostOwned;
	double PerMinute = 0.0;
	double PerLine = 0.0;
	// 모든 층의 합.
	int32 Lines = 0;
	// 한 층의 최대.
	int32 MaxLines = 0;
	int32 Storeys = 1;
	// 고른 것보다 낮게 지으면 그 층수. 정하지 못했으면 0 이다.
	int32 BuiltStoreys = 0;
	int32 MaxStoreys = FactoryArchitect::MaxStoreys;
	// 물건 대신 전력을 만든다. 생산량의 단위가 MW 이고, 아래에 따로 적은 것이 아니면 둘째 원료가 물(m³)이다.
	bool bPower = false;
	// 연료 발전은 물 없이 파이프 하나만 받는다.
	bool bFuelPower = false;
	bool bNuclearPower = false;
	// 바이오매스 발전은 물 없이 벨트 하나만 받는다.
	bool bBiomassPower = false;
	// 연료를 발전소 안에서 만든다.
	bool bMakesFuel = false;
	// 물건을 쌓아 둔다. 생산량의 단위가 줄이다.
	bool bStore = false;
	bool bWithBuilding = true;
	// 건물 없이 토대만 깐다.
	bool bDeck = false;
	std::size_t Style = 0;
	std::size_t Shape = 0;
	std::size_t Facade = 0;
	std::size_t Interior = 0;
	std::size_t Entrance = 0;
	// 장식 말고 부품 일부를 해제하지 않은 스타일.
	TArray<bool> StyleLocked;

	// 비어 있지 않으면 지을 수 없는 이유다. 그때는 아래 값을 쓰지 않는다.
	FText Blocked;
	// 해제할 것이 둘 이상일 때만 모두 담는다.
	TArray<FUnlockRow> Unlocks;
	int32 WidthTiles = 0;
	int32 DepthTiles = 0;
	double ForecourtMeters = 0.0;
	double HeightMeters = 0.0;
	double StoreyMeters = 0.0;
	double TopMeters = FactoryArchitect::EavesMeters;
	bool bPiers = false;
	bool bCanopy = false;
	bool bSign = false;
	bool bSpires = false;
	bool bFacade = false;
	int32 Smelters = 0;
	int32 Constructors = 0;
	int32 Assemblers = 0;
	int32 Foundries = 0;
	int32 Manufacturers = 0;
	int32 Accelerators = 0;
	int32 Blenders = 0;
	int32 Refineries = 0;
	int32 Encoders = 0;
	int32 Converters = 0;
	int32 Packagers = 0;
	int32 Generators = 0;
	int32 Extractors = 0;
	// 보관함의 칸을 모두 더한 수.
	int32 Slots = 0;
	// 창고의 벨트 하나가 나르는 양.
	double BeltPerMinute = 0.0;
	double MaxPerMinute = 0.0;
	double OrePerMinute = 0.0;
	double SecondOrePerMinute = 0.0;
	double WastePerMinute = 0.0;
	int32 RawKinds = 1;
	// RawKinds 가운데 파이프로 받는 재료의 수.
	int32 FluidKinds = 0;
	// 재료마다 벨트의 수가 다를 때 모두 더한 수. 같으면 0 이다.
	int32 UnevenBelts = 0;
	// 벨트로 받는 재료의 합.
	double RawsPerMinute = 0.0;
	// 파이프로 받는 재료의 합(m³).
	double FluidsPerMinute = 0.0;
	FactoryArchitect::OutsideBelts Belts;
	FText Raw;
	// 원료가 하나면 비어 있다.
	FText SecondRaw;
	double Megawatts = 0.0;
	bool bFree = false;
	TArray<FMaterialRow> Materials;
	TArray<FText> Notes;
	TArray<FFeederRow> Feeders;
	// 재료를 누르기 전에 고른 품목. 이어 고르지 않았으면 비어 있다.
	FText FeederOf;
	// 비어 있으면 광맥에서 캐는 원료가 없다.
	TArray<FSupplyRow> Supplies;
	TArray<FText> SupplyPurities;
	// 광맥의 수를 정할 수 없는 이유.
	FText SupplyNote;

	EMenuPage Page = EMenuPage::Factory;
	FPlanMenu Plan;
	bool bCanPlan = true;
	FactoryArchitect::RoadRequest Road;
	FactoryArchitect::RailRequest Rail;
	FactoryArchitect::DockRequest Dock;
	TArray<FText> MinePurities;
	TArray<FMinerRow> Miners;
	bool bStationLocked = false;
	bool bYardLocked = false;
	bool bSolidDockLocked = false;
	bool bFluidDockLocked = false;
	bool bRailLocked = false;
	bool bSignalLocked = false;
	FText RoadBlocked;
	bool bAsphaltLocked = false;
	bool bBarrierLocked = false;
	bool bLanesLocked = false;
	bool bBedLocked = false;
	TArray<FMaterialRow> RoadMaterials;
	TArray<bool> DesignLocked;
	FText DesignNote;
	// 스타일마다 하역장의 건물에 쓸 부품 중 해제하지 않은 것이 있는지.
	TArray<bool> HallLocked;
};

struct FMenuActions
{
	TFunction<void(int32)> PickProduct;
	TFunction<void(int32)> PickFeeder;
	TFunction<void()> LeaveFeeder;
	TFunction<void(int32)> PickRecipe;
	TFunction<void(bool)> SetParts;
	TFunction<void(int32)> SetInside;
	TFunction<void(int32)> ToggleBoost;
	TFunction<void(double)> SetRate;
	TFunction<void(bool)> SetBuilding;
	TFunction<void(bool)> SetDeck;
	TFunction<void(std::size_t)> PickStyle;
	TFunction<void(std::size_t)> PickShape;
	TFunction<void(std::size_t)> PickFacade;
	TFunction<void(std::size_t)> PickInterior;
	TFunction<void(std::size_t)> PickEntrance;
	TFunction<void(int32)> PickStoreys;
	TFunction<void(EMenuPage)> PickPage;
	TFunction<void(const FactoryArchitect::RailRequest&)> SetRail;
	TFunction<void(const FactoryArchitect::DockRequest&)> SetDock;
	TFunction<void(const FactoryArchitect::RoadRequest&)> SetRoad;
	TFunction<void()> AddToPlan;
	// 양이 0 이면 뺀다.
	TFunction<void(int32, double)> SetGoal;
	TFunction<void(int32, double)> SetStock;
	TFunction<void(int32)> ForgetBuilt;
	TFunction<void(bool)> SetSavesRaw;
	TFunction<void(bool)> SetReuses;
	TFunction<void(bool)> SetMeetsPower;
	TFunction<void(int32)> PickPlant;
	TFunction<void(int32)> PickPlanned;
	TFunction<void(int32)> PickPlanRecipe;
	TFunction<void(bool)> SetPlanParts;
	TFunction<void()> UnpinPlanned;
	TFunction<void()> Place;
	TFunction<void()> Dismantle;
	TFunction<void()> Close;
};

// 건물의 스타일과 형태를 읽고 바꾸는 자리.
struct FLookChoice
{
	TFunction<bool()> IsBuilt;
	TFunction<std::size_t()> Style;
	TFunction<std::size_t()> Shape;
	TFunction<bool(std::size_t)> IsLocked;
	TFunction<void(bool)> SetBuilt;
	TFunction<void(std::size_t)> PickStyle;
	TFunction<void(std::size_t)> PickShape;
	// 지붕만 덮는 선택지가 없으면 비워 둔다.
	TFunction<bool()> IsOpen;
	TFunction<void(bool)> SetOpen;
	// 토대만 까는 선택지가 없으면 비워 둔다.
	TFunction<bool()> IsDeck;
	TFunction<void(bool)> SetDeck;
	TFunction<std::size_t()> Facade;
	TFunction<void(std::size_t)> PickFacade;
	const TCHAR* Toggle = TEXT("");
	bool bHasStoreys = false;
	bool bHasSpires = false;
};

class FACTORYARCHITECT_API SArchitectMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SArchitectMenu) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args, const TSharedRef<FTheme>& InTheme, const FMenuState& InState, const FMenuActions& InActions);
	void Show(const FMenuState& InState);
	void OpenGroup(std::size_t Group);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }

private:
	TSharedRef<SWidget> Label(const TAttribute<FText>& Text, int32 Size, const FLinearColor& Tint, EWeight Weight = EWeight::Regular) const;
	// 자동 줄바꿈은 한 번 그린 뒤에야 폭을 안다 → 새로 만드는 글은 폭을 주어 첫 프레임부터 접는다.
	TSharedRef<SWidget> Paragraph(const TAttribute<FText>& Text, int32 Size, const FLinearColor& Tint, float Width, ETextJustify::Type Justify = ETextJustify::Left) const;
	// 막대가 생겨도 글의 폭이 바뀌지 않게 막대를 여백 위에 얹는다.
	TSharedRef<SWidget> Scrolled(const FMargin& Padding, const TSharedRef<SWidget>& Body, TSharedPtr<SScrollBox>* Box = nullptr) const;
	TSharedRef<SWidget> Section(const TAttribute<FText>& Title, const TSharedRef<SWidget>& Aside, const TSharedRef<SWidget>& Body) const;
	TSharedRef<SWidget> Card(TFunction<bool()> IsChosen, TAttribute<bool> IsEnabled, TFunction<void()> Pick, const TSharedRef<SWidget>& Body) const;
	TSharedRef<SWidget> MakeProducts();
	TSharedRef<SWidget> MakeProductCards(std::size_t Group);
	TSharedRef<SWidget> MakeRate();
	TSharedRef<SWidget> MakeRecipes();
	TSharedRef<SWidget> MakeBoosts();
	// 카드보다 긴 글은 줄여 보인다.
	TSharedRef<SWidget> Fit(const FText& Text, int32 Size, const FLinearColor& Tint) const;
	FLookChoice FactoryLook() const;
	FLookChoice DockLook() const;
	TSharedRef<SWidget> MakeStyles(const FLookChoice& Look) const;
	TSharedRef<SWidget> MakeShapes(const FLookChoice& Look);
	TSharedRef<SWidget> MakeFacades(const FLookChoice& Look) const;
	TSharedRef<SWidget> MakeInteriors() const;
	TSharedRef<SWidget> MakeShapeCards(const FLookChoice& Look, bool bLandmark) const;
	TSharedRef<SWidget> MakeStoreys() const;
	TSharedRef<SWidget> MakeFact(const TAttribute<FText>& Title, TFunction<FText()> Value) const;
	TSharedRef<SWidget> MakeResult();
	TSharedRef<SWidget> MakeFacts() const;
	FText AmountText(double PerMinute) const;
	bool TakesFluid() const;
	// 조립에 쓰는 기계 가운데 화면에 적을 하나의 이름과 대수.
	TPair<const TCHAR*, int32> BigMachine() const;
	bool GivesFluid() const;
	TSharedRef<SWidget> MakeModeTab(const TCHAR* Name, EMenuPage Page) const;
	TSharedRef<SWidget> MakeRoadChoices() const;
	TSharedRef<SWidget> MakeRailChoices() const;
	TSharedRef<SWidget> MakeDockChoices();
	void FillMiners();
	TSharedRef<SWidget> MakeDesignCards(bool bRail) const;
	FRoadLook WayLook(bool bRail) const;
	template <typename T>
	TSharedRef<SWidget> MakeWayCards(const TArray<T>& Choices, auto Read, auto Write) const;
	TSharedRef<SWidget> MakeWayResult(EMenuPage Page, TSharedPtr<SVerticalBox>& Rows);
	TAttribute<EVisibility> OnPage(EMenuPage Page) const;
	TSharedRef<SWidget> MakeFooter() const;
	void FillMaterials();
	void FillSupplies();
	void FillFeeders();
	void FillUnlocks();
	void FillRecipes();
	void AddRecipeRow(SVerticalBox& Box, const FRecipeRow& Row, const TFunction<void(int32)>& Pick, bool bLast, float Width);
	void FillBoosts();
	TSharedRef<SWidget> MakePlanChoices();
	TSharedRef<SWidget> MakePlanResult();
	TSharedRef<SWidget> MakePlanCard(int32 Index);
	TSharedRef<SWidget> MakePlanNumber(TFunction<double()> Value, TFunction<void(double)> Commit) const;
	const FPlanRow* PickedRow() const { return State.Plan.Rows.IsValidIndex(State.Plan.Picked) ? &State.Plan.Rows[State.Plan.Picked] : nullptr; }
	void FillPlan();
	void AddFlows(SVerticalBox& Box, const TArray<FPlanFlow>& Flows);
	void FillRows(SVerticalBox& Box, const TArray<FMaterialRow>& From);
	const FSlateBrush* IconOf(UTexture2D* Texture);
	int32 MissingOf(const FMaterialRow& Row) const { return State.bFree ? 0 : FMath::Max(0, Row.Needed - Row.Owned); }
	int32 ShortCount() const;
	bool CanPlace() const { return State.Blocked.IsEmpty(); }
	const FText& WhyNot() const { return State.Page == EMenuPage::Plan ? State.Plan.Blocked : State.Page != EMenuPage::Factory ? State.RoadBlocked : State.Blocked; }
	// 생산량을 한 단계 바꾸면 층마다 한 줄씩 늘고 준다.
	double RatePerStep() const { return State.PerLine * Repeated(); }
	bool IsInside() const { return State.Inside.Chosen > 0; }
	// 같은 줄을 되풀이하는 층의 수.
	int32 Repeated() const { return IsInside() ? 1 : FMath::Max(1, State.Storeys); }

	TSharedPtr<FTheme> Theme;
	FMenuState State;
	FMenuActions Actions;
	std::size_t OpenedGroup = 0;
	TMap<UTexture2D*, TSharedPtr<FSlateBrush>> Icons;
	TSharedPtr<SVerticalBox> Materials;
	TSharedPtr<SVerticalBox> MineMaterials;
	TSharedPtr<SVerticalBox> Miners;
	TSharedPtr<SVerticalBox> Notes;
	TSharedPtr<SScrollBox> Result;
	TSharedPtr<SScrollBox> PlanResult;
	TSharedPtr<SVerticalBox> Supplies;
	TSharedPtr<SVerticalBox> Feeders;
	TSharedPtr<SVerticalBox> Recipes;
	TSharedPtr<SBox> Boosts;
	TSharedPtr<SVerticalBox> RoadMaterials;
	TSharedPtr<SVerticalBox> RailMaterials;
	TSharedPtr<SVerticalBox> DockMaterials;
	TSharedPtr<SVerticalBox> PlanGoals;
	TSharedPtr<SUniformGridPanel> PlanRows;
	TSharedPtr<SVerticalBox> PlanRecipes;
	TSharedPtr<SVerticalBox> PlanOutside;
	TSharedPtr<SVerticalBox> PlanByproducts;
	TSharedPtr<SVerticalBox> PlanMaterials;
	// 지금 화면에 놓인 품목. 같으면 칸을 다시 만들지 않는다.
	TArray<int32> ShownGoals;
	TArray<int32> ShownRows;
};
}
