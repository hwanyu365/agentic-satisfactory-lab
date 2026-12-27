#pragma once

#include "RailPlan.h"

namespace FactoryArchitect
{
constexpr double SignalMeters = 11.1;

struct SignalBounds
{
	// 신호가 서는 칸 경계의 번호. 0 은 이은 자리다.
	std::vector<std::size_t> At;
	bool Blocked = false;
};

SignalBounds PlaceSignals(const RoadLayout& layout, std::size_t design, std::int32_t spacingTiles, std::optional<double> sinceSignal);

// tracks 는 bounds 에서 나눈 두 선로다.
std::vector<SignalPost> SignalPosts(const RoadLayout& layout, const std::vector<RailTrack>& tracks, const std::vector<std::size_t>& bounds);
}
