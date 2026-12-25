#pragma once

#include "Module/GameWorldModule.h"
#include "ArchitectModule.generated.h"

UCLASS()
class UArchitectModule : public UGameWorldModule
{
	GENERATED_BODY()

public:
	UArchitectModule();

	virtual void DispatchLifecycleEvent(ELifecyclePhase Phase) override;
};
