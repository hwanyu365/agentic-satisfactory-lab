#include "PlayInput.h"

#include "Ui/ArchitectHud.cpp"
#include "Ui/ArchitectMenu.cpp"
#include "Ui/ArchitectMenuPlan.cpp"
#include "Ui/ArchitectMenuRoad.cpp"
#include "Ui/ArchitectShapes.cpp"
#include "Ui/ArchitectTheme.cpp"

#include "Core/RailPlan.h"

#include <algorithm>

namespace PlayInput
{
FModifierKeysState& Keys()
{
	static FModifierKeysState State;
	return State;
}

ArchitectUi::FMenuActions& Actions()
{
	static ArchitectUi::FMenuActions Last;
	return Last;
}

bool& OtherGameVersion()
{
	static bool bOther = false;
	return bOther;
}

bool& BreakNext()
{
	static bool bBreak = false;
	return bBreak;
}

bool& BreakAfterJoin()
{
	static bool bBreak = false;
	return bBreak;
}

bool& BreakShards()
{
	static bool bBreak = false;
	return bBreak;
}

int32& PutBeforeBreak()
{
	static int32 Put = 0;
	return Put;
}

ArchitectGame::FBuildOutcome Build(UWorld& World, const ArchitectGame::FGameParts& Game, const FactoryArchitect::Plan& Plan, const FTransform& Site, const TArray<FVector>& Pillars, const FString& BundleName)
{
	using namespace FactoryArchitect;
	if (!BreakNext() && !BreakShards())
	{
		return ArchitectGame::Build(World, Game, Plan, Site, Pillars, BundleName);
	}
	const bool bShards = BreakShards();
	BreakNext() = BreakShards() = false;
	FactoryArchitect::Plan Broken = Plan;
	const bool bStation = std::any_of(Broken.Placements.begin(), Broken.Placements.end(), [](const Placement& One) { return One.Kind == Part::TrainStation || IsCargoPlatform(One.Kind); });
	if (bShards)
	{
		// 앞 기계는 이미 채워져 있고, 이 기계의 자리보다 하나 많다.
		const auto Last = std::find_if(Broken.Placements.rbegin(), Broken.Placements.rend(), [](const Placement& One) { return One.Shards > 0; });
		if (Last != Broken.Placements.rend())
		{
			++Last->Shards;
		}
	}
	else if (bStation)
	{
		// 플랫폼을 기존 선로에 이은 뒤에 서로 떨어진 토막을 놓다 실패한다.
		RailTrack Apart = LoopTracks().front();
		for (RailPoint& Point : Apart.Points)
		{
			Point.At.Z += 40.0;
		}
		Broken.Tracks = {Apart, Apart};
	}
	else if (!Broken.Tracks.empty())
	{
		// 앞 토막에서 떨어진 선로는 이을 수 없다 → 기존 선로에 이은 뒤에 실패한다.
		RailTrack Apart = Broken.Tracks.front();
		Apart.Line = Broken.Tracks.back().Line;
		Broken.Tracks.push_back(Apart);
	}
	else
	{
		// 기계가 아닌 부품에는 레시피를 넣을 수 없다.
		const auto Half = Broken.Placements.begin() + Broken.Placements.size() / 2;
		const auto Shell = std::find_if(Half, Broken.Placements.end(), [](const Placement& One) { return One.Kind >= Part::Floor && One.Kind != Part::Sign; });
		if (Shell != Broken.Placements.end())
		{
			Shell->Recipe = RecipeKind();
		}
	}
	const ArchitectGame::FBuildOutcome Outcome = ArchitectGame::Build(World, Game, Broken, Site, Pillars, BundleName);
	PutBeforeBreak() = Outcome.bSucceeded ? 0 : Outcome.Built.Num();
	return Outcome;
}

ArchitectGame::FBuildOutcome LinkMine(UWorld& World, const ArchitectGame::FGameParts& Game, const ArchitectGame::FMineLink& Link)
{
	ArchitectGame::FMineLink Broken = Link;
	if (BreakNext() && (Link.Outlet.IsValid() || Link.Join))
	{
		// 양 끝을 모두 이은 뒤에 실패한 것으로 본다.
		BreakNext() = false;
		ArchitectGame::FBuildOutcome Whole = ArchitectGame::LinkMine(World, Game, Link);
		PutBeforeBreak() = Whole.bSucceeded ? Whole.Built.Num() : 0;
		Whole.bSucceeded = false;
		return Whole;
	}
	if (BreakNext())
	{
		// 앞의 입구를 이은 뒤 마지막 입구를 찾지 못한다.
		BreakNext() = false;
		Broken.Inlets[static_cast<int32>(Broken.Share.Branches.back().Inlet)].Reset();
	}
	const ArchitectGame::FBuildOutcome Outcome = ArchitectGame::LinkMine(World, Game, Broken);
	PutBeforeBreak() = Outcome.bSucceeded ? 0 : Outcome.Built.Num();
	return Outcome;
}

ArchitectGame::FBuildOutcome LinkPipe(UWorld& World, const ArchitectGame::FGameParts& Game, const ArchitectGame::FPipeLink& Link)
{
	ArchitectGame::FBuildOutcome Outcome = ArchitectGame::LinkPipe(World, Game, Link);
	// 양 끝을 모두 이은 뒤에 실패한 것으로 본다.
	PutBeforeBreak() = BreakNext() && Outcome.bSucceeded ? Outcome.Built.Num() : 0;
	Outcome.bSucceeded = Outcome.bSucceeded && !BreakNext();
	BreakNext() = false;
	return Outcome;
}

ArchitectGame::FBuildOutcome LinkWire(UWorld& World, const ArchitectGame::FGameParts& Game, const ArchitectGame::FWireLink& Link)
{
	ArchitectGame::FBuildOutcome Outcome = ArchitectGame::LinkWire(World, Game, Link);
	// 양 끝을 모두 이은 뒤에 실패한 것으로 본다.
	PutBeforeBreak() = BreakNext() && Outcome.bSucceeded ? Outcome.Built.Num() : 0;
	Outcome.bSucceeded = Outcome.bSucceeded && !BreakNext();
	BreakNext() = false;
	return Outcome;
}

bool JoinFork(UWorld& World, const ArchitectGame::FRailFork& Plan, ArchitectGame::FBuildOutcome& Branch)
{
	const bool bJoined = ArchitectGame::JoinFork(World, Plan, Branch);
	if (!BreakAfterJoin())
	{
		return bJoined;
	}
	BreakAfterJoin() = false;
	PutBeforeBreak() = bJoined ? Branch.Built.Num() : 0;
	return false;
}
}
