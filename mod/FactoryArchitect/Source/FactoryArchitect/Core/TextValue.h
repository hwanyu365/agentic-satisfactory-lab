#pragma once

#include <charconv>
#include <cstddef>
#include <optional>
#include <string_view>
#include <system_error>

namespace FactoryArchitect
{
// 글 전체가 값 하나가 아니면 비어 있다.
template <typename Number>
std::optional<Number> NumberIn(std::string_view text)
{
	Number value{};
	const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
	return error == std::errc() && end == text.data() + text.size() ? std::optional<Number>(value) : std::nullopt;
}

inline std::optional<std::size_t> IndexIn(std::string_view text, std::size_t count)
{
	const std::optional<std::size_t> index = NumberIn<std::size_t>(text);
	return index && *index < count ? index : std::nullopt;
}

// 구분하는 글자 앞까지 떼어 낸다.
inline std::string_view TakeUntil(std::string_view& text, char separator)
{
	const std::size_t end = text.find(separator);
	const std::string_view taken = text.substr(0, end);
	text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
	return taken;
}
}
