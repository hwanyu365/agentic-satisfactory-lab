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
	if (Phase == ELifecyclePhase::POST_INITIALIZATION && FParse::Value(FCommandLine::Get(), TEXT("-ArchitectCheck="), Scenario))
	{
		if (ACheckActor* Actor = GetWorld()->SpawnActor<ACheckActor>())
		{
			Actor->Scenario = Scenario;
		}
	}
}
