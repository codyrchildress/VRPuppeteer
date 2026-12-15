#include "PuppetProfile.h"

UPuppetProfile::UPuppetProfile()
{
	LeftGrab.GrabChannel = TEXT("L.Grip");
	LeftGrab.ModifierChannel = TEXT("L.B");
	RightGrab.GrabChannel = TEXT("R.Grip");
	RightGrab.ModifierChannel = TEXT("R.B");
}

FString FPuppetMapping::GetLabel() const
{
	if (!Label.IsEmpty())
	{
		return Label;
	}
	const FString Source = Op == EPuppetSourceOp::Single ? SourceA
		: FString::Printf(TEXT("%s(%s, %s)"), Op == EPuppetSourceOp::Max ? TEXT("Max") : (Op == EPuppetSourceOp::Sum ? TEXT("Sum") : TEXT("Difference")), *SourceA, *SourceB);
	return FString::Printf(TEXT("%s -> %s"), *Source, *TargetControl.ToString());
}

FText UPuppetProfile::GetDisplayNameOrAsset() const
{
	return DisplayName.IsEmpty() ? FText::FromString(GetName()) : DisplayName;
}
