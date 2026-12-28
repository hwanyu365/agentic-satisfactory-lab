#include "ArchitectTheme.h"

#include "Styling/CoreStyle.h"

namespace ArchitectUi
{
namespace
{
FButtonStyle MakeButton(const FSlateBrush& Normal, const FSlateBrush& Hovered, const FSlateBrush& Pressed, const FSlateBrush& Disabled, const FLinearColor& Ink)
{
	return FButtonStyle()
		.SetNormal(Normal)
		.SetHovered(Hovered)
		.SetPressed(Pressed)
		.SetDisabled(Disabled)
		.SetNormalForeground(Ink)
		.SetHoveredForeground(Ink)
		.SetPressedForeground(Ink)
		.SetDisabledForeground(Color::Faint)
		.SetNormalPadding(FMargin(0))
		.SetPressedPadding(FMargin(0, 1, 0, -1));
}
}

FString Tidy(double Value)
{
	FString Text = FString::Printf(TEXT("%.1f"), Value);
	Text.RemoveFromEnd(TEXT(".0"));
	return Text;
}

FString CountWord(int32 Count)
{
	const TCHAR* Words[] = {TEXT("둘"), TEXT("셋"), TEXT("넷"), TEXT("다섯"), TEXT("여섯")};
	return Count >= 2 && Count <= 6 ? FString(Words[Count - 2]) : FString::Printf(TEXT("%d가지"), Count);
}

FString Grouped(int32 Value)
{
	FString Text = FString::FromInt(Value);
	for (int32 At = Text.Len() - 3; At > 0; At -= 3)
	{
		Text.InsertAt(At, TEXT(','));
	}
	return Text;
}

FTheme::FTheme()
	: GameFont(LoadObject<UFont>(nullptr, TEXT("/Game/FactoryGame/Interface/Font/DescriptionText.DescriptionText")))
	, Panel(Color::Panel, 10.0f, Color::Line, 1.0f)
	, Surface(Color::Surface, 8.0f)
	, Raised(Color::Raised, 6.0f)
	, Pill(Color::Panel, 10.0f, Color::Line, 1.0f)
	, KeyCap(Color::Raised, 4.0f, Color::Faint, 1.0f)
	, Bar(FLinearColor::White, 2.0f)
	, Track(FLinearColor::White, 10.0f)
	, Knob(FLinearColor::White, 8.0f)
	, Solid(FLinearColor::White)
{
	const FSlateRoundedBoxBrush Disabled(Color::Surface, 6.0f, Color::Line, 1.0f);
	Primary = MakeButton(FSlateRoundedBoxBrush(Color::Accent, 6.0f), FSlateRoundedBoxBrush(Color::Rgb(0xFFAE70), 6.0f), FSlateRoundedBoxBrush(Color::Rgb(0xDD7B30), 6.0f), Disabled, Color::AccentInk);
	Quiet = MakeButton(FSlateRoundedBoxBrush(FLinearColor::Transparent, 6.0f, Color::Line, 1.0f), FSlateRoundedBoxBrush(Color::Hovered, 6.0f, Color::Faint, 1.0f), FSlateRoundedBoxBrush(Color::Surface, 6.0f, Color::Faint, 1.0f), Disabled, Color::Ink);
	Step = MakeButton(FSlateRoundedBoxBrush(Color::Raised, 6.0f), FSlateRoundedBoxBrush(Color::Hovered, 6.0f), FSlateRoundedBoxBrush(Color::Surface, 6.0f), Disabled, Color::Ink);
	Card = MakeButton(FSlateRoundedBoxBrush(Color::Raised, 6.0f, Color::Raised, 2.0f), FSlateRoundedBoxBrush(Color::Hovered, 6.0f, Color::Faint, 2.0f), FSlateRoundedBoxBrush(Color::Surface, 6.0f, Color::Faint, 2.0f), FSlateRoundedBoxBrush(Color::Surface, 6.0f, Color::Surface, 2.0f), Color::Ink);
	const FSlateRoundedBoxBrush Chosen(Color::Selected, 6.0f, Color::Accent, 2.0f);
	CardSelected = MakeButton(Chosen, Chosen, Chosen, FSlateRoundedBoxBrush(Color::Surface, 6.0f, Color::Faint, 2.0f), Color::Ink);
	Segment = MakeButton(FSlateRoundedBoxBrush(FLinearColor::White, 3.0f), FSlateRoundedBoxBrush(Color::Rgb(0xFFE3CC), 3.0f), FSlateRoundedBoxBrush(Color::Rgb(0xDDDDDD), 3.0f), FSlateRoundedBoxBrush(FLinearColor::White, 3.0f), Color::Ink);

	const FSlateRoundedBoxBrush Field(Color::Panel, 6.0f, Color::Line, 1.0f);
	const FSlateRoundedBoxBrush ActiveField(Color::Panel, 6.0f, Color::Accent, 1.0f);
	const FSlateNoResource Empty;
	Number = FCoreStyle::Get().GetWidgetStyle<FSpinBoxStyle>("SpinBox");
	Number.SetBackgroundBrush(Field)
		.SetHoveredBackgroundBrush(ActiveField)
		.SetActiveBackgroundBrush(ActiveField)
		.SetActiveFillBrush(Empty)
		.SetHoveredFillBrush(Empty)
		.SetInactiveFillBrush(Empty)
		.SetArrowsImage(Empty)
		.SetForegroundColor(Color::Ink)
		.SetTextPadding(FMargin(8, 4));
	Bare.SetUncheckedImage(Empty).SetUncheckedHoveredImage(Empty).SetUncheckedPressedImage(Empty).SetCheckedImage(Empty).SetCheckedHoveredImage(Empty).SetCheckedPressedImage(Empty).SetPadding(FMargin(0));
	Scroll.SetTopShadowBrush(Empty).SetBottomShadowBrush(Empty).SetLeftShadowBrush(Empty).SetRightShadowBrush(Empty);
	ScrollBar.SetVerticalBackgroundImage(Empty).SetHorizontalBackgroundImage(Empty).SetVerticalTopSlotImage(Empty).SetVerticalBottomSlotImage(Empty)
		.SetNormalThumbImage(FSlateRoundedBoxBrush(Color::Line, 3.0f)).SetHoveredThumbImage(FSlateRoundedBoxBrush(Color::Faint, 3.0f)).SetDraggedThumbImage(FSlateRoundedBoxBrush(Color::Muted, 3.0f)).SetThickness(6.0f);
}

FSlateFontInfo FTheme::Font(int32 Size, EWeight Weight) const
{
	const FName Face = Weight == EWeight::Strong ? TEXT("Bold") : TEXT("Regular");
	return GameFont.IsValid() ? FSlateFontInfo(GameFont.Get(), Size, Face) : FCoreStyle::GetDefaultFontStyle(Face, Size);
}
}
