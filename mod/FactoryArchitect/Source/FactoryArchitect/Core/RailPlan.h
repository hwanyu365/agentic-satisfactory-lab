#pragma once

#include "RoadPlan.h"

#include <optional>

namespace FactoryArchitect
{
struct RailRequest
{
	bool Double = false;
	bool Asphalt = false;
	std::size_t Design = 0;
	// 복선에만 쓴다. 0 이면 신호를 세우지 않는다.
	std::int32_t SignalTiles = 0;
};

// 선로를 까는 노반은 도로와 같은 토대와 경사로다.
RoadRequest BedOf(const RailRequest& request);

// 양 끝, 굽이, 굽이의 앞뒤 칸은 평평하다.
std::vector<RoadSlice> RailSlices(double forward, double right, std::int32_t widthTiles);

// ground 는 땅의 높이고 이은 선로 끝의 노반이 0 이다. 첫 오르막까지는 노반이 땅에 조금 묻혀도 높이를 맞춘다.
std::vector<double> GroundFromRail(const std::vector<RoadSlice>& slices, std::vector<double> ground);

// 같은 선로의 토막은 진행 순서로 이어진다. 굽이 바깥쪽 선로가 더 길어 토막 수는 선로마다 다를 수 있다.
// cuts 는 토막을 나눌 칸 경계의 번호다.
std::vector<RailTrack> RailTracks(const RoadLayout& layout, const std::vector<std::size_t>& cuts = {});

// sinceSignal 은 이을 선로의 끝에서 처음 만나는 신호까지의 거리다. 이을 선로가 없으면 비운다.
std::variant<Plan, Locked> MakeRail(const RoadLayout& layout, const RailRequest& request, const Catalog& catalog, std::optional<double> sinceSignal = {});
}
