#include "PuppetInputSource.h"

#include "PuppetInputComponent.h"
#include "VRPuppeteerLog.h"

#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Features/IModularFeatures.h"
#include "HeadMountedDisplayTypes.h"
#include "IHandTracker.h"
#include "IXRTrackingSystem.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "MotionControllerComponent.h"

UWorld* UPuppetInputSource::GetWorld() const
{
	return Owner ? Owner->GetWorld() : nullptr;
}

// ---------------------------------------------------------------------------------------------------------------------
// XR pose source

void UPuppetXRPoseSource::BeginSource(UPuppetInputComponent* InOwner)
{
	Super::BeginSource(InOwner);

	AActor* Actor = InOwner ? InOwner->GetOwner() : nullptr;
	if (!Actor)
	{
		return;
	}

	TArray<UMotionControllerComponent*> Controllers;
	Actor->GetComponents(Controllers);
	for (UMotionControllerComponent* MC : Controllers)
	{
		const FString Source = MC->GetTrackingMotionSource().ToString();
		if (!LeftController.IsValid() && Source.Contains(TEXT("Left")))
		{
			LeftController = MC;
		}
		else if (!RightController.IsValid() && Source.Contains(TEXT("Right")))
		{
			RightController = MC;
		}
	}
	Camera = Actor->FindComponentByClass<UCameraComponent>();
}

void UPuppetXRPoseSource::FillFrame(FPuppetInputFrame& Frame, float DeltaTime)
{
	AActor* Actor = Owner ? Owner->GetOwner() : nullptr;
	if (!Actor)
	{
		return;
	}
	// Relative to the VR origin (the actor) is tracking space.
	const FTransform Origin = Actor->GetActorTransform();

	auto ReadController = [&Origin](const TWeakObjectPtr<UMotionControllerComponent>& MC, FPuppetHandState& Hand)
	{
		if (MC.IsValid())
		{
			Hand.Pose = MC->GetComponentTransform().GetRelativeTransform(Origin);
			Hand.Pose.SetScale3D(FVector::OneVector);
			Hand.bTracked = MC->IsTracked();
		}
	};
	ReadController(LeftController, Frame.Left);
	ReadController(RightController, Frame.Right);

	if (Camera.IsValid())
	{
		Frame.Head.Pose = Camera->GetComponentTransform().GetRelativeTransform(Origin);
		Frame.Head.Pose.SetScale3D(FVector::OneVector);
		Frame.Head.bTracked = GEngine && GEngine->XRSystem.IsValid() && GEngine->XRSystem->IsTracking(IXRTrackingSystem::HMDDeviceId);
	}
}

FString UPuppetXRPoseSource::GetDebugStatus() const
{
	return FString::Printf(TEXT("XR Pose: L=%s R=%s Cam=%s XR=%s"),
		LeftController.IsValid() ? TEXT("ok") : TEXT("missing"),
		RightController.IsValid() ? TEXT("ok") : TEXT("missing"),
		Camera.IsValid() ? TEXT("ok") : TEXT("missing"),
		(GEngine && GEngine->XRSystem.IsValid()) ? *GEngine->XRSystem->GetSystemName().ToString() : TEXT("none"));
}

// ---------------------------------------------------------------------------------------------------------------------
// Enhanced Input source

void UPuppetEnhancedInputSource::BeginSource(UPuppetInputComponent* InOwner)
{
	Super::BeginSource(InOwner);

	LoadedSet = ActionSet.LoadSynchronous();
	if (!LoadedSet)
	{
		Problem = FString::Printf(TEXT("action set not found: %s (run Scripts/create_input_assets.py)"), *ActionSet.ToString());
		UE_LOG(LogVRPuppeteer, Warning, TEXT("Enhanced Input source: %s"), *Problem);
	}
}

void UPuppetEnhancedInputSource::EndSource()
{
	if (ULocalPlayer* LP = ContextAddedTo.Get())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Sub = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			if (LoadedSet && LoadedSet->MappingContext)
			{
				Sub->RemoveMappingContext(LoadedSet->MappingContext);
			}
		}
	}
	ContextAddedTo.Reset();
}

UEnhancedPlayerInput* UPuppetEnhancedInputSource::ResolvePlayerInput()
{
	UWorld* World = GetWorld();
	if (!World || !LoadedSet)
	{
		return nullptr;
	}

	APlayerController* PC = nullptr;
	if (APawn* Pawn = Cast<APawn>(Owner->GetOwner()))
	{
		PC = Cast<APlayerController>(Pawn->GetController());
	}
	if (!PC)
	{
		PC = World->GetFirstPlayerController();
	}
	ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* Sub = LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Sub)
	{
		Problem = TEXT("no local player with Enhanced Input");
		return nullptr;
	}

	if (bAddMappingContext && LoadedSet->MappingContext && ContextAddedTo.Get() != LP)
	{
		Sub->AddMappingContext(LoadedSet->MappingContext, LoadedSet->Priority);
		ContextAddedTo = LP;
	}

	Problem.Reset();
	return Sub->GetPlayerInput();
}

void UPuppetEnhancedInputSource::FillHand(UEnhancedPlayerInput* Input, const FPuppetHandInputActions& Actions, FPuppetHandState& Hand)
{
	auto Axis = [Input](const UInputAction* Action) -> float
	{
		return Action ? Input->GetActionValue(Action).Get<float>() : 0.f;
	};
	auto Axis2 = [Input](const UInputAction* Action) -> FVector2D
	{
		return Action ? Input->GetActionValue(Action).Get<FVector2D>() : FVector2D::ZeroVector;
	};
	auto Button = [Input](const UInputAction* Action) -> bool
	{
		return Action ? Input->GetActionValue(Action).Get<bool>() : false;
	};

	Hand.Trigger = Axis(Actions.Trigger);
	Hand.GripValue = Axis(Actions.Grip);
	Hand.GripForce = Axis(Actions.GripForce);
	Hand.TrackpadForce = Axis(Actions.TrackpadForce);
	Hand.Thumbstick = Axis2(Actions.Thumbstick);
	Hand.Trackpad = Axis2(Actions.Trackpad);
	Hand.bTrackpadTouched = Button(Actions.TrackpadTouch);
	Hand.TriggerClick.bPressed = Button(Actions.TriggerClick);
	Hand.TriggerClick.bTouched = Button(Actions.TriggerTouch);
	Hand.ThumbstickClick.bPressed = Button(Actions.ThumbstickClick);
	Hand.ThumbstickClick.bTouched = Button(Actions.ThumbstickTouch);
	Hand.A.bPressed = Button(Actions.A);
	Hand.A.bTouched = Button(Actions.ATouch);
	Hand.B.bPressed = Button(Actions.B);
	Hand.B.bTouched = Button(Actions.BTouch);
}

void UPuppetEnhancedInputSource::FillFrame(FPuppetInputFrame& Frame, float DeltaTime)
{
	UEnhancedPlayerInput* Input = ResolvePlayerInput();
	if (!Input)
	{
		return;
	}

	FillHand(Input, LoadedSet->Left, Frame.Left);
	FillHand(Input, LoadedSet->Right, Frame.Right);

	auto AnyNonZero = [](const FPuppetHandState& H)
	{
		return H.Trigger > 0.f || H.GripValue > 0.f || H.GripForce > 0.f || H.TrackpadForce > 0.f
			|| !H.Thumbstick.IsNearlyZero() || !H.Trackpad.IsNearlyZero() || H.bTrackpadTouched
			|| H.TriggerClick.bPressed || H.TriggerClick.bTouched || H.ThumbstickClick.bPressed || H.ThumbstickClick.bTouched
			|| H.A.bPressed || H.A.bTouched || H.B.bPressed || H.B.bTouched;
	};
	if (AnyNonZero(Frame.Left) || AnyNonZero(Frame.Right))
	{
		LastNonZeroTime = FPlatformTime::Seconds();
		++NonZeroFrames;
	}
}

FString UPuppetEnhancedInputSource::GetDebugStatus() const
{
	if (!Problem.IsEmpty())
	{
		return FString::Printf(TEXT("Enhanced Input: %s"), *Problem);
	}
	const double Since = LastNonZeroTime < 0.0 ? -1.0 : FPlatformTime::Seconds() - LastNonZeroTime;
	return FString::Printf(TEXT("Enhanced Input: %s, frames with input=%lld, last input %s"),
		IsContextAdded() ? TEXT("context added") : TEXT("context not added"),
		NonZeroFrames,
		Since < 0.0 ? TEXT("never") : *FString::Printf(TEXT("%.1fs ago"), Since));
}

// ---------------------------------------------------------------------------------------------------------------------
// Hand curl source

bool UPuppetHandCurlSource::ComputeCurl(const TArray<FVector>& K, float ThumbMaxDeg, float FingerMaxDeg, float OpenDeg, FPuppetFingerCurl& OutCurl)
{
	if (K.Num() < EHandKeypointCount)
	{
		return false;
	}

	auto Idx = [](EHandKeypoint P) { return static_cast<int32>(P); };

	// Sum of bend angles along a chain of joints.
	auto ChainFlexion = [&K](const int32* Joints, int32 Count) -> float
	{
		float Sum = 0.f;
		for (int32 i = 0; i + 2 < Count; ++i)
		{
			const FVector A = (K[Joints[i + 1]] - K[Joints[i]]).GetSafeNormal();
			const FVector B = (K[Joints[i + 2]] - K[Joints[i + 1]]).GetSafeNormal();
			if (A.IsNearlyZero() || B.IsNearlyZero())
			{
				continue;
			}
			Sum += FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(A, B), -1.0, 1.0)));
		}
		return Sum;
	};

	auto Normalize = [OpenDeg](float Flexion, float MaxDeg)
	{
		const float Range = FMath::Max(MaxDeg - OpenDeg, 1.f);
		return FMath::Clamp((Flexion - OpenDeg) / Range, 0.f, 1.f);
	};

	const int32 Thumb[] = { Idx(EHandKeypoint::ThumbMetacarpal), Idx(EHandKeypoint::ThumbProximal), Idx(EHandKeypoint::ThumbDistal), Idx(EHandKeypoint::ThumbTip) };
	const int32 Index[] = { Idx(EHandKeypoint::IndexMetacarpal), Idx(EHandKeypoint::IndexProximal), Idx(EHandKeypoint::IndexIntermediate), Idx(EHandKeypoint::IndexDistal), Idx(EHandKeypoint::IndexTip) };
	const int32 Middle[] = { Idx(EHandKeypoint::MiddleMetacarpal), Idx(EHandKeypoint::MiddleProximal), Idx(EHandKeypoint::MiddleIntermediate), Idx(EHandKeypoint::MiddleDistal), Idx(EHandKeypoint::MiddleTip) };
	const int32 Ring[] = { Idx(EHandKeypoint::RingMetacarpal), Idx(EHandKeypoint::RingProximal), Idx(EHandKeypoint::RingIntermediate), Idx(EHandKeypoint::RingDistal), Idx(EHandKeypoint::RingTip) };
	const int32 Pinky[] = { Idx(EHandKeypoint::LittleMetacarpal), Idx(EHandKeypoint::LittleProximal), Idx(EHandKeypoint::LittleIntermediate), Idx(EHandKeypoint::LittleDistal), Idx(EHandKeypoint::LittleTip) };

	OutCurl.Thumb = Normalize(ChainFlexion(Thumb, UE_ARRAY_COUNT(Thumb)), ThumbMaxDeg);
	OutCurl.Index = Normalize(ChainFlexion(Index, UE_ARRAY_COUNT(Index)), FingerMaxDeg);
	OutCurl.Middle = Normalize(ChainFlexion(Middle, UE_ARRAY_COUNT(Middle)), FingerMaxDeg);
	OutCurl.Ring = Normalize(ChainFlexion(Ring, UE_ARRAY_COUNT(Ring)), FingerMaxDeg);
	OutCurl.Pinky = Normalize(ChainFlexion(Pinky, UE_ARRAY_COUNT(Pinky)), FingerMaxDeg);
	return true;
}

const TCHAR* UPuppetHandCurlSource::ReasonName(EReason Reason)
{
	switch (Reason)
	{
	case EReason::NoXRSystem: return TEXT("no XR system");
	case EReason::NoHandTracker: return TEXT("no hand tracker registered");
	case EReason::TrackerStateInvalid: return TEXT("hand tracker state invalid");
	case EReason::NoJoints: return TEXT("tracker returned no joints");
	case EReason::NotTracked: return TEXT("joints present but hand not tracked");
	case EReason::BadJointCount: return TEXT("unexpected joint count");
	case EReason::ValidFromXR: return TEXT("valid (XR system)");
	case EReason::ValidFromTracker: return TEXT("valid (hand tracker)");
	default: return TEXT("?");
	}
}

void UPuppetHandCurlSource::BeginSource(UPuppetInputComponent* InOwner)
{
	Super::BeginSource(InOwner);
	FMemory::Memzero(ReasonFrames, sizeof(ReasonFrames));

	TArray<IHandTracker*> Trackers = IModularFeatures::Get().GetModularFeatureImplementations<IHandTracker>(IHandTracker::GetModularFeatureName());
	HandTrackerCount = Trackers.Num();
	TArray<FString> Names;
	for (const IHandTracker* Tracker : Trackers)
	{
		Names.Add(Tracker->GetHandTrackerDeviceTypeName().ToString());
	}
	HandTrackerNames = Names.Num() ? FString::Join(Names, TEXT(", ")) : FString(TEXT("none"));
}

UPuppetHandCurlSource::EReason UPuppetHandCurlSource::ReadHand(EControllerHand Hand, FPuppetHandState& Out)
{
	Out.bCurlValid = false;

	IXRTrackingSystem* XR = (GEngine && GEngine->XRSystem.IsValid()) ? GEngine->XRSystem.Get() : nullptr;
	if (!XR)
	{
		return EReason::NoXRSystem;
	}

	// 1) The XR system's hand tracking state.
	FXRHandTrackingState State;
	XR->GetHandTrackingState(GetWorld(), EXRSpaceType::XRTrackingSpace, Hand, State);
	if (State.bValid && State.TrackingStatus != ETrackingStatus::NotTracked)
	{
		LastDeviceName = State.DeviceName;
		Out.bCurlValid = ComputeCurl(State.HandKeyLocations, ThumbMaxFlexionDeg, FingerMaxFlexionDeg, OpenFlexionDeg, Out.Curl);
		return Out.bCurlValid ? EReason::ValidFromXR : EReason::BadJointCount;
	}

	// 2) The hand tracker directly, which also tells us which step has no data.
	TArray<IHandTracker*> Trackers = IModularFeatures::Get().GetModularFeatureImplementations<IHandTracker>(IHandTracker::GetModularFeatureName());
	if (Trackers.Num() == 0)
	{
		return EReason::NoHandTracker;
	}

	EReason Best = EReason::TrackerStateInvalid;
	for (IHandTracker* Tracker : Trackers)
	{
		if (!Tracker->IsHandTrackingStateValid())
		{
			continue;
		}
		TArray<FVector> Positions;
		TArray<FQuat> Rotations;
		TArray<float> Radii;
		bool bIsTracked = false;
		if (!Tracker->GetAllKeypointStates(Hand, Positions, Rotations, Radii, bIsTracked) || Positions.Num() == 0)
		{
			Best = FMath::Max(Best, EReason::NoJoints);
			continue;
		}
		if (!bIsTracked)
		{
			Best = FMath::Max(Best, EReason::NotTracked);
			continue;
		}
		if (!bFallBackToHandTracker)
		{
			// Data exists but the XR system did not hand it over; report it without using it.
			Best = FMath::Max(Best, EReason::NotTracked);
			continue;
		}
		LastDeviceName = Tracker->GetHandTrackerDeviceTypeName();
		if (ComputeCurl(Positions, ThumbMaxFlexionDeg, FingerMaxFlexionDeg, OpenFlexionDeg, Out.Curl))
		{
			Out.bCurlValid = true;
			return EReason::ValidFromTracker;
		}
		Best = FMath::Max(Best, EReason::BadJointCount);
	}
	return Best;
}

void UPuppetHandCurlSource::FillFrame(FPuppetInputFrame& Frame, float DeltaTime)
{
	LastReason[0] = ReadHand(EControllerHand::Left, Frame.Left);
	LastReason[1] = ReadHand(EControllerHand::Right, Frame.Right);
	++ReasonFrames[0][(int32)LastReason[0]];
	++ReasonFrames[1][(int32)LastReason[1]];
}

FString UPuppetHandCurlSource::GetDebugStatus() const
{
	auto Counts = [this](int32 HandIndex)
	{
		TArray<FString> Parts;
		for (int32 R = 0; R < (int32)EReason::Count; ++R)
		{
			if (ReasonFrames[HandIndex][R] > 0)
			{
				Parts.Add(FString::Printf(TEXT("%s x%lld"), ReasonName((EReason)R), ReasonFrames[HandIndex][R]));
			}
		}
		return Parts.Num() ? FString::Join(Parts, TEXT(", ")) : FString(TEXT("-"));
	};

	return FString::Printf(TEXT("Hand curl (OpenXR hand tracking): trackers=%d [%s] device=%s\n      L now: %s | frames: %s\n      R now: %s | frames: %s"),
		HandTrackerCount, *HandTrackerNames,
		LastDeviceName.IsNone() ? TEXT("-") : *LastDeviceName.ToString(),
		ReasonName(LastReason[0]), *Counts(0),
		ReasonName(LastReason[1]), *Counts(1));
}
