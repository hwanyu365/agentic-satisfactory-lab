#pragma once

#include "MineLink.h"

#include <cstddef>
#include <limits>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace FactoryArchitect
{
// 끼우는 분배기나 병합기의 가운데에서 벨트의 끝까지. 벨트의 끝에는 받침대가 선다.
constexpr double SpliceMargin = 3.0;
constexpr double SpliceSpacing = 2.0;
// 연결구는 평평하다 → 기울면 벨트의 끝과 어긋나 보인다.
constexpr double MaxSpliceSlope = 0.15;
// 끼우는 자리에서 비워 내는 벨트의 길이.
constexpr double SpliceGap = 2.0;

// 길이 meters 인 벨트에서 끼울 수 있는 가운데 자리. 벨트의 시작에서 잰 거리다.
std::vector<double> SpliceOffsets(double meters);

// line 은 끼울 자리와 벨트가 나아가는 방향이다. side 가 양수면 나아가는 쪽에서 볼 때 왼쪽이다.
LinkOutlet SideOutlet(const LinkOutlet& line, double side);
LinkTarget SideInlet(const LinkOutlet& line, double side);

// 광맥의 자리이거나 벨트가 나오는 자리.
using LinkSource = std::variant<Vector, LinkOutlet>;

// 길이 나오는 짝을 짧은 순서로 most 개까지 낸다. 짝은 from 과 to 의 번호다.
std::vector<std::pair<std::size_t, std::size_t>> RankSplices(const std::vector<LinkSource>& from, const std::vector<LinkTarget>& to, std::size_t most);

struct SpliceLoad
{
	// 출구 쪽에서 만드는 양과, 이미 이어진 곳이 쓰는 양.
	double Made = 0.0;
	double Used = 0.0;
	// 입구로 이미 들어오는 양.
	double Had = 0.0;
	// 알 수 없으면 비어 있다.
	std::optional<double> Need;
	// 이미 놓인 벨트가 나르는 한도.
	double FromRate = std::numeric_limits<double>::infinity();
	double IntoRate = std::numeric_limits<double>::infinity();
};

struct SpliceFlow
{
	// 새 벨트가 나를 양.
	double PerMinute = 0.0;
	// 이미 이어진 곳까지 모두 채울 때 모자라는 양.
	double Missing = 0.0;
	// 모자라는 것이 이미 놓인 벨트의 한도 때문이다.
	bool IsFromSlow = false;
	bool IsIntoSlow = false;
};

SpliceFlow FlowThrough(const SpliceLoad& load);

// 벨트를 둘로 나눌 때 더 드는 재료의 단위. 줄어들면 0 이다.
std::int32_t SpliceUnits(double meters, double offset, double metersPerCost);
}
