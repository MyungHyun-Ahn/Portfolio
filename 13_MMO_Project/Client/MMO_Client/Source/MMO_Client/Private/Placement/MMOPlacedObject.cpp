#include "Placement/MMOPlacedObject.h"
#include "Components/BillboardComponent.h"

AMMOPlacedObject::AMMOPlacedObject()
{
	bIsEditorOnlyActor = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
#if WITH_EDITORONLY_DATA
	// 에디터 뷰포트에서 집을 수 있게 아이콘을 붙인다.
	if (auto* Sprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite")))
	{
		Sprite->SetupAttachment(GetRootComponent());
		Sprite->bIsScreenSizeScaled = true;
	}
#endif
}
