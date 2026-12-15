#include "SPuppetCharacterSetup.h"

#include "PuppetActor.h"
#include "PuppetComponent.h"
#include "PuppetDefinition.h"

#include "AssetRegistry/AssetData.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/PlatformApplicationMisc.h"
#include "LevelEditorViewport.h"
#include "PropertyCustomizationHelpers.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "VRPuppeteerCharacterSetup"

namespace
{
	/** A spot on the ground in front of the level camera. */
	FVector SpotInView(const UWorld* World)
	{
		const FLevelEditorViewportClient* Client = GCurrentLevelEditingViewportClient;
		if (!Client || !World)
		{
			return FVector::ZeroVector;
		}
		const FVector Ahead = Client->GetViewLocation() + Client->GetViewRotation().Vector() * 250.f;
		FHitResult Hit;
		return World->LineTraceSingleByChannel(Hit, Ahead + FVector(0, 0, 200), Ahead - FVector(0, 0, 2000), ECC_Visibility) ? Hit.ImpactPoint : FVector(Ahead.X, Ahead.Y, 0.f);
	}
}

void SPuppetCharacterSetup::Construct(const FArguments& InArgs)
{
	auto Row = [](const FText& Label, const TSharedRef<SWidget>& Body)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(110.f)[SNew(STextBlock).Text(Label)]]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Body];
	};

	bProjectReady = UPuppetCharacterSetupLibrary::IsProjectSetUp();
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 6)
		[
			SNew(SHorizontalBox)
			.Visibility_Lambda([this]() { return bProjectReady ? EVisibility::Collapsed : EVisibility::Visible; })
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FAppStyle::GetSlateColor("Colors.Warning"))
				.Text(LOCTEXT("ProjectNotReady", "This project doesn't list the plugin's input mapping context yet, so VR won't see the controllers' buttons."))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)
			[
				SNew(SButton).Text(LOCTEXT("SetUpProject", "Set up project"))
				.ToolTipText(LOCTEXT("SetUpProjectTip", "Adds IMC_Puppeteer to Project Settings > Enhanced Input > Default Mapping Contexts (Config/DefaultInput.ini). Restart the editor afterwards."))
				.OnClicked(this, &SPuppetCharacterSetup::OnSetUpProjectClicked)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
		[
			Row(LOCTEXT("Name", "Name"), SAssignNew(NameBox, SEditableTextBox).HintText(LOCTEXT("NameHint", "e.g. Robin")))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
		[
			Row(LOCTEXT("Mesh", "Skeletal mesh"), SNew(SObjectPropertyEntryBox)
				.AllowedClass(USkeletalMesh::StaticClass())
				.ObjectPath_Lambda([this]() { return Mesh.IsValid() ? Mesh->GetPathName() : FString(); })
				.OnObjectChanged_Lambda([this](const FAssetData& Asset) { Mesh = Cast<USkeletalMesh>(Asset.GetAsset()); }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
		[
			Row(LOCTEXT("Rig", "Control Rig"), SNew(SObjectPropertyEntryBox)
				.AllowedClass(UObject::StaticClass())
				.OnShouldFilterAsset_Lambda([](const FAssetData& Asset)
				{
					const FName Class = Asset.AssetClassPath.GetAssetName();
					return Class != TEXT("ControlRigBlueprint") && Class != TEXT("ControlRigRuntimeAsset"); // true hides it
				})
				.ObjectPath_Lambda([this]() { return Rig.IsValid() ? Rig->GetPathName() : FString(); })
				.OnObjectChanged_Lambda([this](const FAssetData& Asset) { Rig = Asset.GetAsset(); }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
		[
			Row(LOCTEXT("Folder", "Save in"), SAssignNew(FolderBox, SEditableTextBox).Text(FText::FromString(TEXT("/Game/Puppets"))))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
		[
			SNew(SButton).HAlign(HAlign_Center)
			.Text(LOCTEXT("Starter", "No rig yet? Make a starter rig"))
			.ToolTipText(LOCTEXT("StarterTip", "Builds CR_<Name>, a small Control Rig on the mesh's own bones: head, jaw, eyes, arms, and blendshapes for blinks, brows and a smile, whichever the mesh has."))
			.IsEnabled_Lambda([this]() { return Mesh.IsValid() && !Rig.IsValid() && GEditor && !GEditor->PlayWorld; })
			.OnClicked(this, &SPuppetCharacterSetup::OnStarterRigClicked)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
		[
			SNew(SButton).HAlign(HAlign_Center)
			.Text(LOCTEXT("Create", "Create puppet"))
			.ToolTipText(LOCTEXT("CreateTip", "Makes DA_<Name>, places the puppet in front of the level camera, and guesses its bindings from the rig's control names. Save both when you're happy."))
			.IsEnabled_Lambda([]() { return GEditor && !GEditor->PlayWorld; })
			.OnClicked(this, &SPuppetCharacterSetup::OnCreateClicked)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 2)
		[
			SNew(STextBlock).Text(this, &SPuppetCharacterSetup::GetPuppetText).AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
			[
				SNew(SButton).Text(LOCTEXT("Check", "Check"))
				.ToolTipText(LOCTEXT("CheckTip", "List what's wrong or missing on this puppet. Changes nothing."))
				.IsEnabled_Lambda([this]() { return GetPuppet() != nullptr; })
				.OnClicked(this, &SPuppetCharacterSetup::OnCheckClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
			[
				SNew(SButton).Text(LOCTEXT("Guess", "Guess bindings"))
				.ToolTipText(LOCTEXT("GuessTip", "Replace this puppet's bindings and grab points with a fresh guess from its rig. Undo brings the old ones back."))
				.IsEnabled_Lambda([this]() { return GetPuppet() && GEditor && !GEditor->PlayWorld; })
				.OnClicked(this, &SPuppetCharacterSetup::OnGuessClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
			[
				SNew(SButton).Text(LOCTEXT("List", "Copy control names"))
				.ToolTipText(LOCTEXT("ListTip", "Copy every control on this puppet's rig, with its type, to the clipboard. These are the names a binding's Rig Control takes."))
				.IsEnabled_Lambda([this]() { return GetPuppet() != nullptr; })
				.OnClicked(this, &SPuppetCharacterSetup::OnListClicked)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
		[
			SNew(SBox).MaxDesiredHeight(220.f)
			[
				SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(ResultRows, SVerticalBox)]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(LOCTEXT("Try", "Try it: drag a slider and watch the puppet")).AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(LOCTEXT("Reset", "Reset"))
				.ToolTipText(LOCTEXT("ResetTip", "Put every slider back to rest and hand the puppet back to the controllers."))
				.OnClicked(this, &SPuppetCharacterSetup::OnResetClicked)
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[SAssignNew(SliderRows, SVerticalBox)]
	];
	RegisterActiveTimer(0.25f, FWidgetActiveTimerDelegate::CreateSP(this, &SPuppetCharacterSetup::Refresh));
}

SPuppetCharacterSetup::~SPuppetCharacterSetup()
{
	StopTesting();
}

APuppetActor* SPuppetCharacterSetup::GetPuppet() const
{
	if (GEditor && !GEditor->PlayWorld)
	{
		for (FSelectionIterator It(GEditor->GetSelectedActorIterator()); It; ++It)
		{
			if (APuppetActor* Actor = Cast<APuppetActor>(*It))
			{
				return Actor;
			}
		}
	}
	return Working.Get();
}

FText SPuppetCharacterSetup::GetPuppetText() const
{
	const APuppetActor* Puppet = GetPuppet();
	return Puppet ? FText::Format(LOCTEXT("Selected", "Puppet: {0}"), FText::FromString(Puppet->GetActorNameOrLabel()))
		: LOCTEXT("NoneSelected", "Select a puppet in the level to check it or try its bindings.");
}

EActiveTimerReturnType SPuppetCharacterSetup::Refresh(double InCurrentTime, float InDeltaTime)
{
	APuppetActor* Puppet = GetPuppet();
	if (Puppet != Working.Get())
	{
		StopTesting();
		Working = Puppet;
		ResultRows->ClearChildren();
	}
	RebuildSliders();
	return EActiveTimerReturnType::Continue;
}

void SPuppetCharacterSetup::StopTesting()
{
	if (APuppetActor* Puppet = Working.Get())
	{
		if (Puppet->GetPuppet())
		{
			Puppet->GetPuppet()->ClearTestValues();
		}
	}
}

FReply SPuppetCharacterSetup::OnResetClicked()
{
	StopTesting();
	return FReply::Handled();
}

FReply SPuppetCharacterSetup::OnSetUpProjectClicked()
{
	bProjectReady = UPuppetCharacterSetupLibrary::SetUpProject();
	FPuppetSetupResult Done;
	Done.Severity = bProjectReady ? EPuppetSetupSeverity::Good : EPuppetSetupSeverity::Problem;
	Done.Text = bProjectReady ? TEXT("Project set up. Restart the editor once before using VR.") : TEXT("Config/DefaultInput.ini couldn't be written. Check that it isn't read-only.");
	ShowResults({ Done });
	return FReply::Handled();
}

FReply SPuppetCharacterSetup::OnStarterRigClicked()
{
	StopTesting();
	TArray<FPuppetSetupResult> Results;
	if (UObject* NewRig = UPuppetCharacterSetupLibrary::MakeStarterRig(NameBox->GetText().ToString(), Mesh.Get(), FolderBox->GetText().ToString(), Results))
	{
		Rig = NewRig;
		FPuppetSetupResult Next;
		Next.Severity = EPuppetSetupSeverity::Good;
		Next.Text = TEXT("Starter rig ready. Now press Create puppet.");
		Results.Insert(Next, 0);
	}
	ShowResults(Results);
	return FReply::Handled();
}

FReply SPuppetCharacterSetup::OnCreateClicked()
{
	StopTesting();
	const FScopedTransaction Transaction(LOCTEXT("CreateTx", "Create puppet"));
	TArray<FPuppetSetupResult> Results;
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	APuppetActor* Puppet = UPuppetCharacterSetupLibrary::CreatePuppet(NameBox->GetText().ToString(), Mesh.Get(), Rig.Get(), FolderBox->GetText().ToString(), SpotInView(World), Results);
	if (Puppet)
	{
		Working = Puppet;
		GEditor->SelectNone(false, true);
		GEditor->SelectActor(Puppet, true, true);
	}
	ShowResults(Results);
	return FReply::Handled();
}

FReply SPuppetCharacterSetup::OnCheckClicked()
{
	ShowResults(UPuppetCharacterSetupLibrary::CheckPuppet(GetPuppet()));
	return FReply::Handled();
}

FReply SPuppetCharacterSetup::OnGuessClicked()
{
	StopTesting();
	const FScopedTransaction Transaction(LOCTEXT("GuessTx", "Guess puppet bindings"));
	TArray<FPuppetSetupResult> Results;
	UPuppetCharacterSetupLibrary::GuessDefinition(GetPuppet(), Results);
	ShowResults(Results);
	return FReply::Handled();
}

FReply SPuppetCharacterSetup::OnListClicked()
{
	const TArray<FString> Names = UPuppetCharacterSetupLibrary::ListRigControls(GetPuppet());
	FPlatformApplicationMisc::ClipboardCopy(*FString::Join(Names, LINE_TERMINATOR));
	FPuppetSetupResult Copied;
	Copied.Severity = Names.Num() ? EPuppetSetupSeverity::Good : EPuppetSetupSeverity::Problem;
	Copied.Text = Names.Num() ? FString::Printf(TEXT("%d control names copied. Paste them into any text editor."), Names.Num()) : FString(TEXT("The rig has no controls, or failed to start."));
	ShowResults({ Copied });
	return FReply::Handled();
}

void SPuppetCharacterSetup::ShowResults(const TArray<FPuppetSetupResult>& Results)
{
	ResultRows->ClearChildren();
	for (const FPuppetSetupResult& R : Results)
	{
		FText Label;
		FSlateColor Color = FSlateColor::UseForeground();
		switch (R.Severity)
		{
		case EPuppetSetupSeverity::Problem: Label = LOCTEXT("TagProblem", "Problem"); Color = FAppStyle::GetSlateColor("Colors.Error"); break;
		case EPuppetSetupSeverity::Warning: Label = LOCTEXT("TagWarning", "Warning"); Color = FAppStyle::GetSlateColor("Colors.Warning"); break;
		case EPuppetSetupSeverity::Good: Label = LOCTEXT("TagGood", "OK"); Color = FAppStyle::GetSlateColor("Colors.AccentGreen"); break;
		default: Label = LOCTEXT("TagNote", "Note"); break;
		}
		ResultRows->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).MinDesiredWidth(60.f)[SNew(STextBlock).Text(Label).ColorAndOpacity(Color)]]
			+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(FText::FromString(R.Text)).AutoWrapText(true)]
		];
	}
}

void SPuppetCharacterSetup::RebuildSliders()
{
	const APuppetActor* Puppet = GetPuppet();
	const UPuppetDefinition* Definition = Puppet && Puppet->GetPuppet() ? Puppet->GetPuppet()->Definition.Get() : nullptr;
	// Each float contract once, with its range.
	TArray<FName> Order;
	TMap<FName, FVector2f> Ranges;
	if (Definition)
	{
		for (const FPuppetControlBinding& B : Definition->Controls)
		{
			if (B.ValueKind == EPuppetRigValueKind::Transform || B.ContractName.IsNone())
			{
				continue;
			}
			if (FVector2f* Range = Ranges.Find(B.ContractName))
			{
				*Range = FVector2f(FMath::Min(Range->X, B.ContractMin), FMath::Max(Range->Y, B.ContractMax));
			}
			else
			{
				Order.Add(B.ContractName);
				Ranges.Add(B.ContractName, FVector2f(B.ContractMin, B.ContractMax));
			}
		}
	}
	FString Key = Puppet ? Puppet->GetPathName() : FString();
	for (const FName Contract : Order)
	{
		Key += FString::Printf(TEXT("|%s %g %g"), *Contract.ToString(), Ranges[Contract].X, Ranges[Contract].Y);
	}
	if (Key == BuiltSlidersKey)
	{
		return;
	}
	BuiltSlidersKey = Key;
	SliderRows->ClearChildren();
	const TWeakObjectPtr<UPuppetComponent> Weak = Puppet ? Puppet->GetPuppet() : nullptr;
	for (const FName Contract : Order)
	{
		const FVector2f Range = Ranges[Contract];
		SliderRows->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(130.f)[SNew(STextBlock).Text(FText::FromName(Contract))]]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SSlider).MinValue(Range.X).MaxValue(Range.Y)
				.Value_Lambda([Weak, Contract]() { return Weak.IsValid() ? Weak->GetTestValue(Contract) : 0.f; })
				.OnValueChanged_Lambda([Weak, Contract](float Value)
				{
					if (Weak.IsValid())
					{
						Weak->SetTestValue(Contract, Value);
						GEditor->RedrawLevelEditingViewports();
					}
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)
			[
				SNew(SBox).WidthOverride(40.f)
				[
					SNew(STextBlock).Text_Lambda([Weak, Contract]() { return FText::FromString(FString::Printf(TEXT("%.2f"), Weak.IsValid() ? Weak->GetTestValue(Contract) : 0.f)); })
				]
			]
		];
	}
}

#undef LOCTEXT_NAMESPACE
