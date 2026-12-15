// VRPuppeteer — records takes. The system record toggle (wrist menu Record, the panel, or a bound record pair)
// starts and stops a take; while recording, every input frame and every puppet's resolved frame is kept, and on stop
// the take is saved as /Game/PuppetTakes/<TakeName> (in the editor). Re-perform records into a new take the same way.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PuppetTakeRecorder.generated.h"

class UPuppetComponent;
class UPuppetInputComponent;
class UPuppetTakeAsset;
class UPuppetProfile;
struct FPuppetControlFrame;
struct FPuppetInputFrame;

UCLASS()
class VRPUPPETEERRUNTIME_API UPuppetTakeRecorder : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Folder takes (and their baked sequences) are saved in. */
	static const TCHAR* TakeFolder;

	static UPuppetTakeRecorder* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Start a take (Name empty = Take_<date>_<time>). Returns false if one is already running. */
	bool StartTake(const FString& Name = FString());

	/** Stop the take and save it (editor). Returns the take, or null if none was running. */
	UPuppetTakeAsset* StopTake();

	bool IsRecording() const { return Take != nullptr; }
	FString GetTakeName() const;
	/** Save takes as assets when they stop (default). Tests turn it off so nothing lands in /Game. */
	void SetSaveTakes(bool bSave) { bSaveTakes = bSave; }

	/** The last take stopped this session. */
	UPuppetTakeAsset* GetLastTake() const { return LastTake; }

	/** Called by the input component after it produced each frame (with its stage and view for that frame). */
	void RecordInput(UPuppetInputComponent* Input, const FPuppetInputFrame& Frame);

	/** Called by each puppet at the end of its tick while recording. */
	void RecordPuppet(UPuppetComponent* Puppet, const FPuppetControlFrame& Frame);

	/**
	 * Re-perform (Play only): run Source's raw input back through the profile and puppet layers with Base as the
	 * base profile, and record the result as a new take (<Source>_re_<Base>). Puppets go back to where the take started,
	 * the hands let go, overlays are cleared and the system bindings are suspended until the replay ends.
	 */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Takes")
	bool StartReperform(UPuppetTakeAsset* Source, UPuppetProfile* Base);

	/** Re-perform marks the next take as made from another (set before StartTake). */
	void SetNextTakeSource(const FString& SourceTake, const FString& ProfileName) { NextSource = SourceTake; NextProfile = ProfileName; }

private:
	void HandleRecordToggled(bool bRecording);
	void HandleReplayFinished();
	double Now() const;
	bool SaveTake(UPuppetTakeAsset* Asset) const;

	UPROPERTY(Transient)
	TObjectPtr<UPuppetTakeAsset> Take;

	UPROPERTY(Transient)
	TObjectPtr<UPuppetTakeAsset> LastTake;

	FDelegateHandle ToggleHandle;
	TMap<TWeakObjectPtr<UPuppetComponent>, int32> TrackIndex;
	double StartTime = 0.0;
	FString LastStack;
	FString NextSource, NextProfile;
	bool bShuttingDown = false;
	bool bSaveTakes = true;
	FString PendingTakeName;
	FDelegateHandle ReplayHandle;
	TWeakObjectPtr<UPuppetInputComponent> ReplayInput;
};
