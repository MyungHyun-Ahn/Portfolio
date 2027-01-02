#include "MMOSelfCharacter.h"
#include "CharacterLocomotion.h"
#include "SlashAnimation.h"
#include "Engine/GameInstance.h"
#include "GameClientSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInterface.h"
#include "MMOPlayerControlSettings.h"
#include "UObject/ConstructorHelpers.h"

AMMOSelfCharacter::AMMOSelfCharacter()
{
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	GetMesh()->SetSkeletalMeshAsset(Body.Object);
	SlashAnimation = CreateDefaultSubobject<USlashAnimation>(TEXT("SlashAnimation"));
	CharacterLocomotion::Configure(*GetMesh());
	GetMesh()->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
	GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
	GetCharacterMovement()->DefaultLandMovementMode = MOVE_None;
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	AutoPossessAI = EAutoPossessAI::Disabled;
	bUseControllerRotationYaw = false;

	const auto* Settings = GetDefault<UMMOPlayerControlSettings>();
	USpringArmComponent* Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));
	Arm->SetupAttachment(GetRootComponent());
	Arm->SetUsingAbsoluteRotation(true);
	Arm->SetRelativeRotation(FRotator(Settings->CameraPitch, Settings->CameraYaw, 0));
	Arm->TargetArmLength = Settings->CameraDistanceCm;
	Arm->bDoCollisionTest = false;
	auto* Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("PlayerCamera"));
	Camera->SetupAttachment(Arm, USpringArmComponent::SocketName);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Outline(
		TEXT("/Game/Art/Outline/M_MonsterHoverOutline.M_MonsterHoverOutline"));
	if (Outline.Succeeded())
	{
		Camera->PostProcessSettings.AddBlendable(Outline.Object, 1.0f);
	}
}

void AMMOSelfCharacter::SetGameplayDebug(bool bEnabled)
{
	bGameplayDebug = bEnabled;
	if (!bEnabled && DebugLines) DebugLines->Flush();
}

void AMMOSelfCharacter::UpdateGameplayDebug(const TArray<FVector2D>& Path)
{
	if (DebugLines && !DebugLines->BatchedLines.IsEmpty()) DebugLines->Flush();
	if (!bGameplayDebug) return;
	if (!DebugLines)
	{
		DebugLines = NewObject<ULineBatchComponent>(this);
		DebugLines->RegisterComponent();
		DebugLines->SetComponentTickEnabled(false);
	}
	FVector Start = GetActorLocation();
	Start.Z += 2.0 - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (auto* Session = GetGameInstance()->GetSubsystem<UGameClientSubsystem>()) Session->DrawSkillAreas(GetWorld(), *DebugLines, Start.Z);
	// 풀과 나무에 가리지 않게 맨 위에 그린다.
	for (const FVector2D& Point : Path)
	{
		const FVector End(Point, Start.Z);
		DebugLines->DrawLine(Start, End, FLinearColor::Green, SDPG_Foreground, 6.f, -1.f);
		Start = End;
	}
}

void AMMOSelfCharacter::SetDead(bool isDead)
{
	SlashAnimation->SetDead(isDead);
}
void AMMOSelfCharacter::UpdateLocomotion(double VX, double VY)
{
	if (SlashAnimation->IsDead())
	{
		return;
	}
	const FVector Velocity(VX, VY, 0);
	SlashAnimation->UpdateSpeed(Velocity.Size());
	CharacterLocomotion::UpdateSpeed(*GetMesh(), Velocity.Size());
	if (!Velocity.IsNearlyZero())
	{
		const FTransform& Parent = GetMesh()->GetAttachParent()->GetComponentTransform();
		const FVector Local = Parent.InverseTransformVectorNoScale(Velocity);
		GetMesh()->SetRelativeRotation(FRotator(0, Local.Rotation().Yaw - 90, 0));
	}
}
