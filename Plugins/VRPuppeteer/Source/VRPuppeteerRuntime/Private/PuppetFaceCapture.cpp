#include "PuppetFaceCapture.h"

#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "VRPuppeteerLog.h"

FPuppetFaceCalibration& FPuppetFaceCalibration::Get()
{
	static FPuppetFaceCalibration Calibration = []
	{
		FPuppetFaceCalibration C;
		C.Load();
		return C;
	}();
	return Calibration;
}

FString FPuppetFaceCalibration::GetFilePath()
{
	return FPaths::ProjectSavedDir() / TEXT("VRPuppeteer") / TEXT("FaceCalibration.txt");
}

int32 FPuppetFaceCalibration::MirrorIndex(int32 Index, bool& bOutNegate)
{
	static const TArray<int32> Partner = []
	{
		TArray<int32> Out;
		for (int32 I = 0; I < FPuppetFaceState::NumCurves; ++I)
		{
			FString Name = FPuppetFaceState::CurveName(I).ToString();
			FString Other = Name.Contains(TEXT("Left")) ? Name.Replace(TEXT("Left"), TEXT("Right"))
				: (Name.Contains(TEXT("Right")) ? Name.Replace(TEXT("Right"), TEXT("Left")) : Name);
			const int32 Found = FPuppetFaceState::FindCurve(FName(*Other));
			Out.Add(Found == INDEX_NONE ? I : Found);
		}
		return Out;
	}();
	// Yaw and roll turn the other way in a mirror; pitch (nodding) does not.
	const FString Name = FPuppetFaceState::CurveName(Index).ToString();
	bOutNegate = Index >= FPuppetFaceState::FirstAngle && (Name.EndsWith(TEXT("Yaw")) || Name.EndsWith(TEXT("Roll")));
	return Partner.IsValidIndex(Index) ? Partner[Index] : Index;
}

void FPuppetFaceCalibration::Apply(TArrayView<const float> Raw, TArray<float>& Out) const
{
	constexpr int32 N = FPuppetFaceState::NumCurves;
	TArray<float, TInlineAllocator<N>> Calibrated;
	Calibrated.SetNumZeroed(N);
	const bool bNeutral = HasNeutral();
	for (int32 I = 0; I < N && I < Raw.Num(); ++I)
	{
		const float N0 = bNeutral ? Neutral[I] : 0.f;
		if (I >= FPuppetFaceState::FirstAngle)
		{
			Calibrated[I] = Raw[I] - N0;
		}
		else
		{
			const float Span = FMath::Max(1.f - N0, 0.05f);
			Calibrated[I] = FMath::Clamp((Raw[I] - N0) / Span, 0.f, 1.f);
		}
	}
	Out.SetNumUninitialized(N);
	for (int32 I = 0; I < N; ++I)
	{
		bool bNegate = false;
		const int32 Source = bMirror ? MirrorIndex(I, bNegate) : I;
		Out[I] = (bMirror && bNegate) ? -Calibrated[Source] : Calibrated[Source];
	}
}

bool FPuppetFaceCalibration::ConsumeCaptureRequest(TArrayView<const float> Raw)
{
	if (!bCaptureRequested || Raw.Num() < FPuppetFaceState::NumCurves)
	{
		return false;
	}
	bCaptureRequested = false;
	Neutral = TArray<float>(Raw.GetData(), FPuppetFaceState::NumCurves);
	Save();
	UE_LOG(LogVRPuppeteer, Log, TEXT("Face capture: neutral face captured (jaw %.2f, blinks %.2f / %.2f, head yaw %.1f pitch %.1f roll %.1f deg)"),
		Neutral[(int32)EPuppetFaceCurve::JawOpen], Neutral[(int32)EPuppetFaceCurve::EyeBlinkLeft], Neutral[(int32)EPuppetFaceCurve::EyeBlinkRight],
		Neutral[(int32)EPuppetFaceCurve::HeadYaw], Neutral[(int32)EPuppetFaceCurve::HeadPitch], Neutral[(int32)EPuppetFaceCurve::HeadRoll]);
	return true;
}

void FPuppetFaceCalibration::ClearNeutral()
{
	Neutral.Reset();
	bCaptureRequested = false;
	Save();
	UE_LOG(LogVRPuppeteer, Log, TEXT("Face capture: neutral face cleared"));
}

void FPuppetFaceCalibration::SetMirror(bool bInMirror)
{
	if (bMirror != bInMirror)
	{
		bMirror = bInMirror;
		Save();
		UE_LOG(LogVRPuppeteer, Log, TEXT("Face capture: mirror %s"), bMirror ? TEXT("on") : TEXT("off"));
	}
}

void FPuppetFaceCalibration::SetStatus(const FString& InStatus)
{
	Status = InStatus;
	StatusTime = FPlatformTime::Seconds();
}

void FPuppetFaceCalibration::Load()
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *GetFilePath()))
	{
		return;
	}
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	for (const FString& Line : Lines)
	{
		FString Key, Value;
		if (!Line.Split(TEXT("="), &Key, &Value))
		{
			continue;
		}
		if (Key == TEXT("Mirror"))
		{
			bMirror = Value.TrimStartAndEnd() == TEXT("1");
		}
		else if (Key == TEXT("Neutral"))
		{
			TArray<FString> Parts;
			Value.ParseIntoArray(Parts, TEXT(","));
			if (Parts.Num() == FPuppetFaceState::NumCurves)
			{
				Neutral.Reset();
				for (const FString& P : Parts)
				{
					Neutral.Add(FCString::Atof(*P));
				}
			}
		}
	}
}

void FPuppetFaceCalibration::Save() const
{
	TArray<FString> Values;
	for (float V : Neutral)
	{
		Values.Add(FString::SanitizeFloat(V));
	}
	const FString Text = FString::Printf(TEXT("Mirror=%d\nNeutral=%s\n"), bMirror ? 1 : 0, *FString::Join(Values, TEXT(",")));
	FFileHelper::SaveStringToFile(Text, *GetFilePath());
}

// ---------------------------------------------------------------------------------------------------------------------

void UPuppetFaceCaptureLibrary::CalibrateFaceNeutral()
{
	FPuppetFaceCalibration::Get().RequestNeutralCapture();
	UE_LOG(LogVRPuppeteer, Log, TEXT("Face capture: calibrating; the next face sample becomes neutral"));
}

void UPuppetFaceCaptureLibrary::ClearFaceNeutral()
{
	FPuppetFaceCalibration::Get().ClearNeutral();
}

bool UPuppetFaceCaptureLibrary::HasFaceNeutral()
{
	return FPuppetFaceCalibration::Get().HasNeutral();
}

void UPuppetFaceCaptureLibrary::SetFaceMirror(bool bMirror)
{
	FPuppetFaceCalibration::Get().SetMirror(bMirror);
}

bool UPuppetFaceCaptureLibrary::IsFaceMirrored()
{
	return FPuppetFaceCalibration::Get().bMirror;
}

FString UPuppetFaceCaptureLibrary::GetFaceCaptureStatus()
{
	const FPuppetFaceCalibration& C = FPuppetFaceCalibration::Get();
	const bool bStale = C.StatusTime <= 0.0 || FPlatformTime::Seconds() - C.StatusTime > 2.0;
	return FString::Printf(TEXT("%s; neutral %s; mirror %s"),
		bStale ? TEXT("no face source running") : *C.Status,
		C.IsCaptureRequested() ? TEXT("capturing...") : (C.HasNeutral() ? TEXT("set") : TEXT("not set")),
		C.bMirror ? TEXT("on") : TEXT("off"));
}

static FAutoConsoleCommand GFaceCalibrateCommand(TEXT("VRPuppeteer.Face.Calibrate"),
	TEXT("Face capture: the next face sample from the iPhone becomes the neutral face."),
	FConsoleCommandDelegate::CreateStatic(&UPuppetFaceCaptureLibrary::CalibrateFaceNeutral));

static FAutoConsoleCommand GFaceClearCommand(TEXT("VRPuppeteer.Face.ClearNeutral"),
	TEXT("Face capture: forget the neutral face."),
	FConsoleCommandDelegate::CreateStatic(&UPuppetFaceCaptureLibrary::ClearFaceNeutral));

static FAutoConsoleCommand GFaceMirrorCommand(TEXT("VRPuppeteer.Face.Mirror"),
	TEXT("Face capture: VRPuppeteer.Face.Mirror 1 makes the puppet mirror you; 0 (the default) is anatomical."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		UPuppetFaceCaptureLibrary::SetFaceMirror(Args.Num() == 0 ? !UPuppetFaceCaptureLibrary::IsFaceMirrored() : Args[0] == TEXT("1"));
	}));
