#pragma once

#include "../Core/LinkSplice.h"
#include "../Core/PipeLink.h"
#include "MineFinder.h"

class AFGBuildablePipeline;
class UFGPipeConnectionComponent;

namespace ArchitectGame
{
// 이어진 파이프에 접합부를 끼울 자리. 이미 놓인 접합부의 빈 연결구면 Port 가 있다.
struct FPipeSplice
{
	TWeakObjectPtr<AFGBuildablePipeline> Pipe;
	// 파이프의 시작에서 접합부의 가운데까지(m).
	double Offset = 0.0;
	TWeakObjectPtr<UFGPipeConnectionComponent> Port;
	// 접합부의 가운데와 파이프의 방향. Port 가 있으면 그 연결구의 자리와 바깥 방향이다.
	FactoryArchitect::LinkOutlet Line;
	double Side = 1.0;
	// 수평으로 1 갈 때 오르는 높이. 접합부를 이만큼 기울여도 양옆의 연결구는 수평이다.
	double Slope = 0.0;

	FactoryArchitect::LinkOutlet Outlet() const;
	FactoryArchitect::LinkTarget Inlet() const;
	const AActor* Owner() const;
	// 접합부의 옆 연결구가 하나라 갈라지는 쪽을 보게 놓는다.
	FTransform Site() const;
	// 파이프가 나아가는 방향.
	FVector Along() const;
};

struct FPipeLink
{
	TWeakObjectPtr<UFGPipeConnectionComponent> Outlet;
	TWeakObjectPtr<UFGPipeConnectionComponent> Inlet;
	FactoryArchitect::LinkRoute Route;
	TArray<FBeltPole> Poles;
	// 이어진 출구나 입구면 그 파이프에서 나누거나 모을 자리.
	TOptional<FPipeSplice> Fork;
	TOptional<FPipeSplice> Join;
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
	double Made = 0.0;
	double Used = 0.0;
	// 무엇을 내보낼지 알 수 없는 건물이 닿는다.
	bool bUnknown = false;
	// 닿는 것이 하역장뿐이다. 하역장과 파이프에 든 유체는 Held 다.
	bool bDock = false;
	TArray<TSubclassOf<UFGItemDescriptor>> Held;
};

struct FPipeNeed
{
	bool bRefuses = false;
	// 쓰는 양을 아는 기계가 없으면 비어 있다. 이미 들어오는 양을 뺀다(m³).
	std::optional<double> PerMinute;
};

// 유체가 나올 수 있는 자리.
TOptional<FPipeNear> PipeOutletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, bool bJoined = false);

// 유체가 들어갈 수 있는 자리.
TOptional<FPipeNear> PipeInletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius, const UFGPipeConnectionComponent& Outlet, bool bJoined = false);

// 이어진 연결구에서 접합부를 지나 펌프나 기계까지의 파이프에 끼울 수 있는 자리. 양쪽 옆을 따로 낸다.
TArray<FPipeSplice> PipeSplicesAt(const UFGPipeConnectionComponent& Port);

// Lift 는 기계가 액체를 밀어 올리는 높이다(m).
FPipeSide SideOf(const UFGPipeConnectionComponent& Start, double Lift);

// Docked 는 하역장에서 보내기로 정한 유체다.
FPipeSupply SupplyOf(const FPipeSide& Side, TSubclassOf<UFGItemDescriptor> Docked = nullptr);

FPipeNeed NeedOf(const FPipeSide& Side, TSubclassOf<UFGItemDescriptor> Item);

// 닿는 기계가 모두 받고 아직 모자라는 유체.
TArray<TSubclassOf<UFGItemDescriptor>> WantedAt(const FPipeSide& Side);

FactoryArchitect::LinkOutlet OutletOf(const UFGPipeConnectionComponent& Port);
FactoryArchitect::LinkTarget TargetOf(const UFGPipeConnectionComponent& Port);

TArray<FBeltBox> PipeSpliceBoxes(const FPipeLink& Link);
TArray<FBeltBox> PipeBoxes(const FPipeLink& Link);

FBuildOutcome LinkPipe(UWorld& World, const FGameParts& Game, const FPipeLink& Link);

// 짓다가 나눈 파이프를 다시 하나로 잇는다. 끼운 것을 해체하기 전에 부른다. 잇지 못한 수를 낸다.
int32 RejoinPipes(UWorld& World, const FGameParts& Game, const FBuildOutcome& Outcome);
}
