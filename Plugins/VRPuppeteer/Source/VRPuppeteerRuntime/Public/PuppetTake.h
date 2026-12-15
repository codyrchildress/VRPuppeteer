// VRPuppeteer — a recorded take. The system records its own data first; baking to Sequencer is a separate step
// (VRPuppeteerEditor: UPuppetTakeBakeLibrary), so recording never depends on Take Recorder's Control Rig support.
// A take holds the raw input stream (for re-perform), the stage / camera path, the profile stack over time, and per
// puppet the resolved contract frames plus what the bake needs to match the live take: the actor's transform, the
// squash, and the floating legs' simulated pose.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "PuppetInputTypes.h"
#include "PuppetTake.generated.h"

class UPuppetDefinition;
class UPuppetProfile;
class USkeletalMesh;

/** One puppet at one recorded tick. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetTakePuppetFrame
{
	GENERATED_BODY()

	/** Seconds since the take started. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	double Time = 0.0;

	/** The actor's world transform (the root, carried by a hand or walking). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	FTransform ActorTransform;

	/** The resolved float contracts sent to the rig this tick. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	TMap<FName, float> Floats;

	/** The resolved transform contracts (rig component space). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	TMap<FName, FTransform> Transforms;

	/** Squash (1 = neutral) and its axis, mesh component space: what the squash deformer showed. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	float Squash = 1.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	FVector SquashAxis = FVector::UpVector;

	/** 0 = feet walking, 1 = legs floating. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	float Airborne = 0.f;

	/** While the legs simulate (the floating-leg ragdoll): the drawn pose of the track's LegBones, mesh component space. Empty otherwise. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	TArray<FTransform> LegPose;
};

/** One puppet's part of a take. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetTakePuppetTrack
{
	GENERATED_BODY()

	/** The puppet actor's label in the level (matched by re-perform). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	FString ActorLabel;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	TSoftObjectPtr<UPuppetDefinition> Definition;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	TSoftObjectPtr<USkeletalMesh> Mesh;

	/** The Control Rig asset the puppet ran (e.g. CR_MyCharacter). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	TSoftObjectPtr<UObject> RigAsset;

	/** The bones LegPose lists, in order (the ragdolled leg bones). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	TArray<FName> LegBones;

	/** The iPhone face drove this puppet when the take started; re-perform starts it the same way. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	bool bFaceLiveAtStart = false;

	/** The held face (Hold Pose contracts) when the take started; re-perform starts from it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	TMap<FName, float> HeldPoseAtStart;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	TArray<FPuppetTakePuppetFrame> Frames;
};

/** The profile stack changed (base switch, overlay pushed or popped). */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetTakeStackChange
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	double Time = 0.0;

	/** e.g. "Hand Puppet + Face Detail (L.B)". */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	FString Stack;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	TSoftObjectPtr<UPuppetProfile> BaseProfile;
};

/** A hand that was locked on when the take started: re-perform locks it on again. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetTakeHandLock
{
	GENERATED_BODY()

	/** 0 left, 1 right. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	int32 Hand = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	FString ActorLabel;

	/** None = the root; else the contract the hand held (e.g. Arm_R_IK). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	FName Contract;
};

/** A recorded take: /Game/PuppetTakes/<TakeName>. */
UCLASS(BlueprintType)
class VRPUPPETEERRUNTIME_API UPuppetTakeAsset : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	FString TakeName;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	FDateTime RecordedAt;

	/** Length, seconds. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	double Duration = 0.0;

	/** The engine's average frame rate during the take. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	float FrameRate = 0.f;

	/** The raw input stream, verbatim (stage space), one per engine tick. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take|Input")
	TArray<FPuppetInputFrame> InputFrames;

	/** Seconds since the take started, per input frame. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take|Input")
	TArray<double> InputTimes;

	/** Stage space -> world, per input frame (monitor mode's stage moves with the camera). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take|Input")
	TArray<FTransform> StageToWorld;

	/** The view camera, per input frame (stick walk is relative to it). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take|Input")
	TArray<FTransform> View;

	/** The take was made in monitor mode (the stage hung in front of the camera). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take|Input")
	bool bMonitorStage = false;

	/** Per input frame: camera mode was on (the sticks flew the camera, not the puppets). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take|Input")
	TArray<bool> CameraMode;

	/** The profile stack over time. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	TArray<FPuppetTakeStackChange> Stack;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	TArray<FPuppetTakePuppetTrack> Puppets;

	/** Hands locked on when the take started. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	TArray<FPuppetTakeHandLock> LocksAtStart;

	/** Re-performed takes: the take they were made from, and the base profile used. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	FString SourceTake;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Take")
	FString ReperformProfile;

	/** The input frame at or just before Time (clamped to the take). */
	int32 FindInputFrame(double Time) const;
};
