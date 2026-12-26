#include "NoticeQueue.h"

#include <algorithm>

namespace FactoryArchitect
{
namespace
{
constexpr double FadeInSeconds = 0.2;
constexpr double FadeOutSeconds = 0.35;
}

double SecondsFor(NoticeKind kind)
{
	switch (kind)
	{
	case NoticeKind::Error: return 14.0;
	case NoticeKind::Success: return 10.0;
	default: return 6.0;
	}
}

double Presence(const Notice& notice, double now)
{
	const double age = now - notice.ShownAt;
	return std::clamp(std::min(age / FadeInSeconds, (SecondsFor(notice.Kind) - age) / FadeOutSeconds), 0.0, 1.0);
}

double Remaining(const Notice& notice, double now)
{
	return std::clamp(1.0 - (now - notice.ShownAt) / SecondsFor(notice.Kind), 0.0, 1.0);
}

void NoticeQueue::Push(NoticeKind kind, const std::wstring& title, const std::wstring& body, double now)
{
	Advance(now);
	const auto isSame = [&](const Notice& notice) { return notice.Kind == kind && notice.Title == title && notice.Body == body; };
	if (const auto shown = std::find_if(mVisible.begin(), mVisible.end(), isSame); shown != mVisible.end())
	{
		// 이미 나타난 알림이라 다시 서서히 나타나지 않게 한다.
		shown->ShownAt = std::max(shown->ShownAt, now - FadeInSeconds);
		return;
	}
	if (std::none_of(mWaiting.begin(), mWaiting.end(), isSame))
	{
		mWaiting.push_back({mNextId++, kind, title, body, now});
	}
	Advance(now);
}

void NoticeQueue::Advance(double now)
{
	std::erase_if(mVisible, [&](const Notice& notice) { return now - notice.ShownAt >= SecondsFor(notice.Kind); });
	while (mVisible.size() < MaxVisibleNotices && !mWaiting.empty())
	{
		mWaiting.front().ShownAt = now;
		mVisible.push_back(mWaiting.front());
		mWaiting.pop_front();
	}
}
}
