#include "MMOSelfCharacter.h"
#include "CharacterLocomotion.h"
#include "SlashAnimation.h"
#include "Engine/GameInstance.h"
#include "GameLoginSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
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

	CameraPivot = CreateDefaultSubobject<USceneComponent>(TEXT("CameraPivot"));
	CameraPivot->SetupAttachment(GetRootComponent());
	const FRotator DefaultView(-21, 0, 0);
	CameraPivot->SetRelativeRotation(DefaultView);
	auto* Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("EntryCamera"));
	Camera->SetupAttachment(CameraPivot);
	// Pull back along the optical axis: leave room below the feet without shifting the center pick.
	constexpr double PullbackCm = 350.0;
	Camera->SetRelativeLocation(DefaultView.UnrotateVector(FVector(-420, 0, 420)) - FVector::ForwardVector * PullbackCm);
}

void AMMOSelfCharacter::SetGameplayDebug(bool bEnabled)
{
	bGameplayDebug = bEnabled;
	if (!bEnabled && DebugLines) DebugLines->Flush();
}

void AMMOSelfCharacter::UpdateGameplayDebug(const TOptional<FVector2D>& Destination)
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
	if (auto* Login = GetGameInstance()->GetSubsystem<UGameLoginSubsystem>()) Login->DrawSkillAreas(GetWorld(), *DebugLines, Start.Z);
	if (Destination.IsSet()) DebugLines->DrawLine(Start, FVector(Destination.GetValue(), Start.Z), FLinearColor::Green, SDPG_World, 2.f, -1.f);
}

void AMMOSelfCharacter::ApplyLook(double X, double Y)
{
	FRotator Orbit = CameraPivot->GetRelativeRotation();
	Orbit.Yaw += X * YawSensitivity;
	Orbit.Pitch = FMath::Clamp(Orbit.Pitch + Y * PitchSensitivity, double(MinPitch), double(MaxPitch));
	CameraPivot->SetRelativeRotation(Orbit);
}

void AMMOSelfCharacter::UpdateLocomotion(double VX, double VY)
{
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
