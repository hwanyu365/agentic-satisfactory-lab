#pragma once

#include "../Core/WireLink.h"
#include "FactorySpawner.h"

class UFGPowerConnectionComponent;

namespace ArchitectGame
{
// 시선이 전봇대에서 이만큼 벗어나도 고른다.
constexpr double SocketReach = 120.0;

struct FWireLink
{
	TWeakObjectPtr<UFGPowerConnectionComponent> From;
	TWeakObjectPtr<UFGPowerConnectionComponent> To;
	// 세울 전봇대의 밑동(m). From 쪽부터.
	std::vector<FactoryArchitect::Vector> Feet;
};

struct FSocketNear
{
	TWeakObjectPtr<UFGPowerConnectionComponent> Port;
	// 시선에서 떨어진 거리.
	double Away = 0.0;
	bool bPole = false;
};

// 전봇대나, 전력선을 이을 자리가 남은 건물.
TOptional<FSocketNear> SocketNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, const UFGPowerConnectionComponent* Except);

// 이어진 전력망의 것. 전력망이 없으면 그 건물의 것이다.
FactoryArchitect::PowerLoad LoadOf(const UFGPowerConnectionComponent& Port);

bool IsTripped(const UFGPowerConnectionComponent& Port);

bool OnSameGrid(const UFGPowerConnectionComponent& One, const UFGPowerConnectionComponent& Other);

FBuildOutcome LinkWire(UWorld& World, const FGameParts& Game, const FWireLink& Link);
}
