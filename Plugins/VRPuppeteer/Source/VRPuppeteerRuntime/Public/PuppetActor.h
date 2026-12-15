// VRPuppeteer — a ready-made puppet actor: skeletal mesh + a Control Rig component that runs the character's rig
// onto that mesh + the puppet component. Set the mesh, the rig asset (Rig > Control Rig Asset Reference) and the
// puppet definition. Ticks in the editor too, so puppets respond outside Play.
// Characters with their own Blueprint can instead add a UControlRigComponent and a UPuppetComponent themselves.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PuppetActor.generated.h"

class UControlRigComponent;
class UPuppetComponent;
class USkeletalMeshComponent;

UCLASS(Blueprintable)
class VRPUPPETEERRUNTIME_API APuppetActor : public AActor
{
	GENERATED_BODY()

public:
	APuppetActor();

	/** The Control Rig (or modular rig) asset to run on the mesh. Applied to the Rig component on construction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet", meta = (AllowedClasses = "/Script/ControlRigDeveloper.ControlRigBlueprint,/Script/ControlRig.ControlRigRuntimeAsset"))
	TObjectPtr<UObject> RigAsset;

	/** Map every rig bone and curve onto the mesh when the actor is constructed (in the editor and at spawn). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	bool bMapRigToMesh = true;

	UFUNCTION(BlueprintPure, Category = "Puppet")
	USkeletalMeshComponent* GetMesh() const { return Mesh; }

	UFUNCTION(BlueprintPure, Category = "Puppet")
	UControlRigComponent* GetRig() const { return Rig; }

	UFUNCTION(BlueprintPure, Category = "Puppet")
	UPuppetComponent* GetPuppet() const { return Puppet; }

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<UControlRigComponent> Rig;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<UPuppetComponent> Puppet;

private:
	void FixTickOrder();
	/** Editor: make sure the mesh lists its blendshapes as morph target curves, or the rig can't drive them. */
	void FlagBlendshapes();
};
