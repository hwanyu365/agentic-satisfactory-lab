#include "CheckActor.h"
#include "Core/ProductGroup.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/HittestGrid.h"
#include "Layout/WidgetPath.h"
#include "Play/PlayActor.h"
#include "PlayInput.h"
#include "Rendering/DrawElements.h"
#include "Ui/ArchitectMenu.h"
#include "Widgets/SVirtualWindow.h"
#include "Widgets/Text/STextBlock.h"

using namespace FactoryArchitect;
using namespace ArchitectUi;

namespace
{
const FVector2f ScreenSize(1920.0f, 1080.0f);

// 화면을 그리지 않는 실행에서도 위젯의 자리와 눌리는 순서를 얻는다.
void Lay(const TSharedRef<SVirtualWindow>& Window)
{
	Window->SlatePrepass(1.0f);
	FHittestGrid& Grid = Window->GetHittestGrid();
	Grid.SetHittestArea(FVector2f::ZeroVector, ScreenSize);
	Grid.Clear();
	FSlateWindowElementList Elements(Window);
	const FPaintArgs Args(nullptr, Grid, FVector2f::ZeroVector, FApp::GetCurrentTime(), 0.0f);
	Window->Paint(Args, FGeometry::MakeRoot(ScreenSize, FSlateLayoutTransform()), FSlateRect(0.0f, 0.0f, ScreenSize.X, ScreenSize.Y), Elements, 0, FWidgetStyle(), true);
}

TSharedPtr<SWidget> FindText(const TSharedRef<SWidget>& From, const FString& Text)
{
	if (!From->GetVisibility().IsVisible())
	{
		return nullptr;
	}
	if (From->GetType() == TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(From)->GetText().ToString().Replace(TEXT("\n"), TEXT(" ")) == Text)
	{
		return From;
	}
	FChildren* Children = From->GetChildren();
	for (int32 Index = 0; Index < Children->Num(); ++Index)
	{
		if (const TSharedPtr<SWidget> Found = FindText(Children->GetChildAt(Index), Text))
		{
			return Found;
		}
	}
	return nullptr;
}

bool Click(const TSharedRef<SVirtualWindow>& Window, const FString& Text)
{
	Lay(Window);
	const TSharedPtr<SWidget> Label = FindText(Window, Text);
	if (!Label.IsValid())
	{
		return false;
	}
	const FVector2f At = Label->GetPaintSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f));
	TArray<FWidgetAndPointer> Under = Window->GetHittestGrid().GetBubblePath(At, 0.0f, false);
	if (Under.IsEmpty())
	{
		return false;
	}
	const FWidgetPath Path(Under);
	const TSet<FKey> Pressed = {EKeys::LeftMouseButton};
	const FPointerEvent Event(FSlateApplication::CursorPointerIndex, At, At, Pressed, EKeys::LeftMouseButton, 0.0f, FModifierKeysState());
	for (const FWidgetAndPointer& One : Under)
	{
		One.Widget->OnMouseEnter(One.Geometry, Event);
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	Slate.RoutePointerDownEvent(Path, Event);
	Slate.RoutePointerUpEvent(Path, Event);
	for (const FWidgetAndPointer& One : Under)
	{
		One.Widget->OnMouseLeave(Event);
	}
	return true;
}
}

void ACheckActor::CheckClicks()
{
	const TSharedRef<SVirtualWindow> Window = SNew(SVirtualWindow).Size(FVector2D(ScreenSize));
	Window->SetContent(Play->MakeMenu());
	const int32 First = Play->MenuState().Product;
	int32 Wrong = 0;
	for (const ProductGroup& Group : ProductGroups())
	{
		if (!Click(Window, Group.Name))
		{
			++Wrong;
			Report(FString::Printf(TEXT("  no category %s"), Group.Name));
		}
		for (const Product Item : Group.Products)
		{
			const FString Name = Play->Game.NameOf(Item).ToString();
			const bool bFound = Click(Window, Name);
			if (!bFound || Play->Request.Item != Item)
			{
				++Wrong;
				Report(FString::Printf(TEXT("  clicking %s %s"), *Name, bFound ? *(TEXT("picks ") + Play->Game.NameOf(Play->Request.Item).ToString()) : TEXT("finds nothing")));
			}
		}
	}
	Expect(Wrong == 0, FString::Printf(TEXT("clicked %d products in %d categories, %d off"), static_cast<int32>(ProductCount), static_cast<int32>(ProductGroups().size()), Wrong));

	Wrong = 0;
	const TPair<const TCHAR*, EMenuPage> Pages[] = {{TEXT("도로"), EMenuPage::Road}, {TEXT("철도"), EMenuPage::Rail}, {TEXT("하역장"), EMenuPage::Dock}, {TEXT("연결"), EMenuPage::Mine}, {TEXT("계획"), EMenuPage::Plan}, {TEXT("공장"), EMenuPage::Factory}};
	for (const TPair<const TCHAR*, EMenuPage>& Page : Pages)
	{
		const bool bFound = Click(Window, Page.Key);
		if (!bFound || Play->MenuState().Page != Page.Value)
		{
			++Wrong;
			Report(FString::Printf(TEXT("  tab %s %s"), Page.Key, bFound ? TEXT("opens another page") : TEXT("is not found")));
		}
	}
	Expect(Wrong == 0, FString::Printf(TEXT("clicked 6 tabs, %d off"), Wrong));
	PlayInput::Actions().PickProduct(First);
}
