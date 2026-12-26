#pragma once

#include "FactoryPlan.h"

#include <string>
#include <string_view>

namespace FactoryArchitect
{
std::string WriteChoice(const Request& request);
// 읽을 수 없는 값은 fallback 의 값으로 둔다.
Request ReadChoice(std::string_view text, const Request& fallback);
}
