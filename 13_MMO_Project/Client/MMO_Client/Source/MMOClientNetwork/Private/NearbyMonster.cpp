#include "NearbyMonster.h"
#include "Components/BoxComponent.h"
#include "MMOGameFonts.h"
#include "Animation/AnimSequence.h"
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
	const bool bShow = bHovered && Hp > 0 && !bDeparting && !IsActorBeingDestroyed() && GetWorld() && !GetWorld()->bIsTearingDown;
	const bool bHasMesh = Body->GetSkeletalMeshAsset() != nullptr;
	Placeholder->SetRenderCustomDepth(bShow && !bHasMesh);
	if (!bShow || !bHasMesh)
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
	bDeparting = false;
	SetActorTickEnabled(false);
	Body->SetVisibility(true);
	EntityId = Id;
	Hp = InitialHp;
	MaxHp = MaximumHp;
	float HeightCm = PlaceholderSizeCm * Scale;
	DeathAnimation = nullptr;
	DeathEndsAt = 0.;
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
		auto Clip = [](const TCHAR* Package) -> UAnimSequence*
		{
			return FPackageName::DoesPackageExist(Package) ? LoadObject<UAnimSequence>(nullptr, Package) : nullptr;
		};
		if (auto* Idle = Clip(TEXT("/Game/Fab/Hyena/Hyenas_A1Hyenas_A15_Idle"))) Body->PlayAnimation(Idle, true);
		DeathAnimation = Clip(TEXT("/Game/Fab/Hyena/Hyenas_A1Hyenas_A15_Die"));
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
		// 앞 숫자가 아직 뜨는 중이면 간격을 두고 이어 띄운다. 뜰 때까지는 접어 둔다(UpdateDamageRows가 편다).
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
	if (Hp == 0 && DeathEndsAt <= 0.)
	{
		SetHovered(false);
		Selection->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DeathEndsAt = GetWorld()->GetTimeSeconds() + (DeathAnimation ? DeathAnimation->GetPlayLength() : .65f);
		if (DeathAnimation) Body->PlayAnimation(DeathAnimation, false);
		else Body->SetRelativeRotation(FRotator(0, -90, 80));
		Placeholder->SetRelativeRotation(FRotator(0, 0, 80));
	}
}

void ANearbyMonster::BeginDespawn()
{
	if (Hp != 0 || DeathEndsAt <= 0.)
	{
		Destroy();
		return;
	}
	bDeparting = true;
	SetActorTickEnabled(true);
	UpdatePresentation();
}

void ANearbyMonster::UpdateDamageRows(double Now)
{
	int32 Expired = 0;
	for (const FDamageNumber& Row : DamageNumbers)
	{
		const double Age = Now - Row.HitTime;
		if (Age >= DamageNumberLifetimeSeconds)
		{
			DamageRows->RemoveSlot(Row.Label);
			++Expired;
		}
		else if (Age >= 0.)
		{
			Row.Label->SetVisibility(EVisibility::Visible);
			Row.Label->SetRenderTransform(FSlateRenderTransform(FVector2f(Row.OffsetX, -24.f * Age / DamageNumberLifetimeSeconds)));
		}
	}
	if (Expired > 0)
	{
		DamageNumbers.RemoveAt(0, Expired, EAllowShrinking::No);
	}
}

void ANearbyMonster::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdatePresentation();
}

void ANearbyMonster::UpdatePresentation()
{
	const double Now = GetWorld()->GetTimeSeconds();
	UpdateDamageRows(Now);
	if (bDeparting && Now >= DeathEndsAt)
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
	SetActorTickEnabled(bDeparting || !DamageNumbers.IsEmpty());
}
