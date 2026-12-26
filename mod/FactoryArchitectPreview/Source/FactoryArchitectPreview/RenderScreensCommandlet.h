#pragma once

#include "Commandlets/Commandlet.h"
#include "RenderScreensCommandlet.generated.h"

// 화면을 상태와 해상도별 PNG 로 저장한다. 폴더는 -Out= 으로 받는다.
UCLASS()
class URenderScreensCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};
