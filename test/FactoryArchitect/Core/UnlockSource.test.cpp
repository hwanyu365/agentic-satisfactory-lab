#include "TestRunner.h"
#include "UnlockSource.h"

using namespace FactoryArchitect;

namespace
{
using Ids = std::vector<std::size_t>;

UnlockEntry Entry(UnlockKind kind, std::int32_t tier, const wchar_t* name, Ids recipes, Ids opens = {}, Ids needs = {})
{
	return {kind, tier, name, std::move(recipes), std::move(opens), std::move(needs), false};
}
}

TEST_CASE("TC#324 레시피를 푸는 항목 가운데 먼저 얻을 수 있는 하나를 고른다")
{
	std::vector<UnlockEntry> entries = {
		Entry(UnlockKind::Shop, 1, L"상품", {0, 1}),
		Entry(UnlockKind::Milestone, 7, L"늦은 단계", {0}),
		Entry(UnlockKind::Milestone, 2, L"이른 단계", {0}),
		Entry(UnlockKind::Milestone, 5, L"숨은 항목을 여는 단계", {}, {4}),
		Entry(UnlockKind::Hidden, 5, L"숨은 항목", {2, 3}),
		Entry(UnlockKind::Research, 3, L"연구", {2}),
		Entry(UnlockKind::Hidden, 0, L"처음부터 있는 항목", {4}),
	};
	CHECK(UnlocksFor(entries, 0) == Ids{2});
	CHECK(UnlocksFor(entries, 1) == Ids{0});
	CHECK(UnlocksFor(entries, 2) == Ids{5});
	CHECK(UnlocksFor(entries, 3) == Ids{3});
	CHECK(UnlocksFor(entries, 4).empty());
	CHECK(UnlocksFor(entries, 9).empty());

	entries[2].Done = true;
	CHECK(UnlocksFor(entries, 0).empty());
	entries[5].Done = true;
	CHECK(UnlocksFor(entries, 2).empty());
	CHECK(UnlocksFor(entries, 3) == Ids{3});

	entries[4].Opens = {4};
	CHECK(UnlocksFor(entries, 3) == Ids{3});
}

TEST_CASE("TC#325 여러 항목을 모두 얻어야 풀리면 아직 얻지 않은 것을 모두 낸다")
{
	std::vector<UnlockEntry> entries = {
		Entry(UnlockKind::Shop, 1, L"강철 자재", {}, {3}),
		Entry(UnlockKind::Shop, 1, L"창문 벽", {1}, {3}),
		Entry(UnlockKind::Shop, 1, L"경사로 벽", {}),
		Entry(UnlockKind::Hidden, 1, L"강철 창문 벽", {0}, {}, {0, 1}),
	};
	CHECK(UnlocksFor(entries, 0) == (Ids{0, 1}));
	entries[0].Done = true;
	CHECK(UnlocksFor(entries, 0) == Ids{1});
	entries[1].Done = true;
	CHECK(UnlocksFor(entries, 0).empty());

	// 마지막에 얻는 것이 풀어 주지 않으면, 풀어 주는 것까지 알린다.
	entries[1].Done = false;
	entries[3].Needs = {0, 2};
	CHECK(UnlocksFor(entries, 0) == (Ids{2, 1}));
	entries[2].Done = true;
	CHECK(UnlocksFor(entries, 0) == Ids{1});
	entries[0].Done = false;
	CHECK(UnlocksFor(entries, 0) == Ids{0});
}

TEST_CASE("TC#326 해제하는 곳을 종류와 단계로 묶어 한 줄로 쓴다")
{
	const std::vector<UnlockEntry> entries = {
		Entry(UnlockKind::Shop, 1, L"창문 벽", {}),
		Entry(UnlockKind::Milestone, 3, L"석탄 동력", {}),
		Entry(UnlockKind::Shop, 1, L"FICSIT 지붕", {}),
		Entry(UnlockKind::Milestone, 1, L"물류", {}),
		Entry(UnlockKind::Hub, 0, L"허브 업그레이드 3", {}),
		Entry(UnlockKind::Research, 3, L"카테리움 주괴", {}),
		Entry(UnlockKind::Drive, 0, L"대체: 철선", {}),
		Entry(UnlockKind::Shop, 1, L"창문 벽", {}),
		Entry(UnlockKind::Milestone, 1, L"기초 건축물", {}),
	};
	CHECK(DescribeUnlocks(entries, {}).empty());
	CHECK(DescribeUnlocks(entries, {3}) == L"마일스톤 1단계: 물류");
	CHECK(DescribeUnlocks(entries, {4}) == L"허브 업그레이드 3");
	CHECK(DescribeUnlocks(entries, {5}) == L"MAM: 카테리움 주괴");
	CHECK(DescribeUnlocks(entries, {6}) == L"하드 드라이브: 대체: 철선");
	CHECK(DescribeUnlocks(entries, {2, 0, 7, 2}) == L"AWESOME 상점: FICSIT 지붕, 창문 벽");
	CHECK(DescribeUnlocks(entries, {0, 1, 3, 4, 8}) == L"허브 업그레이드 3 / 마일스톤 1단계: 물류, 기초 건축물 / 마일스톤 3단계: 석탄 동력 / AWESOME 상점: 창문 벽");
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
