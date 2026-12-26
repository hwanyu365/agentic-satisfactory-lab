#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace FactoryArchitect
{
enum class NoticeKind
{
	Success,
	Warning,
	Error
};

struct Notice
{
	std::uint32_t Id = 0;
	NoticeKind Kind = NoticeKind::Success;
	std::wstring Title;
	std::wstring Body;
	double ShownAt = 0.0;
};

constexpr std::size_t MaxVisibleNotices = 3;

double SecondsFor(NoticeKind kind);

// 나타나고 사라지는 정도. 0 이면 보이지 않는다.
double Presence(const Notice& notice, double now);

// 남은 시간의 비율.
double Remaining(const Notice& notice, double now);

class NoticeQueue
{
public:
	void Push(NoticeKind kind, const std::wstring& title, const std::wstring& body, double now);
	void Advance(double now);
	const std::vector<Notice>& Visible() const { return mVisible; }

private:
	std::vector<Notice> mVisible;
	std::deque<Notice> mWaiting;
	std::uint32_t mNextId = 1;
};
}
