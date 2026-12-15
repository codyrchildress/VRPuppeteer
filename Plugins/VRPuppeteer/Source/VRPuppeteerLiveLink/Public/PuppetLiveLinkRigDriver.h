// VRPuppeteer — rig driver A: publish the puppet's contract values as a Live Link subject.
// The character's rig reads them with the Live Link Control Rig nodes (Evaluate Live Link Frame (Animation) +
// Get Parameter Value By Name / Get Transform By Name). Works the same in Play, the editor viewport and Take Recorder.

#pragma once

#include "CoreMinimal.h"
#include "PuppetRigDriver.h"
#include "PuppetLiveLinkRigDriver.generated.h"

UCLASS(BlueprintType, meta = (DisplayName = "Live Link (Puppet_<Name> subject)"))
class VRPUPPETEERLIVELINK_API UPuppetLiveLinkRigDriver : public UPuppetRigDriver
{
	GENERATED_BODY()

public:
	/** Subject name override. None = the definition's subject name (Puppet_<PuppetName>). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Driver")
	FName SubjectName;

	/** Name of the Control Rig component that reads the subject (for tick order and latency checks). None = the first one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Driver")
	FName RigComponentName;

	virtual void BeginDriver(UPuppetComponent* InOwner) override;
	virtual void EndDriver() override;
	virtual void ApplyFrame(const FPuppetControlFrame& Frame) override;
	virtual FString GetDebugStatus() const override;
	virtual UControlRigComponent* GetRigComponent() const override { return RigComponent.Get(); }

	UFUNCTION(BlueprintPure, Category = "Driver")
	FName GetResolvedSubjectName() const;

private:
	TWeakObjectPtr<UControlRigComponent> RigComponent;
	FName ActiveSubject;
	int64 FramesPushed = 0;
	bool bNoClient = false;
};
