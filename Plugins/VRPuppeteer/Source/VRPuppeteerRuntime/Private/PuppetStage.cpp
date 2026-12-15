#include "PuppetStage.h"

#include "Components/ArrowComponent.h"
#include "Components/SceneComponent.h"

APuppetStage::APuppetStage()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

#if WITH_EDITORONLY_DATA
	Arrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	if (Arrow)
	{
		Arrow->SetupAttachment(Root);
		Arrow->ArrowSize = 2.f;
		Arrow->ArrowColor = FColor(255, 140, 0);
	}
#endif
}

FTransform APuppetStage::GetStageToWorld() const
{
	// Origin and yaw only: pitch, roll and actor scale never leak into stage space.
	return FTransform(FRotator(0.f, GetActorRotation().Yaw, 0.f), GetActorLocation(), FVector::OneVector);
}
