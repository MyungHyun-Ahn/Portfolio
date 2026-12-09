#include "SCombatPanel.h"
#include "MMOGameFonts.h"
#include "SkillBarRecipe.h"
#include "NearbyMonster.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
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
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(STextBlock).Font(MMOGameFonts::UI(12)).Tag(TEXT("SlashTargetName")).Text_Lambda([Target] {
				auto* M = Target.Get(); return M ? M->GetHealthLabel() : FText::GetEmpty(); })]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(12)[SNew(SProgressBar).Tag(TEXT("SlashTargetHp"))
				.Percent_Lambda([Target]() -> TOptional<float> {
					auto* M = Target.Get(); return M ? M->GetHealthFraction() : 0.f; })
				.FillColorAndOpacity(FLinearColor(.75f,.05f,.025f))]]]]];
}
