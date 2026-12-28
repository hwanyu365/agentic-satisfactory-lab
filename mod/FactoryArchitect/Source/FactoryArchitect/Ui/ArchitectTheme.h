#pragma once

#include "Brushes/SlateRoundedBoxBrush.h"
#include "CoreMinimal.h"
#include "Engine/Font.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateTypes.h"
#include "UObject/StrongObjectPtr.h"

namespace ArchitectUi
{
namespace Color
{
inline FLinearColor Rgb(uint32 Hex) { return FLinearColor::FromSRGBColor(FColor((Hex >> 16) & 0xFF, (Hex >> 8) & 0xFF, Hex & 0xFF)); }

inline const FLinearColor Panel = Rgb(0x15181D).CopyWithNewOpacity(0.97f);
inline const FLinearColor Surface = Rgb(0x1F242B);
inline const FLinearColor Raised = Rgb(0x2A313A);
inline const FLinearColor Hovered = Rgb(0x364049);
inline const FLinearColor Line = Rgb(0x3A434E);
inline const FLinearColor Ink = Rgb(0xF3F5F7);
inline const FLinearColor Muted = Rgb(0xA9B4C0);
inline const FLinearColor Faint = Rgb(0x6D7884);
inline const FLinearColor Accent = Rgb(0xFA9549);
inline const FLinearColor AccentInk = Rgb(0x1B1209);
inline const FLinearColor Selected = Rgb(0x3A2C20);
inline const FLinearColor Good = Rgb(0x6FD08C);
inline const FLinearColor Warning = Rgb(0xF6C945);
inline const FLinearColor Bad = Rgb(0xFF7468);
}

enum class EWeight
{
	Regular,
	Strong
};

// 위젯이 붓과 버튼 모양을 포인터로 쓴다 → 위젯보다 오래 살아 있어야 한다.
FString Grouped(int32 Value);
FString Tidy(double Value);
// 둘부터 여섯까지. 그 밖은 숫자로 쓴다.
FString CountWord(int32 Count);

struct FACTORYARCHITECT_API FTheme
{
	FTheme();

	FSlateFontInfo Font(int32 Size, EWeight Weight = EWeight::Regular) const;

	TStrongObjectPtr<UFont> GameFont;

	FSlateRoundedBoxBrush Panel;
	FSlateRoundedBoxBrush Surface;
	FSlateRoundedBoxBrush Raised;
	FSlateRoundedBoxBrush Pill;
	FSlateRoundedBoxBrush KeyCap;
	FSlateRoundedBoxBrush Bar;
	FSlateRoundedBoxBrush Track;
	FSlateRoundedBoxBrush Knob;
	FSlateColorBrush Solid;

	FButtonStyle Primary;
	FButtonStyle Quiet;
	FButtonStyle Step;
	FButtonStyle Card;
	FButtonStyle CardSelected;
	FButtonStyle Segment;
	FSpinBoxStyle Number;
	FCheckBoxStyle Bare;
	FScrollBoxStyle Scroll;
	FScrollBarStyle ScrollBar;
};
}
