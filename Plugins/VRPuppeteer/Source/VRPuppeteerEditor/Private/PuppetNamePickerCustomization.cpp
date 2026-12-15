#include "PuppetNamePickerCustomization.h"

#include "PuppetChannels.h"
#include "PuppetDefinition.h"
#include "PuppetInputComponent.h"
#include "SPuppeteerPanel.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "VRPuppeteerNamePicker"

const FName FPuppetNamePickerCustomization::ChannelMeta(TEXT("PuppetChannel"));
const FName FPuppetNamePickerCustomization::ContractMeta(TEXT("PuppetContract"));

namespace PuppetNamePicker
{
	const FName StrPropertyName(TEXT("StrProperty"));
	const FName NamePropertyName(TEXT("NameProperty"));

	TSharedPtr<IPropertyTypeIdentifier> GChannelIdentifier;
	TSharedPtr<IPropertyTypeIdentifier> GContractIdentifier;

	const UPuppetInputComponent* GetInput()
	{
		return UPuppetInputComponent::FindRunning(SPuppeteerPanel::GetPuppetWorld());
	}

	/** Which channel types a property accepts, from its PuppetChannel metadata value. */
	bool AcceptsType(const FString& Filter, EPuppetChannelType Type)
	{
		if (Filter.Equals(TEXT("Button"), ESearchCase::IgnoreCase))
		{
			return Type == EPuppetChannelType::Scalar;
		}
		if (Filter.Equals(TEXT("Stick"), ESearchCase::IgnoreCase))
		{
			return Type == EPuppetChannelType::Vector2;
		}
		return true;
	}

	/** The kind group a channel's field belongs to in the dropdown ("Trigger & grip", "Thumbstick", ...). */
	FText GroupOf(const FString& Field)
	{
		if (Field.StartsWith(TEXT("Trigger")) || Field.StartsWith(TEXT("Grip"))) { return LOCTEXT("GTrigger", "Trigger & grip"); }
		if (Field.StartsWith(TEXT("Thumbstick"))) { return LOCTEXT("GStick", "Thumbstick"); }
		if (Field.StartsWith(TEXT("Trackpad"))) { return LOCTEXT("GPad", "Trackpad"); }
		if (Field.StartsWith(TEXT("Curl"))) { return LOCTEXT("GCurl", "Finger curls"); }
		if (Field == TEXT("A") || Field == TEXT("B") || Field.StartsWith(TEXT("A.")) || Field.StartsWith(TEXT("B."))) { return LOCTEXT("GButtons", "Buttons"); }
		return LOCTEXT("GMotion", "Pose & motion");
	}

	FString LiveValueText(const FString& Channel)
	{
		const UPuppetInputComponent* In = GetInput();
		if (!In)
		{
			return FString();
		}
		bool bOk = false;
		const FPuppetChannelId Id = UPuppetChannelLibrary::ParseChannel(Channel, bOk);
		if (!bOk)
		{
			return FString();
		}
		const FPuppetChannelValue V = UPuppetChannelLibrary::ResolveChannel(In->GetCurrentFrame(), Id, FPuppetChannelContext());
		if (!V.bValid)
		{
			return TEXT("  -");
		}
		switch (V.Type)
		{
		case EPuppetChannelType::Vector2:   return FString::Printf(TEXT("  %+.2f, %+.2f"), V.Vector2.X, V.Vector2.Y);
		case EPuppetChannelType::Transform: return TEXT("  tracked");
		default:                            return FString::Printf(TEXT("  %+.2f"), V.Scalar);
		}
	}

	/** One contract offered by the picker. */
	struct FContractInfo
	{
		FName Name;
		bool bTransform = false;
		TArray<FString> Puppets;
	};

	/** Contracts the puppet component itself produces that a mapping can drive. */
	const TArray<FName>& BuiltInContracts()
	{
		static const TArray<FName> Names = { PuppetContracts::EyeLookX, PuppetContracts::EyeLookY, PuppetContracts::EyeOffsetX,
			PuppetContracts::EyeOffsetY, PuppetContracts::BlinkL, PuppetContracts::BlinkR, PuppetContracts::Squash,
			PuppetContracts::HeadYaw, PuppetContracts::HeadPitch, PuppetContracts::HeadRoll };
		return Names;
	}

	/** Every puppet definition in the project: puppet name -> its contracts. Cached for a couple of seconds. */
	const TMap<FString, TArray<FContractInfo>>& GatherContracts()
	{
		static TMap<FString, TArray<FContractInfo>> Cache;
		static double CachedAt = -100.0;
		const double Now = FPlatformTime::Seconds();
		if (Now - CachedAt < 2.0)
		{
			return Cache;
		}
		CachedAt = Now;
		Cache.Reset();

		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		TArray<FAssetData> Assets;
		Registry.GetAssetsByClass(UPuppetDefinition::StaticClass()->GetClassPathName(), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			const UPuppetDefinition* Def = Cast<UPuppetDefinition>(Asset.GetAsset());
			if (!Def)
			{
				continue;
			}
			const FString Puppet = Def->PuppetName.IsNone() ? Asset.AssetName.ToString() : Def->PuppetName.ToString();
			TArray<FContractInfo>& List = Cache.FindOrAdd(Puppet);
			auto Add = [&List](FName Name, bool bTransform)
			{
				if (Name.IsNone() || List.ContainsByPredicate([Name](const FContractInfo& C) { return C.Name == Name; }))
				{
					return;
				}
				FContractInfo& C = List.AddDefaulted_GetRef();
				C.Name = Name;
				C.bTransform = bTransform;
			};
			for (const FPuppetControlBinding& Binding : Def->Controls)
			{
				Add(Binding.ContractName, Binding.ValueKind == EPuppetRigValueKind::Transform);
			}
			for (const FPuppetGrabPointSpec& Point : Def->GrabPoints)
			{
				Add(Point.Contract, true);
			}
			List.Sort([](const FContractInfo& A, const FContractInfo& B) { return A.Name.LexicalLess(B.Name); });
		}
		Cache.KeySort(TLess<FString>());
		return Cache;
	}

	/** Empty when Name is fine, else why it isn't. */
	FText ValidateChannel(const FString& Name, const FString& Filter)
	{
		if (Name.IsEmpty())
		{
			return FText::GetEmpty();
		}
		bool bOk = false;
		const FPuppetChannelId Id = UPuppetChannelLibrary::ParseChannel(Name, bOk);
		if (!bOk)
		{
			return FText::Format(LOCTEXT("BadChannel", "'{0}' is not a channel. Pick one from the dropdown, or use Custom.<Name> for a device channel."), FText::FromString(Name));
		}
		if (!AcceptsType(Filter, Id.GetType()))
		{
			return Filter.Equals(TEXT("Stick"), ESearchCase::IgnoreCase)
				? LOCTEXT("WantStick", "This setting needs a 2D channel such as L.Thumbstick or R.Trackpad.")
				: LOCTEXT("WantScalar", "This setting needs a single-value channel such as R.Trigger or L.B.");
		}
		return FText::GetEmpty();
	}

	FText ValidateContract(const FString& Name)
	{
		if (Name.IsEmpty() || Name == TEXT("None"))
		{
			return FText::GetEmpty();
		}
		const FName AsName(*Name);
		if (BuiltInContracts().Contains(AsName))
		{
			return FText::GetEmpty();
		}
		for (const TPair<FString, TArray<FContractInfo>>& Pair : GatherContracts())
		{
			if (Pair.Value.ContainsByPredicate([AsName](const FContractInfo& C) { return C.Name == AsName; }))
			{
				return FText::GetEmpty();
			}
		}
		return FText::Format(LOCTEXT("BadContract", "No puppet definition binds a contract named '{0}'. It will do nothing until one does."), FText::FromString(Name));
	}

	/** Scalar channels Detect watches: inputs a person presses or moves on purpose (no poses, speeds or tracking flags). */
	TArray<FString> DetectCandidates(const UPuppetInputComponent& In)
	{
		TArray<FString> Out;
		for (const FString& Channel : UPuppetChannelLibrary::GetAllChannelNames())
		{
			bool bOk = false;
			const FPuppetChannelId Id = UPuppetChannelLibrary::ParseChannel(Channel, bOk);
			if (!bOk || Id.GetType() != EPuppetChannelType::Scalar)
			{
				continue;
			}
			switch (Id.Field)
			{
			case EPuppetChannelField::Tracked:
			case EPuppetChannelField::Speed:
			case EPuppetChannelField::CurlValid:
			case EPuppetChannelField::Distance:
				continue;
			default:
				Out.Add(Channel);
			}
		}
		for (const TPair<FName, float>& Custom : In.GetCurrentFrame().Custom)
		{
			Out.Add(TEXT("Custom.") + Custom.Key.ToString());
		}
		return Out;
	}

	/** Lower wins: deliberate analog inputs and buttons, then clicks and curls (which ride along with a squeeze), then touches. */
	int32 DetectRank(const FString& Channel)
	{
		if (Channel.Contains(TEXT(".Touch"))) { return 2; }
		if (Channel.Contains(TEXT(".Click")) || Channel.Contains(TEXT(".Curl."))) { return 1; }
		return 0;
	}
}

using namespace PuppetNamePicker;

FText ValidatePuppetChannel(const FString& Name, const FString& Filter) { return ValidateChannel(Name, Filter); }
FText ValidatePuppetContract(const FString& Name) { return ValidateContract(Name); }

TOptional<bool> IsTransformContract(FName Contract)
{
	if (BuiltInContracts().Contains(Contract))
	{
		return false;
	}
	TOptional<bool> Out;
	for (const TPair<FString, TArray<FContractInfo>>& Pair : GatherContracts())
	{
		for (const FContractInfo& C : Pair.Value)
		{
			if (C.Name == Contract)
			{
				Out = Out.Get(false) || C.bTransform;
			}
		}
	}
	return Out;
}

TArray<FString> PuppetsWithContract(FName Contract)
{
	if (BuiltInContracts().Contains(Contract))
	{
		return { TEXT("every puppet") };
	}
	TArray<FString> Out;
	for (const TPair<FString, TArray<FContractInfo>>& Pair : GatherContracts())
	{
		if (Pair.Value.ContainsByPredicate([Contract](const FContractInfo& C) { return C.Name == Contract; }))
		{
			Out.Add(Pair.Key);
		}
	}
	return Out;
}

/** The value widget: text box, dropdown and (channels) Detect. */
class SPuppetNameField : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPuppetNameField) {}
		SLATE_ARGUMENT(bool, bContract)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, TSharedRef<IPropertyHandle> InHandle)
	{
		Handle = InHandle;
		bContract = InArgs._bContract;
		Filter = bContract ? FString() : InHandle->GetMetaData(FPuppetNamePickerCustomization::ChannelMeta);

		TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SEditableTextBox)
				.Font(IDetailLayoutBuilder::GetDetailFont())
				.Text(this, &SPuppetNameField::GetValueText)
				.ToolTipText(this, &SPuppetNameField::GetValueTooltip)
				.ForegroundColor(this, &SPuppetNameField::GetValueColor)
				.SelectAllTextWhenFocused(true)
				.OnTextCommitted(this, &SPuppetNameField::OnTextCommitted)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2, 0, 0, 0)
			[
				SNew(SComboButton)
				.HasDownArrow(true)
				.ContentPadding(FMargin(2, 0))
				.ToolTipText(bContract ? LOCTEXT("PickContractTip", "Pick a contract from the project's puppets")
				                       : LOCTEXT("PickChannelTip", "Pick a channel (live values shown while input is running)"))
				.OnGetMenuContent(this, &SPuppetNameField::BuildMenu)
			];

		if (!bContract)
		{
			Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(2, 0, 0, 0)
			[
				SNew(SButton)
				.ContentPadding(FMargin(4, 0))
				.OnClicked(this, &SPuppetNameField::OnDetectClicked)
				.IsEnabled_Lambda([]() { return GetInput() != nullptr; })
				.ToolTipText(this, &SPuppetNameField::GetDetectTooltip)
				[
					SNew(STextBlock).Font(IDetailLayoutBuilder::GetDetailFont()).Text(this, &SPuppetNameField::GetDetectText)
				]
			];
		}
		ChildSlot[Box];
	}

private:
	TSharedPtr<IPropertyHandle> Handle;
	bool bContract = false;
	FString Filter;

	// Detect state
	bool bDetecting = false;
	double DetectStart = 0.0;
	double FirstHitAt = 0.0;
	TMap<FString, float> Baseline;
	TMap<FString, float> MaxDelta;
	TSharedPtr<FActiveTimerHandle> DetectTimer;

	static constexpr double DetectTimeout = 6.0;
	static constexpr double DetectSettle = 0.35; // keep watching briefly after the first hit, so a full press wins over its touch
	static constexpr float DetectThreshold = 0.5f;

	bool HasHandle() const { return Handle.IsValid() && Handle->IsValidHandle(); }

	FString GetValue() const
	{
		FString Value;
		if (HasHandle() && Handle->GetValueAsFormattedString(Value) == FPropertyAccess::Success)
		{
			return Value == TEXT("None") && bContract ? FString() : Value;
		}
		return FString();
	}

	bool IsMultiple() const
	{
		FString Value;
		return HasHandle() && Handle->GetValueAsFormattedString(Value) == FPropertyAccess::MultipleValues;
	}

	void SetValue(const FString& Value)
	{
		if (HasHandle())
		{
			Handle->SetValueFromFormattedString(Value);
		}
	}

	FText Problem() const
	{
		const FString Value = GetValue();
		return bContract ? ValidateContract(Value) : ValidateChannel(Value, Filter);
	}

	FText GetValueText() const
	{
		return IsMultiple() ? LOCTEXT("Multiple", "Multiple Values") : FText::FromString(GetValue());
	}

	FText GetValueTooltip() const
	{
		const FText P = Problem();
		if (!P.IsEmpty())
		{
			return P;
		}
		return HasHandle() ? Handle->GetToolTipText() : FText::GetEmpty();
	}

	FSlateColor GetValueColor() const
	{
		return Problem().IsEmpty() ? FSlateColor::UseForeground() : FSlateColor(FLinearColor(1.f, 0.3f, 0.25f));
	}

	void OnTextCommitted(const FText& Text, ETextCommit::Type)
	{
		FString Value = Text.ToString().TrimStartAndEnd();
		if (!bContract && !Value.IsEmpty())
		{
			// Store the canonical spelling ("r.trigger" -> "R.Trigger"); custom channels stay as typed.
			bool bOk = false;
			const FPuppetChannelId Id = UPuppetChannelLibrary::ParseChannel(Value, bOk);
			if (bOk && Id.Scope != EPuppetChannelScope::Custom)
			{
				Value = Id.ToString();
			}
		}
		if (Value != GetValue())
		{
			SetValue(Value);
		}
	}

	// --- dropdown ---------------------------------------------------------------------------------------------------

	void AddPick(FMenuBuilder& Menu, const FString& Value, const FText& Tooltip, bool bLive)
	{
		TWeakPtr<SPuppetNameField> Weak = SharedThis(this);
		const FString Current = GetValue();
		Menu.AddMenuEntry(
			bLive ? TAttribute<FText>::CreateLambda([Value]() { return FText::FromString(Value + LiveValueText(Value)); })
			      : TAttribute<FText>(FText::FromString(Value)),
			Tooltip,
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateLambda([Weak, Value]() { if (TSharedPtr<SPuppetNameField> P = Weak.Pin()) { P->SetValue(Value); } }),
				FCanExecuteAction(),
				FIsActionChecked::CreateLambda([Current, Value]() { return Current.Equals(Value, ESearchCase::IgnoreCase); })),
			NAME_None,
			EUserInterfaceActionType::RadioButton);
	}

	void FillScope(FMenuBuilder& Menu, const FString& Prefix)
	{
		// Group the scope's channels by kind, keeping registry order within each group.
		TArray<FText> Groups;
		TMap<FString, TArray<FString>> ByGroup;
		for (const FString& Channel : UPuppetChannelLibrary::GetAllChannelNames())
		{
			if (!Channel.StartsWith(Prefix + TEXT(".")))
			{
				continue;
			}
			bool bOk = false;
			const FPuppetChannelId Id = UPuppetChannelLibrary::ParseChannel(Channel, bOk);
			if (!bOk || !AcceptsType(Filter, Id.GetType()))
			{
				continue;
			}
			const FText Group = GroupOf(Channel.RightChop(Prefix.Len() + 1));
			if (!ByGroup.Contains(Group.ToString()))
			{
				Groups.Add(Group);
			}
			ByGroup.FindOrAdd(Group.ToString()).Add(Channel);
		}
		for (const FText& Group : Groups)
		{
			Menu.BeginSection(NAME_None, Group);
			for (const FString& Channel : ByGroup[Group.ToString()])
			{
				AddPick(Menu, Channel, FText::GetEmpty(), true);
			}
			Menu.EndSection();
		}
	}

	TSharedRef<SWidget> BuildMenu()
	{
		FMenuBuilder Menu(true, nullptr);
		if (bContract)
		{
			BuildContractMenu(Menu);
		}
		else
		{
			BuildChannelMenu(Menu);
		}
		return Menu.MakeWidget();
	}

	void BuildChannelMenu(FMenuBuilder& Menu)
	{
		const UPuppetInputComponent* In = GetInput();
		Menu.BeginSection(NAME_None, In ? LOCTEXT("ChannelsLive", "Channels (live values)")
		                                : LOCTEXT("ChannelsIdle", "Channels (start Play or monitor mode to see live values)"));
		AddPick(Menu, FString(), LOCTEXT("NoneTip", "Unbound"), false);
		struct FScope { const TCHAR* Prefix; FText Label; };
		const FScope Scopes[] = {
			{ TEXT("R"), LOCTEXT("Right", "Right controller (R.)") },
			{ TEXT("L"), LOCTEXT("Left", "Left controller (L.)") },
			{ TEXT("Head"), LOCTEXT("Head", "Headset (Head.)") },
			{ TEXT("Hands"), LOCTEXT("Hands", "Both hands (Hands.)") },
		};
		for (const FScope& Scope : Scopes)
		{
			bool bAny = false;
			for (const FString& Channel : UPuppetChannelLibrary::GetAllChannelNames())
			{
				bool bOk = false;
				const FPuppetChannelId Id = UPuppetChannelLibrary::ParseChannel(Channel, bOk);
				bAny |= bOk && Channel.StartsWith(FString(Scope.Prefix) + TEXT(".")) && AcceptsType(Filter, Id.GetType());
			}
			if (!bAny)
			{
				continue;
			}
			const FString Prefix = Scope.Prefix;
			TWeakPtr<SPuppetNameField> Weak = SharedThis(this);
			Menu.AddSubMenu(Scope.Label, FText::GetEmpty(), FNewMenuDelegate::CreateLambda([Weak, Prefix](FMenuBuilder& Sub)
			{
				if (TSharedPtr<SPuppetNameField> P = Weak.Pin())
				{
					P->FillScope(Sub, Prefix);
				}
			}));
		}
		Menu.EndSection();

		if (AcceptsType(Filter, EPuppetChannelType::Scalar))
		{
			Menu.BeginSection(NAME_None, LOCTEXT("CustomSection", "Custom device channels (Custom.)"));
			bool bAny = false;
			if (In)
			{
				TArray<FName> Keys;
				In->GetCurrentFrame().Custom.GetKeys(Keys);
				Keys.Sort(FNameLexicalLess());
				for (const FName& Key : Keys)
				{
					AddPick(Menu, TEXT("Custom.") + Key.ToString(), LOCTEXT("CustomTip", "Sent by a device or Live Link source right now"), true);
					bAny = true;
				}
			}
			if (!bAny)
			{
				Menu.AddMenuEntry(LOCTEXT("NoCustom", "None live: type Custom.<Name> in the box"), FText::GetEmpty(), FSlateIcon(),
					FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([]() { return false; })));
			}
			Menu.EndSection();
		}
	}

	void BuildContractMenu(FMenuBuilder& Menu)
	{
		const TMap<FString, TArray<FContractInfo>>& Puppets = GatherContracts();
		if (Puppets.Num() == 0)
		{
			Menu.BeginSection(NAME_None, LOCTEXT("NoPuppets", "No puppet definitions found"));
			Menu.EndSection();
		}
		for (const TPair<FString, TArray<FContractInfo>>& Pair : Puppets)
		{
			Menu.BeginSection(NAME_None, FText::Format(LOCTEXT("PuppetSection", "{0}"), FText::FromString(Pair.Key)));
			for (const FContractInfo& C : Pair.Value)
			{
				AddPick(Menu, C.Name.ToString(), C.bTransform
					? LOCTEXT("TransformTip", "Transform contract: use a pose source such as R.Pose")
					: LOCTEXT("FloatTip", "Float contract"), false);
			}
			Menu.EndSection();
		}
		Menu.BeginSection(NAME_None, LOCTEXT("BuiltIn", "Every puppet (eyes, blinks, squash)"));
		for (const FName& Name : BuiltInContracts())
		{
			AddPick(Menu, Name.ToString(), LOCTEXT("BuiltInTip", "Handled by the puppet component itself"), false);
		}
		Menu.EndSection();
	}

	// --- Detect -----------------------------------------------------------------------------------------------------

	FText GetDetectText() const
	{
		if (!bDetecting)
		{
			return LOCTEXT("Detect", "Detect");
		}
		return FText::Format(LOCTEXT("Detecting", "Press now… {0}"), FText::AsNumber(FMath::CeilToInt(DetectTimeout - (FPlatformTime::Seconds() - DetectStart))));
	}

	FText GetDetectTooltip() const
	{
		return GetInput()
			? LOCTEXT("DetectTip", "Click, then press or move the control you want (a trigger, button, stick, finger). The channel that moved is filled in. Click again to cancel.")
			: LOCTEXT("DetectOffTip", "Needs puppeteer input running: start Play, or monitor mode.");
	}

	float ReadScalar(const UPuppetInputComponent& In, const FString& Channel) const
	{
		return UPuppetChannelLibrary::ResolveChannelScalarByName(In.GetCurrentFrame(), Channel);
	}

	FReply OnDetectClicked()
	{
		if (bDetecting)
		{
			StopDetect();
			return FReply::Handled();
		}
		const UPuppetInputComponent* In = GetInput();
		if (!In)
		{
			return FReply::Handled();
		}
		Baseline.Reset();
		MaxDelta.Reset();
		for (const FString& Channel : DetectCandidates(*In))
		{
			Baseline.Add(Channel, ReadScalar(*In, Channel));
		}
		bDetecting = true;
		DetectStart = FPlatformTime::Seconds();
		FirstHitAt = 0.0;
		DetectTimer = RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SPuppetNameField::TickDetect));
		return FReply::Handled();
	}

	void StopDetect()
	{
		bDetecting = false;
		if (DetectTimer.IsValid())
		{
			UnRegisterActiveTimer(DetectTimer.ToSharedRef());
			DetectTimer.Reset();
		}
	}

	EActiveTimerReturnType TickDetect(double CurrentTime, float DeltaTime)
	{
		const UPuppetInputComponent* In = GetInput();
		const double Now = FPlatformTime::Seconds();
		if (!In || Now - DetectStart > DetectTimeout)
		{
			bDetecting = false;
			DetectTimer.Reset();
			Notify(LOCTEXT("DetectNone", "Detect: nothing moved. Try again and press the control fully."), false);
			return EActiveTimerReturnType::Stop;
		}
		for (const TPair<FString, float>& Base : Baseline)
		{
			const float Delta = FMath::Abs(ReadScalar(*In, Base.Key) - Base.Value);
			float& Max = MaxDelta.FindOrAdd(Base.Key);
			Max = FMath::Max(Max, Delta);
			if (Delta >= DetectThreshold && FirstHitAt == 0.0)
			{
				FirstHitAt = Now;
			}
		}
		if (FirstHitAt == 0.0 || Now - FirstHitAt < DetectSettle)
		{
			return EActiveTimerReturnType::Continue;
		}

		// Pick the best hit; mention the runners-up so a wrong guess is easy to fix from the dropdown.
		TArray<FString> Hits;
		for (const TPair<FString, float>& Pair : MaxDelta)
		{
			if (Pair.Value >= DetectThreshold)
			{
				Hits.Add(Pair.Key);
			}
		}
		Hits.Sort([this](const FString& A, const FString& B)
		{
			const int32 RA = DetectRank(A), RB = DetectRank(B);
			return RA != RB ? RA < RB : MaxDelta[A] > MaxDelta[B];
		});
		FString Pick = Hits[0];
		if (Filter.Equals(TEXT("Stick"), ESearchCase::IgnoreCase))
		{
			// A 2D setting takes the stick or trackpad the axis belongs to.
			for (const FString& Hit : Hits)
			{
				if (Hit.EndsWith(TEXT(".X")) || Hit.EndsWith(TEXT(".Y")))
				{
					Pick = Hit.LeftChop(2);
					break;
				}
			}
		}
		bDetecting = false;
		DetectTimer.Reset();
		const FText Problem = ValidateChannel(Pick, Filter);
		if (!Problem.IsEmpty())
		{
			Notify(FText::Format(LOCTEXT("DetectWrongType", "Detect: {0} moved, but {1}"), FText::FromString(Pick), Problem), false);
			return EActiveTimerReturnType::Stop;
		}
		SetValue(Pick);
		Hits.Remove(Pick);
		Hits.SetNum(FMath::Min(Hits.Num(), 3));
		Notify(Hits.Num()
			? FText::Format(LOCTEXT("DetectDoneAlso", "Detect: set to {0} (also moved: {1})"), FText::FromString(Pick), FText::FromString(FString::Join(Hits, TEXT(", "))))
			: FText::Format(LOCTEXT("DetectDone", "Detect: set to {0}"), FText::FromString(Pick)), true);
		return EActiveTimerReturnType::Stop;
	}

	static void Notify(const FText& Text, bool bSuccess)
	{
		FNotificationInfo Info(Text);
		Info.ExpireDuration = bSuccess ? 3.f : 5.f;
		Info.bUseSuccessFailIcons = true;
		TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info);
		if (Item.IsValid())
		{
			Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
		}
	}
};

void FPuppetNamePickerCustomization::CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils)
{
	HeaderRow
		.NameContent()[PropertyHandle->CreatePropertyNameWidget()]
		.ValueContent()
		.MinDesiredWidth(bContract ? 220.f : 280.f)
		.MaxDesiredWidth(600.f)
		[
			SNew(SPuppetNameField, PropertyHandle).bContract(bContract)
		];
}

void FPuppetNamePickerCustomization::Register()
{
	FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	GChannelIdentifier = MakeShared<FPuppetMetaTypeIdentifier>(ChannelMeta);
	GContractIdentifier = MakeShared<FPuppetMetaTypeIdentifier>(ContractMeta);
	for (const FName Type : { StrPropertyName, NamePropertyName })
	{
		PropertyEditor.RegisterCustomPropertyTypeLayout(Type, FOnGetPropertyTypeCustomizationInstance::CreateStatic(&MakeChannelPicker), GChannelIdentifier);
		PropertyEditor.RegisterCustomPropertyTypeLayout(Type, FOnGetPropertyTypeCustomizationInstance::CreateStatic(&MakeContractPicker), GContractIdentifier);
	}
	PropertyEditor.NotifyCustomizationModuleChanged();
}

void FPuppetNamePickerCustomization::Unregister()
{
	if (FPropertyEditorModule* PropertyEditor = FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
	{
		for (const FName Type : { StrPropertyName, NamePropertyName })
		{
			PropertyEditor->UnregisterCustomPropertyTypeLayout(Type, GChannelIdentifier);
			PropertyEditor->UnregisterCustomPropertyTypeLayout(Type, GContractIdentifier);
		}
	}
	GChannelIdentifier.Reset();
	GContractIdentifier.Reset();
}

#undef LOCTEXT_NAMESPACE
