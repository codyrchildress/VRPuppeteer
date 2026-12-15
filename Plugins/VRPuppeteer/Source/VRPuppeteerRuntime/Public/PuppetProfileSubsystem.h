// VRPuppeteer — the profile stack. One base profile plus temporary overlays pushed by chords, and the always-on
// system bindings. Every switching UI (wrist menu, chords, desktop panel) goes through this one API.
// Each frame, per puppet and per target contract, mappings are evaluated bottom to top with their blend modes; a
// chord's hold channel is consumed by its overlay, so profiles below it don't see that channel while it is held.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PuppetProfile.h"
#include "PuppetInputTypes.h"
#include "PuppetProfileSubsystem.generated.h"

class UPuppetComponent;
class UPuppeteerHandsComponent;
class UPuppetInputComponent;
struct FPuppetControlFrame;

/** One profile in the stack. */
USTRUCT(BlueprintType)
struct VRPUPPETEERRUNTIME_API FPuppetStackLayer
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet|Profiles")
	TObjectPtr<UPuppetProfile> Profile;

	/** Current blend weight, 0..1 (the base is always 1). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet|Profiles")
	float Weight = 1.f;

	/** True while the overlay is wanted (its chord held, or pushed by API); false while it blends out. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet|Profiles")
	bool bActive = true;

	/** The chord channel that pushed it (empty if pushed by API); consumed for lower layers while active. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet|Profiles")
	FString ChordChannel;

	/** Pushed by one of the system profile's AutoOverlays: its channel is shown, but not consumed. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Puppet|Profiles")
	bool bAuto = false;

	float BlendInTime = 0.f;
	float BlendOutTime = 0.f;
};

DECLARE_MULTICAST_DELEGATE(FOnPuppetStackChanged);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPuppetRecordToggled, bool /*bRecording*/);

UCLASS()
class VRPUPPETEERRUNTIME_API UPuppetProfileSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The subsystem for a world-context object's world, or null. */
	static UPuppetProfileSubsystem* Get(const UObject* WorldContext);

	/** Default system profile asset, loaded when none is set. */
	static const TCHAR* DefaultSystemProfilePath;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// --- Profiles ---

	/** Every profile in the system profile's folder (sorted by name), base-capable and overlays. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Profiles")
	const TArray<UPuppetProfile*>& GetAvailableProfiles() const { return AvailableProfiles; }

	/** Replace the available profiles (tests, tools). */
	void SetAvailableProfiles(const TArray<UPuppetProfile*>& Profiles) { AvailableProfiles = Profiles; AvailableProfilesStorage = TArray<TObjectPtr<UPuppetProfile>>(Profiles); }

	/** Profiles that can be a base (not overlay-only). */
	UFUNCTION(BlueprintPure, Category = "Puppet|Profiles")
	TArray<UPuppetProfile*> GetBaseProfiles() const;

	UFUNCTION(BlueprintPure, Category = "Puppet|Profiles")
	UPuppetProfile* GetBaseProfile() const;

	/** Switch the base profile (overlays stay). Logged. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Profiles")
	void SetBaseProfile(UPuppetProfile* Profile, const FString& Why = TEXT("API"));

	/** Step through the base profiles. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Profiles")
	void CycleBaseProfile(int32 Direction);

	/** Push an overlay (blending in over BlendInTime). Chords do this themselves. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Profiles")
	void PushOverlay(UPuppetProfile* Overlay, float BlendInTime = 0.15f);

	/** Pop the topmost instance of an overlay (blending out over BlendOutTime). */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Profiles")
	void PopOverlay(UPuppetProfile* Overlay, float BlendOutTime = 0.25f);

	/** The stack, base first. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Profiles")
	const TArray<FPuppetStackLayer>& GetStack() const { return Stack; }

	/** One line, e.g. "Hand Puppet + Face Detail 60% (L.B)". */
	FString DescribeStack() const;

	/** The system bindings in use. */
	const UPuppetSystemProfile* GetSystemProfile() const { return SystemProfile; }
	void SetSystemProfile(UPuppetSystemProfile* InSystemProfile);

	// --- Per frame ---

	/** Bring the stack, chords and system bindings up to date for this engine frame (idempotent per frame). */
	void UpdateFrame();

	/** Resolve every mapping in the stack for one puppet into contract values. */
	void ResolvePuppet(UPuppetComponent* Puppet, const FPuppetInputFrame& Frame, float DeltaTime, FPuppetControlFrame& Out);

	/** A channel as the base profile sees it: 0 when consumed by an overlay chord or the system. */
	float ResolveBaseScalar(const FPuppetInputFrame& Frame, const FString& Channel) const;

	/** True if a profile at this stack layer (0 = base) must not see the channel this frame. */
	bool IsChannelConsumed(const FString& Channel, int32 LayerIndex) const;

	// --- Hands, menu and system actions ---

	void RegisterHands(UPuppeteerHandsComponent* Hands);
	UPuppeteerHandsComponent* GetHands() const { return Hands.Get(); }

	/** True while the wrist menu binding is held (after its long press). */
	bool IsMenuHeld() const { return bMenuHeld; }

	/** The wrist menu claims these channels from profiles while it is open (e.g. R.Trigger to pick). */
	void SetMenuConsumedChannels(const TArray<FString>& Channels) { MenuConsumed = Channels; }

	/**
	 * Ease held face poses (Hold Pose mappings) back to rest over Time seconds: on every puppet, or only on those the
	 * Primary target reaches (the last-grabbed puppet, or all before any grab). Returns how many puppets were reset.
	 */
	int32 ResetPoses(bool bAllPuppets, float Time = 0.25f);

	/** True on the frame a profile tap of this channel lands (see UPuppetProfile::ResetPoseChannel). */
	bool WasTapped(const FPuppetInputFrame& Frame, const FString& Channel, int32 LayerIndex);

	/** Re-perform: while suspended, the system bindings don't recentre, record, open the menu or switch profiles. */
	void SetSystemBindingsSuspended(bool bSuspended) { bSystemSuspended = bSuspended; bMenuHeld = bMenuHeld && !bSuspended; }
	bool AreSystemBindingsSuspended() const { return bSystemSuspended; }

	/** Drop every overlay at once (re-perform starts from the base profile alone). */
	void ClearOverlays();

	/** True while a profile in the stack, at least half blended in, turns off the automatic blink / micro-saccades. */
	bool IsAutoBlinkSuppressed() const;
	bool AreSaccadesSuppressed() const;

	/** Record toggle: starts and stops a take (UPuppetTakeRecorder). */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Profiles")
	void ToggleRecord();
	bool IsRecording() const { return bRecording; }

	FOnPuppetStackChanged OnStackChanged;
	FOnPuppetRecordToggled OnRecordToggled;

	/** Counters for logs and tests. */
	int32 GetChordPushCount() const { return ChordPushes; }
	int32 GetRecenterCount() const { return Recenters; }
	int32 GetPoseResetCount() const { return PoseResets; }

private:
	void LoadProfiles();
	void UpdateChords(const FPuppetInputFrame& Frame, float DeltaTime);
	/** One chord's edge: push on hold, release on let go. Shared by base chords and the system's AutoOverlays. */
	void UpdateOneChord(const FPuppetInputFrame& Frame, const FPuppetChord& Chord, bool bAuto, bool& bWasHeld, bool bBlocked = false);
	void UpdateSystemBindings(const FPuppetInputFrame& Frame, float DeltaTime);
	bool IsSystemChannel(const FString& Channel) const;
	float RawScalar(const FPuppetInputFrame& Frame, const FString& Channel) const;
	bool IsTargeted(EPuppetTargetPuppet Target, const UPuppetComponent* Puppet) const;
	static FString Normalize(const FString& Channel);

	UPROPERTY(Transient)
	TObjectPtr<UPuppetSystemProfile> SystemProfile;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPuppetProfile>> AvailableProfilesStorage;
	TArray<UPuppetProfile*> AvailableProfiles;

	UPROPERTY(Transient)
	TArray<FPuppetStackLayer> Stack;

	TWeakObjectPtr<UPuppeteerHandsComponent> Hands;
	uint64 LastUpdateFrame = MAX_uint64;
	TArray<FString> MenuConsumed;

	/** Two channels pressed together (within a window), firing once per press. */
	struct FPairPress
	{
		bool bPrevA = false;
		bool bPrevB = false;
		float TimeA = -1.f;
		float TimeB = -1.f;
		bool bFired = false;
		/** True on the frame the pair fires. */
		bool Update(bool bA, bool bB, float Now, float Window);
		bool IsEngaged(bool bA, bool bB) const { return bFired || (bA && bB); }
	};

	/** One half of a system pair clicked on its own (the other never pressed, the pair never fired): a tap on release. */
	struct FSoloClick
	{
		bool bDown = false;
		bool bSpoiled = false;
	};
	FSoloClick SoloA, SoloB;
	TSet<FString> SoloTaps;           // normalized channels tapped this frame
	TMap<FString, bool> TapWasDown;   // rising-edge memory for ordinary tap channels
	int32 PoseResets = 0;

	// System bindings state.
	float MenuHeldTime = 0.f;
	bool bMenuHeld = false;
	FPairPress RecenterPair;
	FPairPress RecordPair;
	int32 Recenters = 0;
	bool bPrevNext = false;
	bool bPrevPrevious = false;
	float Clock = 0.f;
	bool bRecording = false;
	bool bSystemSuspended = false;
	int32 ChordPushes = 0;
	TArray<bool> ChordHeld;
	TArray<bool> AutoOverlayHeld;
};
