#include "PlayInput.h"

#include "Ui/ArchitectHud.cpp"
#include "Ui/ArchitectMenu.cpp"
#include "Ui/ArchitectMenuRoad.cpp"
#include "Ui/ArchitectShapes.cpp"
#include "Ui/ArchitectTheme.cpp"

namespace PlayInput
{
FModifierKeysState& Keys()
{
	static FModifierKeysState State;
	return State;
}

ArchitectUi::FMenuActions& Actions()
{
	static ArchitectUi::FMenuActions Last;
	return Last;
}

bool& OtherGameVersion()
{
	static bool bOther = false;
	return bOther;
}
}
