#include "PuppetTakeRecorder.h"

#include "PuppetActor.h"
#include "PuppetComponent.h"
#include "PuppetDefinition.h"
#include "PuppetInputComponent.h"
#include "PuppetProfileSubsystem.h"
#include "PuppetTake.h"
#include "PuppeteerHandsComponent.h"
#include "VRPuppeteerLog.h"

#include "Algo/BinarySearch.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PuppetProfile.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#endif

const TCHAR* UPuppetTakeRecorder::TakeFolder = TEXT("/Game/PuppetTakes");

int32 UPuppetTakeAsset::FindInputFrame(double Time) const
{
	if (InputTimes.Num() == 0)
	{
		return INDEX_NONE;
	}
	const int32 Upper = Algo::UpperBound(InputTimes, Time); // first frame after Time
	return FMath::Clamp(Upper - 1, 0, InputTimes.Num() - 1);
}

UPuppetTakeRecorder* UPuppetTakeRecorder::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UPuppetTakeRecorder>() : nullptr;
}

bool UPuppetTakeRecorder::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UPuppetTakeRecorder::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UPuppetProfileSubsystem* Profiles = Collection.InitializeDependency<UPuppetProfileSubsystem>())
	{
		ToggleHandle = Profiles->OnRecordToggled.AddUObject(this, &UPuppetTakeRecorder::HandleRecordToggled);
	}
}

void UPuppetTakeRecorder::Deinitialize()
{
	bShuttingDown = true;
	if (Take)
	{
		StopTake(); // Play ended while recording: keep what was taken
	}
	if (UPuppetProfileSubsystem* Profiles = GetWorld() ? GetWorld()->GetSubsystem<UPuppetProfileSubsystem>() : nullptr)
	{
		Profiles->OnRecordToggled.Remove(ToggleHandle);
	}
	Super::Deinitialize();
}

void UPuppetTakeRecorder::HandleRecordToggled(bool bRecording)
{
	if (bRecording && !Take)
	{
		StartTake(PendingTakeName);
		PendingTakeName.Reset();
	}
	else if (!bRecording && Take)
	{
		StopTake();
	}
}

double UPuppetTakeRecorder::Now() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

FString UPuppetTakeRecorder::GetTakeName() const
{
	return Take ? Take->TakeName : FString();
}

bool UPuppetTakeRecorder::StartTake(const FString& Name)
{
	if (Take)
	{
		return false;
	}
	FString TakeName = Name;
	if (TakeName.IsEmpty())
	{
		TakeName = FDateTime::Now().ToString(TEXT("Take_%Y%m%d_%H%M%S"));
	}
	// Editor: the take lives in its own package so StopTake can save it; elsewhere it stays in memory.
	UObject* Outer = GetTransientPackage();
#if WITH_EDITOR
	if (GIsEditor && bSaveTakes)
	{
		Outer = CreatePackage(*FString::Printf(TEXT("%s/%s"), TakeFolder, *TakeName));
	}
#endif
	Take = NewObject<UPuppetTakeAsset>(Outer, *TakeName, RF_Public | RF_Standalone | RF_Transactional);
	Take->TakeName = TakeName;
	Take->RecordedAt = FDateTime::Now();
	Take->SourceTake = NextSource;
	Take->ReperformProfile = NextProfile;
	NextSource.Reset();
	NextProfile.Reset();
	TrackIndex.Reset();
	LastStack.Reset();
	StartTime = Now();
	// Hands locked on now are locked on again when this take is re-performed.
	const UPuppetProfileSubsystem* Profiles = GetWorld() ? GetWorld()->GetSubsystem<UPuppetProfileSubsystem>() : nullptr;
	if (const UPuppeteerHandsComponent* Hands = Profiles ? Profiles->GetHands() : nullptr)
	{
		for (int32 H = 0; H < 2; ++H)
		{
			UPuppetComponent* Puppet = nullptr;
			FName Contract;
			if (Hands->GetLock(H, Puppet, Contract) && Puppet && Puppet->GetOwner())
			{
				FPuppetTakeHandLock& Lock = Take->LocksAtStart.AddDefaulted_GetRef();
				Lock.Hand = H;
				Lock.ActorLabel = Puppet->GetOwner()->GetActorNameOrLabel();
				Lock.Contract = Contract;
			}
		}
	}
	UE_LOG(LogVRPuppeteer, Log, TEXT("Take %s recording%s"), *TakeName,
		Take->SourceTake.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (re-performing %s with %s)"), *Take->SourceTake, *Take->ReperformProfile));
	return true;
}

UPuppetTakeAsset* UPuppetTakeRecorder::StopTake()
{
	UPuppetTakeAsset* Done = Take;
	if (!Done)
	{
		return nullptr;
	}
	Take = nullptr;
	Done->Duration = Done->InputTimes.Num() ? Done->InputTimes.Last() : 0.0;
	Done->FrameRate = Done->Duration > 0.0 ? float(Done->InputTimes.Num() / Done->Duration) : 0.f;
	int32 PuppetFrames = 0;
	for (const FPuppetTakePuppetTrack& Track : Done->Puppets)
	{
		PuppetFrames += Track.Frames.Num();
	}
	const bool bSaved = SaveTake(Done);
	UE_LOG(LogVRPuppeteer, Log, TEXT("Take %s stopped: %.1f s, %d input frames (%.0f fps), %d puppets (%d puppet frames), %d stack changes; %s"),
		*Done->TakeName, Done->Duration, Done->InputFrames.Num(), Done->FrameRate, Done->Puppets.Num(), PuppetFrames, Done->Stack.Num(),
		bSaved ? *FString::Printf(TEXT("saved as %s/%s"), TakeFolder, *Done->TakeName) : TEXT("not saved (not in the editor)"));
	LastTake = Done;
	// Keep the system's record state in step when the take ended some other way (replay end, Play stopping).
	if (UPuppetProfileSubsystem* Profiles = GetWorld() ? GetWorld()->GetSubsystem<UPuppetProfileSubsystem>() : nullptr)
	{
		if (Profiles->IsRecording() && !bShuttingDown)
		{
			Profiles->ToggleRecord();
		}
	}
	return Done;
}

bool UPuppetTakeRecorder::SaveTake(UPuppetTakeAsset* Asset) const
{
#if WITH_EDITOR
	UPackage* Package = Asset ? Asset->GetPackage() : nullptr;
	if (!GIsEditor || !Package || Package == GetTransientPackage())
	{
		return false;
	}
	FAssetRegistryModule::AssetCreated(Asset);
	Package->MarkPackageDirty();
	const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	return UPackage::SavePackage(Package, Asset, *File, Args);
#else
	return false;
#endif
}

void UPuppetTakeRecorder::RecordInput(UPuppetInputComponent* Input, const FPuppetInputFrame& Frame)
{
	if (!Take || !Input)
	{
		return;
	}
	if (Take->InputFrames.Num() == 0)
	{
		Take->bMonitorStage = Input->IsUsingMonitorStage();
	}
	Take->InputFrames.Add(Frame);
	Take->InputTimes.Add(Now() - StartTime);
	Take->StageToWorld.Add(Input->GetStageToWorld());
	FTransform View = FTransform::Identity;
	Input->GetViewTransform(View);
	Take->View.Add(View);
	const UPuppetProfileSubsystem* Profiles = GetWorld()->GetSubsystem<UPuppetProfileSubsystem>();
	const UPuppeteerHandsComponent* Hands = Profiles ? Profiles->GetHands() : nullptr;
	Take->CameraMode.Add(Hands && Hands->IsCameraMode());
	const FString Stack = Profiles ? Profiles->DescribeStack() : FString();
	if (Stack != LastStack)
	{
		LastStack = Stack;
		FPuppetTakeStackChange& Change = Take->Stack.AddDefaulted_GetRef();
		Change.Time = Take->InputTimes.Last();
		Change.Stack = Stack;
		Change.BaseProfile = Profiles ? Profiles->GetBaseProfile() : nullptr;
	}
}

void UPuppetTakeRecorder::RecordPuppet(UPuppetComponent* Puppet, const FPuppetControlFrame& Frame)
{
	if (!Take || !Puppet || !Puppet->GetOwner())
	{
		return;
	}
	USkeletalMeshComponent* Mesh = Puppet->GetPuppetMesh();
	int32* Index = TrackIndex.Find(Puppet);
	if (!Index)
	{
		FPuppetTakePuppetTrack& Track = Take->Puppets.AddDefaulted_GetRef();
		Track.ActorLabel = Puppet->GetOwner()->GetActorNameOrLabel();
		Track.Definition = Puppet->Definition;
		if (Mesh)
		{
			Track.Mesh = Mesh->GetSkeletalMeshAsset();
			// The bones the floating-leg ragdoll simulates: each leg root and everything below it.
			const FReferenceSkeleton& Ref = Mesh->GetSkeletalMeshAsset() ? Mesh->GetSkeletalMeshAsset()->GetRefSkeleton() : FReferenceSkeleton();
			for (int32 B = 0; B < Ref.GetNum(); ++B)
			{
				for (const FName& Root : Puppet->LegRagdoll.LegRootBones)
				{
					const int32 RootIndex = Ref.FindBoneIndex(Root);
					if (RootIndex != INDEX_NONE && (B == RootIndex || Ref.BoneIsChildOf(B, RootIndex)))
					{
						Track.LegBones.Add(Ref.GetBoneName(B));
						break;
					}
				}
			}
		}
		if (const APuppetActor* Actor = Cast<APuppetActor>(Puppet->GetOwner()))
		{
			Track.RigAsset = Actor->RigAsset;
		}
		Track.bFaceLiveAtStart = Puppet->IsFaceLive();
		Track.HeldPoseAtStart = Puppet->GetHeldPoseValues();
		Index = &TrackIndex.Add(Puppet, Take->Puppets.Num() - 1);
	}
	FPuppetTakePuppetTrack& Track = Take->Puppets[*Index];
	FPuppetTakePuppetFrame& Out = Track.Frames.AddDefaulted_GetRef();
	Out.Time = Now() - StartTime;
	Out.ActorTransform = Puppet->GetOwner()->GetActorTransform();
	Out.Floats = Frame.Floats;
	Out.Transforms = Frame.Transforms;
	Out.Squash = Puppet->GetSquash();
	Out.SquashAxis = Puppet->GetSquashAxis();
	Out.Airborne = Puppet->GetAirborne();
	if (Mesh && Puppet->AreLegsSimulating())
	{
		// What was drawn (physics blended in), so the bake can key it onto the legs while they float.
		const TArray<FTransform>& Pose = Mesh->GetComponentSpaceTransforms();
		Out.LegPose.Reserve(Track.LegBones.Num());
		for (const FName& Bone : Track.LegBones)
		{
			const int32 B = Mesh->GetBoneIndex(Bone);
			Out.LegPose.Add(Pose.IsValidIndex(B) ? Pose[B] : FTransform::Identity);
		}
	}
}

bool UPuppetTakeRecorder::StartReperform(UPuppetTakeAsset* Source, UPuppetProfile* Base)
{
	UWorld* World = GetWorld();
	UPuppetInputComponent* In = UPuppetInputComponent::FindRunning(this);
	UPuppetProfileSubsystem* Profiles = World ? World->GetSubsystem<UPuppetProfileSubsystem>() : nullptr;
	if (!Source || !In || !Profiles || Source->InputFrames.Num() == 0)
	{
		UE_LOG(LogVRPuppeteer, Warning, TEXT("Re-perform: %s"), !Source ? TEXT("no take") : !In ? TEXT("no running input (Play first)") : TEXT("the take has no input"));
		return false;
	}
	if (Take)
	{
		StopTake();
	}
	if (In->IsReplaying())
	{
		In->StopReplay();
	}
	if (Base)
	{
		Profiles->SetBaseProfile(Base, TEXT("re-perform"));
	}
	Profiles->ClearOverlays();
	Profiles->SetSystemBindingsSuspended(true);
	if (UPuppeteerHandsComponent* Hands = Profiles->GetHands())
	{
		Hands->ReleaseAll();
	}
	// Put each recorded puppet back where the take started, with the face live or held as it was.
	auto FindPuppet = [World](const FString& Label) -> UPuppetComponent*
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->GetActorNameOrLabel() == Label)
			{
				return It->FindComponentByClass<UPuppetComponent>();
			}
		}
		return nullptr;
	};
	int32 Matched = 0;
	for (const FPuppetTakePuppetTrack& Track : Source->Puppets)
	{
		if (Track.Frames.Num() == 0)
		{
			continue;
		}
		if (UPuppetComponent* Puppet = FindPuppet(Track.ActorLabel))
		{
			Puppet->ResetForReplay(Track.Frames[0].ActorTransform);
			Puppet->SetFaceLive(Track.bFaceLiveAtStart, 0.f);
			Puppet->RestoreHeldPose(Track.HeldPoseAtStart);
			++Matched;
		}
	}
	// Hands locked on at the start lock on again from the first replayed frame.
	if (UPuppeteerHandsComponent* Hands = Profiles->GetHands())
	{
		for (const FPuppetTakeHandLock& Lock : Source->LocksAtStart)
		{
			if (UPuppetComponent* Puppet = FindPuppet(Lock.ActorLabel))
			{
				Hands->LockOnNextTick(Lock.Hand, Puppet, Lock.Contract);
			}
		}
	}
	const UPuppetProfile* Used = Profiles->GetBaseProfile();
	const FString ProfileName = Used ? Used->GetDisplayNameOrAsset().ToString() : FString(TEXT("none"));
	FString Short = ProfileName.Replace(TEXT(" "), TEXT(""));
	FString Name = FString::Printf(TEXT("%s_re_%s"), *Source->TakeName, *Short);
	for (int32 N = 2; FPackageName::DoesPackageExist(FString::Printf(TEXT("%s/%s"), TakeFolder, *Name)); ++N)
	{
		Name = FString::Printf(TEXT("%s_re_%s_%d"), *Source->TakeName, *Short, N);
	}
	SetNextTakeSource(Source->TakeName, ProfileName);
	ReplayInput = In;
	In->OnReplayFinished.Remove(ReplayHandle);
	ReplayHandle = In->OnReplayFinished.AddUObject(this, &UPuppetTakeRecorder::HandleReplayFinished);
	In->StartReplay(Source);
	PendingTakeName = Name;
	if (!Profiles->IsRecording())
	{
		Profiles->ToggleRecord(); // starts the take (HandleRecordToggled), and shows [REC]
	}
	else
	{
		StartTake(Name);
		PendingTakeName.Reset();
	}
	UE_LOG(LogVRPuppeteer, Log, TEXT("Re-perform %s with %s: %d of %d puppets reset to the take's start"), *Source->TakeName, *ProfileName, Matched, Source->Puppets.Num());
	return true;
}

void UPuppetTakeRecorder::HandleReplayFinished()
{
	if (UPuppetInputComponent* In = ReplayInput.Get())
	{
		In->OnReplayFinished.Remove(ReplayHandle);
	}
	ReplayInput.Reset();
	if (Take)
	{
		StopTake();
	}
	if (UPuppetProfileSubsystem* Profiles = GetWorld() ? GetWorld()->GetSubsystem<UPuppetProfileSubsystem>() : nullptr)
	{
		Profiles->SetSystemBindingsSuspended(false);
		// The live controllers take over: a hand still locked on carries on from where it is, without a jump.
		if (UPuppeteerHandsComponent* Hands = Profiles->GetHands())
		{
			Hands->ReanchorOnNextTick();
		}
	}
}