// VRPuppeteer — a read-only tap on Slate's input stream (editor module).
// Registered first in Slate's input pre-processor chain; it never consumes an event. It records which keys are down,
// the last value of every analog key, and how many times each key went down. The editor input source reads controller
// buttons from it outside Play, and its counts show which key events arrive at all.

#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"

class FPuppetSlateKeyTap : public IInputProcessor
{
public:
	/** The shared tap, registered with Slate on first use. Null if Slate isn't running. */
	static TSharedPtr<FPuppetSlateKeyTap> Get();
	/** Unregister (module shutdown). */
	static void Shutdown();

	bool IsDown(const FName Key) const { return Down.Contains(Key); }
	float GetAnalog(const FName Key) const { const float* V = Analog.Find(Key); return V ? *V : 0.f; }
	int32 GetDownCount(const FName Key) const { const int32* C = DownCounts.Find(Key); return C ? *C : 0; }

	/** "Key xN, ..." for every key whose name contains Filter that went down at least once. */
	FString DescribeDownCounts(const TCHAR* Filter) const;

	// IInputProcessor
	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override;
	virtual bool HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override;
	virtual bool HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent) override;
	virtual const TCHAR* GetDebugName() const override { return TEXT("VRPuppeteerKeyTap"); }

private:
	TSet<FName> Down;
	TMap<FName, float> Analog;
	TMap<FName, int32> DownCounts;
};
