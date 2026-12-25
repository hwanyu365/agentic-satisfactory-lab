#pragma once

#include "../Core/Diagnosis.h"
#include "Engine/TimerHandle.h"
#include "Module/GameWorldModule.h"
#include "FactoryLensProbeModule.generated.h"

class AFGBuildableManufacturer;
class AFGCharacterPlayer;
class STextBlock;
class SWidget;

UCLASS()
class UFactoryLensProbeModule : public UGameWorldModule
{
	GENERATED_BODY()

public:
	UFactoryLensProbeModule();

	virtual void DispatchLifecycleEvent(ELifecyclePhase Phase) override;
	virtual void BeginDestroy() override;

private:
	void Start();
	void Stop();
	void OnWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void Poll();

	FString DescribeAim(const AFGCharacterPlayer& Player) const;
	void ObserveBuilding(const AFGBuildableManufacturer& Building, bool bAimed, const FString& AimText);

	TWeakObjectPtr<AFGBuildableManufacturer> LastBuilding;
	FactoryLens::Diagnoser Diagnoser;
	FString LastAimText;
	FString LastStateKey;
	double LastDumpSeconds = 0.0;

	FTimerHandle PollTimer;
	FDelegateHandle WorldCleanupHandle;
	TSharedPtr<SWidget> Overlay;
	TSharedPtr<STextBlock> OverlayText;
};
