#include "../Core/SitePlacement.h"
#include "../Core/WayDesign.h"
#include "ArchitectMenu.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include <array>

using namespace FactoryArchitect;

namespace ArchitectUi
{
namespace RoadMenu
{
FText Text(const FString& From) { return FText::FromString(From); }

template <typename T>
struct TChoice
{
	const TCHAR* Name;
	const TCHAR* Detail;
	TFunction<void(T&)> Apply;
	TFunction<bool(const T&)> IsChosen;
	TFunction<bool(const FMenuState&)> IsLocked;
};

bool Never(const FMenuState&) { return false; }
bool NoAsphalt(const FMenuState& Now) { return Now.bAsphaltLocked; }
}

template <typename T>
TSharedRef<SWidget> SArchitectMenu::MakeWayCards(const TArray<T>& Choices, auto Read, auto Write) const
{
	const TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(0, 0, 8, 0));
	for (int32 Index = 0; Index < Choices.Num(); ++Index)
	{
		const T Choice = Choices[Index];
		Grid->AddSlot(Index, 0)
		[
			Card([Choice, Read] { return Choice.IsChosen(Read()); }, true, [Choice, Read, Write] {
				auto Next = Read();
				Choice.Apply(Next);
				Write(Next);
			},
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(RoadMenu::Text(Choice.Name), 14, Color::Ink)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 2, 0, 0)
				[
					SNew(STextBlock).Font(Theme->Font(11))
					.Text_Lambda([this, Choice] { return RoadMenu::Text(Choice.IsLocked(State) ? TEXT("해제 필요") : Choice.Detail); })
					.ColorAndOpacity_Lambda([this, Choice] { return FSlateColor(Choice.IsLocked(State) ? Color::Warning : Color::Muted); })
					.Visibility_Lambda([this, Choice] { return *Choice.Detail == 0 && !Choice.IsLocked(State) ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
				])
		];
	}
	return SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, -8, 0)[Grid];
}

FRoadLook SArchitectMenu::WayLook(bool bRail) const
{
	return bRail ? FRoadLook{BedOf(State.Rail).WidthTiles, false, State.Rail.Asphalt, false, State.Rail.Double ? 2 : 1, State.Rail.Design, false, State.Rail.Raised && !State.bBedLocked}
		: FRoadLook{State.Road.WidthTiles, State.Road.Steep, State.Road.Asphalt, State.Road.Barriers && !State.bBarrierLocked, 0, State.Road.Design, State.Road.Lanes && !State.bLanesLocked};
}

TSharedRef<SWidget> SArchitectMenu::MakeDesignCards(bool bRail) const
{
	constexpr int32 DesignsPerRow = 3;
	const TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(0, 0, 8, 8));
	for (std::size_t Index = 0; Index < WayDesigns().size(); ++Index)
	{
		const auto IsLocked = [this, Index] { return State.DesignLocked.IsValidIndex(static_cast<int32>(Index)) && State.DesignLocked[static_cast<int32>(Index)]; };
		const auto Pick = [this, bRail, Index] {
			if (bRail)
			{
				RailRequest Next = State.Rail;
				Next.Design = Index;
				Actions.SetRail(Next);
				return;
			}
			RoadRequest Next = State.Road;
			Next.Design = Index;
			Actions.SetRoad(Next);
		};
		Grid->AddSlot(static_cast<int32>(Index) % DesignsPerRow, static_cast<int32>(Index) / DesignsPerRow)
		[
			Card([this, bRail, Index] { return (bRail ? State.Rail.Design : State.Road.Design) == Index; }, true, Pick,
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Fill).Padding(0, 0, 0, 8)
				[
					SNew(SRoadView).DesiredSize(FVector2D(150, 78)).Look_Lambda([this, bRail, Index] { FRoadLook Look = WayLook(bRail); Look.Design = Index; return Look; })
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(RoadMenu::Text(WayDesigns()[Index].Name), 14, Color::Ink)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 2, 0, 0)
				[
					SNew(STextBlock).Font(Theme->Font(11))
					.Text_Lambda([IsLocked, Index] { return RoadMenu::Text(IsLocked() ? TEXT("해제 필요") : WayDesigns()[Index].Detail); })
					.ColorAndOpacity_Lambda([IsLocked] { return FSlateColor(IsLocked() ? Color::Warning : Color::Muted); })
				])
		];
	}
	return Section(RoadMenu::Text(TEXT("디자인")), SNullWidget::NullWidget, SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, -8, -8)[Grid]);
}

TSharedRef<SWidget> SArchitectMenu::MakeRailChoices() const
{
	using namespace RoadMenu;
	using FChoice = TChoice<RailRequest>;
	const auto Locked = [](const FMenuState& Now) { return Now.bRailLocked; };
	const auto Row = [&](const TCHAR* Title, const TArray<FChoice>& Choices) { return Section(Text(Title), SNullWidget::NullWidget, MakeWayCards(Choices, [this] { return State.Rail; }, [this](const RailRequest& Next) { Actions.SetRail(Next); })); };
	const auto Signals = [](const TCHAR* Name, const TCHAR* Detail, int32 Tiles) {
		return FChoice{Name, Detail, [Tiles](RailRequest& Rail) { Rail.SignalTiles = Tiles; }, [Tiles](const RailRequest& Rail) { return Rail.SignalTiles == Tiles; }, [Tiles](const FMenuState& Now) { return Tiles > 0 && Now.bSignalLocked; }};
	};
	const TAttribute<EVisibility> OnBed = TAttribute<EVisibility>::CreateLambda([this] { return State.Rail.Loop ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; });
	const TAttribute<EVisibility> OnDouble = TAttribute<EVisibility>::CreateLambda([this] { return State.Rail.Double && !State.Rail.Loop ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; });
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(OnBed)[MakeDesignCards(true)]]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("선로"), {
			{TEXT("단선"), TEXT("한 줄, 폭 16 m"), [](RailRequest& Rail) { Rail.Double = Rail.Loop = false; }, [](const RailRequest& Rail) { return !Rail.Double && !Rail.Loop; }, Locked},
			{TEXT("복선"), TEXT("두 줄, 폭 24 m"), [](RailRequest& Rail) { Rail.Double = true; Rail.Loop = false; }, [](const RailRequest& Rail) { return Rail.Double && !Rail.Loop; }, Locked},
			{TEXT("되돌림 고리"), TEXT("복선 끝을 이음"), [](RailRequest& Rail) { Rail.Loop = true; }, [](const RailRequest& Rail) { return Rail.Loop; }, Locked}})]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(OnBed)[Row(TEXT("철도 모양"), {
			{TEXT("기본"), TEXT("바닥만"), [](RailRequest& Rail) { ChooseShape(Rail, false); }, [](const RailRequest& Rail) { return !Rail.Raised; }, Never},
			{TEXT("돋움"), TEXT("노반, 턱, 거더"), [](RailRequest& Rail) { ChooseShape(Rail, true); }, [](const RailRequest& Rail) { return Rail.Raised; }, [](const FMenuState& Now) { return Now.bBedLocked || Now.bAsphaltLocked; }}})]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(OnDouble)[Section(Text(TEXT("신호")), Label(Text(TEXT("세우면 선로마다 한 방향. 양 끝에 되돌림 고리를 이어야 돌아옵니다.")), 12, Color::Muted), MakeWayCards(TArray<FChoice>{Signals(TEXT("없음"), TEXT("선로만"), 0), Signals(TEXT("96 m 마다"), TEXT("짧은 기차 여러 대"), 12), Signals(TEXT("192 m 마다"), TEXT("긴 기차"), 24)}, [this] { return State.Rail; }, [this](const RailRequest& Next) { Actions.SetRail(Next); }))]]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("바닥"), {
			{TEXT("콘크리트"), TEXT("기본 토대"), [](RailRequest& Rail) { ChooseFloor(Rail, false); }, [](const RailRequest& Rail) { return !Rail.Asphalt; }, Never},
			{TEXT("아스팔트"), TEXT("어두운 포장"), [](RailRequest& Rail) { ChooseFloor(Rail, true); }, [](const RailRequest& Rail) { return Rail.Asphalt; }, NoAsphalt}})];
}

FLookChoice SArchitectMenu::DockLook() const
{
	const auto Change = [this](auto Apply) {
		return [this, Apply](auto Value) {
			DockRequest Next = State.Dock;
			Apply(Next.Rail.Hall, Value);
			Next.Yard.Hall = Next.Rail.Hall;
			Actions.SetDock(Next);
		};
	};
	FLookChoice Look;
	Look.IsBuilt = [this] { return State.Dock.Rail.Hall.Built; };
	Look.Style = [this] { return State.Dock.Rail.Hall.Style; };
	Look.Shape = [this] { return State.Dock.Rail.Hall.Shape; };
	Look.IsLocked = [this](std::size_t Style) { return State.HallLocked.IsValidIndex(static_cast<int32>(Style)) && State.HallLocked[static_cast<int32>(Style)]; };
	Look.SetBuilt = Change([](HallRequest& Hall, bool bBuilt) { Hall.Built = bBuilt; });
	Look.PickStyle = Change([](HallRequest& Hall, std::size_t Style) { Hall.Style = Style; });
	Look.PickShape = Change([](HallRequest& Hall, std::size_t Shape) { Hall.Shape = Shape; });
	Look.IsOpen = [this] { return State.Dock.Rail.Hall.Open; };
	Look.SetOpen = Change([](HallRequest& Hall, bool bOpen) { Hall.Open = bOpen; });
	Look.Facade = [this] { return State.Dock.Rail.Hall.Facade; };
	Look.PickFacade = Change([](HallRequest& Hall, std::size_t Facade) { Hall.Facade = Facade; });
	Look.Toggle = TEXT("건물로 덮기");
	return Look;
}

TSharedRef<SWidget> SArchitectMenu::MakeDockChoices()
{
	using namespace RoadMenu;
	using FChoice = TChoice<DockRequest>;
	const auto Cards = [this](const TArray<FChoice>& Choices) { return MakeWayCards(Choices, [this] { return State.Dock; }, [this](const DockRequest& Next) { Actions.SetDock(Next); }); };
	const auto Row = [&](const TCHAR* Title, const TArray<FChoice>& Choices) { return Section(Text(Title), SNullWidget::NullWidget, Cards(Choices)); };
	const auto Cars = [](const TCHAR* Name, const TCHAR* Detail, int32 Count) {
		return FChoice{Name, Detail, [Count](DockRequest& Dock) { Dock.Rail.Cars = Count; }, [Count](const DockRequest& Dock) { return Dock.Rail.Cars == Count; }, Never};
	};
	const auto Stops = [](const TCHAR* Name, const TCHAR* Detail, int32 Count) {
		return FChoice{Name, Detail, [Count](DockRequest& Dock) { Dock.Yard.Stops = Count; }, [Count](const DockRequest& Dock) { return Dock.Yard.Stops == Count; }, Never};
	};
	const auto Floor = [](bool bAsphalt) { return [bAsphalt](DockRequest& Dock) { Dock.Rail.Asphalt = Dock.Yard.Asphalt = bAsphalt; }; };
	const auto Fluid = [](bool bFluid) { return [bFluid](DockRequest& Dock) { Dock.Rail.Fluid = Dock.Yard.Fluid = bFluid; }; };
	const auto OnlyFor = [this](bool bTrucks) { return TAttribute<EVisibility>::CreateLambda([this, bTrucks] { return State.Dock.Trucks == bTrucks ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; }); };
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[Cards({
			{TEXT("기차역"), TEXT("선로 끝에 이음"), [](DockRequest& Dock) { Dock.Trucks = false; }, [](const DockRequest& Dock) { return !Dock.Trucks; }, [](const FMenuState& Now) { return Now.bStationLocked; }},
			{TEXT("트럭 정류장"), TEXT("도로 옆에 붙임"), [](DockRequest& Dock) { Dock.Trucks = true; }, [](const DockRequest& Dock) { return Dock.Trucks; }, [](const FMenuState& Now) { return Now.bYardLocked; }}})]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(OnlyFor(false))[Row(TEXT("화물 플랫폼"), {Cars(TEXT("1칸"), TEXT("길이 32 m"), 1), Cars(TEXT("2칸"), TEXT("길이 48 m"), 2), Cars(TEXT("3칸"), TEXT("길이 64 m"), 3), Cars(TEXT("4칸"), TEXT("길이 80 m"), 4)})]]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(OnlyFor(true))[Row(TEXT("정류장"), {Stops(TEXT("1곳"), TEXT("도로 48 m"), 1), Stops(TEXT("2곳"), TEXT("도로 80 m"), 2), Stops(TEXT("3곳"), TEXT("도로 112 m"), 3)})]]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 16, 0)[Row(TEXT("싣는 것"), {
				{TEXT("물건"), TEXT(""), Fluid(false), [](const DockRequest& Dock) { return !Dock.Rail.Fluid; }, [](const FMenuState& Now) { return Now.bSolidDockLocked; }},
				{TEXT("유체"), TEXT(""), Fluid(true), [](const DockRequest& Dock) { return Dock.Rail.Fluid; }, [](const FMenuState& Now) { return Now.bFluidDockLocked; }}})]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[Row(TEXT("바닥"), {
				{TEXT("콘크리트"), TEXT(""), Floor(false), [](const DockRequest& Dock) { return !Dock.Rail.Asphalt; }, Never},
				{TEXT("아스팔트"), TEXT(""), Floor(true), [](const DockRequest& Dock) { return Dock.Rail.Asphalt; }, NoAsphalt}})]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeStyles(DockLook())]
		+ SVerticalBox::Slot().AutoHeight()[MakeShapes(DockLook())]
		+ SVerticalBox::Slot().AutoHeight()[MakeFacades(DockLook())];
}

void SArchitectMenu::FillMiners()
{
	using namespace RoadMenu;
	Miners->ClearChildren();
	const auto AddRow = [this](const TSharedRef<SWidget>& Head, const TArray<FText>& Cells, int32 Size, const FLinearColor& Ink) {
		const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.4f).VAlign(VAlign_Center)[Head];
		for (const FText& Cell : Cells)
		{
			Row->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Label(Cell, Size, Ink)];
		}
		return Row;
	};
	const TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(16, 0, 16, 8)[AddRow(Label(Text(TEXT("채굴기")), 12, Color::Muted), State.MinePurities, 12, Color::Muted)];
	for (const FMinerRow& Miner : State.Miners)
	{
		const TSharedRef<SWidget> Head = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Label(Miner.Name, 14, Miner.bLocked ? Color::Muted : Color::Ink)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Label(Text(Miner.bLocked ? TEXT("해제 필요") : TEXT("쓸 수 있음")), 11, Miner.bLocked ? Color::Warning : Color::Good)];
		Rows->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(SBorder).BorderImage(&Theme->Raised).Padding(FMargin(16, 12))[AddRow(Head, Miner.Rates, 14, Miner.bLocked ? Color::Muted : Color::Ink)]
		];
	}
	Miners->AddSlot().AutoHeight()[Section(Text(TEXT("광맥 하나에서 나오는 양")), SNullWidget::NullWidget, Rows)];
	Miners->AddSlot().AutoHeight()
	[
		SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Muted).AutoWrapText(true).WrapTextAt(ChoiceTextWidth)
		.Text(Text(TEXT("필요한 양을 채우는 가장 느린 채굴기와 벨트로 짓습니다. 광맥의 양이 남으면 같은 원료의 이웃한 입구에도 분배기로 나눕니다. 공장의 출구와 파이프는 입구 하나에 잇습니다. 이미 이어진 출구와 입구를 고르면 벨트 중간에 분배기나 병합기를 끼웁니다.")))
	];
}

TSharedRef<SWidget> SArchitectMenu::MakeRoadChoices() const
{
	using namespace RoadMenu;
	using FChoice = TChoice<RoadRequest>;
	const auto Width = [&](const TCHAR* Name, const TCHAR* Detail, int32 Tiles) {
		return FChoice{Name, Detail, [Tiles](RoadRequest& Road) { Road.WidthTiles = Tiles; }, [Tiles](const RoadRequest& Road) { return Road.WidthTiles == Tiles; }, Never};
	};
	const auto Row = [&](const TCHAR* Title, const TArray<FChoice>& Choices) { return Section(Text(Title), SNullWidget::NullWidget, MakeWayCards(Choices, [this] { return State.Road; }, [this](const RoadRequest& Next) { Actions.SetRoad(Next); })); };
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeDesignCards(false)]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("도로 모양"), {
			{TEXT("기본"), TEXT("바닥만"), [](RoadRequest& Road) { Road.Lanes = false; }, [](const RoadRequest& Road) { return !Road.Lanes; }, Never},
			{TEXT("차선"), TEXT("거더, 둥근 굽이"), [](RoadRequest& Road) { Road.Lanes = Road.Asphalt = true; }, [](const RoadRequest& Road) { return Road.Lanes; }, [](const FMenuState& Now) { return Now.bLanesLocked || Now.bAsphaltLocked; }}})]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("도로 폭"), {Width(TEXT("8 m"), TEXT("한 대씩"), 1), Width(TEXT("16 m"), TEXT("두 대가 엇갈림"), 2), Width(TEXT("24 m"), TEXT("넓은 도로"), 3)})]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("오르막"), {
			{TEXT("완만하게"), TEXT("8 m 가는 동안 1 m"), [](RoadRequest& Road) { Road.Steep = false; }, [](const RoadRequest& Road) { return !Road.Steep; }, Never},
			{TEXT("가파르게"), TEXT("8 m 가는 동안 2 m"), [](RoadRequest& Road) { Road.Steep = true; }, [](const RoadRequest& Road) { return Road.Steep; }, Never}})]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("바닥"), {
			{TEXT("콘크리트"), TEXT("기본 토대"), [](RoadRequest& Road) { Road.Asphalt = Road.Lanes = false; }, [](const RoadRequest& Road) { return !Road.Asphalt; }, Never},
			{TEXT("아스팔트"), TEXT("어두운 포장"), [](RoadRequest& Road) { Road.Asphalt = true; }, [](const RoadRequest& Road) { return Road.Asphalt; }, NoAsphalt}})]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("난간"), {
			{TEXT("세우기"), TEXT("바깥 가장자리"), [](RoadRequest& Road) { Road.Barriers = true; }, [](const RoadRequest& Road) { return Road.Barriers; }, [](const FMenuState& Now) { return Now.bBarrierLocked; }},
			{TEXT("없음"), TEXT("바닥만"), [](RoadRequest& Road) { Road.Barriers = false; }, [](const RoadRequest& Road) { return !Road.Barriers; }, Never}})];
}

TSharedRef<SWidget> SArchitectMenu::MakeWayResult(EMenuPage Page, TSharedPtr<SVerticalBox>& Rows)
{
	using namespace RoadMenu;
	const bool bRail = Page == EMenuPage::Rail;
	const bool bDock = Page == EMenuPage::Dock;
	const auto Yard = std::array{TEXT("이미 지은 도로의 바닥을 바라봅니다. 가까운 쪽 가장자리에 붙습니다."), TEXT("흰 화살표에 벨트를, 주황 화살표에 연료를 잇습니다. R 키로 도로 반대쪽에 놓습니다."), TEXT("클릭해서 짓습니다. 트럭은 초록 선으로 드나듭니다.")};
	const bool bMine = Page == EMenuPage::Mine;
	const auto Steps = bMine ? std::array{TEXT("비어 있는 광맥, 공장의 출구, 유체가 나오는 파이프 자리, 전봇대를 바라보고 클릭합니다. 나오는 양이 보입니다."), TEXT("그것을 쓰는 입구나 다른 전봇대, 기계를 바라보면 벨트, 파이프, 전력선이 그려집니다."), TEXT("클릭해서 짓습니다. 채굴기의 전력은 전봇대와 채굴기를 골라 따로 잇습니다.")}
		: bDock ? std::array{TEXT("이어지지 않은 선로 끝을 바라봅니다. 역이 그 끝에 이어집니다."), TEXT("화살표가 벨트를 이을 쪽입니다. R 키로 반대쪽으로 바꿉니다."), TEXT("클릭해서 짓습니다. 맨 끝이 역이고 그 앞이 화물 플랫폼입니다.")}
		: std::array{bRail ? TEXT("시작점을 클릭합니다. 기존 선로 끝이나 토대 가까이면 이어집니다.") : TEXT("시작점을 클릭합니다. 기존 토대 가까이면 이어집니다."), bRail ? TEXT("끝점을 바라보면 선로가 그려집니다. 한 번 둥글게 돌 수 있습니다.") : TEXT("끝점을 바라보면 길이 그려집니다. 한 번 꺾을 수 있습니다."), TEXT("클릭해서 짓습니다. 오르막과 기둥은 땅에 맞춰 놓입니다.")};
	const auto Loop = std::array{TEXT("이어지지 않은 복선의 끝을 바라봅니다. 고리가 그 끝에 이어집니다."), TEXT("앞으로 48 m, 폭 40 m 의 평평한 자리가 있어야 합니다."), TEXT("클릭해서 짓습니다. 기차가 고리를 돌아 옆 선로로 돌아옵니다.")};
	const auto OnlyLoop = [this](bool bLoop) { return TAttribute<EVisibility>::CreateLambda([this, bLoop] { return State.Rail.Loop == bLoop ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }); };
	const TSharedRef<SWidget> Picture = bMine ? StaticCastSharedRef<SWidget>(SNew(SMineView)) : bDock ? StaticCastSharedRef<SWidget>(SNew(SStationView).Look_Lambda([this] { return State.Dock; })) : bRail ? StaticCastSharedRef<SWidget>(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(OnlyLoop(false))[SNew(SRoadView).DesiredSize(FVector2D(420, 170)).Look_Lambda([this] { return WayLook(true); })]]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(OnlyLoop(true))[SNew(SLoopView).Asphalt_Lambda([this] { return State.Rail.Asphalt; })]])
		: StaticCastSharedRef<SWidget>(SNew(SRoadView).DesiredSize(FVector2D(420, 170)).Look_Lambda([this] { return WayLook(false); }));
	const auto Step = [&](std::size_t Index) {
		return TAttribute<FText>::CreateLambda([this, Index, bDock, bRail, Way = Steps[Index], Trucks = Yard[Index], Round = Loop[Index]] {
			if (bDock && Index == 1 && State.Dock.Rail.Fluid)
			{
				return Text(State.Dock.Trucks ? TEXT("흰 화살표에 파이프를, 주황 화살표에 연료 벨트를 잇습니다. R 키로 도로 반대쪽에 놓습니다.") : TEXT("화살표가 파이프를 이을 쪽입니다. R 키로 반대쪽으로 바꿉니다."));
			}
			return Text(bDock && State.Dock.Trucks ? Trucks : bRail && State.Rail.Loop ? Round : Way);
		});
	};
	const auto Guide = [this](const TCHAR* Key, const TAttribute<FText>& What) {
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(28).HAlign(HAlign_Left)[Label(Text(Key), 14, Color::Accent, EWeight::Strong)]
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Paragraph(What, 13, Color::Ink, ResultTextWidth - 28.0f)];
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 20, 28, 16)
		[
			SNew(SBorder).BorderImage(&Theme->Surface).Padding(FMargin(16, 14))
			[
				Picture
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 0, 28, 8)[Guide(TEXT("1"), Step(0))]
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 0, 28, 8)[Guide(TEXT("2"), Step(1))]
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 0, 28, 20)[Guide(TEXT("3"), Step(2))]
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 0, 28, 16)
		[
			SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Warning).AutoWrapText(true).WrapTextAt(ResultTextWidth)
			.Text_Lambda([this] { return State.DesignNote; })
			.Visibility_Lambda([this] { return State.DesignNote.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 0, 28, 8)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Muted).Text_Lambda([this, bDock, bRail, bMine] { return Text(bMine ? FString(TEXT("재료 · 평지 50 m 기준")) : bDock || (bRail && State.Rail.Loop) ? FString(TEXT("재료 · 평지 기준")) : FString::Printf(TEXT("재료 · 평지 %.0f m 기준"), RoadSampleSlices * TileMeters)); })
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Muted).Text_Lambda([this] { return Text(State.bFree ? TEXT("건설 비용 없음") : TEXT("보유 / 필요")); })
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(24, 0, 28, 12)
		[
			SNew(SScrollBox).Style(&Theme->Scroll).ScrollBarStyle(&Theme->ScrollBar)
			+ SScrollBox::Slot()[SAssignNew(Rows, SVerticalBox)]
		];
}
}
