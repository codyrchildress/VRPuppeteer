// VRPuppeteer — the puppeteer's pawn (VR front end) with a debug readout.
// Holds the VR origin, HMD camera, both motion controllers and the input component.
// The same pawn is used in monitor mode; the input component then switches to the Live Link XR sources.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "PuppeteerPawn.generated.h"

class UCameraComponent;
class UMotionControllerComponent;
class UPuppetInputComponent;
class UPuppeteerHandsComponent;
class UTextRenderComponent;
class UStaticMeshComponent;

/** World-drag math for camera mode, kept free of actors so it can be tested. Hand positions are stage space. */
struct VRPUPPETEERRUNTIME_API FPuppetWorldDragMath
{
	/**
	 * One frame of a two-hand drag: the camera moves so the point between the hands stays put in the world, and turns
	 * (yaw only) opposite to how the line between the hands turned. Outputs are world-space.
	 */
	static void TwoHand(const FVector& PrevLeft, const FVector& PrevRight, const FVector& Left, const FVector& Right,
		const FTransform& StageToWorld, FVector& OutCameraMove, float& OutCameraYaw, FVector& OutPivot);
	/** One frame of a one-hand drag: the camera moves opposite to the hand, so the hand stays on the same world point. */
	static FVector OneHand(const FVector& Prev, const FVector& Now, const FTransform& StageToWorld);
};

UCLASS(Blueprintable)
class VRPUPPETEERRUNTIME_API APuppeteerPawn : public APawn
{
	GENERATED_BODY()

public:
	APuppeteerPawn();

	/** Show the live input readout (in front of the camera, and on screen in monitor mode). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Debug")
	bool bShowInputDebug = true;

	/** Seconds between debug readout refreshes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Debug", meta = (ClampMin = 0, ClampMax = 1))
	float DebugRefreshInterval = 0.05f;

	/** Draw small markers at the frame's controller poses (stage space mapped to world), to check the stage mapping. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Debug")
	bool bDrawFramePoses = true;

	/** On BeginPlay, move the pawn down onto the floor below it, so the floor-level tracking origin matches the level's floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet")
	bool bSnapToFloorOnBeginPlay = true;

	/** Monitor mode fly camera: movement speed, cm/s (mouse wheel changes it while playing). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Fly Camera", meta = (ClampMin = 10, ClampMax = 5000))
	float FlySpeed = 300.f;

	/** Monitor mode fly camera: speed multiplier while Shift is held. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Fly Camera", meta = (ClampMin = 1, ClampMax = 20))
	float FlyFastMultiplier = 3.f;

	/** Monitor mode fly camera: degrees per unit of mouse movement while the right mouse button is held. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Fly Camera", meta = (ClampMin = 0.01, ClampMax = 5))
	float MouseLookSensitivity = 0.25f;

	/** Monitor mode fly camera: gamepad right-stick turn rate, degrees per second at full tilt. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Fly Camera", meta = (ClampMin = 10, ClampMax = 720))
	float GamepadLookRate = 120.f;

	/** Monitor mode fly camera: starting height above the pawn (which sits on the floor), cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Fly Camera")
	float FlyStartHeight = 160.f;

	/** Monitor mode: a controller channel that toggles Index camera mode. Empty (the default) leaves every button to the profiles; use CameraModeKey or the wrist menu. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Fly Camera", meta = (PuppetChannel = "Button"))
	FString CameraModeChannel;

	/** Monitor mode: keyboard key that toggles Index camera mode (sticks fly the camera, grip on empty space drags the world). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Fly Camera")
	FKey CameraModeKey = EKeys::C;

	/** Camera mode: right-stick turn rate at full tilt, degrees per second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Fly Camera", meta = (ClampMin = 10, ClampMax = 720))
	float ControllerTurnRate = 90.f;

	/** Camera mode: stick deflection below this is ignored. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puppet|Fly Camera", meta = (ClampMin = 0, ClampMax = 0.9))
	float ControllerStickDeadzone = 0.15f;

	UFUNCTION(BlueprintPure, Category = "Puppet")
	UPuppetInputComponent* GetPuppetInput() const { return PuppetInput; }

	UFUNCTION(BlueprintPure, Category = "Puppet")
	UPuppeteerHandsComponent* GetHands() const { return Hands; }

	/** True while Index camera mode is on (monitor mode only). */
	UFUNCTION(BlueprintPure, Category = "Puppet|Fly Camera")
	bool IsCameraMode() const { return bCameraMode; }

	/** Turn Index camera mode on or off (monitor mode only). */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Fly Camera")
	void SetCameraMode(bool bEnabled);

	/** Move the monitor fly camera by a world-space offset (camera mode's world drag uses this). */
	void MoveFlyCamera(const FVector& WorldDelta);

	/** Turn the monitor fly camera about a world-space pivot, degrees of yaw. */
	void TurnFlyCameraAround(const FVector& Pivot, float YawDeg);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<USceneComponent> VROrigin;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<UMotionControllerComponent> LeftController;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<UMotionControllerComponent> RightController;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<UStaticMeshComponent> LeftMarker;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<UStaticMeshComponent> RightMarker;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<UPuppetInputComponent> PuppetInput;

	/** Grab, carry and release. Grab and release settings come from the base profile (UPuppetProfileSubsystem). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<UPuppeteerHandsComponent> Hands;

	/** The wrist menu: long-press the left stick click, point with the right laser, pull the right trigger. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet")
	TObjectPtr<class UPuppetWristMenuComponent> WristMenu;

	/** World-space text panel in front of the camera, readable in the headset. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet|Debug")
	TObjectPtr<UTextRenderComponent> DebugText;

private:
	/** Monitor mode: fly the camera from keyboard / mouse / gamepad, and handle R (recentre). */
	void TickFlyCamera(float DeltaSeconds);

	float DebugTimer = 0.f;
	bool bCameraMode = false;
	bool bCameraModeWasDown = false;
	bool bFlyInitialized = false;
	bool bWasMonitor = false;
	FVector FlyLocation = FVector::ZeroVector;
	FRotator FlyRotation = FRotator::ZeroRotator;
};
