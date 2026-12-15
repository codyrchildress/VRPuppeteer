// VRPuppeteer — a place on a character that a hand can grab (root, head, hands, ...).
// Attach it to the mesh (optionally at a bone or socket). A root point moves the whole puppet; any other point drives
// its ContractName (e.g. Arm_R_IK, Head) through the puppet definition while held.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "PuppetGrabPoint.generated.h"

class UPuppetComponent;

UCLASS(ClassGroup = (Puppet), meta = (BlueprintSpawnableComponent))
class VRPUPPETEERRUNTIME_API UPuppetGrabPoint : public USceneComponent
{
	GENERATED_BODY()

public:
	UPuppetGrabPoint();

	/** Grabbing this point moves the whole puppet (its actor). Otherwise it drives ContractName. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Grab")
	bool bIsRoot = false;

	/** Contract transform this point drives while held, e.g. Arm_R_IK or Head. Ignored for the root point. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Grab")
	FName ContractName;

	/** Grab radius, cm. A hand grabs it when the hand's grab sphere overlaps this sphere. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Grab", meta = (ClampMin = 1, ClampMax = 200))
	float Radius = 15.f;

	/** Draw this point's sphere while playing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Debug")
	bool bDrawDebug = true;

	/** The puppet this point belongs to (the UPuppetComponent on the same actor). */
	UFUNCTION(BlueprintPure, Category = "Puppet|Grab")
	UPuppetComponent* GetPuppet() const;

	/** Every registered grab point in a world. */
	static void GetAll(const UWorld* World, TArray<UPuppetGrabPoint*>& Out);

	virtual void OnRegister() override;
	virtual void OnUnregister() override;
};

/** Grab math, kept free of actors so it can be tested directly. All transforms are world space. */
struct VRPUPPETEERRUNTIME_API FPuppetGrabMath
{
	/** Where the held target is, given where the hand and target were when the grab (or last re-capture) happened. */
	static FTransform Follow(const FTransform& Hand, const FTransform& HandAtGrab, const FTransform& TargetAtGrab, bool bClutch, float ClutchScale);

	/**
	 * Does a laser (Origin, unit Direction, Length) pass within SphereRadius + RayRadius of Center? The tolerance also widens
	 * by 1.5 degrees with distance. OutDistance = how far along the laser the closest approach is.
	 */
	static bool RayNearSphere(const FVector& Origin, const FVector& Direction, float Length, const FVector& Center, float SphereRadius, float RayRadius, float& OutDistance);
};
