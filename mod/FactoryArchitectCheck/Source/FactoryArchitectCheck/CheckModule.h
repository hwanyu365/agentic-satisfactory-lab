#pragma once

#include "Module/GameWorldModule.h"
#include "CheckModule.generated.h"

UCLASS()
class UCheckModule : public UGameWorldModule
{
	GENERATED_BODY()

public:
	UCheckModule();

	virtual void DispatchLifecycleEvent(ELifecyclePhase Phase) override;
};
