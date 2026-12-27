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

// 가지에서는 굽이를 지난 첫 곧은 자리부터 세운다. 그런 자리가 없으면 비어 있다.
SignalBounds PlaceForkSignals(const RoadLayout& layout, std::int32_t spacingTiles);

// tracks 는 bounds 에서 나눈 두 선로다.
std::vector<SignalPost> SignalPosts(const RoadLayout& layout, const std::vector<RailTrack>& tracks, const std::vector<std::size_t>& bounds);

// posts 는 가지의 신호이고 앞의 둘이 분기에 가장 가깝다. 들어오는 쪽을 경로 신호로 바꾸고 본선의 네 신호를 더한다.
void EncloseFork(const RoadLayout& layout, std::vector<SignalPost>& posts);
}
