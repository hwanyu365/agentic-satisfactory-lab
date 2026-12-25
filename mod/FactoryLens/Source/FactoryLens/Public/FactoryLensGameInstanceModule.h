#pragma once

#include "Module/GameInstanceModule.h"
#include "FactoryLensGameInstanceModule.generated.h"

UCLASS()
class FACTORYLENS_API UFactoryLensGameInstanceModule : public UGameInstanceModule
{
	GENERATED_BODY()

public:
	UFactoryLensGameInstanceModule();

	virtual void DispatchLifecycleEvent(ELifecyclePhase Phase) override;
};
