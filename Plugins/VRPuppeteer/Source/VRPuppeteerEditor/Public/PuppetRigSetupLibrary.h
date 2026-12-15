// VRPuppeteer — measurements for building a puppet's reading rig from its mesh. Used by the rig scripts
// (Content/Python/puppet_starter_rig.py) where the skeleton alone does not say enough, e.g. lids whose bones all sit at
// the eye centre and close by turning.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PuppetRigSetupLibrary.generated.h"

class USkeletalMesh;

UCLASS()
class VRPUPPETEEREDITOR_API UPuppetRigSetupLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * How far an upper lid turns about the eye centre to close, from the skin: the vertices weighted (at least
	 * MinWeight) to UpperLidBone and to LowerLidBone are placed around Pivot in the plane through both groups' centres,
	 * the upper lid's margin (its vertex nearest the lower lid) and the lower lid's margin are found, and the turn from
	 * one margin to the other is returned.
	 * @param OutAxis   The turn axis in Pivot's rest (local) space; a positive turn about it closes the lid.
	 * @param OutAngle  Degrees from the open upper margin to the lower margin; 0 when it could not be measured.
	 * @return What was measured, or why not. (A report, not a bool: Python drops a bool function's outputs when it fails.)
	 */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Rig Setup")
	static FString MeasureLidClosure(USkeletalMesh* Mesh, FName Pivot, FName UpperLidBone, FName LowerLidBone, FVector& OutAxis, float& OutAngle, float MinWeight = 0.3f);
};
