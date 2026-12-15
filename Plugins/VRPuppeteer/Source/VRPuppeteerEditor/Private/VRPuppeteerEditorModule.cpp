#include "Modules/ModuleManager.h"
#include "Misc/CoreDelegates.h"

#include "Editor.h"
#include "LevelEditorViewport.h"
#include "PuppetInputComponent.h"
#include "PuppetNamePickerCustomization.h"
#include "PuppetSlateKeyTap.h"
#include "SPuppeteerPanel.h"

#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

namespace
{
	const FName PuppeteerPanelTabId(TEXT("VRPuppeteerPanel"));
}

// Editor module: controller buttons outside Play (UPuppetEditorKeyInputSource, reading the read-only key tap) and the
// level-editor camera that the monitor stage follows outside Play, and the desktop panel tab.
class FVRPuppeteerEditorModule : public FDefaultModuleImpl
{
public:
	virtual void StartupModule() override
	{
		// The desktop panel: Tools > VR Puppeteer.
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(PuppeteerPanelTabId, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
		{
			return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SPuppeteerPanel)];
		}))
		.SetDisplayName(NSLOCTEXT("VRPuppeteer", "PanelTitle", "VR Puppeteer"))
		.SetTooltipText(NSLOCTEXT("VRPuppeteer", "PanelTip", "Profiles, puppets, live channels and the mapping editor"))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());

		// Channel and contract name fields get a dropdown and Detect instead of a bare text box.
		FPuppetNamePickerCustomization::Register();

		// Start the tap at once, so its per-session key counts (logged at shutdown) cover Play sessions too.
		FCoreDelegates::GetOnPostEngineInit().AddLambda([]() { FPuppetSlateKeyTap::Get(); });

		UPuppetInputComponent::EditorViewProvider() = [](FTransform& Out) -> bool
		{
			const FLevelEditorViewportClient* Client = GCurrentLevelEditingViewportClient;
			if (!Client && GEditor)
			{
				// No viewport has had focus yet: use the first perspective level viewport.
				for (const FLevelEditorViewportClient* Candidate : GEditor->GetLevelViewportClients())
				{
					if (Candidate && Candidate->IsPerspective())
					{
						Client = Candidate;
						break;
					}
				}
			}
			if (!Client)
			{
				return false;
			}
			Out = FTransform(Client->GetViewRotation(), Client->GetViewLocation());
			return true;
		};
	}

	virtual void ShutdownModule() override
	{
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(PuppeteerPanelTabId);
		}
		FPuppetNamePickerCustomization::Unregister();
		FPuppetSlateKeyTap::Shutdown();
		UPuppetInputComponent::EditorViewProvider() = nullptr;
	}
};

IMPLEMENT_MODULE(FVRPuppeteerEditorModule, VRPuppeteerEditor);
