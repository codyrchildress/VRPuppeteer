#include "SPuppeteerPanel.h"

#include "PuppetChannels.h"
#include "SPuppetCharacterSetup.h"
#include "PuppetMappingPresets.h"
#include "PuppetProfileChecks.h"
#include "PuppetNamePickerCustomization.h"
#include "PuppetComponent.h"
#include "PuppetFaceCapture.h"
#include "PuppetInputComponent.h"
#include "PuppetProfile.h"
#include "PuppetProfileSubsystem.h"
#include "PuppeteerHandsComponent.h"
#include "PuppetTake.h"
#include "PuppetTakeBakeLibrary.h"
#include "PuppetTakeRecorder.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "Misc/MessageDialog.h"
#include "ObjectTools.h"
#include "LevelSequence.h"
#include "Subsystems/AssetEditorSubsystem.h"

#include "Editor.h"
#include "FileHelpers.h"
#include "IDetailsView.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "Styling/AppStyle.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "SocketSubsystem.h"
#include "IPAddress.h"
#include "Widgets/Input/SComboButton.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "ScopedTransaction.h"
#include "Widgets/Input/STextEntryPopup.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "VRPuppeteerPanel"

UWorld* SPuppeteerPanel::GetPuppetWorld()
{
	if (!GEditor)
	{
		return nullptr;
	}
	if (UWorld* Play = GEditor->PlayWorld)
	{
		return Play;
	}
	return GEditor->GetEditorWorldContext().World();
}

UPuppetProfileSubsystem* SPuppeteerPanel::GetProfiles() const
{
	return UPuppetProfileSubsystem::Get(GetPuppetWorld());
}

void SPuppeteerPanel::Construct(const FArguments& InArgs)
{
	FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
	FDetailsViewArgs Args;
	Args.bHideSelectionTip = true;
	Args.bAllowSearch = true;
	Args.NameAreaSettings = FDetailsViewArgs::ObjectsUseNameArea;
	Details = PropertyEditor.CreateDetailView(Args);

	auto Section = [](const FText& Title, const TSharedRef<SWidget>& Body)
	{
		return SNew(SExpandableArea)
			.AreaTitle(Title)
			.InitiallyCollapsed(false)
			.BodyContent()[SNew(SBox).Padding(FMargin(6, 4))[Body]];
	};

	ChildSlot
	[
		SNew(SSplitter)
		.Orientation(Orient_Horizontal)
		+ SSplitter::Slot()
		.Value(0.45f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(4)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(this, &SPuppeteerPanel::GetWorldText)
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton)
						.OnClicked(this, &SPuppeteerPanel::OnRecordClicked)
						.ToolTipText(LOCTEXT("RecordTip", "Start / stop a take (Play). The wrist menu's Record does the same. Takes are saved in /Game/PuppetTakes."))
						[
							SNew(STextBlock).Text(this, &SPuppeteerPanel::GetRecordText)
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Section(LOCTEXT("StackTitle", "Profile stack"),
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
						[
							SNew(STextBlock).Text(this, &SPuppeteerPanel::GetStackText).AutoWrapText(true)
						]
						+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("BaseLabel", "Base profile"))]
						+ SVerticalBox::Slot().AutoHeight()[SAssignNew(BaseButtons, SVerticalBox)]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Text(LOCTEXT("OverlayLabel", "Overlays (push / pop)"))]
						+ SVerticalBox::Slot().AutoHeight()[SAssignNew(OverlayButtons, SVerticalBox)])
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Section(LOCTEXT("SetupTitle", "Character setup"), SNew(SPuppetCharacterSetup))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Section(LOCTEXT("FaceTitle", "Face capture (iPhone)"),
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
						[
							SNew(STextBlock).Text(this, &SPuppeteerPanel::GetFaceText).AutoWrapText(true)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
							[
								SNew(SButton)
								.Text(LOCTEXT("FaceCalibrate", "Calibrate neutral"))
								.ToolTipText(LOCTEXT("FaceCalibrateTip", "Relax your face and look at the phone, then click: that face becomes zero for every puppet. Saved for next time. The wrist menu's Calibrate face does the same."))
								.OnClicked_Lambda([]() { UPuppetFaceCaptureLibrary::CalibrateFaceNeutral(); return FReply::Handled(); })
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
							[
								SNew(SButton)
								.Text(LOCTEXT("FaceClear", "Clear"))
								.ToolTipText(LOCTEXT("FaceClearTip", "Forget the neutral face (raw ARKit values)."))
								.OnClicked_Lambda([]() { UPuppetFaceCaptureLibrary::ClearFaceNeutral(); return FReply::Handled(); })
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(SCheckBox)
								.ToolTipText(LOCTEXT("FaceMirrorTip", "Off (default): your left eye drives the puppet's left eye. On: the puppet mirrors you, like a reflection."))
								.IsChecked_Lambda([]() { return UPuppetFaceCaptureLibrary::IsFaceMirrored() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
								.OnCheckStateChanged_Lambda([](ECheckBoxState State) { UPuppetFaceCaptureLibrary::SetFaceMirror(State == ECheckBoxState::Checked); })
								[
									SNew(STextBlock).Text(LOCTEXT("FaceMirror", "Mirror"))
								]
							]
						])
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Section(LOCTEXT("TakesTitle", "Takes"),
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
						[
							SNew(STextBlock).Text(this, &SPuppeteerPanel::GetTakesText).AutoWrapText(true)
						]
						+ SVerticalBox::Slot().AutoHeight()[SAssignNew(TakeRows, SVerticalBox)])
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Section(LOCTEXT("PuppetsTitle", "Puppets"),
						SNew(STextBlock).Text(this, &SPuppeteerPanel::GetPuppetsText).Font(FAppStyle::GetFontStyle("MonoFont")).AutoWrapText(true))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Section(LOCTEXT("MetersTitle", "Channels (live)"), SAssignNew(Meters, SVerticalBox))
				]
			]
		]
		+ SSplitter::Slot()
		.Value(0.55f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(4)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(LOCTEXT("EditLabel", "Mapping editor: edits apply live (in Play too). Pick a profile:"))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0, 0, 0)
				[
					SNew(SComboButton)
					.ToolTipText(LOCTEXT("PresetTip", "Add ready-made mappings (jaw, blinks, brows, eyes, arms...) to the profile being edited, then adjust them below"))
					.IsEnabled_Lambda([this]() { return EditedProfile.IsValid(); })
					.OnGetMenuContent(this, &SPuppeteerPanel::BuildPresetMenu)
					.ButtonContent()[SNew(STextBlock).Text(LOCTEXT("AddMapping", "Add mapping"))]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0, 0, 0)
				[
					SNew(SButton).Text(LOCTEXT("New", "New profile"))
					.ToolTipText(LOCTEXT("NewTip", "Make an empty profile (default grab settings, no mappings) in the profile folder and edit it here"))
					.OnClicked(this, &SPuppeteerPanel::OnNewClicked)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0, 0, 0)
				[
					SNew(SButton).Text(LOCTEXT("Duplicate", "Duplicate"))
					.ToolTipText(LOCTEXT("DuplicateTip", "Copy the profile being edited, to experiment without touching the original"))
					.IsEnabled_Lambda([this]() { return EditedProfile.IsValid(); })
					.OnClicked(this, &SPuppeteerPanel::OnDuplicateClicked)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0, 0, 0)
				[
					SNew(SButton).Text(LOCTEXT("Delete", "Delete"))
					.ToolTipText_Lambda([]()
					{
						return GEditor && GEditor->PlayWorld
							? LOCTEXT("DeleteInPlayTip", "Stop Play to delete a profile")
							: LOCTEXT("DeleteTip", "Delete the profile being edited (asks first; warns if something still uses it)");
					})
					.IsEnabled_Lambda([this]() { return EditedProfile.IsValid() && !(GEditor && GEditor->PlayWorld); })
					.OnClicked(this, &SPuppeteerPanel::OnDeleteClicked)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0, 0, 0)
				[
					SNew(SButton).Text(LOCTEXT("Save", "Save profile")).OnClicked(this, &SPuppeteerPanel::OnSaveClicked)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 0)[SAssignNew(EditButtons, SVerticalBox)]
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 4, 4, 0)
			[
				SNew(SExpandableArea)
				.AreaTitle(this, &SPuppeteerPanel::GetChecksTitle)
				.InitiallyCollapsed(false)
				.BodyContent()
				[
					SNew(SBox).MaxDesiredHeight(160.f).Padding(FMargin(6, 2))
					[
						SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(CheckRows, SVerticalBox)]
					]
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)[Details.ToSharedRef()]
		]
	];

	RebuildProfileButtons();
	RebuildChannelMeters();
	RebuildTakeRows();
	RegisterActiveTimer(0.25f, FWidgetActiveTimerDelegate::CreateSP(this, &SPuppeteerPanel::Refresh));
}

EActiveTimerReturnType SPuppeteerPanel::Refresh(double InCurrentTime, float InDeltaTime)
{
	// Rebuild the profile buttons when the world (Play started / stopped) or the profile list changes.
	UPuppetProfileSubsystem* Profiles = GetProfiles();
	const int32 Count = Profiles ? Profiles->GetAvailableProfiles().Num() : 0;
	if (BuiltForWorld.Get() != GetPuppetWorld() || Count != BuiltProfileCount)
	{
		RebuildProfileButtons();
	}
	RefreshChecks();
	if (CountTakes() != BuiltTakeCount)
	{
		RebuildTakeRows();
	}
	return EActiveTimerReturnType::Continue;
}

void SPuppeteerPanel::RebuildProfileButtons()
{
	BuiltForWorld = GetPuppetWorld();
	UPuppetProfileSubsystem* Profiles = GetProfiles();
	if (Profiles)
	{
		Profiles->GetBaseProfile(); // loads the profiles if nothing has yet
	}
	BuiltProfileCount = Profiles ? Profiles->GetAvailableProfiles().Num() : 0;
	BaseButtons->ClearChildren();
	OverlayButtons->ClearChildren();
	EditButtons->ClearChildren();
	if (!Profiles)
	{
		BaseButtons->AddSlot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("NoWorld", "No world"))];
		return;
	}
	TSharedRef<SHorizontalBox> EditRow = SNew(SHorizontalBox);
	EditButtons->AddSlot().AutoHeight()[EditRow];
	for (UPuppetProfile* Profile : Profiles->GetAvailableProfiles())
	{
		const TWeakObjectPtr<UPuppetProfile> Weak(Profile);
		const FText Name = Profile->GetDisplayNameOrAsset();
		if (!Profile->bOverlayOnly)
		{
			BaseButtons->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SButton)
				.ToolTipText(Profile->Description)
				.OnClicked_Lambda([this, Weak]()
				{
					if (UPuppetProfileSubsystem* P = GetProfiles(); P && Weak.IsValid())
					{
						P->SetBaseProfile(Weak.Get(), TEXT("desktop panel"));
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text_Lambda([this, Weak, Name]()
					{
						const UPuppetProfileSubsystem* P = GetProfiles();
						const bool bActive = P && Weak.IsValid() && P->GetBaseProfile() == Weak.Get();
						return FText::Format(LOCTEXT("BaseFmt", "{0}{1}"), bActive ? FText::FromString(TEXT("> ")) : FText::GetEmpty(), Name);
					})
				]
			];
		}
		else
		{
			OverlayButtons->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(Name)]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton).Text(LOCTEXT("Push", "Push")).OnClicked_Lambda([this, Weak]()
					{
						if (UPuppetProfileSubsystem* P = GetProfiles(); P && Weak.IsValid())
						{
							P->PushOverlay(Weak.Get());
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton).Text(LOCTEXT("Pop", "Pop")).OnClicked_Lambda([this, Weak]()
					{
						if (UPuppetProfileSubsystem* P = GetProfiles(); P && Weak.IsValid())
						{
							P->PopOverlay(Weak.Get());
						}
						return FReply::Handled();
					})
				]
			];
		}
		EditRow->AddSlot().AutoWidth().Padding(0, 0, 2, 0)
		[
			SNew(SButton).Text(Name).OnClicked_Lambda([this, Weak]()
			{
				SetEditedProfile(Weak.Get());
				return FReply::Handled();
			})
		];
	}
	if (!EditedProfile.IsValid())
	{
		SetEditedProfile(Profiles->GetBaseProfile());
	}
}

void SPuppeteerPanel::SetEditedProfile(UPuppetProfile* Profile)
{
	EditedProfile = Profile;
	Details->SetObject(Profile);
}

void SPuppeteerPanel::RebuildChannelMeters()
{
	Meters->ClearChildren();
	for (const FString& Channel : UPuppetChannelLibrary::GetAllChannelNames())
	{
		bool bOk = false;
		const FPuppetChannelId Id = UPuppetChannelLibrary::ParseChannel(Channel, bOk);
		if (!bOk || Id.GetType() == EPuppetChannelType::Transform)
		{
			continue; // poses don't make a meter
		}
		const bool bSigned = Channel.EndsWith(TEXT(".X")) || Channel.EndsWith(TEXT(".Y"));
		auto Read = [this, Id]()
		{
			const UPuppetInputComponent* In = UPuppetInputComponent::FindRunning(GetPuppetWorld());
			return In ? UPuppetChannelLibrary::ResolveChannel(In->GetCurrentFrame(), Id, FPuppetChannelContext()) : FPuppetChannelValue();
		};
		Meters->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.45f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(Channel)).Font(FAppStyle::GetFontStyle("SmallFont"))
			]
			+ SHorizontalBox::Slot().FillWidth(0.4f).VAlign(VAlign_Center)
			[
				SNew(SProgressBar).Percent_Lambda([Read, bSigned]() -> TOptional<float>
				{
					const FPuppetChannelValue V = Read();
					const float S = V.bValid ? V.Scalar : 0.f;
					return bSigned ? (S + 1.f) * 0.5f : FMath::Clamp(S, 0.f, 1.f);
				})
			]
			+ SHorizontalBox::Slot().FillWidth(0.15f).VAlign(VAlign_Center).Padding(4, 0, 0, 0)
			[
				SNew(STextBlock).Font(FAppStyle::GetFontStyle("SmallFont")).Text_Lambda([Read]()
				{
					const FPuppetChannelValue V = Read();
					return V.bValid ? FText::FromString(FString::Printf(TEXT("%+.2f"), V.Scalar)) : FText::FromString(TEXT("-"));
				})
			]
		];
	}
}

FText SPuppeteerPanel::GetWorldText() const
{
	const UWorld* World = GetPuppetWorld();
	const UPuppetInputComponent* In = UPuppetInputComponent::FindRunning(World);
	return FText::FromString(FString::Printf(TEXT("%s world%s"), GEditor && GEditor->PlayWorld ? TEXT("Play") : TEXT("Editor"),
		In ? *FString::Printf(TEXT(", input on %s (%s)"), *GetNameSafe(In->GetOwner()), *UEnum::GetDisplayValueAsText(In->GetActiveFrontEnd()).ToString()) : TEXT(", no puppeteer input running")));
}

FText SPuppeteerPanel::GetStackText() const
{
	const UPuppetProfileSubsystem* P = GetProfiles();
	return FText::FromString(P ? P->DescribeStack() : FString(TEXT("-")));
}

FText SPuppeteerPanel::GetFaceText() const
{
	// Where the Live Link Face app should send: this machine's address, port 11111 (the face source's default).
	FString Address = TEXT("this PC's IP address");
	if (ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM))
	{
		bool bCanBind = false;
		const TSharedRef<FInternetAddr> Local = Sockets->GetLocalHostAddr(*GLog, bCanBind);
		if (Local->IsValid())
		{
			Address = Local->ToString(false);
		}
	}
	return FText::FromString(FString::Printf(TEXT("%s\nLive Link Face app: Live Link (ARKit) mode, target %s, port 11111. The Face Capture overlay comes on by itself while the phone sees a face."),
		*UPuppetFaceCaptureLibrary::GetFaceCaptureStatus(), *Address));
}

FText SPuppeteerPanel::GetRecordText() const
{
	const UPuppetProfileSubsystem* P = GetProfiles();
	return P && P->IsRecording() ? LOCTEXT("Recording", "REC  (stop)") : LOCTEXT("NotRecording", "Record");
}

FReply SPuppeteerPanel::OnRecordClicked()
{
	if (UPuppetProfileSubsystem* P = GetProfiles())
	{
		P->ToggleRecord();
	}
	return FReply::Handled();
}

FReply SPuppeteerPanel::OnSaveClicked()
{
	if (UPuppetProfile* Profile = EditedProfile.Get())
	{
		FEditorFileUtils::PromptForCheckoutAndSave({ Profile->GetOutermost() }, false, false);
	}
	return FReply::Handled();
}

FReply SPuppeteerPanel::OnNewClicked()
{
	PromptForName(LOCTEXT("NewTitle", "New profile name"), TEXT("My profile"), [this](const FString& Name) { CreateProfile(Name, nullptr); });
	return FReply::Handled();
}

FReply SPuppeteerPanel::OnDuplicateClicked()
{
	if (UPuppetProfile* Source = EditedProfile.Get())
	{
		const TWeakObjectPtr<UPuppetProfile> Weak(Source);
		PromptForName(LOCTEXT("DuplicateTitle", "Name for the copy"), Source->GetDisplayNameOrAsset().ToString() + TEXT(" copy"),
			[this, Weak](const FString& Name) { if (Weak.IsValid()) { CreateProfile(Name, Weak.Get()); } });
	}
	return FReply::Handled();
}

FReply SPuppeteerPanel::OnDeleteClicked()
{
	UPuppetProfile* Profile = EditedProfile.Get();
	UPuppetProfileSubsystem* Profiles = GetProfiles();
	if (!Profile || !Profiles || (GEditor && GEditor->PlayWorld))
	{
		return FReply::Handled();
	}
	const FText Name = Profile->GetDisplayNameOrAsset();
	if (FMessageDialog::Open(EAppMsgType::YesNo, FText::Format(LOCTEXT("ConfirmDelete", "Delete the profile '{0}' ({1})?\n\nThe asset is removed from disk."),
		Name, FText::FromString(Profile->GetPathName()))) != EAppReturnType::Yes)
	{
		return FReply::Handled();
	}

	// Let go of it first, so nothing in memory holds it: the panel's details view, the profile list, and the stack
	// (another base profile takes over if it was the base; an overlay copy is popped).
	const TArray<UPuppetProfile*> Before = Profiles->GetAvailableProfiles();
	UPuppetProfile* const OldBase = Profiles->GetBaseProfile();
	TArray<UPuppetProfile*> After = Before;
	After.Remove(Profile);
	SetEditedProfile(nullptr);
	Profiles->SetAvailableProfiles(After);
	for (const FPuppetStackLayer& Layer : TArray<FPuppetStackLayer>(Profiles->GetStack()))
	{
		if (Layer.Profile == Profile && Layer.Profile != OldBase)
		{
			Profiles->PopOverlay(Profile, 0.f);
		}
	}
	if (OldBase == Profile)
	{
		const TArray<UPuppetProfile*> Bases = Profiles->GetBaseProfiles();
		UPuppetProfile* NewBase = Bases.Num() ? Bases[0] : nullptr;
		if (!NewBase)
		{
			// It was the last base profile: fall back to built-in defaults, as at start with an empty folder.
			NewBase = NewObject<UPuppetProfile>(Profiles, MakeUniqueObjectName(Profiles, UPuppetProfile::StaticClass(), TEXT("BuiltInDefaults")));
			NewBase->DisplayName = LOCTEXT("BuiltInDefaults", "Built-in defaults");
		}
		Profiles->SetBaseProfile(NewBase, TEXT("profile deleted"));
	}

	if (ObjectTools::DeleteObjects({ Profile }, false) == 0)
	{
		// Cancelled or refused (e.g. still referenced): put it back as it was.
		Profiles->SetAvailableProfiles(Before);
		if (OldBase == Profile)
		{
			Profiles->SetBaseProfile(Profile, TEXT("delete cancelled"));
		}
		RebuildProfileButtons();
		SetEditedProfile(Profile);
		return FReply::Handled();
	}

	RebuildProfileButtons();
	SetEditedProfile(Profiles->GetBaseProfile());
	FNotificationInfo Info(FText::Format(LOCTEXT("Deleted", "Profile '{0}' deleted"), Name));
	Info.ExpireDuration = 3.f;
	FSlateNotificationManager::Get().AddNotification(Info);
	return FReply::Handled();
}

void SPuppeteerPanel::RefreshChecks()
{
	const UPuppetProfile* Profile = EditedProfile.Get();
	const UPuppetProfileSubsystem* Profiles = GetProfiles();
	const TArray<FPuppetProfileIssue> Issues = Profile ? CheckPuppetProfile(*Profile, Profiles ? Profiles->GetSystemProfile() : nullptr) : TArray<FPuppetProfileIssue>();

	FString Key = GetPathNameSafe(Profile);
	for (const FPuppetProfileIssue& Issue : Issues)
	{
		Key += FString::Printf(TEXT("|%d%s"), (int32)Issue.Severity, *Issue.Text);
	}
	if (Key == BuiltChecksKey)
	{
		return;
	}
	BuiltChecksKey = Key;
	CheckCounts[0] = CheckCounts[1] = CheckCounts[2] = 0;
	CheckRows->ClearChildren();
	if (!Profile)
	{
		return;
	}
	if (Issues.Num() == 0)
	{
		CheckRows->AddSlot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("ChecksClean", "No conflicts: every channel and contract resolves, and nothing collides."))];
		return;
	}
	for (const FPuppetProfileIssue& Issue : Issues)
	{
		++CheckCounts[(int32)Issue.Severity];
		const FLinearColor Color = Issue.Severity == EPuppetIssueSeverity::Problem ? FLinearColor(1.f, 0.35f, 0.3f)
			: Issue.Severity == EPuppetIssueSeverity::Warning ? FLinearColor(1.f, 0.75f, 0.2f) : FLinearColor(0.6f, 0.6f, 0.6f);
		const FText SeverityTag = Issue.Severity == EPuppetIssueSeverity::Problem ? LOCTEXT("TagProblem", "Problem")
			: Issue.Severity == EPuppetIssueSeverity::Warning ? LOCTEXT("TagWarning", "Warning") : LOCTEXT("TagNote", "Note");
		CheckRows->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
			[
				SNew(SBox).MinDesiredWidth(56.f)[SNew(STextBlock).Text(SeverityTag).ColorAndOpacity(Color)]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(STextBlock).Text(FText::FromString(Issue.Text)).AutoWrapText(true)
			]
		];
	}
}

FText SPuppeteerPanel::GetChecksTitle() const
{
	if (!EditedProfile.IsValid())
	{
		return LOCTEXT("ChecksNone", "Checks");
	}
	if (CheckCounts[0] + CheckCounts[1] + CheckCounts[2] == 0)
	{
		return LOCTEXT("ChecksOk", "Checks: no conflicts");
	}
	TArray<FString> Parts;
	if (CheckCounts[0]) { Parts.Add(FString::Printf(TEXT("%d problem%s"), CheckCounts[0], CheckCounts[0] == 1 ? TEXT("") : TEXT("s"))); }
	if (CheckCounts[1]) { Parts.Add(FString::Printf(TEXT("%d warning%s"), CheckCounts[1], CheckCounts[1] == 1 ? TEXT("") : TEXT("s"))); }
	if (CheckCounts[2]) { Parts.Add(FString::Printf(TEXT("%d note%s"), CheckCounts[2], CheckCounts[2] == 1 ? TEXT("") : TEXT("s"))); }
	return FText::FromString(TEXT("Checks: ") + FString::Join(Parts, TEXT(", ")));
}

TSharedRef<SWidget> SPuppeteerPanel::BuildPresetMenu()
{
	FMenuBuilder Menu(true, nullptr);
	const TArray<FPuppetMappingPreset>& Presets = GetPuppetMappingPresets();
	FString Group;
	for (int32 i = 0; i < Presets.Num(); ++i)
	{
		const FPuppetMappingPreset& Preset = Presets[i];
		if (Preset.Group.ToString() != Group)
		{
			if (!Group.IsEmpty())
			{
				Menu.EndSection();
			}
			Group = Preset.Group.ToString();
			Menu.BeginSection(NAME_None, Preset.Group);
		}

		// Tooltip: what it does, what it adds, and which puppets in the project have those targets.
		TArray<FString> Lines;
		TArray<FString> Missing;
		for (const FPuppetMapping& M : Preset.Mappings)
		{
			const TArray<FString> Puppets = PuppetsWithContract(M.TargetControl);
			Lines.Add(FString::Printf(TEXT("  %s -> %s   (%s)"), *M.SourceA, *M.TargetControl.ToString(),
				Puppets.Num() ? *FString::Join(Puppets, TEXT(", ")) : TEXT("no puppet has this")));
			if (Puppets.Num() == 0)
			{
				Missing.AddUnique(M.TargetControl.ToString());
			}
		}
		const FText Tooltip = FText::FromString(Preset.Description.ToString() + TEXT("\n\nAdds:\n") + FString::Join(Lines, TEXT("\n")));
		const FText Label = Missing.Num()
			? FText::Format(LOCTEXT("PresetMissing", "{0}  (no puppet has {1})"), Preset.Name, FText::FromString(FString::Join(Missing, TEXT(", "))))
			: Preset.Name;
		Menu.AddMenuEntry(Label, Tooltip, FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SPuppeteerPanel::AddPreset, i)));
	}
	if (!Group.IsEmpty())
	{
		Menu.EndSection();
	}
	return Menu.MakeWidget();
}

void SPuppeteerPanel::AddPreset(int32 PresetIndex)
{
	UPuppetProfile* Profile = EditedProfile.Get();
	const TArray<FPuppetMappingPreset>& Presets = GetPuppetMappingPresets();
	if (!Profile || !Presets.IsValidIndex(PresetIndex))
	{
		return;
	}
	const FPuppetMappingPreset& Preset = Presets[PresetIndex];
	{
		const FScopedTransaction Transaction(FText::Format(LOCTEXT("AddPresetTx", "Add mapping preset: {0}"), Preset.Name));
		Profile->Modify();
		Profile->Mappings.Append(Preset.Mappings);
		FProperty* Prop = FindFProperty<FProperty>(UPuppetProfile::StaticClass(), GET_MEMBER_NAME_CHECKED(UPuppetProfile, Mappings));
		FPropertyChangedEvent Event(Prop, EPropertyChangeType::ArrayAdd);
		Profile->PostEditChangeProperty(Event);
	}
	Details->ForceRefresh();

	FNotificationInfo Info(FText::Format(LOCTEXT("PresetAdded", "Added {0} mapping(s): {1}. Save profile to keep them."),
		FText::AsNumber(Preset.Mappings.Num()), Preset.Name));
	Info.ExpireDuration = 4.f;
	FSlateNotificationManager::Get().AddNotification(Info);
}

void SPuppeteerPanel::PromptForName(const FText& Title, const FString& Default, TFunction<void(const FString&)> OnName)
{
	TSharedRef<STextEntryPopup> Popup = SNew(STextEntryPopup)
		.Label(Title)
		.DefaultText(FText::FromString(Default))
		.SelectAllTextWhenFocused(true)
		.OnTextCommitted_Lambda([this, OnName](const FText& Text, ETextCommit::Type Commit)
		{
			if (TSharedPtr<IMenu> Menu = NamePopup.Pin())
			{
				Menu->Dismiss();
			}
			const FString Name = Text.ToString().TrimStartAndEnd();
			if (Commit == ETextCommit::OnEnter && !Name.IsEmpty())
			{
				OnName(Name);
			}
		});
	NamePopup = FSlateApplication::Get().PushMenu(AsShared(), FWidgetPath(), Popup, FSlateApplication::Get().GetCursorPos(),
		FPopupTransitionEffect(FPopupTransitionEffect::TypeInPopup));
}

void SPuppeteerPanel::CreateProfile(const FString& DisplayName, UPuppetProfile* Source)
{
	UPuppetProfileSubsystem* Profiles = GetProfiles();
	const UPuppetSystemProfile* System = Profiles ? Profiles->GetSystemProfile() : nullptr;
	const FString Folder = System && !System->ProfileFolder.IsEmpty() ? System->ProfileFolder : FString(TEXT("/VRPuppeteer/Profiles"));

	// Asset name from the display name: DA_Profile_<Words>, made unique in the folder.
	FString Words;
	for (const TCHAR C : DisplayName)
	{
		Words.AppendChar(FChar::IsAlnum(C) ? C : TEXT('_'));
	}
	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
	FString PackageName, AssetName;
	AssetTools.CreateUniqueAssetName(Folder / (TEXT("DA_Profile_") + Words), FString(), PackageName, AssetName);

	UPuppetProfile* Profile = Source
		? Cast<UPuppetProfile>(AssetTools.DuplicateAsset(AssetName, Folder, Source))
		: Cast<UPuppetProfile>(AssetTools.CreateAsset(AssetName, Folder, UPuppetProfile::StaticClass(), nullptr));
	if (!Profile)
	{
		FNotificationInfo Info(FText::Format(LOCTEXT("CreateFailed", "Could not create a profile in {0}"), FText::FromString(Folder)));
		Info.ExpireDuration = 5.f;
		FSlateNotificationManager::Get().AddNotification(Info);
		return;
	}
	Profile->Modify();
	Profile->DisplayName = FText::FromString(DisplayName);
	if (!Source)
	{
		Profile->Description = LOCTEXT("NewDescription", "A new profile: add mappings to drive puppet contracts.");
	}
	FEditorFileUtils::PromptForCheckoutAndSave({ Profile->GetOutermost() }, false, false);

	// List it in every subsystem that has already loaded its profiles (the editor world, and the Play world if playing).
	auto AddTo = [Profile](UPuppetProfileSubsystem* Subsystem)
	{
		if (!Subsystem || Subsystem->GetAvailableProfiles().Contains(Profile))
		{
			return;
		}
		TArray<UPuppetProfile*> List = Subsystem->GetAvailableProfiles();
		List.Add(Profile);
		List.Sort([](const UPuppetProfile& A, const UPuppetProfile& B) { return A.GetName() < B.GetName(); });
		Subsystem->SetAvailableProfiles(List);
	};
	AddTo(Profiles);
	if (GEditor)
	{
		AddTo(UPuppetProfileSubsystem::Get(GEditor->GetEditorWorldContext().World()));
	}
	RebuildProfileButtons();
	SetEditedProfile(Profile);

	FNotificationInfo Info(FText::Format(LOCTEXT("Created", "Profile '{0}' created ({1})"), FText::FromString(DisplayName), FText::FromString(AssetName)));
	Info.ExpireDuration = 3.f;
	FSlateNotificationManager::Get().AddNotification(Info);
}

FText SPuppeteerPanel::GetPuppetsText() const
{
	const UWorld* World = GetPuppetWorld();
	const UPuppetProfileSubsystem* P = GetProfiles();
	const UPuppeteerHandsComponent* Hands = P ? P->GetHands() : nullptr;
	FString Out;
	for (TObjectIterator<UPuppetComponent> It; It; ++It)
	{
		const UPuppetComponent* Puppet = *It;
		if (!Puppet || Puppet->GetWorld() != World || Puppet->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) || !Puppet->GetOwner())
		{
			continue;
		}
		FString Owner;
		if (Hands)
		{
			if (Hands->GetOwnedPuppet(0) == Puppet) { Owner += TEXT(" [owned L]"); }
			if (Hands->GetOwnedPuppet(1) == Puppet) { Owner += TEXT(" [owned R]"); }
			if (Hands->GetLastOwnedPuppet() == Puppet) { Owner += TEXT(" [primary]"); }
			for (int32 H = 0; H < 2; ++H)
			{
				UPuppetComponent* Locked = nullptr;
				FName Contract;
				if (Hands->GetLock(H, Locked, Contract) && Locked == Puppet)
				{
					Owner += H == 0 ? TEXT(" [locked L]") : TEXT(" [locked R]");
				}
			}
		}
		if (Puppet->IsFaceLive() || Puppet->GetFaceLiveWeight() > 0.f)
		{
			Owner += Puppet->IsFaceLive() ? TEXT(" [face LIVE]") : TEXT(" [face -> held]");
		}
		else if (Puppet->GetHeldPoseCount() > 0)
		{
			Owner += FString::Printf(TEXT(" [face held: %d]"), Puppet->GetHeldPoseCount());
		}
		Out += FString::Printf(TEXT("%s%s: %s, %s, Airborne %.2f\n"), *Puppet->GetOwner()->GetActorNameOrLabel(), *Owner,
			*UEnum::GetDisplayValueAsText(Puppet->GetCarryState()).ToString(), *UEnum::GetDisplayValueAsText(Puppet->GetGroundState()).ToString(), Puppet->GetAirborne());
		TArray<FString> Values;
		for (const TPair<FName, float>& V : Puppet->GetLastFrame().Floats)
		{
			Values.Add(FString::Printf(TEXT("%s %.2f"), *V.Key.ToString(), V.Value));
		}
		Values.Sort();
		if (Values.Num())
		{
			Out += TEXT("   ") + FString::Join(Values, TEXT(", ")) + TEXT("\n");
		}
	}
	return FText::FromString(Out.IsEmpty() ? FString(TEXT("No puppets in this world")) : Out);
}

int32 SPuppeteerPanel::CountTakes() const
{
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	TArray<FAssetData> Assets;
	Registry.GetAssetsByPath(FName(UPuppetTakeRecorder::TakeFolder), Assets);
	return Assets.FilterByPredicate([](const FAssetData& A) { return A.AssetClassPath == UPuppetTakeAsset::StaticClass()->GetClassPathName(); }).Num();
}

void SPuppeteerPanel::RebuildTakeRows()
{
	BuiltTakeCount = CountTakes();
	TakeRows->ClearChildren();
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	TArray<FAssetData> Assets;
	Registry.GetAssetsByPath(FName(UPuppetTakeRecorder::TakeFolder), Assets);
	TArray<UPuppetTakeAsset*> Takes;
	for (const FAssetData& Asset : Assets)
	{
		if (Asset.AssetClassPath == UPuppetTakeAsset::StaticClass()->GetClassPathName())
		{
			if (UPuppetTakeAsset* Take = Cast<UPuppetTakeAsset>(Asset.GetAsset()))
			{
				Takes.Add(Take);
			}
		}
	}
	Takes.Sort([](const UPuppetTakeAsset& A, const UPuppetTakeAsset& B) { return A.RecordedAt > B.RecordedAt; });
	if (Takes.Num() == 0)
	{
		TakeRows->AddSlot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("NoTakes", "No takes yet: press Record in Play (or the wrist menu's Record)."))];
		return;
	}
	for (UPuppetTakeAsset* Take : Takes)
	{
		TWeakObjectPtr<UPuppetTakeAsset> Weak = Take;
		const FText Label = FText::FromString(FString::Printf(TEXT("%s  %.1f s, %d puppets%s"), *Take->TakeName, Take->Duration, Take->Puppets.Num(),
			Take->SourceTake.IsEmpty() ? TEXT("") : *FString::Printf(TEXT("  (re-performed %s with %s)"), *Take->SourceTake, *Take->ReperformProfile)));
		TakeRows->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(Label)]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(LOCTEXT("Bake", "Bake"))
				.ToolTipText(LOCTEXT("BakeTip", "Bake to a Level Sequence next to the take (<take>_Seq): spawnable puppets with their rig keyed, root, squash and floating legs. Stop Play first."))
				.IsEnabled_Lambda([]() { return GEditor && !GEditor->PlayWorld; })
				.OnClicked_Lambda([this, Weak]()
				{
					FString Report;
					ULevelSequence* Sequence = Weak.IsValid() ? UPuppetTakeBakeLibrary::BakeTake(Weak.Get(), Report) : nullptr;
					LastTakeAction = Sequence ? FString::Printf(TEXT("Baked: %s"), *Report) : FString::Printf(TEXT("Bake failed: %s"), *Report);
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(LOCTEXT("Reperform", "Re-perform"))
				.ToolTipText(LOCTEXT("ReperformTip", "In Play: run this take's input back through the current base profile and record a new take. Pick the base profile first."))
				.IsEnabled_Lambda([]() { return GEditor && GEditor->PlayWorld; })
				.OnClicked_Lambda([this, Weak]()
				{
					UPuppetTakeRecorder* Recorder = UPuppetTakeRecorder::Get(GEditor ? GEditor->PlayWorld.Get() : nullptr);
					UPuppetProfileSubsystem* Profiles = GetProfiles();
					const bool bOk = Recorder && Weak.IsValid() && Recorder->StartReperform(Weak.Get(), Profiles ? Profiles->GetBaseProfile() : nullptr);
					LastTakeAction = bOk ? FString::Printf(TEXT("Re-performing %s ..."), *Weak->TakeName) : FString(TEXT("Re-perform failed (see the log)"));
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(LOCTEXT("OpenSeq", "Open"))
				.ToolTipText(LOCTEXT("OpenSeqTip", "Open the baked Level Sequence"))
				.IsEnabled_Lambda([Weak]() { return Weak.IsValid() && UPuppetTakeBakeLibrary::FindBakedSequence(Weak.Get()) != nullptr; })
				.OnClicked_Lambda([Weak]()
				{
					if (ULevelSequence* Sequence = Weak.IsValid() ? UPuppetTakeBakeLibrary::FindBakedSequence(Weak.Get()) : nullptr)
					{
						GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Sequence);
					}
					return FReply::Handled();
				})
			]
		];
	}
}

FText SPuppeteerPanel::GetTakesText() const
{
	UWorld* World = GetPuppetWorld();
	const UPuppetTakeRecorder* Recorder = UPuppetTakeRecorder::Get(World);
	const UPuppetInputComponent* In = UPuppetInputComponent::FindRunning(World);
	FString Out;
	if (In && In->IsReplaying())
	{
		Out += FString::Printf(TEXT("REPLAY %s  %.0f%%\n"), *In->GetReplayTakeName(), In->GetReplayProgress() * 100.f);
	}
	if (Recorder && Recorder->IsRecording())
	{
		Out += FString::Printf(TEXT("REC %s\n"), *Recorder->GetTakeName());
	}
	Out += LastTakeAction.IsEmpty() ? FString(TEXT("Record in Play; Bake after Play stops; Re-perform in Play with the base profile you want.")) : LastTakeAction;
	return FText::FromString(Out);
}

#undef LOCTEXT_NAMESPACE
