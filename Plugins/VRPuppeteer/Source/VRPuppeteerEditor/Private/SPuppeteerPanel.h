// VRPuppeteer — the desktop panel. A dockable editor tab (Tools > VR Puppeteer) over the profile
// subsystem of the world being puppeteered (the Play world while playing, else the editor world):
//   - base profile picker, overlay push/pop, the stack, and the record toggle;
//   - takes: every take in /Game/PuppetTakes with Bake, Re-perform (in Play, through the current base profile)
//     and Open sequence;
//   - face capture: the iPhone's status, Calibrate neutral / Clear, and the Mirror switch;
//   - character setup (SPuppetCharacterSetup): make, check and try out a puppet;
//   - the puppets with their ground state, owner and live contract values;
//   - live channel meters;
//   - a mapping editor: the chosen profile in a details view. Edits apply at once, in Play too (profiles are read every
//     frame); Save writes the asset. New and Duplicate make a profile asset in the profile folder and open it here; Delete removes the edited one (outside Play).
//     A Checks list under the buttons flags channel conflicts and settings that can't work in the edited profile.
//     Add mapping appends a ready-made preset (PuppetMappingPresets) to the edited profile.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class IDetailsView;
class UPuppetProfile;
class UPuppetProfileSubsystem;
class SVerticalBox;

class SPuppeteerPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPuppeteerPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** The world being puppeteered: the Play world while playing, else the editor world. */
	static UWorld* GetPuppetWorld();

private:
	UPuppetProfileSubsystem* GetProfiles() const;
	EActiveTimerReturnType Refresh(double InCurrentTime, float InDeltaTime);
	void RebuildProfileButtons();
	void RebuildChannelMeters();
	void SetEditedProfile(UPuppetProfile* Profile);

	FText GetWorldText() const;
	FText GetStackText() const;
	FText GetPuppetsText() const;
	FText GetRecordText() const;
	/** Face capture: the phone's status, calibration and where to point the Live Link Face app. */
	FText GetFaceText() const;
	FReply OnRecordClicked();
	FReply OnSaveClicked();
	FReply OnNewClicked();
	FReply OnDuplicateClicked();
	FReply OnDeleteClicked();
	/** The "Add mapping" menu: presets grouped by face / body area, each noting which puppets have its targets. */
	TSharedRef<SWidget> BuildPresetMenu();
	void AddPreset(int32 PresetIndex);
	/** Re-run the profile checks (PuppetProfileChecks) on the edited profile and rebuild the list if anything changed. */
	void RefreshChecks();
	FText GetChecksTitle() const;
	/** Ask for a profile name in a popup under the cursor; OnName gets it once committed with Enter. */
	void PromptForName(const FText& Title, const FString& Default, TFunction<void(const FString&)> OnName);
	/** Make a profile asset in the profile folder (a copy of Source, or a fresh one), save it, list it and edit it. */
	void CreateProfile(const FString& DisplayName, UPuppetProfile* Source);
	void RebuildTakeRows();
	int32 CountTakes() const;
	FText GetTakesText() const;

	TSharedPtr<SVerticalBox> BaseButtons;
	TSharedPtr<SVerticalBox> OverlayButtons;
	TSharedPtr<SVerticalBox> EditButtons;
	TSharedPtr<SVerticalBox> Meters;
	TSharedPtr<IDetailsView> Details;
	TWeakObjectPtr<UPuppetProfile> EditedProfile;
	TWeakObjectPtr<UWorld> BuiltForWorld;
	int32 BuiltProfileCount = -1;
	TSharedPtr<SVerticalBox> TakeRows;
	int32 BuiltTakeCount = -1;
	FString LastTakeAction;
	TWeakPtr<class IMenu> NamePopup;
	TSharedPtr<SVerticalBox> CheckRows;
	FString BuiltChecksKey;
	int32 CheckCounts[3] = { 0, 0, 0 };
};
