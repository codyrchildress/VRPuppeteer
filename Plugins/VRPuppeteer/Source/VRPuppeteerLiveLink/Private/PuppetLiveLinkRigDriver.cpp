#include "PuppetLiveLinkRigDriver.h"

#include "PuppetComponent.h"
#include "PuppetLiveLinkSource.h"
#include "VRPuppeteerLog.h"

#include "ControlRigComponent.h"
#include "Features/IModularFeatures.h"
#include "GameFramework/Actor.h"
#include "ILiveLinkClient.h"
#include "Roles/LiveLinkAnimationRole.h"

FName UPuppetLiveLinkRigDriver::GetResolvedSubjectName() const
{
	if (!SubjectName.IsNone())
	{
		return SubjectName;
	}
	const UPuppetDefinition* Definition = Owner ? Owner->Definition.Get() : nullptr;
	return Definition ? Definition->GetLiveLinkSubjectName() : FName(TEXT("Puppet"));
}

void UPuppetLiveLinkRigDriver::BeginDriver(UPuppetComponent* InOwner)
{
	Super::BeginDriver(InOwner);
	FramesPushed = 0;
	ActiveSubject = GetResolvedSubjectName();
	bNoClient = !FPuppetLiveLinkSource::Get().IsValid();
	if (bNoClient)
	{
		UE_LOG(LogVRPuppeteer, Warning, TEXT("Live Link rig driver on %s: no Live Link client; nothing will be published."), *InOwner->GetReadableName());
	}

	RigComponent.Reset();
	if (const AActor* Actor = InOwner->GetOwner())
	{
		TArray<UControlRigComponent*> Components;
		Actor->GetComponents(Components);
		for (UControlRigComponent* Component : Components)
		{
			if (RigComponentName.IsNone() || Component->GetFName() == RigComponentName)
			{
				RigComponent = Component;
				// Publish before the rig evaluates this frame. Whether the rig sees it this frame depends on when the
				// Live Link client takes the pushed frame; the latency counter measures it.
				Component->PrimaryComponentTick.AddPrerequisite(InOwner, InOwner->PrimaryComponentTick);
				break;
			}
		}
	}
	UE_LOG(LogVRPuppeteer, Log, TEXT("Live Link rig driver on %s publishing subject %s"), *InOwner->GetReadableName(), *ActiveSubject.ToString());
}

void UPuppetLiveLinkRigDriver::EndDriver()
{
	if (TSharedPtr<FPuppetLiveLinkSource> Source = FPuppetLiveLinkSource::Get())
	{
		Source->RemovePuppet(ActiveSubject);
	}
	if (UControlRigComponent* Rig = RigComponent.Get())
	{
		if (Owner)
		{
			Rig->PrimaryComponentTick.RemovePrerequisite(Owner, Owner->PrimaryComponentTick);
		}
	}
	RigComponent.Reset();
	Super::EndDriver();
}

void UPuppetLiveLinkRigDriver::ApplyFrame(const FPuppetControlFrame& Frame)
{
	TSharedPtr<FPuppetLiveLinkSource> Source = FPuppetLiveLinkSource::Get();
	if (!Source.IsValid())
	{
		bNoClient = true;
		return;
	}
	bNoClient = false;

	// Stable order so the static data only changes when the set of names changes.
	TArray<FName> PropertyNames;
	Frame.Floats.GenerateKeyArray(PropertyNames);
	PropertyNames.Sort(FNameLexicalLess());
	TArray<float> PropertyValues;
	PropertyValues.Reserve(PropertyNames.Num());
	for (const FName& Name : PropertyNames)
	{
		PropertyValues.Add(Frame.Floats.FindChecked(Name));
	}

	TArray<FName> TransformNames;
	Frame.Transforms.GenerateKeyArray(TransformNames);
	TransformNames.Sort(FNameLexicalLess());
	TArray<FTransform> Transforms;
	Transforms.Reserve(TransformNames.Num());
	for (const FName& Name : TransformNames)
	{
		Transforms.Add(Frame.Transforms.FindChecked(Name));
	}

	Source->PushPuppet(ActiveSubject, PropertyNames, PropertyValues, TransformNames, Transforms);
	++FramesPushed;
}

FString UPuppetLiveLinkRigDriver::GetDebugStatus() const
{
	// Read our own subject back through the Live Link client: tells "not published" apart from "rig not reading".
	FString Readback = TEXT("no client");
	IModularFeatures& Features = IModularFeatures::Get();
	if (Features.IsModularFeatureAvailable(ILiveLinkClient::ModularFeatureName))
	{
		ILiveLinkClient& Client = Features.GetModularFeature<ILiveLinkClient>(ILiveLinkClient::ModularFeatureName);
		FLiveLinkSubjectFrameData Data;
		if (Client.EvaluateFrame_AnyThread(FLiveLinkSubjectName(ActiveSubject), ULiveLinkAnimationRole::StaticClass(), Data))
		{
			const FLiveLinkBaseStaticData* Static = Data.StaticData.Cast<FLiveLinkBaseStaticData>();
			const FLiveLinkBaseFrameData* FrameData = Data.FrameData.Cast<FLiveLinkBaseFrameData>();
			TArray<FString> Parts;
			for (int32 I = 0; Static && FrameData && I < Static->PropertyNames.Num() && I < FrameData->PropertyValues.Num(); ++I)
			{
				Parts.Add(FString::Printf(TEXT("%s=%.2f"), *Static->PropertyNames[I].ToString(), FrameData->PropertyValues[I]));
			}
			Readback = Parts.Num() ? FString::Join(Parts, TEXT(" ")) : FString(TEXT("subject has no properties"));
		}
		else
		{
			Readback = TEXT("subject not evaluable");
		}
	}
	return FString::Printf(TEXT("Live Link driver: subject %s, frames pushed %lld, client readback [%s], reading rig %s%s"),
		*ActiveSubject.ToString(), FramesPushed, *Readback, RigComponent.IsValid() ? *RigComponent->GetName() : TEXT("NONE"),
		bNoClient ? TEXT(", NO LIVE LINK CLIENT") : TEXT(""));
}
