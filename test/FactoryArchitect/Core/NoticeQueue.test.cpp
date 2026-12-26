#include "BuildingDesign.h"
#include "NoticeQueue.h"
#include "TestRunner.h"

#include <set>
#include <string>
#include <tuple>

using namespace FactoryArchitect;
using TestRunner::Near;

TEST_CASE("TC#80 보이는 자리가 차면 다음 알림은 기다린다")
{
	NoticeQueue queue;
	queue.Push(NoticeKind::Warning, L"하나", L"", 0.0);
	queue.Push(NoticeKind::Success, L"둘", L"", 1.0);
	queue.Push(NoticeKind::Error, L"셋", L"", 1.0);
	queue.Push(NoticeKind::Warning, L"넷", L"", 2.0);
	CHECK(queue.Visible().size() == 3);
	CHECK(queue.Visible().front().Title == L"하나");

	const double firstLeaves = SecondsFor(NoticeKind::Warning);
	queue.Advance(firstLeaves - 0.1);
	CHECK(queue.Visible().size() == 3 && queue.Visible().front().Title == L"하나");
	queue.Advance(firstLeaves + 0.1);
	CHECK(queue.Visible().size() == 3);
	CHECK(queue.Visible().front().Title == L"둘" && queue.Visible().back().Title == L"넷");

	std::set<unsigned> ids;
	for (const FactoryArchitect::Notice& notice : queue.Visible())
	{
		ids.insert(notice.Id);
	}
	CHECK(ids.size() == 3);

	queue.Advance(firstLeaves + 0.1 + SecondsFor(NoticeKind::Warning) - 0.1);
	CHECK(queue.Visible().back().Title == L"넷" || queue.Visible().front().Title == L"넷");
	queue.Advance(1000.0);
	CHECK(queue.Visible().empty());
}

TEST_CASE("TC#81 같은 알림은 쌓이지 않는다")
{
	NoticeQueue queue;
	queue.Push(NoticeKind::Warning, L"가", L"내용", 0.0);
	const unsigned id = queue.Visible().front().Id;
	queue.Push(NoticeKind::Warning, L"가", L"내용", 3.0);
	CHECK(queue.Visible().size() == 1 && queue.Visible().front().Id == id);
	queue.Advance(SecondsFor(NoticeKind::Warning) + 1.0);
	CHECK(queue.Visible().size() == 1);
	CHECK(Near(Presence(queue.Visible().front(), 3.0), 1.0));
	queue.Advance(SecondsFor(NoticeKind::Warning) + 3.1);
	CHECK(queue.Visible().empty());

	queue.Push(NoticeKind::Warning, L"가", L"내용", 100.0);
	queue.Push(NoticeKind::Warning, L"가", L"다른 내용", 100.0);
	queue.Push(NoticeKind::Error, L"가", L"내용", 100.0);
	CHECK(queue.Visible().size() == 3);
	queue.Push(NoticeKind::Success, L"기다림", L"", 100.0);
	queue.Push(NoticeKind::Success, L"기다림", L"", 100.0);
	queue.Advance(100.0 + SecondsFor(NoticeKind::Warning) + 0.1);
	CHECK(queue.Visible().size() == 2);
}

TEST_CASE("TC#82 종류별 시간과 나타나는 정도")
{
	CHECK(SecondsFor(NoticeKind::Error) > SecondsFor(NoticeKind::Success));
	CHECK(SecondsFor(NoticeKind::Success) > SecondsFor(NoticeKind::Warning));

	NoticeQueue queue;
	queue.Push(NoticeKind::Success, L"가", L"", 10.0);
	const FactoryArchitect::Notice notice = queue.Visible().front();
	const double end = 10.0 + SecondsFor(NoticeKind::Success);
	CHECK(Near(Presence(notice, 10.0), 0.0));
	CHECK(Presence(notice, 10.05) > 0.0 && Presence(notice, 10.05) < 1.0);
	CHECK(Near(Presence(notice, (10.0 + end) / 2.0), 1.0));
	CHECK(Presence(notice, end - 0.05) > 0.0 && Presence(notice, end - 0.05) < 1.0);
	CHECK(Near(Presence(notice, end), 0.0) && Near(Presence(notice, end + 5.0), 0.0));
	CHECK(Near(Remaining(notice, 10.0), 1.0) && Near(Remaining(notice, (10.0 + end) / 2.0), 0.5) && Near(Remaining(notice, end + 5.0), 0.0));
}

TEST_CASE("TC#83 스타일마다 그림 색이 다르다")
{
	std::set<std::tuple<unsigned, unsigned, unsigned>> looks;
	for (const StyleDefinition& style : Styles())
	{
		CHECK(style.Colors.Wall != style.Colors.Roof && style.Colors.Window != style.Colors.Roof);
		CHECK(looks.insert({style.Colors.Wall, style.Colors.Window, style.Colors.Roof}).second);
	}
}

int main(int argc, char** argv)
{
	return TestRunner::Main(argc, argv);
}
