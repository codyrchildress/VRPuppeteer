#include "PuppetARKitFaceSource.h"

#include "Features/IModularFeatures.h"
#include "HAL/PlatformTime.h"
#include "ILiveLinkClient.h"
#include "PuppetARKitFaceReceiver.h"
#include "PuppetFaceCapture.h"
#include "Roles/LiveLinkBasicRole.h"
#include "Roles/LiveLinkBasicTypes.h"
#include "VRPuppeteerLog.h"

ILiveLinkClient* UPuppetARKitFaceSource::GetClient() const
{
	IModularFeatures& Features = IModularFeatures::Get();
	return Features.IsModularFeatureAvailable(ILiveLinkClient::ModularFeatureName)
		? &Features.GetModularFeature<ILiveLinkClient>(ILiveLinkClient::ModularFeatureName)
		: nullptr;
}

void UPuppetARKitFaceSource::BeginSource(UPuppetInputComponent* InOwner)
{
	Super::BeginSource(InOwner);
	NextReceiverAttempt = 0.0;
	NextSubjectScan = 0.0;
	bTracked = false;
	TrackedFrames = LostEvents = 0;
}

void UPuppetARKitFaceSource::EndSource()
{
	Receiver.Reset(); // the socket closes when no source holds it
	Super::EndSource();
}

bool UPuppetARKitFaceSource::EvaluateSubject(ILiveLinkClient& Client, FName Subject, TArray<float>* OutRaw, double& OutAge)
{
	FLiveLinkSubjectFrameData Data;
	if (!Client.EvaluateFrame_AnyThread(FLiveLinkSubjectName(Subject), ULiveLinkBasicRole::StaticClass(), Data))
	{
		return false;
	}
	const FLiveLinkBaseStaticData* Static = Data.StaticData.Cast<FLiveLinkBaseStaticData>();
	const FLiveLinkBaseFrameData* Values = Data.FrameData.Cast<FLiveLinkBaseFrameData>();
	if (!Static || !Values || !Static->PropertyNames.Contains(FName(TEXT("JawOpen"))))
	{
		return false;
	}
	// Live Link keeps the last frame of a subject that stopped sending; the age tells a live phone from a dead one.
	const double FrameTime = Values->WorldTime.GetOffsettedTime();
	OutAge = FrameTime > 0.0 ? FPlatformTime::Seconds() - FrameTime : 0.0;
	if (OutRaw)
	{
		if (CachedPropertyNames != Static->PropertyNames)
		{
			CachedPropertyNames = Static->PropertyNames;
			PropertyToCurve.Reset();
			for (const FName& Name : CachedPropertyNames)
			{
				PropertyToCurve.Add(FPuppetFaceState::FindCurve(Name));
			}
		}
		OutRaw->Init(0.f, FPuppetFaceState::NumCurves);
		for (int32 I = 0; I < PropertyToCurve.Num() && I < Values->PropertyValues.Num(); ++I)
		{
			if (PropertyToCurve[I] != INDEX_NONE)
			{
				(*OutRaw)[PropertyToCurve[I]] = Values->PropertyValues[I];
			}
		}
	}
	return true;
}

bool UPuppetARKitFaceSource::ReadLiveLink(TArray<float>& OutRaw)
{
	ILiveLinkClient* Client = GetClient();
	if (!Client)
	{
		return false;
	}
	if (!LiveLinkSubject.IsNone())
	{
		ResolvedSubject = LiveLinkSubject;
	}
	double Age = 0.0;
	if (!ResolvedSubject.IsNone() && EvaluateSubject(*Client, ResolvedSubject, &OutRaw, Age) && Age <= Timeout)
	{
		return true;
	}
	if (!LiveLinkSubject.IsNone())
	{
		return false; // a named subject is kept even while it is silent
	}
	// Auto: the subject in use is silent (or there is none yet). Once a second, take whichever face subject sent most
	// recently, so a phone that comes on (or comes back under another name) takes over from a dead or test subject.
	const double Now = FPlatformTime::Seconds();
	if (Now < NextSubjectScan)
	{
		return false;
	}
	NextSubjectScan = Now + 1.0;
	FName Best;
	double BestAge = TNumericLimits<double>::Max();
	for (const FLiveLinkSubjectKey& Key : Client->GetSubjectsSupportingRole(ULiveLinkBasicRole::StaticClass(), false, true))
	{
		double KeyAge = 0.0;
		if (EvaluateSubject(*Client, Key.SubjectName.Name, nullptr, KeyAge) && KeyAge <= Timeout && KeyAge < BestAge)
		{
			Best = Key.SubjectName.Name;
			BestAge = KeyAge;
		}
	}
	if (Best.IsNone() || Best == ResolvedSubject)
	{
		return false;
	}
	ResolvedSubject = Best;
	CachedPropertyNames.Reset(); // another subject may list its curves in another order
	UE_LOG(LogVRPuppeteer, Log, TEXT("Face capture: reading Live Link subject '%s'"), *ResolvedSubject.ToString());
	return EvaluateSubject(*Client, ResolvedSubject, &OutRaw, Age) && Age <= Timeout;
}

bool UPuppetARKitFaceSource::ReadRaw(TArray<float>& OutRaw, FString& OutFrom)
{
	const double Now = FPlatformTime::Seconds();
	if (Input != EPuppetFaceInput::LiveLink)
	{
		if (!Receiver.IsValid() || Receiver->GetPort() != Port)
		{
			Receiver = FPuppetARKitFaceReceiver::Acquire(Port);
			NextReceiverAttempt = Now + 5.0;
		}
		else if (!Receiver->IsListening() && Now >= NextReceiverAttempt && !(bTracked && From.StartsWith(TEXT("Live Link"))))
		{
			// Retry a taken port now and then, in case its holder went away. Not while Live Link brings the face, and
			// not often: in the editor the engine's Apple ARKit listener usually keeps the port all session, and every
			// failed bind logs a line.
			NextReceiverAttempt = Now + 30.0;
			Receiver->Open();
		}
		if (Receiver.IsValid() && Receiver->IsListening())
		{
			Receiver->Poll();
			const FPuppetARKitFaceReceiver::FDevice* Device = Receiver->FindDevice(DeviceSubject);
			if (Device && Now - Device->LastReceiveTime <= Timeout && Device->Values.Num() >= FPuppetFaceState::NumCurves)
			{
				OutRaw = Device->Values;
				OutFrom = FString::Printf(TEXT("'%s' %s %.0f Hz, port %d"), *Device->SubjectName, *Device->Address, Device->RateHz, Port);
				return true;
			}
		}
	}
	if (Input != EPuppetFaceInput::Receiver && ReadLiveLink(OutRaw))
	{
		OutFrom = FString::Printf(TEXT("Live Link subject '%s'"), *ResolvedSubject.ToString());
		return true;
	}
	return false;
}

void UPuppetARKitFaceSource::FillFrame(FPuppetInputFrame& Frame, float DeltaTime)
{
	TArray<float> Raw;
	const bool bWasTracked = bTracked;
	bTracked = ReadRaw(Raw, From);
	FPuppetFaceCalibration& Calibration = FPuppetFaceCalibration::Get();
	if (bTracked)
	{
		for (int32 I = FPuppetFaceState::FirstAngle; I < FPuppetFaceState::NumCurves; ++I)
		{
			Raw[I] *= AngleToDegrees;
		}
		Calibration.ConsumeCaptureRequest(Raw);
		Calibration.Apply(Raw, LastCurves);
		// Live Link Face's HeadRoll is + when the top of the head tips to the performer's right, the other way from its
		// HeadYaw (+ = turn to their left) and from Face.HeadRoll (+ = top toward their left). Checked on hardware
		// Flipped after calibration, so a neutral saved in the app's sense stays valid.
		LastCurves[(int32)EPuppetFaceCurve::HeadRoll] = -LastCurves[(int32)EPuppetFaceCurve::HeadRoll];
		++TrackedFrames;
	}
	else if (bWasTracked)
	{
		++LostEvents;
		UE_LOG(LogVRPuppeteer, Log, TEXT("Face capture: face lost (no data for %.2f s)"), Timeout);
	}
	if (bTracked != bWasTracked && bTracked)
	{
		UE_LOG(LogVRPuppeteer, Log, TEXT("Face capture: face tracked from %s"), *From);
	}
	// Untracked frames keep the last face (for readouts); Face.* channels read as invalid until it comes back.
	Frame.Face.bTracked = bTracked;
	Frame.Face.Curves = LastCurves;

	Calibration.SetStatus(bTracked ? FString::Printf(TEXT("iPhone: tracking from %s"), *From)
		: (Receiver.IsValid() && !Receiver->IsListening() && Input == EPuppetFaceInput::Receiver ? FString::Printf(TEXT("iPhone: %s"), *Receiver->GetError())
			: FString::Printf(TEXT("iPhone: no face (listening on port %d%s)"), Port,
				Receiver.IsValid() && !Receiver->IsListening() ? TEXT(" via Live Link; the port is taken") : TEXT(""))));
}

FString UPuppetARKitFaceSource::GetDebugStatus() const
{
	FString Status = FString::Printf(TEXT("iPhone face: %s"), bTracked ? *FString::Printf(TEXT("TRACKING (%s)"), *From) : TEXT("--"));
	if (Receiver.IsValid())
	{
		Status += Receiver->IsListening() ? FString::Printf(TEXT(", port %d, %d phone(s)"), Receiver->GetPort(), Receiver->GetDevices().Num())
			: FString::Printf(TEXT(", %s"), *Receiver->GetError());
		if (Receiver->GetBadPackets() > 0)
		{
			Status += FString::Printf(TEXT(", %lld bad packets (%s)"), Receiver->GetBadPackets(), *Receiver->GetLastPacketError());
		}
	}
	if (LastCurves.Num() == FPuppetFaceState::NumCurves)
	{
		auto C = [this](EPuppetFaceCurve Curve) { return LastCurves[(int32)Curve]; };
		Status += FString::Printf(TEXT("\n      jaw %.2f  blink %.2f/%.2f  smile %.2f/%.2f  brows %.2f  head yaw %.0f pitch %.0f roll %.0f"),
			C(EPuppetFaceCurve::JawOpen), C(EPuppetFaceCurve::EyeBlinkLeft), C(EPuppetFaceCurve::EyeBlinkRight),
			C(EPuppetFaceCurve::MouthSmileLeft), C(EPuppetFaceCurve::MouthSmileRight), C(EPuppetFaceCurve::BrowInnerUp),
			C(EPuppetFaceCurve::HeadYaw), C(EPuppetFaceCurve::HeadPitch), C(EPuppetFaceCurve::HeadRoll));
	}
	const FPuppetFaceCalibration& Calibration = FPuppetFaceCalibration::Get();
	Status += FString::Printf(TEXT("  [neutral %s%s]"), Calibration.HasNeutral() ? TEXT("set") : TEXT("not set"), Calibration.bMirror ? TEXT(", mirror") : TEXT(""));
	return Status;
}
