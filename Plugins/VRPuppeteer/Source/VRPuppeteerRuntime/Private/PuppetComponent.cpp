#include "PuppetComponent.h"

#include "PuppetChannels.h"
#include "PuppetGrabPoint.h"
#include "PuppetInputComponent.h"
#include "PuppetProfileSubsystem.h"
#include "PuppetRigDriver.h"
#include "PuppetTakeRecorder.h"
#include "VRPuppeteerLog.h"

#include "Animation/MorphTarget.h"
#include "Components/SkeletalMeshComponent.h"
#include "ControlRigComponent.h"
#include "PhysicsEngine/PhysicalAnimationComponent.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

UPuppetComponent::UPuppetComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	bTickInEditor = true;

	Driver = CreateDefaultSubobject<UPuppetDirectRigDriver>(TEXT("Driver"));
}

bool UPuppetComponent::IsEditorWorld() const
{
	const UWorld* World = GetWorld();
	return World && World->WorldType == EWorldType::Editor;
}

void UPuppetComponent::OnRegister()
{
	Super::OnRegister();
	if (bDriveInEditor && IsEditorWorld() && !HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		StartDriving();
	}
}

void UPuppetComponent::OnUnregister()
{
	if (IsEditorWorld())
	{
		StopDriving();
	}
	Super::OnUnregister();
}

void UPuppetComponent::BeginPlay()
{
	Super::BeginPlay();
	StartDriving();
}

void UPuppetComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopDriving();
	Super::EndPlay(EndPlayReason);
}

void UPuppetComponent::StartDriving()
{
	if (bDriving)
	{
		return;
	}
	bDriving = true;
	Latency = FLatencyStats();
	bLatencyPending = false;
	bHaveBoneRest = false;
	PrevLatencyValue = 0.f;

	if (Driver)
	{
		Driver->BeginDriver(this);
		if (UControlRigComponent* Rig = Driver->GetRigComponent())
		{
			Rig->OnPostForwardsSolveDelegate.AddUniqueDynamic(this, &UPuppetComponent::HandleRigPostForwardsSolve);
			BoundRig = Rig;
		}
	}
	if (!IsEditorWorld())
	{
		CreateGrabPoints();
		BindSquashDeformer(); // Play only: setting it on a level actor in the editor would end up saved with the level
	}
	UE_LOG(LogVRPuppeteer, Log, TEXT("Puppet %s started driving (%s, %s)"), *GetReadableName(),
		IsEditorWorld() ? TEXT("editor") : TEXT("play"), Driver ? *Driver->GetClass()->GetName() : TEXT("no driver"));
}

void UPuppetComponent::StopDriving()
{
	if (!bDriving)
	{
		return;
	}
	if (Latency.Count > 0 || Latency.Timeouts > 0)
	{
		LogLatencySummary();
	}
	LogSessionValues();
	SessionContractRange.Reset();
	SessionMorphPeak.Reset();
	if (UControlRigComponent* Rig = BoundRig.Get())
	{
		Rig->OnPostForwardsSolveDelegate.RemoveDynamic(this, &UPuppetComponent::HandleRigPostForwardsSolve);
	}
	BoundRig.Reset();
	DestroyGrabPoints();
	HeldContracts.Reset();
	RootHolder = INDEX_NONE;
	CarryState = EPuppetCarryState::Idle;
	if (bLegsSimulating)
	{
		SetLegsSimulating(false);
	}
	MappingStates.Reset();
	HeldPose.Reset();
	bFaceLive = false;
	FaceLiveWeight = 0.f;
	bAutoBlinkSuppressed = bSaccadesSuppressed = false;
	UnbindSquashDeformer();
	SquashValue = 1.f;
	SquashAxisValue = FVector::UpVector;
	SquashSpring = SquashSpringVelocity = PendingLandingSpeed = 0.f;
	bHaveEyeTarget = bHaveEyeForward = false;
	Saccade = FVector2D::ZeroVector;
	SaccadeTimer = 0.f;
	AutoBlinkTimer = AutoBlinkPhase = -1.f;
	GroundState = EPuppetGroundState::Grounded;
	Airborne = 0.f;
	bHavePrevLocation = false;
	RootVelocity = StickVelocity = FVector::ZeroVector;
	if (Driver)
	{
		Driver->EndDriver();
	}
	if (UPuppetInputComponent* In = Input.Get())
	{
		PrimaryComponentTick.RemovePrerequisite(In, In->PrimaryComponentTick);
	}
	Input.Reset();
	bDriving = false;
}

void UPuppetComponent::SetTestValue(FName Contract, float Value)
{
	TestReleaseTicks = 0;
	TestValues.Add(Contract, Value);
}

void UPuppetComponent::ClearTestValues()
{
	for (TPair<FName, float>& Value : TestValues)
	{
		Value.Value = Value.Key == PuppetContracts::Squash ? 1.f : 0.f;
	}
	TestReleaseTicks = TestValues.Num() > 0 ? 3 : 0;
}

UPuppetInputComponent* UPuppetComponent::ResolveInput()
{
	UPuppetInputComponent* Current = Input.Get();
	if (Current && Current->IsRunning())
	{
		return Current;
	}
	if (Current)
	{
		PrimaryComponentTick.RemovePrerequisite(Current, Current->PrimaryComponentTick);
	}
	UPuppetInputComponent* Found = UPuppetInputComponent::FindRunning(this);
	Input = Found;
	if (Found)
	{
		// Read the frame after the input component produced it this tick.
		PrimaryComponentTick.AddPrerequisite(Found, Found->PrimaryComponentTick);
	}
	return Found;
}

void UPuppetComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bDriving)
	{
		return;
	}
	const bool bPlay = !IsEditorWorld();
	if (bPlay)
	{
		TickRelease(DeltaTime);
		TickStickWalk(DeltaTime);
		TickGround(DeltaTime);
		TickLegRagdoll();
	}

	// Face Live: ease toward live or held; FaceLive mappings are weighted by it this frame.
	{
		const float Target = bFaceLive ? 1.f : 0.f;
		FaceLiveWeight = FaceBlendSeconds <= 0.f ? Target : FMath::FInterpConstantTo(FaceLiveWeight, Target, DeltaTime, 1.f / FaceBlendSeconds);
	}
	bAutoBlinkSuppressed = bSaccadesSuppressed = false; // the profile stack sets them again while resolving

	FPuppetControlFrame Frame;
	const FPuppetInputFrame* InputFrame = nullptr;
	const bool bTesting = IsTesting();
	if (bTesting)
	{
		Frame.Floats = TestValues;
		if (TestReleaseTicks > 0 && --TestReleaseTicks == 0)
		{
			TestValues.Reset();
		}
	}
	else if (bUseOverrideValues)
	{
		Frame.Floats = OverrideValues;
	}
	else if (UPuppetInputComponent* In = ResolveInput())
	{
		InputFrame = &In->GetCurrentFrame();
		Frame.Timestamp = InputFrame->Timestamp;
		Frame.InputFrameNumber = InputFrame->FrameNumber;
		// The profile stack's mappings: every switching UI goes through the profile subsystem.
		if (UPuppetProfileSubsystem* Profiles = UPuppetProfileSubsystem::Get(this))
		{
			Profiles->ResolvePuppet(this, *InputFrame, DeltaTime, Frame);
		}
	}
	else if (HeldContracts.Num() == 0 && !bPlay)
	{
		return;
	}
	// Transform contracts held by a hand (e.g. a second-hand grab on Arm_R_IK).
	Frame.Transforms.Append(HeldContracts);

	// Eyes, saccades and the automatic blink; squash and stretch in Play, where the deformer is on the mesh.
	if (!bUseOverrideValues && !bTesting)
	{
		TickFace(Frame, InputFrame, DeltaTime);
	}
	if (bPlay)
	{
		TickSquash(Frame, DeltaTime);
	}

	// Ground contracts. Walk_Velocity is the root's horizontal velocity, world cm/s, as a transform's translation.
	if (bPlay)
	{
		Frame.Floats.Add(PuppetContracts::Airborne, Airborne);
		Frame.Transforms.Add(PuppetContracts::WalkVelocity, FTransform(FVector(RootVelocity.X, RootVelocity.Y, 0.f)));
		if (bGroundFound)
		{
			Frame.Transforms.Add(PuppetContracts::Ground, FTransform(FRotationMatrix::MakeFromZ(GroundHit.ImpactNormal).ToQuat(), GroundHit.ImpactPoint));
		}
	}

	// Latency: start timing when the watched contract value crosses 0.5.
	if (const float* Value = LatencyContract.IsNone() ? nullptr : Frame.Floats.Find(LatencyContract))
	{
		const bool bRose = PrevLatencyValue < 0.5f && *Value >= 0.5f;
		const bool bFell = PrevLatencyValue >= 0.5f && *Value < 0.5f;
		if ((bRose || bFell) && !bLatencyPending)
		{
			bLatencyPending = true;
			bLatencyRising = bRose;
			LatencyStartFrame = GFrameCounter;
			LatencyStartTime = FPlatformTime::Seconds();
		}
		PrevLatencyValue = *Value;
	}

	if (Driver)
	{
		Driver->ApplyFrame(Frame);
	}
	if (bPlay)
	{
		RecordSessionValues(Frame);
		if (UPuppetTakeRecorder* Recorder = UPuppetTakeRecorder::Get(this))
		{
			Recorder->RecordPuppet(this, Frame); // No-op unless a take is running
		}
	}
	LastFrame = MoveTemp(Frame);
}

void UPuppetComponent::ResetForReplay(const FTransform& ActorTransform)
{
	HeldContracts.Reset();
	RootHolder = INDEX_NONE;
	CarryState = EPuppetCarryState::Idle;
	FallVelocity = FVector::ZeroVector;
	LandingTimer = 0.f;
	if (bLegsSimulating)
	{
		SetLegsSimulating(false);
	}
	if (AActor* Actor = GetOwner())
	{
		Actor->SetActorTransform(ActorTransform, false, nullptr, ETeleportType::TeleportPhysics);
	}
	MappingStates.Reset();
	HeldPose.Reset();
	GroundState = EPuppetGroundState::Grounded;
	Airborne = 0.f;
	bHavePrevLocation = false;
	RootVelocity = StickVelocity = FVector::ZeroVector;
	SquashSpring = SquashSpringVelocity = PendingLandingSpeed = 0.f;
	SquashValue = 1.f;
	SquashAxisValue = FVector::UpVector;
	AutoBlinkTimer = AutoBlinkPhase = -1.f;
	FaceRandom.Initialize(int32(GetTypeHash(GetReadableName()))); // the same blinks and saccades as the take had
	SaccadeTimer = 0.f;
	Saccade = FVector2D::ZeroVector;
	bHaveHeadTurnBase = false;
}

void UPuppetComponent::ApplyRecordedFrame(const FPuppetControlFrame& Frame)
{
	if (Driver)
	{
		Driver->ApplyFrame(Frame);
	}
	LastFrame = Frame;
}

const float* UPuppetComponent::FindHeldPose(FName Contract) const
{
	const FHeldPoseValue* Held = HeldPose.Find(Contract);
	return Held ? &Held->Value : nullptr;
}

void UPuppetComponent::ApplyHeldPose(TMap<FName, float>& Floats, const TMap<FName, float>& Driven, float DeltaTime)
{
	for (const TPair<FName, float>& Pair : Driven)
	{
		if (const float* Value = Floats.Find(Pair.Key))
		{
			FHeldPoseValue& Held = HeldPose.FindOrAdd(Pair.Key);
			Held.Value = *Value;
			Held.Rest = Pair.Value;
			if (Held.ReturnSpeed > 0.f && FMath::IsNearlyEqual(Held.Value, Held.Rest, 1e-3f))
			{
				Held.ReturnSpeed = 0.f; // the mappings finished their own reset
			}
		}
	}
	for (auto It = HeldPose.CreateIterator(); It; ++It)
	{
		if (Driven.Contains(It.Key()) || Floats.Contains(It.Key()))
		{
			continue; // driven this frame (by a Hold Pose mapping, or overridden by another mapping)
		}
		FHeldPoseValue& Held = It.Value();
		bool bSettled = false;
		if (Held.ReturnSpeed > 0.f)
		{
			Held.Value = FMath::FInterpConstantTo(Held.Value, Held.Rest, DeltaTime, Held.ReturnSpeed);
			bSettled = FMath::IsNearlyEqual(Held.Value, Held.Rest, 1e-4f);
		}
		Floats.Add(It.Key(), bSettled ? Held.Rest : Held.Value);
		if (bSettled)
		{
			It.RemoveCurrent(); // back at rest: sent once more at rest, then no longer held
		}
	}
}

TMap<FName, float> UPuppetComponent::GetHeldPoseValues() const
{
	TMap<FName, float> Out;
	for (const TPair<FName, FHeldPoseValue>& Pair : HeldPose)
	{
		Out.Add(Pair.Key, Pair.Value.Value);
	}
	return Out;
}

void UPuppetComponent::RestoreHeldPose(const TMap<FName, float>& Values)
{
	for (const TPair<FName, float>& Pair : Values)
	{
		FHeldPoseValue& Held = HeldPose.FindOrAdd(Pair.Key);
		Held.Value = Pair.Value;
		Held.Rest = 0.f;
		Held.ReturnSpeed = 0.f;
	}
}

void UPuppetComponent::SetFaceLive(bool bLive, float BlendTime)
{
	if (BlendTime < 0.f)
	{
		const UPuppetProfileSubsystem* Profiles = UPuppetProfileSubsystem::Get(this);
		const UPuppetProfile* Base = Profiles ? Profiles->GetBaseProfile() : nullptr;
		BlendTime = Base ? Base->FaceBlendTime : 0.3f;
	}
	FaceBlendSeconds = BlendTime;
	if (BlendTime <= 0.f)
	{
		FaceLiveWeight = bLive ? 1.f : 0.f;
	}
	if (bLive != bFaceLive)
	{
		bFaceLive = bLive;
		UE_LOG(LogVRPuppeteer, Log, TEXT("Puppet %s face %s (blend %.2f s)"), *GetReadableName(), bLive ? TEXT("LIVE: the iPhone drives it") : TEXT("held"), BlendTime);
	}
}

bool UPuppetComponent::GetEyeOriginWorld(FVector& Out) const
{
	FVector Forward, Left, Up;
	return const_cast<UPuppetComponent*>(this)->GetEyeFrame(Out, Forward, Left, Up);
}

UPuppetComponent* UPuppetComponent::FindSpeaker() const
{
	UWorld* World = GetWorld();
	const FVector Here = GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector;
	UPuppetComponent* Best = nullptr;
	double BestDist = TNumericLimits<double>::Max();
	for (TActorIterator<AActor> It(World); World && It; ++It)
	{
		UPuppetComponent* Other = It->FindComponentByClass<UPuppetComponent>();
		if (Other && Other != this && Other->IsDriving() && Other->GetFaceLiveWeight() >= 0.5f)
		{
			const double Dist = FVector::DistSquared(Here, It->GetActorLocation());
			if (Dist < BestDist)
			{
				BestDist = Dist;
				Best = Other;
			}
		}
	}
	return Best;
}

void UPuppetComponent::ResetHeldPose(float Time)
{
	const float Seconds = FMath::Max(Time, 0.01f);
	for (TPair<FName, FHeldPoseValue>& Pair : HeldPose)
	{
		Pair.Value.ReturnSpeed = FMath::Max(FMath::Abs(Pair.Value.Value - Pair.Value.Rest), 1e-3f) / Seconds;
	}
	// The Hold Pose mappings' own values: ease the ones running now; snap the ones whose profile is off the stack, so
	// they don't bring the old pose back the next time it is pushed.
	for (TPair<TPair<const UPuppetProfile*, int32>, FPuppetMappingState>& Pair : MappingStates)
	{
		const UPuppetProfile* Profile = Pair.Key.Key;
		if (!Profile || !Profile->Mappings.IsValidIndex(Pair.Key.Value) || !Profile->Mappings[Pair.Key.Value].bHoldPose)
		{
			continue;
		}
		const float Rest = Profile->Mappings[Pair.Key.Value].RestValue;
		FPuppetMappingState& S = Pair.Value;
		if (S.LastFrame + 1 >= GFrameCounter)
		{
			S.bReturning = true;
			S.ReturnSpeed = FMath::Max(FMath::Abs(S.Value - Rest), 1e-3f) / Seconds;
		}
		else
		{
			S.Value = Rest;
			S.bReturning = false;
		}
	}
}

void UPuppetComponent::RecordSessionValues(const FPuppetControlFrame& Frame)
{
	for (const TPair<FName, float>& Pair : Frame.Floats)
	{
		if (Pair.Key == PuppetContracts::Airborne)
		{
			continue;
		}
		FVector2f* Range = SessionContractRange.Find(Pair.Key);
		if (!Range)
		{
			SessionContractRange.Add(Pair.Key, FVector2f(Pair.Value, Pair.Value));
			continue;
		}
		Range->X = FMath::Min(Range->X, Pair.Value);
		Range->Y = FMath::Max(Range->Y, Pair.Value);
	}
	// What the mesh actually rendered (last frame's morph weights): proves a control reached the face, not just the rig.
	const USkeletalMeshComponent* Mesh = GetOwner() ? GetOwner()->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	if (!Mesh)
	{
		return;
	}
	for (const TPair<const UMorphTarget*, int32>& Active : Mesh->ActiveMorphTargets)
	{
		if (Active.Key && Mesh->MorphTargetWeights.IsValidIndex(Active.Value))
		{
			float& Peak = SessionMorphPeak.FindOrAdd(Active.Key->GetFName());
			Peak = FMath::Max(Peak, FMath::Abs(Mesh->MorphTargetWeights[Active.Value]));
		}
	}
}

void UPuppetComponent::LogSessionValues() const
{
	if (SessionContractRange.Num() == 0)
	{
		return;
	}
	TArray<FString> Contracts;
	for (const TPair<FName, FVector2f>& Pair : SessionContractRange)
	{
		Contracts.Add(FString::Printf(TEXT("%s %.2f..%.2f"), *Pair.Key.ToString(), Pair.Value.X, Pair.Value.Y));
	}
	Contracts.Sort();
	TArray<TPair<FName, float>> Morphs;
	for (const TPair<FName, float>& Pair : SessionMorphPeak)
	{
		if (Pair.Value >= 0.05f)
		{
			Morphs.Add(Pair);
		}
	}
	Morphs.Sort([](const TPair<FName, float>& A, const TPair<FName, float>& B) { return A.Value > B.Value; });
	TArray<FString> MorphText;
	for (int32 I = 0; I < Morphs.Num() && I < 30; ++I)
	{
		MorphText.Add(FString::Printf(TEXT("%s %.2f"), *Morphs[I].Key.ToString(), Morphs[I].Value));
	}
	UE_LOG(LogVRPuppeteer, Display, TEXT("Puppet %s contracts this session: %s"), *GetReadableName(), *FString::Join(Contracts, TEXT(", ")));
	UE_LOG(LogVRPuppeteer, Display, TEXT("Puppet %s rendered morph peaks: %s"), *GetReadableName(),
		MorphText.Num() ? *FString::Join(MorphText, TEXT(", ")) : TEXT("none above 0.05 (no face shape reached the mesh)"));
	// Eyes, blinks and squash.
	const FPuppetEyeSettings& Eyes = GetEyeSettings();
	UE_LOG(LogVRPuppeteer, Display, TEXT("Puppet %s face: eye target %s%s, %d automatic blinks; squash deformer %s"), *GetReadableName(),
		*StaticEnum<EPuppetEyeTarget>()->GetNameStringByValue(int64(Eyes.Target)), bHaveEyeTarget ? TEXT(" (tracking)") : TEXT(" (no target found)"), AutoBlinks,
		!bSquashDeformerBound ? TEXT("not on this puppet") : (bSquashDeformerLive ? TEXT("live (variables set)") : TEXT("set, but no instance to drive")));
}

// ---------------------------------------------------------------------------------------------------------------------
// Grab points from the definition

void UPuppetComponent::CreateGrabPoints()
{
	DestroyGrabPoints();
	AActor* Actor = GetOwner();
	if (!Definition || !Actor || Definition->GrabPoints.Num() == 0)
	{
		return;
	}
	USceneComponent* Parent = Actor->FindComponentByClass<USkeletalMeshComponent>();
	if (!Parent)
	{
		Parent = Actor->GetRootComponent();
	}
	for (int32 I = 0; I < Definition->GrabPoints.Num(); ++I)
	{
		const FPuppetGrabPointSpec& Spec = Definition->GrabPoints[I];
		const FName Name(*FString::Printf(TEXT("Grab_%s"), Spec.bIsRoot ? TEXT("Root") : *Spec.Contract.ToString()));
		UPuppetGrabPoint* Point = NewObject<UPuppetGrabPoint>(Actor, MakeUniqueObjectName(Actor, UPuppetGrabPoint::StaticClass(), Name), RF_Transient);
		Point->bIsRoot = Spec.bIsRoot;
		Point->ContractName = Spec.Contract;
		Point->Radius = Spec.Radius;
		Point->SetupAttachment(Parent, Spec.Bone);
		Point->SetRelativeLocation(Spec.Offset);
		Point->RegisterComponent();
		SpawnedGrabPoints.Add(Point);
	}
}

void UPuppetComponent::DestroyGrabPoints()
{
	for (UPuppetGrabPoint* Point : SpawnedGrabPoints)
	{
		if (Point)
		{
			Point->DestroyComponent();
		}
	}
	SpawnedGrabPoints.Reset();
}

// ---------------------------------------------------------------------------------------------------------------------
// Carry and release

void UPuppetComponent::BeginRootHold(int32 HandIndex)
{
	RootHolder = HandIndex;
	CarryState = EPuppetCarryState::Held;
	FallVelocity = FVector::ZeroVector;
}

void UPuppetComponent::SetHeldWorldTransform(const FTransform& WorldTransform)
{
	if (AActor* Actor = GetOwner())
	{
		// While the legs simulate, move without teleporting physics so they swing from the body. A big jump still teleports.
		const bool bSmooth = bLegsSimulating && FVector::Dist(Actor->GetActorLocation(), WorldTransform.GetLocation()) < 50.f;
		Actor->SetActorLocationAndRotation(WorldTransform.GetLocation(), WorldTransform.GetRotation(), false, nullptr,
			bSmooth ? ETeleportType::None : ETeleportType::TeleportPhysics);
	}
}

void UPuppetComponent::SetStickWalkView(float ViewYawDegrees)
{
	StickWalkFrame = GFrameCounter;
	StickWalkViewYaw = ViewYawDegrees;
}

void UPuppetComponent::EndRootHold(EPuppetReleaseBehavior Behavior, const FVector& ReleaseVelocity)
{
	RootHolder = INDEX_NONE;
	const AActor* Actor = GetOwner();
	if (!Actor)
	{
		CarryState = EPuppetCarryState::Idle;
		return;
	}
	switch (Behavior)
	{
	case EPuppetReleaseBehavior::DropAndLand:
		CarryState = EPuppetCarryState::Falling;
		FallVelocity = ReleaseVelocity;
		break;
	case EPuppetReleaseBehavior::HoverInPlace:
		CarryState = EPuppetCarryState::Hovering;
		break;
	case EPuppetReleaseBehavior::SnapToGround:
	{
		const FVector From = Actor->GetActorLocation() + FVector(0, 0, 5);
		FVector Hit;
		if (TraceGround(From, From - FVector(0, 0, GroundProbeDistance), Hit))
		{
			Land(Hit);
		}
		else
		{
			CarryState = EPuppetCarryState::Hovering; // nothing below: stay put rather than vanish
		}
		break;
	}
	}
	UE_LOG(LogVRPuppeteer, Log, TEXT("Puppet %s released (%s)"), *GetReadableName(), *UEnum::GetValueAsString(Behavior));
}

namespace
{
	/** Ground queries ignore every puppet (their own collision and each other's). */
	FCollisionQueryParams GroundQueryParams(const UWorld* World, const AActor* Owner)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PuppetGroundProbe), false, Owner);
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->FindComponentByClass<UPuppetComponent>())
			{
				Params.AddIgnoredActor(*It);
			}
		}
		return Params;
	}
}

bool UPuppetComponent::TraceGround(const FVector& From, const FVector& To, FVector& OutHit) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, GroundQueryParams(World, GetOwner())))
	{
		OutHit = Hit.ImpactPoint;
		return true;
	}
	return false;
}

bool UPuppetComponent::TraceGroundSphere(const FVector& From, const FVector& To, FHitResult& OutHit) const
{
	const UWorld* World = GetWorld();
	return World && World->SweepSingleByChannel(OutHit, From, To, FQuat::Identity, ECC_Visibility,
		FCollisionShape::MakeSphere(GroundProbeRadius), GroundQueryParams(World, GetOwner()));
}

bool UPuppetComponent::IsWalkable(const FHitResult& Hit) const
{
	return Hit.bBlockingHit && !Hit.bStartPenetrating && Hit.ImpactNormal.Z >= FMath::Cos(FMath::DegreesToRadians(WalkableSlope)) - KINDA_SMALL_NUMBER;
}

// ---------------------------------------------------------------------------------------------------------------------
// Ground state, Airborne, stick walk and floating legs

void UPuppetComponent::TickGround(float DeltaTime)
{
	const AActor* Actor = GetOwner();
	if (!Actor || DeltaTime <= 0.f)
	{
		return;
	}
	const FVector Location = Actor->GetActorLocation();
	if (bHavePrevLocation)
	{
		const FVector Velocity = (Location - PrevLocation) / DeltaTime;
		RootVelocity = FMath::Lerp(RootVelocity, Velocity, FMath::Clamp(DeltaTime * 15.f, 0.f, 1.f));
	}
	PrevLocation = Location;
	bHavePrevLocation = true;

	// Walkable ground below the root (its origin is at the soles). The trace starts MaxCrouchDepth above the root, so a
	// root pushed into the ground (a crouch) still finds the surface, at a negative height.
	FHitResult Hit;
	const bool bHit = TraceGroundSphere(Location + FVector(0, 0, MaxCrouchDepth + GroundProbeRadius + 2.f), Location - FVector(0, 0, GroundProbeDistance), Hit);
	bGroundFound = bHit && IsWalkable(Hit);
	GroundHit = Hit;
	const float Height = bGroundFound ? Location.Z - Hit.ImpactPoint.Z : TNumericLimits<float>::Max();

	const EPuppetGroundState Before = GroundState;
	switch (CarryState)
	{
	case EPuppetCarryState::Held:
	{
		bool bNear = false;
		if (GetEffectiveLocomotionSource() != EPuppetLocomotionSource::Stick && bGroundFound)
		{
			// Hysteresis: once walking, it takes WalkHeight + WalkHeightHysteresis to start floating.
			bNear = Height <= WalkHeight + (GroundState == EPuppetGroundState::HeldNearGround ? WalkHeightHysteresis : 0.f);
		}
		GroundState = bNear ? EPuppetGroundState::HeldNearGround : EPuppetGroundState::HeldAirborne;
		break;
	}
	case EPuppetCarryState::Falling:
	case EPuppetCarryState::Hovering:
		GroundState = EPuppetGroundState::Released;
		break;
	case EPuppetCarryState::Landing:
		GroundState = EPuppetGroundState::Landing;
		break;
	default:
		GroundState = EPuppetGroundState::Grounded;
		break;
	}
	if (GroundState != Before)
	{
		UE_LOG(LogVRPuppeteer, Log, TEXT("Puppet %s ground: %s -> %s (height %s)"), *GetReadableName(),
			*StaticEnum<EPuppetGroundState>()->GetNameStringByValue((int64)Before), *StaticEnum<EPuppetGroundState>()->GetNameStringByValue((int64)GroundState),
			bGroundFound ? *FString::Printf(TEXT("%.1f cm"), Height) : TEXT("no ground"));
	}

	const float Target = (GroundState == EPuppetGroundState::HeldAirborne || GroundState == EPuppetGroundState::Released) ? 1.f : 0.f;
	Airborne = FMath::FInterpConstantTo(Airborne, Target, DeltaTime, 1.f / FMath::Max(AirborneBlendTime, 0.01f));
}

void UPuppetComponent::TickStickWalk(float DeltaTime)
{
	AActor* Actor = GetOwner();
	const UWorld* World = GetWorld();
	const bool bCanWalk = CarryState == EPuppetCarryState::Idle || CarryState == EPuppetCarryState::Landing;
	if (!Actor || !World || DeltaTime <= 0.f || !bCanWalk)
	{
		StickVelocity = FVector::ZeroVector;
		return;
	}

	// The stick counts only on frames the puppeteer's hands named this puppet (last owned, outside camera mode).
	FVector Desired = FVector::ZeroVector;
	UPuppetInputComponent* In = ResolveInput();
	const FString Stick = GetEffectiveStickChannel();
	if (In && GetEffectiveLocomotionSource() != EPuppetLocomotionSource::HandMotion && GFrameCounter - StickWalkFrame <= 1 && !Stick.IsEmpty())
	{
		FVector2D Axis(UPuppetChannelLibrary::ResolveChannelScalarByName(In->GetCurrentFrame(), Stick + TEXT(".X")),
			UPuppetChannelLibrary::ResolveChannelScalarByName(In->GetCurrentFrame(), Stick + TEXT(".Y")));
		const float Size = FMath::Min(Axis.Size(), 1.f);
		if (Size > StickDeadzone)
		{
			const float Scaled = (Size - StickDeadzone) / (1.f - StickDeadzone);
			Axis = Axis.GetSafeNormal() * Scaled;
			const FRotator View(0.f, StickWalkViewYaw, 0.f);
			Desired = (View.RotateVector(FVector::ForwardVector) * Axis.Y + View.RotateVector(FVector::RightVector) * Axis.X) * GetEffectiveMaxWalkSpeed();
		}
	}
	StickVelocity = FMath::VInterpConstantTo(StickVelocity, Desired, DeltaTime, WalkAcceleration);
	if (StickVelocity.SizeSquared() < 0.01f)
	{
		StickVelocity = FVector::ZeroVector;
		return;
	}

	const FVector Location = Actor->GetActorLocation();
	FVector Next = Location + StickVelocity * DeltaTime;
	const FCollisionQueryParams Params = GroundQueryParams(World, Actor);
	// Walls: a sphere swept along the move just above step height. Anything lower is a ledge the ground trace sees.
	const float R = GroundProbeRadius;
	const FVector Band(0, 0, MaxStepUp + R + 1.f);
	FHitResult Wall;
	if (World->SweepSingleByChannel(Wall, Location + Band, Next + Band, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(R), Params))
	{
		StickVelocity = FVector::ZeroVector;
		return;
	}
	// Ground at the next spot: straight down from just above that band to MaxStepDown below (a line, so box edges don't
	// read as slopes). A hit more than MaxStepUp up is a ledge too high to climb.
	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(Hit, Next + FVector(0, 0, MaxStepUp + 2.f * R + 2.f), Next - FVector(0, 0, MaxStepDown),
		ECC_Visibility, Params);
	if (!bHit)
	{
		// Walked off an edge: fall, keeping the walking velocity.
		CarryState = EPuppetCarryState::Falling;
		FallVelocity = StickVelocity;
		StickVelocity = FVector::ZeroVector;
		Actor->SetActorLocation(Next, false, nullptr, ETeleportType::TeleportPhysics);
		UE_LOG(LogVRPuppeteer, Log, TEXT("Puppet %s walked off an edge"), *GetReadableName());
		return;
	}
	if (!IsWalkable(Hit) || Hit.ImpactPoint.Z - Location.Z > MaxStepUp)
	{
		StickVelocity = FVector::ZeroVector; // a wall, a too-high ledge or a too-steep slope
		return;
	}
	Next.Z = Hit.ImpactPoint.Z;
	FRotator Rotation = Actor->GetActorRotation();
	Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, StickVelocity.Rotation().Yaw - ForwardYaw, WalkTurnRate * DeltaTime);
	Actor->SetActorLocationAndRotation(Next, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
}

void UPuppetComponent::TickLegRagdoll()
{
	USkeletalMeshComponent* Mesh = GetOwner() ? GetOwner()->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	const bool bCan = LegRagdoll.bEnabled && Mesh && Mesh->GetPhysicsAsset() && LegRagdoll.LegRootBones.Num() > 0;
	const bool bWant = bCan && Airborne > 0.001f;
	if (bWant != bLegsSimulating)
	{
		SetLegsSimulating(bWant);
	}
	if (bLegsSimulating && Mesh)
	{
		for (const FName& Bone : LegRagdoll.LegRootBones)
		{
			Mesh->SetAllBodiesBelowPhysicsBlendWeight(Bone, Airborne, false, true);
		}
	}
}

void UPuppetComponent::SetLegsSimulating(bool bSimulate)
{
	AActor* Actor = GetOwner();
	USkeletalMeshComponent* Mesh = Actor ? Actor->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	if (!Mesh)
	{
		bLegsSimulating = false;
		return;
	}
	if (bSimulate)
	{
		// The legs need physics collision; queries stay off so ground and foot traces never hit the puppet itself.
		if (Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision || Mesh->GetCollisionEnabled() == ECollisionEnabled::QueryOnly)
		{
			Mesh->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		}
		if (!PhysicalAnimation)
		{
			PhysicalAnimation = NewObject<UPhysicalAnimationComponent>(Actor, TEXT("PuppetLegPhysicalAnimation"), RF_Transient);
			PhysicalAnimation->RegisterComponent();
		}
		PhysicalAnimation->SetSkeletalMeshComponent(Mesh);
		FPhysicalAnimationData Data;
		Data.bIsLocalSimulation = true;
		Data.OrientationStrength = LegRagdoll.OrientationStrength;
		Data.AngularVelocityStrength = LegRagdoll.AngularVelocityStrength;
		Data.PositionStrength = 0.f;
		Data.VelocityStrength = 0.f;
		Data.MaxAngularForce = LegRagdoll.MaxAngularForce;
		for (const FName& Bone : LegRagdoll.LegRootBones)
		{
			PhysicalAnimation->ApplyPhysicalAnimationSettingsBelow(Bone, Data, true);
			Mesh->SetAllBodiesBelowSimulatePhysics(Bone, true, true);
			Mesh->SetAllBodiesBelowPhysicsBlendWeight(Bone, Airborne, false, true);
		}
	}
	else
	{
		for (const FName& Bone : LegRagdoll.LegRootBones)
		{
			Mesh->SetAllBodiesBelowSimulatePhysics(Bone, false, true);
			Mesh->SetAllBodiesBelowPhysicsBlendWeight(Bone, 0.f, false, true);
		}
	}
	bLegsSimulating = bSimulate;
	UE_LOG(LogVRPuppeteer, Log, TEXT("Puppet %s legs %s"), *GetReadableName(), bSimulate ? TEXT("simulating (floating)") : TEXT("back on the rig"));
}

void UPuppetComponent::Land(const FVector& GroundPoint)
{
	// The landing squash scales with how fast it came down.
	AddLandingSquash(FMath::Max(-FallVelocity.Z, -RootVelocity.Z));
	if (AActor* Actor = GetOwner())
	{
		FRotator Rotation = Actor->GetActorRotation();
		if (bUprightOnLanding)
		{
			Rotation.Pitch = 0.f;
			Rotation.Roll = 0.f;
		}
		Actor->SetActorLocationAndRotation(GroundPoint, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	}
	FallVelocity = FVector::ZeroVector;
	CarryState = EPuppetCarryState::Landing;
	LandingTimer = 0.f;
}

void UPuppetComponent::TickRelease(float DeltaTime)
{
	if (CarryState == EPuppetCarryState::Falling)
	{
		AActor* Actor = GetOwner();
		const UWorld* World = GetWorld();
		if (!Actor || !World)
		{
			return;
		}
		FallVelocity.Z += World->GetGravityZ() * DeltaTime;
		const FVector From = Actor->GetActorLocation();
		const FVector To = From + FallVelocity * DeltaTime;
		FVector Hit;
		// Only land when moving down onto something; a toss upward passes through.
		if (FallVelocity.Z <= 0.f && TraceGround(From + FVector(0, 0, 5), To, Hit))
		{
			Land(Hit);
		}
		else if (From.Z < -100000.f)
		{
			CarryState = EPuppetCarryState::Hovering; // fell off the world: stop simulating
		}
		else
		{
			Actor->SetActorLocation(To, false, nullptr, bLegsSimulating ? ETeleportType::None : ETeleportType::TeleportPhysics);
		}
	}
	else if (CarryState == EPuppetCarryState::Landing)
	{
		LandingTimer += DeltaTime;
		if (LandingTimer >= LandingTime)
		{
			CarryState = EPuppetCarryState::Idle;
		}
	}
}

void UPuppetComponent::SetContractTransform(FName Contract, const FTransform& RigSpace)
{
	HeldContracts.Add(Contract, RigSpace);
}

void UPuppetComponent::ReleaseContract(FName Contract)
{
	HeldContracts.Remove(Contract);
}

bool UPuppetComponent::GetCurrentContractTransform(FName Contract, FTransform& OutRigSpace) const
{
	if (const FTransform* Held = HeldContracts.Find(Contract))
	{
		OutRigSpace = *Held;
		return true;
	}
	return Driver && Driver->GetContractTransform(Contract, OutRigSpace);
}

FTransform UPuppetComponent::GetRigToWorld() const
{
	if (const UControlRigComponent* Rig = Driver ? Driver->GetRigComponent() : nullptr)
	{
		return Rig->GetComponentTransform();
	}
	return GetOwner() ? GetOwner()->GetActorTransform() : FTransform::Identity;
}

void UPuppetComponent::HandleRigPostForwardsSolve(UControlRigComponent* Component)
{
	if (!Component || LatencyBone.IsNone() || !Definition)
	{
		return;
	}
	const FQuat Bone = Component->GetBoneTransform(LatencyBone, EControlRigComponentSpace::LocalSpace).GetRotation();
	if (!bHaveBoneRest)
	{
		// The first evaluation after start is taken as rest; start with the contract value at its minimum.
		BoneRest = Bone;
		bHaveBoneRest = true;
		return;
	}
	if (!bLatencyPending)
	{
		return;
	}

	const FPuppetControlBinding* Binding = Definition->FindBinding(LatencyContract);
	const float RangeDeg = Binding ? FMath::Abs(Binding->RigMax - Binding->RigMin) : 0.f;
	if (RangeDeg <= KINDA_SMALL_NUMBER)
	{
		bLatencyPending = false;
		return;
	}
	const float Opened = FMath::RadiansToDegrees(Bone.AngularDistance(BoneRest)) / RangeDeg;
	const bool bResponded = bLatencyRising ? Opened >= 0.5f : Opened < 0.5f;
	const uint64 Frames = GFrameCounter - LatencyStartFrame;
	if (bResponded)
	{
		const double Ms = (FPlatformTime::Seconds() - LatencyStartTime) * 1000.0;
		++Latency.Count;
		Latency.MinFrames = FMath::Min<int64>(Latency.MinFrames, Frames);
		Latency.MaxFrames = FMath::Max<int64>(Latency.MaxFrames, Frames);
		Latency.SumFrames += Frames;
		Latency.MinMs = FMath::Min(Latency.MinMs, Ms);
		Latency.MaxMs = FMath::Max(Latency.MaxMs, Ms);
		Latency.SumMs += Ms;
		bLatencyPending = false;
	}
	else if (Frames > 60)
	{
		++Latency.Timeouts;
		bLatencyPending = false;
	}
}

void UPuppetComponent::LogLatencySummary() const
{
	if (Latency.Count == 0)
	{
		UE_LOG(LogVRPuppeteer, Display, TEXT("Puppet %s latency (%s -> bone %s): no responses measured, %d timeouts (over 60 frames)"),
			*GetReadableName(), *LatencyContract.ToString(), *LatencyBone.ToString(), Latency.Timeouts);
		return;
	}
	UE_LOG(LogVRPuppeteer, Display, TEXT("Puppet %s latency (%s -> bone %s, %s): %d step changes, frames min %lld / mean %.2f / max %lld, ms min %.1f / mean %.1f / max %.1f, timeouts %d"),
		*GetReadableName(), *LatencyContract.ToString(), *LatencyBone.ToString(), Driver ? *Driver->GetClass()->GetName() : TEXT("no driver"),
		Latency.Count, Latency.MinFrames, double(Latency.SumFrames) / Latency.Count, Latency.MaxFrames,
		Latency.MinMs, Latency.SumMs / Latency.Count, Latency.MaxMs, Latency.Timeouts);
}

FString UPuppetComponent::GetDebugText() const
{
	const TCHAR* Holder = RootHolder == 0 ? TEXT("L") : (RootHolder == 1 ? TEXT("R") : TEXT("-"));
	FString Out = FString::Printf(TEXT("Puppet %s: %s, input %s, carry %s (root held by %s)%s\n"), *GetReadableName(), bDriving ? TEXT("driving") : TEXT("idle"),
		Input.IsValid() ? *GetNameSafe(Input->GetOwner()) : (bUseOverrideValues ? TEXT("(override values)") : TEXT("NONE")),
		*StaticEnum<EPuppetCarryState>()->GetNameStringByValue((int64)CarryState), Holder,
		HeldContracts.Num() ? *FString::Printf(TEXT(", holding %d contract(s)"), HeldContracts.Num()) : TEXT(""));
	Out += FString::Printf(TEXT("   ground %s, Airborne %.2f, speed %.0f cm/s%s%s\n"), *StaticEnum<EPuppetGroundState>()->GetNameStringByValue((int64)GroundState),
		Airborne, RootVelocity.Size2D(), bLegsSimulating ? TEXT(", legs ragdoll") : TEXT(""),
		GFrameCounter - StickWalkFrame <= 1 ? TEXT(", stick walk") : TEXT(""));
	if (bFaceLive || FaceLiveWeight > 0.f || HeldPose.Num() > 0)
	{
		Out += FString::Printf(TEXT("   face %s (%.0f%%), %d held\n"), bFaceLive ? TEXT("LIVE") : TEXT("held"), FaceLiveWeight * 100.f, HeldPose.Num());
	}
	for (const TPair<FName, float>& Value : LastFrame.Floats)
	{
		Out += FString::Printf(TEXT("   %s = %.2f\n"), *Value.Key.ToString(), Value.Value);
	}
	Out += TEXT("   ") + (Driver ? Driver->GetDebugStatus() : FString(TEXT("no driver")));
	return Out;
}

// ---------------------------------------------------------------------------------------------------------------------
// Locomotion settings in effect (the base profile can override the component's)

namespace
{
	const FPuppetLocomotionSettings* ProfileLocomotion(const UPuppetComponent* Puppet)
	{
		const UPuppetProfileSubsystem* Profiles = UPuppetProfileSubsystem::Get(Puppet);
		const UPuppetProfile* Base = Profiles ? Profiles->GetBaseProfile() : nullptr;
		return Base && Base->Locomotion.bOverridePuppet ? &Base->Locomotion : nullptr;
	}
}

EPuppetLocomotionSource UPuppetComponent::GetEffectiveLocomotionSource() const
{
	const FPuppetLocomotionSettings* P = ProfileLocomotion(this);
	return P ? P->Source : LocomotionSource;
}

FString UPuppetComponent::GetEffectiveStickChannel() const
{
	const FPuppetLocomotionSettings* P = ProfileLocomotion(this);
	return P ? P->StickChannel : StickChannel;
}

float UPuppetComponent::GetEffectiveMaxWalkSpeed() const
{
	const FPuppetLocomotionSettings* P = ProfileLocomotion(this);
	return P ? P->MaxWalkSpeed : MaxWalkSpeed;
}
