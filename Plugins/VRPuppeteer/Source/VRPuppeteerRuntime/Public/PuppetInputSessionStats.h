// VRPuppeteer — per-session input statistics.
// Accumulates every produced FPuppetInputFrame and formats a plain-text summary for the log,
// so a hardware run can be checked afterwards without watching the live readout.

#pragma once

#include "CoreMinimal.h"
#include "PuppetInputTypes.h"

/** Accumulates input frames over one play session (or one front end, if it switches) and summarizes them. */
class VRPUPPETEERRUNTIME_API FPuppetInputSessionStats
{
public:
	/** Below this min-to-max span, an analog value counts as "never moved". */
	static constexpr float MovedThreshold = 0.05f;

	void Reset();
	void AddFrame(const FPuppetInputFrame& Frame, double Timestamp);

	int64 GetFrameCount() const { return Frames; }

	/**
	 * Multi-line summary: per hand, tracked frames, movement range, each analog value's min..max,
	 * press/touch counts for each button, curl validity and per-finger ranges,
	 * then a "never changed" list of fields that stayed put.
	 */
	FString BuildSummary() const;

	/** Min/max of one scalar. */
	struct FRange
	{
		float Min = TNumericLimits<float>::Max();
		float Max = TNumericLimits<float>::Lowest();
		void Add(float V) { Min = FMath::Min(Min, V); Max = FMath::Max(Max, V); }
		bool HasData() const { return Min <= Max; }
		bool Moved() const { return HasData() && (Max - Min) >= MovedThreshold; }
		FString ToString() const;
	};

	/** Rising-edge counts of a button's press and touch. */
	struct FEdges
	{
		int32 Presses = 0;
		int32 Touches = 0;
		bool bWasPressed = false;
		bool bWasTouched = false;
		void Add(bool bPressed, bool bTouched);
	};

	/** Pose continuity: tracking dropouts, the largest frame-to-frame jump, and frames whose pose did not change. */
	struct FPoseContinuity
	{
		int64 TrackedFrames = 0;
		FBox PositionBox = FBox(ForceInit);
		int32 Dropouts = 0;
		float MaxJump = 0.f;
		int64 MaxJumpFrame = 0;
		int64 StaleFrames = 0;
		bool bWasTracked = false;
		bool bHasPrev = false;
		FTransform Prev = FTransform::Identity;
		void Add(bool bTracked, const FTransform& Pose, int64 FrameIndex);
		FString ToString(int64 TotalFrames) const;
	};

	struct FHandStats
	{
		FPoseContinuity Pose;
		float MaxSpeed = 0.f;
		float MaxAngularSpeed = 0.f;
		FRange Trigger, Grip, GripForce, TrackpadForce, StickX, StickY, PadX, PadY;
		FEdges TriggerClick, ThumbstickClick, A, B, TrackpadTouch;
		int64 CurlValidFrames = 0;
		FRange Curl[5];

		void Add(const FPuppetHandState& Hand, int64 FrameIndex);
	};

	const FHandStats& GetHand(EPuppetHand Hand) const { return Hand == EPuppetHand::Left ? Left : Right; }

private:
	void AppendHand(FString& Out, const TCHAR* Label, const FHandStats& H, TArray<FString>& NeverChanged) const;

	int64 Frames = 0;
	double FirstTime = 0.0;
	double LastTime = 0.0;
	FHandStats Left;
	FHandStats Right;
	FPoseContinuity Head;

	/** The iPhone face: frames with a face, times it was lost, and the range of a few curves. */
	int64 FaceTrackedFrames = 0;
	int32 FaceLosses = 0;
	bool bFaceWasTracked = false;
	FRange FaceJaw, FaceBlinkL, FaceBlinkR, FaceSmileL, FaceBrowInner, FaceHeadYaw, FaceHeadPitch, FaceHeadRoll;

public:
	const FPoseContinuity& GetHead() const { return Head; }
};
