// VRPuppeteer — the input layer's single output point.
// Runs the active front end's sources once per tick, converts poses from tracking space to stage space,
// computes velocities over a short window (no smoothing), and publishes one FPuppetInputFrame.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PuppetInputTypes.h"
#include "PuppetInputSessionStats.h"
#include "PuppetInputComponent.generated.h"

class UPuppetInputSource;
class APuppetStage;

/** Which set of sources feeds the frame. */
UENUM(BlueprintType)
enum class EPuppetFrontEnd : uint8
{
	/** VR when stereo rendering is active (VR Preview / packaged VR), otherwise Monitor. */
	Auto,
	/** In-headset: OpenXR motion controllers + HMD camera. */
	VR,
	/** Monitor-only: Live Link XR poses (launch the editor with -xrtrackingonly). */
	Monitor
};

/**
 * Monitor mode's stage: the desk in front of you is mapped to a spot in front of the camera you are looking through
 * (the fly camera in Play, the level editor camera outside Play), scaled up, so your hands always appear in view and
 * desk-sized moves cover the set. VR is unaffected (there, stage space is your real room).
 */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetMonitorStageSettings
{
	GENERATED_BODY()

	/** Anchor the stage to the view camera in monitor mode. Off = the normal stage (APuppetStage or tracking space). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Monitor Stage")
	bool bFollowCamera = true;

	/** Hand movement on the desk is multiplied by this on the stage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Monitor Stage", meta = (ClampMin = 0.1, ClampMax = 20))
	float Scale = 2.5f;

	/** Where the recentred hands appear: this far ahead of the camera, cm (along its level forward). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Monitor Stage", meta = (ClampMin = 0))
	float DistanceAhead = 120.f;

	/** ... and this far below the camera, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Monitor Stage")
	float DropBelowCamera = 40.f;

	/** Recentre automatically the first time both controllers are tracked. Recentre again any time (both stick clicks, R in Play). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Monitor Stage")
	bool bAutoRecenter = true;

	/**
	 * Recentring also resets each controller's orientation: however you hold them, both point straight ahead of the
	 * camera afterwards, and turning a controller turns its hand by the same amount from there. Off = real orientation.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Monitor Stage")
	bool bResetOrientation = true;
};

/** Monitor-stage math, kept free of components so it can be tested directly. */
struct VRPUPPETEERRUNTIME_API FPuppetMonitorStage
{
	/** Tracking-space pose -> stage space, relative to the recentre anchor (location + yaw), with translation scaled. */
	static FTransform ToStage(const FTransform& TrackingPose, const FVector& Anchor, float AnchorYawDeg, float Scale);
	/** Stage space -> world: level (yaw-only) camera frame, offset ahead and down. */
	static FTransform StageToWorld(const FTransform& View, float DistanceAhead, float DropBelow);
	/** Anchor from both hands held side by side: their midpoint, facing perpendicular to the left -> right line. */
	static void AnchorFromHands(const FVector& Left, const FVector& Right, FVector& OutAnchor, float& OutYawDeg);
	/**
	 * Orientation reset: a stage-space rotation relative to the one captured at recentre, as a turn in stage space
	 * (so the captured hold reads as identity = pointing straight ahead, and turning left turns the hand left).
	 */
	static FQuat ResetRotation(const FQuat& StageRotation, const FQuat& StageRotationAtRecenter);
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPuppetInputFrame, const FPuppetInputFrame&, Frame);

UCLASS(ClassGroup = (Puppet), meta = (BlueprintSpawnableComponent))
class VRPUPPETEERRUNTIME_API UPuppetInputComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPuppetInputComponent();

	/** Which front end to use. Auto picks VR when stereo rendering is on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Input")
	EPuppetFrontEnd FrontEnd = EPuppetFrontEnd::Auto;

	/** Sources used by the VR front end, run in order. */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Puppet|Input")
	TArray<TObjectPtr<UPuppetInputSource>> VRSources;

	/** Sources used by the monitor front end, run in order. Left empty, it is filled at BeginPlay from the defaults below. */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Puppet|Input")
	TArray<TObjectPtr<UPuppetInputSource>> MonitorSources;

	/** Pose source class for the monitor front end when MonitorSources is empty. Lives in the VRPuppeteerLiveLink module. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Input", meta = (MetaClass = "/Script/VRPuppeteerRuntime.PuppetInputSource"))
	FSoftClassPath DefaultMonitorPoseSourceClass = FSoftClassPath(TEXT("/Script/VRPuppeteerLiveLink.PuppetLiveLinkXRSource"));

	/** Button/axis source class for the monitor front end when MonitorSources is empty. The editor input host uses the editor-subsystem variant. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Input", meta = (MetaClass = "/Script/VRPuppeteerRuntime.PuppetInputSource"))
	FSoftClassPath DefaultMonitorButtonSourceClass = FSoftClassPath(TEXT("/Script/VRPuppeteerRuntime.PuppetEnhancedInputSource"));

	/**
	 * Face capture: add a face source of this class to both front ends (unless one is already there), so an iPhone
	 * running Live Link Face drives the face in VR, in monitor mode and in the editor outside Play. None = no face source.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Input", meta = (MetaClass = "/Script/VRPuppeteerRuntime.PuppetInputSource"))
	FSoftClassPath DefaultFaceSourceClass = FSoftClassPath(TEXT("/Script/VRPuppeteerLiveLink.PuppetARKitFaceSource"));

	/** Produce frames during Play (BeginPlay to EndPlay). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Input")
	bool bRunInPlay = true;

	/** Produce frames in the level editor outside Play (monitor front end). Used by APuppetEditorInputHost. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Puppet|Input")
	bool bRunInEditor = false;

	/** Maps tracking space to stage space. If unset, the first APuppetStage in the level is used; if none, stage = tracking space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input")
	TObjectPtr<APuppetStage> Stage;

	/** Window (seconds) over which controller velocity is measured. Short, so the raw stream stays raw. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input", meta = (ClampMin = 0.005, ClampMax = 0.5))
	float VelocityWindow = 0.05f;

	/**
	 * Write an input summary to the log (LogVRPuppeteer) when play stops or the front end switches:
	 * value ranges, button press counts, curl validity, a list of fields that never changed, and each source's status.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Debug")
	bool bLogSessionSummary = true;

	/** Writes the input summary for the session so far to the log now, then starts a new session. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Debug")
	void LogSessionSummary();

	/** Broadcast after each frame is produced. */
	UPROPERTY(BlueprintAssignable, Category = "Puppet|Input")
	FOnPuppetInputFrame OnInputFrame;

	/** The most recent frame. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Input")
	const FPuppetInputFrame& GetCurrentFrame() const { return CurrentFrame; }

	/** The front end actually in use (Auto resolved). */
	UFUNCTION(BlueprintPure, Category = "Puppet|Input")
	EPuppetFrontEnd GetActiveFrontEnd() const { return ActiveFrontEnd; }

	/** Monitor mode's camera-anchored, scaled stage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Input")
	FPuppetMonitorStageSettings MonitorStage;

	/**
	 * Re-anchor the monitor stage on the next frame where both controllers are tracked: hold them side by side, facing
	 * the screen. They then appear just ahead of the camera, both pointing straight ahead (MonitorStage.bResetOrientation).
	 */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Input")
	void Recenter();

	/** True while the monitor stage is anchored to the view camera. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Input")
	bool IsUsingMonitorStage() const;

	/** The view camera's world transform: the owner's camera in Play, the level editor camera outside Play. */
	bool GetViewTransform(FTransform& Out) const;

	/** Called at the start of every frame, before sources run (the pawn moves its fly camera here, so the stage is current). */
	TDelegate<void(float)> PreFrameHook;

	/** Set by the editor module: reports the active level-editor viewport camera (outside Play). */
	static TFunction<bool(FTransform&)>& EditorViewProvider();

	/** Stage space to world space, for placing things at frame poses. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Input")
	FTransform GetStageToWorld() const;

	// --- re-perform: feed a take's raw input back as this component's frames ---

	/**
	 * Replay a take: from the next tick, each frame is the take's input frame for the time since the start (the
	 * hardware is ignored), and the stage and view follow the take's path. Stops by itself at the end of the take.
	 */
	bool StartReplay(class UPuppetTakeAsset* Take);
	void StopReplay();
	bool IsReplaying() const { return ReplayTake != nullptr; }
	FString GetReplayTakeName() const;
	/** 0..1 through the take. */
	float GetReplayProgress() const;
	/** Fires when a replay ends (reached the end or stopped). */
	TMulticastDelegate<void()> OnReplayFinished;

	/** The sources currently running. */
	const TArray<TObjectPtr<UPuppetInputSource>>& GetActiveSources() const;

	/** True while this component is producing frames. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Input")
	bool IsRunning() const { return bRunning; }

	/** The first running input component in a world, or null. Puppets use this to find their input. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Input", meta = (WorldContext = "WorldContext"))
	static UPuppetInputComponent* FindRunning(const UObject* WorldContext);

	/** Multi-line dump of every frame field and source status, for debug displays. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Input")
	FString GetDebugText() const;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FPoseSample
	{
		double Time;
		FTransform Pose;
	};

protected:
	/** Start the active front end's sources and register as running. */
	void StartInput();
	/** Log the summary, stop the sources and unregister. */
	void StopInput();

private:
	void ResolveStage();
	float GetStageScale() const;
	void ComputeVelocity(TArray<FPoseSample>& History, FPuppetHandState& Hand, double Now);

	UPROPERTY(Transient)
	FPuppetInputFrame CurrentFrame;

	// Replay.
	UPROPERTY(Transient)
	TObjectPtr<class UPuppetTakeAsset> ReplayTake;
	double ReplayStartTime = 0.0;
	int32 ReplayIndex = 0;
	/** Builds the replayed frame for this tick; false once the take has run out. */
	bool FillReplayFrame(FPuppetInputFrame& Frame);

	EPuppetFrontEnd ActiveFrontEnd = EPuppetFrontEnd::VR;
	double StartTime = 0.0;
	int64 FrameCounter = 0;
	TArray<FPoseSample> LeftHistory;
	TArray<FPoseSample> RightHistory;
	FPuppetInputSessionStats SessionStats;
	bool bRunning = false;

	// Monitor stage anchor (tracking space).
	bool bAnchored = false;
	bool bRecenterRequested = false;
	FVector AnchorLocation = FVector::ZeroVector;
	float AnchorYaw = 0.f;
	// Each controller's stage-space rotation at recentre (identity = no orientation reset).
	FQuat LeftRotationAtRecenter = FQuat::Identity;
	FQuat RightRotationAtRecenter = FQuat::Identity;
};
