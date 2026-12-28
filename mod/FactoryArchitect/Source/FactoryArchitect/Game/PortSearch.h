#pragma once

#include "Buildables/FGBuildable.h"
#include "CoreMinimal.h"
#include "EngineUtils.h"

namespace ArchitectGame
{
// 건물의 위치에서 연결구까지의 거리보다 넉넉하다.
constexpr double FarthestPort = 3000.0;

template <typename TPort>
struct TNearPort
{
	TPort* Port = nullptr;
	// 시선에서 떨어진 거리.
	double Away = MAX_dbl;
};

// 수평의 연결구 가운데 시선에 가장 가까운 것. bJoined 면 이어진 것에서, 아니면 이어지지 않은 것에서 찾는다.
template <typename TPort>
TNearPort<TPort> PortNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, TFunctionRef<bool(const TPort&)> Suits, bool bJoined = false)
{
	// 연결구는 바라본 바닥보다 위에 있어 시선이 닿은 곳보다 조금 뒤일 수 있다.
	constexpr double Past = 200.0;
	constexpr double Level = 0.2;
	const FVector Far = Aim + (Aim - Eye).GetSafeNormal() * Past;
	TNearPort<TPort> Best;
	for (TActorIterator<AFGBuildable> One(&World); One; ++One)
	{
		if (FMath::PointDistToSegment(One->GetActorLocation(), Eye, Far) > FarthestPort || One->IsActorBeingDestroyed())
		{
			continue;
		}
		for (TPort* Port : TInlineComponentArray<TPort*>(*One))
		{
			const FVector At = Port->GetConnectorLocation();
			const double Away = FVector::Dist(At, Aim) > Radius * 2.0 ? MAX_dbl : FMath::PointDistToSegment(At, Eye, Far);
			if (Away <= Radius && Away <= Best.Away && Port->IsConnected() == bJoined && FMath::Abs(Port->GetConnectorNormal().Z) <= Level && Suits(*Port))
			{
				Best = {Port, Away};
			}
		}
	}
	return Best;
}
}
