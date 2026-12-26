#pragma once

#include "RoadPlan.h"

namespace FactoryArchitect
{
struct RailRequest
{
	bool Double = false;
	bool Asphalt = false;
};

// 선로를 까는 노반은 도로와 같은 토대와 경사로다.
RoadRequest BedOf(const RailRequest& request);

// 양 끝, 굽이, 굽이의 앞뒤 칸은 평평하다.
std::vector<RoadSlice> RailSlices(double forward, double right, std::int32_t widthTiles);

// 같은 선로의 토막은 진행 순서로 이어진다. 굽이 바깥쪽 선로가 더 길어 토막 수는 선로마다 다를 수 있다.
std::vector<RailTrack> RailTracks(const RoadLayout& layout);

std::variant<Plan, Locked> MakeRail(const RoadLayout& layout, const RailRequest& request, const Catalog& catalog);
}
