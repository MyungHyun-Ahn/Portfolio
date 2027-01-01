#include "SCombatPanel.h"
#include "MMOGameFonts.h"
#include "SkillBarSlots.h"
#include "NearbyMonster.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	constexpr float kHealthWidthPx = 228.f;

	class SSkillIcon final : public SImage
	{
	public:
		SLATE_BEGIN_ARGS(SSkillIcon) {}
			SLATE_ARGUMENT(const TCHAR*, Asset)
			SLATE_ATTRIBUTE(float, Ready)
		SLATE_END_ARGS()
		void Construct(const FArguments& Args)
		{
			Ready = Args._Ready;
			const FString Path = FString::Printf(TEXT("/Game/UI/SkillIcons/%s.%s"), Args._Asset, Args._Asset);
			auto* Icon = LoadObject<UTexture2D>(nullptr, *Path);
			auto* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UI/M_SkillCooldown.M_SkillCooldown"));
			if (Icon && Parent)
			{
				Material.Reset(UMaterialInstanceDynamic::Create(Parent, GetTransientPackage()));
				Material->SetTextureParameterValue(TEXT("Icon"), Icon);
				Material->SetScalarParameterValue(TEXT("Ready"), Ready.Get());
				Brush.SetResourceObject(Material.Get());
			}
			Brush.ImageSize = FVector2D(52);
			Brush.DrawAs = ESlateBrushDrawType::Image;
			SImage::Construct(SImage::FArguments().Image(&Brush));
			SetCanTick(Ready.IsBound());
		}
		void Tick(const FGeometry&, double, float) override
		{
			if (Material.IsValid()) Material->SetScalarParameterValue(TEXT("Ready"), Ready.Get());
		}
	private:
		TStrongObjectPtr<UMaterialInstanceDynamic> Material;
		FSlateBrush Brush;
		TAttribute<float> Ready;
	};
}

TSharedRef<SWidget> SCombatPanel::makeSelfHealth()
{
	const auto* pWhite = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	const auto gold = FLinearColor::FromSRGBColor(FColor(196, 155, 94));
	const auto dark = FLinearColor::FromSRGBColor(FColor(25, 20, 26));
	const auto red = FLinearColor::FromSRGBColor(FColor(184, 38, 56));
	const auto bar = SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left)
		[SAssignNew(m_hpFill, SBox).Tag(TEXT("SelfHpFill"))[SNew(SImage).Image(pWhite).ColorAndOpacity(red)]]
		+ SOverlay::Slot().VAlign(VAlign_Top)
		[SNew(SBox).HeightOverride(2)[SNew(SImage).Image(pWhite).ColorAndOpacity(FLinearColor(1.f, .69f, .38f, .25f))]]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[SAssignNew(m_hpLabel, STextBlock).Tag(TEXT("SelfHp")).Font(MMOGameFonts::UI(14))
			.ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor::Black)];
	return SAssignNew(m_hpPanel, SBorder).BorderImage(pWhite).BorderBackgroundColor(gold).Padding(1)
		.Visibility(EVisibility::Collapsed)
		[SNew(SBorder).BorderImage(pWhite).BorderBackgroundColor(dark).Padding(3)
			[SNew(SBox).WidthOverride(kHealthWidthPx).HeightOverride(24)[bar]]];
}
void SCombatPanel::UpdateSelfHealth(uint32 hp, uint32 maxHp)
{
	if (hp == m_hp && maxHp == m_maxHp)
	{
		return;
	}
	m_hp = hp;
	m_maxHp = maxHp;
	// 입장 전에는 빈 막대를 죽은 상태처럼 표시하지 않는다. 실제 0 HP는 표시한다.
	if (maxHp == 0)
	{
		m_hpPanel->SetVisibility(EVisibility::Collapsed);
		m_hpLabel->SetText(FText::GetEmpty());
		return;
	}
	m_hpPanel->SetVisibility(EVisibility::HitTestInvisible);
	m_hpFill->SetWidthOverride(kHealthWidthPx * FMath::Min(1.f, float(hp) / maxHp));
	m_hpLabel->SetText(FText::Format(NSLOCTEXT("Combat", "SelfHp", "{0} / {1}"), FText::AsNumber(hp), FText::AsNumber(maxHp)));
}

void SCombatPanel::Construct(const FArguments& Args)
{
	const auto Target = Args._Target;
	const auto CastProgress = Args._CastProgress;
	auto Grid = SNew(SGridPanel).Tag(TEXT("SkillGrid"));
	for (int32 I = 0; I < UE_ARRAY_COUNT(MMOSkillBar::Slots); ++I)
	{
		const auto& Slot = MMOSkillBar::Slots[I];
		const bool bEnabled = Slot.SkillId != 0;
		auto Content = SNew(SOverlay);
		if (Slot.Icon)
		{
			TAttribute<float> Ready(0.f);
			if (bEnabled && Args._Ready.IsBound())
			{
				Ready = TAttribute<float>::CreateLambda([GetReady = Args._Ready, SkillId = Slot.SkillId]()
				{
					return GetReady.Execute(SkillId);
				});
			}
			Content->AddSlot()[SNew(SSkillIcon).Tag(FName(Slot.Key)).Asset(Slot.Icon).Ready(Ready)];
		}
		Content->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(3,0)
			[SNew(STextBlock).Text(FText::FromString(Slot.Key)).Font(MMOGameFonts::UI(13))
			.ColorAndOpacity(bEnabled ? FLinearColor::White : FLinearColor(.58f,.58f,.58f))
			.ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor::Black)];
		Grid->AddSlot(I % 4, I / 4).Padding(2)
			[SNew(SBox).WidthOverride(54).HeightOverride(54)[SNew(SBorder).Padding(1)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(bEnabled ? FLinearColor(.6f,.47f,.28f) : FLinearColor(.035f,.035f,.035f))[Content]]];
	}
	SetVisibility(EVisibility::HitTestInvisible);
	ChildSlot[SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(24, 24, 0, 0)
		[makeSelfHealth()]
		// 화면 중앙 위에 숫자 목록의 아래쪽을 고정해 연타가 위로만 쌓이게 한다.
		+ SOverlay::Slot()
		[SNew(SConstraintCanvas)
			+ SConstraintCanvas::Slot().Anchors(FAnchors(.5f, .5f)).Alignment(FVector2D(.5, 1.))
				.Offset(FMargin(0, -132, 0, 0)).AutoSize(true)
			[Args._SelfDamageRows.IsValid() ? Args._SelfDamageRows.ToSharedRef() : SNullWidget::NullWidget]]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0,0,0,16)
		[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,0,0,6)
			[SNew(SBox).Tag(TEXT("SelfCastGauge")).WidthOverride(200).HeightOverride(10)
				.Visibility_Lambda([CastProgress] { return CastProgress.Get(TOptional<float>()).IsSet() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[SNew(SBorder).Padding(2).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(.025f,.035f,.05f,.95f))
				[SNew(SBox).HAlign(HAlign_Left)
					[SNew(SBox).Tag(TEXT("SelfCastFill")).WidthOverride_Lambda([CastProgress] { return FOptionalSize(196.f * CastProgress.Get(TOptional<float>()).Get(0.f)); })
					[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FLinearColor(.14f,.76f,1.f))]]]]]
			+ SVerticalBox::Slot().AutoHeight()[Grid]]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0,24)
		[SNew(SBox).WidthOverride(240).Visibility_Lambda([Target] {
			auto* M = Target.Get(); return M && M->GetHp() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		[SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(STextBlock).Font(MMOGameFonts::UI(12))
				.Tag(TEXT("TargetName")).Text_Lambda([Target] {
				auto* M = Target.Get(); return M ? M->GetHealthLabel() : FText::GetEmpty(); })]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(12)
				[SNew(SProgressBar).Tag(TEXT("TargetHp")).Style(&ANearbyMonster::GetHealthBarStyle())
					.Percent_Lambda([Target]() -> TOptional<float>
						{
							auto* pMonster = Target.Get();
							return pMonster ? pMonster->GetHealthFraction() : 0.f;
						})]]]]];
}
