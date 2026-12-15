// VRPuppeteer — the puppet component's face: eyes (Eye_Target, micro-saccades), the automatic blink, and squash and
// stretch (auto, landing spring, manual) into the squash deformer.

#include "PuppetComponent.h"

#include "PuppetChannels.h"
#include "PuppetInputComponent.h"
#include "PuppetInputTypes.h"
#include "PuppetProfileSubsystem.h"
#include "VRPuppeteerLog.h"

#include "AnimationRuntime.h"
#include "Animation/MeshDeformer.h"
#include "Engine/SkinnedAsset.h"
#include "Animation/MeshDeformerInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "OptimusDeformerInstance.h"

namespace
{
	const FPuppetEyeSettings DefaultEyes;
	const FPuppetSquashSettings DefaultSquash;
	const FName SquashVariable(TEXT("Squash"));
	const FName AxisVariable(TEXT("Axis"));
	const FName PivotVariable(TEXT("Pivot"));

	const UPuppetProfile* BaseProfile(const UPuppetComponent* Puppet)
	{
		const UPuppetProfileSubsystem* Profiles = UPuppetProfileSubsystem::Get(Puppet);
		return Profiles ? Profiles->GetBaseProfile() : nullptr;
	}

	float RandomIn(FRandomStream& Random, const FVector2D& Range)
	{
		return Random.FRandRange(FMath::Max(0.01, FMath::Min(Range.X, Range.Y)), FMath::Max(0.01, FMath::Max(Range.X, Range.Y)));
	}

	/** Peak of a damped spring started from rest with unit velocity, times its angular frequency (so v0 = peak * w / this). */
	float SpringPeakFactor(float Damping)
	{
		const float Z = FMath::Clamp(Damping, 0.05f, 0.99f);
		const float Root = FMath::Sqrt(1.f - Z * Z);
		return FMath::Exp(-Z / Root * FMath::Atan2(Root, Z));
	}
}

const FPuppetEyeSettings& UPuppetComponent::GetEyeSettings() const
{
	const UPuppetProfile* Base = BaseProfile(this);
	return Base ? Base->Eyes : DefaultEyes;
}

const FPuppetSquashSettings& UPuppetComponent::GetSquashSettings() const
{
	const UPuppetProfile* Base = BaseProfile(this);
	return Base ? Base->Squash : DefaultSquash;
}

USkeletalMeshComponent* UPuppetComponent::FindMesh() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
}

bool UPuppetComponent::GetEyeFrame(FVector& Origin, FVector& Forward, FVector& Left, FVector& Up)
{
	const AActor* Actor = GetOwner();
	if (!Actor)
	{
		return false;
	}
	const USkeletalMeshComponent* Mesh = FindMesh();
	const USkinnedAsset* Asset = Mesh ? Mesh->GetSkinnedAsset() : nullptr;
	const int32 Bone = Asset && Definition && !Definition->EyeBone.IsNone() ? Mesh->GetBoneIndex(Definition->EyeBone) : INDEX_NONE;
	if (Bone == INDEX_NONE)
	{
		// No head bone: the actor, 100 cm up, facing ForwardYaw.
		Forward = Actor->GetActorQuat().RotateVector(FRotator(0.f, ForwardYaw, 0.f).Vector());
		Up = Actor->GetActorUpVector();
		Origin = Actor->GetActorLocation() + Up * 100.f;
	}
	else
	{
		if (!bHaveEyeForward)
		{
			// "Straight ahead" is the character's facing (ForwardYaw, actor space) and up, expressed in the head bone's
			// rest pose, so the range turns with the head from then on.
			const FTransform RestCS = FAnimationRuntime::GetComponentSpaceTransformRefPose(Asset->GetRefSkeleton(), Bone);
			// The mesh's rotation in the actor's space. Not GetRelativeRotation(): when the mesh is the actor's root
			// (APuppetActor), that is its world rotation, which put "ahead" 90 deg off on a puppet turned in the level.
			const FQuat MeshInActor = Actor->GetActorQuat().Inverse() * Mesh->GetComponentQuat();
			EyeForwardInBone = RestCS.GetRotation().UnrotateVector(MeshInActor.UnrotateVector(FRotator(0.f, ForwardYaw, 0.f).Vector()));
			EyeUpInBone = RestCS.GetRotation().UnrotateVector(MeshInActor.UnrotateVector(FVector::UpVector));
			bHaveEyeForward = true;
		}
		const FTransform Head = Mesh->GetSocketTransform(Definition->EyeBone);
		Forward = Head.GetRotation().RotateVector(EyeForwardInBone);
		Up = Head.GetRotation().RotateVector(EyeUpInBone);
		Origin = Head.GetLocation();
		int32 Centres = 0;
		FVector Sum = FVector::ZeroVector;
		for (const FName& Eye : Definition->EyeCenterBones)
		{
			if (Mesh->GetBoneIndex(Eye) != INDEX_NONE)
			{
				Sum += Mesh->GetSocketLocation(Eye);
				++Centres;
			}
		}
		if (Centres > 0)
		{
			Origin = Sum / Centres;
		}
	}
	// Orthonormal: forward, then up made perpendicular to it, then left.
	Forward = Forward.GetSafeNormal();
	Up = (Up - Forward * FVector::DotProduct(Up, Forward)).GetSafeNormal();
	Left = FVector::CrossProduct(Forward, Up); // the character's own left
	return !Forward.IsNearlyZero() && !Up.IsNearlyZero();
}

void UPuppetComponent::TickFace(FPuppetControlFrame& Frame, const FPuppetInputFrame* InputFrame, float DeltaTime)
{
	const FPuppetEyeSettings& E = GetEyeSettings();
	if (!bFaceRandomSeeded)
	{
		FaceRandom.Initialize(int32(GetTypeHash(GetReadableName())));
		bFaceRandomSeeded = true;
	}
	auto Bound = [this](FName Contract) { return Definition && Definition->FindBinding(Contract) != nullptr; };

	// Eye_Target: a world point, sent in rig component space like every transform contract.
	bHaveEyeTarget = false;
	UPuppetInputComponent* In = Input.Get();
	FVector Target = FVector::ZeroVector;
	// Speaker: a listener looks at the nearest live-face puppet; the speaker itself, a pushed Eye_Look and a scene
	// with nobody talking all fall back to Look.
	EPuppetEyeTarget Mode = E.Target;
	if (Mode == EPuppetEyeTarget::Speaker)
	{
		Mode = EPuppetEyeTarget::Look;
		const float LookX = Frame.Floats.FindRef(PuppetContracts::EyeLookX), LookY = Frame.Floats.FindRef(PuppetContracts::EyeLookY);
		const bool bLookingAway = FMath::Abs(LookX) > 0.2f || FMath::Abs(LookY) > 0.2f;
		const UPuppetComponent* Speaker = FaceLiveWeight < 0.5f && !bLookingAway ? FindSpeaker() : nullptr;
		if (Speaker && Speaker->GetEyeOriginWorld(Target))
		{
			Mode = EPuppetEyeTarget::WorldPoint;
			bHaveEyeTarget = true;
		}
	}
	switch (Mode)
	{
	case EPuppetEyeTarget::HMD:
		if (In)
		{
			FTransform View;
			if (InputFrame && InputFrame->Head.bTracked && !In->IsUsingMonitorStage())
			{
				Target = (InputFrame->Head.Pose * In->GetStageToWorld()).GetLocation();
				bHaveEyeTarget = true;
			}
			else if (In->GetViewTransform(View))
			{
				Target = View.GetLocation(); // monitor mode: the shot camera
				bHaveEyeTarget = true;
			}
		}
		break;
	case EPuppetEyeTarget::OtherController:
		if (In && InputFrame)
		{
			const FPuppetHandState& Hand = RootHolder == 1 ? InputFrame->Left : InputFrame->Right;
			if (Hand.bTracked)
			{
				Target = (Hand.Pose * In->GetStageToWorld()).GetLocation();
				bHaveEyeTarget = true;
			}
		}
		break;
	case EPuppetEyeTarget::Look:
		bHaveEyeTarget = true; // worked out in head space below
		break;
	case EPuppetEyeTarget::WorldPoint:
		if (!bHaveEyeTarget) // Speaker already set the point
		{
			Target = E.WorldPoint;
			bHaveEyeTarget = true;
		}
		break;
	default:
		break;
	}

	// Head space: Look sweeps Eye_Look across the look range; every other target is kept inside it, so the
	// eyes stop at the edge of their range instead of turning into the head.
	FVector Origin, Forward, Left, Up;
	if (bHaveEyeTarget && GetEyeFrame(Origin, Forward, Left, Up))
	{
		const FVector Range = Definition ? Definition->EyeLookRange : FVector(35.f, 25.f, 25.f);
		float Yaw = 0.f, Pitch = 0.f, Distance = E.LookDistance;
		if (Mode == EPuppetEyeTarget::Look)
		{
			// +X = the character's left, i.e. the viewer's right when it faces the puppeteer (like Eye_Offset_X); +Y = up.
			const float X = FMath::Clamp(Frame.Floats.FindRef(PuppetContracts::EyeLookX), -1.f, 1.f);
			const float Y = FMath::Clamp(Frame.Floats.FindRef(PuppetContracts::EyeLookY), -1.f, 1.f);
			Yaw = X * Range.X;
			Pitch = Y >= 0.f ? Y * Range.Y : Y * Range.Z;
		}
		else
		{
			const FVector D = Target - Origin;
			const float F = FVector::DotProduct(D, Forward), L = FVector::DotProduct(D, Left), U = FVector::DotProduct(D, Up);
			Yaw = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(L, F)), -Range.X, Range.X);
			Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(U, FMath::Sqrt(F * F + L * L))), -Range.Z, Range.Y);
			Distance = FMath::Max(D.Size(), 20.f);
		}
		const float CY = FMath::Cos(FMath::DegreesToRadians(Yaw)), SY = FMath::Sin(FMath::DegreesToRadians(Yaw));
		const float CP = FMath::Cos(FMath::DegreesToRadians(Pitch)), SP = FMath::Sin(FMath::DegreesToRadians(Pitch));
		Target = Origin + (Forward * (CP * CY) + Left * (CP * SY) + Up * SP) * Distance;
	}
	else if (Mode == EPuppetEyeTarget::Look)
	{
		bHaveEyeTarget = false;
	}
	if (bHaveEyeTarget)
	{
		EyeTargetWorld = Target;
		if (Bound(PuppetContracts::EyeTarget) && !Frame.Transforms.Contains(PuppetContracts::EyeTarget))
		{
			// Move only the aim target's position; keep the control's own rotation and scale.
			FTransform Aim;
			if (!GetCurrentContractTransform(PuppetContracts::EyeTarget, Aim))
			{
				Aim = FTransform::Identity;
			}
			Aim.SetLocation(GetRigToWorld().InverseTransformPosition(Target));
			Frame.Transforms.Add(PuppetContracts::EyeTarget, Aim);
		}
	}

	// A profile driven by the performer's own face turns the automatic blink and darts off, on the puppets its
	// lid / gaze mappings reach this frame (worked out per puppet by the profile stack, so a puppet holding its face
	// blinks on its own again while another one has the iPhone).
	const bool bNoSaccades = bSaccadesSuppressed;
	const bool bNoAutoBlink = bAutoBlinkSuppressed;

	// Micro-saccades: a small random dart every so often, added to Eye_Offset on top of any mapping.
	if (E.SaccadeAmount > 0.f && Bound(PuppetContracts::EyeOffsetX) && !bNoSaccades)
	{
		SaccadeTimer -= DeltaTime;
		if (SaccadeTimer <= 0.f)
		{
			const float Angle = FaceRandom.FRandRange(0.f, 2.f * PI);
			const float Radius = E.SaccadeAmount * FMath::Sqrt(FaceRandom.FRand());
			Saccade = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
			SaccadeTimer = RandomIn(FaceRandom, E.SaccadeInterval);
		}
		Frame.Floats.FindOrAdd(PuppetContracts::EyeOffsetX) += Saccade.X;
		Frame.Floats.FindOrAdd(PuppetContracts::EyeOffsetY) += Saccade.Y;
	}

	if (bNoAutoBlink)
	{
		AutoBlinkPhase = AutoBlinkTimer = -1.f; // the performer blinks; start a fresh wait when the phone lets go
	}
	// Automatic blink while no mapping blinks: close fast, hold briefly, open a little slower.
	if (E.bAutoBlink && Bound(PuppetContracts::BlinkL) && !bNoAutoBlink)
	{
		const float Mapped = FMath::Max(Frame.Floats.FindRef(PuppetContracts::BlinkL), Frame.Floats.FindRef(PuppetContracts::BlinkR));
		if (AutoBlinkTimer < 0.f)
		{
			AutoBlinkTimer = RandomIn(FaceRandom, E.AutoBlinkInterval);
		}
		if (AutoBlinkPhase >= 0.f)
		{
			AutoBlinkPhase += DeltaTime;
			if (AutoBlinkPhase >= E.AutoBlinkDuration)
			{
				AutoBlinkPhase = -1.f;
			}
		}
		else if (Mapped > 0.05f)
		{
			AutoBlinkTimer = RandomIn(FaceRandom, E.AutoBlinkInterval); // a blink by hand restarts the wait
		}
		else
		{
			AutoBlinkTimer -= DeltaTime;
			if (AutoBlinkTimer <= 0.f)
			{
				AutoBlinkPhase = 0.f;
				AutoBlinkTimer = RandomIn(FaceRandom, E.AutoBlinkInterval);
				++AutoBlinks;
			}
		}
		float Auto = 0.f;
		if (AutoBlinkPhase >= 0.f)
		{
			const float T = AutoBlinkPhase / FMath::Max(E.AutoBlinkDuration, 0.01f);
			Auto = T < 0.35f ? T / 0.35f : (T < 0.5f ? 1.f : 1.f - (T - 0.5f) / 0.5f);
		}
		for (const FName& Lid : { PuppetContracts::BlinkL, PuppetContracts::BlinkR })
		{
			float& Value = Frame.Floats.FindOrAdd(Lid);
			Value = FMath::Max(Value, Auto);
		}
	}

	TickHeadTurn(Frame);
}

void UPuppetComponent::TickHeadTurn(FPuppetControlFrame& Frame)
{
	// Head turn: Head_Yaw / _Pitch / _Roll (degrees) turn the Head contract about the character's own head axes,
	// from where the head was when the turn began; 0 / 0 / 0 puts it back there. A hand holding the head wins (and the
	// turn starts again from wherever the hand left it).
	const float* Yaw = Frame.Floats.Find(PuppetContracts::HeadYaw);
	const float* Pitch = Frame.Floats.Find(PuppetContracts::HeadPitch);
	const float* Roll = Frame.Floats.Find(PuppetContracts::HeadRoll);
	const bool bWanted = (Yaw || Pitch || Roll) && Definition && Definition->FindBinding(PuppetContracts::Head);
	if (!bWanted || Frame.Transforms.Contains(PuppetContracts::Head))
	{
		bHaveHeadTurnBase = false;
		return;
	}
	if (!bHaveHeadTurnBase)
	{
		FVector Origin, Forward, Left, Up;
		FTransform Base;
		if (!GetCurrentContractTransform(PuppetContracts::Head, Base) || !GetEyeFrame(Origin, Forward, Left, Up))
		{
			return;
		}
		const FTransform RigToWorld = GetRigToWorld();
		HeadTurnBase = Base;
		HeadTurnForward = RigToWorld.InverseTransformVectorNoScale(Forward).GetSafeNormal();
		HeadTurnLeft = RigToWorld.InverseTransformVectorNoScale(Left).GetSafeNormal();
		HeadTurnUp = RigToWorld.InverseTransformVectorNoScale(Up).GetSafeNormal();
		bHaveHeadTurnBase = true;
	}
	// A turn about Axis by Degrees, in whichever sense carries From toward Toward for a positive angle.
	auto Turn = [](const FVector& Axis, const FVector& From, const FVector& Toward, float Degrees)
	{
		const float Sign = FVector::DotProduct(FQuat(Axis, 0.1f).RotateVector(From), Toward) >= 0.f ? 1.f : -1.f;
		return FQuat(Axis, Sign * FMath::DegreesToRadians(Degrees));
	};
	const FQuat Delta = Turn(HeadTurnUp, HeadTurnForward, HeadTurnLeft, Yaw ? *Yaw : 0.f)    // + toward its left
		* Turn(HeadTurnLeft, HeadTurnForward, HeadTurnUp, Pitch ? *Pitch : 0.f)              // + up
		* Turn(HeadTurnForward, HeadTurnUp, HeadTurnLeft, Roll ? *Roll : 0.f);               // + top toward its left
	FTransform Turned = HeadTurnBase;
	Turned.SetRotation((Delta * HeadTurnBase.GetRotation()).GetNormalized());
	Frame.Transforms.Add(PuppetContracts::Head, Turned);
}

void UPuppetComponent::TickSquash(FPuppetControlFrame& Frame, float DeltaTime)
{
	// Only characters that can show it: a squash deformer, or a rig control bound to Squash.
	if (!Definition || (!Definition->SquashDeformer && !Definition->FindBinding(PuppetContracts::Squash)))
	{
		return;
	}
	const FPuppetSquashSettings& S = GetSquashSettings();
	const USkeletalMeshComponent* Mesh = FindMesh();
	const FTransform MeshToWorld = Mesh ? Mesh->GetComponentTransform() : (GetOwner() ? GetOwner()->GetActorTransform() : FTransform::Identity);

	// Manual: whatever the profile's Squash mappings produced (1 = neutral).
	const float* Mapped = Frame.Floats.Find(PuppetContracts::Squash);
	const float Manual = (Mapped ? *Mapped - 1.f : 0.f) * S.ManualBlendWeight;

	// Auto stretch along the direction of travel.
	const float Speed = RootVelocity.Size();
	const bool bHeld = RootHolder != INDEX_NONE;
	const float Stretch = bHeld && !S.bAutoStretchWhileHeld ? 0.f : FMath::Clamp((Speed - S.AutoMinSpeed) * S.AutoGain, 0.f, S.MaxAutoStretch);

	// Landing: a damped spring kicked downward by the impact, scaled by the fall speed.
	const float Omega = 2.f * PI * FMath::Max(S.SpringFrequency, 0.1f);
	if (PendingLandingSpeed > 0.f)
	{
		const float Strength = FMath::Clamp(PendingLandingSpeed / FMath::Max(S.LandingFullSpeed, 1.f), 0.f, 1.f);
		SquashSpringVelocity -= S.LandingSquash * Strength * Omega / SpringPeakFactor(S.SpringDamping);
		PendingLandingSpeed = 0.f;
	}
	const float Zeta = S.SpringDamping;
	if (Zeta < 0.999f)
	{
		// Underdamped: the exact solution over the frame, so the squash looks the same at any frame rate.
		const float Wd = Omega * FMath::Sqrt(1.f - Zeta * Zeta);
		const float A = SquashSpring, B = (SquashSpringVelocity + Zeta * Omega * SquashSpring) / Wd;
		const float Decay = FMath::Exp(-Zeta * Omega * DeltaTime), C = FMath::Cos(Wd * DeltaTime), Sn = FMath::Sin(Wd * DeltaTime);
		SquashSpring = Decay * (A * C + B * Sn);
		SquashSpringVelocity = Decay * ((B * Wd - Zeta * Omega * A) * C - (A * Wd + Zeta * Omega * B) * Sn);
	}
	else
	{
		for (float Left = DeltaTime; Left > 1e-6f; Left -= 1.f / 1200.f)
		{
			const float Step = FMath::Min(Left, 1.f / 1200.f);
			SquashSpringVelocity += (-Omega * Omega * SquashSpring - 2.f * Zeta * Omega * SquashSpringVelocity) * Step;
			SquashSpring += SquashSpringVelocity * Step;
		}
	}
	if (FMath::Abs(SquashSpring) < 1e-4f && FMath::Abs(SquashSpringVelocity) < 1e-3f)
	{
		SquashSpring = SquashSpringVelocity = 0.f;
	}

	SquashValue = FMath::Clamp(1.f + Manual + Stretch + SquashSpring, 0.3f, 2.5f);

	// Axis: the direction of travel while stretching, the mesh's up for landing and manual squash; eased so it doesn't snap.
	const FVector UpCS = FVector::UpVector;
	FVector TravelCS = Speed > 1.f ? MeshToWorld.InverseTransformVectorNoScale(RootVelocity / Speed) : UpCS;
	if (FVector::DotProduct(TravelCS, SquashAxisValue) < 0.f)
	{
		TravelCS = -TravelCS; // squash is symmetric: keep the axis on the same side
	}
	const float UpWeight = FMath::Abs(SquashSpring) + FMath::Abs(Manual) + 0.01f;
	const FVector Desired = (TravelCS * Stretch + UpCS * UpWeight).GetSafeNormal();
	SquashAxisValue = FMath::Lerp(SquashAxisValue, Desired, FMath::Clamp(DeltaTime * 10.f, 0.f, 1.f)).GetSafeNormal();
	if (SquashAxisValue.IsNearlyZero())
	{
		SquashAxisValue = UpCS;
	}

	Frame.Floats.Add(PuppetContracts::Squash, SquashValue);
	Frame.Transforms.Add(PuppetContracts::SquashAxis, FTransform(SquashAxisValue));
	ApplySquashDeformer();
}

void UPuppetComponent::BindSquashDeformer()
{
	USkeletalMeshComponent* Mesh = FindMesh();
	if (bSquashDeformerBound || !Mesh || !Definition || !Definition->SquashDeformer)
	{
		return;
	}
	PreviousMeshDeformer = Mesh->GetComponentMeshDeformer();
	Mesh->SetMeshDeformer(Definition->SquashDeformer);
	bSquashDeformerBound = true;
	bWarnedSquashDeformer = false;
	UE_LOG(LogVRPuppeteer, Log, TEXT("Puppet %s: squash deformer %s set on %s"), *GetReadableName(), *Definition->SquashDeformer->GetName(), *Mesh->GetName());
}

void UPuppetComponent::UnbindSquashDeformer()
{
	if (!bSquashDeformerBound)
	{
		return;
	}
	// Only on a live mesh: EndPlay can come while the world is torn down (a level closing, a test world destroyed),
	// and setting a deformer on an unregistered mesh makes a deformer instance with no scene (access violation).
	USkeletalMeshComponent* Mesh = FindMesh();
	const UWorld* MeshWorld = Mesh ? Mesh->GetWorld() : nullptr;
	if (Mesh && Mesh->IsRegistered() && MeshWorld && !MeshWorld->bIsTearingDown && MeshWorld->Scene)
	{
		Mesh->SetMeshDeformer(PreviousMeshDeformer.Get()); // the public overload; the (bool, deformer) one is protected
	}
	PreviousMeshDeformer = nullptr;
	bSquashDeformerBound = false;
	bSquashDeformerLive = false;
}

void UPuppetComponent::ApplySquashDeformer()
{
	bSquashDeformerLive = false;
	USkeletalMeshComponent* Mesh = bSquashDeformerBound ? FindMesh() : nullptr;
	if (!Mesh)
	{
		return;
	}
	UMeshDeformerInstance* Instance = Mesh->GetMeshDeformerInstance();
	if (Instance)
	{
		Instance = Instance->GetInstanceForSourceDeformer(); // the dynamic instance manager wraps the graph's own instance
	}
	UOptimusDeformerInstance* Squash = Cast<UOptimusDeformerInstance>(Instance);
	if (!Squash)
	{
		if (!bWarnedSquashDeformer)
		{
			bWarnedSquashDeformer = true;
			UE_LOG(LogVRPuppeteer, Log, TEXT("Puppet %s: no squash deformer instance on %s yet (%s)"), *GetReadableName(), *Mesh->GetName(),
				Instance ? *Instance->GetClass()->GetName() : TEXT("none"));
		}
		return;
	}
	FVector Pivot = FVector::ZeroVector;
	if (Definition && !Definition->SquashPivotBone.IsNone() && Mesh->GetBoneIndex(Definition->SquashPivotBone) != INDEX_NONE)
	{
		Pivot = Mesh->GetSocketTransform(Definition->SquashPivotBone, RTS_Component).GetLocation();
	}
	bSquashDeformerLive = Squash->SetFloatVariable(SquashVariable, SquashValue)
		&& Squash->SetVectorVariable(AxisVariable, SquashAxisValue)
		&& Squash->SetVectorVariable(PivotVariable, Pivot);
	if (!bSquashDeformerLive && !bWarnedSquashDeformer)
	{
		bWarnedSquashDeformer = true;
		UE_LOG(LogVRPuppeteer, Warning, TEXT("Puppet %s: the squash deformer has no Squash / Axis / Pivot variables"), *GetReadableName());
	}
}
