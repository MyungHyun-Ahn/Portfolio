#pragma once

#include "Widgets/SCompoundWidget.h"

class SRevivePanel final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRevivePanel) {}
		SLATE_EVENT(FOnClicked, OnHere)
		SLATE_EVENT(FOnClicked, OnTown)
	SLATE_END_ARGS()

	void Construct(const FArguments& args);
	void Update(uint32 townSeconds, uint32 autoSeconds, bool isPending);

private:
	FText getTitle() const;
	FText getStatus() const;
	FText getHereText() const;
	FText getTownText() const;

private:
	TSharedPtr<class SButton> m_spHere;
	TSharedPtr<class SButton> m_spTown;
	uint32 m_townSeconds = 0;
	uint32 m_autoSeconds = 0;
	bool m_isPending = false;
};
