#include "DamageNumbers.h"
#include "CoreMinimal.h"
#include "Engine/World.h"
#include "MMOGameFonts.h"
#include "Misc/ConfigCacheIni.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	struct SDamageTiming
	{
		SDamageTiming()
		{
			GConfig->GetFloat(TEXT("MMO.DamageNumbers"), TEXT("DamageNumberLifetimeSeconds"), m_lifetimeSeconds, GGameIni);
			GConfig->GetFloat(TEXT("MMO.DamageNumbers"), TEXT("DamageNumberIntervalSeconds"), m_intervalSeconds, GGameIni);
		}

		float m_lifetimeSeconds = 0.f;
		float m_intervalSeconds = 0.f;
	};

	const SDamageTiming& GetDamageTiming()
	{
		static const SDamageTiming kTiming;
		return kTiming;
	}
}

CDamageNumbers::CDamageNumbers(const UWorld& world)
	: m_world(world)
	, m_rows(SNew(SVerticalBox).Tag(TEXT("DamageRows")).Visibility(EVisibility::HitTestInvisible))
{
}
TSharedRef<SVerticalBox> CDamageNumbers::GetRows() const
{
	return m_rows;
}

void CDamageNumbers::Add(uint32 damage, FColor color)
{
	const auto& timing = GetDamageTiming();
	if (timing.m_lifetimeSeconds <= 0.f)
	{
		return;
	}
	const double nowSeconds = m_world.GetTimeSeconds();
	double hitSeconds = nowSeconds;
	if (!m_numbers.IsEmpty())
	{
		hitSeconds = FMath::Max(nowSeconds, m_numbers.Last().m_hitSeconds + timing.m_intervalSeconds);
	}
	const auto label = SNew(STextBlock).Text(FText::AsNumber(damage)).Font(MMOGameFonts::Damage(18))
		.ColorAndOpacity(FLinearColor::FromSRGBColor(color))
		.ShadowOffset(FVector2D(1, 2)).ShadowColorAndOpacity(FLinearColor::Black);
	m_rows->AddSlot().AutoHeight().HAlign(HAlign_Center)[label];
	const float offsetPx = FMath::FRandRange(4.f, 12.f) * (FMath::RandBool() ? 1.f : -1.f);
	label->SetRenderTransform(FSlateRenderTransform(FVector2f(offsetPx, 0.f)));
	if (hitSeconds > nowSeconds)
	{
		label->SetVisibility(EVisibility::Collapsed);
	}
	m_numbers.Add({hitSeconds, offsetPx, label});
}
void CDamageNumbers::Update()
{
	const double nowSeconds = m_world.GetTimeSeconds();
	const float lifetimeSeconds = GetDamageTiming().m_lifetimeSeconds;
	int32 expired = 0;
	for (const auto& number : m_numbers)
	{
		const double ageSeconds = nowSeconds - number.m_hitSeconds;
		if (ageSeconds >= lifetimeSeconds)
		{
			m_rows->RemoveSlot(number.m_label);
			++expired;
		}
		else if (ageSeconds >= 0.)
		{
			number.m_label->SetVisibility(EVisibility::HitTestInvisible);
			const float risePx = -24.f * ageSeconds / lifetimeSeconds;
			number.m_label->SetRenderTransform(FSlateRenderTransform(FVector2f(number.m_offsetPx, risePx)));
		}
	}
	if (expired > 0)
	{
		m_numbers.RemoveAt(0, expired, EAllowShrinking::No);
	}
}
bool CDamageNumbers::IsEmpty() const
{
	return m_numbers.IsEmpty();
}
void CDamageNumbers::Clear()
{
	m_numbers.Reset();
	m_rows->ClearChildren();
}
