#include "WholeDismantle.h"

#include "Equipment/FGBuildGun.h"
#include "Equipment/FGBuildGunDismantle.h"
#include "FGCharacterPlayer.h"

namespace ArchitectGame
{
namespace
{
constexpr double DrawLimitSeconds = 6.0;
constexpr double RetrySeconds = 0.5;
// 꺼내는 동안 다시 부르면 도로 넣는다.
constexpr double DrawSeconds = 2.5;
}

void FWholeDismantle::Start(double Now)
{
	Step = EStep::Drawing;
	GiveUpAt = Now + DrawLimitSeconds;
	NextTry = Now;
	NextDraw = Now;
}

FWholeDismantle::EResult FWholeDismantle::Tick(AFGCharacterPlayer& Character, double Now)
{
	AFGBuildGun* Gun = Character.GetBuildGun();
	if (Step == EStep::Idle || Gun == nullptr)
	{
		return EResult::Nothing;
	}
	const bool bHeld = Character.IsBuildGunEquipped();
	const bool bDismantling = bHeld && Gun->IsInState(EBuildGunState::BGS_DISMANTLE);
	if (Step == EStep::Out)
	{
		if (!bDismantling)
		{
			Step = EStep::Away;
		}
		else if (Gun->GetCurrentBuildGunMode() != Whole.Get())
		{
			Before.Reset();
			Step = EStep::Idle;
		}
		return EResult::Nothing;
	}
	if (Step == EStep::Away)
	{
		// 게임은 마지막에 쓴 방식으로 해체 도구를 다시 꺼낸다 → 고르지 않은 방식이 남지 않게 되돌린다.
		if (bDismantling)
		{
			if (Before.IsValid() && Gun->GetCurrentBuildGunMode() == Whole.Get())
			{
				Gun->SetCurrentBuildGunMode(Before.Get());
			}
			Before.Reset();
			Step = EStep::Idle;
		}
		return EResult::Nothing;
	}
	if (Step == EStep::Switching && bDismantling && Gun->GetCurrentBuildGunMode() == Whole.Get())
	{
		Step = EStep::Out;
		return EResult::Ready;
	}
	if (Now >= GiveUpAt)
	{
		Step = Step == EStep::Switching ? EStep::Away : EStep::Idle;
		return EResult::Failed;
	}
	if (Now < NextTry)
	{
		return EResult::Nothing;
	}
	NextTry = Now + RetrySeconds;
	if (!bHeld)
	{
		if (Now >= NextDraw)
		{
			NextDraw = Now + DrawSeconds;
			Character.ToggleBuildGun();
		}
		return EResult::Nothing;
	}
	if (!bDismantling)
	{
		Gun->GotoDismantleState();
		return EResult::Nothing;
	}
	const FClassProperty* Mode = FindFProperty<FClassProperty>(UFGBuildGunStateDismantle::StaticClass(), TEXT("mBlueprintDismantleMode"));
	Whole = Mode != nullptr ? Cast<UClass>(Mode->GetObjectPropertyValue_InContainer(Gun->GetCurrentState())) : nullptr;
	if (!Whole.IsValid())
	{
		Step = EStep::Idle;
		return EResult::Failed;
	}
	if (Step == EStep::Drawing)
	{
		if (UClass* Current = Gun->GetCurrentBuildGunMode(); Current != Whole.Get())
		{
			Before = Current;
		}
		Step = EStep::Switching;
	}
	Gun->SetCurrentBuildGunMode(Whole.Get());
	return EResult::Nothing;
}
}
