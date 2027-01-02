#include "NearbyCharacter.h"
#include "CharacterLocomotion.h"
#include "SlashAnimation.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "DamageNumbers.h"
#include "MMOGameFonts.h"
#include "Engine/World.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Engine/SkeletalMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float kHealthWidthPx = 82.f;
}

// 전방 선언한 CDamageNumbers를 해제하는 코드는 완전한 타입이 보이는 이 파일에서 생성한다.
DEFINE_VTABLE_PTR_HELPER_CTOR(ANearbyCharacter)
ANearbyCharacter::~ANearbyCharacter() = default;
ANearbyCharacter::ANearbyCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(GetRootComponent());
	Body->SetRelativeRotation(FRotator(0, -90, 0));
	SlashAnimation = CreateDefaultSubobject<USlashAnimation>(TEXT("SlashAnimation"));
	CharacterLocomotion::Configure(*Body);
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Mesh(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	Body->SetSkeletalMeshAsset(Mesh.Object);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	m_pOverhead = CreateDefaultSubobject<UWidgetComponent>(TEXT("CharacterHealth"));
	m_pOverhead->SetupAttachment(GetRootComponent());
	m_pOverhead->SetRelativeLocation(FVector(0, 0, 210));
	m_pOverhead->SetWidgetSpace(EWidgetSpace::Screen);
	m_pOverhead->SetDrawAtDesiredSize(true);
	m_pOverhead->SetPivot(FVector2D(.5, 1.));
	m_pOverhead->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	m_pOverhead->SetGenerateOverlapEvents(false);
}

void ANearbyCharacter::InitializeFromSpawn(const wchar_t* pNickname, uint32 hp, uint32 maxHp)
{
	// 같은 액터를 다시 써도 새 이름표가 첫 선별부터 유지 보정을 받지 않게 한다.
	m_pOverhead->SetVisibility(false);
	m_maxHp = maxHp;
	m_upDamageNumbers = MakeUnique<CDamageNumbers>(*GetWorld());
	const auto* pWhite = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	m_nameplate = SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[SNew(SBorder).Padding(5, 1).BorderImage(pWhite).BorderBackgroundColor(FLinearColor(.01f, .02f, .03f, .78f))
			[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 7, 0)
				[SNew(STextBlock).Tag(TEXT("CharacterName")).Text(FText::FromString(pNickname)).Font(MMOGameFonts::UI(12))
					.ColorAndOpacity(FLinearColor(.64f, 1.f, .9f))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[SAssignNew(m_hpLabel, STextBlock).Tag(TEXT("CharacterHp")).Font(MMOGameFonts::UI(11))
					.ColorAndOpacity(FLinearColor::White)]]]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 2)
		[SNew(SBorder).Padding(1).BorderImage(pWhite).BorderBackgroundColor(FLinearColor(.01f, .02f, .03f, .92f))
			[SNew(SBox).WidthOverride(kHealthWidthPx).HeightOverride(5).HAlign(HAlign_Left)
				[SAssignNew(m_hpFill, SBox)[SNew(SImage).Image(pWhite).ColorAndOpacity(FLinearColor(.11f, .78f, .59f))]]]];
	m_pOverhead->SetSlateWidget(SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible)
		+ SVerticalBox::Slot().AutoHeight()[m_upDamageNumbers->GetRows()]
		+ SVerticalBox::Slot().AutoHeight()[m_nameplate.ToSharedRef()]);
	ApplyHpChange(hp, true);
}
bool ANearbyCharacter::IsNameplateVisible() const
{
	return m_pOverhead->IsVisible() && m_nameplate->GetVisibility().IsVisible();
}
void ANearbyCharacter::SetNameplateVisible(bool isVisible)
{
	// 이름표가 사라져도 피해 숫자는 같은 높이에 뜬다. 숫자도 없으면 화면 배치에서 컴포넌트 자체를 뺀다.
	if (m_nameplate->GetVisibility().IsVisible() != isVisible)
	{
		m_nameplate->SetVisibility(isVisible ? EVisibility::HitTestInvisible : EVisibility::Hidden);
	}
	const bool showOverhead = isVisible || !m_upDamageNumbers->IsEmpty();
	if (m_pOverhead->IsVisible() != showOverhead)
	{
		m_pOverhead->SetVisibility(showOverhead);
		m_pOverhead->UpdateWidget();
	}
}
void ANearbyCharacter::ApplyHpChange(uint32 hp, bool isSpawn)
{
	if (hp == 0)
	{
		RemainingSeconds = 0.f;
	}
	SlashAnimation->SetDead(hp == 0, isSpawn);
	// 주변 캐릭터가 많아도 매 프레임 체력을 조회하거나 문자열을 다시 만들지 않는다.
	m_hpLabel->SetText(FText::Format(NSLOCTEXT("Combat", "CharacterHp", "{0}/{1}"), FText::AsNumber(hp), FText::AsNumber(m_maxHp)));
	const float fraction = m_maxHp ? FMath::Min(1.f, float(hp) / m_maxHp) : 0.f;
	m_hpFill->SetWidthOverride(kHealthWidthPx * fraction);
}
void ANearbyCharacter::ApplyHit(uint32 damage, uint32 hp)
{
	ApplyHpChange(hp);
	m_upDamageNumbers->Add(damage, FColor(255, 183, 106));
	SetActorTickEnabled(true);
}

namespace { constexpr float CorrectionSeconds = 0.1f; }

void ANearbyCharacter::ResetMovement(const FVector& Position)
{
	RemainingSeconds = 0.f;
	SetActorTickEnabled(false);
	SetActorLocation(Position);
}

void ANearbyCharacter::ApplyMovement(double X, double Y, bool bCorrection, double VX, double VY)
{
	if (SlashAnimation->IsDead())
	{
		if (VX == 0. && VY == 0.)
		{
			SetActorLocation(FVector(X, Y, GetActorLocation().Z));
		}
		return;
	}
	SlashAnimation->UpdateSpeed(FVector2D(VX, VY).Size());
	CharacterLocomotion::Update(*Body, VX, VY);
	const FVector Current = GetActorLocation();
	MovementTarget = FVector(X, Y, Current.Z);
	if (bCorrection)
	{
		CorrectionOffset = Current - MovementTarget;
		RemainingSeconds = CorrectionOffset.IsNearlyZero() ? 0.f : CorrectionSeconds;
		SetActorTickEnabled(RemainingSeconds > 0.f || !m_upDamageNumbers->IsEmpty());
	}
	SetActorLocation(MovementTarget + CorrectionOffset * (RemainingSeconds / CorrectionSeconds));
}

void ANearbyCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (RemainingSeconds > 0.f)
	{
		RemainingSeconds = FMath::Max(0.f, RemainingSeconds - DeltaSeconds);
		SetActorLocation(MovementTarget + CorrectionOffset * (RemainingSeconds / CorrectionSeconds));
	}
	m_upDamageNumbers->Update();
	SetActorTickEnabled(RemainingSeconds > 0.f || !m_upDamageNumbers->IsEmpty());
}
