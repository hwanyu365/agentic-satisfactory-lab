#include "CheckModule.h"

#include "CheckActor.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

UCheckModule::UCheckModule()
{
	bRootModule = true;
}

void UCheckModule::DispatchLifecycleEvent(ELifecyclePhase Phase)
{
	Super::DispatchLifecycleEvent(Phase);
	FString Scenario;
	// 이름이 없으면 평소처럼 게임을 하는 중이다.
	if (!FParse::Value(FCommandLine::Get(), TEXT("-ArchitectCheck="), Scenario))
	{
		return;
	}
	if (Phase == ELifecyclePhase::INITIALIZATION)
	{
		// 배포용 모드도 POST_INITIALIZATION 에서 벨트를 잇는다. 나중에 건 알림이 먼저 불리므로 그보다 앞서 센다.
		GetWorld()->OnWorldBeginPlay.AddUObject(this, &UCheckModule::MendFirst);
	}
	if (Phase == ELifecyclePhase::POST_INITIALIZATION)
	{
		if (ACheckActor* Actor = GetWorld()->SpawnActor<ACheckActor>())
		{
			Actor->Scenario = Scenario;
			Actor->LoadedItems = Loaded;
			Actor->MendedJoints = Mended;
			Actor->MendedItems = MendedItems;
		}
	}
}

void UCheckModule::MendFirst()
{
	Loaded = ACheckActor::ItemsOnJoinedBelts(*GetWorld());
	Mended = ArchitectGame::MendBeltChains(*GetWorld());
	MendedItems = ACheckActor::ItemsOnJoinedBelts(*GetWorld());
}
