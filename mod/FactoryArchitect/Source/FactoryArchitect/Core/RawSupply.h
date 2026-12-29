#pragma once

#include "FactoryPlan.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

namespace FactoryArchitect
{
struct NodeSupply
{
	std::int32_t Nodes = 0;
	// Catalog.Miners 의 자리.
	std::size_t Miner = 0;
	// Plan.BeltGrade 와 같은 번호.
	std::size_t Belt = 0;
};

// 채굴기를 하나도 해제하지 않았으면 비어 있다.
std::optional<NodeSupply> SupplyFrom(double perMinute, double purity, const Catalog& catalog);

struct LinkGrades
{
	// Catalog.Miners 의 번호.
	std::size_t Miner = 0;
	// 0 은 기본 벨트, n 은 FasterBelts 의 n 번째.
	std::size_t Belt = 0;
	double PerMinute = 0.0;
	double Missing = 0.0;
};

// 해제한 벨트 가운데 모자라지 않는 가장 느린 것. LinkGrades.Belt 와 같은 번호다.
std::size_t SlowestBelt(double perMinute, const Catalog& catalog);

// need 가 없으면 광맥에서 나오는 만큼 보낸다. 해제한 채굴기가 없으면 비어 있다.
std::optional<LinkGrades> GradesFor(std::optional<double> need, double purity, const Catalog& catalog);

// 재료를 대는 공장.
struct Feeder
{
	Request Wanted;
	// 해제하지 않아 정할 수 없으면 0 이다.
	std::int32_t Factories = 0;
};

// wanted 의 품목과 레시피, 건물로 perMinute 를 채우는 가장 작은 층과 줄.
Feeder SizedFor(const Request& wanted, double perMinute, const Catalog& catalog);

// 건물과 대체 레시피는 user 의 것을 따른다.
Feeder FeederFor(Product item, double perMinute, const Request& user, const Catalog& catalog);

// 분당 made 개가 나오는 출구에 잇는 벨트. 채굴기는 쓰지 않는다.
LinkGrades GradesFrom(double made, std::optional<double> need, const Catalog& catalog);

enum class DockProblem
{
	// 여러 물건이 실려 있다.
	Mixed,
	// 비어 있고, 입구가 쓰는 것이 여럿이라 정할 수 없다.
	SeveralWanted,
	NothingWanted,
};

// 하역장에서 보낼 물건. held 는 실린 것, wanted 는 입구가 쓰는 것이다.
std::variant<std::size_t, DockProblem> DockItem(const std::vector<std::size_t>& held, const std::vector<std::size_t>& wanted);

// 하역장에서 나가는 벨트. 얼마나 실려 올지 알 수 없어 입구가 쓰는 양에 맞추고, 그것도 모르면 가장 빠른 벨트다.
LinkGrades DockGrades(std::optional<double> need, const Catalog& catalog);
}
