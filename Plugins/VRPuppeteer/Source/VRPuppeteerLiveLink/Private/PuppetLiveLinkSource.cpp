#include "PuppetLiveLinkSource.h"

#include "VRPuppeteerLog.h"

#include "Features/IModularFeatures.h"
#include "ILiveLinkClient.h"
#include "LiveLinkSourceSettings.h"
#include "Misc/App.h"
#include "Roles/LiveLinkAnimationRole.h"
#include "Roles/LiveLinkAnimationTypes.h"

#define LOCTEXT_NAMESPACE "PuppetLiveLinkSource"

namespace
{
	TSharedPtr<FPuppetLiveLinkSource>& SharedSource()
	{
		static TSharedPtr<FPuppetLiveLinkSource> Source;
		return Source;
	}
}

TSharedPtr<FPuppetLiveLinkSource> FPuppetLiveLinkSource::Get()
{
	TSharedPtr<FPuppetLiveLinkSource>& Source = SharedSource();
	if (Source.IsValid() && Source->Client)
	{
		return Source;
	}
	IModularFeatures& Features = IModularFeatures::Get();
	if (!Features.IsModularFeatureAvailable(ILiveLinkClient::ModularFeatureName))
	{
		return nullptr;
	}
	ILiveLinkClient& LiveLink = Features.GetModularFeature<ILiveLinkClient>(ILiveLinkClient::ModularFeatureName);
	Source = MakeShared<FPuppetLiveLinkSource>();
	LiveLink.AddSource(Source); // calls ReceiveClient
	UE_LOG(LogVRPuppeteer, Log, TEXT("VRPuppeteer Live Link source added (%s)"), *Source->SourceGuid.ToString());
	return Source;
}

void FPuppetLiveLinkSource::Shutdown()
{
	TSharedPtr<FPuppetLiveLinkSource>& Source = SharedSource();
	if (Source.IsValid() && Source->Client)
	{
		Source->Client->RemoveSource(Source->SourceGuid);
	}
	Source.Reset();
}

void FPuppetLiveLinkSource::ReceiveClient(ILiveLinkClient* InClient, FGuid InSourceGuid)
{
	Client = InClient;
	SourceGuid = InSourceGuid;
}

void FPuppetLiveLinkSource::InitializeSettings(ULiveLinkSourceSettings* Settings)
{
	// Puppets are live performance data: use the newest frame, no engine-time buffering or interpolation.
	if (Settings)
	{
		Settings->Mode = ELiveLinkSourceMode::Latest;
	}
}

bool FPuppetLiveLinkSource::RequestSourceShutdown()
{
	Client = nullptr;
	Layouts.Reset();
	return true;
}

FText FPuppetLiveLinkSource::GetSourceType() const
{
	return LOCTEXT("SourceType", "VRPuppeteer");
}

FText FPuppetLiveLinkSource::GetSourceMachineName() const
{
	return FText::FromString(FPlatformProcess::ComputerName());
}

FText FPuppetLiveLinkSource::GetSourceStatus() const
{
	return FText::Format(LOCTEXT("SourceStatus", "{0} puppets, {1} frames"), FText::AsNumber(Layouts.Num()), FText::AsNumber(FramesPushed));
}

void FPuppetLiveLinkSource::PushPuppet(FName SubjectName, const TArray<FName>& PropertyNames, const TArray<float>& PropertyValues,
	const TArray<FName>& TransformNames, const TArray<FTransform>& Transforms)
{
	if (!Client)
	{
		return;
	}
	const FLiveLinkSubjectKey Key(SourceGuid, SubjectName);

	TArray<FName> BoneNames;
	BoneNames.Reserve(TransformNames.Num() + 1);
	BoneNames.Add(TEXT("root"));
	BoneNames.Append(TransformNames);

	FSubjectLayout* Layout = Layouts.Find(SubjectName);
	if (!Layout || Layout->PropertyNames != PropertyNames || Layout->BoneNames != BoneNames)
	{
		FLiveLinkStaticDataStruct StaticStruct(FLiveLinkSkeletonStaticData::StaticStruct());
		FLiveLinkSkeletonStaticData& Static = *StaticStruct.Cast<FLiveLinkSkeletonStaticData>();
		Static.BoneNames = BoneNames;
		Static.BoneParents.Init(0, BoneNames.Num());
		Static.BoneParents[0] = INDEX_NONE;
		Static.PropertyNames = PropertyNames;
		Client->PushSubjectStaticData_AnyThread(Key, ULiveLinkAnimationRole::StaticClass(), MoveTemp(StaticStruct));
		Layouts.Add(SubjectName, FSubjectLayout{ PropertyNames, BoneNames });
	}

	FLiveLinkFrameDataStruct FrameStruct(FLiveLinkAnimationFrameData::StaticStruct());
	FLiveLinkAnimationFrameData& Frame = *FrameStruct.Cast<FLiveLinkAnimationFrameData>();
	Frame.WorldTime = FLiveLinkWorldTime(FPlatformTime::Seconds());
	Frame.Transforms.Reserve(BoneNames.Num());
	Frame.Transforms.Add(FTransform::Identity);
	Frame.Transforms.Append(Transforms);
	Frame.PropertyValues = PropertyValues;
	Client->PushSubjectFrameData_AnyThread(Key, MoveTemp(FrameStruct));
	++FramesPushed;
}

void FPuppetLiveLinkSource::RemovePuppet(FName SubjectName)
{
	if (Client && Layouts.Remove(SubjectName) > 0)
	{
		Client->RemoveSubject_AnyThread(FLiveLinkSubjectKey(SourceGuid, SubjectName));
	}
}

#undef LOCTEXT_NAMESPACE
