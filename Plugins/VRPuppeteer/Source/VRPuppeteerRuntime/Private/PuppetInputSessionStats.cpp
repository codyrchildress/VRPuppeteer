#include "PuppetInputSessionStats.h"

FString FPuppetInputSessionStats::FRange::ToString() const
{
	return HasData() ? FString::Printf(TEXT("%+.2f..%+.2f"), Min, Max) : FString(TEXT("n/a"));
}

void FPuppetInputSessionStats::FEdges::Add(bool bPressed, bool bTouched)
{
	if (bPressed && !bWasPressed) { ++Presses; }
	if (bTouched && !bWasTouched) { ++Touches; }
	bWasPressed = bPressed;
	bWasTouched = bTouched;
}

void FPuppetInputSessionStats::FPoseContinuity::Add(bool bTracked, const FTransform& Pose, int64 FrameIndex)
{
	if (bTracked)
	{
		++TrackedFrames;
		PositionBox += Pose.GetLocation();
		if (bHasPrev && bWasTracked)
		{
			const float Jump = (float)FVector::Dist(Pose.GetLocation(), Prev.GetLocation());
			if (Jump > MaxJump)
			{
				MaxJump = Jump;
				MaxJumpFrame = FrameIndex;
			}
			if (Pose.GetLocation() == Prev.GetLocation() && Pose.GetRotation() == Prev.GetRotation())
			{
				++StaleFrames;
			}
		}
		Prev = Pose;
		bHasPrev = true;
	}
	else if (bWasTracked)
	{
		++Dropouts;
	}
	bWasTracked = bTracked;
}

FString FPuppetInputSessionStats::FPoseContinuity::ToString(int64 TotalFrames) const
{
	const FVector S = PositionBox.IsValid ? PositionBox.GetSize() : FVector::ZeroVector;
	return FString::Printf(TEXT("tracked %lld/%lld frames (%d dropouts), moved within %s, largest frame-to-frame jump %.1f cm (frame %lld), unchanged-pose frames %lld"),
		TrackedFrames, TotalFrames, Dropouts,
		PositionBox.IsValid ? *FString::Printf(TEXT("%.0f x %.0f x %.0f cm"), S.X, S.Y, S.Z) : TEXT("n/a"),
		MaxJump, MaxJumpFrame, StaleFrames);
}

void FPuppetInputSessionStats::FHandStats::Add(const FPuppetHandState& Hand, int64 FrameIndex)
{
	Pose.Add(Hand.bTracked, Hand.Pose, FrameIndex);
	if (Hand.bTracked)
	{
		MaxSpeed = FMath::Max(MaxSpeed, (float)Hand.LinearVelocity.Size());
		MaxAngularSpeed = FMath::Max(MaxAngularSpeed, (float)Hand.AngularVelocity.Size());
	}

	Trigger.Add(Hand.Trigger);
	Grip.Add(Hand.GripValue);
	GripForce.Add(Hand.GripForce);
	TrackpadForce.Add(Hand.TrackpadForce);
	StickX.Add(Hand.Thumbstick.X);
	StickY.Add(Hand.Thumbstick.Y);
	if (Hand.bTrackpadTouched)
	{
		PadX.Add(Hand.Trackpad.X);
		PadY.Add(Hand.Trackpad.Y);
	}

	TriggerClick.Add(Hand.TriggerClick.bPressed, Hand.TriggerClick.bTouched);
	ThumbstickClick.Add(Hand.ThumbstickClick.bPressed, Hand.ThumbstickClick.bTouched);
	A.Add(Hand.A.bPressed, Hand.A.bTouched);
	B.Add(Hand.B.bPressed, Hand.B.bTouched);
	TrackpadTouch.Add(false, Hand.bTrackpadTouched);

	if (Hand.bCurlValid)
	{
		++CurlValidFrames;
		for (int32 F = 0; F < 5; ++F)
		{
			Curl[F].Add(Hand.Curl.Get((EPuppetFinger)F));
		}
	}
}

void FPuppetInputSessionStats::Reset()
{
	*this = FPuppetInputSessionStats();
}

void FPuppetInputSessionStats::AddFrame(const FPuppetInputFrame& Frame, double Timestamp)
{
	if (Frames == 0)
	{
		FirstTime = Timestamp;
	}
	LastTime = Timestamp;
	++Frames;

	Left.Add(Frame.Left, Frames);
	Right.Add(Frame.Right, Frames);
	Head.Add(Frame.Head.bTracked, Frame.Head.Pose, Frames);

	if (bFaceWasTracked && !Frame.Face.bTracked)
	{
		++FaceLosses;
	}
	bFaceWasTracked = Frame.Face.bTracked;
	if (Frame.Face.bTracked)
	{
		++FaceTrackedFrames;
		FaceJaw.Add(Frame.Face.Get(EPuppetFaceCurve::JawOpen));
		FaceBlinkL.Add(Frame.Face.Get(EPuppetFaceCurve::EyeBlinkLeft));
		FaceBlinkR.Add(Frame.Face.Get(EPuppetFaceCurve::EyeBlinkRight));
		FaceSmileL.Add(Frame.Face.Get(EPuppetFaceCurve::MouthSmileLeft));
		FaceBrowInner.Add(Frame.Face.Get(EPuppetFaceCurve::BrowInnerUp));
		FaceHeadYaw.Add(Frame.Face.Get(EPuppetFaceCurve::HeadYaw));
		FaceHeadPitch.Add(Frame.Face.Get(EPuppetFaceCurve::HeadPitch));
		FaceHeadRoll.Add(Frame.Face.Get(EPuppetFaceCurve::HeadRoll));
	}
}

namespace
{
	FString Edges(const FPuppetInputSessionStats::FEdges& E)
	{
		return FString::Printf(TEXT("press x%d touch x%d"), E.Presses, E.Touches);
	}

	const TCHAR* FingerNames[5] = { TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
}

void FPuppetInputSessionStats::AppendHand(FString& Out, const TCHAR* Label, const FHandStats& H, TArray<FString>& NeverChanged) const
{
	Out += FString::Printf(TEXT("%s %s\n"), Label, *H.Pose.ToString(Frames));
	Out += FString::Printf(TEXT("   max speed %.0f cm/s, max turn %.0f deg/s\n"), H.MaxSpeed, H.MaxAngularSpeed);
	Out += FString::Printf(TEXT("   trigger %s (click %s) | grip %s force %s\n"),
		*H.Trigger.ToString(), *Edges(H.TriggerClick), *H.Grip.ToString(), *H.GripForce.ToString());
	Out += FString::Printf(TEXT("   stick X %s Y %s (click %s) | pad X %s Y %s touch x%d force %s\n"),
		*H.StickX.ToString(), *H.StickY.ToString(), *Edges(H.ThumbstickClick),
		*H.PadX.ToString(), *H.PadY.ToString(), H.TrackpadTouch.Touches, *H.TrackpadForce.ToString());
	Out += FString::Printf(TEXT("   A %s | B %s\n"), *Edges(H.A), *Edges(H.B));

	FString Curls;
	for (int32 F = 0; F < 5; ++F)
	{
		Curls += FString::Printf(TEXT(" %s %s"), FingerNames[F], *H.Curl[F].ToString());
	}
	Out += FString::Printf(TEXT("   curl valid %lld/%lld frames:%s\n"), H.CurlValidFrames, Frames, *Curls);

	const FString P = FString(Label).TrimEnd() + TEXT(".");
	if (H.Pose.TrackedFrames == 0) { NeverChanged.Add(P + TEXT("Tracked")); }
	if (!H.Trigger.Moved()) { NeverChanged.Add(P + TEXT("Trigger")); }
	if (!H.Grip.Moved()) { NeverChanged.Add(P + TEXT("Grip")); }
	if (!H.GripForce.Moved()) { NeverChanged.Add(P + TEXT("GripForce")); }
	if (!H.StickX.Moved()) { NeverChanged.Add(P + TEXT("Thumbstick.X")); }
	if (!H.StickY.Moved()) { NeverChanged.Add(P + TEXT("Thumbstick.Y")); }
	if (!H.PadX.Moved()) { NeverChanged.Add(P + TEXT("Trackpad.X")); }
	if (!H.PadY.Moved()) { NeverChanged.Add(P + TEXT("Trackpad.Y")); }
	if (!H.TrackpadForce.Moved()) { NeverChanged.Add(P + TEXT("TrackpadForce")); }
	if (H.TrackpadTouch.Touches == 0) { NeverChanged.Add(P + TEXT("Trackpad.Touch")); }
	auto CheckButton = [&](const FEdges& E, const TCHAR* Name)
	{
		if (E.Presses == 0) { NeverChanged.Add(P + Name + TEXT(".Press")); }
		if (E.Touches == 0) { NeverChanged.Add(P + Name + TEXT(".Touch")); }
	};
	CheckButton(H.TriggerClick, TEXT("TriggerClick"));
	CheckButton(H.ThumbstickClick, TEXT("ThumbstickClick"));
	CheckButton(H.A, TEXT("A"));
	CheckButton(H.B, TEXT("B"));
	if (H.CurlValidFrames == 0)
	{
		NeverChanged.Add(P + TEXT("CurlValid"));
	}
	else
	{
		for (int32 F = 0; F < 5; ++F)
		{
			if (!H.Curl[F].Moved()) { NeverChanged.Add(P + TEXT("Curl.") + FingerNames[F]); }
		}
	}
}

FString FPuppetInputSessionStats::BuildSummary() const
{
	FString Out;
	Out += FString::Printf(TEXT("%lld frames over %.1f s\n"), Frames, LastTime - FirstTime);
	Out += FString::Printf(TEXT("HEAD  %s\n"), *Head.ToString(Frames));

	TArray<FString> NeverChanged;
	if (Head.TrackedFrames == 0)
	{
		NeverChanged.Add(TEXT("Head.Tracked"));
	}
	AppendHand(Out, TEXT("L    "), Left, NeverChanged);
	AppendHand(Out, TEXT("R    "), Right, NeverChanged);
	// The face is optional (no phone = no face), so it never counts as "never changed".
	if (FaceTrackedFrames > 0)
	{
		Out += FString::Printf(TEXT("FACE  tracked %lld/%lld frames, lost %d times; jaw %s blink L %s R %s smile L %s brows %s; head yaw %s pitch %s roll %s deg\n"),
			FaceTrackedFrames, Frames, FaceLosses, *FaceJaw.ToString(), *FaceBlinkL.ToString(), *FaceBlinkR.ToString(), *FaceSmileL.ToString(),
			*FaceBrowInner.ToString(), *FaceHeadYaw.ToString(), *FaceHeadPitch.ToString(), *FaceHeadRoll.ToString());
	}
	else
	{
		Out += TEXT("FACE  no iPhone face this session\n");
	}

	Out += NeverChanged.Num() == 0
		? FString(TEXT("Never changed: (none)"))
		: FString::Printf(TEXT("Never changed (%d): %s"), NeverChanged.Num(), *FString::Join(NeverChanged, TEXT(", ")));
	return Out;
}
