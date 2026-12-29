#pragma once

#include "../Core/NoticeQueue.h"
#include "ArchitectShapes.h"
#include "Widgets/SCompoundWidget.h"

class SVerticalBox;

namespace ArchitectUi
{
enum class EPlacing
{
	Searching,
	Ready,
	Short,
	Blocked
};

struct FHudState
{
	bool bPlacing = false;
	EPlacing Placing = EPlacing::Searching;
	FText Title;
	FText Reason;
	// 짓는 것을 막지 않는 안내.
	FText Advice;
	FText Snap;
	bool bLocked = false;
	bool bRoad = false;
	bool bRail = false;
	bool bDock = false;
	bool bYard = false;
	bool bFluid = false;
	bool bLoop = false;
	bool bMine = false;
	// 광맥 대신 출구에서 잇는다.
	bool bOutlet = false;
	// 벨트 대신 파이프로 잇는다.
	bool bPipe = false;
	// 전봇대와 전력선으로 잇는다.
	bool bWire = false;
	bool bHasStart = false;
};

class FACTORYARCHITECT_API SArchitectHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SArchitectHud) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args, const TSharedRef<FTheme>& InTheme);
	void Show(const FHudState& InState) { State = InState; }
	void ShowNotices(const std::vector<FactoryArchitect::Notice>& Notices, double Now);

private:
	struct FToast
	{
		FactoryArchitect::Notice Notice;
		TSharedPtr<SWidget> Widget;
	};

	TSharedRef<SWidget> MakeStatus() const;
	TSharedRef<SWidget> MakeKeys() const;
	TSharedRef<SWidget> MakeRoadKeys() const;
	TSharedRef<SWidget> KeyRow(const TArray<FString>& Keys, TAttribute<FText> Action, TFunction<bool()> IsOn = nullptr) const;
	TSharedRef<SWidget> MakeToast(uint32 Id, const FactoryArchitect::Notice& Notice) const;
	const FToast* Find(uint32 Id) const;

	TSharedPtr<FTheme> Theme;
	FHudState State;
	TArray<FToast> Toasts;
	TSharedPtr<SVerticalBox> ToastBox;
	double Now = 0.0;
};
}
