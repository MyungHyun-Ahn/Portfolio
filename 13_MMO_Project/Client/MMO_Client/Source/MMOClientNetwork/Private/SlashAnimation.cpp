#include "SlashAnimation.h"
#include "Animation/AnimSequence.h"
#include "CharacterLocomotion.h"
#include "TimerManager.h"

USlashAnimation::USlashAnimation()
{
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Clip(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01"));
	Attack = Clip.Object;
}

void USlashAnimation::UpdateSpeed(double Speed)
{
	MovementSpeed = Speed;
}

void USlashAnimation::Play(FVector Direction)
{
	Mesh = GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
	auto* Node = Mesh ? Mesh->GetSingleNodeInstance() : nullptr;
	if (!Node || !Attack) return;
	if (!Direction.IsNearlyZero()) Mesh->SetWorldRotation(FRotator(0, Direction.Rotation().Yaw - 90., 0));
	Node->SetAnimationAsset(Attack, false);
	Node->PlayAnim(false);
	GetWorld()->GetTimerManager().SetTimer(EndTimer, this, &USlashAnimation::ResumeLocomotion, Attack->GetPlayLength());
}

void USlashAnimation::ResumeLocomotion()
{
	if (auto* Node = Mesh->GetSingleNodeInstance())
	{
		Node->SetAnimationAsset(Mesh->AnimationData.AnimToPlay, true);
		Node->PlayAnim(true);
		CharacterLocomotion::UpdateSpeed(*Mesh, MovementSpeed);
	}
}
