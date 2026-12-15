// VRPuppeteer — an input source whose hand and head states are set by code or Blueprint instead of a device.
// Used by the automation tests to play scripted grabs; also handy for driving puppets without hardware.

#pragma once

#include "CoreMinimal.h"
#include "PuppetInputSource.h"
#include "PuppetScriptedInputSource.generated.h"

UCLASS(meta = (DisplayName = "Scripted (set from code)"))
class VRPUPPETEERRUNTIME_API UPuppetScriptedInputSource : public UPuppetInputSource
{
	GENERATED_BODY()

public:
	/** Left hand state copied into every frame. Poses are in tracking space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	FPuppetHandState Left;

	/** Right hand state copied into every frame. Poses are in tracking space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	FPuppetHandState Right;

	/** Head state copied into every frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	FPuppetHeadState Head;

	/** Face state copied into every frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	FPuppetFaceState Face;

	virtual void FillFrame(FPuppetInputFrame& Frame, float DeltaTime) override
	{
		Frame.Left = Left;
		Frame.Right = Right;
		Frame.Head = Head;
		Frame.Face = Face;
	}

	virtual FString GetDebugStatus() const override { return TEXT("Scripted input"); }
};
