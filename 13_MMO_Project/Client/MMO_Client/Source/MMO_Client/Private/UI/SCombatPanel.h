#pragma once
#include "Widgets/SCompoundWidget.h"

class ANearbyMonster;
class SCombatPanel final : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_RetVal_OneParam(float, FSkillReady, uint32);
	SLATE_BEGIN_ARGS(SCombatPanel) {}
		SLATE_ARGUMENT(TSharedPtr<SWidget>, SelfDamageRows)
		SLATE_ATTRIBUTE(ANearbyMonster*, Target)
		SLATE_ATTRIBUTE(TOptional<float>, CastProgress)
		SLATE_EVENT(FSkillReady, Ready)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	void UpdateSelfHealth(uint32 hp, uint32 maxHp);

private:
	TSharedRef<SWidget> makeSelfHealth();

private:
	TSharedPtr<class SBorder> m_hpPanel;
	TSharedPtr<class SBox> m_hpFill;
	TSharedPtr<class STextBlock> m_hpLabel;
	uint32 m_hp = 0;
	uint32 m_maxHp = 0;
};
