#include "PuppetLiveLinkXRSource.h"

#include "Features/IModularFeatures.h"
#include "ILiveLinkClient.h"
#include "LiveLinkXRConnectionSettings.h"
#include "LiveLinkXRSource.h"
#include "Roles/LiveLinkTransformRole.h"
#include "Roles/LiveLinkTransformTypes.h"
#include "VRPuppeteerLog.h"

ILiveLinkClient* UPuppetLiveLinkXRSource::GetClient() const
{
	IModularFeatures& Features = IModularFeatures::Get();
	if (Features.IsModularFeatureAvailable(ILiveLinkClient::ModularFeatureName))
	{
		return &Features.GetModularFeature<ILiveLinkClient>(ILiveLinkClient::ModularFeatureName);
	}
	return nullptr;
}

void UPuppetLiveLinkXRSource::BeginSource(UPuppetInputComponent* InOwner)
{
	Super::BeginSource(InOwner);
	StartTime = FPlatformTime::Seconds();
	LastScanTime = -1.0;
	bTriedAutoCreate = false;
	AutoDetectSubjects();
}

void UPuppetLiveLinkXRSource::EndSource()
{
	if (CreatedSourceGuid.IsValid())
	{
		if (ILiveLinkClient* Client = GetClient())
		{
			Client->RemoveSource(CreatedSourceGuid);
		}
		CreatedSourceGuid.Invalidate();
	}
}

void UPuppetLiveLinkXRSource::AutoDetectSubjects()
{
	ILiveLinkClient* Client = GetClient();
	if (!Client)
	{
		return;
	}

	SeenSubjects.Reset();
	for (const FLiveLinkSubjectKey& Key : Client->GetSubjectsSupportingRole(ULiveLinkTransformRole::StaticClass(), false, true))
	{
		SeenSubjects.Add(Key.SubjectName.Name);
	}

	auto Pick = [this](FName Configured, std::initializer_list<const TCHAR*> Tokens) -> FName
	{
		if (!Configured.IsNone())
		{
			return Configured;
		}
		for (const FName& Subject : SeenSubjects)
		{
			const FString S = Subject.ToString();
			for (const TCHAR* Token : Tokens)
			{
				if (S.Contains(Token, ESearchCase::IgnoreCase))
				{
					return Subject;
				}
			}
		}
		return NAME_None;
	};

	ResolvedLeft = Pick(LeftSubject, { TEXT("Left") });
	ResolvedRight = Pick(RightSubject, { TEXT("Right") });
	ResolvedHMD = Pick(HMDSubject, { TEXT("HMD"), TEXT("Head") });
}

bool UPuppetLiveLinkXRSource::ReadSubject(FName Subject, FTransform& OutPose) const
{
	ILiveLinkClient* Client = GetClient();
	if (!Client || Subject.IsNone())
	{
		return false;
	}

	FLiveLinkSubjectFrameData Data;
	if (!Client->EvaluateFrame_AnyThread(FLiveLinkSubjectName(Subject), ULiveLinkTransformRole::StaticClass(), Data))
	{
		return false;
	}
	const FLiveLinkTransformFrameData* Transform = Data.FrameData.Cast<FLiveLinkTransformFrameData>();
	if (!Transform)
	{
		return false;
	}
	OutPose = Transform->Transform;
	OutPose.SetScale3D(FVector::OneVector);
	return true;
}

void UPuppetLiveLinkXRSource::FillFrame(FPuppetInputFrame& Frame, float DeltaTime)
{
	const double Now = FPlatformTime::Seconds();

	// Rescan once a second until every device has a subject.
	if ((ResolvedLeft.IsNone() || ResolvedRight.IsNone() || ResolvedHMD.IsNone()) && Now - LastScanTime > 1.0)
	{
		LastScanTime = Now;
		AutoDetectSubjects();

		if (bAutoCreateXRSource && !bTriedAutoCreate && SeenSubjects.Num() == 0 && Now - StartTime > 1.0)
		{
			bTriedAutoCreate = true;
			if (ILiveLinkClient* Client = GetClient())
			{
				FLiveLinkXRConnectionSettings Settings;
				Settings.bTrackTrackers = false;
				Settings.bTrackControllers = true;
				Settings.bTrackHMDs = true;
				Settings.LocalUpdateRateInHz = static_cast<uint32>(AutoSourceUpdateRateHz);
				CreatedSourceGuid = Client->AddSource(MakeShared<FLiveLinkXRSource>(Settings));
				UE_LOG(LogVRPuppeteer, Log, TEXT("No Live Link XR subjects found; added a Live Link XR source (%s)."), *CreatedSourceGuid.ToString());
			}
		}
	}

	bLeftOk = ReadSubject(ResolvedLeft, Frame.Left.Pose);
	Frame.Left.bTracked = bLeftOk;
	bRightOk = ReadSubject(ResolvedRight, Frame.Right.Pose);
	Frame.Right.bTracked = bRightOk;
	bHMDOk = ReadSubject(ResolvedHMD, Frame.Head.Pose);
	Frame.Head.bTracked = bHMDOk;
}

FString UPuppetLiveLinkXRSource::GetDebugStatus() const
{
	FString Subjects;
	for (const FName& S : SeenSubjects)
	{
		Subjects += (Subjects.IsEmpty() ? TEXT("") : TEXT(", ")) + S.ToString();
	}
	return FString::Printf(TEXT("Live Link XR: L=%s[%s] R=%s[%s] HMD=%s[%s]%s\n      subjects: %s"),
		*ResolvedLeft.ToString(), bLeftOk ? TEXT("ok") : TEXT("--"),
		*ResolvedRight.ToString(), bRightOk ? TEXT("ok") : TEXT("--"),
		*ResolvedHMD.ToString(), bHMDOk ? TEXT("ok") : TEXT("--"),
		CreatedSourceGuid.IsValid() ? TEXT(" (auto-created source)") : TEXT(""),
		Subjects.IsEmpty() ? TEXT("none") : *Subjects);
}
