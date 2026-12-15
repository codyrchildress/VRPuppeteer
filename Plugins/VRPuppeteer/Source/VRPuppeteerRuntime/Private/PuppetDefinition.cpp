#include "PuppetDefinition.h"

float FPuppetControlBinding::MapToRig(float ContractValue) const
{
	const float Span = ContractMax - ContractMin;
	float Alpha = FMath::IsNearlyZero(Span) ? 0.f : (ContractValue - ContractMin) / Span;
	if (bClamp)
	{
		Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
	}
	return FMath::Lerp(RigMin, RigMax, Alpha);
}

FName UPuppetDefinition::GetLiveLinkSubjectName() const
{
	if (!LiveLinkSubjectName.IsNone())
	{
		return LiveLinkSubjectName;
	}
	return FName(*FString::Printf(TEXT("Puppet_%s"), *PuppetName.ToString()));
}

const FPuppetControlBinding* UPuppetDefinition::FindBinding(FName ContractName) const
{
	return Controls.FindByPredicate([ContractName](const FPuppetControlBinding& B) { return B.ContractName == ContractName; });
}

void UPuppetDefinition::FindBindings(FName ContractName, TArray<const FPuppetControlBinding*>& Out) const
{
	Out.Reset();
	for (const FPuppetControlBinding& Binding : Controls)
	{
		if (Binding.ContractName == ContractName)
		{
			Out.Add(&Binding);
		}
	}
}
