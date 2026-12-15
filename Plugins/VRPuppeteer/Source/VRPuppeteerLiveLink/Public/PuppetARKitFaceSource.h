// VRPuppeteer — face capture from an iPhone. Fills FPuppetInputFrame::Face from the Live Link Face app's ARKit
// stream, so profiles can map Face.JawOpen, Face.EyeBlinkLeft, Face.HeadYaw, ... onto puppet contracts like any other
// channel, and takes record it with the rest of the input. The input component adds one to both front ends (and the
// editor input host), so the phone works in VR, in monitor mode and in the level editor outside Play.

#pragma once

#include "CoreMinimal.h"
#include "PuppetInputSource.h"
#include "PuppetARKitFaceSource.generated.h"

class FPuppetARKitFaceReceiver;

/** Where the face comes from. */
UENUM(BlueprintType)
enum class EPuppetFaceInput : uint8
{
	/** Listen on Port; if another listener already has the port (the Live Link panel's Apple ARKit source, Live Link Hub), read its Live Link subject instead. */
	Auto,
	/** Only this plugin's own listener on Port. Works in packaged builds. */
	Receiver,
	/** Only a Live Link subject carrying ARKit curves (from the Live Link panel, Live Link Hub, ...). */
	LiveLink
};

UCLASS(meta = (DisplayName = "iPhone Face (Live Link Face, ARKit)"))
class VRPUPPETEERLIVELINK_API UPuppetARKitFaceSource : public UPuppetInputSource
{
	GENERATED_BODY()

public:
	/** Where the face comes from. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	EPuppetFaceInput Input = EPuppetFaceInput::Auto;

	/** UDP port the Live Link Face app sends to (its "Port" setting under Live Link targets). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source", meta = (ClampMin = 1, ClampMax = 65535))
	int32 Port = 11111;

	/** The phone's subject name (Live Link Face: Settings > Live Link > Subject Name). Empty = whichever phone sent last. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	FString DeviceSubject;

	/** Live Link subject to read when not using the listener. None = whichever subject with a JawOpen curve is sending now
	 *  (a subject that stops sending is dropped, so a test subject or an old phone never holds the face). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	FName LiveLinkSubject;

	/** No packet for this long = the face is lost (Face.Tracked 0; face mappings ease back to rest). Seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source", meta = (ClampMin = 0.05, ClampMax = 5))
	float Timeout = 0.5f;

	/** Head and eye angles arrive in radians; this turns them into degrees. Set 1 if a source already sends degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	float AngleToDegrees = 57.2957795f;

	virtual void BeginSource(UPuppetInputComponent* InOwner) override;
	virtual void EndSource() override;
	virtual void FillFrame(FPuppetInputFrame& Frame, float DeltaTime) override;
	virtual FString GetDebugStatus() const override;

	/** Raw values (61, radians) from wherever this source reads, this frame; false when there is no fresh face. */
	bool ReadRaw(TArray<float>& OutRaw, FString& OutFrom);

private:
	bool ReadLiveLink(TArray<float>& OutRaw);
	/** A subject's ARKit values if it has a JawOpen curve; OutAge = seconds since its last frame. */
	bool EvaluateSubject(class ILiveLinkClient& Client, FName Subject, TArray<float>* OutRaw, double& OutAge);
	class ILiveLinkClient* GetClient() const;

	TSharedPtr<FPuppetARKitFaceReceiver> Receiver;
	double NextReceiverAttempt = 0.0;
	TArray<float> LastCurves;
	bool bTracked = false;
	FString From;
	int64 TrackedFrames = 0;
	int64 LostEvents = 0;

	// Live Link: the subject in use and which curve each of its properties is.
	FName ResolvedSubject;
	TArray<int32> PropertyToCurve;
	TArray<FName> CachedPropertyNames;
	double NextSubjectScan = 0.0;
};
