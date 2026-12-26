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

struct FChoice
{
	const TCHAR* Name;
	const TCHAR* Detail;
	TFunction<void(RoadRequest&)> Apply;
	TFunction<bool(const RoadRequest&)> IsChosen;
	TFunction<bool(const FMenuState&)> IsLocked;
};
}

TSharedRef<SWidget> SArchitectMenu::MakeRoadChoices() const
{
	using namespace RoadMenu;
	const auto Never = [](const FMenuState&) { return false; };
	const auto Width = [&](const TCHAR* Name, const TCHAR* Detail, int32 Tiles) {
		return FChoice{Name, Detail, [Tiles](RoadRequest& Road) { Road.WidthTiles = Tiles; }, [Tiles](const RoadRequest& Road) { return Road.WidthTiles == Tiles; }, Never};
	};
	const auto Pick = [this](const TArray<FChoice>& Choices) -> TSharedRef<SWidget> {
		const TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(0, 0, 8, 0));
		for (int32 Index = 0; Index < Choices.Num(); ++Index)
		{
			const FChoice Choice = Choices[Index];
			Grid->AddSlot(Index, 0)
			[
				Card([this, Choice] { return Choice.IsChosen(State.Road); }, true, [this, Choice] {
					RoadRequest Next = State.Road;
					Choice.Apply(Next);
					Actions.SetRoad(Next);
				},
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(Text(Choice.Name), 14, Color::Ink)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 2, 0, 0)
					[
						SNew(STextBlock).Font(Theme->Font(11))
						.Text_Lambda([this, Choice] { return Text(Choice.IsLocked(State) ? TEXT("해제 필요") : Choice.Detail); })
						.ColorAndOpacity_Lambda([this, Choice] { return FSlateColor(Choice.IsLocked(State) ? Color::Warning : Color::Muted); })
					])
			];
		}
		return SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, -8, 0)[Grid];
	};
	const auto Row = [&](const TCHAR* Title, const TArray<FChoice>& Choices) { return Section(Text(Title), SNullWidget::NullWidget, Pick(Choices)); };
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("도로 폭"), {Width(TEXT("8 m"), TEXT("한 대씩"), 1), Width(TEXT("16 m"), TEXT("두 대가 엇갈림"), 2), Width(TEXT("24 m"), TEXT("넓은 도로"), 3)})]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("오르막"), {
			{TEXT("완만하게"), TEXT("8 m 가는 동안 1 m"), [](RoadRequest& Road) { Road.Steep = false; }, [](const RoadRequest& Road) { return !Road.Steep; }, Never},
			{TEXT("가파르게"), TEXT("8 m 가는 동안 2 m"), [](RoadRequest& Road) { Road.Steep = true; }, [](const RoadRequest& Road) { return Road.Steep; }, Never}})]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("바닥"), {
			{TEXT("콘크리트"), TEXT("기본 토대"), [](RoadRequest& Road) { Road.Asphalt = false; }, [](const RoadRequest& Road) { return !Road.Asphalt; }, Never},
			{TEXT("아스팔트"), TEXT("어두운 포장"), [](RoadRequest& Road) { Road.Asphalt = true; }, [](const RoadRequest& Road) { return Road.Asphalt; }, [](const FMenuState& Now) { return Now.bAsphaltLocked; }}})]
		+ SVerticalBox::Slot().AutoHeight()[Row(TEXT("난간"), {
			{TEXT("세우기"), TEXT("바깥 가장자리"), [](RoadRequest& Road) { Road.Barriers = true; }, [](const RoadRequest& Road) { return Road.Barriers; }, [](const FMenuState& Now) { return Now.bBarrierLocked; }},
			{TEXT("없음"), TEXT("바닥만"), [](RoadRequest& Road) { Road.Barriers = false; }, [](const RoadRequest& Road) { return !Road.Barriers; }, Never}})];
}

TSharedRef<SWidget> SArchitectMenu::MakeRoadResult()
{
	using namespace RoadMenu;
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
				SNew(SRoadView).DesiredSize(FVector2D(420, 170)).Look_Lambda([this] { return FRoadLook{State.Road.WidthTiles, State.Road.Steep, State.Road.Asphalt, State.Road.Barriers && !State.bBarrierLocked}; })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 0, 28, 8)[Guide(TEXT("1"), TEXT("시작점을 클릭합니다. 기존 토대 가까이면 이어집니다."))]
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 0, 28, 8)[Guide(TEXT("2"), TEXT("끝점을 바라보면 길이 그려집니다. 한 번 꺾을 수 있습니다."))]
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
			+ SScrollBox::Slot()[SAssignNew(RoadMaterials, SVerticalBox)]
		];
}
}
