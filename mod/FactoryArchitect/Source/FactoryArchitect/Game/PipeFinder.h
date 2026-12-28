#pragma once

#include "../Core/PipeLink.h"
#include "MineFinder.h"

class UFGPipeConnectionComponent;

namespace ArchitectGame
{
struct FPipeLink
{
	TWeakObjectPtr<UFGPipeConnectionComponent> Outlet;
	TWeakObjectPtr<UFGPipeConnectionComponent> Inlet;
	FactoryArchitect::LinkRoute Route;
	TArray<FBeltPole> Poles;
};

struct FPipeNear
{
	TWeakObjectPtr<UFGPipeConnectionComponent> Port;
	// 시선에서 떨어진 거리.
	double Away = 0.0;
};

// 연결구 하나에서 이어진 파이프를 모두 따라가 닿는 것.
struct FPipeSide
{
	TArray<const UFGPipeConnectionComponent*> Makers;
	TArray<const UFGPipeConnectionComponent*> Takers;
	TSet<const UFGPipeConnectionComponent*> Ends;
	// 파이프에 들어 있는 유체. 없으면 비어 있다.
	TSubclassOf<UFGItemDescriptor> Held;
	std::vector<FactoryArchitect::PipeSource> Sources;
	// 펌프를 지나지 않고 닿는 소비 자리 가운데 가장 높은 곳(m).
	double Top = 0.0;
};

struct FPipeSupply
{
	TArray<TSubclassOf<UFGItemDescriptor>> Items;
	// 이미 이어진 기계가 쓰는 양을 뺀다(m³).
	double PerMinute = 0.0;
	// 무엇을 내보낼지 알 수 없는 건물이 닿는다.
	bool bUnknown = false;
};

struct FPipeNeed
{
	bool bRefuses = false;
	// 쓰는 양을 아는 기계가 없으면 비어 있다. 이미 들어오는 양을 뺀다(m³).
	std::optional<double> PerMinute;
};

// 유체가 나올 수 있는 자리.
TOptional<FPipeNear> PipeOutletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius);

// 유체가 들어갈 수 있는 자리.
TOptional<FPipeNear> PipeInletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, const UFGPipeConnectionComponent& Outlet);

// Lift 는 기계가 액체를 밀어 올리는 높이다(m).
FPipeSide SideOf(const UFGPipeConnectionComponent& Start, double Lift);

FPipeSupply SupplyOf(const FPipeSide& Side);

FPipeNeed NeedOf(const FPipeSide& Side, TSubclassOf<UFGItemDescriptor> Item);

FactoryArchitect::LinkOutlet OutletOf(const UFGPipeConnectionComponent& Port);
FactoryArchitect::LinkTarget TargetOf(const UFGPipeConnectionComponent& Port);

TArray<FBeltBox> PipeBoxes(const FPipeLink& Link);

FBuildOutcome LinkPipe(UWorld& World, const FGameParts& Game, const FPipeLink& Link);
}
