// VRPuppeteer — maps physical tracking space to a virtual stage.
// In VR it is usually identity at the pawn. In monitor mode it sits in front of the shot camera and
// StageScale lets a desk-sized arm motion cover a set.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PuppetStage.generated.h"

UCLASS(Blueprintable)
class VRPUPPETEERRUNTIME_API APuppetStage : public AActor
{
	GENERATED_BODY()

public:
	APuppetStage();

	/** Uniform scale from tracking-space distances to stage distances. 1 = life size; 4 = 10 cm of hand motion moves 40 cm on stage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Stage", meta = (ClampMin = 0.01, ClampMax = 100))
	float StageScale = 1.f;

	/** Stage space to world space: this actor's location and yaw, unscaled. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Stage")
	FTransform GetStageToWorld() const;

private:
	UPROPERTY(VisibleAnywhere, Category = "Puppet|Stage")
	TObjectPtr<class USceneComponent> Root;

#if WITH_EDITORONLY_DATA
	UPROPERTY(VisibleAnywhere, Category = "Puppet|Stage")
	TObjectPtr<class UArrowComponent> Arrow;
#endif
};
