#include "PuppeteerHandsComponent.h"
#include "PuppetTakeRecorder.h"

#include "PuppetChannels.h"
#include "PuppetComponent.h"
#include "PuppeteerPawn.h"
#include "PuppetGrabPoint.h"
#include "PuppetInputComponent.h"
#include "PuppetProfileSubsystem.h"
#include "VRPuppeteerLog.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "Modules/ModuleManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace
{
	const TCHAR* HandName(int32 HandIndex) { return HandIndex == 0 ? TEXT("L") : TEXT("R"); }
}

UPuppeteerHandsComponent::UPuppeteerHandsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UPuppeteerHandsComponent::BeginPlay()
{
	Super::BeginPlay();
	DefaultProfile = NewObject<UPuppetProfile>(this, TEXT("DefaultProfile"));
	DefaultProfile->DisplayName = FText::FromString(TEXT("Built-in defaults"));

	// Profiles live in the profile subsystem; it also needs to know who owns which puppet.
	if (UPuppetProfileSubsystem* ProfileSys = UPuppetProfileSubsystem::Get(this))
	{
		ProfileSys->RegisterHands(this);
	}
}

void UPuppeteerHandsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (int32 H = 0; H < 2; ++H)
	{
		if (Hands[H].bGrabbing)
		{
			Release(H, FVector::ZeroVector);
		}
	}
	Super::EndPlay(EndPlayReason);
}

const UPuppetProfile* UPuppeteerHandsComponent::GetProfile() const
{
	const UPuppetProfileSubsystem* ProfileSys = UPuppetProfileSubsystem::Get(this);
	const UPuppetProfile* Base = ProfileSys ? ProfileSys->GetBaseProfile() : nullptr;
	return Base ? Base : DefaultProfile.Get();
}

bool UPuppeteerHandsComponent::GetGrabStart(int32 HandIndex, FTransform& OutWorld) const
{
	if ((HandIndex != 0 && HandIndex != 1) || !Hands[HandIndex].bGrabbing)
	{
		return false;
	}
	OutWorld = Hands[HandIndex].HandAtGrab;
	return true;
}

const FPuppetGrabSettings& UPuppeteerHandsComponent::GetSettings(int32 HandIndex) const
{
	const UPuppetProfile* Profile = GetProfile();
	static const FPuppetGrabSettings Fallback;
	if (!Profile)
	{
		return Fallback;
	}
	return HandIndex == 0 ? Profile->LeftGrab : Profile->RightGrab;
}

UPuppetComponent* UPuppeteerHandsComponent::GetOwnedPuppet(int32 HandIndex) const
{
	return (HandIndex == 0 || HandIndex == 1) ? Owned[HandIndex].Get() : nullptr;
}

void UPuppeteerHandsComponent::ReanchorOnNextTick()
{
	const UPuppetInputComponent* In = ResolveInput();
	ReanchorAfterFrame = In ? In->GetCurrentFrame().FrameNumber : -1;
	bReanchor[0] = bReanchor[1] = true;
}

UPuppetInputComponent* UPuppeteerHandsComponent::ResolveInput()
{
	UPuppetInputComponent* Current = Input.Get();
	if (Current && Current->IsRunning())
	{
		return Current;
	}
	// Prefer the input component on our own actor (the pawn); fall back to any running one in the world.
	UPuppetInputComponent* Found = GetOwner() ? GetOwner()->FindComponentByClass<UPuppetInputComponent>() : nullptr;
	if (!Found || !Found->IsRunning())
	{
		Found = UPuppetInputComponent::FindRunning(this);
	}
	if (Found && Found != Current)
	{
		PrimaryComponentTick.AddPrerequisite(Found, Found->PrimaryComponentTick);
	}
	Input = Found;
	return Found;
}

void UPuppeteerHandsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UPuppetInputComponent* In = ResolveInput();
	if (!In)
	{
		return;
	}
	const FPuppetInputFrame& Frame = In->GetCurrentFrame();
	const FTransform StageToWorld = In->GetStageToWorld();
	// Bring the stack and system bindings up to date first, so this frame's taps (the face buttons) and consumed
	// channels are current whichever ticks first, the hands or a puppet.
	if (UPuppetProfileSubsystem* ProfileSys = UPuppetProfileSubsystem::Get(this))
	{
		ProfileSys->UpdateFrame();
	}

	for (int32 H = 0; H < 2; ++H)
	{
		TickHand(H, Frame, StageToWorld);
	}
	ApplyWorldDrag(Frame, StageToWorld);

	// Stick auto-walk: the last-owned puppet walks with its stick channel, relative to where the view faces.
	// Camera mode owns the sticks, so not then.
	if (UPuppetComponent* Walker = LastOwned.Get(); Walker && !IsCameraMode())
	{
		FTransform View;
		const float ViewYaw = In->GetViewTransform(View) ? View.Rotator().Yaw : StageToWorld.Rotator().Yaw;
		Walker->SetStickWalkView(ViewYaw);
	}

	if (bDrawGrabDebug && GetWorld())
	{
		TArray<UPuppetGrabPoint*> Points;
		UPuppetGrabPoint::GetAll(GetWorld(), Points);
		for (const UPuppetGrabPoint* Point : Points)
		{
			if (Point->bDrawDebug)
			{
				DrawDebugSphere(GetWorld(), Point->GetComponentLocation(), Point->Radius, 12, Point->bIsRoot ? FColor(255, 170, 0) : FColor(0, 170, 255), false, -1.f, 0, 0.3f);
			}
		}
		for (int32 H = 0; H < 2; ++H)
		{
			DrawHandDebug(H, Frame.GetHand(H == 0 ? EPuppetHand::Left : EPuppetHand::Right), StageToWorld);
		}
	}
}

bool UPuppeteerHandsComponent::IsCameraMode() const
{
	const APuppeteerPawn* Pawn = Cast<APuppeteerPawn>(GetOwner());
	return Pawn && Pawn->IsCameraMode();
}

void UPuppeteerHandsComponent::ApplyWorldDrag(const FPuppetInputFrame& Frame, const FTransform& StageToWorld)
{
	APuppeteerPawn* Pawn = Cast<APuppeteerPawn>(GetOwner());
	if (!Pawn || !Pawn->IsCameraMode())
	{
		Drags[0].bActive = Drags[1].bActive = false;
		return;
	}
	const FVector Left = Frame.Left.Pose.GetLocation();
	const FVector Right = Frame.Right.Pose.GetLocation();
	if (Drags[0].bActive && Drags[1].bActive)
	{
		// Both hands: move with the point between them and turn as they turn about each other.
		FVector Move, Pivot;
		float Yaw = 0.f;
		FPuppetWorldDragMath::TwoHand(Drags[0].PrevStage, Drags[1].PrevStage, Left, Right, StageToWorld, Move, Yaw, Pivot);
		Pawn->TurnFlyCameraAround(Pivot, Yaw);
		Pawn->MoveFlyCamera(Move);
	}
	else
	{
		for (int32 H = 0; H < 2; ++H)
		{
			if (Drags[H].bActive)
			{
				Pawn->MoveFlyCamera(FPuppetWorldDragMath::OneHand(Drags[H].PrevStage, H == 0 ? Left : Right, StageToWorld));
			}
		}
	}
	Drags[0].PrevStage = Left;
	Drags[1].PrevStage = Right;
}

void UPuppeteerHandsComponent::TickHand(int32 HandIndex, const FPuppetInputFrame& Frame, const FTransform& StageToWorld)
{
	FHandGrab& Grab = Hands[HandIndex];
	const FPuppetGrabSettings& Settings = GetSettings(HandIndex);
	const FPuppetHandState& Hand = Frame.GetHand(HandIndex == 0 ? EPuppetHand::Left : EPuppetHand::Right);
	const FTransform HandWorld = Hand.Pose * StageToWorld;
	const FVector HandVelocityWorld = StageToWorld.TransformVectorNoScale(Hand.LinearVelocity);

	// Read through the profile stack: a channel held for a chord overlay (or by the wrist menu) isn't seen here.
	UPuppetProfileSubsystem* ProfileSys = UPuppetProfileSubsystem::Get(this);
	auto Read = [&](const FString& Channel) { return ProfileSys ? ProfileSys->ResolveBaseScalar(Frame, Channel) : UPuppetChannelLibrary::ResolveChannelScalarByName(Frame, Channel); };
	const float Value = Settings.GrabChannel.IsEmpty() ? 0.f : Read(Settings.GrabChannel);
	const bool bModifier = !Settings.ModifierChannel.IsEmpty() && Read(Settings.ModifierChannel) >= 0.5f;
	const bool bClutch = (Settings.Mode == EPuppetGrabMode::Clutch) != bModifier;
	const bool bGrabRising = Value >= Settings.GrabThreshold && Grab.LastGrabValue < Settings.GrabThreshold;

	// Lock channel: one press per squeeze, down at LockThreshold and ready again below half of it.
	bool bLockPress = false;
	if (Settings.LockChannel.IsEmpty())
	{
		LockDown[HandIndex] = false;
	}
	else
	{
		const float Lock = Read(Settings.LockChannel);
		if (!LockDown[HandIndex] && Lock >= Settings.LockThreshold)
		{
			LockDown[HandIndex] = bLockPress = true;
		}
		else if (LockDown[HandIndex] && Lock < Settings.LockThreshold * 0.5f)
		{
			LockDown[HandIndex] = false;
		}
	}

	// A lock that re-perform restored: take it now, with the hand where the replayed input puts it.
	if (FPendingLock& Pending = PendingLock[HandIndex]; Pending.Puppet.IsValid() && Hand.bTracked)
	{
		if (Grab.bGrabbing)
		{
			Release(HandIndex, FVector::ZeroVector);
		}
		BeginHold(HandIndex, Pending.Puppet.Get(), Pending.Contract, HandWorld, bClutch);
		Grab.LastGrabValue = Value;
		SetLocked(HandIndex, true, HandWorld, Settings);
		Pending = FPendingLock();
		bLockPress = false;
	}

	FWorldDrag& Drag = Drags[HandIndex];
	if (Drag.bActive && (Value < Settings.ReleaseThreshold || !IsCameraMode()))
	{
		Drag.bActive = false;
	}
	if (Grab.bGrabbing && !Grab.Puppet.IsValid())
	{
		Release(HandIndex, HandVelocityWorld);
	}
	else if (Grab.bLocked)
	{
		if (Settings.LockChannel.IsEmpty() || bLockPress)
		{
			// Unlock (a press, or a profile without locking): still held while the grab channel is, else let go below.
			SetLocked(HandIndex, false, HandWorld, Settings);
			bLockPress = false;
		}
		else if (Grab.bSlipping && Value < Settings.ReleaseThreshold)
		{
			// Slip over: follow again from where the hand is now.
			Grab.bSlipping = false;
			Grab.TargetAtGrab = CurrentTargetWorld(Grab);
			Grab.HandAtGrab = HandWorld;
		}
		else if (!Grab.bSlipping && Settings.bSlipWhileLocked && bGrabRising)
		{
			Grab.bSlipping = true;
		}
	}
	if (Grab.bGrabbing && !Grab.bLocked && Value < Settings.ReleaseThreshold)
	{
		Release(HandIndex, HandVelocityWorld);
	}
	else if (!Grab.bGrabbing && !Drag.bActive && Hand.bTracked && bGrabRising)
	{
		// Only on the rising edge, so closing the hand away from a puppet and then reaching it doesn't grab.
		// In camera mode, a grip that finds nothing to grab drags the world instead.
		if (!TryGrab(HandIndex, HandWorld, Settings, bClutch) && IsCameraMode())
		{
			Drag.bActive = true;
			Drag.PrevStage = Hand.Pose.GetLocation();
		}
	}
	// Lock on: a press locks what the hand holds; holding nothing, it first grabs what the hand touches or points at.
	if (bLockPress && !Grab.bLocked && Hand.bTracked && !Drag.bActive)
	{
		if (!Grab.bGrabbing)
		{
			TryGrab(HandIndex, HandWorld, Settings, bClutch);
		}
		if (Grab.bGrabbing)
		{
			SetLocked(HandIndex, true, HandWorld, Settings);
		}
	}
	Grab.LastGrabValue = Value;

	// Face buttons: give / take the iPhone face, and ease a held face back to neutral, for this hand's puppet.
	if (ProfileSys && !Settings.FaceToggleChannel.IsEmpty() && ProfileSys->WasTapped(Frame, Settings.FaceToggleChannel, 0))
	{
		ToggleFace(HandIndex, Settings);
	}
	if (ProfileSys && !Settings.ResetFaceChannel.IsEmpty() && ProfileSys->WasTapped(Frame, Settings.ResetFaceChannel, 0))
	{
		if (UPuppetComponent* Puppet = GetHandPuppet(HandIndex))
		{
			const UPuppetProfile* Profile = GetProfile();
			Puppet->ResetHeldPose(Profile ? Profile->ResetPoseTime : 0.25f);
			UE_LOG(LogVRPuppeteer, Log, TEXT("Hand %s reset %s's held face (%s)"), HandName(HandIndex), *GetNameSafe(Puppet->GetOwner()), *Settings.ResetFaceChannel);
		}
	}

	if (!Grab.bGrabbing)
	{
		bReanchor[HandIndex] = false;
		return;
	}
	if (!Hand.bTracked)
	{
		return; // lost tracking: keep holding where it was
	}
	if (bReanchor[HandIndex] && Frame.FrameNumber > ReanchorAfterFrame)
	{
		// The input switched (re-perform ended): follow on from here, no jump to the live controller.
		Grab.TargetAtGrab = CurrentTargetWorld(Grab);
		Grab.HandAtGrab = HandWorld;
		Grab.bSlipping = false;
		bReanchor[HandIndex] = false;
	}
	if (bClutch != Grab.bClutch)
	{
		// Mode flip: re-capture from the current pose so nothing pops.
		Grab.TargetAtGrab = CurrentTargetWorld(Grab);
		Grab.HandAtGrab = HandWorld;
		Grab.bClutch = bClutch;
		UE_LOG(LogVRPuppeteer, Log, TEXT("Hand %s switched to %s"), HandName(HandIndex), bClutch ? TEXT("clutch") : TEXT("absolute"));
	}
	if (Grab.bSlipping)
	{
		return; // the hand moves on its own; the puppet stays where it is
	}
	ApplyTarget(Grab, FPuppetGrabMath::Follow(HandWorld, Grab.HandAtGrab, Grab.TargetAtGrab, Grab.bClutch, Settings.ClutchScale));
}

bool UPuppeteerHandsComponent::IsLocked(int32 HandIndex) const
{
	return (HandIndex == 0 || HandIndex == 1) && Hands[HandIndex].bGrabbing && Hands[HandIndex].bLocked;
}

bool UPuppeteerHandsComponent::GetLock(int32 HandIndex, UPuppetComponent*& OutPuppet, FName& OutContract) const
{
	if (HandIndex != 0 && HandIndex != 1)
	{
		return false;
	}
	if (const FPendingLock& Pending = PendingLock[HandIndex]; Pending.Puppet.IsValid())
	{
		OutPuppet = Pending.Puppet.Get();
		OutContract = Pending.Contract;
		return true;
	}
	const FHandGrab& Grab = Hands[HandIndex];
	if (!IsLocked(HandIndex) || !Grab.Puppet.IsValid())
	{
		return false;
	}
	OutPuppet = Grab.Puppet.Get();
	OutContract = Grab.bRoot ? NAME_None : Grab.Contract;
	return true;
}

void UPuppeteerHandsComponent::LockOnNextTick(int32 HandIndex, UPuppetComponent* Puppet, FName Contract)
{
	if ((HandIndex == 0 || HandIndex == 1) && Puppet)
	{
		PendingLock[HandIndex].Puppet = Puppet;
		PendingLock[HandIndex].Contract = Contract;
	}
}

void UPuppeteerHandsComponent::BeginHold(int32 HandIndex, UPuppetComponent* Puppet, FName Contract, const FTransform& HandWorld, bool bClutch)
{
	FHandGrab& Grab = Hands[HandIndex];
	Grab = FHandGrab();
	if (!Puppet)
	{
		return;
	}
	Grab.Puppet = Puppet;
	Grab.bClutch = bClutch;
	Grab.HandAtGrab = HandWorld;
	if (Contract.IsNone())
	{
		const int32 Other = 1 - HandIndex;
		Grab.bRoot = true;
		Puppet->BeginRootHold(HandIndex);
		Owned[HandIndex] = Puppet;
		LastOwned = Puppet;
		if (Owned[Other] == Puppet)
		{
			Owned[Other].Reset();
		}
	}
	else
	{
		Grab.Contract = Contract;
	}
	Puppet->PrimaryComponentTick.AddPrerequisite(this, PrimaryComponentTick);
	Grab.TargetAtGrab = CurrentTargetWorld(Grab);
	Grab.bGrabbing = true;
	UE_LOG(LogVRPuppeteer, Log, TEXT("Hand %s holds %s %s (restored)"), HandName(HandIndex), *GetNameSafe(Puppet->GetOwner()), Grab.bRoot ? TEXT("root") : *Grab.Contract.ToString());
}

void UPuppeteerHandsComponent::SetLocked(int32 HandIndex, bool bLock, const FTransform& HandWorld, const FPuppetGrabSettings& Settings)
{
	FHandGrab& Grab = Hands[HandIndex];
	if (!Grab.bGrabbing || Grab.bLocked == bLock)
	{
		return;
	}
	Grab.bLocked = bLock;
	Grab.bSlipping = false;
	// Follow on from here, so neither locking nor unlocking moves anything.
	Grab.TargetAtGrab = CurrentTargetWorld(Grab);
	Grab.HandAtGrab = HandWorld;
	UPuppetComponent* Puppet = Grab.Puppet.Get();
	UE_LOG(LogVRPuppeteer, Log, TEXT("Hand %s %s %s %s"), HandName(HandIndex), bLock ? TEXT("locked on to") : TEXT("unlocked from"),
		*GetNameSafe(Puppet ? Puppet->GetOwner() : nullptr), Grab.bRoot ? TEXT("root") : *Grab.Contract.ToString());
	if (Settings.bFaceFollowsLock && Puppet)
	{
		Puppet->SetFaceLive(bLock);
	}
}

UPuppetComponent* UPuppeteerHandsComponent::GetHandPuppet(int32 HandIndex) const
{
	if (HandIndex != 0 && HandIndex != 1)
	{
		return nullptr;
	}
	const FHandGrab& Grab = Hands[HandIndex];
	return Grab.bGrabbing && Grab.Puppet.IsValid() ? Grab.Puppet.Get() : Owned[HandIndex].Get();
}

void UPuppeteerHandsComponent::ToggleFace(int32 HandIndex, const FPuppetGrabSettings& Settings)
{
	UPuppetComponent* Target = GetHandPuppet(HandIndex);
	if (!Target)
	{
		UE_LOG(LogVRPuppeteer, Log, TEXT("Hand %s face button (%s): this hand has no puppet yet; grab or lock one first"), HandName(HandIndex), *Settings.FaceToggleChannel);
		return;
	}
	const bool bLive = !Target->IsFaceLive();
	if (Settings.bFacePasses)
	{
		// Pass the face: this puppet takes it and every other one holds its face. Pressing on the live one takes it back.
		UWorld* World = GetWorld();
		for (TActorIterator<AActor> It(World); World && It; ++It)
		{
			if (UPuppetComponent* Puppet = It->FindComponentByClass<UPuppetComponent>(); Puppet && Puppet != Target && Puppet->IsFaceLive())
			{
				Puppet->SetFaceLive(false);
			}
		}
	}
	Target->SetFaceLive(bLive);
	UE_LOG(LogVRPuppeteer, Log, TEXT("Hand %s face button (%s): %s %s"), HandName(HandIndex), *Settings.FaceToggleChannel,
		bLive ? (Settings.bFacePasses ? TEXT("passed the face to") : TEXT("gave the face to")) : TEXT("took the face from"), *GetNameSafe(Target->GetOwner()));
}

void UPuppeteerHandsComponent::AimRay(const FTransform& HandWorld, const FPuppetGrabSettings& Settings, FVector& OutOrigin, FVector& OutDirection)
{
	OutOrigin = HandWorld.GetLocation();
	OutDirection = (HandWorld.GetRotation() * FRotator(Settings.RayPitchOffset, 0.f, 0.f).Quaternion()).GetForwardVector();
}

UPuppetGrabPoint* UPuppeteerHandsComponent::FindCandidate(const FTransform& HandWorld, const FPuppetGrabSettings& Settings, const UPuppetComponent* OnlyPuppet, bool bAllowRoot, bool& bOutByRay) const
{
	TArray<UPuppetGrabPoint*> Points;
	UPuppetGrabPoint::GetAll(GetWorld(), Points);
	auto Allowed = [&](const UPuppetGrabPoint* Point)
	{
		const UPuppetComponent* Puppet = Point->GetPuppet();
		return Puppet && (!OnlyPuppet || Puppet == OnlyPuppet) && (bAllowRoot || !Point->bIsRoot);
	};

	// Touch: the nearest point whose sphere overlaps the hand's grab sphere.
	const FVector HandLocation = HandWorld.GetLocation();
	UPuppetGrabPoint* Best = nullptr;
	float BestDist = TNumericLimits<float>::Max();
	for (UPuppetGrabPoint* Point : Points)
	{
		const float Dist = FVector::Dist(Point->GetComponentLocation(), HandLocation);
		if (Allowed(Point) && Dist <= Point->Radius + Settings.GrabRadius && Dist < BestDist)
		{
			BestDist = Dist;
			Best = Point;
		}
	}
	bOutByRay = false;
	if (Best || !Settings.bRayGrab)
	{
		return Best;
	}

	// Laser: the first point along it.
	FVector Origin, Direction;
	AimRay(HandWorld, Settings, Origin, Direction);
	BestDist = TNumericLimits<float>::Max();
	for (UPuppetGrabPoint* Point : Points)
	{
		float Along = 0.f;
		if (Allowed(Point) && FPuppetGrabMath::RayNearSphere(Origin, Direction, Settings.RayLength, Point->GetComponentLocation(), Point->Radius, Settings.RayRadius, Along) && Along < BestDist)
		{
			BestDist = Along;
			Best = Point;
		}
	}
	bOutByRay = Best != nullptr;
	return Best;
}

void UPuppeteerHandsComponent::DrawHandDebug(int32 HandIndex, const FPuppetHandState& Hand, const FTransform& StageToWorld)
{
	UWorld* World = GetWorld();
	if (!World || !Hand.bTracked)
	{
		return;
	}
	const FPuppetGrabSettings& Settings = GetSettings(HandIndex);
	const FHandGrab& Grab = Hands[HandIndex];
	const FTransform HandWorld = Hand.Pose * StageToWorld;
	FVector Origin, Direction;
	AimRay(HandWorld, Settings, Origin, Direction);

	// The hand itself: its grab sphere and a small axis gizmo (X forward = red), so it reads on a monitor.
	// Locked on: magenta; slipping (the hand moves without it): white.
	const FColor HandColor = Grab.bGrabbing ? (Grab.bSlipping ? FColor::White : (Grab.bLocked ? FColor::Magenta : FColor::Red))
		: (Drags[HandIndex].bActive ? FColor::Cyan : FColor::Green);
	DrawDebugSphere(World, Origin, Settings.GrabRadius, 12, HandColor, false, -1.f, 0, 0.4f);
	DrawDebugCoordinateSystem(World, Origin, HandWorld.Rotator(), 10.f, false, -1.f, 0, 0.6f);

	if (!Settings.bRayGrab)
	{
		return;
	}
	if (Grab.bGrabbing)
	{
		// Holding: a red line to what this hand holds.
		if (const UPuppetComponent* Puppet = Grab.Puppet.Get())
		{
			const FVector Target = CurrentTargetWorld(Grab).GetLocation();
			DrawDebugLine(World, Origin, Target, HandColor, false, -1.f, 0, 0.6f);
		}
		return;
	}
	// Free: the laser, yellow up to the point it would grab (highlighted), grey when it points at nothing.
	// Same rule as TryGrab: on a puppet whose root the other hand holds, preview the non-root point a second-hand grab takes.
	bool bByRay = false;
	const UPuppetGrabPoint* Candidate = FindCandidate(HandWorld, Settings, nullptr, true, bByRay);
	if (Candidate && Candidate->GetPuppet() && Candidate->GetPuppet()->GetRootHolder() == 1 - HandIndex)
	{
		Candidate = FindCandidate(HandWorld, Settings, Candidate->GetPuppet(), false, bByRay);
	}
	if (Candidate)
	{
		const FVector Target = Candidate->GetComponentLocation();
		DrawDebugLine(World, Origin, bByRay ? Origin + Direction * FVector::DotProduct(Target - Origin, Direction) : Target, FColor::Yellow, false, -1.f, 0, 0.6f);
		DrawDebugSphere(World, Target, Candidate->Radius * 1.15f, 16, FColor::Yellow, false, -1.f, 0, 1.0f);
	}
	else
	{
		DrawDebugLine(World, Origin, Origin + Direction * Settings.RayLength, FColor(128, 128, 128), false, -1.f, 0, 0.3f);
	}
}

bool UPuppeteerHandsComponent::TryGrab(int32 HandIndex, const FTransform& HandWorld, const FPuppetGrabSettings& Settings, bool bClutch)
{
	bool bByRay = false;
	UPuppetGrabPoint* Nearest = FindCandidate(HandWorld, Settings, nullptr, true, bByRay);
	if (!Nearest)
	{
		return false;
	}
	UPuppetComponent* Puppet = Nearest->GetPuppet();
	const int32 Other = 1 - HandIndex;

	FHandGrab& Grab = Hands[HandIndex];
	Grab = FHandGrab();
	Grab.Puppet = Puppet;
	Grab.bClutch = bClutch;
	Grab.HandAtGrab = HandWorld;
	Grab.bByRay = bByRay;

	const bool bRootHeldByOther = Puppet->GetRootHolder() == Other;
	UPuppetGrabPoint* Point = nullptr;
	if (bRootHeldByOther)
	{
		// Second hand on the same puppet: the nearest non-root point (by touch, else along the laser); the root stays with the first hand.
		Point = FindCandidate(HandWorld, Settings, Puppet, false, Grab.bByRay);
		if (!Point || Point->ContractName.IsNone())
		{
			Grab = FHandGrab();
			return false;
		}
	}
	else if (Settings.Target == EPuppetGrabTarget::NearestPoint)
	{
		Point = Nearest;
	}

	if (Point && !Point->bIsRoot)
	{
		// Contract grab (e.g. Arm_R_IK): start from the control's current pose.
		Grab.bRoot = false;
		Grab.Contract = Point->ContractName;
		for (int32 H = 0; H < 2; ++H)
		{
			if (H != HandIndex && Hands[H].bGrabbing && Hands[H].Puppet == Puppet && Hands[H].Contract == Grab.Contract)
			{
				Grab = FHandGrab();
				return false; // the other hand already drives this contract
			}
		}
	}
	else
	{
		// Root grab. If the other hand holds this puppet's root, it was handled above; otherwise take it.
		Grab.bRoot = true;
		Puppet->BeginRootHold(HandIndex);
		Owned[HandIndex] = Puppet;
		LastOwned = Puppet;
		if (Owned[Other] == Puppet)
		{
			Owned[Other].Reset();
		}
		Puppet->PrimaryComponentTick.AddPrerequisite(this, PrimaryComponentTick);
	}
	Grab.TargetAtGrab = CurrentTargetWorld(Grab);
	if (!Grab.bRoot)
	{
		Puppet->PrimaryComponentTick.AddPrerequisite(this, PrimaryComponentTick);
	}
	Grab.bGrabbing = true;
	UE_LOG(LogVRPuppeteer, Log, TEXT("Hand %s grabbed %s %s (%s, %s)"), HandName(HandIndex), *GetNameSafe(Puppet->GetOwner()),
		Grab.bRoot ? TEXT("root") : *Grab.Contract.ToString(), Grab.bClutch ? TEXT("clutch") : TEXT("absolute"), Grab.bByRay ? TEXT("laser") : TEXT("touch"));
	return true;
}

void UPuppeteerHandsComponent::Release(int32 HandIndex, const FVector& HandVelocityWorld)
{
	FHandGrab& Grab = Hands[HandIndex];
	if (UPuppetComponent* Puppet = Grab.Puppet.Get())
	{
		if (Grab.bRoot)
		{
			const UPuppetProfile* Profile = GetProfile();
			const EPuppetReleaseBehavior Behavior = Profile ? Profile->Release : EPuppetReleaseBehavior::DropAndLand;
			const bool bInherit = Profile && Profile->bInheritReleaseVelocity;
			Puppet->EndRootHold(Behavior, bInherit ? HandVelocityWorld : FVector::ZeroVector);
		}
		else
		{
			Puppet->ReleaseContract(Grab.Contract);
		}
		UE_LOG(LogVRPuppeteer, Log, TEXT("Hand %s released %s %s"), HandName(HandIndex), *GetNameSafe(Puppet->GetOwner()), Grab.bRoot ? TEXT("root") : *Grab.Contract.ToString());
	}
	Grab = FHandGrab();
}

void UPuppeteerHandsComponent::ReleaseAll()
{
	for (int32 H = 0; H < 2; ++H)
	{
		if (Hands[H].bGrabbing)
		{
			Release(H, FVector::ZeroVector);
		}
		Hands[H] = FHandGrab();
		PendingLock[H] = FPendingLock();
		LockDown[H] = false;
	}
}

FTransform UPuppeteerHandsComponent::CurrentTargetWorld(const FHandGrab& Grab) const
{
	const UPuppetComponent* Puppet = Grab.Puppet.Get();
	if (!Puppet)
	{
		return FTransform::Identity;
	}
	if (Grab.bRoot)
	{
		return Puppet->GetOwner()->GetActorTransform();
	}
	FTransform RigSpace;
	if (Puppet->GetCurrentContractTransform(Grab.Contract, RigSpace))
	{
		return RigSpace * Puppet->GetRigToWorld();
	}
	return Grab.HandAtGrab; // the driver can't tell: start at the hand
}

void UPuppeteerHandsComponent::ApplyTarget(FHandGrab& Grab, const FTransform& TargetWorld)
{
	UPuppetComponent* Puppet = Grab.Puppet.Get();
	if (!Puppet)
	{
		return;
	}
	if (Grab.bRoot)
	{
		Puppet->SetHeldWorldTransform(TargetWorld);
	}
	else
	{
		Puppet->SetContractTransform(Grab.Contract, TargetWorld.GetRelativeTransform(Puppet->GetRigToWorld()));
	}
}

namespace
{
	/** "  [REC Take_...]" while recording, "  [REPLAY ...]" while re-performing. */
	FString RecTag(const UObject* Context)
	{
		const UPuppetTakeRecorder* Recorder = UPuppetTakeRecorder::Get(Context);
		const UPuppetInputComponent* In = UPuppetInputComponent::FindRunning(Context);
		FString Tag;
		if (In && In->IsReplaying())
		{
			Tag += FString::Printf(TEXT("  [REPLAY %s %.0f%%]"), *In->GetReplayTakeName(), In->GetReplayProgress() * 100.f);
		}
		if (Recorder && Recorder->IsRecording())
		{
			Tag += FString::Printf(TEXT("  [REC %s]"), *Recorder->GetTakeName());
		}
		return Tag;
	}
}

FString UPuppeteerHandsComponent::GetDebugText() const
{
	const UPuppetProfile* Profile = GetProfile();
	const UPuppetProfileSubsystem* ProfileSys = UPuppetProfileSubsystem::Get(this);
	FString Out = FString::Printf(TEXT("Profile: %s (release %s)%s%s\n"),
		ProfileSys ? *ProfileSys->DescribeStack() : (Profile ? *Profile->GetDisplayNameOrAsset().ToString() : TEXT("?")),
		Profile ? *StaticEnum<EPuppetReleaseBehavior>()->GetNameStringByValue((int64)Profile->Release) : TEXT("?"),
		*RecTag(this),
		LastOwned.IsValid() ? *FString::Printf(TEXT(", primary %s"), *GetNameSafe(LastOwned->GetOwner())) : TEXT(""));
	if (IsCameraMode())
	{
		Out += TEXT("   CAMERA MODE (C key or wrist menu to leave): left stick moves, right stick turns / up-down, stick click faster; grip on empty space drags the world\n");
	}
	for (int32 H = 0; H < 2; ++H)
	{
		const FHandGrab& Grab = Hands[H];
		FString State = TEXT("free");
		if (Drags[H].bActive)
		{
			State = TEXT("dragging the world");
		}
		else if (Grab.bGrabbing)
		{
			State = FString::Printf(TEXT("%s %s %s (%s)%s"), Grab.bLocked ? TEXT("LOCKED on") : TEXT("holding"),
				*GetNameSafe(Grab.Puppet.IsValid() ? Grab.Puppet->GetOwner() : nullptr),
				Grab.bRoot ? TEXT("root") : *Grab.Contract.ToString(), Grab.bClutch ? TEXT("clutch") : TEXT("absolute"),
				Grab.bSlipping ? TEXT(", slipping") : TEXT(""));
		}
		const UPuppetComponent* Mine = GetHandPuppet(H);
		Out += FString::Printf(TEXT("   %s: %s, owns %s%s\n"), HandName(H), *State, Owned[H].IsValid() ? *GetNameSafe(Owned[H]->GetOwner()) : TEXT("-"),
			Mine && (Mine->IsFaceLive() || Mine->GetFaceLiveWeight() > 0.f) ? (Mine->IsFaceLive() ? TEXT(", face LIVE") : TEXT(", face fading to held")) : TEXT(""));
	}
	return Out;
}
