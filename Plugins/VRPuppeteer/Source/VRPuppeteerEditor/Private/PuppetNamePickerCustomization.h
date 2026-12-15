// VRPuppeteer — pickers for channel and contract names in the details view.
// Any FString / FName property tagged meta = (PuppetChannel) or meta = (PuppetContract) gets a text box (typing still
// works, e.g. Custom.Foo) with a dropdown beside it, and channels also get a Detect button: press or move a control and
// the channel that moved is filled in. PuppetChannel = "Button" offers scalar channels only, "Stick" 2D channels only.
//   - channels: the registry (UPuppetChannelLibrary::GetAllChannelNames) grouped by controller and kind, plus the
//     Custom.* channels the running input currently has, each with its live value;
//   - contracts: every contract the project's puppet definitions bind, grouped by puppet, plus the built-in ones.
// Unknown names show in red with the reason in the tooltip.

#pragma once

#include "CoreMinimal.h"
#include "IPropertyTypeCustomization.h"
#include "PropertyEditorDelegates.h"

/** Matches properties that carry a given metadata key. */
class FPuppetMetaTypeIdentifier : public IPropertyTypeIdentifier
{
public:
	explicit FPuppetMetaTypeIdentifier(FName InMetaKey) : MetaKey(InMetaKey) {}
	virtual bool IsPropertyTypeCustomized(const IPropertyHandle& PropertyHandle) const override
	{
		return PropertyHandle.HasMetaData(MetaKey);
	}

private:
	FName MetaKey;
};

class FPuppetNamePickerCustomization : public IPropertyTypeCustomization
{
public:
	static const FName ChannelMeta;
	static const FName ContractMeta;

	static TSharedRef<IPropertyTypeCustomization> MakeChannelPicker() { return MakeShared<FPuppetNamePickerCustomization>(false); }
	static TSharedRef<IPropertyTypeCustomization> MakeContractPicker() { return MakeShared<FPuppetNamePickerCustomization>(true); }

	/** Register for FString and FName properties carrying ChannelMeta / ContractMeta. */
	static void Register();
	static void Unregister();

	explicit FPuppetNamePickerCustomization(bool bInContract) : bContract(bInContract) {}

	virtual void CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils) override;
	virtual void CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle, IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils& Utils) override {}

private:
	bool bContract = false;
};

/** Puppets (by name) whose definition binds Contract; {"every puppet"} for the built-in eye, blink and squash contracts. */
TArray<FString> PuppetsWithContract(FName Contract);

/** Empty when Name is a usable channel for a field with this PuppetChannel filter ("", "Button", "Stick"), else why not. */
FText ValidatePuppetChannel(const FString& Name, const FString& Filter = FString());

/** Empty when some puppet definition (or the puppet component itself) has this contract, else why not. */
FText ValidatePuppetContract(const FString& Name);

/** True / false when the project's puppets bind Contract as a transform / float; unset when no puppet has it. */
TOptional<bool> IsTransformContract(FName Contract);
