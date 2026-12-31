#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"

class AFGCharacterPlayer;
class UFGBuildGunModeDescriptor;

namespace ArchitectGame
{
// 게임의 해체 도구를 청사진 방식으로 꺼낸다 → 청사진을 해제하지 않아 고를 수 없어도 묶음을 통째로 해체한다.
class FWholeDismantle
{
public:
	enum class EResult
	{
		Nothing,
		Ready,
		Failed
	};

	void Start(double Now);
	// 매 프레임 부른다. 도구가 준비되거나 준비하지 못했을 때 한 번 알린다.
	EResult Tick(AFGCharacterPlayer& Character, double Now);

private:
	enum class EStep
	{
		Idle,
		Drawing,
		Switching,
		Out,
		Away
	};

	EStep Step = EStep::Idle;
	double GiveUpAt = 0.0;
	double NextTry = 0.0;
	double NextDraw = 0.0;
	TWeakObjectPtr<UClass> Whole;
	TWeakObjectPtr<UClass> Before;
};
}
