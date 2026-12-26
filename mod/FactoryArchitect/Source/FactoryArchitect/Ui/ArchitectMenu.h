#pragma once

#include "ArchitectShapes.h"
#include "Widgets/SCompoundWidget.h"

class SVerticalBox;
class UTexture2D;

namespace ArchitectUi
{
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

struct FMenuState
{
	TArray<FProductCard> Products;
	int32 Product = 0;
	double PerMinute = 0.0;
	double PerLine = 0.0;
	int32 Lines = 0;
	int32 MaxLines = 0;
	bool bWithBuilding = true;
	std::size_t Style = 0;
	std::size_t Shape = 0;
	// 장식 말고 부품 일부를 해제하지 않은 스타일.
	TArray<bool> StyleLocked;

	// 비어 있지 않으면 지을 수 없는 이유다. 그때는 아래 값을 쓰지 않는다.
	FText Blocked;
	int32 WidthTiles = 0;
	int32 DepthTiles = 0;
	double HeightMeters = 0.0;
	bool bPiers = false;
	bool bCanopy = false;
	bool bSign = false;
	int32 Smelters = 0;
	int32 Constructors = 0;
	int32 Assemblers = 0;
	double MaxPerMinute = 0.0;
	double OrePerMinute = 0.0;
	FText Raw;
	double Megawatts = 0.0;
	bool bFree = false;
	TArray<FMaterialRow> Materials;
	TArray<FText> Notes;
};

struct FMenuActions
{
	TFunction<void(int32)> PickProduct;
	TFunction<void(double)> SetRate;
	TFunction<void(bool)> SetBuilding;
	TFunction<void(std::size_t)> PickStyle;
	TFunction<void(std::size_t)> PickShape;
	TFunction<void()> Place;
	TFunction<void()> Close;
};

class FACTORYARCHITECT_API SArchitectMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SArchitectMenu) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args, const TSharedRef<FTheme>& InTheme, const FMenuState& InState, const FMenuActions& InActions);
	void Show(const FMenuState& InState);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }

private:
	TSharedRef<SWidget> Label(const FText& Text, int32 Size, const FLinearColor& Tint, EWeight Weight = EWeight::Regular) const;
	TSharedRef<SWidget> Section(const FText& Title, const TSharedRef<SWidget>& Aside, const TSharedRef<SWidget>& Body) const;
	TSharedRef<SWidget> Card(TFunction<bool()> IsChosen, TAttribute<bool> IsEnabled, TFunction<void()> Pick, const TSharedRef<SWidget>& Body) const;
	TSharedRef<SWidget> MakeProducts();
	TSharedRef<SWidget> MakeRate();
	TSharedRef<SWidget> MakeStyles() const;
	TSharedRef<SWidget> MakeShapes() const;
	TSharedRef<SWidget> MakeFact(const TAttribute<FText>& Title, TFunction<FText()> Value) const;
	TSharedRef<SWidget> MakeResult();
	TSharedRef<SWidget> MakeFooter() const;
	void FillMaterials();
	const FSlateBrush* IconOf(UTexture2D* Texture);
	int32 ShortCount() const;
	bool CanPlace() const { return State.Blocked.IsEmpty(); }

	TSharedPtr<FTheme> Theme;
	FMenuState State;
	FMenuActions Actions;
	TMap<UTexture2D*, TSharedPtr<FSlateBrush>> Icons;
	TSharedPtr<SVerticalBox> Materials;
	TSharedPtr<SVerticalBox> Notes;
};
}
