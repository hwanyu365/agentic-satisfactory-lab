#include "ArchitectModule.h"

#include "ArchitectActor.h"
#include "Engine/World.h"
#include "FactorySpawner.h"

UArchitectModule::UArchitectModule()
{
	bRootModule = true;
}

void UArchitectModule::DispatchLifecycleEvent(ELifecyclePhase Phase)
{
	Super::DispatchLifecycleEvent(Phase);
	if (Phase == ELifecyclePhase::POST_INITIALIZATION)
	{
		ArchitectGame::MendBeltChains(*GetWorld());
		GetWorld()->SpawnActor<AArchitectActor>();
	}
}
