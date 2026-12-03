#include "NearbyCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/SkeletalMesh.h"
#include "UObject/ConstructorHelpers.h"

ANearbyCharacter::ANearbyCharacter()
{
	auto* Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	SetRootComponent(Body);
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Mesh(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	Body->SetSkeletalMeshAsset(Mesh.Object);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NameLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Nickname"));
	NameLabel->SetupAttachment(Body);
	NameLabel->SetRelativeLocation(FVector(0, 0, 195));
	NameLabel->SetHorizontalAlignment(EHTA_Center);
}

void ANearbyCharacter::SetNickname(const wchar_t* Nickname)
{
	NameLabel->SetText(FText::FromString(Nickname));
}
