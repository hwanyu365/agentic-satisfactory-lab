#include "ArchitectModule.h"

#include "ArchitectActor.h"
#include "Engine/World.h"

UArchitectModule::UArchitectModule()
{
	bRootModule = true;
}

void UArchitectModule::DispatchLifecycleEvent(ELifecyclePhase Phase)
{
	Super::DispatchLifecycleEvent(Phase);
	if (Phase == ELifecyclePhase::POST_INITIALIZATION)
	{
		GetWorld()->SpawnActor<AArchitectActor>();
	}
}
