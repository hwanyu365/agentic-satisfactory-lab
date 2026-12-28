#include "WireFinder.h"

#include "Buildables/FGBuildablePowerPole.h"
#include "EngineUtils.h"
#include "FGPowerCircuit.h"
#include "FGPowerConnectionComponent.h"
#include "FGPowerInfoComponent.h"

using namespace FactoryArchitect;

namespace ArchitectGame
{
TOptional<FSocketNear> SocketNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, const UFGPowerConnectionComponent* Except)
{
	// 전봇대는 바라본 바닥보다 앞에 있을 수 있고, 기계는 겉면이 시선을 막는다.
	constexpr double PastPole = 200.0;
	constexpr double PastMachine = 800.0;
	constexpr double FarthestSocket = 3000.0;
	const FVector Ahead = (Aim - Eye).GetSafeNormal();
	TOptional<FSocketNear> Best;
	double Least = MAX_dbl;
	for (TActorIterator<AFGBuildable> One(&World); One; ++One)
	{
		const FVector Foot = One->GetActorLocation();
		if (FVector::Dist(Foot, Aim) > FarthestSocket || One->IsActorBeingDestroyed())
		{
			continue;
		}
		const bool bPole = One->IsA<AFGBuildablePowerPole>();
		const double Past = bPole ? PastPole : PastMachine;
		const FVector Far = Aim + Ahead * Past;
		for (UFGPowerConnectionComponent* Port : TInlineComponentArray<UFGPowerConnectionComponent*>(*One))
		{
			// 선을 거는 자리가 따로 있는 연결구는 송전탑끼리만 잇는다.
			if (Port == Except || Port->IsHidden() || Port->GetMaxNumConnections() < 1 || !Port->GetWireConnectionLocations().IsEmpty() || (!bPole && Port->GetNumFreeConnections() < 1))
			{
				continue;
			}
			const FVector Top = Port->GetComponentLocation();
			FVector OnSight;
			FVector OnPole;
			FMath::SegmentDistToSegmentSafe(Eye, Far, Foot, Top, OnSight, OnPole);
			const double Away = FVector::Dist(OnSight, OnPole);
			// 한 건물의 연결구들은 밑동이 같다 → 바라본 곳에 가까운 쪽을 고른다.
			const double Order = Away + FVector::Dist(Top, Aim) * 0.01;
			if (Away <= Radius && FMath::PointDistToSegment(Aim, Foot, Top) <= Radius + Past && Order < Least)
			{
				Least = Order;
				Best = FSocketNear{Port, Away, bPole};
			}
		}
	}
	return Best;
}

PowerLoad LoadOf(const UFGPowerConnectionComponent& Port)
{
	if (const UFGPowerCircuit* Circuit = Port.GetPowerCircuit())
	{
		return {Circuit->GetPowerProductionCapacity(), Circuit->GetMaximumPowerConsumption()};
	}
	const UFGPowerInfoComponent* Info = Port.GetPowerInfo();
	return Info != nullptr ? PowerLoad{Info->GetBaseProduction() + Info->GetDynamicProductionCapacity(), Info->GetMaximumTargetConsumption()} : PowerLoad();
}

bool IsTripped(const UFGPowerConnectionComponent& Port)
{
	UFGPowerCircuit* Circuit = Port.GetPowerCircuit();
	return Circuit != nullptr && Circuit->IsFuseTriggered();
}

bool OnSameGrid(const UFGPowerConnectionComponent& One, const UFGPowerConnectionComponent& Other) { return One.GetCircuitID() != INDEX_NONE && One.GetCircuitID() == Other.GetCircuitID(); }
}
