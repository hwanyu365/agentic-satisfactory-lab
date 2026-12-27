#pragma once

#include "../Core/MineLink.h"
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

struct FInletUse
{
	// 닿는 기계 가운데 이 원료를 쓰지 않는 것이 있다.
	bool bRefuses = false;
	// 닿는 기계의 다른 투입구로 같은 원료가 이미 들어온다.
	bool bFed = false;
	// 닿는 기계가 없으면 비어 있다.
	std::optional<double> PerMinute;
};

struct FBeltPole
{
	FTransform Transform;
	double Height = 0.0;
};

struct FMineLink
{
	TWeakObjectPtr<AFGResourceNode> Node;
	TWeakObjectPtr<UFGFactoryConnectionComponent> Inlet;
	FactoryArchitect::LinkRoute Route;
	FactoryArchitect::LinkGrades Grades;
	TArray<FBeltPole> Poles;
};

// 채굴기로 캐는 광맥 가운데 가장 가까운 것. 이미 쓰는 것도 낸다.
AFGResourceNode* NodeNear(UWorld& World, const FVector& Near, double Radius);

// 벨트를 이을 수 있는 자리 가운데 시선에 가장 가까운 것.
TOptional<FMineInlet> InletNear(UWorld& World, const FVector& Eye, const FVector& Aim, double Radius);

FInletUse UseOf(const UFGFactoryConnectionComponent& Inlet, TSubclassOf<UFGItemDescriptor> Raw);

// 로컬 X 는 벨트가 나아가는 방향이고 단위는 cm 다.
struct FBeltBox
{
	FTransform Site;
	FBox Local;
	bool bAtInlet = false;
};

FTransform MinerTransform(const AFGResourceNode& Node, const FactoryArchitect::LinkRoute& Route);
FBox MinerBox();
TArray<FBeltBox> BoxesOf(const FactoryArchitect::LinkRoute& Route);

FVector PointOn(const FactoryArchitect::LinkBelt& Belt, double Share);

FBuildOutcome LinkMine(UWorld& World, const FGameParts& Game, const FMineLink& Link);
}
