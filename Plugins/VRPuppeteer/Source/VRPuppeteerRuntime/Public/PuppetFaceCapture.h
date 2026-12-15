// VRPuppeteer — face capture's shared state: the performer's neutral face and the mirror switch, used by every
// face source (the play pawn's and the editor input host's), plus the status line the panel and wrist menu show.
// It lives in the runtime module so the panel, the wrist menu and Blueprint reach it without the device module.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PuppetInputTypes.h"
#include "PuppetFaceCapture.generated.h"

/**
 * Neutral calibration: the performer relaxes, looks at the phone, and that face becomes zero. Blendshapes are then
 * (raw - neutral) / (1 - neutral), clamped to 0..1, so a full shape still reads 1; angles are raw - neutral.
 * Saved to Saved/VRPuppeteer/FaceCalibration.txt, so it survives restarts.
 */
struct VRPUPPETEERRUNTIME_API FPuppetFaceCalibration
{
	/** The raw neutral face (FPuppetFaceState::NumCurves values). Empty = no calibration. */
	TArray<float> Neutral;

	/** Swap left and right, and turn yaw and roll the other way: the puppet moves like your reflection. */
	bool bMirror = false;

	/** Raw curves (angles already in degrees) -> calibrated, then mirrored. Out gets NumCurves values. */
	void Apply(TArrayView<const float> Raw, TArray<float>& Out) const;

	/** The next raw sample a face source reads becomes the neutral (see ConsumeCaptureRequest). */
	void RequestNeutralCapture() { bCaptureRequested = true; }
	bool IsCaptureRequested() const { return bCaptureRequested; }
	/** Face sources: if a capture was requested, store Raw as the neutral, save, and return true. */
	bool ConsumeCaptureRequest(TArrayView<const float> Raw);

	void ClearNeutral();
	void SetMirror(bool bInMirror);
	bool HasNeutral() const { return Neutral.Num() == FPuppetFaceState::NumCurves; }

	/** The last status line a face source reported (device, tracking, rate), and when. */
	FString Status = TEXT("no face source running");
	double StatusTime = 0.0;
	void SetStatus(const FString& InStatus);

	/** The one shared calibration (loaded from disk on first use). */
	static FPuppetFaceCalibration& Get();
	static FString GetFilePath();

	/** For tests: the curve a mirror swaps with (EyeBlinkLeft <-> EyeBlinkRight), and whether it flips sign. */
	static int32 MirrorIndex(int32 Index, bool& bOutNegate);

private:
	void Load();
	void Save() const;
	bool bCaptureRequested = false;
};

/** Face capture from Blueprint, the panel and the wrist menu. Console: VRPuppeteer.Face.Calibrate / .ClearNeutral / .Mirror. */
UCLASS()
class VRPUPPETEERRUNTIME_API UPuppetFaceCaptureLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Relax your face and look at the phone: the next face sample becomes neutral (zero) for every puppet. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Face Capture")
	static void CalibrateFaceNeutral();

	/** Forget the neutral face: raw ARKit values again. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Face Capture")
	static void ClearFaceNeutral();

	UFUNCTION(BlueprintPure, Category = "Puppet|Face Capture")
	static bool HasFaceNeutral();

	/** Mirror: your left eye drives the puppet's right eye, and turning left turns it to its right. */
	UFUNCTION(BlueprintCallable, Category = "Puppet|Face Capture")
	static void SetFaceMirror(bool bMirror);

	UFUNCTION(BlueprintPure, Category = "Puppet|Face Capture")
	static bool IsFaceMirrored();

	/** One line: the phone, whether it sees a face, its rate, and the calibration. */
	UFUNCTION(BlueprintPure, Category = "Puppet|Face Capture")
	static FString GetFaceCaptureStatus();
};
