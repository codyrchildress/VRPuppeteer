// VRPuppeteer — drop one in a level to puppeteer in the level editor without pressing Play (monitor mode).
// Runs a monitor-front-end UPuppetInputComponent outside Play only (Play uses the pawn's input), reading poses from
// Live Link XR and buttons through Enhanced Input's editor subsystem. Launch the editor with -xrtrackingonly.
// A text panel on the actor shows the live input and every driving puppet's status.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PuppetEditorInputHost.generated.h"

class UPuppetInputComponent;
class UTextRenderComponent;

UCLASS()
class VRPUPPETEERRUNTIME_API APuppetEditorInputHost : public AActor
{
	GENERATED_BODY()

public:
	APuppetEditorInputHost();

	/** Show the readout panel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Debug")
	bool bShowReadout = true;

	/** Seconds between readout refreshes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Debug", meta = (ClampMin = 0, ClampMax = 1))
	float ReadoutRefreshInterval = 0.1f;

	UFUNCTION(BlueprintPure, Category = "Puppet")
	UPuppetInputComponent* GetPuppetInput() const { return PuppetInput; }

	/** Re-anchor the monitor stage in front of the editor camera: hold both controllers side by side, facing the screen, then press. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Puppet")
	void Recenter();

	/** Draw each tracked controller (sphere + axes) in the level viewport outside Play. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Debug")
	bool bDrawHands = true;

	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<UPuppetInputComponent> PuppetInput;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet|Debug")
	TObjectPtr<UTextRenderComponent> Readout;

private:
	float ReadoutTimer = 0.f;
};
