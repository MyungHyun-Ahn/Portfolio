#pragma once

#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace.h"
#include "Components/SkeletalMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace CharacterLocomotion
{
	// Constructor only: serialize the hard reference on the mesh, including for cooking.
	inline void Configure(USkeletalMeshComponent& Mesh)
	{
		static ConstructorHelpers::FObjectFinder<UBlendSpace> Locomotion(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/BS_Idle_Walk_Run.BS_Idle_Walk_Run"));
		Mesh.SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Mesh.AnimationData.AnimToPlay = Locomotion.Object;
	}

	inline void UpdateSpeed(USkeletalMeshComponent& Mesh, double Speed)
	{
		if (auto* Node = Mesh.GetSingleNodeInstance()) Node->SetBlendSpacePosition(FVector(0, Speed, 0));
	}

	inline void Update(USkeletalMeshComponent& Mesh, double VX, double VY)
	{
		auto* Node = Mesh.GetSingleNodeInstance();
		if (!Node) return;
		const FVector Velocity(VX, VY, 0);
		// Forward samples: the mesh faces travel independently of the actor/camera/label.
		if (!Velocity.IsNearlyZero()) Mesh.SetRelativeRotation(FRotator(0, Velocity.Rotation().Yaw - 90., 0));
		Node->SetBlendSpacePosition(FVector(0, Velocity.Size(), 0));
	}
}
