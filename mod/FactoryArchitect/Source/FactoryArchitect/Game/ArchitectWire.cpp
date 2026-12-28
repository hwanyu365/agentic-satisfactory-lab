#include "../Ui/ArchitectHud.h"
#include "ArchitectActor.h"
#include "Buildables/FGBuildable.h"
#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGPowerConnectionComponent.h"

using namespace FactoryArchitect;
using namespace ArchitectGame;
using namespace ArchitectUi;

namespace ArchitectWire
{
constexpr double SmallestPower = 0.05;
// 게임이 재는 길이와의 차이.
constexpr double Spare = 0.5;

FString NameOf(const UFGPowerConnectionComponent& Port)
{
	const AFGBuildable* Building = Cast<AFGBuildable>(Port.GetOwner());
	return Building != nullptr ? Building->mDisplayName.ToString() : FString(TEXT("전력"));
}

FString LoadText(const PowerLoad& Load) { return FString::Printf(TEXT("발전 %s MW · 최대 소비 %s MW"), *Tidy(Load.Makes), *Tidy(Load.Uses)); }

Vector MetersOf(const UFGPowerConnectionComponent& Port)
{
	const FVector At = Port.GetComponentLocation() / 100.0;
	return {At.X, At.Y, At.Z};
}

FVector Centimeters(const Vector& At) { return FVector(At.X, At.Y, At.Z) * 100.0; }
}

bool AArchitectActor::OnWire() const { return OnMine() && (RoadStart ? PowerFrom.IsValid() : WireCheck.Link.From.IsValid()); }

void AArchitectActor::PlanWire(const FVector& Eye, UFGPowerConnectionComponent& From)
{
	using namespace ArchitectWire;
	FWireLink& Link = WireCheck.Link;
	Link.From = &From;
	WireCheck.Load = LoadOf(From);
	WireCheck.bTripped = IsTripped(From);
	RoadCheck.Problem = AimAtSocket(From);
	if (!RoadCheck.Problem.IsEmpty() || !RoadStart)
	{
		return;
	}
	const TOptional<FSocketNear> Near = SocketNear(*GetWorld(), Eye, RoadAim, SocketReach, &From);
	if (!Near)
	{
		return;
	}
	const UFGPowerConnectionComponent& To = *Near->Port;
	Link.To = Near->Port;
	RoadCheck.Problem = OnSameGrid(From, To) ? FString(TEXT("이미 한 전력망입니다. 다른 곳을 골라 주세요.")) : AimAtSocket(To);
	if (!RoadCheck.Problem.IsEmpty())
	{
		return;
	}
	const PowerLoad Other = LoadOf(To);
	WireCheck.Short = PowerShort(WireCheck.Load, Other);
	WireCheck.Load = {WireCheck.Load.Makes + Other.Makes, WireCheck.Load.Uses + Other.Uses};
	WireCheck.bTripped |= IsTripped(To);
	RoadCheck.Problem = FitWire();
	if (RoadCheck.Problem.IsEmpty())
	{
		RoadCheck.Cost = WireCost(MetersOf(From), MetersOf(To), Link.Feet, Game.Catalog);
		CheckShortage();
	}
}

FString AArchitectActor::AimAtSocket(const UFGPowerConnectionComponent& Port) const
{
	if (!Game.Catalog.Unlocked[SlotOf(0, Part::PowerLine)])
	{
		return FString::Printf(TEXT("먼저 해제해야 합니다: %s"), *Game.LockedText(Locked{Part::PowerLine}));
	}
	return Port.GetNumFreeConnections() < 1 ? TEXT("전력선을 더 이을 자리가 없습니다. 다른 전봇대를 골라 주세요.") : TEXT("");
}

FString AArchitectActor::FitWire()
{
	using namespace ArchitectWire;
	const Vector From = MetersOf(*WireCheck.Link.From);
	const Vector To = MetersOf(*WireCheck.Link.To);
	if (std::hypot(To.X - From.X, To.Y - From.Y) > MaxWireLinkMeters)
	{
		return TEXT("두 곳이 너무 멉니다. 1000 m 안의 전봇대를 골라 주세요.");
	}
	WireGround Around;
	Around.FootAt = [this](double X, double Y, double Near) -> std::optional<double> {
		constexpr double Up = 4000.0;
		constexpr double Down = 6000.0;
		constexpr double HalfPole = 80.0;
		constexpr double Tall = PoleTop * 100.0 + 50.0;
		const FVector Point = Centimeters({X, Y, Near});
		FVector Hit;
		ESurface Surface = ESurface::Ground;
		if (!TraceSurface(Point + FVector(0.0, 0.0, Up), Point - FVector(0.0, 0.0, Down), Hit, Surface, true) || OverlapsBuilding(*GetWorld(), FTransform(Hit), FBox(FVector(-HalfPole, -HalfPole, 0.0), FVector(HalfPole, HalfPole, Tall))))
		{
			return std::nullopt;
		}
		return Hit.Z / 100.0;
	};
	Around.IsClear = [this](const Vector& One, const Vector& Other) {
		FVector Hit;
		ESurface Surface = ESurface::Ground;
		// 지형은 바깥쪽에서 들어올 때만 닿는다 → 양쪽에서 본다.
		return !TraceSurface(Centimeters(One), Centimeters(Other), Hit, Surface, true) && !TraceSurface(Centimeters(Other), Centimeters(One), Hit, Surface, true);
	};
	const std::optional<std::vector<Vector>> Feet = PolesBetween(From, To, Game.WireMeters - Spare, Around);
	if (!Feet)
	{
		return TEXT("전봇대를 세울 자리가 없거나 바위나 절벽이 전력선을 막고 있습니다. 다른 곳을 골라 주세요.");
	}
	WireCheck.Link.Feet = *Feet;
	return Feet->empty() || Game.Catalog.Unlocked[SlotOf(0, Part::PowerPole)] ? FString() : FString::Printf(TEXT("먼저 해제해야 합니다: %s"), *Game.LockedText(Locked{Part::PowerPole}));
}

void AArchitectActor::DrawWire()
{
	using namespace ArchitectWire;
	constexpr double Ring = 100.0;
	constexpr float Thick = 12.0f;
	constexpr float Life = 0.5f;
	const FWireLink& Link = WireCheck.Link;
	const bool bGood = RoadCheck.Problem.IsEmpty() && ShortageText.IsEmpty();
	const FLinearColor Ink = bGood ? FLinearColor(0.1f, 0.6f, 1.0f) : FLinearColor(1.0f, 0.05f, 0.05f);
	const FVector Start = Link.From->GetComponentLocation();
	DrawRing(Start, Ring, bGood && !RoadStart ? FLinearColor::White : Ink);
	if (!Link.To.IsValid())
	{
		return;
	}
	const FVector End = Link.To->GetComponentLocation();
	DrawRing(End, Ring, Ink);
	if (!bGood)
	{
		return;
	}
	FVector Last = Start;
	for (const Vector& Foot : Link.Feet)
	{
		const FVector Bottom = Centimeters(Foot);
		const FVector Top = Bottom + FVector(0.0, 0.0, PoleTop * 100.0);
		Lines->DrawLine(Bottom, Top, Ink, SDPG_World, Thick, Life);
		Lines->DrawLine(Last, Top, FLinearColor::White, SDPG_World, Thick, Life);
		Last = Top;
	}
	Lines->DrawLine(Last, End, FLinearColor::White, SDPG_World, Thick, Life);
}

void AArchitectActor::ClickWire()
{
	if (!RoadStart)
	{
		if (RoadCheck.Problem.IsEmpty())
		{
			ForgetStart();
			PowerFrom = WireCheck.Link.From;
			RoadStart = PowerFrom->GetComponentLocation();
			RoadCheck.bPlanned = false;
		}
		return;
	}
	Game.UpdateUnlocks(*GetWorld());
	PlanMine();
	const AFGCharacterPlayer* Character = GetCharacter();
	if (Character == nullptr || !WireCheck.Link.To.IsValid() || !RoadCheck.Problem.IsEmpty() || !ShortageText.IsEmpty())
	{
		return;
	}
	const FWireCheck Done = WireCheck;
	const std::vector<ItemAmount> Cost = RoadCheck.Cost;
	const FBuildOutcome Outcome = LinkWire(*GetWorld(), Game, Done.Link);
	if (!Outcome.bSucceeded)
	{
		StopPreview();
		UndoBuild(Outcome);
		return;
	}
	Game.Consume(*Character, Cost);
	RoadStart.Reset();
	RoadCheck = FRoadCheck();
	WireCheck = FWireCheck();
	const FString Warning = PowerWarning(Done);
	Notify(NoticeKind::Success, TEXT("전력을 이었습니다"), FString::Printf(TEXT("%s. %s"), *ArchitectWire::LoadText(Done.Load), Warning.IsEmpty() ? TEXT("이어서 다른 곳을 고를 수 있습니다.") : *Warning));
}

FString AArchitectActor::PowerWarning(const FWireCheck& Check)
{
	TArray<FString> Said;
	if (Check.Short > ArchitectWire::SmallestPower)
	{
		Said.Add(FString::Printf(TEXT("모든 기계가 돌면 전력이 %s MW 모자라 차단기가 내려갑니다."), *Tidy(Check.Short)));
	}
	if (Check.bTripped)
	{
		Said.Add(TEXT("차단기가 내려간 전력망입니다. 이은 뒤 차단기를 올려 주세요."));
	}
	return FString::Join(Said, TEXT(" "));
}

FHudState AArchitectActor::WireHudState() const
{
	using namespace ArchitectWire;
	FHudState State;
	State.bPlacing = true;
	State.bRoad = true;
	State.bMine = true;
	State.bWire = true;
	State.bHasStart = RoadStart.IsSet();
	const UFGPowerConnectionComponent* From = RoadStart ? PowerFrom.Get() : WireCheck.Link.From.Get();
	const UFGPowerConnectionComponent* To = WireCheck.Link.To.Get();
	State.Title = FText::FromString(From == nullptr ? FString(TEXT("전력")) : To == nullptr ? NameOf(*From) : FString::Printf(TEXT("%s → %s"), *NameOf(*From), *NameOf(*To)));
	if (!RoadCheck.bPlanned)
	{
		return State;
	}
	const FString Given = LoadText(WireCheck.Load);
	if (!bAiming || (RoadStart && To == nullptr && RoadCheck.Problem.IsEmpty()))
	{
		State.Snap = FText::FromString(Given);
		return State;
	}
	State.Placing = !RoadCheck.Problem.IsEmpty() ? EPlacing::Blocked : !ShortageText.IsEmpty() ? EPlacing::Short : EPlacing::Ready;
	State.Reason = FText::FromString(State.Placing == EPlacing::Blocked ? RoadCheck.Problem : ShortageText);
	if (State.Placing == EPlacing::Blocked)
	{
		return State;
	}
	State.Snap = FText::FromString(Given);
	if (RoadStart)
	{
		const FString Warning = PowerWarning(WireCheck);
		const int32 Poles = static_cast<int32>(WireCheck.Link.Feet.size());
		State.Advice = FText::FromString(Poles > 0 ? FString::Printf(TEXT("전봇대 %d개를 세웁니다. %s"), Poles, *Warning).TrimEnd() : Warning);
	}
	return State;
}
