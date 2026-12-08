#pragma once
#include "Widgets/SCompoundWidget.h"

class ANearbyMonster;
class SCombatPanel final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SCombatPanel) {}
		SLATE_ATTRIBUTE(ANearbyMonster*, Target)
		SLATE_ATTRIBUTE(float, Ready)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
};
