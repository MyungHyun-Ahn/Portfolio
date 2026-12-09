#pragma once

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

class SWorldTransitionCover final : public SBorder
{
public:
	SLATE_BEGIN_ARGS(SWorldTransitionCover) {}
		SLATE_ARGUMENT(FText, Message)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		SBorder::Construct(SBorder::FArguments()
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(FColor(21, 25, 35)))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[SNew(STextBlock).ColorAndOpacity(FLinearColor::White).Text(Args._Message)]);
	}

	int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Elements,
		int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override
	{
		const int32 LastLayer = SBorder::OnPaint(Args, Geometry, Cull, Elements, Layer, Style, bEnabled);
		bPainted = true;
		return LastLayer;
	}

	bool HasPainted() const { return bPainted; }

private:
	mutable bool bPainted = false;
};
