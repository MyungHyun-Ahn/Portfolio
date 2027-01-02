#include "SlashAnimation.h"
#include "Animation/AnimSequence.h"
#include "CharacterLocomotion.h"
#include "TimerManager.h"
#include "Engine/World.h"

USlashAnimation::USlashAnimation()
{
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Clip(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01"));
	Attack = Clip.Object;
	static ConstructorHelpers::FObjectFinder<UAnimSequence> deathClip(
		TEXT("/Game/Characters/Mannequins/Anims/Death/MM_Death_Front_02.MM_Death_Front_02"));
	m_pDeath = deathClip.Object;
}

void USlashAnimation::UpdateSpeed(double Speed)
{
	MovementSpeed = Speed;
}

void USlashAnimation::Play(FVector Direction)
{
	if (m_isDead)
	{
		return;
	}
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

void USlashAnimation::SetDead(bool isDead, bool isSpawn)
{
	if (isDead == m_isDead && !(isSpawn && isDead))
	{
		return;
	}
	Mesh = GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
	auto* pNode = Mesh ? Mesh->GetSingleNodeInstance() : nullptr;
	if (!pNode)
	{
		return;
	}
	// 베기가 끝나는 타이머가 사망 동작을 대기로 덮지 않게 한다.
	GetWorld()->GetTimerManager().ClearTimer(EndTimer);
	Mesh->OnTickPose.RemoveAll(this);
	MovementSpeed = 0.;
	if (!m_isDead)
	{
		m_standingTransform = Mesh->GetRelativeTransform();
	}
	m_isDead = isDead;
	if (!isDead)
	{
		Mesh->SetRelativeTransform(m_standingTransform);
		ResumeLocomotion();
		return;
	}
	pNode->SetAnimationAsset(m_pDeath, false);
	pNode->SetPlaying(false);
	m_fallSeconds = 0.f;
	if (isSpawn)
	{
		// 죽은 채 시야에 들어온 사람은 쓰러지는 과정을 다시 보여 주지 않는다.
		applyFall(1.f);
		return;
	}
	Mesh->OnTickPose.AddUObject(this, &USlashAnimation::advanceFall);
}
void USlashAnimation::advanceFall(USkinnedMeshComponent*, float deltaSeconds, bool)
{
	constexpr float kFallSeconds = .72f;
	m_fallSeconds = FMath::Min(m_fallSeconds + deltaSeconds, kFallSeconds);
	applyFall(m_fallSeconds / kFallSeconds);
	if (m_fallSeconds >= kFallSeconds)
	{
		Mesh->OnTickPose.RemoveAll(this);
	}
}
void USlashAnimation::applyFall(float progress)
{
	// 원본은 비틀거리며 걸어가다 끝난다. 30fps의 7번째 프레임까지 쓰고 메시만 옆으로 눕힌다.
	// 이 자세에서 머리와 골반이 바닥에 닿도록 몸의 기울기와 발 위치를 맞춘다.
	constexpr float kPoseSeconds = 7.f / 30.f;
	constexpr double kRollDegrees = 103.;
	const FVector footOffsetCm(-60., 0., 29.);
	const double roll = FMath::SmoothStep(0., 1., double(progress) * progress);
	const FQuat tilt(FVector::RightVector, FMath::DegreesToRadians(kRollDegrees * roll));
	Mesh->GetSingleNodeInstance()->SetPosition(kPoseSeconds * progress, false);
	const FVector positionCm = m_standingTransform.TransformPosition(footOffsetCm * roll);
	Mesh->SetRelativeLocationAndRotation(positionCm, m_standingTransform.GetRotation() * tilt);
}
