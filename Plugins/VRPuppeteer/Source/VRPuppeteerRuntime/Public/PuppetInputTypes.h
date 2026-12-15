// VRPuppeteer — input layer data types.
// One FPuppetInputFrame is produced per tick. Nothing downstream knows which device or front end filled it,
// and the same struct is what gets recorded as the raw input stream.

#pragma once

#include "CoreMinimal.h"
#include "PuppetInputTypes.generated.h"

/** Which physical hand a value belongs to. */
UENUM(BlueprintType)
enum class EPuppetHand : uint8
{
	Left,
	Right
};

/** Finger index for curl values. */
UENUM(BlueprintType)
enum class EPuppetFinger : uint8
{
	Thumb,
	Index,
	Middle,
	Ring,
	Pinky
};

/** A digital button with its capacitive touch state. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetButtonState
{
	GENERATED_BODY()

	/** True while the button is clicked. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input")
	bool bPressed = false;

	/** True while a finger rests on the button (capacitive touch). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input")
	bool bTouched = false;
};

/**
 * Per-finger curl, 0 = fully open, 1 = fully closed.
 * The spec names this float Curl[5]; it is a named struct so Blueprint can read it (static arrays cannot be exposed).
 */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetFingerCurl
{
	GENERATED_BODY()

	/** Thumb curl, 0 = open, 1 = closed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input", meta = (ClampMin = 0, ClampMax = 1))
	float Thumb = 0.f;

	/** Index finger curl, 0 = open, 1 = closed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input", meta = (ClampMin = 0, ClampMax = 1))
	float Index = 0.f;

	/** Middle finger curl, 0 = open, 1 = closed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input", meta = (ClampMin = 0, ClampMax = 1))
	float Middle = 0.f;

	/** Ring finger curl, 0 = open, 1 = closed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input", meta = (ClampMin = 0, ClampMax = 1))
	float Ring = 0.f;

	/** Pinky curl, 0 = open, 1 = closed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input", meta = (ClampMin = 0, ClampMax = 1))
	float Pinky = 0.f;

	float Get(EPuppetFinger Finger) const;
	void Set(EPuppetFinger Finger, float Value);
};

/** Everything one controller reports in a frame. Poses and velocities are in stage space (cm, cm/s, deg/s). */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetHandState
{
	GENERATED_BODY()

	/** Controller grip pose in stage space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Pose")
	FTransform Pose = FTransform::Identity;

	/** Linear velocity in stage space, cm/s. Computed by the input layer over a short window; never smoothed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Pose")
	FVector LinearVelocity = FVector::ZeroVector;

	/** Angular velocity in stage space as axis * degrees per second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Pose")
	FVector AngularVelocity = FVector::ZeroVector;

	/** True when the pose came from a tracked device this frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Pose")
	bool bTracked = false;

	/** Trigger pull, 0..1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Analog", meta = (ClampMin = 0, ClampMax = 1))
	float Trigger = 0.f;

	/** Grip (squeeze) value, 0..1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Analog", meta = (ClampMin = 0, ClampMax = 1))
	float GripValue = 0.f;

	/** Grip force past full squeeze, 0..1 (Index force sensor). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Analog", meta = (ClampMin = 0, ClampMax = 1))
	float GripForce = 0.f;

	/** Trackpad press force, 0..1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Analog", meta = (ClampMin = 0, ClampMax = 1))
	float TrackpadForce = 0.f;

	/** Thumbstick position, each axis -1..1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Analog")
	FVector2D Thumbstick = FVector2D::ZeroVector;

	/** Trackpad position, each axis -1..1. Only meaningful while bTrackpadTouched. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Analog")
	FVector2D Trackpad = FVector2D::ZeroVector;

	/** True while a finger is on the trackpad. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Buttons")
	bool bTrackpadTouched = false;

	/** A button click and touch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Buttons")
	FPuppetButtonState A;

	/** B button click and touch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Buttons")
	FPuppetButtonState B;

	/** Thumbstick click and touch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Buttons")
	FPuppetButtonState ThumbstickClick;

	/** Trigger click and touch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Buttons")
	FPuppetButtonState TriggerClick;

	/** Finger curl from hand tracking. Only meaningful when bCurlValid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Fingers")
	FPuppetFingerCurl Curl;

	/** False when the runtime gave no hand joint data this frame; profiles must then fall back to trigger or grip. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Fingers")
	bool bCurlValid = false;
};

/** Headset pose in stage space. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetHeadState
{
	GENERATED_BODY()

	/** HMD pose in stage space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Pose")
	FTransform Pose = FTransform::Identity;

	/** True when the pose came from a tracked HMD this frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Pose")
	bool bTracked = false;
};

/**
 * Face-capture curves: Apple ARKit's 52 blendshapes, then the head and eye angles, in the order the Live Link
 * Face app sends them. Channel names are "Face.<name>", e.g. Face.JawOpen, Face.EyeBlinkLeft, Face.HeadYaw.
 * Left / Right are the performer's own left and right.
 */
UENUM(BlueprintType)
enum class EPuppetFaceCurve : uint8
{
	EyeBlinkLeft, EyeLookDownLeft, EyeLookInLeft, EyeLookOutLeft, EyeLookUpLeft, EyeSquintLeft, EyeWideLeft,
	EyeBlinkRight, EyeLookDownRight, EyeLookInRight, EyeLookOutRight, EyeLookUpRight, EyeSquintRight, EyeWideRight,
	JawForward, JawLeft, JawRight, JawOpen,
	MouthClose, MouthFunnel, MouthPucker, MouthLeft, MouthRight, MouthSmileLeft, MouthSmileRight, MouthFrownLeft,
	MouthFrownRight, MouthDimpleLeft, MouthDimpleRight, MouthStretchLeft, MouthStretchRight, MouthRollLower,
	MouthRollUpper, MouthShrugLower, MouthShrugUpper, MouthPressLeft, MouthPressRight, MouthLowerDownLeft,
	MouthLowerDownRight, MouthUpperUpLeft, MouthUpperUpRight,
	BrowDownLeft, BrowDownRight, BrowInnerUp, BrowOuterUpLeft, BrowOuterUpRight,
	CheekPuff, CheekSquintLeft, CheekSquintRight, NoseSneerLeft, NoseSneerRight, TongueOut,
	/** Angles, degrees. */
	HeadYaw, HeadPitch, HeadRoll, LeftEyeYaw, LeftEyePitch, LeftEyeRoll, RightEyeYaw, RightEyePitch, RightEyeRoll,
	Count UMETA(Hidden)
};

/** What a face-capture device (an iPhone running Live Link Face) reported this frame. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetFaceState
{
	GENERATED_BODY()

	/** First curve that is an angle (degrees) rather than a 0..1 blendshape. */
	static constexpr int32 FirstAngle = (int32)EPuppetFaceCurve::HeadYaw;
	static constexpr int32 NumCurves = (int32)EPuppetFaceCurve::Count;

	/** True while the device reports a face (a packet arrived within the source's timeout). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Face")
	bool bTracked = false;

	/**
	 * One value per EPuppetFaceCurve, after neutral calibration (and the mirror, if on): blendshapes 0..1, head and eye
	 * angles in degrees. Empty until a device has been seen.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input|Face")
	TArray<float> Curves;

	float Get(EPuppetFaceCurve Curve) const { return Curves.IsValidIndex((int32)Curve) ? Curves[(int32)Curve] : 0.f; }
	void Set(EPuppetFaceCurve Curve, float Value)
	{
		if (Curves.Num() < NumCurves) { Curves.SetNumZeroed(NumCurves); }
		Curves[(int32)Curve] = Value;
	}

	/** The curve's name, e.g. "JawOpen". */
	static FName CurveName(int32 Index);
	/** The curve for a name (case-insensitive), or INDEX_NONE. */
	static int32 FindCurve(FName Name);
};

/** One tick of puppeteer input. Recorded verbatim as the raw stream, so it must stay device-agnostic. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetInputFrame
{
	GENERATED_BODY()

	/** Seconds since the input component started (monotonic real time). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input")
	double Timestamp = 0.0;

	/** Increments once per produced frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input")
	int64 FrameNumber = 0;

	/** Left controller. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input")
	FPuppetHandState Left;

	/** Right controller. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input")
	FPuppetHandState Right;

	/** Headset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input")
	FPuppetHeadState Head;

	/** Face capture: the performer's face from an iPhone. Read as "Face.<curve>" and "Face.Tracked". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input")
	FPuppetFaceState Face;

	/** String-fallback channels for devices the enum registry does not cover yet. Read as "Custom.<Name>". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input")
	TMap<FName, float> Custom;

	FPuppetHandState& GetHand(EPuppetHand Hand) { return Hand == EPuppetHand::Left ? Left : Right; }
	const FPuppetHandState& GetHand(EPuppetHand Hand) const { return Hand == EPuppetHand::Left ? Left : Right; }
};
