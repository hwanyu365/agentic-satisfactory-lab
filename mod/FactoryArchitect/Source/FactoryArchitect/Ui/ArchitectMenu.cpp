#include "ArchitectMenu.h"

#include "../Core/Facade.h"
#include "../Core/Entrance.h"
#include "../Core/Interior.h"
#include "../Core/FactoryPlan.h"
#include "../Core/ProductGroup.h"
#include "Algo/Find.h"
#include "Algo/StableSort.h"
#include "Engine/Texture2D.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBar.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using namespace FactoryArchitect;

namespace ArchitectUi
{
namespace
{
constexpr float PanelHeight = 936.0f;
constexpr int32 CardsPerRow = 5;

FText Say(const FString& Text) { return FText::FromString(Text); }

// 격자의 칸 간격은 마지막 칸 오른쪽에도 붙는다.
TSharedRef<SWidget> FlushRight(const TSharedRef<SWidget>& Grid, float Below = 0.0f)
{
	return SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, -8, -Below)[Grid];
}

}

void SArchitectMenu::Construct(const FArguments&, const TSharedRef<FTheme>& InTheme, const FMenuState& InState, const FMenuActions& InActions)
{
	Theme = InTheme;
	State = InState;
	Actions = InActions;
	OpenGroup(GroupOf(static_cast<Product>(State.Product)));

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SImage).Image(&Theme->Solid).ColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.45f))
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(24)
		[
			SNew(SBox).WidthOverride(PanelWidth).HeightOverride(PanelHeight)
			[
				SNew(SBorder).BorderImage(&Theme->Panel).Padding(0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(18, 20, 20, 16)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[MakeModeTab(TEXT("공장"), EMenuPage::Factory)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[MakeModeTab(TEXT("도로"), EMenuPage::Road)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[MakeModeTab(TEXT("철도"), EMenuPage::Rail)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[MakeModeTab(TEXT("하역장"), EMenuPage::Dock)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[MakeModeTab(TEXT("연결"), EMenuPage::Mine)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[MakeModeTab(TEXT("계획"), EMenuPage::Plan)]
						+ SHorizontalBox::Slot().FillWidth(1.0f)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)
						[
							SNew(SButton).ButtonStyle(&Theme->Quiet).ContentPadding(FMargin(12, 8))
							.Visibility_Lambda([this] { return State.Page != EMenuPage::Factory || State.FeederOf.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
							.OnClicked_Lambda([this] { Actions.LeaveFeeder(); return FReply::Handled(); })
							[
								SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Ink).Text_Lambda([this] { return Say(FString::Printf(TEXT("돌아가기 · %s"), *State.FeederOf.ToString())); })
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)
						[
							SNew(SButton).ButtonStyle(&Theme->Quiet).ContentPadding(FMargin(12, 8)).ToolTipText(Say(TEXT("지은 건물 하나를 통째로 해체합니다. 재료는 돌려받습니다.")))
							.OnClicked_Lambda([this] { Actions.Dismantle(); return FReply::Handled(); })
							[
								SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Ink).Text(Say(TEXT("해체")))
							]
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SButton).ButtonStyle(&Theme->Quiet).ContentPadding(FMargin(11)).HAlign(HAlign_Center).VAlign(VAlign_Center).ToolTipText(Say(TEXT("닫기")))
							.OnClicked_Lambda([this] { Actions.Close(); return FReply::Handled(); })
							[
								SNew(SGlyph).Glyph(EGlyph::Cross).Size(14).Color(Color::Muted)
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(Hairline)[SNew(SImage).Image(&Theme->Solid).ColorAndOpacity(Color::Line)]]
					+ SVerticalBox::Slot().FillHeight(1.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SBox).WidthOverride(ChoicesWidth)
							[
								Scrolled(FMargin(NearEdge, 14, FarEdge, 4),
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(OnPage(EMenuPage::Road))[MakeRoadChoices()]]
									+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(OnPage(EMenuPage::Rail))[MakeRailChoices()]]
									+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(OnPage(EMenuPage::Dock))[MakeDockChoices()]]
									+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(OnPage(EMenuPage::Mine))[SAssignNew(Miners, SVerticalBox)]]
									+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(OnPage(EMenuPage::Plan))[MakePlanChoices()]]
									+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(OnPage(EMenuPage::Factory))[SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight()[MakeProducts()]
									+ SVerticalBox::Slot().AutoHeight()[MakeRate()]
									+ SVerticalBox::Slot().AutoHeight()[MakeRecipes()]
									+ SVerticalBox::Slot().AutoHeight()[MakeBoosts()]
									+ SVerticalBox::Slot().AutoHeight()[MakeStyles(FactoryLook())]
									+ SVerticalBox::Slot().AutoHeight()[MakeShapes(FactoryLook())]
									+ SVerticalBox::Slot().AutoHeight()[MakeFacades(FactoryLook())]
									+ SVerticalBox::Slot().AutoHeight()[MakeInteriors()]]])
							]
						]
						+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(Hairline)[SNew(SImage).Image(&Theme->Solid).ColorAndOpacity(Color::Line)]]
						+ SHorizontalBox::Slot().FillWidth(1.0f)
						[
							SNew(SWidgetSwitcher).WidgetIndex_Lambda([this] { return static_cast<int32>(State.Page); })
							+ SWidgetSwitcher::Slot()[MakeResult()]
							+ SWidgetSwitcher::Slot()[MakeWayResult(EMenuPage::Road, RoadMaterials)]
							+ SWidgetSwitcher::Slot()[MakeWayResult(EMenuPage::Rail, RailMaterials)]
							+ SWidgetSwitcher::Slot()[MakeWayResult(EMenuPage::Dock, DockMaterials)]
							+ SWidgetSwitcher::Slot()[MakeWayResult(EMenuPage::Mine, MineMaterials)]
							+ SWidgetSwitcher::Slot()[MakePlanResult()]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(Hairline)[SNew(SImage).Image(&Theme->Solid).ColorAndOpacity(Color::Line)]]
					+ SVerticalBox::Slot().AutoHeight().Padding(28, 16)[MakeFooter()]
				]
			]
		]
	];
	FillRecipes();
	FillBoosts();
	FillMaterials();
}

void SArchitectMenu::Show(const FMenuState& InState)
{
	if (InState.Product != State.Product)
	{
		OpenGroup(GroupOf(static_cast<Product>(InState.Product)));
	}
	if (InState.Product != State.Product || InState.Page != State.Page)
	{
		Result->SetScrollOffset(0.0f);
	}
	const FPlanRow* const Before = PickedRow();
	const int32 LastPicked = Before != nullptr ? Before->Product : INDEX_NONE;
	const bool bSamePage = InState.Page == State.Page;
	State = InState;
	const FPlanRow* const Now = PickedRow();
	if (!bSamePage || (Now != nullptr ? Now->Product : INDEX_NONE) != LastPicked)
	{
		PlanResult->SetScrollOffset(0.0f);
	}
	FillRecipes();
	FillBoosts();
	FillMaterials();
	Invalidate(EInvalidateWidgetReason::LayoutAndVolatility);
}

TSharedRef<SWidget> SArchitectMenu::Label(const TAttribute<FText>& Text, int32 Size, const FLinearColor& Tint, EWeight Weight) const
{
	return SNew(STextBlock).Text(Text).Font(Theme->Font(Size, Weight)).ColorAndOpacity(Tint);
}

TSharedRef<SWidget> SArchitectMenu::Paragraph(const TAttribute<FText>& Text, int32 Size, const FLinearColor& Tint, float Width, ETextJustify::Type Justify) const
{
	return SNew(STextBlock).Text(Text).Font(Theme->Font(Size)).ColorAndOpacity(Tint).Justification(Justify).AutoWrapText(true).WrapTextAt(Width);
}

TSharedRef<SWidget> SArchitectMenu::Scrolled(const FMargin& Padding, const TSharedRef<SWidget>& Body, TSharedPtr<SScrollBox>* Box) const
{
	const TSharedRef<SScrollBar> Bar = SNew(SScrollBar).Style(&Theme->ScrollBar).Orientation(Orient_Vertical).Thickness(FVector2D(8, 8)).Padding(0);
	const TSharedRef<SScrollBox> Scroll = SNew(SScrollBox).Style(&Theme->Scroll).ExternalScrollbar(Bar) + SScrollBox::Slot().Padding(Padding)[Body];
	if (Box != nullptr)
	{
		*Box = Scroll;
	}
	return SNew(SOverlay) + SOverlay::Slot()[Scroll] + SOverlay::Slot().HAlign(HAlign_Right).Padding(0, 0, 6, 0)[Bar];
}

TAttribute<EVisibility> SArchitectMenu::OnPage(EMenuPage Page) const
{
	return TAttribute<EVisibility>::CreateLambda([this, Page] { return State.Page == Page ? EVisibility::Visible : EVisibility::Collapsed; });
}

TSharedRef<SWidget> SArchitectMenu::MakeModeTab(const TCHAR* Name, EMenuPage Page) const
{
	const auto IsOn = [this, Page] { return State.Page == Page; };
	return SNew(SButton).ButtonStyle(&Theme->Quiet).ContentPadding(FMargin(10, 4, 10, 0))
		.OnClicked_Lambda([this, Page] { Actions.PickPage(Page); return FReply::Handled(); })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(Say(Name)).Font(Theme->Font(22)).ColorAndOpacity_Lambda([IsOn] { return FSlateColor(IsOn() ? Color::Ink : Color::Muted); })]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
			[
				SNew(SBox).HeightOverride(3)[SNew(SImage).Image(&Theme->Solid).ColorAndOpacity_Lambda([IsOn] { return FSlateColor(IsOn() ? Color::Accent : FLinearColor::Transparent); })]
			]
		];
}

TSharedRef<SWidget> SArchitectMenu::Section(const TAttribute<FText>& Title, const TSharedRef<SWidget>& Aside, const TSharedRef<SWidget>& Body) const
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Label(Title, 12, Color::Muted)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Aside]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Body];
}

TSharedRef<SWidget> SArchitectMenu::Card(TFunction<bool()> IsChosen, TAttribute<bool> IsEnabled, TFunction<void()> Pick, const TSharedRef<SWidget>& Body) const
{
	const auto Make = [&](const FButtonStyle& Look, bool bWhenChosen, const TSharedRef<SWidget>& Content) {
		return SNew(SButton)
			.ButtonStyle(&Look)
			.ContentPadding(FMargin(10, 10))
			.HAlign(HAlign_Fill)
			.VAlign(VAlign_Center)
			.IsEnabled(IsEnabled)
			.Visibility_Lambda([IsChosen, bWhenChosen] { return IsChosen() == bWhenChosen ? EVisibility::Visible : EVisibility::Hidden; })
			.OnClicked_Lambda([Pick] { Pick(); return FReply::Handled(); })
			[Content];
	};
	// 고른 카드는 테두리가 다른 버튼으로 바꿔 보인다. 내용은 하나를 위에 얹어 함께 쓴다.
	return SNew(SOverlay)
		+ SOverlay::Slot()[Make(Theme->Card, false, SNullWidget::NullWidget)]
		+ SOverlay::Slot()[Make(Theme->CardSelected, true, SNullWidget::NullWidget)]
		+ SOverlay::Slot().Padding(10)[SNew(SBox).Visibility(EVisibility::HitTestInvisible).IsEnabled(IsEnabled)[Body]];
}

const FSlateBrush* SArchitectMenu::IconOf(UTexture2D* Texture)
{
	if (Texture == nullptr)
	{
		return FCoreStyle::Get().GetBrush("NoBrush");
	}
	TSharedPtr<FSlateBrush>& Brush = Icons.FindOrAdd(Texture);
	if (!Brush.IsValid())
	{
		Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(Texture);
		Brush->ImageSize = FVector2D(64, 64);
	}
	return Brush.Get();
}

void SArchitectMenu::OpenGroup(std::size_t Group)
{
	OpenedGroup = Group;
	Invalidate(EInvalidateWidgetReason::LayoutAndVolatility);
}

TSharedRef<SWidget> SArchitectMenu::MakeProducts()
{
	const TSharedRef<SHorizontalBox> TabRows[] = {SNew(SHorizontalBox), SNew(SHorizontalBox)};
	const std::size_t FirstRow = (ProductGroups().size() + 1) / 2;
	// 닫힌 카테고리도 자리를 차지해, 어느 것을 열어도 아래 설정이 움직이지 않는다.
	const TSharedRef<SOverlay> Grids = SNew(SOverlay);
	for (std::size_t Group = 0; Group < ProductGroups().size(); ++Group)
	{
		TabRows[Group < FirstRow ? 0 : 1]->AddSlot().AutoWidth().Padding(Group == 0 || Group == FirstRow ? 0 : 2, 0, 0, 0)
		[
			Card([this, Group] { return OpenedGroup == Group; }, true, [this, Group] { OpenGroup(Group); },
				SNew(SBox).HAlign(HAlign_Center).MinDesiredWidth(28)[Label(Say(ProductGroups()[Group].Name), 11, Color::Ink)])
		];
		Grids->AddSlot()
		[
			SNew(SBox).Visibility_Lambda([this, Group] { return OpenedGroup == Group ? EVisibility::Visible : EVisibility::Hidden; })[MakeProductCards(Group)]
		];
	}
	const auto Fitted = [&](int32 Row) { return SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)[TabRows[Row]]; };
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[Fitted(0)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Fitted(1)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 20)[Grids];
}

namespace
{
// 가운데에 가장 가까운 띄어쓰기에서 줄을 바꾼다.
FText InTwoLines(const FText& Name)
{
	FString Text = Name.ToString();
	int32 Best = INDEX_NONE;
	for (int32 Index = 0; Index < Text.Len(); ++Index)
	{
		if (Text[Index] == TEXT(' ') && (Best == INDEX_NONE || FMath::Abs(2 * Index + 1 - Text.Len()) < FMath::Abs(2 * Best + 1 - Text.Len())))
		{
			Best = Index;
		}
	}
	if (Best != INDEX_NONE)
	{
		Text[Best] = TEXT('\n');
	}
	return FText::FromString(Text);
}
}

TSharedRef<SWidget> SArchitectMenu::MakeProductCards(std::size_t Group)
{
	constexpr int32 PerRow = 4;
	constexpr int32 OneLineLetters = 6;
	// 더 길면 세 줄이 되어 카드가 높아지고 아래 설정을 민다.
	constexpr int32 TwoLineLetters = 10;
	const TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(0, 0, 8, 8));
	const std::vector<Product>& Products = ProductGroups()[Group].Products;
	// 빈 칸도 채워야 품목이 적은 카테고리의 카드가 넓어지지 않는다.
	for (int32 Slot = static_cast<int32>(Products.size()); Slot < static_cast<int32>(MaxGroupProducts); ++Slot)
	{
		Grid->AddSlot(Slot % PerRow, Slot / PerRow)[SNew(SBox)];
	}
	for (int32 Slot = 0; Slot < static_cast<int32>(Products.size()); ++Slot)
	{
		const int32 Index = static_cast<int32>(Products[Slot]);
		const FProductCard& Product = State.CardOf(Index);
		const auto IsLocked = [this, Index] { return State.CardOf(Index).bLocked; };
		Grid->AddSlot(Slot % PerRow, Slot / PerRow)
		[
			Card([this, Index] { return State.Product == Index; }, true, [this, Index] { Actions.PickProduct(Index); },
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(36).HeightOverride(36)[SNew(SImage).Image(IconOf(Product.Icon)).ColorAndOpacity_Lambda([IsLocked] { return FLinearColor(1, 1, 1, IsLocked() ? 0.4f : 1.0f); })]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8, 0, 0, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Fill)
					[
						Product.Name.ToString().Len() > TwoLineLetters ? TSharedRef<SWidget>(SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)[SNew(STextBlock).Text(InTwoLines(Product.Name)).Font(Theme->Font(11)).ColorAndOpacity(Color::Ink)])
							: Product.Name.ToString().Len() > OneLineLetters ? TSharedRef<SWidget>(SNew(STextBlock).Text(Product.Name).Font(Theme->Font(11)).ColorAndOpacity(Color::Ink).AutoWrapText(true)) : Fit(Product.Name, 13, Color::Ink)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(Say(TEXT("해제 필요"))).Font(Theme->Font(10)).ColorAndOpacity(Color::Warning)
						.Visibility_Lambda([IsLocked] { return IsLocked() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					]
				])
		];
	}
	return FlushRight(Grid, 8.0f);
}

TSharedRef<SWidget> SArchitectMenu::MakeRecipes()
{
	return SNew(SBox).Visibility_Lambda([this] { return State.Inside.Cards.IsEmpty() && State.Parts.Cards.IsEmpty() && State.Recipes.IsEmpty() && State.LockedRecipes == 0 ? EVisibility::Collapsed : EVisibility::Visible; })
	[
		Section(Say(TEXT("레시피")),
			SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Muted).Text_Lambda([this] { return State.Recipes.IsEmpty() || State.LockedRecipes == 0 ? FText::GetEmpty() : Say(State.bPower ? FString::Printf(TEXT("해제하지 않은 연료 %d개"), State.LockedRecipes) : FString::Printf(TEXT("해제하지 않은 대체 레시피 %d개"), State.LockedRecipes)); }),
			SAssignNew(Recipes, SVerticalBox))
	];
}

void SArchitectMenu::FillRecipes()
{
	Recipes->ClearChildren();
	const bool bHasHint = State.LockedRecipes > 0 && (State.Recipes.IsEmpty() || State.bPower);
	if (!State.Inside.Cards.IsEmpty())
	{
		AddRecipeRow(*Recipes, State.Inside, Actions.SetInside, State.Parts.Cards.IsEmpty() && State.Recipes.IsEmpty() && !bHasHint, ChoiceTextWidth);
	}
	if (!State.Parts.Cards.IsEmpty())
	{
		AddRecipeRow(*Recipes, State.Parts, [this](int32 Choice) { Actions.SetParts(Choice == 1); }, State.Recipes.IsEmpty() && !bHasHint, ChoiceTextWidth);
	}
	for (int32 Index = 0; Index < State.Recipes.Num(); ++Index)
	{
		AddRecipeRow(*Recipes, State.Recipes[Index], Actions.PickRecipe, Index + 1 == State.Recipes.Num() && !bHasHint, ChoiceTextWidth);
	}
	if (bHasHint)
	{
		Recipes->AddSlot().AutoHeight()
		[
			Paragraph(State.bPower ? State.LockedFuels : Say(FString::Printf(TEXT("기본 레시피로 만듭니다. 추락 지점의 하드 드라이브를 MAM 에서 분석하면 이 공장에 쓸 대체 레시피 %d개를 해제할 수 있습니다."), State.LockedRecipes)), 12, Color::Ink, ChoiceTextWidth)
		];
	}
}

void SArchitectMenu::AddRecipeRow(SVerticalBox& Box, const FRecipeRow& Row, const TFunction<void(int32)>& Pick, bool bLast, float Width)
{
	constexpr int32 PerRow = 2;
	// 두 카드 사이의 간격과 카드 안쪽의 여백을 뺀다.
	const float CardTextWidth = (Width - 8.0f) / PerRow - 20.0f;
	const TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(0, 0, 8, 8));
	for (int32 Slot = 0; Slot < Row.Cards.Num(); ++Slot)
	{
		const FRecipeCard& One = Row.Cards[Slot];
		Grid->AddSlot(Slot % PerRow, Slot / PerRow)
		[
			Card([bChosen = One.Recipe == Row.Chosen] { return bChosen; }, true, [Pick, Recipe = One.Recipe] { Pick(Recipe); },
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Fit(One.Name, 13, Color::Ink)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Fit(One.Rate, 11, Color::Muted)]
				+ SVerticalBox::Slot().AutoHeight()[Paragraph(One.Raw, 11, Color::Muted, CardTextWidth)])
		];
	}
	const TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox);
	if (Row.Icon != nullptr)
	{
		Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[SNew(SBox).WidthOverride(24).HeightOverride(24)[SNew(SImage).Image(IconOf(Row.Icon))]];
	}
	Head->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(Row.Name, 12, Color::Ink)];
	Box.AddSlot().AutoHeight().Padding(0, 0, 0, bLast ? 0 : 8)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Head]
		+ SVerticalBox::Slot().AutoHeight()[FlushRight(Grid, 8.0f)]
	];
}

TSharedRef<SWidget> SArchitectMenu::Fit(const FText& Text, int32 Size, const FLinearColor& Tint) const
{
	// 줄인 높이는 한 프레임 늦게 정해진다 → 빈 줄로 높이를 잡아 둔다.
	// 글꼴의 크기는 정수로 맞춰져 줄인 폭보다 조금 넓게 그려질 수 있다 → 오른쪽을 비운다.
	return SNew(SOverlay)
		+ SOverlay::Slot()[Label(Say(TEXT(" ")), Size, Tint)]
		+ SOverlay::Slot().VAlign(VAlign_Center)[SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)[SNew(SBox).Padding(0, 0, 12, 0)[Label(Text, Size, Tint)]]];
}

TSharedRef<SWidget> SArchitectMenu::MakeBoosts()
{
	return SNew(SBox).Visibility_Lambda([this] { return State.Boosts.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
	[
		Section(Say(TEXT("소머슬룹 증폭")),
			SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Muted).Text_Lambda([this] { return State.bBoostLocked ? FText::GetEmpty() : State.BoostOwned; }),
			SAssignNew(Boosts, SBox))
	];
}

void SArchitectMenu::FillBoosts()
{
	constexpr int32 PerRow = 2;
	if (State.bBoostLocked)
	{
		Boosts->SetContent(Paragraph(Say(TEXT("MAM 에서 생산 증폭기를 연구하면, 기계에 소머슬룹을 넣어 같은 재료로 두 배를 만들 수 있습니다.")), 12, Color::Ink, ChoiceTextWidth));
		return;
	}
	const TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(0, 0, 8, 8));
	for (int32 Slot = 0; Slot < State.Boosts.Num(); ++Slot)
	{
		const FBoostCard& One = State.Boosts[Slot];
		Grid->AddSlot(Slot % PerRow, Slot / PerRow)
		[
			Card([bOn = One.bOn] { return bOn; }, true, [this, Recipe = One.Recipe] { Actions.ToggleBoost(Recipe); },
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(32).HeightOverride(32)[SNew(SImage).Image(IconOf(One.Icon))]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Fit(One.Name, 13, Color::Ink)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Fit(One.Shards, 11, Color::Muted)]
					+ SVerticalBox::Slot().AutoHeight()[Fit(One.Effect, 11, Color::Muted)]
				])
		];
	}
	Boosts->SetContent(FlushRight(Grid, 8.0f));
}

TSharedRef<SWidget> SArchitectMenu::MakeRate()
{
	const auto Step = [this](const TCHAR* Sign, int32 Direction) {
		return SNew(SBox).WidthOverride(44).HeightOverride(44)
			[
				SNew(SButton).ButtonStyle(&Theme->Step).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.OnClicked_Lambda([this, Direction] {
					// 줄 하나의 생산량에 맞춘 값으로 오르내린다.
					const double Current = State.PerMinute / FMath::Max(RatePerStep(), 0.001);
					const double Next = Direction > 0 ? FMath::FloorToDouble(Current + 1e-6) + 1.0 : FMath::Max(1.0, FMath::CeilToDouble(Current - 1e-6) - 1.0);
					Actions.SetRate(FMath::Min<double>(Next, State.MaxLines) * RatePerStep());
					return FReply::Handled();
				})
				[Label(Say(Sign), 18, Color::Ink, EWeight::Strong)]
			];
	};
	constexpr int32 MostSegments = 40;
	const TSharedRef<SHorizontalBox> Segments = SNew(SHorizontalBox);
	for (int32 Line = 1; Line <= MostSegments; ++Line)
	{
		Segments->AddSlot().FillWidth(1.0f)
		[
			SNew(SBox).HeightOverride(20)
			.Padding_Lambda([this, Line] { return FMargin(0, 0, Line == State.MaxLines ? 0 : State.MaxLines > MaxLanes ? 1 : 4, 0); })
			.Visibility_Lambda([this, Line] { return Line <= State.MaxLines ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SButton).ButtonStyle(&Theme->Segment)
				.ToolTipText_Lambda([this, Line] { return AmountText(Line * RatePerStep()); })
				.ButtonColorAndOpacity_Lambda([this, Line] { return Line * Repeated() <= State.Lines ? Color::Accent : Color::Hovered; })
				.OnClicked_Lambda([this, Line] { Actions.SetRate(Line * RatePerStep()); return FReply::Handled(); })
			]
		];
	}
	return Section(TAttribute<FText>::CreateLambda([this] { return Say(State.bStore ? TEXT("줄 수") : State.bPower ? TEXT("발전량 (MW)") : TEXT("분당 생산량")); }),
		SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Muted).Text_Lambda([this] { return Say(State.bStore ? FString(TEXT("한 줄에 컨테이너 하나")) : State.bPower ? FString::Printf(TEXT("발전기 한 대에 %s MW"), *Tidy(State.PerLine)) : FString::Printf(TEXT("%s %s%s"), IsInside() ? TEXT("기계 한 대에") : TEXT("한 줄에"), *Tidy(State.PerLine), GivesFluid() ? TEXT(" m³") : TEXT("개"))); }),
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Step(TEXT("–"), -1)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)
		[
			SNew(SBox).WidthOverride(120).HeightOverride(44)
			[
				SNew(SSpinBox<float>)
				.Style(&Theme->Number)
				.Font(Theme->Font(18, EWeight::Strong))
				.Justification(ETextJustify::Center)
				.MinValue(1.0f)
				.MaxValue(TOptional<float>())
				.MinSliderValue(1.0f)
				.MaxSliderValue_Lambda([this] { return TOptional<float>(FMath::Max(1.0f, static_cast<float>(RatePerStep() * State.MaxLines))); })
				.MinFractionalDigits(0)
				.MaxFractionalDigits(1)
				.Value_Lambda([this] { return static_cast<float>(State.PerMinute); })
				.OnValueChanged_Lambda([this](float Value) { Actions.SetRate(Value); })
			]
		]
		+ SHorizontalBox::Slot().AutoWidth()[Step(TEXT("+"), 1)]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(20, 0, 0, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Segments]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
			[
				SNew(STextBlock).Font(Theme->Font(11)).ColorAndOpacity(Color::Muted)
				.Text_Lambda([this] { 
					const FString Lines = FString::Printf(TEXT("%s %d / %d"), State.bStore ? TEXT("보관 줄") : State.bPower ? TEXT("발전기") : IsInside() ? TEXT("완제품 기계") : TEXT("생산 줄"), State.Lines / Repeated(), State.MaxLines);
					return Say(Repeated() > 1 ? FString::Printf(TEXT("층마다 %s · %d층 합계 %d줄"), *Lines, State.Storeys, State.Lines) : Lines);
				})
			]
		]);
}

FLookChoice SArchitectMenu::FactoryLook() const
{
	FLookChoice Look;
	Look.IsBuilt = [this] { return State.bWithBuilding; };
	Look.Style = [this] { return State.Style; };
	Look.Shape = [this] { return State.Shape; };
	Look.IsLocked = [this](std::size_t Style) { return State.StyleLocked.IsValidIndex(static_cast<int32>(Style)) && State.StyleLocked[static_cast<int32>(Style)]; };
	Look.SetBuilt = [this](bool bBuilt) { Actions.SetBuilding(bBuilt); };
	Look.PickStyle = [this](std::size_t Style) { Actions.PickStyle(Style); };
	Look.PickShape = [this](std::size_t Shape) { Actions.PickShape(Shape); };
	Look.Facade = [this] { return State.Facade; };
	Look.PickFacade = [this](std::size_t Facade) { Actions.PickFacade(Facade); };
	Look.IsDeck = [this] { return State.bDeck; };
	Look.SetDeck = [this](bool bDeck) { Actions.SetDeck(bDeck); };
	Look.Toggle = TEXT("건물도 짓기");
	Look.bHasStoreys = true;
	Look.bHasSpires = true;
	return Look;
}

TSharedRef<SWidget> SArchitectMenu::MakeStyles(const FLookChoice& Look) const
{
	const TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(0, 0, 8, 0));
	const TAttribute<bool> HasBuilding = TAttribute<bool>::CreateLambda(Look.IsBuilt);
	for (std::size_t Index = 0; Index < Styles().size(); ++Index)
	{
		const TSharedRef<SHorizontalBox> Swatches = SNew(SHorizontalBox);
		const StyleColors& Colors = Styles()[Index].Colors;
		for (const uint32 Hex : {Colors.Wall, Colors.Roof, Colors.Window})
		{
			Swatches->AddSlot().FillWidth(1.0f).Padding(0, 0, 2, 0)
			[
				SNew(SBox).HeightOverride(18)[SNew(SImage).Image(&Theme->Bar).ColorAndOpacity_Lambda([IsBuilt = Look.IsBuilt, Hex] { return Color::Rgb(Hex).CopyWithNewOpacity(IsBuilt() ? 1.0f : 0.35f); })]
			];
		}
		Grid->AddSlot(static_cast<int32>(Index) % CardsPerRow, static_cast<int32>(Index) / CardsPerRow)
		[
			Card([Style = Look.Style, Index] { return Style() == Index; }, HasBuilding, [Pick = Look.PickStyle, Index] { Pick(Index); },
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(0, 0, 6, 0)[Swatches]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Say(Styles()[Index].Name), 12, Color::Ink)]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(STextBlock).Text(Say(TEXT("일부 잠김"))).Font(Theme->Font(10)).ColorAndOpacity(Color::Warning)
					.Visibility_Lambda([IsLocked = Look.IsLocked, Index] { return IsLocked(Index) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				])
		];
	}
	const auto Switch = [this](const TCHAR* Name, const TFunction<bool()>& IsOn, const TFunction<void(bool)>& Set, const TAttribute<bool>& Enabled) -> TSharedRef<SWidget> {
		return SNew(SCheckBox)
			.IsEnabled(Enabled)
			.IsChecked_Lambda([IsOn] { return IsOn() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([Set](ECheckBoxState Next) { Set(Next == ECheckBoxState::Checked); })
			.Style(&Theme->Bare)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Label(Say(Name), 12, Color::Ink)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(38).HeightOverride(20)
					[
						SNew(SBorder).BorderImage(&Theme->Track).Padding(2)
						.HAlign(HAlign_Fill)
						.BorderBackgroundColor_Lambda([IsOn] { return FSlateColor(IsOn() ? Color::Accent : Color::Hovered); })
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([IsOn] { return IsOn() ? 1.0f : 0.0f; }))
							+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(16).HeightOverride(16)[SNew(SImage).Image(&Theme->Knob)]]
							+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([IsOn] { return IsOn() ? 0.0f : 1.0f; }))
						]
					]
				]
			];
	};
	const TSharedRef<SHorizontalBox> Switches = SNew(SHorizontalBox);
	if (Look.SetOpen)
	{
		Switches->AddSlot().AutoWidth().Padding(0, 0, 18, 0)[Switch(TEXT("지붕만"), Look.IsOpen, Look.SetOpen, HasBuilding)];
	}
	if (Look.SetDeck)
	{
		Switches->AddSlot().AutoWidth().Padding(0, 0, 18, 0)[Switch(TEXT("토대만"), Look.IsDeck, Look.SetDeck, true)];
	}
	Switches->AddSlot().AutoWidth()[Switch(Look.Toggle, Look.IsBuilt, Look.SetBuilt, true)];
	return Section(Say(TEXT("건물 스타일")), Switches, FlushRight(Grid));
}

TSharedRef<SWidget> SArchitectMenu::MakeShapeCards(const FLookChoice& Look, bool bLandmark) const
{
	const TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(0, 0, 8, 8));
	const TAttribute<bool> HasBuilding = TAttribute<bool>::CreateLambda(Look.IsBuilt);
	int32 Count = 0;
	for (std::size_t Index = 0; Index < Shapes().size(); ++Index)
	{
		if ((Shapes()[Index].CrownOf != nullptr) != bLandmark)
		{
			continue;
		}
		const int32 Slot = Count++;
		Grid->AddSlot(Slot % CardsPerRow, Slot / CardsPerRow)
		[
			Card([Shape = Look.Shape, Index] { return Shape() == Index; }, HasBuilding, [Pick = Look.PickShape, Index] { Pick(Index); },
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Fill).Padding(0, 0, 0, 4)
				[
					SNew(SBuildingView).DesiredSize(FVector2D(88, 42)).Look_Lambda([Style = Look.Style, bSpires = Look.bHasSpires, Index] { FBuildingLook View{Style(), Index, 4, true}; View.bSpires = bSpires; return View; })
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(Say(Shapes()[Index].Name), 12, Color::Ink)])
		];
	}
	return FlushRight(Grid, 8.0f);
}

TSharedRef<SWidget> SArchitectMenu::MakeShapes(const FLookChoice& Look)
{
	const TSharedRef<bool> bLandmarks = MakeShared<bool>(Shapes()[Look.Shape()].CrownOf != nullptr);
	const auto Tab = [this, bLandmarks](const TCHAR* Name, bool bWanted) {
		return SNew(SBox).WidthOverride(100)
			[
				Card([bLandmarks, bWanted] { return *bLandmarks == bWanted; }, true, [this, bLandmarks, bWanted] { *bLandmarks = bWanted; Invalidate(EInvalidateWidgetReason::LayoutAndVolatility); },
					SNew(SBox).HAlign(HAlign_Center)[Label(Say(Name), 12, Color::Ink)])
			];
	};
	const TSharedRef<SHorizontalBox> Aside = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Tab(TEXT("공장형"), false)]
		+ SHorizontalBox::Slot().AutoWidth()[Tab(TEXT("랜드마크형"), true)];
	if (Look.bHasStoreys)
	{
		Aside->AddSlot().AutoWidth().Padding(16, 0, 0, 0).VAlign(VAlign_Center)[MakeStoreys()];
	}
	return Section(Say(TEXT("건물 형태")), Aside,
		SNew(SWidgetSwitcher).WidgetIndex_Lambda([bLandmarks] { return *bLandmarks ? 1 : 0; })
		+ SWidgetSwitcher::Slot()[MakeShapeCards(Look, false)]
		+ SWidgetSwitcher::Slot()[MakeShapeCards(Look, true)]);
}

TSharedRef<SWidget> SArchitectMenu::MakeFacades(const FLookChoice& Look) const
{
	const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	const TAttribute<bool> HasWalls = TAttribute<bool>::CreateLambda([Look] { return Look.IsBuilt() && !(Look.IsOpen && Look.IsOpen()); });
	for (std::size_t Index = 0; Index < Facades().size(); ++Index)
	{
		Row->AddSlot().AutoWidth().Padding(6, 0, 0, 0)
		[
			SNew(SBox).WidthOverride(80)
			[
				Card([Facade = Look.Facade, Index] { return Facade() == Index; }, HasWalls, [Pick = Look.PickFacade, Index] { Pick(Index); },
					SNew(SBox).HAlign(HAlign_Center)[Label(Say(Facades()[Index].Name), 12, Color::Ink)])
			]
		];
	}
	return Section(Say(TEXT("외벽")), Row, SNullWidget::NullWidget);
}

TSharedRef<SWidget> SArchitectMenu::MakeInteriors() const
{
	const TAttribute<bool> HasWalls = TAttribute<bool>::CreateLambda([this] { return State.bWithBuilding; });
	const auto Choices = [&](const auto& Names, std::size_t FMenuState::*Picked, TFunction<void(std::size_t)> FMenuActions::*Pick) {
		const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (std::size_t Index = 0; Index < Names.size(); ++Index)
		{
			Row->AddSlot().AutoWidth().Padding(6, 0, 0, 0)
			[
				SNew(SBox).WidthOverride(76)
				[
					Card([this, Index, Picked] { return State.*Picked == Index; }, HasWalls, [this, Index, Pick] { (Actions.*Pick)(Index); },
						SNew(SBox).HAlign(HAlign_Center)[Label(Say(Names[Index].Name), 12, Color::Ink)])
				]
			];
		}
		return Row;
	};
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 20, 0)[Section(Say(TEXT("내부")), Choices(Interiors(), &FMenuState::Interior, &FMenuActions::PickInterior), SNullWidget::NullWidget)]
		+ SHorizontalBox::Slot().FillWidth(1.5f)[Section(Say(TEXT("입구")), Choices(Entrances(), &FMenuState::Entrance, &FMenuActions::PickEntrance), SNullWidget::NullWidget)];
}

TSharedRef<SWidget> SArchitectMenu::MakeStoreys() const
{
	const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)[Label(Say(TEXT("층수")), 12, Color::Ink)];
	for (int32 Storeys = 1; Storeys <= MaxStoreys; ++Storeys)
	{
		const TAttribute<bool> CanPick = TAttribute<bool>::CreateLambda([this, Storeys] { return Storeys <= State.MaxStoreys; });
		Row->AddSlot().AutoWidth().Padding(6, 0, 0, 0)
		[
			SNew(SBox).WidthOverride(56)
			[
				Card([this, Storeys] { return State.Storeys == Storeys; }, CanPick, [this, Storeys] { Actions.PickStoreys(Storeys); },
					SNew(SBox).HAlign(HAlign_Center)[Label(Say(FString::Printf(TEXT("%d층"), Storeys)), 12, Color::Ink)])
			]
		];
	}
	return Row;
}

TSharedRef<SWidget> SArchitectMenu::MakeFact(const TAttribute<FText>& Title, TFunction<FText()> Value) const
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)
			[
				SNew(STextBlock).Text(Title).Font(Theme->Font(11)).ColorAndOpacity(Color::Muted).Margin(FMargin(0, 0, 8, 0))
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)
			[
				SNew(STextBlock).Font(Theme->Font(15)).ColorAndOpacity(Color::Ink).Margin(FMargin(0, 0, 16, 0))
				.Text_Lambda([this, Value] { return CanPlace() ? Value() : Say(TEXT("–")); })
			]
		];
}

TSharedRef<SWidget> SArchitectMenu::MakeFacts() const
{
	const auto Title = [this](TFunction<FString()> Text) { return TAttribute<FText>::CreateLambda([Text = MoveTemp(Text)] { return Say(Text()); }); };
	const auto OreTitle = [this] {
		if (State.bStore)
		{
			return FString(TEXT("입구와 출구"));
		}
		// 두 이름을 모두 쓰면 칸을 넘친다. 이름과 순서는 안내에 나온다.
		if (TakesFluid())
		{
			const int32 Belts = (State.RawKinds - State.FluidKinds) * State.Belts.Ore;
			return !CanPlace() ? FString(TEXT("필요한 재료")) : Belts > 0 ? FString::Printf(TEXT("벨트 %d개 + 파이프 %d개"), Belts, State.Belts.Water) : FString::Printf(TEXT("파이프 %d개"), State.Belts.Water);
		}
		if (State.bFuelPower)
		{
			return CanPlace() ? FString::Printf(TEXT("%s · 파이프 %d개"), *State.Raw.ToString(), State.Belts.Water) : FString::Printf(TEXT("필요한 %s"), *State.Raw.ToString());
		}
		if (!State.SecondRaw.IsEmpty() && !State.bPower)
		{
			const FString Belts = State.UnevenBelts > 0 ? FString::Printf(TEXT("총 %d개"), State.UnevenBelts) : FString::Printf(TEXT("%d개씩"), State.Belts.Ore);
			return CanPlace() ? FString::Printf(TEXT("재료 %s · 벨트 %s"), *CountWord(State.RawKinds), *Belts) : FString(TEXT("필요한 재료"));
		}
		if (State.RawKinds == 0 && CanPlace())
		{
			return FString(TEXT("재료"));
		}
		const FString Raw = State.Raw.ToString();
		return CanPlace() ? FString::Printf(TEXT("%s · 벨트 %d개"), *Raw, State.Belts.Ore) : FString::Printf(TEXT("필요한 %s"), *Raw);
	};
	const TSharedRef<SUniformGridPanel> Facts = SNew(SUniformGridPanel).SlotPadding(FMargin(0, 0, 12, 10));
	Facts->AddSlot(0, 0)[MakeFact(Title([this] { return State.bStore ? FString(TEXT("컨테이너")) : State.bPower ? FString(TEXT("최대 발전")) : CanPlace() ? FString::Printf(TEXT("최대 생산 · %s %d개"), GivesFluid() ? TEXT("파이프") : TEXT("벨트"), GivesFluid() ? State.Belts.FluidOut : State.Belts.Product) : FString(TEXT("최대 생산")); }), [this] { return State.bStore ? Say(FString::Printf(TEXT("%d대"), State.Lines)) : AmountText(State.MaxPerMinute); })];
	Facts->AddSlot(1, 0)[MakeFact(Title(OreTitle), [this] { return Say(State.bStore ? FString::Printf(TEXT("벨트 %d개씩"), State.Belts.Ore) : State.RawKinds == 0 ? FString(TEXT("없음")) : State.FluidKinds > 0 && State.RawKinds == State.FluidKinds ? FString::Printf(TEXT("분당 %s m³"), *Tidy(State.FluidsPerMinute)) : TakesFluid() ? FString::Printf(TEXT("분당 %s개, %s m³"), *Tidy(State.RawsPerMinute), *Tidy(State.FluidsPerMinute)) : State.RawKinds > 2 ? FString::Printf(TEXT("합계 분당 %s개"), *Tidy(State.RawsPerMinute)) : State.SecondOrePerMinute > 0.0 && !State.bPower ? FString::Printf(TEXT("분당 %s, %s개"), *Tidy(State.OrePerMinute), *Tidy(State.SecondOrePerMinute)) : FString::Printf(TEXT("분당 %s개"), *Tidy(State.OrePerMinute))); })];
	Facts->AddSlot(2, 0)[MakeFact(Title([this] { return !State.bPower ? FString(TEXT("최대 전력")) : State.bMakesFuel ? FString(TEXT("쓸 수 있는 전력")) : State.bFuelPower || State.bBiomassPower ? FString(TEXT("한 대의 발전")) : CanPlace() ? FString::Printf(TEXT("%s · 파이프 %d개"), *State.SecondRaw.ToString(), State.Belts.Water) : FString::Printf(TEXT("필요한 %s"), *State.SecondRaw.ToString()); }),
		[this] { return Say(State.bMakesFuel ? FString::Printf(TEXT("%s MW"), *Tidy(State.MaxPerMinute - State.Megawatts)) : State.bFuelPower || State.bBiomassPower ? FString::Printf(TEXT("%s MW"), *Tidy(State.PerLine)) : State.bPower ? FString::Printf(TEXT("분당 %s m³"), *Tidy(State.SecondOrePerMinute)) : FString::Printf(TEXT("%s MW"), *Tidy(State.Megawatts))); })];
	Facts->AddSlot(0, 1)[MakeFact(Title([this] { return State.bStore ? FString(TEXT("보관 칸")) : State.bNuclearPower && CanPlace() && State.WastePerMinute > 0.0 ? FString::Printf(TEXT("폐기물 · 벨트 %d개"), State.Belts.Product) : FString(State.bNuclearPower ? TEXT("폐기물") : State.bFuelPower ? TEXT("연료 발전기") : State.bMakesFuel ? TEXT("연소기 · 제작기") : State.bBiomassPower ? TEXT("바이오매스 연소기") : State.bPower ? TEXT("석탄 발전기") : State.Foundries > 0 && State.Smelters > 0 ? TEXT("제련 · 주조 · 제작") : State.Foundries > 0 ? TEXT("주조소 · 제작기") : TEXT("제련기 · 제작기")); }), [this] {
		if (State.bStore)
		{
			return Say(FString::Printf(TEXT("%d칸"), State.Slots));
		}
		if (State.bNuclearPower)
		{
			return Say(State.WastePerMinute > 0.0 ? FString::Printf(TEXT("분당 %s개"), *Tidy(State.WastePerMinute)) : FString(TEXT("없음")));
		}
		if (State.bMakesFuel)
		{
			return Say(FString::Printf(TEXT("%d대 · %d대"), State.Generators, State.Constructors));
		}
		if (State.bPower)
		{
			return Say(FString::Printf(TEXT("%d대"), State.Generators));
		}
		if (State.Foundries > 0 && State.Smelters > 0)
		{
			return Say(FString::Printf(TEXT("%d · %d · %d대"), State.Smelters, State.Foundries, State.Constructors));
		}
		return Say(State.Foundries + State.Smelters + State.Constructors == 0 ? FString(TEXT("쓰지 않음")) : FString::Printf(TEXT("%d대 · %d대"), State.Foundries > 0 ? State.Foundries : State.Smelters, State.Constructors));
	})];
	Facts->AddSlot(1, 1)[MakeFact(Title([this] { return FString(State.bStore ? TEXT("벨트 속도") : State.bMakesFuel ? TEXT("건물이 쓰는 전력") : State.bFuelPower || State.bBiomassPower ? TEXT("한 대의 연료") : BigMachine().Key); }), [this] { return Say(State.bStore ? FString::Printf(TEXT("분당 %s개"), *Tidy(State.BeltPerMinute)) : State.bMakesFuel ? FString::Printf(TEXT("%s MW"), *Tidy(State.Megawatts)) : State.bFuelPower ? FString::Printf(TEXT("분당 %s m³"), *Tidy(State.FluidsPerMinute / FMath::Max(1, State.Generators))) : State.bBiomassPower ? FString::Printf(TEXT("분당 %s개"), *Tidy(State.OrePerMinute / FMath::Max(1, State.Generators))) : FString::Printf(TEXT("%d대"), BigMachine().Value)); })];
	Facts->AddSlot(2, 1)[MakeFact(Title([this] { return FString(State.HeightMeters > 0.0 ? TEXT("폭 × 깊이 × 높이") : TEXT("폭 × 깊이")); }), [this] {
		const FString Ground = FString::Printf(TEXT("%.0f × %.0f"), State.WidthTiles * TileMeters, State.DepthTiles * TileMeters + State.ForecourtMeters);
		return Say(State.HeightMeters > 0.0 ? FString::Printf(TEXT("%s × %.0f m"), *Ground, State.HeightMeters) : Ground + TEXT(" m"));
	})];
	return Facts;
}

bool SArchitectMenu::TakesFluid() const { return State.FluidKinds > 0 && !State.bPower; }

bool SArchitectMenu::GivesFluid() const { return MakesFluid(static_cast<Product>(State.Product)); }

TPair<const TCHAR*, int32> SArchitectMenu::BigMachine() const
{
	const TPair<const TCHAR*, int32> Machines[] = {{TEXT("입자 가속기"), State.Accelerators}, {TEXT("혼합기"), State.Blenders}, {TEXT("정제소"), State.Refineries}, {TEXT("양자 인코더"), State.Encoders}, {TEXT("변환기"), State.Converters}, {TEXT("포장기"), State.Packagers}, {TEXT("제조기"), State.Manufacturers}};
	const TPair<const TCHAR*, int32>* Used = Algo::FindByPredicate(Machines, [](const TPair<const TCHAR*, int32>& One) { return One.Value > 0; });
	return State.bPower ? TPair<const TCHAR*, int32>(TEXT("따로 놓을 물 추출기"), State.Extractors) : Used != nullptr ? *Used : TPair<const TCHAR*, int32>(TEXT("조립기"), State.Assemblers);
}

FText SArchitectMenu::AmountText(double PerMinute) const { return Say(State.bStore ? Tidy(PerMinute) + TEXT("줄") : State.bPower ? Tidy(PerMinute) + TEXT(" MW") : FString::Printf(TEXT("분당 %s%s"), *Tidy(PerMinute), GivesFluid() ? TEXT(" m³") : TEXT("개"))); }

TSharedRef<SWidget> SArchitectMenu::MakeResult()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 20, 28, 16)
		[
			SNew(SBorder).BorderImage(&Theme->Surface).Padding(FMargin(16, 14, 16, 14))
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SBuildingView).bDetailed(true).DesiredSize(FVector2D(420, 150))
					.Look_Lambda([this] { return FBuildingLook{State.Style, State.Shape, FMath::Max(2, State.WidthTiles), State.bWithBuilding && (!CanPlace() || State.HeightMeters > 0.0), State.bPiers, State.bCanopy, State.bSign, State.BuiltStoreys > 0 ? State.BuiltStoreys : State.Storeys, State.StoreyMeters, FMath::Max(4, State.DepthTiles), State.bSpires, State.TopMeters, State.bFacade || !CanPlace() ? State.Facade : 0, !State.bWithBuilding && (State.bDeck || State.Storeys > 1) ? FMath::Max(1, State.WidthTiles) : 0, State.bDeck}; })
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
				[
					SNew(STextBlock).Visibility(EVisibility::HitTestInvisible).Font(Theme->Font(14)).ColorAndOpacity(Color::Ink).Text_Lambda([this] { return State.CardOf(State.Product).Name; })
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(24, 0, 28, 6)[MakeFacts()]
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(0, 0, 0, 12)[Scrolled(FMargin(FarEdge, 0, NearEdge, 0), SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[SAssignNew(Feeders, SVerticalBox)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[SAssignNew(Supplies, SVerticalBox)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Muted)
				.Text_Lambda([this] { return Say(State.Unlocks.IsEmpty() ? TEXT("재료") : TEXT("해제할 것")); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)
			[
				SNew(SButton).ButtonStyle(&Theme->Quiet).ContentPadding(FMargin(8, 3)).ToolTipText(Say(TEXT("재료 아래의 안내로 갑니다.")))
				.Visibility_Lambda([this] { return CanPlace() && !State.Notes.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
				.OnClicked_Lambda([this] { Result->ScrollDescendantIntoView(Notes, true, EDescendantScrollDestination::TopOrLeft); return FReply::Handled(); })
				[
					SNew(STextBlock).Font(Theme->Font(11)).ColorAndOpacity(Color::Warning).Text_Lambda([this] { return Say(FString::Printf(TEXT("안내 %d건"), State.Notes.Num())); })
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Muted)
				.Text_Lambda([this] { return !State.Unlocks.IsEmpty() ? Say(TEXT("해제하는 곳")) : !CanPlace() ? FText::GetEmpty() : State.bFree ? Say(TEXT("건설 비용 없음")) : Say(TEXT("보유 / 필요")); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[SAssignNew(Materials, SVerticalBox)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[SAssignNew(Notes, SVerticalBox)], &Result)];
}

int32 SArchitectMenu::ShortCount() const
{
	int32 Count = 0;
	for (const FMaterialRow& Row : State.Page == EMenuPage::Plan ? State.Plan.Materials : State.Page != EMenuPage::Factory ? State.RoadMaterials : State.Materials)
	{
		Count += MissingOf(Row) > 0 ? 1 : 0;
	}
	return Count;
}

void SArchitectMenu::FillRows(SVerticalBox& Box, const TArray<FMaterialRow>& From)
{
	Box.ClearChildren();
	TArray<FMaterialRow> Rows = From;
	Algo::StableSortBy(Rows, [&](const FMaterialRow& Row) { return MissingOf(Row) == 0; });
	for (const FMaterialRow& Row : Rows)
	{
		const int32 Missing = MissingOf(Row);
		Box.AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(28).HeightOverride(28)[SNew(SImage).Image(IconOf(Row.Icon))]
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(10, 0)
			[
				SNew(STextBlock).Text(Row.Name).Font(Theme->Font(12)).ColorAndOpacity(Color::Ink).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
			[
				SNew(STextBlock).Font(Theme->Font(11)).ColorAndOpacity(Color::Bad)
				.Text(Missing > 0 ? Say(FString::Printf(TEXT("%s개 부족"), *Grouped(Missing))) : FText::GetEmpty())
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Theme->Font(12, EWeight::Strong)).ColorAndOpacity(Missing > 0 ? Color::Bad : Color::Ink)
				.Text(State.bFree ? Say(Grouped(Row.Needed)) : Say(FString::Printf(TEXT("%s / %s"), *Grouped(Row.Owned), *Grouped(Row.Needed))))
			]
		];
	}
}

void SArchitectMenu::FillUnlocks()
{
	for (const FUnlockRow& Row : State.Unlocks)
	{
		Materials->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.45f).Padding(0, 0, 12, 0)
			[
				Paragraph(Row.Name, 12, Color::Ink, ResultTextWidth * 0.45f - 12.0f)
			]
			+ SHorizontalBox::Slot().FillWidth(0.55f)
			[
				Paragraph(Row.Where, 12, Color::Muted, ResultTextWidth * 0.55f, ETextJustify::Right)
			]
		];
	}
}

void SArchitectMenu::FillSupplies()
{
	Supplies->ClearChildren();
	if (!CanPlace())
	{
		return;
	}
	if (!State.SupplyNote.IsEmpty())
	{
		Supplies->AddSlot().AutoHeight()[Paragraph(State.SupplyNote, 11, Color::Muted, ResultTextWidth)];
		return;
	}
	const auto AddRow = [this](const TSharedRef<SWidget>& Head, TFunctionRef<TSharedRef<SWidget>(int32)> Cell) {
		const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(0.8f).VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Head];
		for (int32 Index = 0; Index < State.SupplyPurities.Num(); ++Index)
		{
			Row->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)[Cell(Index)];
		}
		Supplies->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Row];
	};
	if (State.Supplies.IsEmpty())
	{
		return;
	}
	AddRow(Label(Say(TEXT("광맥 · 채굴기")), 11, Color::Muted), [this](int32 Index) { return Label(State.SupplyPurities[Index], 11, Color::Muted); });
	for (const FSupplyRow& Supply : State.Supplies)
	{
		AddRow(SNew(STextBlock).Text(Supply.Raw).Font(Theme->Font(12)).ColorAndOpacity(Color::Ink).OverflowPolicy(ETextOverflowPolicy::Ellipsis), [&](int32 Index) -> TSharedRef<SWidget> {
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Label(Supply.Cells[Index].Nodes, 12, Color::Ink)]
				+ SVerticalBox::Slot().AutoHeight()[Label(Supply.Cells[Index].Belt, 10, Color::Muted)];
		});
	}
}

void SArchitectMenu::FillFeeders()
{
	Feeders->ClearChildren();
	if (!CanPlace() || State.Feeders.IsEmpty())
	{
		return;
	}
	const TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(0, 0, 8, 6));
	for (int32 Index = 0; Index < State.Feeders.Num(); ++Index)
	{
		const FFeederRow& Row = State.Feeders[Index];
		const FString Amount = Tidy(Row.PerMinute) + (MakesFluid(static_cast<Product>(Row.Product)) ? TEXT(" m³") : TEXT("개"));
		Grid->AddSlot(Index % 2, Index / 2)
		[
			SNew(SButton).ButtonStyle(&Theme->Quiet).ContentPadding(FMargin(8, 4)).HAlign(HAlign_Fill).VAlign(VAlign_Center)
			.OnClicked_Lambda([this, Product = Row.Product] { Actions.PickFeeder(Product); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(20).HeightOverride(20)[SNew(SImage).Image(IconOf(Row.Icon))]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(6, 0)
				[
					SNew(STextBlock).Text(Row.Name).Font(Theme->Font(12)).ColorAndOpacity(Color::Ink).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					Label(Say(Row.Factories > 1 ? FString::Printf(TEXT("%s · %d채"), *Amount, Row.Factories) : Amount), 11, Color::Muted)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Row.Factories == 0 ? 4 : 0, 0, 0, 0)
				[
					SNew(SGlyph).Glyph(EGlyph::Lock).Size(14).Color(Color::Muted).Visibility(Row.Factories == 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
				]
			]
		];
	}
	Feeders->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Label(Say(TEXT("재료 공장 · 분당")), 11, Color::Muted)];
	Feeders->AddSlot().AutoHeight()[Grid];
}

void SArchitectMenu::FillMaterials()
{
	FillRows(*RoadMaterials, State.RoadMaterials);
	FillRows(*RailMaterials, State.RoadMaterials);
	FillRows(*DockMaterials, State.RoadMaterials);
	FillRows(*MineMaterials, State.RoadMaterials);
	FillMiners();
	FillPlan();
	FillRows(*Materials, CanPlace() ? State.Materials : TArray<FMaterialRow>());
	FillUnlocks();
	FillFeeders();
	FillSupplies();
	Notes->ClearChildren();
	if (!CanPlace())
	{
		return;
	}
	for (const FText& Note : State.Notes)
	{
		Notes->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SBorder).BorderImage(&Theme->Raised).Padding(FMargin(12, 8))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 1, 10, 0)[SNew(SGlyph).Glyph(EGlyph::Alert).Size(16).Color(Color::Warning)]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[Paragraph(Note, 11, Color::Ink, ResultTextWidth - 50.0f)]
			]
		];
	}
}

TSharedRef<SWidget> SArchitectMenu::MakeFooter() const
{
	const auto Verdict = [this] { return !WhyNot().IsEmpty() ? EGlyph::Lock : ShortCount() > 0 ? EGlyph::Alert : EGlyph::Check; };
	const auto Tint = [this] { return !WhyNot().IsEmpty() ? Color::Bad : ShortCount() > 0 ? Color::Warning : Color::Good; };
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
		[
			SNew(SGlyph).Size(20).Glyph_Lambda(Verdict).Color_Lambda(Tint)
		]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(0, 0, 16, 0)
		[
			SNew(STextBlock).Font(Theme->Font(13)).ColorAndOpacity(Color::Ink).AutoWrapText(true)
			.Text_Lambda([this] {
				if (!WhyNot().IsEmpty())
				{
					return WhyNot();
				}
				const int32 Short = ShortCount();
				const bool bLoop = State.Page == EMenuPage::Rail && State.Rail.Loop;
				if (State.Page == EMenuPage::Dock || bLoop)
				{
					return Say(Short > 0 ? TEXT("재료가 부족합니다. 자리는 미리 잡아 볼 수 있습니다.") : !bLoop && State.Dock.Trucks ? TEXT("도로 옆을 고를 때 기둥까지 재료를 다시 계산합니다.") : TEXT("선로 끝을 고를 때 기둥까지 재료를 다시 계산합니다."));
				}
				if (State.Page == EMenuPage::Plan)
				{
					return Say(Short > 0 ? FString::Printf(TEXT("모두 지으려면 재료 %d종류가 더 필요합니다. 고른 공장부터 지을 수 있습니다."), Short) : FString(TEXT("고른 공장의 자리를 잡습니다.")));
				}
				if (State.Page == EMenuPage::Mine)
				{
					return Say(Short > 0 ? TEXT("재료가 부족합니다. 이을 곳은 미리 골라 볼 수 있습니다.") : TEXT("입구를 고를 때 거리에 맞춰 재료를 다시 계산합니다."));
				}
				if (State.Page != EMenuPage::Factory)
				{
					return Say(Short > 0 ? TEXT("길게 짓기에는 재료가 모자랄 수 있습니다. 짧게 나눠 지을 수 있습니다.") : TEXT("끝점을 고를 때 실제 재료를 다시 계산합니다."));
				}
				return Short > 0 ? Say(FString::Printf(TEXT("재료 %d종류가 부족합니다. 자리는 미리 잡아 볼 수 있습니다."), Short)) : Say(State.bFree ? TEXT("재료를 쓰지 않고 지을 수 있습니다.") : TEXT("재료가 모두 있습니다."));
			})
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
		[
			SNew(SBox).HeightOverride(48)
			.Visibility_Lambda([this] { return State.Page == EMenuPage::Factory ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SButton).ButtonStyle(&Theme->Quiet).ContentPadding(FMargin(18, 0)).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.IsEnabled_Lambda([this] { return State.bCanPlan; })
				.OnClicked_Lambda([this] { Actions.AddToPlan(); return FReply::Handled(); })
				[
					SNew(STextBlock).Text(Say(TEXT("계획에 담기"))).Font(Theme->Font(14)).ColorAndOpacity(Color::Ink)
				]
			]
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).HeightOverride(48).MinDesiredWidth(200)
			[
				SNew(SButton).ButtonStyle(&Theme->Primary).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.IsEnabled_Lambda([this] { return WhyNot().IsEmpty(); })
				.OnClicked_Lambda([this] { Actions.Place(); return FReply::Handled(); })
				[
					SNew(STextBlock).Text(Say(TEXT("자리 잡기"))).Font(Theme->Font(16))
				]
			]
		];
}
}
