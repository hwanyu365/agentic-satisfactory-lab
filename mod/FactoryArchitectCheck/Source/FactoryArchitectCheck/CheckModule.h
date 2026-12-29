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

private:
	void MendFirst();

	int32 Loaded = 0;
	int32 Mended = 0;
	int32 MendedItems = 0;
};
