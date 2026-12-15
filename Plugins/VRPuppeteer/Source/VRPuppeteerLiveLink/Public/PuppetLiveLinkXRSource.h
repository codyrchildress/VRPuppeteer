// VRPuppeteer — monitor front end poses from Live Link XR.
// Launch the editor with -xrtrackingonly; without it Live Link XR only provides devices in VR Preview / VR Editor.
// Live Link XR carries poses only, so buttons and axes come from another source.

#pragma once

#include "CoreMinimal.h"
#include "PuppetInputSource.h"
#include "PuppetLiveLinkXRSource.generated.h"

UCLASS(meta = (DisplayName = "Live Link XR Pose"))
class VRPUPPETEERLIVELINK_API UPuppetLiveLinkXRSource : public UPuppetInputSource
{
	GENERATED_BODY()

public:
	/** Live Link subject for the left controller. None = auto-detect (a subject whose name contains "Left"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	FName LeftSubject;

	/** Live Link subject for the right controller. None = auto-detect (name contains "Right"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	FName RightSubject;

	/** Live Link subject for the headset. None = auto-detect (name contains "HMD" or "Head"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	FName HMDSubject;

	/** If no Live Link XR subjects appear within a second, add a Live Link XR source (controllers + HMD) automatically. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	bool bAutoCreateXRSource = true;

	/** Update rate for an auto-created Live Link XR source. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source", meta = (ClampMin = 1, ClampMax = 1000))
	int32 AutoSourceUpdateRateHz = 90;

	virtual void BeginSource(UPuppetInputComponent* InOwner) override;
	virtual void EndSource() override;
	virtual void FillFrame(FPuppetInputFrame& Frame, float DeltaTime) override;
	virtual FString GetDebugStatus() const override;

private:
	class ILiveLinkClient* GetClient() const;
	void AutoDetectSubjects();
	bool ReadSubject(FName Subject, FTransform& OutPose) const;

	FName ResolvedLeft;
	FName ResolvedRight;
	FName ResolvedHMD;
	TArray<FName> SeenSubjects;
	FGuid CreatedSourceGuid;
	double StartTime = 0.0;
	double LastScanTime = -1.0;
	bool bTriedAutoCreate = false;
	bool bLeftOk = false;
	bool bRightOk = false;
	bool bHMDOk = false;
};
