// VRPuppeteer — Control Rig nodes for the reading side of a puppet rig (a starter rig's pieces). Generic, so
// they graft into any character rig: aim an eye at a target keeping its rest angle, and close an eyelid over the eye.
// Used by the starter rigs (Content/Python/puppet_starter_rig.py).

#pragma once

#include "CoreMinimal.h"
#include "Units/RigUnit.h"
#include "PuppetRigUnits.generated.h"

/**
 * Turn an item (an eye) toward a target item (an aim control), keeping its rest offset: at rest the target sits where
 * the item already looks, so the item keeps its rest orientation (e.g. outward-splayed eyes stay splayed), and the
 * item turns by however much the direction to the target turns from there.
 */
USTRUCT(meta = (DisplayName = "Puppet Aim At", Category = "VR Puppeteer", Keywords = "Eye,Look,Aim", NodeColor = "0.3 0.7 0.3"))
struct VRPUPPETEERRUNTIME_API FRigUnit_PuppetAimAt : public FRigUnitMutable
{
	GENERATED_BODY()

	RIGVM_METHOD()
	virtual void Execute() override;

	/** The item to turn, e.g. eye_l. */
	UPROPERTY(meta = (Input))
	FRigElementKey Item = FRigElementKey(NAME_None, ERigElementType::Bone);

	/** The item to look at, e.g. the Eye Aim control. */
	UPROPERTY(meta = (Input))
	FRigElementKey Target = FRigElementKey(NAME_None, ERigElementType::Control);

	/** The point the direction is measured from (e.g. the midpoint between the eyes as a null), or none for Item itself. */
	UPROPERTY(meta = (Input))
	FRigElementKey Origin = FRigElementKey(NAME_None, ERigElementType::Bone);

	UPROPERTY(meta = (Input, UIMin = 0, UIMax = 1))
	float Weight = 1.f;
};

/**
 * Close an eyelid: swing the lid items about the eye centre (Pivot) by Angle x Amount about Axis (in the eye centre's
 * own space, so it follows the head turning). Lid bones that sit at the eye centre just turn; ones off it also move
 * around it. The rig scripts measure Axis and Angle from the skin (UPuppetRigSetupLibrary::MeasureLidClosure), so
 * Amount 1 brings the upper lid's margin onto the lower one's.
 */
USTRUCT(meta = (DisplayName = "Puppet Close Lid", Category = "VR Puppeteer", Keywords = "Blink,Eyelid", NodeColor = "0.3 0.7 0.3"))
struct VRPUPPETEERRUNTIME_API FRigUnit_PuppetCloseLid : public FRigUnitMutable
{
	GENERATED_BODY()

	RIGVM_METHOD()
	virtual void Execute() override;

	/** The upper-lid items that swing (bones), each about the eye centre. */
	UPROPERTY(meta = (Input))
	TArray<FRigElementKey> Lids;

	/** The eye centre. */
	UPROPERTY(meta = (Input))
	FRigElementKey Pivot = FRigElementKey(NAME_None, ERigElementType::Bone);

	/** The swing axis in the eye centre's space; a positive turn about it closes the lid. */
	UPROPERTY(meta = (Input))
	FVector Axis = FVector(0.f, 1.f, 0.f);

	/** Degrees the lid turns when fully closed. */
	UPROPERTY(meta = (Input))
	float Angle = 30.f;

	/** 0 = open (rest), 1 = closed. */
	UPROPERTY(meta = (Input, UIMin = 0, UIMax = 1))
	float Amount = 0.f;
};

/**
 * Reach an arm (or any two-bone limb) to a target, starting from the pose the bones are in, so it works whichever way a
 * skeleton's bones point: no axes to set up. With the target at the hand's rest pose, nothing moves.
 */
USTRUCT(meta = (DisplayName = "Puppet Reach", Category = "VR Puppeteer", Keywords = "IK,Arm,Hand,Two Bone", NodeColor = "0.3 0.7 0.3"))
struct VRPUPPETEERRUNTIME_API FRigUnit_PuppetReach : public FRigUnitMutable
{
	GENERATED_BODY()

	RIGVM_METHOD()
	virtual void Execute() override;

	/** The upper bone, e.g. upperarm_l. */
	UPROPERTY(meta = (Input))
	FRigElementKey Upper = FRigElementKey(NAME_None, ERigElementType::Bone);

	/** The middle bone, e.g. lowerarm_l. */
	UPROPERTY(meta = (Input))
	FRigElementKey Lower = FRigElementKey(NAME_None, ERigElementType::Bone);

	/** The end bone, e.g. hand_l. It takes the target's rotation too. */
	UPROPERTY(meta = (Input))
	FRigElementKey End = FRigElementKey(NAME_None, ERigElementType::Bone);

	/** Where the end bone goes, e.g. the Arm L IK control. */
	UPROPERTY(meta = (Input))
	FRigElementKey Target = FRigElementKey(NAME_None, ERigElementType::Control);

	/** Rig space: where the elbow points when the arm is straight at rest and doesn't show which way it bends. */
	UPROPERTY(meta = (Input))
	FVector Bend = FVector(0.f, -1.f, 0.f);
};

/**
 * Drive blendshapes (morph targets) from one number: Amount 0..1 turns on the Positive curves, -1..0 the Negative ones.
 * E.g. a Smile control with the smile shapes in Positive and the frown shapes in Negative.
 */
USTRUCT(meta = (DisplayName = "Puppet Drive Shapes", Category = "VR Puppeteer", Keywords = "Morph,Blendshape,Curve", NodeColor = "0.3 0.7 0.3"))
struct VRPUPPETEERRUNTIME_API FRigUnit_PuppetDriveShapes : public FRigUnitMutable
{
	GENERATED_BODY()

	RIGVM_METHOD()
	virtual void Execute() override;

	UPROPERTY(meta = (Input))
	TArray<FName> Positive;

	UPROPERTY(meta = (Input))
	TArray<FName> Negative;

	UPROPERTY(meta = (Input, UIMin = -1, UIMax = 1))
	float Amount = 0.f;

	/** Add to what the curves already have, so several controls can share a shape. Off: overwrite (clears at Amount 0). */
	UPROPERTY(meta = (Input))
	bool bAdd = false;
};
