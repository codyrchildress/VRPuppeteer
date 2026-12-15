// VRPuppeteer — the panel's Character setup section: make a puppet from a mesh and a Control Rig, check it, look up its
// rig's control names, and try each binding with a slider in the level, without a headset or Play.

#pragma once

#include "CoreMinimal.h"
#include "PuppetCharacterSetupLibrary.h"
#include "Widgets/SCompoundWidget.h"

class APuppetActor;
class SEditableTextBox;
class SVerticalBox;
class USkeletalMesh;

class SPuppetCharacterSetup : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPuppetCharacterSetup) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SPuppetCharacterSetup() override;

private:
	/** The puppet actor selected in the level, else the one last worked on here. */
	APuppetActor* GetPuppet() const;
	EActiveTimerReturnType Refresh(double InCurrentTime, float InDeltaTime);
	FReply OnSetUpProjectClicked();
	FReply OnStarterRigClicked();
	FReply OnCreateClicked();
	FReply OnCheckClicked();
	FReply OnGuessClicked();
	FReply OnListClicked();
	FReply OnResetClicked();
	void ShowResults(const TArray<FPuppetSetupResult>& Results);
	void RebuildSliders();
	void StopTesting();
	FText GetPuppetText() const;

	TWeakObjectPtr<USkeletalMesh> Mesh;
	TWeakObjectPtr<UObject> Rig;
	TWeakObjectPtr<APuppetActor> Working;
	TSharedPtr<SEditableTextBox> NameBox;
	TSharedPtr<SEditableTextBox> FolderBox;
	TSharedPtr<SVerticalBox> ResultRows;
	TSharedPtr<SVerticalBox> SliderRows;
	FString BuiltSlidersKey;
	/** The project lists the plugin's input mapping context. */
	bool bProjectReady = true;
};
