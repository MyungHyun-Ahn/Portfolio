#include "NearbyMonster.h"
#include "GameClientFacade.h"
#include "Components/BoxComponent.h"
#include "MMOGameFonts.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Misc/PackageName.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Materials/Material.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	// 임시 도형의 한 변(cm)과 이름표를 머리 위로 띄우는 간격(cm).
	constexpr float PlaceholderSizeCm = 60.f;
	constexpr float LabelGapCm = 30.f;
	constexpr float kCorrectionSeconds = 0.1f;

	// 하이에나 원본은 동작이 끝난 뒤에도 정지 자세가 16.5초까지 이어진다.
	constexpr float kIdleSeconds = 2.5f;
	constexpr float kRunSeconds = 0.5f;
	constexpr float kDieSeconds = 1.67f;
	constexpr double kRunPawSpeedCmPerSecond = 900.;

	// 닿는 시각과 끝 시각은 하이에나 원본 클립에서 잰 값이다.
	constexpr float kBiteContactSeconds = 0.3f;
	constexpr float kClawContactSeconds = 0.5f;
	constexpr float kBiteDurationSeconds = 0.6f;
	constexpr float kClawDurationSeconds = 40.f / 30.f;

	UAnimSequence* LoadHyenaAnimation(const TCHAR* pPackage)
	{
		return FPackageName::DoesPackageExist(pPackage) ? LoadObject<UAnimSequence>(nullptr, pPackage) : nullptr;
	}
}

ANearbyMonster::ANearbyMonster()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Selection = CreateDefaultSubobject<UBoxComponent>(TEXT("Selection"));
	Selection->SetupAttachment(GetRootComponent());
	Selection->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Selection->SetCollisionObjectType(ECC_WorldDynamic);
	Selection->SetCollisionResponseToAllChannels(ECR_Ignore);
	Selection->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
	Selection->SetGenerateOverlapEvents(false);
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(GetRootComponent());
	Body->OnTickPose.AddUObject(this, &ANearbyMonster::advanceAnimationRange);
	// 메시는 +Y를 보고 만들어져 있다. 주변 캐릭터와 같이 돌려 +X를 보게 한다.
	Body->SetRelativeRotation(FRotator(0, -90, 0));
	// 본인 카메라의 호버 외곽선은 스텐실 1만 읽는다.

	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Placeholder = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Placeholder"));
	Placeholder->SetupAttachment(GetRootComponent());
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Placeholder->SetStaticMesh(Cube.Object);
	Placeholder->SetCustomDepthStencilValue(1);
	Placeholder->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Placeholder->SetVisibility(false);
	OverheadWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("Name"));
	OverheadWidget->SetupAttachment(GetRootComponent());
	OverheadWidget->SetWidgetSpace(EWidgetSpace::Screen);
	OverheadWidget->SetDrawAtDesiredSize(true);
	OverheadWidget->SetPivot(FVector2D(.5f, 1.f));
	OverheadWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ANearbyMonster::SetHovered(bool bHovered)
{
	const bool shouldShow = bHovered && Hp > 0 && !IsActorBeingDestroyed() && GetWorld() && !GetWorld()->bIsTearingDown;
	const bool bHasMesh = Body->GetSkeletalMeshAsset() != nullptr;
	Placeholder->SetRenderCustomDepth(shouldShow && !bHasMesh);
	if (!shouldShow || !bHasMesh)
	{
		if (HoverDepth)
		{
			HoverDepth->SetRenderCustomDepth(false);
			HoverDepth->SetVisibility(false);
		}
		return;
	}

	// 프록시는 이 액터가 소유한다. 호버 전환 때는 재등록하지 않고 표시만 바꾼다.
	if (!HoverDepth)
	{
		HoverDepth = NewObject<USkeletalMeshComponent>(this, NAME_None, RF_Transient);
		HoverDepth->SetupAttachment(Body);
		HoverDepth->PrimaryComponentTick.bCanEverTick = false;
		HoverDepth->SetCanEverAffectNavigation(false);
		HoverDepth->SetGenerateOverlapEvents(false);
		HoverDepth->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		HoverDepth->SetCastShadow(false);
		HoverDepth->SetVisibleInRayTracing(false);
		HoverDepth->SetRenderInMainPass(false);
		HoverDepth->SetRenderInDepthPass(false);
		HoverDepth->SetDisablePostProcessBlueprint(true);
		HoverDepth->bDisableClothSimulation = true;
		HoverDepth->SetCustomDepthStencilValue(1);
	}
	if (HoverDepth->GetSkeletalMeshAsset() != Body->GetSkeletalMeshAsset())
	{
		HoverDepth->SetSkeletalMeshAsset(Body->GetSkeletalMeshAsset());
		HoverDepth->SetLeaderPoseComponent(Body, true);
		UMaterial* DepthMaterial = UMaterial::GetDefaultMaterial(MD_Surface);
		for (int32 Slot = 0; Slot < HoverDepth->GetNumMaterials(); ++Slot)
		{
			HoverDepth->SetMaterial(Slot, DepthMaterial);
		}
	}
	HoverDepth->SetVisibility(true);
	HoverDepth->SetRenderCustomDepth(true);
	if (!HoverDepth->IsRegistered())
	{
		HoverDepth->RegisterComponent();
	}
}

FText ANearbyMonster::GetHealthLabel() const
{
	return FText::Format(NSLOCTEXT("Combat", "MonsterHp", "{0}  {1}/{2}"), DisplayName, FText::AsNumber(Hp), FText::AsNumber(MaxHp));
}

void ANearbyMonster::InitializeFromSpawn(uint64 Id, USkeletalMesh* Mesh, float Scale, const FText& Name, uint32 InitialHp, uint32 MaximumHp)
{
	DamageNumbers.Reset();
	m_corpseEndsAtSeconds = 0.;
	m_correctionRemainingSeconds = 0.f;
	SetActorRotation(FRotator::ZeroRotator);
	SetActorTickEnabled(false);
	Body->SetVisibility(true);
	EntityId = Id;
	Hp = InitialHp;
	MaxHp = MaximumHp;
	float HeightCm = PlaceholderSizeCm * Scale;
	m_pIdleAnimation = nullptr;
	m_pRunAnimation = nullptr;
	m_pBiteAnimation = nullptr;
	m_pClawAnimation = nullptr;
	m_pDeathAnimation = nullptr;
	Body->SetRelativeRotation(FRotator(0, -90, 0));
	Placeholder->SetRelativeRotation(FRotator::ZeroRotator);
	Selection->SetCollisionEnabled(Hp ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	const bool bWasHovered = Placeholder->bRenderCustomDepth || (HoverDepth && HoverDepth->bRenderCustomDepth);
	Body->SetSkeletalMeshAsset(Mesh);
	if (bWasHovered)
	{
		SetHovered(true);
	}
	if (Mesh && Mesh->GetOutermost()->GetName() == TEXT("/Game/Fab/Hyena/Hyenas_A1"))
	{
		m_pIdleAnimation = LoadHyenaAnimation(TEXT("/Game/Fab/Hyena/Hyenas_A1Hyenas_A15_Idle"));
		m_pRunAnimation = LoadHyenaAnimation(TEXT("/Game/Fab/Hyena/Hyenas_A1Hyenas_A15_Run"));
		m_pBiteAnimation = LoadHyenaAnimation(TEXT("/Game/Fab/Hyena/Hyenas_A1Hyenas_A15_Atk"));
		m_pClawAnimation = LoadHyenaAnimation(TEXT("/Game/Fab/Hyena/Hyenas_A1Hyenas_A15_Atk3"));
		m_pDeathAnimation = LoadHyenaAnimation(TEXT("/Game/Fab/Hyena/Hyenas_A1Hyenas_A15_Die"));
		Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		// 자동 재생을 끄고 자세를 평가하기 전에 유효 구간 안에서만 재생 시각을 진행한다.
		Body->SetAnimation(m_pIdleAnimation);
	}
	Body->SetRelativeScale3D(FVector(Scale));
	Placeholder->SetVisibility(Mesh == nullptr);
	if (Mesh)
	{
		const FBoxSphereBounds Bounds = Mesh->GetBounds();
		HeightCm = (Bounds.Origin.Z + Bounds.BoxExtent.Z) * Scale;
	}
	else
	{
		// 기본 상자는 한 변이 100cm이고 중심이 원점이다. 바닥에 닿게 반만큼 올린다.
		Placeholder->SetRelativeScale3D(FVector(HeightCm / 100.f));
		Placeholder->SetRelativeLocation(FVector(0, 0, HeightCm / 2));
	}
	OverheadWidget->SetRelativeLocation(FVector(0, 0, HeightCm + LabelGapCm));
	DisplayName = Name;
	FVector Extent(HeightCm * .5f);
	FVector Center(0, 0, Extent.Z);
	if (Mesh)
	{
		const auto Bounds = Mesh->GetBounds().TransformBy(Body->GetRelativeTransform());
		Extent = Bounds.BoxExtent;
		Center = Bounds.Origin;
	}
	Selection->SetBoxExtent(Extent);
	Selection->SetRelativeLocation(Center);
	OverheadWidget->SetSlateWidget(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SAssignNew(DamageRows, SVerticalBox)]
		+ SVerticalBox::Slot().AutoHeight()[SAssignNew(HealthPanel, SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(STextBlock).Tag(TEXT("MonsterHp")).Text_Lambda([this] {
			return GetHealthLabel();
		}).Font(MMOGameFonts::UI(12))
		.ColorAndOpacity(FLinearColor::White).ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor::Black)]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).WidthOverride(78).HeightOverride(6)[SNew(SProgressBar)
		.Percent_Lambda([this]() -> TOptional<float> { return GetHealthFraction(); })
		.FillColorAndOpacity(FLinearColor(.75f,.05f,.025f))]]]);
}

void ANearbyMonster::ApplyMovement(double xCm, double yCm, bool isCorrection, double velocityXCmPerSecond, double velocityYCmPerSecond)
{
	if (Hp == 0)
	{
		return;
	}

	const FVector currentCm = GetActorLocation();
	m_movementTargetCm = FVector(xCm, yCm, currentCm.Z);
	if (isCorrection)
	{
		// 보정 도중 다시 보정되면 화면에 보이는 자리에서 새로 시작한다.
		m_correctionOffsetCm = currentCm - m_movementTargetCm;
		m_correctionRemainingSeconds = m_correctionOffsetCm.IsZero() ? 0.f : kCorrectionSeconds;
		if (m_correctionRemainingSeconds > 0.f)
		{
			SetActorTickEnabled(true);
		}
	}
	updateMovementPosition();

	// 보정으로 화면에서 움직인 거리가 아니라 공용 클라이언트의 이동 속도에 발을 맞춘다.
	updateLocomotion(FVector2D(velocityXCmPerSecond, velocityYCmPerSecond).Size());
	// 긴 몸과 마우스 선택 상자가 같은 방향을 보도록 액터를 돌린다.
	if (velocityXCmPerSecond != 0. || velocityYCmPerSecond != 0.)
	{
		SetActorRotation(FVector(velocityXCmPerSecond, velocityYCmPerSecond, 0.).Rotation());
	}
}
void ANearbyMonster::updateMovementPosition()
{
	// 공용 클라이언트의 이동은 그대로 따르고 화면에 남은 차이만 줄인다.
	const float remainingRatio = m_correctionRemainingSeconds / kCorrectionSeconds;
	SetActorLocation(m_movementTargetCm + m_correctionOffsetCm * remainingRatio);
}

void ANearbyMonster::StartAttack(uint32 skillId, const FVector2D& aimOffsetCm)
{
	if (Hp == 0 || (skillId != m_biteSkillId && skillId != m_clawSkillId))
	{
		return;
	}

	// 임시 도형도 같은 방향으로 돈다. 애니메이션이 없어도 조준은 반영한다.
	faceAttack(aimOffsetCm);
	auto* pNode = Body->GetSingleNodeInstance();
	if (!pNode)
	{
		return;
	}

	const bool isBite = skillId == m_biteSkillId;
	UAnimSequence* pAnimation = isBite ? m_pBiteAnimation.Get() : m_pClawAnimation.Get();
	uint32 nameId = 0;
	uint32 cooldownMs = 0;
	uint32 castMs = 0;
	uint32 projectileRadiusCm = 0;
	if (!pAnimation || !GameClientLib::GetSkill(skillId, nameId, cooldownMs, castMs, projectileRadiusCm) || castMs == 0)
	{
		Body->SetAnimation(m_pIdleAnimation);
		return;
	}

	// 같은 스킬이어도 새 시전은 처음부터 재생한다. 발동 시각에 이빨이나 앞발이 닿게 맞춘다.
	const float contactSeconds = isBite ? kBiteContactSeconds : kClawContactSeconds;
	const float castSeconds = castMs / 1000.f;
	pNode->SetAnimationAsset(pAnimation, false, contactSeconds / castSeconds);
}
void ANearbyMonster::ActivateAttack(uint32 skillId, const FVector2D& aimOffsetCm)
{
	// 물기만 발동할 때 대상 위치를 다시 받는다. 이미 시작한 공격을 재생하지는 않는다.
	if (Hp > 0 && skillId == m_biteSkillId)
	{
		faceAttack(aimOffsetCm);
	}
}
void ANearbyMonster::faceAttack(const FVector2D& aimOffsetCm)
{
	if (!aimOffsetCm.IsZero())
	{
		SetActorRotation(FVector(aimOffsetCm, 0.).Rotation());
	}
}
float ANearbyMonster::getAttackDurationSeconds(const UAnimationAsset* pAnimation) const
{
	if (pAnimation && pAnimation == m_pBiteAnimation)
	{
		return kBiteDurationSeconds;
	}
	if (pAnimation && pAnimation == m_pClawAnimation)
	{
		return kClawDurationSeconds;
	}
	return 0.f;
}

void ANearbyMonster::updateLocomotion(double speedCmPerSecond)
{
	auto* pNode = Body->GetSingleNodeInstance();
	if (!pNode)
	{
		return;
	}

	// 정지 좌표 보정은 공격을 끊지 않는다. 이동을 재개하면 남은 동작을 기다리지 않는다.
	if (speedCmPerSecond == 0. && getAttackDurationSeconds(pNode->GetCurrentAsset()) > 0.f)
	{
		return;
	}
	const bool isRunning = speedCmPerSecond > 0. && m_pRunAnimation != nullptr;
	UAnimSequence* pAnimation = isRunning ? m_pRunAnimation.Get() : m_pIdleAnimation.Get();
	// 같은 동작에 SetAnimationAsset을 다시 호출하면 매 프레임 첫 자세로 돌아간다.
	if (pNode->GetCurrentAsset() == pAnimation)
	{
		return;
	}

	const double scale = Body->GetRelativeScale3D().X;
	const float playRate = isRunning ? static_cast<float>(speedCmPerSecond / (kRunPawSpeedCmPerSecond * scale)) : 1.f;
	pNode->SetAnimationAsset(pAnimation, false, playRate);
}
void ANearbyMonster::advanceAnimationRange(USkinnedMeshComponent*, float deltaSeconds, bool)
{
	auto* pNode = Body->GetSingleNodeInstance();
	if (!pNode || !pNode->GetCurrentAsset())
	{
		return;
	}

	// 자세를 평가한 뒤에 되감으면 반복 경계에서 원본의 멈춘 자세가 한 프레임 보인다.
	const float currentSeconds = pNode->GetCurrentTime();
	const float nextSeconds = currentSeconds + deltaSeconds * pNode->GetPlayRate();
	if (Hp == 0)
	{
		if (currentSeconds < kDieSeconds)
		{
			pNode->SetPosition(FMath::Min(nextSeconds, kDieSeconds), false);
		}
		return;
	}

	const float attackSeconds = getAttackDurationSeconds(pNode->GetCurrentAsset());
	if (attackSeconds > 0.f)
	{
		if (nextSeconds >= attackSeconds)
		{
			Body->SetAnimation(m_pIdleAnimation);
		}
		else
		{
			pNode->SetPosition(nextSeconds, false);
		}
		return;
	}

	const float durationSeconds = pNode->GetCurrentAsset() == m_pRunAnimation ? kRunSeconds : kIdleSeconds;
	pNode->SetPosition(FMath::Fmod(nextSeconds, durationSeconds), false);
}

void ANearbyMonster::ApplyHit(uint32 Damage, uint32 NewHp)
{
	Hp = NewHp;
	if (DamageNumberLifetimeSeconds > 0.f)
	{
		const auto Label = SNew(STextBlock).Text(FText::AsNumber(Damage)).Font(MMOGameFonts::Damage(18))
			.ColorAndOpacity(FLinearColor::FromSRGBColor(FColor(255, 138, 36)))
			.ShadowOffset(FVector2D(1, 2)).ShadowColorAndOpacity(FLinearColor::Black);
		DamageRows->AddSlot().AutoHeight().HAlign(HAlign_Center)[Label];
		const float OffsetX = FMath::FRandRange(4.f, 12.f) * (FMath::RandBool() ? 1.f : -1.f);
		Label->SetRenderTransform(FSlateRenderTransform(FVector2f(OffsetX, 0.f)));
		// 앞 숫자가 아직 뜨는 중이면 간격을 두고 이어 띄운다. 뜰 때까지는 접어 둔다(updateDamageRows가 편다).
		const double Now = GetWorld()->GetTimeSeconds();
		double HitTime = Now;
		if (!DamageNumbers.IsEmpty())
		{
			HitTime = FMath::Max(Now, DamageNumbers.Last().HitTime + DamageNumberIntervalSeconds);
		}
		if (HitTime > Now)
		{
			Label->SetVisibility(EVisibility::Collapsed);
		}
		DamageNumbers.Add({HitTime, OffsetX, Label});
		SetActorTickEnabled(true);
	}
	// 체력 0 뒤의 타도 오므로 사망 연출은 처음 0이 된 타에서 한 번만 시작한다.
	if (Hp == 0 && m_corpseEndsAtSeconds <= 0.)
	{
		m_correctionRemainingSeconds = 0.f;
		SetHovered(false);
		Selection->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		m_corpseEndsAtSeconds = GetWorld()->GetTimeSeconds() + m_corpseLifetimeSeconds;
		SetActorTickEnabled(true);
		if (m_pDeathAnimation)
		{
			Body->SetAnimation(m_pDeathAnimation);
		}
		else
		{
			Body->SetAnimation(nullptr);
			Body->SetRelativeRotation(FRotator(0, -90, 80));
		}
		Placeholder->SetRelativeRotation(FRotator(0, 0, 80));
	}
}

void ANearbyMonster::BeginDespawn()
{
	// 살아서 시야를 벗어나면 바로 지우고, 시체는 첫 사망 때 시작한 표시 시간을 지킨다.
	if (m_corpseEndsAtSeconds <= 0.)
	{
		Destroy();
	}
}

void ANearbyMonster::updateDamageRows(double nowSeconds)
{
	int32 Expired = 0;
	for (const FDamageNumber& Row : DamageNumbers)
	{
		const double ageSeconds = nowSeconds - Row.HitTime;
		if (ageSeconds >= DamageNumberLifetimeSeconds)
		{
			DamageRows->RemoveSlot(Row.Label);
			++Expired;
		}
		else if (ageSeconds >= 0.)
		{
			Row.Label->SetVisibility(EVisibility::Visible);
			Row.Label->SetRenderTransform(FSlateRenderTransform(FVector2f(Row.OffsetX, -24.f * ageSeconds / DamageNumberLifetimeSeconds)));
		}
	}
	if (Expired > 0)
	{
		DamageNumbers.RemoveAt(0, Expired, EAllowShrinking::No);
	}
}

void ANearbyMonster::Tick(float deltaSeconds)
{
	Super::Tick(deltaSeconds);
	if (m_correctionRemainingSeconds > 0.f)
	{
		m_correctionRemainingSeconds = FMath::Max(0.f, m_correctionRemainingSeconds - deltaSeconds);
		updateMovementPosition();
	}
	updatePresentation();
}

void ANearbyMonster::updatePresentation()
{
	const double nowSeconds = GetWorld()->GetTimeSeconds();
	updateDamageRows(nowSeconds);
	const bool isCorpse = m_corpseEndsAtSeconds > 0.;
	if (isCorpse && nowSeconds >= m_corpseEndsAtSeconds)
	{
		if (DamageNumbers.IsEmpty())
		{
			Destroy();
			return;
		}
		Body->SetVisibility(false);
		Placeholder->SetVisibility(false);
		HealthPanel->SetVisibility(EVisibility::Hidden);
	}
	SetActorTickEnabled(m_correctionRemainingSeconds > 0.f || isCorpse || !DamageNumbers.IsEmpty());
}
