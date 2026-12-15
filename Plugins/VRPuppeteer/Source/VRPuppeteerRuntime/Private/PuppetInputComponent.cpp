#include "PuppetInputComponent.h"
#include "PuppetTake.h"
#include "PuppetTakeRecorder.h"

#include "PuppetChannels.h"
#include "PuppetInputSource.h"
#include "PuppetStage.h"
#include "VRPuppeteerLog.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

UPuppetInputComponent::UPuppetInputComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	// Lets the editor input host run outside Play; the tick returns at once while not running.
	bTickInEditor = true;

	VRSources.Add(CreateDefaultSubobject<UPuppetXRPoseSource>(TEXT("VRPose")));
	VRSources.Add(CreateDefaultSubobject<UPuppetEnhancedInputSource>(TEXT("VRButtons")));
	VRSources.Add(CreateDefaultSubobject<UPuppetHandCurlSource>(TEXT("VRCurl")));
}

static EPuppetFrontEnd ResolveFrontEnd(EPuppetFrontEnd Requested)
{
	if (Requested != EPuppetFrontEnd::Auto)
	{
		return Requested;
	}
	return (GEngine && GEngine->IsStereoscopic3D()) ? EPuppetFrontEnd::VR : EPuppetFrontEnd::Monitor;
}

const TArray<TObjectPtr<UPuppetInputSource>>& UPuppetInputComponent::GetActiveSources() const
{
	return ActiveFrontEnd == EPuppetFrontEnd::Monitor ? MonitorSources : VRSources;
}

namespace
{
	TArray<TWeakObjectPtr<UPuppetInputComponent>>& RunningInputs()
	{
		static TArray<TWeakObjectPtr<UPuppetInputComponent>> Running;
		return Running;
	}
}

UPuppetInputComponent* UPuppetInputComponent::FindRunning(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	for (const TWeakObjectPtr<UPuppetInputComponent>& Weak : RunningInputs())
	{
		UPuppetInputComponent* Input = Weak.Get();
		if (Input && Input->bRunning && Input->GetWorld() == World)
		{
			return Input;
		}
	}
	return nullptr;
}

void UPuppetInputComponent::BeginPlay()
{
	Super::BeginPlay();
	if (bRunInPlay)
	{
		StartInput();
	}
}

static bool IsEditorWorld(const UActorComponent* Component)
{
	const UWorld* World = Component->GetWorld();
	return World && World->WorldType == EWorldType::Editor;
}

void UPuppetInputComponent::OnRegister()
{
	Super::OnRegister();
	if (bRunInEditor && IsEditorWorld(this) && !HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		StartInput();
	}
}

void UPuppetInputComponent::OnUnregister()
{
	if (IsEditorWorld(this))
	{
		StopInput();
	}
	Super::OnUnregister();
}

void UPuppetInputComponent::StartInput()
{
	if (bRunning)
	{
		return;
	}

	if (MonitorSources.Num() == 0)
	{
		if (UClass* PoseClass = DefaultMonitorPoseSourceClass.TryLoadClass<UPuppetInputSource>())
		{
			MonitorSources.Add(NewObject<UPuppetInputSource>(this, PoseClass, TEXT("MonitorPose")));
		}
		else
		{
			UE_LOG(LogVRPuppeteer, Warning, TEXT("Monitor pose source class not found: %s"), *DefaultMonitorPoseSourceClass.ToString());
		}
		UClass* ButtonClass = DefaultMonitorButtonSourceClass.TryLoadClass<UPuppetInputSource>();
		if (!ButtonClass)
		{
			UE_LOG(LogVRPuppeteer, Warning, TEXT("Monitor button source class not found: %s; using the play-mode Enhanced Input source"), *DefaultMonitorButtonSourceClass.ToString());
			ButtonClass = UPuppetEnhancedInputSource::StaticClass();
		}
		MonitorSources.Add(NewObject<UPuppetInputSource>(this, ButtonClass, TEXT("MonitorButtons")));
		MonitorSources.Add(NewObject<UPuppetHandCurlSource>(this, TEXT("MonitorCurl")));
	}

	// Face capture: one face source per front end, appended here rather than in the constructor so pawns and
	// input hosts saved before face capture existed get it too.
	if (!DefaultFaceSourceClass.IsNull())
	{
		if (UClass* FaceClass = DefaultFaceSourceClass.TryLoadClass<UPuppetInputSource>())
		{
			auto AddFace = [this, FaceClass](TArray<TObjectPtr<UPuppetInputSource>>& Sources, const TCHAR* Name)
			{
				if (!Sources.ContainsByPredicate([FaceClass](const UPuppetInputSource* S) { return S && S->IsA(FaceClass); }))
				{
					Sources.Add(NewObject<UPuppetInputSource>(this, FaceClass, Name));
				}
			};
			AddFace(VRSources, TEXT("VRFace"));
			AddFace(MonitorSources, TEXT("MonitorFace"));
		}
		else
		{
			UE_LOG(LogVRPuppeteer, Warning, TEXT("Face source class not found: %s"), *DefaultFaceSourceClass.ToString());
		}
	}

	ResolveStage();
	StartTime = FPlatformTime::Seconds();

	ActiveFrontEnd = ResolveFrontEnd(FrontEnd);
	for (UPuppetInputSource* Source : GetActiveSources())
	{
		if (Source)
		{
			Source->BeginSource(this);
		}
	}
	bRunning = true;
	RunningInputs().RemoveAll([](const TWeakObjectPtr<UPuppetInputComponent>& W) { return !W.IsValid(); });
	RunningInputs().AddUnique(this);
	UE_LOG(LogVRPuppeteer, Log, TEXT("Puppet input started on %s, front end: %s"), *GetNameSafe(GetOwner()), ActiveFrontEnd == EPuppetFrontEnd::VR ? TEXT("VR") : TEXT("Monitor"));
}

void UPuppetInputComponent::LogSessionSummary()
{
	const TCHAR* FrontEndName = ActiveFrontEnd == EPuppetFrontEnd::VR ? TEXT("VR") : TEXT("Monitor");
	UE_LOG(LogVRPuppeteer, Display, TEXT("==== Puppet input summary (front end %s) ===="), FrontEndName);

	TArray<FString> Lines;
	SessionStats.BuildSummary().ParseIntoArrayLines(Lines, false);
	for (const FString& Line : Lines)
	{
		UE_LOG(LogVRPuppeteer, Display, TEXT("  %s"), *Line);
	}
	UE_LOG(LogVRPuppeteer, Display, TEXT("  Sources:"));
	for (const UPuppetInputSource* Source : GetActiveSources())
	{
		if (Source)
		{
			TArray<FString> StatusLines;
			Source->GetDebugStatus().ParseIntoArrayLines(StatusLines, false);
			for (int32 I = 0; I < StatusLines.Num(); ++I)
			{
				UE_LOG(LogVRPuppeteer, Display, TEXT("    %s%s"), (I == 0 && !Source->bEnabled) ? TEXT("(disabled) ") : TEXT(""), *StatusLines[I]);
			}
		}
	}
	UE_LOG(LogVRPuppeteer, Display, TEXT("==== end of summary ===="));

	SessionStats.Reset();
}

void UPuppetInputComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopInput();
	Super::EndPlay(EndPlayReason);
}

void UPuppetInputComponent::StopInput()
{
	if (!bRunning)
	{
		return;
	}
	// Before the sources end, so their status lines still describe the session.
	if (bLogSessionSummary && SessionStats.GetFrameCount() > 0)
	{
		LogSessionSummary();
	}

	for (UPuppetInputSource* Source : GetActiveSources())
	{
		if (Source)
		{
			Source->EndSource();
		}
	}
	bRunning = false;
	RunningInputs().RemoveAll([this](const TWeakObjectPtr<UPuppetInputComponent>& W) { return !W.IsValid() || W.Get() == this; });
}

void UPuppetInputComponent::ResolveStage()
{
	if (!Stage && GetWorld())
	{
		for (TActorIterator<APuppetStage> It(GetWorld()); It; ++It)
		{
			Stage = *It;
			break;
		}
	}
}

float UPuppetInputComponent::GetStageScale() const
{
	return Stage ? Stage->StageScale : 1.f;
}

// ---------------------------------------------------------------------------------------------------------------------
// Monitor stage

FTransform FPuppetMonitorStage::ToStage(const FTransform& TrackingPose, const FVector& Anchor, float AnchorYawDeg, float Scale)
{
	const FQuat Unyaw = FRotator(0.f, -AnchorYawDeg, 0.f).Quaternion();
	return FTransform(
		(Unyaw * TrackingPose.GetRotation()).GetNormalized(),
		Unyaw.RotateVector(TrackingPose.GetLocation() - Anchor) * Scale,
		TrackingPose.GetScale3D());
}

FTransform FPuppetMonitorStage::StageToWorld(const FTransform& View, float DistanceAhead, float DropBelow)
{
	const FRotator Level(0.f, View.Rotator().Yaw, 0.f);
	return FTransform(Level.Quaternion(), View.GetLocation() + Level.Vector() * DistanceAhead - FVector(0, 0, DropBelow));
}

void FPuppetMonitorStage::AnchorFromHands(const FVector& Left, const FVector& Right, FVector& OutAnchor, float& OutYawDeg)
{
	OutAnchor = (Left + Right) * 0.5f;
	FVector RightDir = Right - Left;
	RightDir.Z = 0.f;
	if (!RightDir.Normalize())
	{
		OutYawDeg = 0.f;
		return;
	}
	// Facing the screen with the hands side by side: forward is perpendicular to the left -> right line (X fwd, Y right, Z up).
	OutYawDeg = FVector::CrossProduct(RightDir, FVector::UpVector).Rotation().Yaw;
}

FQuat FPuppetMonitorStage::ResetRotation(const FQuat& StageRotation, const FQuat& StageRotationAtRecenter)
{
	// The turn since recentre, measured in stage space: Now * AtRecenter^-1. Identity at recentre; a yaw of the real
	// controller is the same yaw of the hand.
	return (StageRotation * StageRotationAtRecenter.Inverse()).GetNormalized();
}

TFunction<bool(FTransform&)>& UPuppetInputComponent::EditorViewProvider()
{
	static TFunction<bool(FTransform&)> Provider;
	return Provider;
}

bool UPuppetInputComponent::GetViewTransform(FTransform& Out) const
{
	if (ReplayTake && ReplayTake->View.IsValidIndex(ReplayIndex))
	{
		Out = ReplayTake->View[ReplayIndex]; // re-perform: the take's camera (stick walk is relative to it)
		return true;
	}
	const UWorld* World = GetWorld();
	if (World && World->WorldType == EWorldType::Editor)
	{
		return EditorViewProvider() ? EditorViewProvider()(Out) : false;
	}
	if (const AActor* Actor = GetOwner())
	{
		if (const UCameraComponent* Camera = Actor->FindComponentByClass<UCameraComponent>())
		{
			Out = Camera->GetComponentTransform();
			return true;
		}
	}
	if (const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr)
	{
		if (PC->PlayerCameraManager)
		{
			Out = FTransform(PC->PlayerCameraManager->GetCameraRotation(), PC->PlayerCameraManager->GetCameraLocation());
			return true;
		}
	}
	return false;
}

bool UPuppetInputComponent::IsUsingMonitorStage() const
{
	if (ReplayTake)
	{
		return ReplayTake->bMonitorStage;
	}
	FTransform Unused;
	return ActiveFrontEnd == EPuppetFrontEnd::Monitor && MonitorStage.bFollowCamera && bAnchored && GetViewTransform(Unused);
}

void UPuppetInputComponent::Recenter()
{
	bRecenterRequested = true;
}

FTransform UPuppetInputComponent::GetStageToWorld() const
{
	if (ReplayTake && ReplayTake->StageToWorld.IsValidIndex(ReplayIndex))
	{
		return ReplayTake->StageToWorld[ReplayIndex];
	}
	FTransform View;
	if (ActiveFrontEnd == EPuppetFrontEnd::Monitor && MonitorStage.bFollowCamera && GetViewTransform(View))
	{
		return FPuppetMonitorStage::StageToWorld(View, MonitorStage.DistanceAhead, MonitorStage.DropBelowCamera);
	}
	if (Stage)
	{
		return Stage->GetStageToWorld();
	}
	// No stage: stage space is the owner's tracking space (the VR origin).
	if (const AActor* Actor = GetOwner())
	{
		return FTransform(Actor->GetActorQuat(), Actor->GetActorLocation(), FVector::OneVector);
	}
	return FTransform::Identity;
}

void UPuppetInputComponent::ComputeVelocity(TArray<FPoseSample>& History, FPuppetHandState& Hand, double Now)
{
	if (!Hand.bTracked)
	{
		History.Reset();
		Hand.LinearVelocity = FVector::ZeroVector;
		Hand.AngularVelocity = FVector::ZeroVector;
		return;
	}

	History.Add({ Now, Hand.Pose });
	// Keep the newest sample at least VelocityWindow older than now, drop anything before it.
	while (History.Num() > 2 && Now - History[1].Time >= VelocityWindow)
	{
		History.RemoveAt(0, 1, EAllowShrinking::No);
	}

	const FPoseSample& Oldest = History[0];
	const double Dt = Now - Oldest.Time;
	if (History.Num() < 2 || Dt < 1e-4)
	{
		Hand.LinearVelocity = FVector::ZeroVector;
		Hand.AngularVelocity = FVector::ZeroVector;
		return;
	}

	Hand.LinearVelocity = (Hand.Pose.GetLocation() - Oldest.Pose.GetLocation()) / Dt;

	FQuat Delta = Hand.Pose.GetRotation() * Oldest.Pose.GetRotation().Inverse();
	if (Delta.W < 0.0)
	{
		Delta = FQuat(-Delta.X, -Delta.Y, -Delta.Z, -Delta.W);
	}
	FVector Axis;
	double AngleRad;
	Delta.ToAxisAndAngle(Axis, AngleRad);
	Hand.AngularVelocity = Axis * FMath::RadiansToDegrees(AngleRad) / Dt;
}

void UPuppetInputComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bRunning)
	{
		return;
	}

	// Auto re-resolves every tick, so entering or leaving stereo swaps the sources.
	const EPuppetFrontEnd Wanted = ResolveFrontEnd(FrontEnd);
	if (Wanted != ActiveFrontEnd)
	{
		if (bLogSessionSummary && SessionStats.GetFrameCount() > 0)
		{
			LogSessionSummary();
		}
		for (UPuppetInputSource* Source : GetActiveSources())
		{
			if (Source) { Source->EndSource(); }
		}
		ActiveFrontEnd = Wanted;
		for (UPuppetInputSource* Source : GetActiveSources())
		{
			if (Source) { Source->BeginSource(this); }
		}
		UE_LOG(LogVRPuppeteer, Log, TEXT("Puppet input front end switched to %s"), ActiveFrontEnd == EPuppetFrontEnd::VR ? TEXT("VR") : TEXT("Monitor"));
	}

	PreFrameHook.ExecuteIfBound(DeltaTime);

	const double Now = FPlatformTime::Seconds();

	FPuppetInputFrame Frame;
	if (ReplayTake)
	{
		// Re-perform: the take's own (stage-space) frame replaces the hardware, the monitor mapping and the velocity.
		const bool bMore = FillReplayFrame(Frame);
		Frame.FrameNumber = ++FrameCounter;
		Frame.Timestamp = Now - StartTime;
		CurrentFrame = MoveTemp(Frame);
		OnInputFrame.Broadcast(CurrentFrame);
		if (UPuppetTakeRecorder* Recorder = UPuppetTakeRecorder::Get(this))
		{
			Recorder->RecordInput(this, CurrentFrame);
		}
		if (!bMore)
		{
			StopReplay();
		}
		return;
	}
	Frame.FrameNumber = ++FrameCounter;
	Frame.Timestamp = Now - StartTime;

	for (UPuppetInputSource* Source : GetActiveSources())
	{
		if (Source && Source->bEnabled)
		{
			Source->FillFrame(Frame, DeltaTime);
		}
	}

	FTransform View;
	if (ActiveFrontEnd == EPuppetFrontEnd::Monitor && MonitorStage.bFollowCamera && GetViewTransform(View))
	{
		// Monitor stage: anchor (recentre) on the hands, then map relative to the anchor, scaled, in front of the camera.
		const bool bBothTracked = Frame.Left.bTracked && Frame.Right.bTracked;
		if (bBothTracked && (bRecenterRequested || (!bAnchored && MonitorStage.bAutoRecenter)))
		{
			FPuppetMonitorStage::AnchorFromHands(Frame.Left.Pose.GetLocation(), Frame.Right.Pose.GetLocation(), AnchorLocation, AnchorYaw);
			bAnchored = true;
			bRecenterRequested = false;
			LeftHistory.Reset();
			RightHistory.Reset();
			LeftRotationAtRecenter = RightRotationAtRecenter = FQuat::Identity;
			if (MonitorStage.bResetOrientation)
			{
				LeftRotationAtRecenter = FPuppetMonitorStage::ToStage(Frame.Left.Pose, AnchorLocation, AnchorYaw, 1.f).GetRotation();
				RightRotationAtRecenter = FPuppetMonitorStage::ToStage(Frame.Right.Pose, AnchorLocation, AnchorYaw, 1.f).GetRotation();
			}
			UE_LOG(LogVRPuppeteer, Log, TEXT("Monitor stage recentred at %s, facing yaw %.0f; controllers held at L %s, R %s%s"),
				*AnchorLocation.ToString(), AnchorYaw, *LeftRotationAtRecenter.Rotator().ToCompactString(), *RightRotationAtRecenter.Rotator().ToCompactString(),
				MonitorStage.bResetOrientation ? TEXT(" (now pointing straight ahead)") : TEXT(""));
		}
		Frame.Left.Pose = FPuppetMonitorStage::ToStage(Frame.Left.Pose, AnchorLocation, AnchorYaw, MonitorStage.Scale);
		Frame.Right.Pose = FPuppetMonitorStage::ToStage(Frame.Right.Pose, AnchorLocation, AnchorYaw, MonitorStage.Scale);
		Frame.Head.Pose = FPuppetMonitorStage::ToStage(Frame.Head.Pose, AnchorLocation, AnchorYaw, MonitorStage.Scale);
		Frame.Left.Pose.SetRotation(FPuppetMonitorStage::ResetRotation(Frame.Left.Pose.GetRotation(), LeftRotationAtRecenter));
		Frame.Right.Pose.SetRotation(FPuppetMonitorStage::ResetRotation(Frame.Right.Pose.GetRotation(), RightRotationAtRecenter));
	}
	else
	{
		// Tracking space -> stage space. Origin and yaw live in StageToWorld; only scale applies to the frame.
		const float Scale = GetStageScale();
		if (!FMath::IsNearlyEqual(Scale, 1.f))
		{
			Frame.Left.Pose.ScaleTranslation(Scale);
			Frame.Right.Pose.ScaleTranslation(Scale);
			Frame.Head.Pose.ScaleTranslation(Scale);
		}
	}

	ComputeVelocity(LeftHistory, Frame.Left, Now);
	ComputeVelocity(RightHistory, Frame.Right, Now);

	CurrentFrame = MoveTemp(Frame);
	SessionStats.AddFrame(CurrentFrame, CurrentFrame.Timestamp);
	OnInputFrame.Broadcast(CurrentFrame);
	if (UPuppetTakeRecorder* Recorder = UPuppetTakeRecorder::Get(this))
	{
		Recorder->RecordInput(this, CurrentFrame); // No-op unless a take is running
	}
}

bool UPuppetInputComponent::StartReplay(UPuppetTakeAsset* Take)
{
	if (!Take || Take->InputFrames.Num() == 0 || Take->InputTimes.Num() != Take->InputFrames.Num())
	{
		return false;
	}
	ReplayTake = Take;
	ReplayIndex = 0;
	const UWorld* World = GetWorld();
	ReplayStartTime = World ? World->GetTimeSeconds() : 0.0;
	LeftHistory.Reset();
	RightHistory.Reset();
	UE_LOG(LogVRPuppeteer, Log, TEXT("Replay of %s started: %d frames, %.1f s"), *Take->TakeName, Take->InputFrames.Num(), Take->Duration);
	return true;
}

void UPuppetInputComponent::StopReplay()
{
	if (!ReplayTake)
	{
		return;
	}
	UE_LOG(LogVRPuppeteer, Log, TEXT("Replay of %s finished at %.0f%%"), *ReplayTake->TakeName, GetReplayProgress() * 100.f);
	ReplayTake = nullptr;
	bRecenterRequested = true; // back on the hardware: re-anchor the monitor stage on the hands
	OnReplayFinished.Broadcast();
}

FString UPuppetInputComponent::GetReplayTakeName() const
{
	return ReplayTake ? ReplayTake->TakeName : FString();
}

float UPuppetInputComponent::GetReplayProgress() const
{
	return ReplayTake && ReplayTake->InputFrames.Num() > 1 ? float(ReplayIndex) / float(ReplayTake->InputFrames.Num() - 1) : 0.f;
}

bool UPuppetInputComponent::FillReplayFrame(FPuppetInputFrame& Frame)
{
	const UWorld* World = GetWorld();
	const double T = (World ? World->GetTimeSeconds() : 0.0) - ReplayStartTime;
	ReplayIndex = ReplayTake->FindInputFrame(T);
	Frame = ReplayTake->InputFrames[ReplayIndex];
	// Where camera mode was on, the sticks flew the camera, not the puppets: replay them centred.
	if (ReplayTake->CameraMode.IsValidIndex(ReplayIndex) && ReplayTake->CameraMode[ReplayIndex])
	{
		for (FPuppetHandState* Hand : { &Frame.Left, &Frame.Right })
		{
			Hand->Thumbstick = FVector2D::ZeroVector;
			Hand->ThumbstickClick = FPuppetButtonState();
		}
	}
	return T <= ReplayTake->Duration;
}

namespace
{
	FString V3(const FVector& V) { return FString::Printf(TEXT("(%7.1f %7.1f %7.1f)"), V.X, V.Y, V.Z); }
	FString R3(const FQuat& Q) { const FRotator R = Q.Rotator(); return FString::Printf(TEXT("(P%6.1f Y%6.1f R%6.1f)"), R.Pitch, R.Yaw, R.Roll); }
	FString V2(const FVector2D& V) { return FString::Printf(TEXT("(%+.2f %+.2f)"), V.X, V.Y); }
	const TCHAR* YN(bool b) { return b ? TEXT("Y") : TEXT("-"); }
	FString Btn(const FPuppetButtonState& B) { return FString::Printf(TEXT("%s/%s"), YN(B.bPressed), YN(B.bTouched)); }

	void AppendHand(FString& Out, const TCHAR* Label, const FPuppetHandState& H)
	{
		Out += FString::Printf(TEXT("%s tracked=%s pos=%s rot=%s\n"), Label, YN(H.bTracked), *V3(H.Pose.GetLocation()), *R3(H.Pose.GetRotation()));
		Out += FString::Printf(TEXT("   vel=%s |v|=%.1f cm/s  angVel=%s deg/s\n"), *V3(H.LinearVelocity), H.LinearVelocity.Size(), *V3(H.AngularVelocity));
		Out += FString::Printf(TEXT("   trigger=%.2f click/touch=%s   grip=%.2f gripForce=%.2f\n"), H.Trigger, *Btn(H.TriggerClick), H.GripValue, H.GripForce);
		Out += FString::Printf(TEXT("   stick=%s click/touch=%s   pad=%s touch=%s padForce=%.2f\n"), *V2(H.Thumbstick), *Btn(H.ThumbstickClick), *V2(H.Trackpad), YN(H.bTrackpadTouched), H.TrackpadForce);
		Out += FString::Printf(TEXT("   A press/touch=%s   B press/touch=%s\n"), *Btn(H.A), *Btn(H.B));
		Out += FString::Printf(TEXT("   curl valid=%s  thumb=%.2f index=%.2f middle=%.2f ring=%.2f pinky=%.2f\n"), YN(H.bCurlValid), H.Curl.Thumb, H.Curl.Index, H.Curl.Middle, H.Curl.Ring, H.Curl.Pinky);
	}
}

FString UPuppetInputComponent::GetDebugText() const
{
	const FPuppetInputFrame& F = CurrentFrame;

	FString Out;
	const bool bMonitorStage = ActiveFrontEnd == EPuppetFrontEnd::Monitor && MonitorStage.bFollowCamera;
	Out += FString::Printf(TEXT("VRPuppeteer input   front end=%s   frame=%lld   t=%.2fs   %s\n"),
		ActiveFrontEnd == EPuppetFrontEnd::VR ? TEXT("VR") : TEXT("Monitor"), F.FrameNumber, F.Timestamp,
		bMonitorStage
			? *FString::Printf(TEXT("monitor stage x%.1f %s (both stick clicks or R = recentre)"), MonitorStage.Scale, bAnchored ? TEXT("anchored") : TEXT("WAITING: hold both controllers side by side"))
			: *FString::Printf(TEXT("stage scale=%.2f"), GetStageScale()));
	Out += FString::Printf(TEXT("HEAD tracked=%s pos=%s rot=%s\n"), YN(F.Head.bTracked), *V3(F.Head.Pose.GetLocation()), *R3(F.Head.Pose.GetRotation()));
	AppendHand(Out, TEXT("LEFT "), F.Left);
	AppendHand(Out, TEXT("RIGHT"), F.Right);
	Out += FString::Printf(TEXT("Hands.Distance=%.1f cm   custom channels=%d\n"), UPuppetChannelLibrary::ResolveChannelScalarByName(F, TEXT("Hands.Distance")), F.Custom.Num());
	Out += TEXT("Sources:\n");
	for (const UPuppetInputSource* Source : GetActiveSources())
	{
		if (Source)
		{
			Out += FString::Printf(TEXT("   %s%s\n"), Source->bEnabled ? TEXT("") : TEXT("(disabled) "), *Source->GetDebugStatus());
		}
	}
	return Out;
}
