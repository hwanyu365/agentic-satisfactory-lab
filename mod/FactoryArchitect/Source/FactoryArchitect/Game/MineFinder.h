#pragma once

#include "../Core/LinkShare.h"
#include "FactorySpawner.h"

class AFGResourceNode;
class UFGFactoryConnectionComponent;

namespace ArchitectGame
{
struct FMineInlet
{
	TWeakObjectPtr<UFGFactoryConnectionComponent> Port;
	FactoryArchitect::LinkTarget Target;
};

struct FLinkOutlet
{
	TWeakObjectPtr<UFGFactoryConnectionComponent> Port;
	FactoryArchitect::LinkOutlet From;
	// 시선에서 떨어진 거리.
	double Away = 0.0;
};

// 출구 하나에서 나오는 고체.
struct FOutletFlow
{
	TArray<TSubclassOf<UFGItemDescriptor>> Items;
	double PerMinute = 0.0;
	// 무엇을 내보낼지 알 수 없는 건물이 닿는다.
	bool bUnknown = false;
};

struct FInletUse
{
	// 닿는 기계 가운데 이 원료를 쓰지 않는 것이 있다.
	bool bRefuses = false;
	// 닿는 기계의 다른 투입구로 같은 원료가 이미 들어온다.
	bool bFed = false;
	// 닿는 기계가 없으면 비어 있다.
	std::optional<double> PerMinute;
	std::vector<const void*> Machines;
	// 처음 닿은 기계의 투입구.
	FName Slot;
};

struct FBeltPole
{
	FTransform Transform;
	double Height = 0.0;
};

struct FMineLink
{
	// 광맥이나 출구 가운데 하나만 있다.
	TWeakObjectPtr<AFGResourceNode> Node;
	TWeakObjectPtr<UFGFactoryConnectionComponent> Outlet;
	// Share 의 입구 번호 순서다. 첫째가 바라본 입구다.
	TArray<TWeakObjectPtr<UFGFactoryConnectionComponent>> Inlets;
	FactoryArchitect::LinkRoute Route;
	FactoryArchitect::LinkShare Share;
	FactoryArchitect::LinkGrades Grades;
	TArray<FBeltPole> Poles;
};

// 채굴기로 캐는 광맥 가운데 가장 가까운 것. 이미 쓰는 것도 낸다.
AFGResourceNode* NodeNear(UWorld& World, const FVector& Near, double Radius);

// 벨트를 이을 수 있는 자리 가운데 시선에 가장 가까운 것.
TOptional<FMineInlet> InletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius);

// 이어지지 않은 출구 가운데 시선에 가장 가까운 것.
TOptional<FLinkOutlet> OutletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius);

FLinkOutlet OutletAt(UFGFactoryConnectionComponent& Port);

FOutletFlow FlowOf(const UFGFactoryConnectionComponent& Outlet);

// Chosen 과 한 벽에 나란히 있는 비어 있는 입구. Chosen 은 빼고 낸다.
TArray<FMineInlet> InletsBeside(UWorld& World, const FMineInlet& Chosen);

FInletUse UseOf(const UFGFactoryConnectionComponent& Inlet, TSubclassOf<UFGItemDescriptor> Raw);

// 로컬 X 는 벨트가 나아가는 방향이고 단위는 cm 다.
struct FBeltBox
{
	FTransform Site;
	FBox Local;
	// 이으려는 건물. 닿아도 막는 것으로 보지 않는다.
	const AActor* Joined = nullptr;
};

FTransform MinerTransform(const AFGResourceNode& Node, const FactoryArchitect::LinkRoute& Route);
FBox MinerBox();
// 길을 따라 놓는 것. Source 와 Target 은 양 끝에 닿는 건물이고 없으면 비운다.
TArray<FBeltBox> RouteBoxes(const FactoryArchitect::LinkRoute& Route, const AActor* Source, const AActor* Target);
// 광맥이나 출구에서 오는 벨트. 채굴기는 뺀다.
TArray<FBeltBox> TrunkBoxes(const FMineLink& Link);
TArray<FBeltBox> ShareBoxes(const FMineLink& Link);

// 로컬 X 가 공장 쪽이다.
FRotator FacingOf(const FactoryArchitect::LinkShare& Share);

FVector PointOn(const FactoryArchitect::LinkBelt& Belt, double Share);

FBuildOutcome LinkMine(UWorld& World, const FGameParts& Game, const FMineLink& Link);
}
