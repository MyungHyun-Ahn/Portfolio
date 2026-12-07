#include "Placement/MMOSpawnerActor.h"
#include "Components/DrawSphereComponent.h"

AMMOSpawnerActor::AMMOSpawnerActor()
{
#if WITH_EDITORONLY_DATA
	RadiusPreview = CreateEditorOnlyDefaultSubobject<UDrawSphereComponent>(TEXT("RadiusPreview"));
	if (RadiusPreview)
	{
		RadiusPreview->SetupAttachment(GetRootComponent());
		RadiusPreview->SetSphereRadius(0.f);
		RadiusPreview->ShapeColor = FColor::Orange;
		RadiusPreview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
#endif
}

#if WITH_EDITOR
void AMMOSpawnerActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// 속성을 고치거나 액터를 옮길 때마다 불린다. 반경 표시를 속성 값에 맞춘다. 액터 스케일은 반경에 반영하지 않는다.
	if (RadiusPreview)
	{
		RadiusPreview->SetAbsolute(false, false, true);
		RadiusPreview->SetSphereRadius(static_cast<float>(RadiusCm));
	}
}
#endif
