#include "PuppeteerPawn.h"

#include "PuppetChannels.h"
#include "PuppetComponent.h"
#include "PuppeteerHandsComponent.h"
#include "PuppetWristMenuComponent.h"
#include "PuppetInputComponent.h"
#include "VRPuppeteerLog.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "IXRTrackingSystem.h"
#include "MotionControllerComponent.h"
#include "UObject/ConstructorHelpers.h"

APuppeteerPawn::APuppeteerPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	// Read the frame after the input component produced it.
	PrimaryActorTick.TickGroup = TG_PostPhysics;

	VROrigin = CreateDefaultSubobject<USceneComponent>(TEXT("VROrigin"));
	SetRootComponent(VROrigin);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(VROrigin);
	Camera->bLockToHmd = true;

	LeftController = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("LeftController"));
	LeftController->SetupAttachment(VROrigin);
	LeftController->SetTrackingMotionSource(FName(TEXT("Left")));

	RightController = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("RightController"));
	RightController->SetupAttachment(VROrigin);
	RightController->SetTrackingMotionSource(FName(TEXT("Right")));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	auto MakeMarker = [this](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Marker = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Marker->SetupAttachment(VROrigin);
		Marker->SetUsingAbsoluteLocation(true);
		Marker->SetUsingAbsoluteRotation(true);
		Marker->SetUsingAbsoluteScale(true);
		Marker->SetWorldScale3D(FVector(0.07f)); // 7 cm, so it reads on a monitor too
		Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Marker->SetCastShadow(false);
		return Marker;
	};
	LeftMarker = MakeMarker(TEXT("LeftMarker"));
	RightMarker = MakeMarker(TEXT("RightMarker"));
	if (SphereMesh.Succeeded())
	{
		LeftMarker->SetStaticMesh(SphereMesh.Object);
		RightMarker->SetStaticMesh(SphereMesh.Object);
	}

	DebugText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("DebugText"));
	DebugText->SetupAttachment(Camera);
	// 60 cm ahead, top-left corner of the panel; rotated to face the camera.
	DebugText->SetRelativeLocation(FVector(60.f, -24.f, 16.f));
	DebugText->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	DebugText->SetHorizontalAlignment(EHTA_Left);
	DebugText->SetVerticalAlignment(EVRTA_TextTop);
	DebugText->SetWorldSize(1.0f);
	DebugText->SetTextRenderColor(FColor(220, 255, 220));
	DebugText->SetCastShadow(false);

	PuppetInput = CreateDefaultSubobject<UPuppetInputComponent>(TEXT("PuppetInput"));
	Hands = CreateDefaultSubobject<UPuppeteerHandsComponent>(TEXT("Hands"));
	WristMenu = CreateDefaultSubobject<UPuppetWristMenuComponent>(TEXT("WristMenu"));
	WristMenu->SetupAttachment(VROrigin);
}

void APuppeteerPawn::BeginPlay()
{
	Super::BeginPlay();

	if (bSnapToFloorOnBeginPlay && GetWorld())
	{
		// Player starts sit at capsule height; the tracking origin is at the floor.
		FHitResult Hit;
		const FVector Start = GetActorLocation();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PuppeteerPawnFloorSnap), false, this);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start - FVector(0, 0, 1000), ECC_Visibility, Params))
		{
			SetActorLocation(Hit.ImpactPoint);
			UE_LOG(LogVRPuppeteer, Log, TEXT("Puppeteer pawn snapped to floor at %s (hit %s)"), *Hit.ImpactPoint.ToString(), *GetNameSafe(Hit.GetActor()));
		}
	}

	if (GEngine && GEngine->XRSystem.IsValid())
	{
		// Standing puppeteering: Z = 0 at the floor.
		GEngine->XRSystem->SetTrackingOrigin(EHMDTrackingOrigin::LocalFloor);
	}

	DebugText->SetVisibility(bShowInputDebug);
	LeftMarker->SetVisibility(bDrawFramePoses);
	RightMarker->SetVisibility(bDrawFramePoses);

	// Move the monitor fly camera at the start of each input frame, so the camera-anchored stage is never a frame behind.
	PuppetInput->PreFrameHook.BindUObject(this, &APuppeteerPawn::TickFlyCamera);
}

void APuppeteerPawn::TickFlyCamera(float DeltaSeconds)
{
	const bool bMonitor = PuppetInput->GetActiveFrontEnd() == EPuppetFrontEnd::Monitor;
	if (!bMonitor)
	{
		if (bWasMonitor)
		{
			Camera->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator); // back to the headset
		}
		Camera->bLockToHmd = true;
		bWasMonitor = false;
		return;
	}
	// Monitor: the headset may still be tracked (-xrtrackingonly), but the view is the fly camera.
	Camera->bLockToHmd = false;
	bWasMonitor = true;

	if (!bFlyInitialized)
	{
		FlyLocation = GetActorLocation() + FVector(0, 0, FlyStartHeight);
		FlyRotation = FRotator(-10.f, GetActorRotation().Yaw, 0.f);
		bFlyInitialized = true;
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		auto Key = [PC](const FKey& K) { return PC->IsInputKeyDown(K) ? 1.f : 0.f; };
		auto Axis = [PC](const FKey& K) { return PC->GetInputAnalogKeyState(K); };

		if (PC->WasInputKeyJustPressed(EKeys::R))
		{
			PuppetInput->Recenter();
		}
		if (PC->WasInputKeyJustPressed(CameraModeKey))
		{
			SetCameraMode(!bCameraMode);
		}
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) { FlySpeed = FMath::Min(FlySpeed * 1.25f, 5000.f); }
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) { FlySpeed = FMath::Max(FlySpeed / 1.25f, 10.f); }

		// Look: right mouse button + mouse, or the gamepad's right stick.
		if (PC->IsInputKeyDown(EKeys::RightMouseButton))
		{
			float DX = 0.f, DY = 0.f;
			PC->GetInputMouseDelta(DX, DY);
			FlyRotation.Yaw += DX * MouseLookSensitivity;
			FlyRotation.Pitch += DY * MouseLookSensitivity;
		}
		FlyRotation.Yaw += Axis(EKeys::Gamepad_RightX) * GamepadLookRate * DeltaSeconds;
		FlyRotation.Pitch += Axis(EKeys::Gamepad_RightY) * GamepadLookRate * DeltaSeconds;
		FlyRotation.Pitch = FMath::Clamp(FlyRotation.Pitch, -89.f, 89.f);
		FlyRotation.Roll = 0.f;

		// Move: WASD / left stick along the view, Q/E or the gamepad triggers down/up, Shift faster.
		const float Forward = Key(EKeys::W) - Key(EKeys::S) + Axis(EKeys::Gamepad_LeftY);
		const float Right = Key(EKeys::D) - Key(EKeys::A) + Axis(EKeys::Gamepad_LeftX);
		const float Up = Key(EKeys::E) - Key(EKeys::Q) + Axis(EKeys::Gamepad_RightTriggerAxis) - Axis(EKeys::Gamepad_LeftTriggerAxis);
		const float Speed = FlySpeed * ((PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::Gamepad_LeftThumbstick)) ? FlyFastMultiplier : 1.f);
		const FRotationMatrix View(FlyRotation);
		FVector Move = View.GetUnitAxis(EAxis::X) * Forward + View.GetUnitAxis(EAxis::Y) * Right + FVector::UpVector * Up;
		if (Move.SizeSquared() > 1.f)
		{
			Move.Normalize();
		}
		FlyLocation += Move * Speed * DeltaSeconds;
	}

	// Index camera mode: the C key or the wrist menu toggles it (CameraModeChannel if set); then the sticks fly the camera. Grip on empty space drags the world
	// (UPuppeteerHandsComponent). Grabbing, the laser and the jaw keep working.
	const FPuppetInputFrame& Frame = PuppetInput->GetCurrentFrame();
	if (!CameraModeChannel.IsEmpty())
	{
		const bool bDown = UPuppetChannelLibrary::ResolveChannelScalarByName(Frame, CameraModeChannel) >= 0.5f;
		if (bDown && !bCameraModeWasDown)
		{
			SetCameraMode(!bCameraMode);
		}
		bCameraModeWasDown = bDown;
	}
	if (bCameraMode)
	{
		auto Dead = [this](float V) { return FMath::Abs(V) < ControllerStickDeadzone ? 0.f : V; };
		const FVector2D LeftStick(Dead(Frame.Left.Thumbstick.X), Dead(Frame.Left.Thumbstick.Y));
		const FVector2D RightStick(Dead(Frame.Right.Thumbstick.X), Dead(Frame.Right.Thumbstick.Y));
		const bool bFast = Frame.Left.ThumbstickClick.bPressed || Frame.Right.ThumbstickClick.bPressed;

		FlyRotation.Yaw += RightStick.X * ControllerTurnRate * DeltaSeconds;
		const FRotationMatrix View(FlyRotation);
		FVector Move = View.GetUnitAxis(EAxis::X) * LeftStick.Y + View.GetUnitAxis(EAxis::Y) * LeftStick.X + FVector::UpVector * RightStick.Y;
		if (Move.SizeSquared() > 1.f)
		{
			Move.Normalize();
		}
		FlyLocation += Move * FlySpeed * (bFast ? FlyFastMultiplier : 1.f) * DeltaSeconds;
	}
	Camera->SetWorldLocationAndRotation(FlyLocation, FlyRotation);
}

void APuppeteerPawn::SetCameraMode(bool bEnabled)
{
	const bool bMonitor = PuppetInput->GetActiveFrontEnd() == EPuppetFrontEnd::Monitor;
	bCameraMode = bEnabled && bMonitor;
	UE_LOG(LogVRPuppeteer, Log, TEXT("Camera mode %s"), bCameraMode ? TEXT("on") : TEXT("off"));
}

void APuppeteerPawn::MoveFlyCamera(const FVector& WorldDelta)
{
	FlyLocation += WorldDelta;
	Camera->SetWorldLocationAndRotation(FlyLocation, FlyRotation);
}

void APuppeteerPawn::TurnFlyCameraAround(const FVector& Pivot, float YawDeg)
{
	const FQuat Turn = FRotator(0.f, YawDeg, 0.f).Quaternion();
	FlyLocation = Pivot + Turn.RotateVector(FlyLocation - Pivot);
	FlyRotation.Yaw += YawDeg;
	Camera->SetWorldLocationAndRotation(FlyLocation, FlyRotation);
}

// ---------------------------------------------------------------------------------------------------------------------
// World-drag math

FVector FPuppetWorldDragMath::OneHand(const FVector& Prev, const FVector& Now, const FTransform& StageToWorld)
{
	return -StageToWorld.TransformVectorNoScale(Now - Prev);
}

void FPuppetWorldDragMath::TwoHand(const FVector& PrevLeft, const FVector& PrevRight, const FVector& Left, const FVector& Right,
	const FTransform& StageToWorld, FVector& OutCameraMove, float& OutCameraYaw, FVector& OutPivot)
{
	const FVector PrevMid = (PrevLeft + PrevRight) * 0.5f;
	const FVector Mid = (Left + Right) * 0.5f;
	const FVector PrevSpan = PrevRight - PrevLeft;
	const FVector Span = Right - Left;
	const float PrevAngle = FMath::RadiansToDegrees(FMath::Atan2(PrevSpan.Y, PrevSpan.X));
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Span.Y, Span.X));
	// Turn the camera the opposite way to the hands, about the point between them, so the world appears held.
	OutCameraYaw = -FMath::FindDeltaAngleDegrees(PrevAngle, Angle);
	OutPivot = StageToWorld.TransformPosition(Mid);
	OutCameraMove = -StageToWorld.TransformVectorNoScale(Mid - PrevMid);
}

void APuppeteerPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const FPuppetInputFrame& Frame = PuppetInput->GetCurrentFrame();
	const bool bMonitor = PuppetInput->GetActiveFrontEnd() == EPuppetFrontEnd::Monitor;

	if (bDrawFramePoses)
	{
		const FTransform StageToWorld = PuppetInput->GetStageToWorld();
		LeftMarker->SetWorldLocation((Frame.Left.Pose * StageToWorld).GetLocation());
		RightMarker->SetWorldLocation((Frame.Right.Pose * StageToWorld).GetLocation());
		LeftMarker->SetVisibility(Frame.Left.bTracked);
		RightMarker->SetVisibility(Frame.Right.bTracked);
	}

	if (!bShowInputDebug)
	{
		return;
	}

	DebugTimer += DeltaSeconds;
	if (DebugTimer < DebugRefreshInterval)
	{
		return;
	}
	DebugTimer = 0.f;

	FString Text = PuppetInput->GetDebugText();
	Text += Hands->GetDebugText();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (const UPuppetComponent* Puppet = It->FindComponentByClass<UPuppetComponent>())
		{
			Text += Puppet->GetDebugText() + TEXT("\n");
		}
	}
	if (bMonitor)
	{
		// Monitor: the panel in front of the camera is hard to read on a flat screen, so use on-screen text.
		DebugText->SetVisibility(false);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(0x50555050, DebugRefreshInterval * 3.f, FColor(220, 255, 220), Text);
		}
	}
	else
	{
		DebugText->SetVisibility(true);
		DebugText->SetText(FText::FromString(Text));
	}
}
