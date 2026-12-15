// The desktop panel builds against the editor world (profiles listed, channel meters made) without errors.

#include "Misc/AutomationTest.h"

#include "Framework/Application/SlateApplication.h"
#include "PuppetProfileSubsystem.h"
#include "SPuppeteerPanel.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPuppetPanelBuildTest, "VRPuppeteer.Editor.Panel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPuppetPanelBuildTest::RunTest(const FString& Parameters)
{
	if (!FSlateApplication::IsInitialized())
	{
		AddWarning(TEXT("No Slate application; skipped."));
		return true;
	}
	TSharedRef<SPuppeteerPanel> Panel = SNew(SPuppeteerPanel);
	const UPuppetProfileSubsystem* Profiles = UPuppetProfileSubsystem::Get(SPuppeteerPanel::GetPuppetWorld());
	TestNotNull(TEXT("the editor world has a profile subsystem"), Profiles);
	if (Profiles)
	{
		AddInfo(FString::Printf(TEXT("panel built: %d profiles, stack %s"), Profiles->GetAvailableProfiles().Num(), *Profiles->DescribeStack()));
	}
	return true;
}

#endif
