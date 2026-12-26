#include "../Core/SitePlacement.h"
#include "ArchitectMenu.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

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
				])
		];
	}
	return SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, -8, 0)[Grid];
}

TSharedRef<SWidget> SArchitectMenu::MakeRailChoices() const
{
	using namespace RoadMenu;
	using FChoice = TChoice<RailRequest>;
	const auto Locked = [](const FMenuState& Now) { return Now.bRailLocked; };
	const auto Row = [&](const TCHAR* Title, const TArray<FChoice>& Choices) { return Section(Text(Title), SNullWidget::NullWidget, MakeWayCards(Choices, [this] { return State.Rail; }, [this](const RailRequest& Next) { Actions.SetRail(Next); })); };
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("선로"), {
			{TEXT("단선"), TEXT("한 줄, 폭 16 m"), [](RailRequest& Rail) { Rail.Double = false; }, [](const RailRequest& Rail) { return !Rail.Double; }, Locked},
			{TEXT("복선"), TEXT("두 줄, 폭 24 m"), [](RailRequest& Rail) { Rail.Double = true; }, [](const RailRequest& Rail) { return Rail.Double; }, Locked}})]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("노반"), {
			{TEXT("콘크리트"), TEXT("기본 토대"), [](RailRequest& Rail) { Rail.Asphalt = false; }, [](const RailRequest& Rail) { return !Rail.Asphalt; }, Never},
			{TEXT("아스팔트"), TEXT("어두운 포장"), [](RailRequest& Rail) { Rail.Asphalt = true; }, [](const RailRequest& Rail) { return Rail.Asphalt; }, NoAsphalt}})];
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
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("도로 폭"), {Width(TEXT("8 m"), TEXT("한 대씩"), 1), Width(TEXT("16 m"), TEXT("두 대가 엇갈림"), 2), Width(TEXT("24 m"), TEXT("넓은 도로"), 3)})]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("오르막"), {
			{TEXT("완만하게"), TEXT("8 m 가는 동안 1 m"), [](RoadRequest& Road) { Road.Steep = false; }, [](const RoadRequest& Road) { return !Road.Steep; }, Never},
			{TEXT("가파르게"), TEXT("8 m 가는 동안 2 m"), [](RoadRequest& Road) { Road.Steep = true; }, [](const RoadRequest& Road) { return Road.Steep; }, Never}})]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("바닥"), {
			{TEXT("콘크리트"), TEXT("기본 토대"), [](RoadRequest& Road) { Road.Asphalt = false; }, [](const RoadRequest& Road) { return !Road.Asphalt; }, Never},
			{TEXT("아스팔트"), TEXT("어두운 포장"), [](RoadRequest& Road) { Road.Asphalt = true; }, [](const RoadRequest& Road) { return Road.Asphalt; }, NoAsphalt}})]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("난간"), {
			{TEXT("세우기"), TEXT("바깥 가장자리"), [](RoadRequest& Road) { Road.Barriers = true; }, [](const RoadRequest& Road) { return Road.Barriers; }, [](const FMenuState& Now) { return Now.bBarrierLocked; }},
			{TEXT("없음"), TEXT("바닥만"), [](RoadRequest& Road) { Road.Barriers = false; }, [](const RoadRequest& Road) { return !Road.Barriers; }, Never}})];
}

TSharedRef<SWidget> SArchitectMenu::MakeWayResult(EMenuPage Page, TSharedPtr<SVerticalBox>& Rows)
{
	using namespace RoadMenu;
	const bool bRail = Page == EMenuPage::Rail;
	const auto Guide = [this](const TCHAR* Key, const TCHAR* What) {
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(28).HAlign(HAlign_Left)[Label(Text(Key), 14, Color::Accent, EWeight::Strong)]
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[SNew(STextBlock).Text(Text(What)).Font(Theme->Font(13)).ColorAndOpacity(Color::Ink).AutoWrapText(true)];
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 20, 28, 16)
		[
			SNew(SBorder).BorderImage(&Theme->Surface).Padding(FMargin(16, 14))
			[
				SNew(SRoadView).DesiredSize(FVector2D(420, 170)).Look_Lambda([this, bRail] { return bRail ? FRoadLook{BedOf(State.Rail).WidthTiles, false, State.Rail.Asphalt, false, State.Rail.Double ? 2 : 1} : FRoadLook{State.Road.WidthTiles, State.Road.Steep, State.Road.Asphalt, State.Road.Barriers && !State.bBarrierLocked}; })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 0, 28, 8)[Guide(TEXT("1"), bRail ? TEXT("시작점을 클릭합니다. 기존 선로 끝이나 토대 가까이면 이어집니다.") : TEXT("시작점을 클릭합니다. 기존 토대 가까이면 이어집니다."))]
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 0, 28, 8)[Guide(TEXT("2"), bRail ? TEXT("끝점을 바라보면 선로가 그려집니다. 한 번 둥글게 돌 수 있습니다.") : TEXT("끝점을 바라보면 길이 그려집니다. 한 번 꺾을 수 있습니다."))]
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 0, 28, 20)[Guide(TEXT("3"), TEXT("클릭해서 짓습니다. 오르막과 기둥은 땅에 맞춰 놓입니다."))]
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 0, 28, 8)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				Label(Text(FString::Printf(TEXT("재료 · 평지 %.0f m 기준"), RoadSampleSlices * TileMeters)), 12, Color::Muted)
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
