#pragma once

#include "GenericPlatform/GenericApplication.h"
#include "Ui/ArchitectMenu.h"

// 창에 초점이 없어도 시험이 조작을 넣는 자리.
namespace PlayInput
{
FModifierKeysState& Keys();
ArchitectUi::FMenuActions& Actions();
bool& OtherGameVersion();
}
