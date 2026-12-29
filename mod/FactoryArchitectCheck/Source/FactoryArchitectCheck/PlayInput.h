#pragma once

#include "Buildables/FGBuildable.h"
#include "Game/FactorySpawner.h"
#include "Game/MineFinder.h"
#include "Game/PipeFinder.h"
#include "Game/RailFork.h"
#include "Game/WireFinder.h"
#include "GenericPlatform/GenericApplication.h"
#include "Ui/ArchitectMenu.h"

// 창에 초점이 없어도 시험이 조작을 넣는 자리.
namespace PlayInput
{
FModifierKeysState& Keys();
ArchitectUi::FMenuActions& Actions();
bool& OtherGameVersion();

// 켜 두면 다음 건설이 부품을 절반쯤 놓은 뒤 실패한다.
bool& BreakNext();
// 켜 두면 다음 갈라짐이 기존 선로에 이어진 뒤 실패한다.
bool& BreakAfterJoin();
// 켜 두면 다음 건설이 마지막 기계에 소머슬룹을 넣다 실패한다.
bool& BreakShards();
int32& PutBeforeBreak();
ArchitectGame::FBuildOutcome LinkMine(UWorld& World, const ArchitectGame::FGameParts& Game, const ArchitectGame::FMineLink& Link);
ArchitectGame::FBuildOutcome LinkPipe(UWorld& World, const ArchitectGame::FGameParts& Game, const ArchitectGame::FPipeLink& Link);
ArchitectGame::FBuildOutcome LinkWire(UWorld& World, const ArchitectGame::FGameParts& Game, const ArchitectGame::FWireLink& Link);
bool JoinFork(UWorld& World, const ArchitectGame::FRailFork& Plan, ArchitectGame::FBuildOutcome& Branch);
ArchitectGame::FBuildOutcome Build(UWorld& World, const ArchitectGame::FGameParts& Game, const FactoryArchitect::Plan& Plan, const FTransform& Site, const TArray<FVector>& Pillars, const FString& BundleName = FString());
}
