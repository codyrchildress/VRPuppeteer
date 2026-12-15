// VRPuppeteer — named channel addressing.
// Profiles never read FPuppetInputFrame fields directly. They name a channel ("R.Trigger", "L.Curl.Middle",
// "Head.Pose", "Hands.Distance", "Face.JawOpen") and the resolver returns its value. The registry is enum-backed, with a
// "Custom.<Name>" string fallback that reads FPuppetInputFrame::Custom, so a new device only adds entries.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PuppetInputTypes.h"
#include "PuppetChannels.generated.h"

/** The part of the frame a channel reads. */
UENUM(BlueprintType)
enum class EPuppetChannelScope : uint8
{
	None,
	/** "L." — left controller. */
	Left,
	/** "R." — right controller. */
	Right,
	/** "Head." — headset. */
	Head,
	/** "Hands." — values derived from both controllers. */
	Hands,
	/** "Custom." — FPuppetInputFrame::Custom by name. */
	Custom,
	/** "Face." — face capture from an iPhone: Face.Tracked and Face.<ARKit curve>, e.g. Face.JawOpen. */
	Face
};

/** A field within a scope. Hand fields apply to L./R., Head fields to Head., pair fields to Hands. */
UENUM(BlueprintType)
enum class EPuppetChannelField : uint8
{
	None,
	// Hand and head
	Pose,
	Tracked,
	// Hand
	Velocity,
	AngularVelocity,
	Speed,
	PoseSinceGrab,
	Trigger,
	TriggerClick,
	TriggerTouch,
	Grip,
	GripForce,
	TrackpadForce,
	Thumbstick,
	ThumbstickX,
	ThumbstickY,
	ThumbstickClick,
	ThumbstickTouch,
	Trackpad,
	TrackpadX,
	TrackpadY,
	TrackpadTouch,
	A,
	ATouch,
	B,
	BTouch,
	CurlThumb,
	CurlIndex,
	CurlMiddle,
	CurlRing,
	CurlPinky,
	CurlValid,
	// Hands
	Distance,
	// Custom
	CustomValue,
	// Face: one ARKit curve, named by FPuppetChannelId::CustomName
	FaceCurve
};

/** What kind of value a channel produces. */
UENUM(BlueprintType)
enum class EPuppetChannelType : uint8
{
	Scalar,
	Vector2,
	Vector,
	Transform
};

/** A parsed channel address. Build one with UPuppetChannelLibrary::ParseChannel. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetChannelId
{
	GENERATED_BODY()

	/** Which part of the frame this channel reads. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Channel")
	EPuppetChannelScope Scope = EPuppetChannelScope::None;

	/** Which field within the scope. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Channel")
	EPuppetChannelField Field = EPuppetChannelField::None;

	/** Key into FPuppetInputFrame::Custom when Scope is Custom; the ARKit curve name for Face curves. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Channel")
	FName CustomName;

	bool IsValid() const { return Scope != EPuppetChannelScope::None && Field != EPuppetChannelField::None; }
	FString ToString() const;
	EPuppetChannelType GetType() const;
};

/** A resolved channel value. Read the member matching Type; Scalar is always filled (vectors give their length). */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetChannelValue
{
	GENERATED_BODY()

	/** Kind of value. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Channel")
	EPuppetChannelType Type = EPuppetChannelType::Scalar;

	/** False if the channel is unknown or its source is not available this frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Channel")
	bool bValid = false;

	/** Scalar value (or vector length). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Channel")
	float Scalar = 0.f;

	/** 2D value for sticks and trackpads. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Channel")
	FVector2D Vector2 = FVector2D::ZeroVector;

	/** 3D value for velocities. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Channel")
	FVector Vector = FVector::ZeroVector;

	/** Transform value for poses. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Channel")
	FTransform Transform = FTransform::Identity;
};

/** State outside the input frame that some derived channels need (e.g. Pose.SinceGrab). Filled by the puppet layer. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetChannelContext
{
	GENERATED_BODY()

	/** Left controller pose when its current grab started. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Channel")
	FTransform LeftGrabStartPose = FTransform::Identity;

	/** Right controller pose when its current grab started. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Channel")
	FTransform RightGrabStartPose = FTransform::Identity;

	/** True while the left hand holds a grab. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Channel")
	bool bLeftGrabbing = false;

	/** True while the right hand holds a grab. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Channel")
	bool bRightGrabbing = false;
};

UCLASS()
class VRPUPPETEERRUNTIME_API UPuppetChannelLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Parse a channel name such as "R.Trigger", "L.Curl.Middle", "R.Thumbstick.X", "Head.Pose", "Hands.Distance" or "Custom.Foo". Case-insensitive. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Channel")
	static FPuppetChannelId ParseChannel(const FString& ChannelName, bool& bSuccess);

	/** The canonical name of a channel id, e.g. "R.Curl.Middle". */
	UFUNCTION(BlueprintPure, Category = "Puppet|Channel")
	static FString ChannelToString(const FPuppetChannelId& Channel);

	/** Resolve a channel against a frame. Context is only needed for Pose.SinceGrab. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Channel")
	static FPuppetChannelValue ResolveChannel(const FPuppetInputFrame& Frame, const FPuppetChannelId& Channel, const FPuppetChannelContext& Context);

	/** Parse and resolve in one call, returning the scalar value (0 if unknown). Convenient for debugging; profiles should parse once. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Channel")
	static float ResolveChannelScalarByName(const FPuppetInputFrame& Frame, const FString& ChannelName);

	/** Every registered channel name (custom channels excluded). Used by UI channel pickers. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Channel")
	static TArray<FString> GetAllChannelNames();
};
