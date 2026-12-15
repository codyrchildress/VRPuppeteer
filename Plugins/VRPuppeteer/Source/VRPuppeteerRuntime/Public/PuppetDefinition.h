// VRPuppeteer — puppet contract output and the per-character definition that maps it onto a real rig.
// Profiles and the puppet layer only speak contract names (Jaw, Blink_L, Arm_R_IK, ...). A UPuppetDefinition says
// which real Control Rig control each contract name drives, how, and over what range, so rigs never need renaming.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "PuppetDefinition.generated.h"

class UMeshDeformer;

/** Contract names the puppet component itself produces. */
namespace PuppetContracts
{
	/** Float, 0 = feet walking on the ground, 1 = legs floating. */
	inline const FName Airborne(TEXT("Airborne"));
	/** Transform: translation = the root's horizontal velocity, world cm/s. */
	inline const FName WalkVelocity(TEXT("Walk_Velocity"));
	/** Transform: the ground point below the root (world), Z axis along the ground normal; absent when none. */
	inline const FName Ground(TEXT("Ground"));
	/** Transform: the point the eyes converge on, rig component space. */
	inline const FName EyeTarget(TEXT("Eye_Target"));
	/** Floats, -1..1: where the eyes look across the character's look range, in head space (Look eye mode). */
	inline const FName EyeLookX(TEXT("Eye_Look_X"));
	inline const FName EyeLookY(TEXT("Eye_Look_Y"));
	/** Floats, -1..1: additive eye dart; mappings plus micro-saccades. */
	inline const FName EyeOffsetX(TEXT("Eye_Offset_X"));
	inline const FName EyeOffsetY(TEXT("Eye_Offset_Y"));
	/** Floats, 0..1: lid close; mappings plus the automatic blink. */
	inline const FName BlinkL(TEXT("Blink_L"));
	inline const FName BlinkR(TEXT("Blink_R"));
	/** Float, 1 = neutral: squash / stretch along Squash_Axis. */
	inline const FName Squash(TEXT("Squash"));
	/** Transform: translation = the unit squash axis, mesh component space. */
	inline const FName SquashAxis(TEXT("Squash_Axis"));
	/**
	 * Floats, degrees (face capture): turn the Head contract about the character's own head axes, from its pose
	 * when the turn started. + yaw = toward the character's left, + pitch = up, + roll = the top of the head toward its
	 * left. Read by the puppet itself; a hand holding the head wins.
	 */
	inline const FName HeadYaw(TEXT("Head_Yaw"));
	inline const FName HeadPitch(TEXT("Head_Pitch"));
	inline const FName HeadRoll(TEXT("Head_Roll"));
	/** Transform: the head (e.g. the modular neck's Neck/End IK); grab points and Head_Yaw / _Pitch / _Roll drive it. */
	inline const FName Head(TEXT("Head"));
}

/** One puppet's resolved output for one tick, in puppet-contract terms. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetControlFrame
{
	GENERATED_BODY()

	/** Seconds since the input component started; copied from the input frame this was resolved from. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	double Timestamp = 0.0;

	/** Input frame number this was resolved from, for latency measurement. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	int64 InputFrameNumber = 0;

	/** Float contract values, e.g. Jaw (0..1), Brow_L (-1..1), Squash (1 = neutral). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	TMap<FName, float> Floats;

	/** Transform contract values, e.g. Body, Arm_L_IK, Eye_Target. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	TMap<FName, FTransform> Transforms;
};

/** How a float contract value is written to its rig control. */
UENUM(BlueprintType)
enum class EPuppetRigValueKind : uint8
{
	/** A float control: the mapped value is set directly. */
	Float,
	/** A transform or rotator control: the mapped value (degrees) is added to the control's rest pitch (about local Y). */
	RotationPitch,
	/** A transform or rotator control: the mapped value (degrees) is added to the control's rest yaw (about local Z). */
	RotationYaw,
	/** A transform or rotator control: the mapped value (degrees) is added to the control's rest roll (about local X). */
	RotationRoll,
	/** A transform control driven by a transform contract (e.g. Arm_R_IK), set in the rig component's space. The range fields are ignored. */
	Transform,
	/** A transform or position control: the mapped value (cm, in the control's local space) is added to its rest X translation. */
	TranslationX,
	/** As TranslationX, along local Y. */
	TranslationY,
	/** As TranslationX, along local Z. */
	TranslationZ
};

/**
 * Maps one contract name onto one real rig control. A contract can have several bindings (e.g. Blink_L moves six lid
 * controls), and several contracts can drive the same control: rotation and translation offsets on one control add up.
 */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetControlBinding
{
	GENERATED_BODY()

	/** Puppet contract name this binding consumes, e.g. Jaw. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	FName ContractName;

	/** The rig's real control name, including any module namespace, e.g. Face/jaw. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	FName RigControl;

	/** How the mapped value is written to the control. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	EPuppetRigValueKind ValueKind = EPuppetRigValueKind::Float;

	/** Contract value that maps to RigMin. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Range")
	float ContractMin = 0.f;

	/** Contract value that maps to RigMax. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Range")
	float ContractMax = 1.f;

	/** Rig value at ContractMin (degrees for rotation kinds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Range")
	float RigMin = 0.f;

	/** Rig value at ContractMax (degrees for rotation kinds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Range")
	float RigMax = 1.f;

	/** Clamp the contract value to ContractMin..ContractMax before mapping. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Range")
	bool bClamp = true;

	/** A bool control set to true whenever this contract is driven, e.g. an arm's IK/FK switch for Arm_R_IK. None = none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	FName EnableBoolWhileDriven;

	/** Contract value -> rig value. */
	float MapToRig(float ContractValue) const;
};

/** A grab point the puppet component creates on the character's mesh when play starts. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetGrabPointSpec
{
	GENERATED_BODY()

	/** Bone or socket to attach to. None = the mesh's origin. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Grab")
	FName Bone;

	/** Offset from the bone, in the bone's space, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Grab")
	FVector Offset = FVector::ZeroVector;

	/** Grabbing this point moves the whole puppet. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Grab")
	bool bIsRoot = false;

	/** Contract transform driven while held (non-root points), e.g. Arm_R_IK or Head. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Grab")
	FName Contract;

	/** Grab radius, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Grab", meta = (ClampMin = 1, ClampMax = 200))
	float Radius = 12.f;
};

/** Bake: a rig control that follows one bone's recorded pose while the legs float (the ragdoll). */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetFloatLegControl
{
	GENERATED_BODY()

	/** The ragdolled bone whose drawn pose is recorded, e.g. thigh_l. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Bake")
	FName Bone;

	/** The control keyed to it (component-space pose, converted to the control's local value), e.g. an FK control. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Bake")
	FName Control;
};

/** Per-character data: which rig, which controls, and the Live Link subject name for the Live Link driver. */
UCLASS(BlueprintType)
class VRPUPPETEERRUNTIME_API UPuppetDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Name shown in debug output and used to build the Live Link subject name. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet")
	FName PuppetName = TEXT("Puppet");

	/** Contract name -> rig control bindings. A contract name with no binding is skipped, with one warning per session. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet")
	TArray<FPuppetControlBinding> Controls;

	/** Grab points created on the character's mesh at play start (root, head, hands, ...). Characters can also place UPuppetGrabPoint components by hand. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Grab")
	TArray<FPuppetGrabPointSpec> GrabPoints;

	/** Eyes: the head bone the look range turns with (its rest-pose orientation is "straight ahead"). None = the actor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Eyes")
	FName EyeBone = TEXT("head");

	/** Eyes: bones whose midpoint is where the gaze starts, e.g. eye_l, eye_r. Empty = EyeBone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Eyes")
	TArray<FName> EyeCenterBones;

	/**
	 * Eyes: the look range from straight ahead, degrees: X = left / right (each way), Y = up, Z = down. Eye_Look
	 * +-1 reaches its edges, and every eye target is kept inside it, so the eyes never turn into the head.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Eyes")
	FVector EyeLookRange = FVector(35.f, 25.f, 25.f);

	/**
	 * Squash: the volume-preserving squash deformer (DG_PuppetSquash), set as the mesh component's Mesh Deformer while
	 * the puppet drives. The puppet sets its Squash / Axis / Pivot variables every frame. Deformers the character's rig
	 * adds (Control Rig's Add Deformer) still run after it. None = no squash on this character.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Squash")
	TObjectPtr<UMeshDeformer> SquashDeformer;

	/** Squash: the point the body squashes toward, a bone (its position each frame). None = the mesh origin (the feet). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Squash")
	FName SquashPivotBone;

	/**
	 * Bake: while the legs floated, key their simulated pose onto these controls (parents before
	 * children), so Sequencer playback shows the live swing. Empty = the legs take the rig's own pose in playback.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Bake")
	TArray<FPuppetFloatLegControl> FloatLegControls;

	/** Bake: bool controls (e.g. each leg's IK/FK switch) keyed to FloatLegSwitchValue while the legs float, back to their rest value otherwise. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Bake")
	TArray<FName> FloatLegSwitches;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Bake")
	bool FloatLegSwitchValue = false;

	/** Live Link subject the Live Link driver publishes. None = "Puppet_<PuppetName>". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Live Link")
	FName LiveLinkSubjectName;

	UFUNCTION(BlueprintPure, Category = "Puppet")
	FName GetLiveLinkSubjectName() const;

	/** The first binding for a contract name (transform contracts use one control). */
	const FPuppetControlBinding* FindBinding(FName ContractName) const;

	/** Every binding for a contract name, in order. */
	void FindBindings(FName ContractName, TArray<const FPuppetControlBinding*>& Out) const;
};
