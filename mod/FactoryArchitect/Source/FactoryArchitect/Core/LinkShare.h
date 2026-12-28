#pragma once

#include "MineLink.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace FactoryArchitect
{
constexpr std::size_t MaxShared = 8;
// 낮은 배선의 벨트에 실린 물건 위로 지나는 높이.
constexpr double ShareRise = 4.0;
constexpr double SplitterSpacing = 4.0;
// 분배기의 가운데에서 연결구까지.
constexpr double SplitterPort = 1.0;

struct ShareInlet
{
	// 고른 입구에서 옆으로 떨어진 거리.
	double Away = 0.0;
	std::optional<double> PerMinute;
	std::vector<const void*> Machines;
};

// 첫째가 고른 입구다. 이을 입구의 번호를 가까운 순서로 낸다.
std::vector<std::size_t> ChooseShared(const std::vector<ShareInlet>& inlets, double most);

struct ShareTarget
{
	LinkTarget At;
	double PerMinute = 0.0;
};

struct ShareBranch
{
	// ShareInlets 에 준 입구의 번호.
	std::size_t Inlet = 0;
	// 입구가 하나면 분배기와 갈라진 길이 없다.
	std::optional<Vector> Splitter;
	LinkRoute Route;
	// 승강기의 위쪽 끝.
	std::optional<Vector> Lift;
	Vector End;
	std::size_t Grade = 0;
	// 다음 분배기로 가는 벨트의 등급.
	std::size_t Onward = 0;
};

struct LinkShare
{
	// 광맥에서 온 벨트가 닿는 자리.
	LinkTarget Entry;
	double Rise = 0.0;
	// 광맥에 가까운 분배기부터.
	std::vector<ShareBranch> Branches;
};

struct ShareBelt
{
	LinkBelt Belt;
	std::size_t Grade = 0;
	// 입구에 닿는 벨트면 그 입구의 번호.
	std::optional<std::size_t> Inlet;
};

// side 가 양수면 공장을 볼 때 왼쪽 옆에 분배기를 놓는다. targets 는 한 벽에 나란히 있다.
LinkShare ShareInlets(const std::vector<ShareTarget>& targets, double side, double rise, const Catalog& catalog);

// 입구로 들어가는 방향으로 meters 만큼 옮긴 자리.
Vector Moved(const Vector& from, const LinkTarget& way, double meters);

LinkBelt StraightBelt(const Vector& from, const Vector& to);

// 광맥에서 오는 벨트는 뺀다.
std::vector<ShareBelt> BeltsOf(const LinkShare& share);

std::vector<ItemAmount> ShareCost(const LinkShare& share, const Catalog& catalog);
}
