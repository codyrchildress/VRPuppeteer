// VRPuppeteer — what a baked take plays back on (spawnable copies). A skeletal mesh that Sequencer
// drives with a Control Rig track (the character's rig, keyed from the take) and a transform track, plus keyable
// squash properties: nothing runs the puppet component in playback, so this actor sets the squash deformer's
// variables itself every frame, in Sequencer and in Play.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PuppetPlaybackActor.generated.h"

class USkeletalMeshComponent;

namespace PuppetSquash
{
	/** Set DG_PuppetSquash's Squash / Axis / Pivot variables on the mesh's deformer instance. False if it has none (yet). */
	VRPUPPETEERRUNTIME_API bool SetDeformerVariables(USkeletalMeshComponent* Mesh, float Squash, const FVector& Axis, const FVector& Pivot);
}

UCLASS(Blueprintable)
class VRPUPPETEERRUNTIME_API APuppetPlaybackActor : public AActor
{
	GENERATED_BODY()

public:
	APuppetPlaybackActor();

	/** Squash, 1 = neutral (keyed from the take). */
	UPROPERTY(EditAnywhere, Interp, BlueprintReadWrite, Category = "Puppet|Squash")
	float Squash = 1.f;

	/** The squash axis, mesh component space (keyed from the take). */
	UPROPERTY(EditAnywhere, Interp, BlueprintReadWrite, Category = "Puppet|Squash")
	float SquashAxisX = 0.f;

	UPROPERTY(EditAnywhere, Interp, BlueprintReadWrite, Category = "Puppet|Squash")
	float SquashAxisY = 0.f;

	UPROPERTY(EditAnywhere, Interp, BlueprintReadWrite, Category = "Puppet|Squash")
	float SquashAxisZ = 1.f;

	/** The bone the body squashes toward; None = the mesh origin (the feet). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Squash")
	FName SquashPivotBone;

	/** The take and puppet this was baked from (for reference). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	FString BakedFrom;

	UFUNCTION(BlueprintPure, Category = "Puppet")
	USkeletalMeshComponent* GetMesh() const { return Mesh; }

	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<USkeletalMeshComponent> Mesh;
};
