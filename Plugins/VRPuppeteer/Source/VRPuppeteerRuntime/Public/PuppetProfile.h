// VRPuppeteer — interaction profiles.
// Everything a puppeteering setup needs: grab and release, mappings, chords, eyes, squash, locomotion and overlays.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "PuppetProfile.generated.h"

class UCurveFloat;

/** How a held puppet part follows the hand. */
UENUM(BlueprintType)
enum class EPuppetGrabMode : uint8
{
	/** The part follows the controller with the offset captured at grab time. */
	Absolute,
	/** Hand movement since the grab is multiplied by ClutchScale; rotation stays 1:1. */
	Clutch
};

/** What happens to a puppet when the hand holding its root lets go. */
UENUM(BlueprintType)
enum class EPuppetReleaseBehavior : uint8
{
	/** Fall under gravity, then land upright on the surface below. */
	DropAndLand,
	/** Stay exactly where it was released (Airborne = 1). */
	HoverInPlace,
	/** Trace down and teleport onto the surface below, then land. */
	SnapToGround
};

/** Which part a hand takes when it grabs a puppet that no hand holds yet. */
UENUM(BlueprintType)
enum class EPuppetGrabTarget : uint8
{
	/** The puppet's root: the whole puppet moves with the hand. A second hand then takes the nearest other grab point. */
	Root,
	/** Whichever grab point is nearest the hand. */
	NearestPoint
};

/** One hand's grab settings. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetGrabSettings
{
	GENERATED_BODY()

	/** Channel whose value starts a grab when it reaches GrabThreshold, e.g. R.Grip or R.GripForce. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grab", meta = (PuppetChannel = "Button"))
	FString GrabChannel = TEXT("R.Grip");

	/** Value at which the grab starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grab", meta = (ClampMin = 0, ClampMax = 1))
	float GrabThreshold = 0.6f;

	/** Value below which the grab ends (lower than GrabThreshold, so the grab doesn't flicker at the threshold). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grab", meta = (ClampMin = 0, ClampMax = 1))
	float ReleaseThreshold = 0.4f;

	/** How the held part follows the hand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grab")
	EPuppetGrabMode Mode = EPuppetGrabMode::Absolute;

	/** Clutch mode: hand movement since the grab is multiplied by this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grab", meta = (ClampMin = 0.1, ClampMax = 20))
	float ClutchScale = 3.f;

	/** While this channel is at or above 0.5, the other mode is used. Switching re-captures the grab, so nothing pops. Empty = no modifier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grab", meta = (PuppetChannel = "Button"))
	FString ModifierChannel = TEXT("R.B");

	/** Which part a first grab on a puppet takes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grab")
	EPuppetGrabTarget Target = EPuppetGrabTarget::Root;

	/** Radius of the hand's grab sphere, cm. It must overlap a grab point's own radius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grab", meta = (ClampMin = 1, ClampMax = 100))
	float GrabRadius = 12.f;

	/** Point to grab: a laser from the controller picks the first grab point it passes, from any distance. Touch still wins when something is in reach. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grab|Ray")
	bool bRayGrab = true;

	/** Longest reach of the laser, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grab|Ray", meta = (ClampMin = 10, ClampMax = 10000, EditCondition = "bRayGrab"))
	float RayLength = 2000.f;

	/** How close the laser must pass to a grab point's sphere, cm; widens by 1.5 degrees with distance so far points stay easy to hit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grab|Ray", meta = (ClampMin = 0, ClampMax = 50, EditCondition = "bRayGrab"))
	float RayRadius = 3.f;

	/** Tilts the laser up (+) or down (-) from the controller's forward axis, degrees, to match how you hold it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grab|Ray", meta = (ClampMin = -90, ClampMax = 90, EditCondition = "bRayGrab"))
	float RayPitchOffset = 0.f;

	/**
	 * Lock on: a press of this channel while the hand holds something locks it to the hand, so it keeps following
	 * after the grab channel is let go; the next press unlocks it (still held while the grab channel is held, else let go
	 * with the profile's release behaviour). Pressed with nothing held, it grabs what the hand touches or points at, and
	 * locks it. E.g. R.GripForce: squeeze hard to lock on, squeeze hard again to unlock. Empty = no locking.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock", meta = (PuppetChannel = "Button"))
	FString LockChannel;

	/** The lock channel counts as pressed at or above this, and is ready to press again once below half of it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock", meta = (ClampMin = 0.05, ClampMax = 1))
	float LockThreshold = 0.6f;

	/**
	 * While locked, closing the grab channel again lets the hand slip: the puppet stays put while the hand moves, and
	 * follows again (from where the hand now is) when the grab channel opens. Like lifting a mouse to re-centre it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock")
	bool bSlipWhileLocked = true;

	/** Locking a puppet gives it the iPhone face (Face Live); unlocking it holds its face where it is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lock")
	bool bFaceFollowsLock = false;

	/**
	 * A press gives or takes the iPhone face (Face Live) for this hand's puppet: the one it holds or locks, else the one
	 * it owns. A puppet whose face is taken away keeps the face it had (held), until a reset. Empty = no button.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face", meta = (PuppetChannel = "Button"))
	FString FaceToggleChannel;

	/** Off: each press flips that puppet's face on or off. On: a press passes the face to this hand's puppet, and every other puppet holds its face. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face")
	bool bFacePasses = false;

	/** A tap eases this hand's puppet's held face (Hold Pose mappings) back to neutral. Empty = no button. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face", meta = (PuppetChannel = "Button"))
	FString ResetFaceChannel;
};

/** What makes the puppet walk. */
UENUM(BlueprintType)
enum class EPuppetLocomotionSource : uint8
{
	/** Feet step only to keep up with the hand carrying the puppet near the ground. */
	HandMotion,
	/** Feet step only for stick auto-walk; a held puppet's legs always float. */
	Stick,
	/** Both. */
	Both
};

/** How a mapping combines two source channels. */
UENUM(BlueprintType)
enum class EPuppetSourceOp : uint8
{
	/** Source A only. */
	Single,
	/** The larger of A and B, e.g. jaw = Max(R.Trigger, R.Curl.Middle). */
	Max,
	/** A + B. */
	Sum,
	/** A - B. */
	Difference
};

/** Which puppet a mapping drives. */
UENUM(BlueprintType)
enum class EPuppetTargetPuppet : uint8
{
	/** The puppet most recently grabbed (every puppet until one has been grabbed). */
	Primary,
	/** The puppet the left hand owns. */
	OwnedByLeft,
	/** The puppet the right hand owns. */
	OwnedByRight,
	/**
	 * Every puppet whose face is live: given the iPhone face by a hand's face button, or by locking on with Face
	 * Follows Lock. Blended by each puppet's own face weight, so giving and taking the face eases in and out.
	 */
	FaceLive
};

/** How a mapping's value combines with what lower mappings (and lower profiles in the stack) produced for the same target. */
UENUM(BlueprintType)
enum class EPuppetMappingBlend : uint8
{
	/** Replace, blended by Weight. */
	Override,
	/** Add value x Weight. */
	Additive,
	/** Multiply by value, blended by Weight. */
	Multiply
};

/** How a button-like source becomes a value. */
UENUM(BlueprintType)
enum class EPuppetButtonBehavior : uint8
{
	/** Continuous: the shaped source value. */
	Analog,
	/** 1 while the source is above ButtonThreshold, else RestValue. */
	Momentary,
	/** Each press flips between 1 and RestValue. */
	Toggle,
	/** Each press fires a one-shot: 1 for PulseHoldTime, then back to rest over ReturnTime (e.g. a blink). */
	Pulse
};

/** How a float mapping's source drives its value. */
UENUM(BlueprintType)
enum class EPuppetMappingDrive : uint8
{
	/** The value follows the source (shaped). */
	Direct,
	/** The source moves the value: the further the shaped source is from RestValue, the faster it moves (a full push
	 *  covers that distance in RateTime). Letting go leaves the value where it is: push moves, release holds. */
	Rate
};

/** What a transform mapping's pose is relative to. */
UENUM(BlueprintType)
enum class EPuppetTransformSpace : uint8
{
	/** The hand's pose as is (stage space mapped into the world): the target goes where the hand is. */
	Stage,
	/** The hand's move since the mapping became active, applied in the puppet's frame on top of the target's pose at that moment. */
	PuppetLocal,
	/** As PuppetLocal, but measured from when the hand's current grab started; inactive while not grabbing. */
	SinceGrab
};

/** One input -> one puppet contract value. Shaping runs in order: deadzone, input range, curve, invert, output range, smoothing. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetMapping
{
	GENERATED_BODY()

	/** Shown in the panel and logs. Empty = "<source> -> <target>". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mapping")
	FString Label;

	/** Turn the mapping off without deleting it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mapping")
	bool bEnabled = true;

	/** Source channel, e.g. R.Trigger, R.Thumbstick.Y, L.Pose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source", meta = (PuppetChannel))
	FString SourceA = TEXT("R.Trigger");

	/** How SourceB combines with SourceA (floats only). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	EPuppetSourceOp Op = EPuppetSourceOp::Single;

	/** Second source for Max / Sum / Difference. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source", meta = (PuppetChannel, EditCondition = "Op != EPuppetSourceOp::Single"))
	FString SourceB;

	/** Which puppet this drives. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target")
	EPuppetTargetPuppet TargetPuppet = EPuppetTargetPuppet::Primary;

	/** Puppet contract name, e.g. Jaw, Brow_L, Arm_R_IK. A transform contract needs a pose source (e.g. L.Pose). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target", meta = (PuppetContract))
	FName TargetControl = TEXT("Jaw");

	/** Source values within +/- this of 0 count as 0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shaping", meta = (ClampMin = 0, ClampMax = 1))
	float Deadzone = 0.f;

	/** Source value that maps to 0 (before the curve). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shaping")
	float InputMin = 0.f;

	/** Source value that maps to 1 (before the curve). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shaping")
	float InputMax = 1.f;

	/** Optional response curve over 0..1 (x = remapped input, y = output). None = linear. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shaping")
	TObjectPtr<UCurveFloat> ResponseCurve;

	/** Flip the 0..1 value (1 - x) after the curve. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shaping")
	bool bInvert = false;

	/** Value sent at 0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shaping")
	float OutputMin = 0.f;

	/** Value sent at 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shaping")
	float OutputMax = 1.f;

	/** One Euro smoothing: the cutoff (Hz) when still. 0 = no smoothing. Lower = smoother and laggier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shaping", meta = (ClampMin = 0))
	float SmoothingMinCutoff = 0.f;

	/** One Euro smoothing: how much faster motion raises the cutoff (less lag when moving fast). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shaping", meta = (ClampMin = 0))
	float SmoothingBeta = 0.f;

	/** How a button-like source becomes a value. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behaviour")
	EPuppetButtonBehavior Button = EPuppetButtonBehavior::Analog;

	/** Momentary / Toggle / Pulse: the raw source counts as pressed at or above this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behaviour", meta = (ClampMin = 0, ClampMax = 1))
	float ButtonThreshold = 0.5f;

	/** Pulse: seconds the pulse holds at 1 before returning. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behaviour", meta = (ClampMin = 0))
	float PulseHoldTime = 0.06f;

	/** What the value settles to when the source is idle (untracked, consumed by a chord, toggle off, pulse done). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behaviour")
	float RestValue = 0.f;

	/** Seconds to settle to RestValue. 0 = instantly. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behaviour", meta = (ClampMin = 0))
	float ReturnTime = 0.f;

	/** Direct: the value follows the source. Rate: the source moves the value, and letting go holds it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hold")
	EPuppetMappingDrive Drive = EPuppetMappingDrive::Direct;

	/** Rate: seconds a full push takes to move the value from RestValue to the end of the output range. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hold", meta = (ClampMin = 0.01, EditCondition = "Drive == EPuppetMappingDrive::Rate"))
	float RateTime = 0.6f;

	/** Only update while this channel is on (at or above 0.5), e.g. R.Trackpad.Touch; while it is off the value holds
	 *  where it was (follow the thumb, hold on lift). Empty = always update. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hold", meta = (PuppetChannel = "Button"))
	FString ActiveWhile;

	/** Keep the pose: after this mapping stops driving its target (overlay released, another puppet primary), the puppet
	 *  keeps the last value until the pose is reset (the profile's ResetPoseChannel, or the wrist menu's Reset face). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hold")
	bool bHoldPose = false;

	/** How the value combines with lower mappings for the same target. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blend")
	EPuppetMappingBlend BlendMode = EPuppetMappingBlend::Override;

	/** Strength of this mapping, 0..1 (also scaled by an overlay's blend-in). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blend", meta = (ClampMin = 0, ClampMax = 1))
	float Weight = 1.f;

	/** Transform targets: what the source pose is relative to. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transform")
	EPuppetTransformSpace Space = EPuppetTransformSpace::PuppetLocal;

	/** Transform targets: multiplies the hand's move (PuppetLocal / SinceGrab). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transform")
	float Scale = 1.f;

	/** Transform targets: which parts of the pose to drive. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transform")
	bool bLocationX = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transform")
	bool bLocationY = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transform")
	bool bLocationZ = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transform")
	bool bRotation = true;

	FString GetLabel() const;
};

/** Hold a channel to push an overlay profile on top of the stack; release to pop it. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetChord
{
	GENERATED_BODY()

	/** Held channel, e.g. L.B. While the overlay is on, profiles below it don't see this channel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chord", meta = (PuppetChannel = "Button"))
	FString HoldChannel = TEXT("L.B");

	/** The channel counts as held at or above this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chord", meta = (ClampMin = 0, ClampMax = 1))
	float Threshold = 0.5f;

	/** The overlay profile to push. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chord")
	TObjectPtr<class UPuppetProfile> Overlay;

	/** Seconds for the overlay to blend in. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chord", meta = (ClampMin = 0))
	float BlendInTime = 0.15f;

	/** Seconds for it to blend out after release. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chord", meta = (ClampMin = 0))
	float BlendOutTime = 0.25f;
};

/** Per-profile locomotion. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetLocomotionSettings
{
	GENERATED_BODY()

	/** Use these instead of the puppet component's own locomotion settings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion")
	bool bOverridePuppet = true;

	/** What makes the feet walk. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion", meta = (EditCondition = "bOverridePuppet"))
	EPuppetLocomotionSource Source = EPuppetLocomotionSource::Both;

	/** 2D channel for stick auto-walk. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion", meta = (PuppetChannel = "Stick", EditCondition = "bOverridePuppet"))
	FString StickChannel = TEXT("L.Thumbstick");

	/** Stick walk speed at full tilt, cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion", meta = (EditCondition = "bOverridePuppet", ClampMin = 1, ClampMax = 1000))
	float MaxWalkSpeed = 80.f;
};

/**
 * What the puppets' eyes look at (the Eye_Target contract). Every mode is kept inside the character's look range
 * (UPuppetDefinition::EyeLookRange) around its head, so the eyes never turn into the head.
 */
UENUM(BlueprintType)
enum class EPuppetEyeTarget : uint8
{
	/**
	 * Character space (the default): the Eye_Look_X / _Y contracts (-1..1, mapped from a stick) sweep the gaze
	 * across the character's whole look range around its head's forward direction. 0 / 0 looks straight ahead.
	 */
	Look,
	/** The headset; in monitor mode the shot camera (the view the puppeteer sees). Eye contact. */
	HMD,
	/** The controller that isn't holding the puppet (the right one when nobody holds it). */
	OtherController,
	/** A fixed world point (WorldPoint). */
	WorldPoint,
	/** Don't send Eye_Target: the rig's own eye aim stays where it is. */
	None,
	/**
	 * Listen to the speaker: a puppet whose face isn't live looks at the nearest puppet whose face is (the one
	 * talking with the iPhone). Pushing Eye_Look past a small deadzone looks away instead (Look), as does the speaker
	 * itself, and everyone while nobody's face is live.
	 */
	Speaker
};

/** Per-profile eyes and blinks (base profile only). */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetEyeSettings
{
	GENERATED_BODY()

	/** What the eyes look at. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eyes")
	EPuppetEyeTarget Target = EPuppetEyeTarget::Look;

	/** Look: how far ahead of the eyes the gaze point sits, cm (matters only for eyes that converge). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eyes", meta = (EditCondition = "Target == EPuppetEyeTarget::Look", ClampMin = 10))
	float LookDistance = 150.f;

	/** WorldPoint: the point, world cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eyes", meta = (EditCondition = "Target == EPuppetEyeTarget::WorldPoint"))
	FVector WorldPoint = FVector::ZeroVector;

	/** Micro-saccades: the largest random dart added to Eye_Offset_X / _Y (contract units, -1..1). 0 = off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eyes", meta = (ClampMin = 0, ClampMax = 1))
	float SaccadeAmount = 0.05f;

	/** Micro-saccades: seconds between darts, a random time in this range. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eyes")
	FVector2D SaccadeInterval = FVector2D(0.4, 1.8);

	/** Blink on a random timer while no mapping is blinking . A mapped blink still works on top. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blink")
	bool bAutoBlink = true;

	/** Seconds between automatic blinks, a random time in this range. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blink", meta = (EditCondition = "bAutoBlink"))
	FVector2D AutoBlinkInterval = FVector2D(2.0, 6.0);

	/** Seconds one automatic blink takes, closed and open again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blink", meta = (EditCondition = "bAutoBlink", ClampMin = 0.05, ClampMax = 1))
	float AutoBlinkDuration = 0.2f;
};

/**
 * Per-profile squash and stretch (base profile only). Squash = 1 + (mapped Squash - 1) x ManualBlendWeight + auto
 * stretch + landing spring. 1 is neutral, below squashes, above stretches, along Squash_Axis. Volume preservation is
 * the deformer's job (DG_PuppetSquash), not the component's.
 */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetSquashSettings
{
	GENERATED_BODY()

	/**
	 * Auto stretch per cm/s of root speed, along the direction of travel. 0 = off, the default: squash only
	 * on landing for now. Try 0.0012.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squash", meta = (ClampMin = 0, ClampMax = 0.01))
	float AutoGain = 0.f;

	/** Let auto stretch work while a hand holds the puppet. Off: a held puppet never auto-stretches. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squash")
	bool bAutoStretchWhileHeld = false;

	/** Root speed below which there is no auto stretch, cm/s (so walking and small moves don't wobble it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squash", meta = (ClampMin = 0))
	float AutoMinSpeed = 60.f;

	/** The most auto stretch adds (0.3 = 30% longer). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squash", meta = (ClampMin = 0, ClampMax = 1))
	float MaxAutoStretch = 0.3f;

	/** Landing: how far a hard landing squashes (0.3 = 30% shorter at the first dip), scaled down for gentle ones. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squash", meta = (ClampMin = 0, ClampMax = 0.8))
	float LandingSquash = 0.3f;

	/** Landing: the fall speed that gives the full LandingSquash, cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squash", meta = (ClampMin = 1))
	float LandingFullSpeed = 400.f;

	/** Landing: the spring's frequency, Hz (how fast it bounces back). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squash", meta = (ClampMin = 0.5, ClampMax = 20))
	float SpringFrequency = 3.5f;

	/** Landing: the spring's damping ratio (1 = no overshoot, lower = jigglier). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squash", meta = (ClampMin = 0.05, ClampMax = 2))
	float SpringDamping = 0.35f;

	/** How much the profile's Squash mappings (manual squash, e.g. grip force) count, 0..1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squash", meta = (ClampMin = 0, ClampMax = 1))
	float ManualBlendWeight = 1.f;
};

/**
 * A profile: what each hand does. As a base profile it owns grab, release and locomotion; its mappings drive puppet
 * contracts and its chords push overlay profiles. As an overlay only its mappings count, blended over the base.
 */
UCLASS(BlueprintType)
class VRPUPPETEERRUNTIME_API UPuppetProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPuppetProfile();

	/** Name shown in readouts and menus. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile")
	FText DisplayName;

	/** What this profile is for. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile", meta = (MultiLine = true))
	FText Description;

	/** Left hand grab settings. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grab")
	FPuppetGrabSettings LeftGrab;

	/** Right hand grab settings. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grab")
	FPuppetGrabSettings RightGrab;

	/** What a puppet does when the hand holding its root lets go. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grab")
	EPuppetReleaseBehavior Release = EPuppetReleaseBehavior::DropAndLand;

	/** DropAndLand: keep the hand's velocity at release, so the puppet can be tossed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grab")
	bool bInheritReleaseVelocity = false;

	/** Input -> puppet contract mappings, evaluated in order (later ones blend over earlier ones for the same target). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mappings", meta = (TitleProperty = "Label"))
	TArray<FPuppetMapping> Mappings;

	/** Hold-to-layer overlays (base profile only). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chords")
	TArray<FPuppetChord> Chords;

	/** Locomotion (base profile only). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion")
	FPuppetLocomotionSettings Locomotion;

	/** Eyes and blinks (base profile only). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eyes")
	FPuppetEyeSettings Eyes;

	/** Squash and stretch (base profile only). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squash")
	FPuppetSquashSettings Squash;

	/**
	 * While this profile is active, a tap of this channel eases the held poses (mappings with Hold Pose) of the puppet(s)
	 * it drives back to rest, e.g. R.Thumbstick.Click. A stick click that is also half of a system pair (recentre) counts
	 * as a tap when clicked on its own: it fires on release, and not at all if the other stick was clicked too.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hold", meta = (PuppetChannel = "Button"))
	FString ResetPoseChannel;

	/** Seconds the reset takes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hold", meta = (ClampMin = 0))
	float ResetPoseTime = 0.25f;

	/** True for profiles meant only as overlays (the menu and panel list them separately). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile")
	bool bOverlayOnly = false;

	/**
	 * While this profile is at least half blended in (base or overlay), the automatic blink stays off: the performer's
	 * own blinks drive the lids (the Face Capture overlay).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eyes")
	bool bSuppressAutoBlink = false;

	/** As bSuppressAutoBlink, for the micro-saccades: real eyes dart on their own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eyes")
	bool bSuppressSaccades = false;

	/**
	 * As a base: the system profile's auto overlays (e.g. Face Capture to the primary puppet while the iPhone sees a face)
	 * stay out, because this profile routes the face itself (its own chord on Face.Tracked, to Face Live puppets).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face")
	bool bSuppressAutoOverlays = false;

	/** As a base: seconds a puppet's face takes to blend between live (the iPhone) and held when a hand gives or takes it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face", meta = (ClampMin = 0, ClampMax = 2))
	float FaceBlendTime = 0.3f;

	FText GetDisplayNameOrAsset() const;
};

/** The always-on system bindings: inputs no profile may claim (spec: system profile). */
UCLASS(BlueprintType)
class VRPUPPETEERRUNTIME_API UPuppetSystemProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Folder whose UPuppetProfile assets are offered as profiles (menu, panel, next / previous). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profiles", meta = (ContentDir))
	FString ProfileFolder = TEXT("/VRPuppeteer/Profiles");

	/** Base profile at start. None = the first non-overlay profile in the folder. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profiles")
	TObjectPtr<UPuppetProfile> DefaultBaseProfile;

	/** Hold to open the wrist menu. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bindings", meta = (PuppetChannel = "Button"))
	FString MenuChannel = TEXT("L.Thumbstick.Click");

	/** Seconds MenuChannel must be held before the menu opens (a long press). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bindings", meta = (ClampMin = 0))
	float MenuHoldTime = 0.4f;

	/**
	 * Pressing both of these within PairPressWindow recentres: in monitor mode the hands jump to just ahead of the camera,
	 * both pointing straight ahead (the R key and the wrist menu also do it). The default is both stick clicks.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bindings", meta = (PuppetChannel = "Button"))
	FString RecenterChannelA = TEXT("L.Thumbstick.Click");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bindings", meta = (PuppetChannel = "Button"))
	FString RecenterChannelB = TEXT("R.Thumbstick.Click");

	/** Pressing both of these within PairPressWindow toggles recording. Empty = unbound: use the wrist menu or the panel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bindings", meta = (PuppetChannel = "Button"))
	FString RecordChannelA;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bindings", meta = (PuppetChannel = "Button"))
	FString RecordChannelB;

	/**
	 * Overlays that are on while their channel is on, whatever the base profile: e.g. Face Capture while
	 * Face.Tracked, so the iPhone drives the face whenever it sees one and the controllers take over when it doesn't.
	 * They stack on top of the base profile's chords. Unlike a chord, the channel stays visible to the profiles below.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profiles")
	TArray<FPuppetChord> AutoOverlays;

	/** Seconds within which both channels of a pair (recentre, record) must go down to count as pressed together. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bindings", meta = (ClampMin = 0))
	float PairPressWindow = 0.25f;

	/** Next / previous base profile. Empty = unbound (use the wrist menu or the panel). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bindings", meta = (PuppetChannel = "Button"))
	FString NextBaseChannel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bindings", meta = (PuppetChannel = "Button"))
	FString PreviousBaseChannel;

	/** A stick click counts for the system only while the stick is near centre (pushing and clicking is camera-mode boost). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bindings", meta = (ClampMin = 0, ClampMax = 1))
	float StickClickMaxDeflection = 0.4f;
};
