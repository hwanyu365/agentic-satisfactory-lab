#include "FactoryLensGameInstanceModule.h"

DEFINE_LOG_CATEGORY_STATIC(LogFactoryLens, Log, All);

UFactoryLensGameInstanceModule::UFactoryLensGameInstanceModule()
{
	bRootModule = true;
}

void UFactoryLensGameInstanceModule::DispatchLifecycleEvent(ELifecyclePhase Phase)
{
	Super::DispatchLifecycleEvent(Phase);

	if (Phase == ELifecyclePhase::POST_INITIALIZATION)
	{
		UE_LOG(LogFactoryLens, Display, TEXT("FactoryLens loaded"));
	}
}
