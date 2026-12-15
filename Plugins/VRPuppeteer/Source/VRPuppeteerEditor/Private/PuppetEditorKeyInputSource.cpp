#include "PuppetEditorKeyInputSource.h"

#include "PuppetSlateKeyTap.h"

namespace
{
	FName IndexKey(const TCHAR* Side, const TCHAR* Suffix)
	{
		return FName(*FString::Printf(TEXT("ValveIndex_%s_%s"), Side, Suffix));
	}

	void FillHand(const FPuppetSlateKeyTap& Tap, const TCHAR* Side, FPuppetHandState& Hand)
	{
		auto Axis = [&](const TCHAR* Suffix) { return Tap.GetAnalog(IndexKey(Side, Suffix)); };
		auto Button = [&](const TCHAR* Suffix) { return Tap.IsDown(IndexKey(Side, Suffix)); };

		Hand.Trigger = Axis(TEXT("Trigger_Axis"));
		Hand.GripValue = Axis(TEXT("Grip_Axis"));
		Hand.GripForce = Axis(TEXT("Grip_Force"));
		Hand.TrackpadForce = Axis(TEXT("Trackpad_Force"));
		Hand.Thumbstick = FVector2D(Axis(TEXT("Thumbstick_X")), Axis(TEXT("Thumbstick_Y")));
		Hand.Trackpad = FVector2D(Axis(TEXT("Trackpad_X")), Axis(TEXT("Trackpad_Y")));
		Hand.bTrackpadTouched = Button(TEXT("Trackpad_Touch"));
		Hand.TriggerClick.bPressed = Button(TEXT("Trigger_Click"));
		Hand.TriggerClick.bTouched = Button(TEXT("Trigger_Touch"));
		Hand.ThumbstickClick.bPressed = Button(TEXT("Thumbstick_Click"));
		Hand.ThumbstickClick.bTouched = Button(TEXT("Thumbstick_Touch"));
		Hand.A.bPressed = Button(TEXT("A_Click"));
		Hand.A.bTouched = Button(TEXT("A_Touch"));
		Hand.B.bPressed = Button(TEXT("B_Click"));
		Hand.B.bTouched = Button(TEXT("B_Touch"));
	}

	bool AnyInput(const FPuppetHandState& H)
	{
		return H.Trigger > 0.f || H.GripValue > 0.f || H.GripForce > 0.f || H.TrackpadForce > 0.f
			|| !H.Thumbstick.IsNearlyZero() || !H.Trackpad.IsNearlyZero() || H.bTrackpadTouched
			|| H.TriggerClick.bPressed || H.TriggerClick.bTouched || H.ThumbstickClick.bPressed || H.ThumbstickClick.bTouched
			|| H.A.bPressed || H.A.bTouched || H.B.bPressed || H.B.bTouched;
	}
}

void UPuppetEditorKeyInputSource::BeginSource(UPuppetInputComponent* InOwner)
{
	Super::BeginSource(InOwner);
	FPuppetSlateKeyTap::Get();
}

void UPuppetEditorKeyInputSource::FillFrame(FPuppetInputFrame& Frame, float DeltaTime)
{
	const TSharedPtr<FPuppetSlateKeyTap> Tap = FPuppetSlateKeyTap::Get();
	if (!Tap.IsValid())
	{
		return;
	}
	FillHand(*Tap, TEXT("Left"), Frame.Left);
	FillHand(*Tap, TEXT("Right"), Frame.Right);
	if (AnyInput(Frame.Left) || AnyInput(Frame.Right))
	{
		++NonZeroFrames;
		LastNonZeroTime = FPlatformTime::Seconds();
	}
}

FString UPuppetEditorKeyInputSource::GetDebugStatus() const
{
	const TSharedPtr<FPuppetSlateKeyTap> Tap = FPuppetSlateKeyTap::Get();
	const double Since = LastNonZeroTime < 0.0 ? -1.0 : FPlatformTime::Seconds() - LastNonZeroTime;
	return FString::Printf(TEXT("Index keys (editor): frames with input=%lld, last input %s\n      key downs seen: %s"),
		NonZeroFrames, Since < 0.0 ? TEXT("never") : *FString::Printf(TEXT("%.1fs ago"), Since),
		Tap.IsValid() ? *Tap->DescribeDownCounts(TEXT("ValveIndex")) : TEXT("no Slate"));
}
