#include "../Core/RecipeChoice.h"
#include "ArchitectMenu.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace FactoryArchitect;

namespace ArchitectUi
{
namespace PlanMenu
{
constexpr int32 PerRow = 2;

FText Text(const FString& From) { return FText::FromString(From); }

bool IsPower(const FPlanRow* Row) { return Row != nullptr && MakesPower(static_cast<Product>(Row->Product)); }

bool IsDone(const FPlanRow& Row) { return Row.Built + Row.Stock + Row.Reused >= Row.Need * (1.0 - 1e-6); }

FString Progress(const FPlanRow& Row)
{
	const FString Need = FString::Printf(TEXT("필요 %s"), *Tidy(Row.Need));
	return Row.Built > 0.0 ? FString::Printf(TEXT("%s · 지음 %s"), *Need, *Tidy(Row.Built)) : Row.Stock > 0.0 ? FString::Printf(TEXT("%s · 만드는 중 %s"), *Need, *Tidy(Row.Stock)) : Row.Reused > 0.0 ? FString::Printf(TEXT("%s · 부산물 %s"), *Need, *Tidy(Row.Reused)) : Need;
}
}

// 값을 넣는 동안 화면이 다시 만들어지지 않게, 다 넣은 뒤에만 알린다.
TSharedRef<SWidget> SArchitectMenu::MakePlanNumber(TFunction<double()> Value, TFunction<void(double)> Commit) const
{
	return SNew(SBox).WidthOverride(110).HeightOverride(36)
		[
			SNew(SSpinBox<float>)
			.Style(&Theme->Number)
			.Font(Theme->Font(14, EWeight::Strong))
			.Justification(ETextJustify::Center)
			.EnableSlider(false)
			.MinValue(0.0f)
			.MaxValue(TOptional<float>())
			.MinFractionalDigits(0)
			.MaxFractionalDigits(2)
			.Value_Lambda([Value] { return static_cast<float>(Value()); })
			.OnValueCommitted_Lambda([Value, Commit](float Next, ETextCommit::Type) {
				if (!FMath::IsNearlyEqual(static_cast<double>(Next), Value(), 0.005))
				{
					Commit(Next);
				}
			})
		];
}

TSharedRef<SWidget> SArchitectMenu::MakePlanChoices()
{
	using PlanMenu::Text;
	const auto When = [this](bool bEmpty) { return TAttribute<EVisibility>::CreateLambda([this, bEmpty] { return State.Plan.Goals.IsEmpty() == bEmpty ? EVisibility::Visible : EVisibility::Collapsed; }); };
	const auto Toggle = [this](const TCHAR* Name, const TCHAR* Tip, TFunction<bool()> IsOn, TFunction<void()> Press) {
		const TSharedRef<SWidget> One = Card(IsOn, true, Press, SNew(SBox).HAlign(HAlign_Center)[Label(Text(Name), 12, Color::Ink)]);
		One->SetToolTipText(Text(Tip));
		return One;
	};
	const TSharedRef<SWidget> Options = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Toggle(TEXT("부산물 재사용"), TEXT("함께 나오는 것을 계획 안의 다른 공장에 재료로 씁니다. 두 공장을 이어 주셔야 합니다."), [this] { return State.Plan.bReuses; }, [this] { Actions.SetReuses(!State.Plan.bReuses); })]
		+ SHorizontalBox::Slot().AutoWidth()[Toggle(TEXT("원료 절약"), TEXT("해제한 대체 레시피 가운데 원료를 가장 적게 쓰는 것을 고릅니다."), [this] { return State.Plan.bSavesRaw; }, [this] { Actions.SetSavesRaw(!State.Plan.bSavesRaw); })];
	const TSharedRef<SHorizontalBox> Power = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Toggle(TEXT("전력 맞추기"), TEXT("계획의 공장이 쓰는 전력만큼 발전소와 연료 공장을 넣습니다. 채굴기와 추출기의 전력은 세지 않습니다."), [this] { return State.Plan.bMeetsPower; }, [this] { Actions.SetMeetsPower(!State.Plan.bMeetsPower); })];
	const auto AddPlant = [this, &Power, &Toggle](const TCHAR* Name, const TCHAR* Tip, Product Plant) {
		Power->AddSlot().AutoWidth().Padding(8, 0, 0, 0)
		[
			SNew(SBox).Visibility_Lambda([this] { return State.Plan.bMeetsPower ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				Toggle(Name, Tip, [this, Plant] { return State.Plan.Plant == static_cast<int32>(Plant); }, [this, Plant] { Actions.PickPlant(static_cast<int32>(Plant)); })
			]
		];
	};
	AddPlant(TEXT("석탄"), TEXT("석탄 발전으로 맞춥니다. 연료는 공장 목록에서 발전소를 골라 바꿉니다."), Product::CoalPower);
	AddPlant(TEXT("연료"), TEXT("연료 발전으로 맞춥니다. 연료는 공장 목록에서 발전소를 골라 바꿉니다."), Product::FuelPower);
	AddPlant(TEXT("원자력"), TEXT("원자력 발전으로 맞춥니다. 연료봉은 공장 목록에서 발전소를 골라 바꿉니다."), Product::NuclearPower);
	Power->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[Label(Text(TEXT("분당")), 12, Color::Muted)];
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).Visibility(When(true))
			[
				Section(Text(TEXT("목표")), SNullWidget::NullWidget,
					SNew(STextBlock).Font(Theme->Font(14)).ColorAndOpacity(Color::Ink).AutoWrapText(true)
					.Text(Text(TEXT("\"공장\" 에서 품목과 생산량을 고르고 \"계획에 담기\" 를 누르면, 원료까지 필요한 공장이 모두 여기에 나옵니다."))))
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).Visibility(When(false))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					Section(Text(TEXT("목표")), Power,
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[SAssignNew(PlanGoals, SVerticalBox)]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Font(Theme->Font(12)).ColorAndOpacity(Color::Warning).AutoWrapText(true).WrapTextAt(ChoiceTextWidth)
							.Visibility_Lambda([this] { return State.Plan.PowerNote.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
							.Text_Lambda([this] { return State.Plan.PowerNote; })
						])
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Section(TAttribute<FText>::CreateLambda([this] { return Text(FString::Printf(TEXT("공장 %d채 · 분당"), State.Plan.Factories)); }), Options,
						SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, -8, -8)[SAssignNew(PlanRows, SUniformGridPanel).SlotPadding(FMargin(0, 0, 8, 8))])
				]
			]
		];
}

TSharedRef<SWidget> SArchitectMenu::MakePlanCard(int32 Index)
{
	const auto Read = [this, Index](TFunction<FText(const FPlanRow&)> Say) {
		return TAttribute<FText>::CreateLambda([this, Index, Say] { return State.Plan.Rows.IsValidIndex(Index) ? Say(State.Plan.Rows[Index]) : FText::GetEmpty(); });
	};
	const FPlanRow& Row = State.Plan.Rows[Index];
	return Card([this, Index] { return State.Plan.Picked == Index; }, true, [this, Product = Row.Product] { Actions.PickPlanned(Product); },
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(36).HeightOverride(36)[SNew(SImage).Image(IconOf(Row.Icon))]]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Fit(Row.Name, 13, Color::Ink)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)
			[
				SNew(STextBlock).Font(Theme->Font(11)).ColorAndOpacity(Color::Muted).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Text(Read([](const FPlanRow& One) { return PlanMenu::Text(PlanMenu::Progress(One)); }))
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Font(Theme->Font(14, EWeight::Strong)).ColorAndOpacity(Color::Ink)
			.Text(Read([](const FPlanRow& One) { return One.Factories > 0 ? PlanMenu::Text(FString::Printf(TEXT("%d채"), One.Factories)) : FText::GetEmpty(); }))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)
		[
			SNew(SGlyph).Glyph(EGlyph::Check).Size(16).Color(Color::Good)
			.Visibility_Lambda([this, Index] { return State.Plan.Rows.IsValidIndex(Index) && PlanMenu::IsDone(State.Plan.Rows[Index]) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		]);
}

TSharedRef<SWidget> SArchitectMenu::MakePlanResult()
{
	using PlanMenu::Text;
	const auto Heading = [this](const TAttribute<FText>& Title, const TSharedRef<SWidget>& Aside) {
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Label(Title, 12, Color::Muted)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Aside];
	};
	const auto Small = [this](const TCHAR* Name, TFunction<bool()> IsShown, TFunction<void()> Press) {
		return SNew(SButton).ButtonStyle(&Theme->Quiet).ContentPadding(FMargin(10, 5))
			.Visibility_Lambda([IsShown] { return IsShown() ? EVisibility::Visible : EVisibility::Collapsed; })
			.OnClicked_Lambda([Press] { Press(); return FReply::Handled(); })
			[Label(Text(Name), 11, Color::Ink)];
	};
	const TSharedRef<SWidget> Picked = SNew(SBorder).BorderImage(&Theme->Surface).Padding(FMargin(16, 12))
		.Visibility_Lambda([this] { return PickedRow() != nullptr ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Font(Theme->Font(16)).ColorAndOpacity(Color::Ink).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Text_Lambda([this] { return PickedRow() != nullptr ? PickedRow()->Name : FText::GetEmpty(); })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 10)
			[
				Paragraph(TAttribute<FText>::CreateLambda([this] { return State.Plan.PickedFacts; }), 12, Color::Muted, ResultTextWidth - 32.0f)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Label(TAttribute<FText>::CreateLambda([this] { return Text(PlanMenu::IsPower(PickedRow()) ? TEXT("이미 내는 전력 (MW)") : TEXT("이미 만드는 양 (분당)")); }), 12, Color::Ink)]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakePlanNumber([this] { return PickedRow() != nullptr ? PickedRow()->Stock : 0.0; }, [this](double Next) {
						if (PickedRow() != nullptr)
						{
							Actions.SetStock(PickedRow()->Product, Next);
						}
					})
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
			[
				SNew(SHorizontalBox).Visibility_Lambda([this] { return PickedRow() != nullptr && PickedRow()->Built > 0.0 ? EVisibility::Visible : EVisibility::Collapsed; })
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)[Label(TAttribute<FText>::CreateLambda([this] { return PickedRow() != nullptr ? Text(PlanMenu::IsPower(PickedRow()) ? FString::Printf(TEXT("이 모드로 지은 발전소 · %s MW"), *Tidy(PickedRow()->Built)) : FString::Printf(TEXT("이 모드로 지은 양 · 분당 %s%s"), *Tidy(PickedRow()->Built), MakesFluid(static_cast<Product>(PickedRow()->Product)) ? TEXT(" m³") : TEXT("개"))) : FText::GetEmpty(); }), 12, Color::Ink)]
				+ SHorizontalBox::Slot().AutoWidth()[Small(TEXT("표시 지우기"), [] { return true; }, [this] { if (PickedRow() != nullptr) { Actions.ForgetBuilt(PickedRow()->Product); } })]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
			[
				SNew(SBox).Visibility_Lambda([this] { return State.Plan.Recipes.IsEmpty() && State.Plan.Parts.Cards.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)[Heading(Text(TEXT("레시피")), Small(TEXT("고른 것 지우기"), [this] { return State.Plan.bPinned; }, [this] { Actions.UnpinPlanned(); }))]
					+ SVerticalBox::Slot().AutoHeight()[SAssignNew(PlanRecipes, SVerticalBox)]
				]
			]
		];
	const auto Filled = [this](TFunction<bool()> IsShown, const TSharedRef<SWidget>& Body) {
		return SNew(SBox).Visibility_Lambda([IsShown] { return IsShown() ? EVisibility::Visible : EVisibility::Collapsed; }).Padding(FMargin(0, 16, 0, 0))[Body];
	};
	return Scrolled(FMargin(FarEdge, 20, NearEdge, 12),
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Picked]
			+ SVerticalBox::Slot().AutoHeight()
			[
				Filled([this] { return !State.Plan.Outside.IsEmpty(); }, SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
					[
						Heading(Text(TEXT("밖에서 구할 것")), Label(TAttribute<FText>::CreateLambda([this] { return Text(State.Plan.Generated > 0.0 ? FString::Printf(TEXT("전력 %s MW · 발전 %s MW"), *Tidy(State.Plan.Megawatts), *Tidy(State.Plan.Generated)) : FString::Printf(TEXT("최대 전력 %s MW"), *Tidy(State.Plan.Megawatts))); }), 12, Color::Ink))
					]
					+ SVerticalBox::Slot().AutoHeight()[SAssignNew(PlanOutside, SVerticalBox)])
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				Filled([this] { return !State.Plan.Byproducts.IsEmpty(); }, SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Label(Text(TEXT("함께 나오는 것")), 12, Color::Muted)]
					+ SVerticalBox::Slot().AutoHeight()[SAssignNew(PlanByproducts, SVerticalBox)])
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				Filled([this] { return !State.Plan.Materials.IsEmpty(); }, SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
					[
						Heading(Text(TEXT("모두 지을 때의 재료")), Label(TAttribute<FText>::CreateLambda([this] { return Text(State.bFree ? TEXT("건설 비용 없음") : TEXT("보유 / 필요")); }), 12, Color::Muted))
					]
					+ SVerticalBox::Slot().AutoHeight()[SAssignNew(PlanMaterials, SVerticalBox)])
			], &PlanResult);
}

void SArchitectMenu::AddFlows(SVerticalBox& Box, const TArray<FPlanFlow>& Flows)
{
	Box.ClearChildren();
	for (const FPlanFlow& Flow : Flows)
	{
		Box.AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(28).HeightOverride(28)[SNew(SImage).Image(IconOf(Flow.Icon))]]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(10, 0, 0, 0)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(STextBlock).Text(Flow.Name).Font(Theme->Font(12)).ColorAndOpacity(Color::Ink).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0, 0, 0)[Label(Flow.Amount, 12, Color::Ink, EWeight::Strong)]
				]
				+ SVerticalBox::Slot().AutoHeight()[Paragraph(Flow.Detail, 10, Flow.bLocked ? Color::Warning : Color::Muted, ResultTextWidth - 38.0f)]
			]
		];
	}
}

void SArchitectMenu::FillPlan()
{
	const FPlanMenu& Plan = State.Plan;
	TArray<int32> Goals;
	for (const FPlanGoal& Goal : Plan.Goals)
	{
		Goals.Add(Goal.Product);
	}
	// 칸을 다시 만들면 누르고 있던 버튼이 사라진다.
	if (Goals != ShownGoals)
	{
		ShownGoals = Goals;
		PlanGoals->ClearChildren();
		for (int32 Index = 0; Index < Plan.Goals.Num(); ++Index)
		{
			const FPlanGoal& Goal = Plan.Goals[Index];
			PlanGoals->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(36).HeightOverride(36)[SNew(SImage).Image(IconOf(Goal.Icon))]]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(10, 0)[Label(Goal.Name, 14, Color::Ink)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakePlanNumber([this, Index] { return State.Plan.Goals.IsValidIndex(Index) ? State.Plan.Goals[Index].PerMinute : 0.0; }, [this, Product = Goal.Product](double Next) { Actions.SetGoal(Product, Next); })
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
				[
					SNew(SButton).ButtonStyle(&Theme->Quiet).ContentPadding(FMargin(11)).ToolTipText(PlanMenu::Text(TEXT("빼기")))
					.OnClicked_Lambda([this, Product = Goal.Product] { Actions.SetGoal(Product, 0.0); return FReply::Handled(); })
					[SNew(SGlyph).Glyph(EGlyph::Cross).Size(12).Color(Color::Muted)]
				]
			];
		}
	}
	TArray<int32> Rows;
	for (const FPlanRow& Row : Plan.Rows)
	{
		Rows.Add(Row.Product);
	}
	if (Rows != ShownRows)
	{
		ShownRows = Rows;
		PlanRows->ClearChildren();
		for (int32 Index = 0; Index < Plan.Rows.Num(); ++Index)
		{
			PlanRows->AddSlot(Index % PlanMenu::PerRow, Index / PlanMenu::PerRow)[MakePlanCard(Index)];
		}
		if (Plan.Rows.Num() == 1)
		{
			PlanRows->AddSlot(1, 0)[SNew(SBox)];
		}
	}
	PlanRecipes->ClearChildren();
	if (!Plan.Parts.Cards.IsEmpty())
	{
		AddRecipeRow(*PlanRecipes, Plan.Parts, [this](int32 Choice) { Actions.SetPlanParts(Choice == 1); }, Plan.Recipes.IsEmpty(), ResultTextWidth - 32.0f);
	}
	for (int32 Index = 0; Index < Plan.Recipes.Num(); ++Index)
	{
		AddRecipeRow(*PlanRecipes, Plan.Recipes[Index], Actions.PickPlanRecipe, Index + 1 == Plan.Recipes.Num(), ResultTextWidth - 32.0f);
	}
	AddFlows(*PlanOutside, Plan.Outside);
	AddFlows(*PlanByproducts, Plan.Byproducts);
	FillRows(*PlanMaterials, Plan.Materials);
}
}
