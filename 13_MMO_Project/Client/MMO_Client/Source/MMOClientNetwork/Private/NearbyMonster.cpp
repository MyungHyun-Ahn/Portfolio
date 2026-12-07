#include "NearbyMonster.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Styling/CoreStyle.h"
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
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(GetRootComponent());
	// 메시는 +Y를 보고 만들어져 있다. 주변 캐릭터와 같이 돌려 +X를 보게 한다.
	Body->SetRelativeRotation(FRotator(0, -90, 0));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Placeholder = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Placeholder"));
	Placeholder->SetupAttachment(GetRootComponent());
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Placeholder->SetStaticMesh(Cube.Object);
	Placeholder->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Placeholder->SetVisibility(false);
	NameLabel = CreateDefaultSubobject<UWidgetComponent>(TEXT("Name"));
	NameLabel->SetupAttachment(GetRootComponent());
	NameLabel->SetWidgetSpace(EWidgetSpace::Screen);
	NameLabel->SetDrawAtDesiredSize(true);
	NameLabel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ANearbyMonster::SetAppearance(USkeletalMesh* Mesh, float Scale, const FText& Name)
{
	float HeightCm = PlaceholderSizeCm * Scale;
	Body->SetSkeletalMeshAsset(Mesh);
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
	NameLabel->SetRelativeLocation(FVector(0, 0, HeightCm + LabelGapCm));
	NameLabel->SetSlateWidget(SNew(STextBlock).Text(Name).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
		.ColorAndOpacity(FLinearColor::White).ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor::Black));
}
