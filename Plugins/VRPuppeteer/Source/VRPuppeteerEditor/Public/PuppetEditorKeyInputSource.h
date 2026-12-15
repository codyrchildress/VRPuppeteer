// VRPuppeteer — Valve Index buttons and axes outside Play, read from raw key events (editor module).
// Replaces the Enhanced Input editor-subsystem source: starting that subsystem's input consumption made A, B and the
// thumbstick clicks stop reaching Unreal in every session, in Play too. This source reads the
// keys from FPuppetSlateKeyTap, which watches Slate's input stream without consuming anything.
// Used by APuppetEditorInputHost.

#pragma once

#include "CoreMinimal.h"
#include "PuppetInputSource.h"
#include "PuppetEditorKeyInputSource.generated.h"

UCLASS(meta = (DisplayName = "Valve Index keys (editor, outside Play)"))
class VRPUPPETEEREDITOR_API UPuppetEditorKeyInputSource : public UPuppetInputSource
{
	GENERATED_BODY()

public:
	virtual void BeginSource(UPuppetInputComponent* InOwner) override;
	virtual void FillFrame(FPuppetInputFrame& Frame, float DeltaTime) override;
	virtual FString GetDebugStatus() const override;

private:
	int64 NonZeroFrames = 0;
	double LastNonZeroTime = -1.0;
};
