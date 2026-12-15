// VRPuppeteer — the per-character puppet component.
// Reads named input channels, turns them into contract values through the profile stack's mappings, and hands the
// resolved FPuppetControlFrame to a swappable rig driver. Also carry and release, the ground states, the
// Airborne / Walk_Velocity / Ground contracts, stick auto-walk and the floating-leg ragdoll,
// eyes (Eye_Target, saccades), the automatic blink and squash (PuppetComponentFace.cpp).
// Runs in Play and, with bDriveInEditor, in the level editor outside Play.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/HitResult.h"
#include "PuppetDefinition.h"
#include "PuppetProfile.h"
#include "PuppetMapping.h"
#include "PuppetComponent.generated.h"

class UControlRigComponent;
class UPuppetInputComponent;
class UPuppetRigDriver;

/** Where the puppet is in its carry / release cycle. EPuppetGroundState is worked out from it. */
UENUM(BlueprintType)
enum class EPuppetCarryState : uint8
{
	/** Not held and resting. */
	Idle,
	/** A hand holds the root. */
	Held,
	/** Released with DropAndLand: falling under gravity. */
	Falling,
	/** Released with HoverInPlace: holding the release pose. */
	Hovering,
	/** Just touched down (DropAndLand / SnapToGround); returns to Idle after LandingTime. */
	Landing
};

/** Where the puppet is relative to the ground. Drives the Airborne contract: 0 walking, 1 floating. */
UENUM(BlueprintType)
enum class EPuppetGroundState : uint8
{
	/** Not held, standing on walkable ground. Feet walk (stick auto-walk moves it). */
	Grounded,
	/** Held with the root within WalkHeight of walkable ground: the feet walk to keep up with the hand. */
	HeldNearGround,
	/** Held higher than that (or nothing walkable below): the legs float. */
	HeldAirborne,
	/** Let go and falling or hovering: the legs float. */
	Released,
	/** Just touched down: the feet come back to the ground. */
	Landing
};

/** Legs-only active ragdoll while floating. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetLegRagdollSettings
{
	GENERATED_BODY()

	/** Simulate the legs while Airborne > 0, blended in by Airborne. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Ragdoll")
	bool bEnabled = true;

	/** The top bone of each leg; it and every body below it simulate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Ragdoll")
	TArray<FName> LegRootBones = { TEXT("thigh_l"), TEXT("thigh_r") };

	/** How hard the simulated legs are pulled back toward the rig's pose (0 = limp). Physical animation, local space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Ragdoll", meta = (ClampMin = 0))
	float OrientationStrength = 200.f;

	/** Damping of the pull toward the rig's pose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Ragdoll", meta = (ClampMin = 0))
	float AngularVelocityStrength = 40.f;

	/** Cap on the pull's torque (0 = no cap). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Ragdoll", meta = (ClampMin = 0))
	float MaxAngularForce = 0.f;
};


UCLASS(ClassGroup = (Puppet), meta = (BlueprintSpawnableComponent))
class VRPUPPETEERRUNTIME_API UPuppetComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPuppetComponent();

	/** Which rig controls each contract name drives on this character. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	TObjectPtr<UPuppetDefinition> Definition;

	/** How the resolved frame reaches the rig (Live Link or direct). */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<UPuppetRigDriver> Driver;


	/** Also drive the rig in the level editor outside Play (needs an input host in the level; see APuppetEditorInputHost). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	bool bDriveInEditor = true;

	/** Testing: ignore input and send OverrideValues instead. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Debug")
	bool bUseOverrideValues = false;

	/** Testing: contract values sent while bUseOverrideValues is set. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Debug")
	TMap<FName, float> OverrideValues;

	/** Character setup: pose the puppet with this contract value instead of input (the panel's test sliders). Never saved with the level, unlike OverrideValues. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Debug")
	void SetTestValue(FName Contract, float Value);
	/** Put every tested contract back to rest, then hand the puppet back to input. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Debug")
	void ClearTestValues();
	bool IsTesting() const { return TestValues.Num() > 0; }
	float GetTestValue(FName Contract) const { const float* V = TestValues.Find(Contract); return V ? *V : 0.f; }

	/** Latency check: contract name whose step changes are timed. None = off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Debug")
	FName LatencyContract = TEXT("Jaw");

	/** Latency check: bone that must visibly respond (read from the rig after each evaluation). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Debug")
	FName LatencyBone = TEXT("jaw");

	/** Release: how far below the puppet to look for ground, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Release", meta = (ClampMin = 10))
	float GroundProbeDistance = 2000.f;

	/** Release: seconds spent in Landing before returning to Idle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Release", meta = (ClampMin = 0, ClampMax = 2))
	float LandingTime = 0.25f;

	/** Release: stand the puppet upright (keep only its yaw) when it lands. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Release")
	bool bUprightOnLanding = true;

	/** Ground: held below this height (root above walkable ground, cm) the feet walk; above it the legs float. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Ground", meta = (ClampMin = 0, ClampMax = 100))
	float WalkHeight = 8.f;

	/** Ground: once walking, the root must rise this much above WalkHeight before the legs float (no flicker at the threshold). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Ground", meta = (ClampMin = 0, ClampMax = 50))
	float WalkHeightHysteresis = 4.f;

	/**
	 * Ground: how far a held puppet's root (its soles) may be pushed below the ground and still walk, crouching, cm.
	 * Deeper than this it counts as floating. Keep it at or under the rig's MaxCollisionHeight (CRM_PuppetLocomotion),
	 * which is how far the feet can be lifted back onto the ground.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Ground", meta = (ClampMin = 0, ClampMax = 200))
	float MaxCrouchDepth = 30.f;

	/** Ground: seconds for Airborne to go fully between 0 (walking) and 1 (floating). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Ground", meta = (ClampMin = 0.01, ClampMax = 2))
	float AirborneBlendTime = 0.2f;

	/** Ground: radius of the sphere traced down for ground, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Ground", meta = (ClampMin = 0.5, ClampMax = 50))
	float GroundProbeRadius = 4.f;

	/** Ground: steepest walkable slope, degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Ground", meta = (ClampMin = 0, ClampMax = 89))
	float WalkableSlope = 50.f;

	/** Locomotion: what makes the feet walk. The base profile's Locomotion settings replace this, StickChannel and MaxWalkSpeed when they override. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Locomotion")
	EPuppetLocomotionSource LocomotionSource = EPuppetLocomotionSource::Both;

	/** Locomotion: 2D channel for stick auto-walk (its .X and .Y are read). Used while this is the puppeteer's last-owned puppet, outside camera mode. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Locomotion", meta = (PuppetChannel = "Stick"))
	FString StickChannel = TEXT("L.Thumbstick");

	/** Locomotion: stick walk speed at full tilt, cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Locomotion", meta = (ClampMin = 1, ClampMax = 1000))
	float MaxWalkSpeed = 80.f;

	/** Locomotion: stick walk acceleration and braking, cm/s². */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Locomotion", meta = (ClampMin = 1))
	float WalkAcceleration = 400.f;

	/** Locomotion: stick deflection below this is ignored. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Locomotion", meta = (ClampMin = 0, ClampMax = 0.9))
	float StickDeadzone = 0.2f;

	/** Locomotion: how fast stick walk turns the puppet to face where it walks, degrees per second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Locomotion", meta = (ClampMin = 0, ClampMax = 2000))
	float WalkTurnRate = 360.f;

	/** Locomotion: the character's facing direction as a yaw in actor space, degrees (a character facing +Y: 90). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Locomotion")
	float ForwardYaw = 90.f;

	/** Locomotion: stick walk climbs ledges up to this high, cm; anything higher blocks it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Locomotion", meta = (ClampMin = 0, ClampMax = 100))
	float MaxStepUp = 25.f;

	/** Locomotion: stick walk follows the ground down drops up to this deep, cm; past a deeper edge it falls. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Locomotion", meta = (ClampMin = 0, ClampMax = 100))
	float MaxStepDown = 25.f;

	/** Floating legs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Ragdoll")
	FPuppetLegRagdollSettings LegRagdoll;

	UFUNCTION(BlueprintPure, Category = "Puppet|Ground")
	EPuppetGroundState GetGroundState() const { return GroundState; }

	/** Locomotion settings in effect: the base profile's when it overrides, else this component's. */
	EPuppetLocomotionSource GetEffectiveLocomotionSource() const;
	FString GetEffectiveStickChannel() const;
	float GetEffectiveMaxWalkSpeed() const;

	/** Running state of one profile mapping on this puppet (created on first use). */
	FPuppetMappingState& GetMappingState(const UPuppetProfile* Profile, int32 MappingIndex) { return MappingStates.FindOrAdd(TPair<const UPuppetProfile*, int32>(Profile, MappingIndex)); }

	// --- Held pose: contracts posed by Hold Pose mappings keep their value after the mapping lets go. ---

	/** The held value of a contract, or null. */
	const float* FindHeldPose(FName Contract) const;
	/** Called by the profile stack each frame: Driven = contracts Hold Pose mappings wrote this frame (-> their rest
	 *  value). Records them, and adds the held contracts nobody drove (easing them if a reset is under way). */
	void ApplyHeldPose(TMap<FName, float>& Floats, const TMap<FName, float>& Driven, float DeltaTime);
	/** Ease every held contract (and the Hold Pose mappings' own values) back to rest over Time seconds. */
	void ResetHeldPose(float Time);
	int32 GetHeldPoseCount() const { return HeldPose.Num(); }
	/** Every held contract and its value (takes record them at the start). */
	TMap<FName, float> GetHeldPoseValues() const;
	/** Re-perform: hold these values again (rest 0), as the take started. */
	void RestoreHeldPose(const TMap<FName, float>& Values);

	// --- Face Live: whether the performer's iPhone face drives this puppet (the FaceLive mapping target). ---

	/** Give (true) or take (false) the iPhone face. BlendTime < 0 uses the base profile's FaceBlendTime; 0 is instant. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Face")
	void SetFaceLive(bool bLive, float BlendTime = -1.f);
	UFUNCTION(BlueprintPure, Category = "Puppet|Face")
	bool IsFaceLive() const { return bFaceLive; }
	/** 0..1: how far the face has blended to live. FaceLive mappings are weighted by it. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Face")
	float GetFaceLiveWeight() const { return FaceLiveWeight; }

	/** Set by the profile stack while resolving this puppet: a profile that turns the automatic blink / darts off reached it this frame. */
	void SetFaceSuppression(bool bAutoBlink, bool bSaccades) { bAutoBlinkSuppressed = bAutoBlink; bSaccadesSuppressed = bSaccades; }

	/** The point between the eyes, world (the head's eye frame), e.g. for other puppets to look at. */
	bool GetEyeOriginWorld(FVector& Out) const;

	// --- Face and squash ---

	/** Where the eyes look this frame, world (valid when the profile's eye target isn't None). */
	bool GetEyeTargetWorld(FVector& Out) const { Out = EyeTargetWorld; return bHaveEyeTarget; }
	/** The squash sent this frame (1 = neutral) and its axis (mesh component space). */
	float GetSquash() const { return SquashValue; }
	FVector GetSquashAxis() const { return SquashAxisValue; }
	/** True once the squash deformer's instance was found and its variables set this frame. */
	bool IsSquashDeformerLive() const { return bSquashDeformerLive; }
	/** True while the floating-leg ragdoll simulates the legs. */
	bool AreLegsSimulating() const { return bLegsSimulating; }
	/** The character's skeletal mesh (the first on the owner). */
	USkeletalMeshComponent* GetPuppetMesh() const { return FindMesh(); }

	// --- takes ---

	/**
	 * Re-perform: put the puppet back where a take started (teleport, drop any hold, clear held poses and the squash
	 * spring) so the replayed input meets the same starting state.
	 */
	void ResetForReplay(const FTransform& ActorTransform);

	/** Bake: push one recorded frame through the driver onto the rig (no input, no ground logic). */
	void ApplyRecordedFrame(const FPuppetControlFrame& Frame);

	/** Kick the landing squash spring as if the puppet just touched down at this fall speed, cm/s (landings call it). */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Squash")
	void AddLandingSquash(float FallSpeed) { PendingLandingSpeed = FMath::Max(PendingLandingSpeed, FallSpeed); }
	/** Automatic blinks fired so far (tests and logs). */
	int32 GetAutoBlinkCount() const { return AutoBlinks; }
	/** Testing: a fixed random seed for saccades and blink timing. */
	void SetFaceRandomSeed(int32 Seed) { FaceRandom.Initialize(Seed); bFaceRandomSeeded = true; }

	/** 0 = feet walking, 1 = legs floating (the Airborne contract). */
	UFUNCTION(BlueprintPure, Category = "Puppet|Ground")
	float GetAirborne() const { return Airborne; }

	/** Stick auto-walk for this frame: the puppeteer's hands call this on their last-owned puppet, with the view yaw the stick is relative to. */
	void SetStickWalkView(float ViewYawDegrees);

	// --- Carry API (called by the puppeteer's hands; see UPuppeteerHandsComponent) ---

	/** A hand took the root: the puppet now goes where SetHeldWorldTransform puts it. */
	void BeginRootHold(int32 HandIndex);
	/** Move the held puppet (its actor) this frame. */
	void SetHeldWorldTransform(const FTransform& WorldTransform);
	/** The hand let go of the root: run the release behaviour. Velocity is world cm/s. */
	void EndRootHold(EPuppetReleaseBehavior Behavior, const FVector& ReleaseVelocity);
	/** Which hand holds the root: 0 left, 1 right, INDEX_NONE nobody. */
	int32 GetRootHolder() const { return RootHolder; }

	/** Drive a transform contract (e.g. Arm_R_IK) with a pose in the rig component's space, every frame until released. */
	void SetContractTransform(FName Contract, const FTransform& RigSpace);
	/** Stop driving a transform contract; its control keeps its last pose. */
	void ReleaseContract(FName Contract);
	/** The contract's current control pose in rig space (from the driver), so a grab starts without a pop. */
	bool GetCurrentContractTransform(FName Contract, FTransform& OutRigSpace) const;

	/** Rig component space -> world. Falls back to the actor transform. */
	FTransform GetRigToWorld() const;

	UFUNCTION(BlueprintPure, Category = "Puppet")
	EPuppetCarryState GetCarryState() const { return CarryState; }

	/** The last frame sent to the driver. */
	UFUNCTION(BlueprintPure, Category = "Puppet")
	const FPuppetControlFrame& GetLastFrame() const { return LastFrame; }

	/** Multi-line status: input, mappings, driver, latency. */
	UFUNCTION(BlueprintPure, Category = "Puppet")
	FString GetDebugText() const;

	/** Write the latency summary to the log now. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Debug")
	void LogLatencySummary() const;
	/** Play sessions: what each contract did and which morphs the mesh rendered, logged when driving stops. */
	void RecordSessionValues(const FPuppetControlFrame& Frame);
	void LogSessionValues() const;

	/** True while the component is driving its rig (in Play, or in the editor when bDriveInEditor). */
	bool IsDriving() const { return bDriving; }

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void StartDriving();
	void StopDriving();
	bool IsEditorWorld() const;
	UPuppetInputComponent* ResolveInput();

	UFUNCTION()
	void HandleRigPostForwardsSolve(UControlRigComponent* Component);

	void TickRelease(float DeltaTime);
	void CreateGrabPoints();
	void DestroyGrabPoints();

	UPROPERTY(Transient)
	TArray<TObjectPtr<class UPuppetGrabPoint>> SpawnedGrabPoints;
	bool TraceGround(const FVector& From, const FVector& To, FVector& OutHit) const;
	/** Sphere trace for ground; also reports whether the hit surface is walkable. */
	bool TraceGroundSphere(const FVector& From, const FVector& To, FHitResult& OutHit) const;
	bool IsWalkable(const FHitResult& Hit) const;
	void Land(const FVector& GroundPoint);

	/** Work out the ground state and blend Airborne toward it. */
	void TickGround(float DeltaTime);
	/** Stick auto-walk while grounded. */
	void TickStickWalk(float DeltaTime);
	/** Legs-only active ragdoll, weighted by Airborne. */
	void TickLegRagdoll();
	void SetLegsSimulating(bool bSimulate);

	/** Eye_Target, micro-saccades on Eye_Offset, the automatic blink. */
	void TickFace(FPuppetControlFrame& Frame, const struct FPuppetInputFrame* InputFrame, float DeltaTime);
	/** Auto stretch, landing spring and manual squash -> Squash / Squash_Axis, then the squash deformer. */
	void TickSquash(FPuppetControlFrame& Frame, float DeltaTime);
	void ApplySquashDeformer();
	void BindSquashDeformer();
	void UnbindSquashDeformer();
	class USkeletalMeshComponent* FindMesh() const;
	/** Settings of the base profile, or defaults. */
	const FPuppetEyeSettings& GetEyeSettings() const;
	const FPuppetSquashSettings& GetSquashSettings() const;

	TMap<TPair<const UPuppetProfile*, int32>, FPuppetMappingState> MappingStates;
	EPuppetGroundState GroundState = EPuppetGroundState::Grounded;
	float Airborne = 0.f;
	bool bGroundFound = false;
	FHitResult GroundHit;
	FVector PrevLocation = FVector::ZeroVector;
	bool bHavePrevLocation = false;
	FVector RootVelocity = FVector::ZeroVector;
	FVector StickVelocity = FVector::ZeroVector;
	uint64 StickWalkFrame = 0;
	float StickWalkViewYaw = 0.f;
	bool bLegsSimulating = false;
	UPROPERTY(Transient)
	TObjectPtr<class UPhysicalAnimationComponent> PhysicalAnimation;

	int32 RootHolder = INDEX_NONE;
	EPuppetCarryState CarryState = EPuppetCarryState::Idle;
	FVector FallVelocity = FVector::ZeroVector;
	float LandingTimer = 0.f;
	TMap<FName, FTransform> HeldContracts;

	bool bDriving = false;
	TWeakObjectPtr<UPuppetInputComponent> Input;
	TMap<FName, float> TestValues;
	int32 TestReleaseTicks = 0; // > 0: ClearTestValues is sending rest values until the rig has taken them
	FPuppetControlFrame LastFrame;
	struct FHeldPoseValue
	{
		float Value = 0.f;
		float Rest = 0.f;
		float ReturnSpeed = 0.f; // > 0 while a reset eases it back
	};
	TMap<FName, FHeldPoseValue> HeldPose;
	// Face Live.
	bool bFaceLive = false;
	float FaceLiveWeight = 0.f;
	float FaceBlendSeconds = 0.3f;
	bool bAutoBlinkSuppressed = false;
	bool bSaccadesSuppressed = false;
	/** The puppet whose face is live nearest this one (not this one), for the Speaker eye target. */
	UPuppetComponent* FindSpeaker() const;
	// Face.
	FRandomStream FaceRandom;
	bool bFaceRandomSeeded = false;
	FVector EyeTargetWorld = FVector::ZeroVector;
	bool bHaveEyeTarget = false;
	bool bHaveEyeForward = false;    // the head basis below has been worked out
	FVector EyeForwardInBone = FVector::ForwardVector; // the character's forward and up, in EyeBone's space (rest pose)
	FVector EyeUpInBone = FVector::UpVector;
	/** The head frame the look range is measured in, world: origin at the eyes, X forward, Y the character's left, Z up. */
	bool GetEyeFrame(FVector& Origin, FVector& Forward, FVector& Left, FVector& Up);
	FVector2D Saccade = FVector2D::ZeroVector;
	float SaccadeTimer = 0.f;
	float AutoBlinkTimer = -1.f;   // seconds to the next automatic blink (< 0: not scheduled yet)
	float AutoBlinkPhase = -1.f;   // seconds into the running automatic blink (< 0: none)
	int32 AutoBlinks = 0;
	// Head turn: the Head contract and the head's axes (rig space) when Head_Yaw / _Pitch / _Roll took over.
	bool bHaveHeadTurnBase = false;
	FTransform HeadTurnBase = FTransform::Identity;
	FVector HeadTurnForward = FVector::ForwardVector;
	FVector HeadTurnLeft = FVector::RightVector;
	FVector HeadTurnUp = FVector::UpVector;
	void TickHeadTurn(FPuppetControlFrame& Frame);

	// Squash.
	float SquashValue = 1.f;
	FVector SquashAxisValue = FVector::UpVector;
	float SquashSpring = 0.f;      // landing spring offset from 1
	float SquashSpringVelocity = 0.f;
	float PendingLandingSpeed = 0.f; // fall speed of a landing this frame, cm/s
	bool bSquashDeformerLive = false;
	bool bSquashDeformerBound = false;
	bool bWarnedSquashDeformer = false;
	UPROPERTY(Transient)
	TObjectPtr<class UMeshDeformer> PreviousMeshDeformer;

	TMap<FName, FVector2f> SessionContractRange; // min, max of each float contract this session
	TMap<FName, float> SessionMorphPeak;          // the largest weight each morph target was rendered with

	// Latency measurement (step changes of LatencyContract through 0.5, against LatencyBone reaching half its range).
	struct FLatencyStats
	{
		int32 Count = 0;
		int64 MinFrames = MAX_int64, MaxFrames = 0, SumFrames = 0;
		double MinMs = 1e9, MaxMs = 0, SumMs = 0;
		int32 Timeouts = 0;
	};
	float PrevLatencyValue = 0.f;
	bool bLatencyPending = false;
	bool bLatencyRising = true;
	uint64 LatencyStartFrame = 0;
	double LatencyStartTime = 0.0;
	bool bHaveBoneRest = false;
	FQuat BoneRest = FQuat::Identity;
	FLatencyStats Latency;
	TWeakObjectPtr<UControlRigComponent> BoundRig;
};
