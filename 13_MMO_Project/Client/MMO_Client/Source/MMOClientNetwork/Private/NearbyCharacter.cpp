#include "NearbyCharacter.h"
#include "CharacterLocomotion.h"
#include "SlashAnimation.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/SkeletalMesh.h"
#include "UObject/ConstructorHelpers.h"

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
	NameLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Nickname"));
	NameLabel->SetupAttachment(GetRootComponent());
	NameLabel->SetRelativeLocation(FVector(0, 0, 195));
	NameLabel->SetHorizontalAlignment(EHTA_Center);
}

void ANearbyCharacter::SetNickname(const wchar_t* Nickname)
{
	NameLabel->SetText(FText::FromString(Nickname));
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
	SlashAnimation->UpdateSpeed(FVector2D(VX, VY).Size());
	CharacterLocomotion::Update(*Body, VX, VY);
	const FVector Current = GetActorLocation();
	MovementTarget = FVector(X, Y, Current.Z);
	if (bCorrection)
	{
		CorrectionOffset = Current - MovementTarget;
		RemainingSeconds = CorrectionOffset.IsNearlyZero() ? 0.f : CorrectionSeconds;
		SetActorTickEnabled(RemainingSeconds > 0.f);
	}
	SetActorLocation(MovementTarget + CorrectionOffset * (RemainingSeconds / CorrectionSeconds));
}

void ANearbyCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	RemainingSeconds = FMath::Max(0.f, RemainingSeconds - DeltaSeconds);
	SetActorLocation(MovementTarget + CorrectionOffset * (RemainingSeconds / CorrectionSeconds));
	if (RemainingSeconds == 0.f) SetActorTickEnabled(false);
}
