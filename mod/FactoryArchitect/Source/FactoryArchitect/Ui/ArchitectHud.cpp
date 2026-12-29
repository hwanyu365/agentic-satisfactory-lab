#include "ArchitectHud.h"

#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using namespace FactoryArchitect;

namespace ArchitectUi
{
namespace
{
constexpr float ToastWidth = 400.0f;
constexpr float ToastSlide = 48.0f;

FText Say(const TCHAR* Text) { return FText::FromString(Text); }

EVisibility ShownIf(bool bShown) { return bShown ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }
}

void SArchitectHud::Construct(const FArguments&, const TSharedRef<FTheme>& InTheme)
{
	Theme = InTheme;
	SetVisibility(EVisibility::HitTestInvisible);
	ChildSlot
	[
		SNew(SOverlay)
		// 게임의 나침반과 그 아래에 뜨는 건물 이름표를 비켜 간다.
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 180, 0, 0)[MakeStatus()]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0, 0, 32, 0)[MakeKeys()]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0, 0, 32, 0)[MakeRoadKeys()]
		// 게임이 왼쪽 가운데에 보이는 아이템 획득 목록의 위쪽.
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(32, 24, 0, 0)
		[
			SNew(SBox).WidthOverride(ToastWidth)[SAssignNew(ToastBox, SVerticalBox)]
		]
	];
}

TSharedRef<SWidget> SArchitectHud::MakeStatus() const
{
	const auto Tint = [this] {
		switch (State.Placing)
		{
		case EPlacing::Ready: return Color::Good;
		case EPlacing::Short: return Color::Warning;
		case EPlacing::Blocked: return Color::Bad;
		default: return Color::Muted;
		}
	};
	const auto Glyph = [this] {
		switch (State.Placing)
		{
		case EPlacing::Ready: return EGlyph::Check;
		case EPlacing::Short: return EGlyph::Alert;
		case EPlacing::Blocked: return EGlyph::Cross;
		default: return EGlyph::Search;
		}
	};
	const auto Headline = [this] {
		switch (State.Placing)
		{
		case EPlacing::Ready: return State.bWire ? Say(State.bHasStart ? TEXT("클릭하면 전력선을 짓습니다") : TEXT("클릭해서 전력을 이을 곳을 고릅니다")) : State.bMine ? Say(State.bHasStart ? (State.bPipe ? TEXT("클릭하면 파이프를 짓습니다") : State.bOutlet ? TEXT("클릭하면 벨트를 짓습니다") : TEXT("클릭하면 채굴기와 벨트를 짓습니다")) : State.bOutlet ? TEXT("클릭해서 출구를 고릅니다") : TEXT("클릭해서 광맥을 고릅니다")) : !State.bRoad ? Say(TEXT("여기에 지을 수 있습니다")) : State.bDock ? Say(State.bLoop ? TEXT("클릭하면 고리를 짓습니다") : State.bYard ? TEXT("클릭하면 정류장을 짓습니다") : TEXT("클릭하면 역을 짓습니다")) : State.bHasStart ? Say(State.bRail ? TEXT("끝점을 클릭하면 철도를 짓습니다") : TEXT("끝점을 클릭하면 도로를 짓습니다")) : Say(State.bRail ? TEXT("철도를 시작할 곳을 클릭하세요") : TEXT("도로를 시작할 곳을 클릭하세요"));
		case EPlacing::Short: return Say(TEXT("재료가 부족합니다"));
		case EPlacing::Blocked: return Say(TEXT("여기에는 지을 수 없습니다"));
		default: return Say(!State.bMine ? TEXT("땅을 바라봐 주세요") : State.bHasStart ? (State.bWire ? TEXT("이을 전봇대나 기계를 바라봐 주세요") : TEXT("재료를 넣을 입구를 바라봐 주세요")) : TEXT("광맥, 출구, 전봇대를 바라봐 주세요"));
		}
	};
	const auto Line = [this](auto Read, const FLinearColor& Ink) {
		return SNew(STextBlock).Font(Theme->Font(13)).ColorAndOpacity(Ink).WrapTextAt(520.0f)
			.Text_Lambda([this, Read] { return Read(State); })
			.Visibility_Lambda([this, Read] { return ShownIf(!Read(State).IsEmpty()); });
	};
	return SNew(SBox).MinDesiredWidth(380).MaxDesiredWidth(640)
		.Visibility_Lambda([this] { return ShownIf(State.bPlacing); })
		[
			SNew(SBorder).BorderImage(&Theme->Pill).Padding(FMargin(20, 14))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 3, 14, 0)
				[
					SNew(SGlyph).Size(24).Glyph_Lambda(Glyph).Color_Lambda(Tint)
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(Theme->Font(17)).Text_Lambda(Headline).ColorAndOpacity_Lambda([Tint] { return FSlateColor(Tint()); })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Line([](const FHudState& Now) { return Now.Reason; }, Color::Ink)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Line([](const FHudState& Now) { return Now.Advice; }, Color::Warning)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Muted).Text_Lambda([this] { return State.Title; })]
						+ SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)
						[
							SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Accent).Text_Lambda([this] { return State.Snap; })
						]
					]
				]
			]
		];
}

TSharedRef<SWidget> SArchitectHud::KeyRow(const TArray<FString>& Keys, TAttribute<FText> Action, TFunction<bool()> IsOn) const
{
	const TSharedRef<SHorizontalBox> Caps = SNew(SHorizontalBox);
	for (const FString& Key : Keys)
	{
		Caps->AddSlot().AutoWidth().Padding(4, 0, 0, 0)
		[
			SNew(SBorder).BorderImage(&Theme->KeyCap).Padding(FMargin(8, 3))[SNew(STextBlock).Text(FText::FromString(Key)).Font(Theme->Font(11)).ColorAndOpacity(Color::Ink)]
		];
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(128).HAlign(HAlign_Right)[Caps]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)
		[
			SNew(STextBlock).Text(Action).Font(Theme->Font(12)).ColorAndOpacity_Lambda([IsOn] { return FSlateColor(IsOn && IsOn() ? Color::Accent : Color::Ink); })
		];
}

TSharedRef<SWidget> SArchitectHud::MakeKeys() const
{
	const TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	const auto Add = [&](const TSharedRef<SWidget>& Row) { Rows->AddSlot().AutoHeight().Padding(0, 4)[Row]; };
	Add(KeyRow({TEXT("왼쪽 클릭")}, Say(TEXT("짓기"))));
	Add(KeyRow({TEXT("휠"), TEXT("R")}, Say(TEXT("돌리기"))));
	Add(KeyRow({TEXT("H")}, TAttribute<FText>::CreateLambda([this] { return Say(State.bLocked ? TEXT("고정 풀기") : TEXT("자리 고정")); }), [this] { return State.bLocked; }));
	Add(KeyRow({TEXT("방향키")}, Say(TEXT("1 m 옮기기"))));
	Add(KeyRow({TEXT("Shift"), TEXT("방향키")}, Say(TEXT("8 m 옮기기"))));
	Add(KeyRow({TEXT("PgUp"), TEXT("PgDn")}, Say(TEXT("1 m 올리기, 내리기 (Shift 4 m)"))));
	Add(KeyRow({TEXT("Ctrl")}, Say(TEXT("전체 격자에 맞추기"))));
	Add(KeyRow({TEXT("오른쪽 클릭")}, Say(TEXT("다시 고르기"))));
	Add(KeyRow({TEXT("Esc")}, Say(TEXT("취소"))));
	return SNew(SBorder).BorderImage(&Theme->Panel).Padding(FMargin(12, 12, 20, 12))
		.Visibility_Lambda([this] { return ShownIf(State.bPlacing && !State.bRoad); })
		[Rows];
}

TSharedRef<SWidget> SArchitectHud::MakeRoadKeys() const
{
	const TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	const auto Add = [&](const TSharedRef<SWidget>& Row) { Rows->AddSlot().AutoHeight().Padding(0, 4)[Row]; };
	Add(KeyRow({TEXT("왼쪽 클릭")}, TAttribute<FText>::CreateLambda([this] { return Say(State.bMine ? (State.bHasStart ? (State.bWire ? TEXT("전력선 짓기") : TEXT("입구까지 짓기")) : TEXT("이을 곳 고르기")) : State.bDock ? TEXT("짓기") : State.bHasStart ? TEXT("끝점까지 짓기") : TEXT("시작점 고르기")); })));
	Add(SNew(SBox).Visibility_Lambda([this] { return ShownIf(!State.bLoop && !State.bMine); })[KeyRow({TEXT("R")}, TAttribute<FText>::CreateLambda([this] { return Say(State.bYard ? TEXT("도로 반대쪽에 놓기") : State.bDock ? (State.bFluid ? TEXT("파이프 쪽 바꾸기") : TEXT("벨트 쪽 바꾸기")) : TEXT("꺾는 방향 바꾸기")); }))]);
	Add(SNew(SBox).Visibility_Lambda([this] { return ShownIf(!State.bDock && !State.bMine); })[KeyRow({TEXT("Ctrl")}, Say(TEXT("전체 격자에 맞추기")))]);
	Add(KeyRow({TEXT("오른쪽 클릭")}, TAttribute<FText>::CreateLambda([this] { return Say(State.bHasStart ? State.bMine ? TEXT("다시 고르기") : TEXT("시작점 다시 고르기") : TEXT("선택 화면으로")); })));
	Add(KeyRow({TEXT("Esc")}, Say(TEXT("취소"))));
	return SNew(SBorder).BorderImage(&Theme->Panel).Padding(FMargin(12, 12, 20, 12))
		.Visibility_Lambda([this] { return ShownIf(State.bPlacing && State.bRoad); })
		[Rows];
}

const SArchitectHud::FToast* SArchitectHud::Find(uint32 Id) const
{
	return Toasts.FindByPredicate([Id](const FToast& Toast) { return Toast.Notice.Id == Id; });
}

TSharedRef<SWidget> SArchitectHud::MakeToast(uint32 Id, const Notice& Shown) const
{
	const FLinearColor Tint = Shown.Kind == NoticeKind::Success ? Color::Good : Shown.Kind == NoticeKind::Warning ? Color::Warning : Color::Bad;
	const EGlyph Glyph = Shown.Kind == NoticeKind::Success ? EGlyph::Check : Shown.Kind == NoticeKind::Warning ? EGlyph::Alert : EGlyph::Cross;
	const auto Left = [this, Id] {
		const FToast* Toast = Find(Id);
		return Toast != nullptr ? static_cast<float>(Remaining(Toast->Notice, Now)) : 0.0f;
	};
	const TSharedRef<SVerticalBox> Words = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Shown.Title.c_str())).Font(Theme->Font(15)).ColorAndOpacity(Color::Ink).AutoWrapText(true)];
	if (!Shown.Body.empty())
	{
		Words->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Text(FText::FromString(Shown.Body.c_str())).Font(Theme->Font(12)).ColorAndOpacity(Color::Muted).AutoWrapText(true)];
	}
	return SNew(SBorder).BorderImage(&Theme->Panel).Padding(1)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(16, 10, 16, 8)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 1, 14, 0)[SNew(SGlyph).Glyph(Glyph).Size(22).Color(Tint)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Words]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 8, 4)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda(Left))[SNew(SBox).HeightOverride(3)[SNew(SImage).Image(&Theme->Bar).ColorAndOpacity(Tint)]]
				+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Left] { return 1.0f - Left(); }))
			]
		];
}

void SArchitectHud::ShowNotices(const std::vector<Notice>& Notices, double InNow)
{
	Now = InNow;
	TArray<FToast> Next;
	bool bChanged = static_cast<int32>(Notices.size()) != Toasts.Num();
	for (const Notice& Shown : Notices)
	{
		const FToast* Old = Find(Shown.Id);
		bChanged |= Old == nullptr;
		Next.Add({Shown, Old != nullptr ? Old->Widget : TSharedPtr<SWidget>(MakeToast(Shown.Id, Shown))});
	}
	Toasts = MoveTemp(Next);
	if (bChanged)
	{
		ToastBox->ClearChildren();
		for (const FToast& Toast : Toasts)
		{
			ToastBox->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Toast.Widget.ToSharedRef()];
		}
	}
	for (const FToast& Toast : Toasts)
	{
		const float Shown = static_cast<float>(Presence(Toast.Notice, Now));
		Toast.Widget->SetRenderOpacity(Shown);
		Toast.Widget->SetRenderTransform(FSlateRenderTransform(FVector2f((Shown - 1.0f) * ToastSlide, 0.0f)));
	}
}
}
