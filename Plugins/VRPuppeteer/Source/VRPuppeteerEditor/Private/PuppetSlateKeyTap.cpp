#include "PuppetSlateKeyTap.h"

#include "VRPuppeteerLog.h"

#include "Framework/Application/SlateApplication.h"

namespace
{
	TSharedPtr<FPuppetSlateKeyTap>& Shared()
	{
		static TSharedPtr<FPuppetSlateKeyTap> Tap;
		return Tap;
	}
}

TSharedPtr<FPuppetSlateKeyTap> FPuppetSlateKeyTap::Get()
{
	TSharedPtr<FPuppetSlateKeyTap>& Tap = Shared();
	if (!Tap.IsValid() && FSlateApplication::IsInitialized())
	{
		Tap = MakeShared<FPuppetSlateKeyTap>();
		// Index 0: see every event before anything else can handle it. This tap never handles any.
		FSlateApplication::Get().RegisterInputPreProcessor(Tap, 0);
		UE_LOG(LogVRPuppeteer, Log, TEXT("VRPuppeteer key tap registered"));
	}
	return Tap;
}

void FPuppetSlateKeyTap::Shutdown()
{
	TSharedPtr<FPuppetSlateKeyTap>& Tap = Shared();
	if (Tap.IsValid())
	{
		UE_LOG(LogVRPuppeteer, Display, TEXT("VRPuppeteer key tap: Valve Index key downs seen this session: %s"), *Tap->DescribeDownCounts(TEXT("ValveIndex")));
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(Tap);
		}
	}
	Tap.Reset();
}

FString FPuppetSlateKeyTap::DescribeDownCounts(const TCHAR* Filter) const
{
	TArray<FString> Parts;
	for (const TPair<FName, int32>& Pair : DownCounts)
	{
		const FString Name = Pair.Key.ToString();
		if (Name.Contains(Filter))
		{
			Parts.Add(FString::Printf(TEXT("%s x%d"), *Name.Replace(TEXT("ValveIndex_"), TEXT("")), Pair.Value));
		}
	}
	Parts.Sort();
	return Parts.Num() ? FString::Join(Parts, TEXT(", ")) : FString(TEXT("none"));
}

bool FPuppetSlateKeyTap::HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent)
{
	const FName Key = InKeyEvent.GetKey().GetFName();
	if (!InKeyEvent.IsRepeat())
	{
		DownCounts.FindOrAdd(Key)++;
	}
	Down.Add(Key);
	return false;
}

bool FPuppetSlateKeyTap::HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent)
{
	Down.Remove(InKeyEvent.GetKey().GetFName());
	return false;
}

bool FPuppetSlateKeyTap::HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent)
{
	Analog.Add(InAnalogInputEvent.GetKey().GetFName(), InAnalogInputEvent.GetAnalogValue());
	return false;
}
