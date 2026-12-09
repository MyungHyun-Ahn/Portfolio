#pragma once
#include "Widgets/SCompoundWidget.h"

class ANearbyMonster;
class SCombatPanel final : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_RetVal_OneParam(float, FSkillReady, uint32);
	SLATE_BEGIN_ARGS(SCombatPanel) {}
		SLATE_ATTRIBUTE(ANearbyMonster*, Target)
		SLATE_ATTRIBUTE(TOptional<float>, CastProgress)
		SLATE_EVENT(FSkillReady, Ready)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
};
