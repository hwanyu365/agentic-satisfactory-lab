#pragma once

#include "RawSupply.h"

#include <functional>

namespace FactoryArchitect
{
// 게임의 벨트가 허용하는 한도.
constexpr double MaxBeltMeters = 56.0;
constexpr double MinBendMeters = 1.99;
constexpr double MaxBeltSlope = 0.7;

// 채굴기의 가운데에서 출구까지의 거리와 출구의 높이.
constexpr double MinerPortMeters = 8.0;
constexpr double MinerPortHeight = 1.0;
constexpr double MaxLinkMeters = 480.0;
// 벨트와 땅 사이의 가장 좁은 틈.
constexpr double BeltClearance = 0.5;
// 굽이의 양 끝에서 꺾이는 점까지, 그리고 굽이를 지나 입구까지.
constexpr double BendMeters = 4.0;
constexpr double RunInMeters = 2.0;
constexpr double ShortestStraight = 1.0;
// 벨트 위로 넘어갈 때 두 벨트의 높이 차이와, 옆으로 벗어났다고 보는 거리.
constexpr double CrossingRise = 2.0;
constexpr double CrossingBeside = 1.9;

struct LinkTarget
{
	Vector At;
	// 벨트가 들어가는 수평 방향. 길이가 1 이다.
	double IntoX = 0.0;
	double IntoY = 0.0;
};

// 벨트가 나오는 자리. 방향은 수평이고 길이가 1 이다.
struct LinkOutlet
{
	Vector At;
	double OutX = 0.0;
	double OutY = 0.0;
};

enum class LinkProblem
{
	Behind,
	TooClose,
	TooFar
};

struct LinkRoute
{
	// 벨트가 나오는 방향.
	double OutX = 0.0;
	double OutY = 0.0;
	double IntoX = 0.0;
	double IntoY = 0.0;
	// 벨트와 벨트가 만나는 자리. 첫째는 출구, 마지막은 입구다.
	std::vector<Vector> Joints;
	// 이 이음매에서 다음 이음매까지가 굽이다.
	std::size_t Bend = 0;
	// 출구를 돌릴 수 없으면 출구 앞에서 한 번 더 굽는다.
	std::optional<std::size_t> FirstBend;

	bool IsBend(std::size_t belt) const { return belt == Bend || belt == FirstBend; }
};

// 땅의 높이를 잴 자리.
struct LinkSpot
{
	std::size_t Belt = 0;
	// 벨트의 시작에서 0, 끝에서 1.
	double Along = 0.0;
	double X = 0.0;
	double Y = 0.0;
};

struct LinkBelt
{
	Vector From;
	Vector To;
	Vector Leave;
	Vector Arrive;
	double Meters = 0.0;
};

// start 에서 out 쪽으로 곧게 나가 corner 에서 한 번 굽어 end 로 들어간다.
LinkRoute BentRoute(const Vector& start, double outX, double outY, const Vector& corner, const LinkTarget& end);

std::variant<LinkRoute, LinkProblem> RouteLink(const Vector& node, const LinkTarget& target);

std::variant<LinkRoute, LinkProblem> RouteLink(const LinkOutlet& outlet, const LinkTarget& target);

std::vector<LinkSpot> SpotsOf(const LinkRoute& route);

// ground 는 SpotsOf 의 자리마다 땅의 높이다. 기울기 한도로 땅을 넘을 수 없으면 거짓이고 route 를 바꾸지 않는다.
bool RaiseLink(LinkRoute& route, const std::vector<double>& ground);

// 자리의 땅 높이. 땅이 없으면 비어 있다.
using LandAt = std::function<std::optional<double>(const LinkSpot&)>;

// hurdles 는 이미 놓인 벨트나 파이프를 따라 촘촘히 잰 자리다. 부딪히는 것만 넘고, 넘을 수 없으면 거짓이고 route 를 바꾸지 않는다.
bool RaiseOver(LinkRoute& route, const LandAt& ground, const std::vector<Vector>& hurdles);

std::vector<LinkBelt> BeltsOf(const LinkRoute& route);

std::vector<ItemAmount> BeltCost(const LinkRoute& route, std::size_t grade, std::int32_t poles, const Catalog& catalog);

// 채굴기까지 센다.
std::vector<ItemAmount> LinkCost(const LinkRoute& route, const LinkGrades& grades, std::int32_t poles, const Catalog& catalog);
}
