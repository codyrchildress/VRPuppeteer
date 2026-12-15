#include "PuppetProfileSubsystem.h"

#include "PuppetChannels.h"
#include "PuppetComponent.h"
#include "PuppetDefinition.h"
#include "PuppetInputComponent.h"
#include "PuppetMapping.h"
#include "PuppeteerHandsComponent.h"
#include "VRPuppeteerLog.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Modules/ModuleManager.h"

const TCHAR* UPuppetProfileSubsystem::DefaultSystemProfilePath = TEXT("/VRPuppeteer/Input/DA_PuppetSystemProfile.DA_PuppetSystemProfile");

UPuppetProfileSubsystem* UPuppetProfileSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UPuppetProfileSubsystem>() : nullptr;
}

void UPuppetProfileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UPuppetProfileSubsystem::Deinitialize()
{
	Stack.Reset();
	AvailableProfiles.Reset();
	AvailableProfilesStorage.Reset();
	Super::Deinitialize();
}

void UPuppetProfileSubsystem::SetSystemProfile(UPuppetSystemProfile* InSystemProfile)
{
	if (InSystemProfile && InSystemProfile != SystemProfile)
	{
		SystemProfile = InSystemProfile;
		AvailableProfiles.Reset();
		AvailableProfilesStorage.Reset();
		LoadProfiles();
	}
}

void UPuppetProfileSubsystem::LoadProfiles()
{
	if (!SystemProfile)
	{
		SystemProfile = LoadObject<UPuppetSystemProfile>(nullptr, DefaultSystemProfilePath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!SystemProfile)
		{
			SystemProfile = NewObject<UPuppetSystemProfile>(this, TEXT("DefaultSystemProfile"));
		}
	}
	if (AvailableProfiles.Num() == 0 && !SystemProfile->ProfileFolder.IsEmpty())
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		Registry.ScanPathsSynchronous({ SystemProfile->ProfileFolder }, false);
		TArray<FAssetData> Assets;
		Registry.GetAssetsByPath(FName(*SystemProfile->ProfileFolder), Assets, true);
		Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });
		for (const FAssetData& Asset : Assets)
		{
			if (UPuppetProfile* Profile = Cast<UPuppetProfile>(Asset.GetAsset()))
			{
				AvailableProfiles.Add(Profile);
				AvailableProfilesStorage.Add(Profile);
			}
		}
		UE_LOG(LogVRPuppeteer, Log, TEXT("Profiles: %d in %s (system profile %s)"), AvailableProfiles.Num(), *SystemProfile->ProfileFolder, *GetNameSafe(SystemProfile));
	}
	if (Stack.Num() == 0 || !Stack[0].Profile)
	{
		UPuppetProfile* Base = SystemProfile->DefaultBaseProfile;
		if (!Base)
		{
			const TArray<UPuppetProfile*> Bases = GetBaseProfiles();
			Base = Bases.Num() ? Bases[0] : nullptr;
		}
		if (!Base)
		{
			Base = NewObject<UPuppetProfile>(this, TEXT("BuiltInDefaults"));
			Base->DisplayName = FText::FromString(TEXT("Built-in defaults"));
		}
		SetBaseProfile(Base, TEXT("start"));
	}
}

TArray<UPuppetProfile*> UPuppetProfileSubsystem::GetBaseProfiles() const
{
	TArray<UPuppetProfile*> Out;
	for (UPuppetProfile* Profile : AvailableProfiles)
	{
		if (Profile && !Profile->bOverlayOnly)
		{
			Out.Add(Profile);
		}
	}
	return Out;
}

UPuppetProfile* UPuppetProfileSubsystem::GetBaseProfile() const
{
	if (Stack.Num() == 0)
	{
		const_cast<UPuppetProfileSubsystem*>(this)->LoadProfiles();
	}
	return Stack.Num() ? Stack[0].Profile.Get() : nullptr;
}

void UPuppetProfileSubsystem::SetBaseProfile(UPuppetProfile* Profile, const FString& Why)
{
	if (!Profile)
	{
		return;
	}
	if (Stack.Num() == 0)
	{
		Stack.AddDefaulted();
	}
	if (Stack[0].Profile == Profile)
	{
		return;
	}
	const UPuppetProfile* Old = Stack[0].Profile;
	Stack[0].Profile = Profile;
	Stack[0].Weight = 1.f;
	Stack[0].bActive = true;
	Stack[0].ChordChannel.Reset();
	// Chord overlays belong to the old base's chords: let them blend out.
	for (int32 I = 1; I < Stack.Num(); ++I)
	{
		if (!Stack[I].ChordChannel.IsEmpty() && !Stack[I].bAuto) // auto overlays stay
		{
			Stack[I].bActive = false;
		}
	}
	ChordHeld.Reset();
	UE_LOG(LogVRPuppeteer, Log, TEXT("Base profile: %s -> %s (%s)"), Old ? *Old->GetDisplayNameOrAsset().ToString() : TEXT("none"),
		*Profile->GetDisplayNameOrAsset().ToString(), *Why);
	OnStackChanged.Broadcast();
}

void UPuppetProfileSubsystem::CycleBaseProfile(int32 Direction)
{
	const TArray<UPuppetProfile*> Bases = GetBaseProfiles();
	if (Bases.Num() == 0)
	{
		return;
	}
	const int32 Current = Bases.IndexOfByKey(GetBaseProfile());
	const int32 Next = ((Current < 0 ? 0 : Current) + (Direction >= 0 ? 1 : -1) + Bases.Num()) % Bases.Num();
	SetBaseProfile(Bases[Next], Direction >= 0 ? TEXT("next") : TEXT("previous"));
}

void UPuppetProfileSubsystem::PushOverlay(UPuppetProfile* Overlay, float BlendInTime)
{
	if (!Overlay)
	{
		return;
	}
	FPuppetStackLayer& Layer = Stack.AddDefaulted_GetRef();
	Layer.Profile = Overlay;
	Layer.Weight = BlendInTime <= 0.f ? 1.f : 0.f;
	Layer.bActive = true;
	Layer.BlendInTime = BlendInTime;
	Layer.BlendOutTime = 0.25f;
	UE_LOG(LogVRPuppeteer, Log, TEXT("Overlay pushed: %s (blend in %.2f s)"), *Overlay->GetDisplayNameOrAsset().ToString(), BlendInTime);
	OnStackChanged.Broadcast();
}

void UPuppetProfileSubsystem::ClearOverlays()
{
	if (Stack.Num() > 1)
	{
		Stack.SetNum(1);
		OnStackChanged.Broadcast();
	}
	ChordHeld.Reset();
	AutoOverlayHeld.Reset(); // re-pushed next frame if their channel is still on
}

bool UPuppetProfileSubsystem::IsAutoBlinkSuppressed() const
{
	return Stack.ContainsByPredicate([](const FPuppetStackLayer& L) { return L.Profile && L.Profile->bSuppressAutoBlink && L.Weight >= 0.5f; });
}

bool UPuppetProfileSubsystem::AreSaccadesSuppressed() const
{
	return Stack.ContainsByPredicate([](const FPuppetStackLayer& L) { return L.Profile && L.Profile->bSuppressSaccades && L.Weight >= 0.5f; });
}

void UPuppetProfileSubsystem::PopOverlay(UPuppetProfile* Overlay, float BlendOutTime)
{
	for (int32 I = Stack.Num() - 1; I >= 1; --I)
	{
		if (Stack[I].Profile == Overlay && Stack[I].bActive)
		{
			Stack[I].bActive = false;
			Stack[I].BlendOutTime = BlendOutTime;
			UE_LOG(LogVRPuppeteer, Log, TEXT("Overlay popped: %s (blend out %.2f s)"), *Overlay->GetDisplayNameOrAsset().ToString(), BlendOutTime);
			OnStackChanged.Broadcast();
			return;
		}
	}
}

FString UPuppetProfileSubsystem::DescribeStack() const
{
	FString Out;
	for (int32 I = 0; I < Stack.Num(); ++I)
	{
		const FPuppetStackLayer& L = Stack[I];
		const FString Name = L.Profile ? L.Profile->GetDisplayNameOrAsset().ToString() : TEXT("none");
		if (I == 0)
		{
			Out = Name;
		}
		else
		{
			Out += FString::Printf(TEXT(" + %s %.0f%%%s"), *Name, L.Weight * 100.f, L.ChordChannel.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (%s)"), *L.ChordChannel));
		}
	}
	return Out.IsEmpty() ? FString(TEXT("no profile")) : Out;
}

// ---------------------------------------------------------------------------------------------------------------------
// Channels

FString UPuppetProfileSubsystem::Normalize(const FString& Channel)
{
	bool bOk = false;
	const FPuppetChannelId Id = UPuppetChannelLibrary::ParseChannel(Channel, bOk);
	return bOk ? UPuppetChannelLibrary::ChannelToString(Id) : Channel.TrimStartAndEnd();
}

float UPuppetProfileSubsystem::RawScalar(const FPuppetInputFrame& Frame, const FString& Channel) const
{
	return Channel.IsEmpty() ? 0.f : UPuppetChannelLibrary::ResolveChannelScalarByName(Frame, Channel);
}

bool UPuppetProfileSubsystem::IsSystemChannel(const FString& Channel) const
{
	if (!SystemProfile || Channel.IsEmpty())
	{
		return false;
	}
	const FString N = Normalize(Channel);
	for (const FString& S : { SystemProfile->MenuChannel, SystemProfile->RecordChannelA, SystemProfile->RecordChannelB,
		SystemProfile->RecenterChannelA, SystemProfile->RecenterChannelB, SystemProfile->NextBaseChannel, SystemProfile->PreviousBaseChannel })
	{
		if (!S.IsEmpty() && Normalize(S) == N)
		{
			return true;
		}
	}
	return false;
}

bool UPuppetProfileSubsystem::IsChannelConsumed(const FString& Channel, int32 LayerIndex) const
{
	if (Channel.IsEmpty())
	{
		return false;
	}
	if (IsSystemChannel(Channel))
	{
		return true;
	}
	const FString N = Normalize(Channel);
	for (const FString& M : MenuConsumed)
	{
		if (Normalize(M) == N)
		{
			return true;
		}
	}
	for (int32 I = LayerIndex + 1; I < Stack.Num(); ++I)
	{
		if (Stack[I].bActive && !Stack[I].bAuto && !Stack[I].ChordChannel.IsEmpty() && Normalize(Stack[I].ChordChannel) == N)
		{
			return true;
		}
	}
	return false;
}

float UPuppetProfileSubsystem::ResolveBaseScalar(const FPuppetInputFrame& Frame, const FString& Channel) const
{
	return IsChannelConsumed(Channel, 0) ? 0.f : RawScalar(Frame, Channel);
}

// ---------------------------------------------------------------------------------------------------------------------
// Per frame

void UPuppetProfileSubsystem::RegisterHands(UPuppeteerHandsComponent* InHands)
{
	Hands = InHands;
}

void UPuppetProfileSubsystem::ToggleRecord()
{
	bRecording = !bRecording;
	UE_LOG(LogVRPuppeteer, Log, TEXT("Record toggled %s"), bRecording ? TEXT("ON") : TEXT("off"));
	OnRecordToggled.Broadcast(bRecording);
}

void UPuppetProfileSubsystem::UpdateFrame()
{
	if (LastUpdateFrame == GFrameCounter)
	{
		return;
	}
	LastUpdateFrame = GFrameCounter;
	if (Stack.Num() == 0)
	{
		LoadProfiles();
	}
	const UWorld* World = GetWorld();
	const float Dt = World ? World->GetDeltaSeconds() : 0.f;
	Clock += Dt;

	if (UPuppetInputComponent* In = UPuppetInputComponent::FindRunning(this))
	{
		const FPuppetInputFrame& Frame = In->GetCurrentFrame();
		UpdateSystemBindings(Frame, Dt);
		UpdateChords(Frame, Dt);
		// Pose reset: a tap of an active profile's ResetPoseChannel (e.g. right stick click while Face Detail is held).
		for (int32 LayerIndex = 0; LayerIndex < Stack.Num(); ++LayerIndex)
		{
			const FPuppetStackLayer& Layer = Stack[LayerIndex];
			if (Layer.Profile && !Layer.Profile->ResetPoseChannel.IsEmpty() && WasTapped(Frame, Layer.Profile->ResetPoseChannel, LayerIndex)
				&& (Layer.bActive || LayerIndex == 0))
			{
				const int32 Count = ResetPoses(false, Layer.Profile->ResetPoseTime);
				UE_LOG(LogVRPuppeteer, Log, TEXT("Face pose reset (%s, %s): %d puppet(s)"), *Layer.Profile->ResetPoseChannel,
					*Layer.Profile->GetDisplayNameOrAsset().ToString(), Count);
			}
		}
	}

	// Overlay blend weights; drop overlays that have blended out.
	bool bChanged = false;
	for (int32 I = Stack.Num() - 1; I >= 1; --I)
	{
		FPuppetStackLayer& L = Stack[I];
		const float Time = L.bActive ? L.BlendInTime : L.BlendOutTime;
		const float Target = L.bActive ? 1.f : 0.f;
		L.Weight = Time <= 0.f ? Target : FMath::FInterpConstantTo(L.Weight, Target, Dt, 1.f / Time);
		if (!L.bActive && L.Weight <= 0.f)
		{
			Stack.RemoveAt(I);
			bChanged = true;
		}
	}
	if (bChanged)
	{
		OnStackChanged.Broadcast();
	}
}

void UPuppetProfileSubsystem::UpdateChords(const FPuppetInputFrame& Frame, float DeltaTime)
{
	const UPuppetProfile* Base = Stack.Num() ? Stack[0].Profile.Get() : nullptr;
	if (!Base)
	{
		return;
	}
	ChordHeld.SetNum(Base->Chords.Num());
	for (int32 C = 0; C < Base->Chords.Num(); ++C)
	{
		bool bHeld = ChordHeld[C];
		UpdateOneChord(Frame, Base->Chords[C], false, bHeld);
		ChordHeld[C] = bHeld;
	}
	// The system's auto overlays, e.g. Face Capture while Face.Tracked. Suspended re-perform still runs them:
	// the replayed input carries the face, so the take's face comes back through the overlay. A base that routes the
	// face itself keeps them out: they blend out if they were in.
	const int32 NumAuto = SystemProfile ? SystemProfile->AutoOverlays.Num() : 0;
	AutoOverlayHeld.SetNum(NumAuto);
	for (int32 C = 0; C < NumAuto; ++C)
	{
		bool bHeld = AutoOverlayHeld[C];
		UpdateOneChord(Frame, SystemProfile->AutoOverlays[C], true, bHeld, Base->bSuppressAutoOverlays);
		AutoOverlayHeld[C] = bHeld;
	}
}

void UPuppetProfileSubsystem::UpdateOneChord(const FPuppetInputFrame& Frame, const FPuppetChord& Chord, bool bAuto, bool& bWasHeld, bool bBlocked)
{
	const bool bHeld = !bBlocked && Chord.Overlay && !Chord.HoldChannel.IsEmpty() && (bAuto || !IsSystemChannel(Chord.HoldChannel))
		&& RawScalar(Frame, Chord.HoldChannel) >= Chord.Threshold;
	const TCHAR* Kind = bAuto ? TEXT("Auto overlay") : TEXT("Chord");
	if (bHeld && !bWasHeld)
	{
		FPuppetStackLayer& Layer = Stack.AddDefaulted_GetRef();
		Layer.Profile = Chord.Overlay;
		Layer.Weight = Chord.BlendInTime <= 0.f ? 1.f : 0.f;
		Layer.bActive = true;
		Layer.ChordChannel = Chord.HoldChannel;
		Layer.bAuto = bAuto;
		Layer.BlendInTime = Chord.BlendInTime;
		Layer.BlendOutTime = Chord.BlendOutTime;
		if (!bAuto)
		{
			++ChordPushes;
		}
		UE_LOG(LogVRPuppeteer, Log, TEXT("%s %s on: overlay %s pushed (blend in %.2f s)"), Kind, *Chord.HoldChannel,
			*Chord.Overlay->GetDisplayNameOrAsset().ToString(), Chord.BlendInTime);
		OnStackChanged.Broadcast();
	}
	else if (!bHeld && bWasHeld)
	{
		for (int32 I = Stack.Num() - 1; I >= 1; --I)
		{
			if (Stack[I].bActive && Stack[I].bAuto == bAuto && Stack[I].ChordChannel == Chord.HoldChannel && Stack[I].Profile == Chord.Overlay)
			{
				Stack[I].bActive = false;
				Stack[I].BlendOutTime = Chord.BlendOutTime;
				break;
			}
		}
		UE_LOG(LogVRPuppeteer, Log, TEXT("%s %s off: overlay %s popped (blend out %.2f s)"), Kind, *Chord.HoldChannel,
			Chord.Overlay ? *Chord.Overlay->GetDisplayNameOrAsset().ToString() : TEXT("none"), Chord.BlendOutTime);
		OnStackChanged.Broadcast();
	}
	bWasHeld = bHeld;
}

bool UPuppetProfileSubsystem::FPairPress::Update(bool bA, bool bB, float Now, float Window)
{
	if (bA && !bPrevA) { TimeA = Now; }
	if (bB && !bPrevB) { TimeB = Now; }
	bPrevA = bA;
	bPrevB = bB;
	if (!bA && !bB)
	{
		bFired = false;
		return false;
	}
	if (bA && bB && !bFired && FMath::Abs(TimeA - TimeB) <= Window)
	{
		bFired = true;
		return true;
	}
	return false;
}

void UPuppetProfileSubsystem::UpdateSystemBindings(const FPuppetInputFrame& Frame, float DeltaTime)
{
	if (!SystemProfile)
	{
		return;
	}
	const UPuppetSystemProfile& Sys = *SystemProfile;
	// A stick click counts for the system only while that stick is near centre.
	auto Pressed = [&](const FString& Channel)
	{
		if (Channel.IsEmpty() || RawScalar(Frame, Channel) < 0.5f)
		{
			return false;
		}
		const FString N = Normalize(Channel);
		if (N.EndsWith(TEXT(".Thumbstick.Click")))
		{
			const FString Stick = N.LeftChop(6); // "L.Thumbstick"
			return RawScalar(Frame, Stick) <= Sys.StickClickMaxDeflection;
		}
		return true;
	};

	// Recentre: both channels pressed together (default: both stick clicks). Resets the hands in front of the camera.
	const bool bRA = Pressed(Sys.RecenterChannelA), bRB = Pressed(Sys.RecenterChannelB);
	// Re-perform suspends the system actions: the replayed input must not recentre, record, open the menu or switch profiles.
	if (RecenterPair.Update(bRA, bRB, Clock, Sys.PairPressWindow) && !bSystemSuspended)
	{
		++Recenters;
		if (UPuppetInputComponent* In = UPuppetInputComponent::FindRunning(this))
		{
			In->Recenter();
		}
		UE_LOG(LogVRPuppeteer, Log, TEXT("Recentre (system binding %s + %s)"), *Sys.RecenterChannelA, *Sys.RecenterChannelB);
	}

	// Record: the same, on its own pair (unbound by default; the wrist menu and the panel toggle it).
	const bool bA = Pressed(Sys.RecordChannelA), bB = Pressed(Sys.RecordChannelB);
	if (RecordPair.Update(bA, bB, Clock, Sys.PairPressWindow) && !bSystemSuspended)
	{
		ToggleRecord();
	}

	// Menu: long press. Not while a pair press that shares its channel is down.
	const bool bPairEngaged = RecenterPair.IsEngaged(bRA, bRB) || RecordPair.IsEngaged(bA, bB);
	const bool bMenuDown = Pressed(Sys.MenuChannel) && !bPairEngaged && !bSystemSuspended;
	MenuHeldTime = bMenuDown ? MenuHeldTime + DeltaTime : 0.f;
	const bool bWasMenu = bMenuHeld;
	bMenuHeld = bMenuDown && MenuHeldTime >= Sys.MenuHoldTime;
	if (bMenuHeld != bWasMenu)
	{
		UE_LOG(LogVRPuppeteer, Log, TEXT("Wrist menu %s"), bMenuHeld ? TEXT("opened") : TEXT("closed"));
	}

	// A recentre-pair channel clicked on its own reaches profiles as a tap on release (e.g. reset the face pose).
	SoloTaps.Reset();
	auto Solo = [&](FSoloClick& C, bool bThis, bool bOther, const FString& Channel)
	{
		if (bThis)
		{
			if (!C.bDown)
			{
				C = FSoloClick{ true, false };
			}
			C.bSpoiled |= bOther || RecenterPair.bFired || (bMenuHeld && Normalize(Channel) == Normalize(Sys.MenuChannel));
		}
		else if (C.bDown)
		{
			C.bDown = false;
			if (!C.bSpoiled && !bOther && !Channel.IsEmpty())
			{
				SoloTaps.Add(Normalize(Channel));
			}
		}
	};
	Solo(SoloA, bRA, bRB, Sys.RecenterChannelA);
	Solo(SoloB, bRB, bRA, Sys.RecenterChannelB);

	// Next / previous base profile.
	const bool bNext = Pressed(Sys.NextBaseChannel), bPrevious = Pressed(Sys.PreviousBaseChannel);
	if (bNext && !bPrevNext && !bSystemSuspended) { CycleBaseProfile(+1); }
	if (bPrevious && !bPrevPrevious && !bSystemSuspended) { CycleBaseProfile(-1); }
	bPrevNext = bNext;
	bPrevPrevious = bPrevious;
}

bool UPuppetProfileSubsystem::WasTapped(const FPuppetInputFrame& Frame, const FString& Channel, int32 LayerIndex)
{
	const FString N = Normalize(Channel);
	if (SoloTaps.Contains(N))
	{
		return true;
	}
	if (IsSystemChannel(Channel))
	{
		return false; // a system channel that isn't a pair half never reaches profiles
	}
	const bool bDown = RawScalar(Frame, Channel) >= 0.5f && !IsChannelConsumed(Channel, LayerIndex);
	bool& bWas = TapWasDown.FindOrAdd(N);
	const bool bRising = bDown && !bWas;
	bWas = bDown;
	return bRising;
}

int32 UPuppetProfileSubsystem::ResetPoses(bool bAllPuppets, float Time)
{
	int32 Count = 0;
	UWorld* World = GetWorld();
	for (TActorIterator<AActor> It(World); World && It; ++It)
	{
		TInlineComponentArray<UPuppetComponent*> Puppets(*It);
		for (UPuppetComponent* Puppet : Puppets)
		{
			if (bAllPuppets || IsTargeted(EPuppetTargetPuppet::Primary, Puppet))
			{
				Puppet->ResetHeldPose(Time);
				++Count;
			}
		}
	}
	++PoseResets;
	return Count;
}

bool UPuppetProfileSubsystem::IsTargeted(EPuppetTargetPuppet Target, const UPuppetComponent* Puppet) const
{
	const UPuppeteerHandsComponent* H = Hands.Get();
	switch (Target)
	{
	case EPuppetTargetPuppet::OwnedByLeft: return H && H->GetOwnedPuppet(0) == Puppet;
	case EPuppetTargetPuppet::OwnedByRight: return H && H->GetOwnedPuppet(1) == Puppet;
	case EPuppetTargetPuppet::FaceLive: return Puppet && Puppet->GetFaceLiveWeight() > 0.f;
	default:
	{
		// The most recently grabbed puppet; before anything has been grabbed (or outside Play), every puppet.
		const UPuppetComponent* Last = H ? H->GetLastOwnedPuppet() : nullptr;
		return !Last || Last == Puppet;
	}
	}
}

void UPuppetProfileSubsystem::ResolvePuppet(UPuppetComponent* Puppet, const FPuppetInputFrame& Frame, float DeltaTime, FPuppetControlFrame& Out)
{
	if (!Puppet)
	{
		return;
	}
	UpdateFrame();
	const UPuppetInputComponent* In = UPuppetInputComponent::FindRunning(this);
	const FTransform StageToWorld = In ? In->GetStageToWorld() : FTransform::Identity;
	const FTransform RigToWorld = Puppet->GetRigToWorld();
	const UPuppeteerHandsComponent* H = Hands.Get();

	TMap<FName, float> Floats;
	TMap<FName, float> HoldDriven; // contracts Hold Pose mappings wrote this frame -> their rest value
	TMap<FName, FTransform> Transforms; // world space
	bool bNoAutoBlink = false, bNoSaccades = false;
	for (int32 LayerIndex = 0; LayerIndex < Stack.Num(); ++LayerIndex)
	{
		const FPuppetStackLayer& Layer = Stack[LayerIndex];
		const UPuppetProfile* Profile = Layer.Profile;
		if (!Profile || Layer.Weight <= 0.f)
		{
			continue;
		}
		for (int32 Index = 0; Index < Profile->Mappings.Num(); ++Index)
		{
			const FPuppetMapping& M = Profile->Mappings[Index];
			if (!M.bEnabled || M.TargetControl.IsNone() || M.SourceA.IsEmpty())
			{
				continue;
			}
			FPuppetMappingState& State = Puppet->GetMappingState(Profile, Index);
			if (State.LastFrame + 1 < GFrameCounter)
			{
				State.Restart(); // its profile was out of the stack: re-engage from where things are now
			}
			State.LastFrame = GFrameCounter;
			const bool bTargeted = IsTargeted(M.TargetPuppet, Puppet);
			// FaceLive: each puppet's own face weight blends the face in and out as a hand gives or takes it.
			const float FaceWeight = M.TargetPuppet == EPuppetTargetPuppet::FaceLive ? Puppet->GetFaceLiveWeight() : 1.f;
			const float Weight = FMath::Clamp(M.Weight * Layer.Weight * FaceWeight, 0.f, 1.f);
			// The performer's face reaching this puppet's lids / gaze turns its automatic blink / darts off.
			if (bTargeted && Layer.Weight * FaceWeight >= 0.5f)
			{
				const FName T = M.TargetControl;
				bNoAutoBlink |= Profile->bSuppressAutoBlink && (T == PuppetContracts::BlinkL || T == PuppetContracts::BlinkR);
				bNoSaccades |= Profile->bSuppressSaccades && (T == PuppetContracts::EyeLookX || T == PuppetContracts::EyeLookY);
			}

			bool bOkA = false;
			const FPuppetChannelId IdA = UPuppetChannelLibrary::ParseChannel(M.SourceA, bOkA);
			if (!bOkA)
			{
				continue;
			}
			const FPuppetChannelValue A = UPuppetChannelLibrary::ResolveChannel(Frame, IdA, FPuppetChannelContext());
			const bool bConsumedA = IsChannelConsumed(M.SourceA, LayerIndex);

			if (IdA.GetType() == EPuppetChannelType::Transform)
			{
				// Transform mapping: a hand (or head) pose drives a transform contract.
				const int32 HandIndex = IdA.Scope == EPuppetChannelScope::Left ? 0 : (IdA.Scope == EPuppetChannelScope::Right ? 1 : INDEX_NONE);
				FTransform GrabStart = FTransform::Identity;
				const bool bGrabbing = H && HandIndex != INDEX_NONE && H->GetGrabStart(HandIndex, GrabStart);
				const FTransform HandWorld = A.Transform * StageToWorld;
				FTransform Current;
				const FTransform CurrentWorld = Puppet->GetCurrentContractTransform(M.TargetControl, Current) ? Current * RigToWorld : HandWorld;
				FTransform Target;
				if (FPuppetMappingMath::StepTransform(M, State, bTargeted && A.bValid && !bConsumedA, HandWorld, CurrentWorld, bGrabbing, GrabStart, Target))
				{
					const FTransform* Below = Transforms.Find(M.TargetControl);
					const FTransform From = Below ? *Below : State.TargetAtEngage;
					FTransform Blended;
					Blended.SetLocation(FMath::Lerp(From.GetLocation(), Target.GetLocation(), Weight));
					Blended.SetRotation(FQuat::Slerp(From.GetRotation(), Target.GetRotation(), Weight));
					Transforms.Add(M.TargetControl, Blended);
				}
				continue;
			}

			// Float mapping.
			float Raw = A.Scalar;
			bool bValid = A.bValid && !bConsumedA;
			if (M.Op != EPuppetSourceOp::Single && !M.SourceB.IsEmpty())
			{
				bool bOkB = false;
				const FPuppetChannelId IdB = UPuppetChannelLibrary::ParseChannel(M.SourceB, bOkB);
				const FPuppetChannelValue B = bOkB ? UPuppetChannelLibrary::ResolveChannel(Frame, IdB, FPuppetChannelContext()) : FPuppetChannelValue();
				const bool bValidB = B.bValid && !IsChannelConsumed(M.SourceB, LayerIndex);
				Raw = FPuppetMappingMath::CombineSources(M.Op, bValid ? A.Scalar : 0.f, bValidB ? B.Scalar : 0.f);
				bValid = bValid || bValidB;
			}
			if (M.bHoldPose && !bTargeted)
			{
				continue; // not this puppet's mapping right now; its held pose stays (applied below)
			}
			if (bTargeted)
			{
				State.bContributing = true;
			}
			else if (!State.bContributing)
			{
				continue;
			}
			// ActiveWhile: update only while that channel is on; otherwise hold (e.g. follow the thumb, hold on lift).
			bool bGateOff = false;
			if (!M.ActiveWhile.IsEmpty())
			{
				bool bOkGate = false;
				const FPuppetChannelId Gate = UPuppetChannelLibrary::ParseChannel(M.ActiveWhile, bOkGate);
				const FPuppetChannelValue G = bOkGate ? UPuppetChannelLibrary::ResolveChannel(Frame, Gate, FPuppetChannelContext()) : FPuppetChannelValue();
				bGateOff = !(G.bValid && !IsChannelConsumed(M.ActiveWhile, LayerIndex) && G.Scalar >= 0.5f);
			}
			const float Value = FPuppetMappingMath::StepFloatHeld(M, State, Raw, bValid && bTargeted, bGateOff, DeltaTime);
			if (!bTargeted && FMath::IsNearlyEqual(Value, M.RestValue, 1e-4f))
			{
				State.bContributing = false; // settled after losing this puppet; stop writing it
			}
			const float* Below = Floats.Find(M.TargetControl);
			// A Hold Pose mapping blends in and out over the held pose, not over rest, so the pose doesn't fade.
			const float* Held = M.bHoldPose ? Puppet->FindHeldPose(M.TargetControl) : nullptr;
			Floats.Add(M.TargetControl, FPuppetMappingMath::Blend(M.BlendMode, Below != nullptr, Below ? *Below : 0.f, Value, Weight, Held ? *Held : M.RestValue));
			if (M.bHoldPose && !HoldDriven.Contains(M.TargetControl))
			{
				HoldDriven.Add(M.TargetControl, M.RestValue);
			}
		}
	}
	Puppet->ApplyHeldPose(Floats, HoldDriven, DeltaTime);
	Puppet->SetFaceSuppression(bNoAutoBlink, bNoSaccades);

	Out.Floats.Append(Floats);
	const FTransform WorldToRig = RigToWorld.Inverse();
	for (const TPair<FName, FTransform>& Pair : Transforms)
	{
		Out.Transforms.Add(Pair.Key, Pair.Value * WorldToRig);
	}
}
