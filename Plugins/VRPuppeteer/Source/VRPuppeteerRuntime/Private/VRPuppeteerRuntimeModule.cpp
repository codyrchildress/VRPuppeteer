#include "Modules/ModuleManager.h"
#include "VRPuppeteerLog.h"

#include "EnhancedInputDeveloperSettings.h"
#include "InputMappingContext.h"
#include "Misc/CoreDelegates.h"
#include "UObject/StrongObjectPtr.h"

DEFINE_LOG_CATEGORY(LogVRPuppeteer);

/**
 * Loads Enhanced Input's Default Mapping Contexts as soon as the engine has started, and keeps them loaded.
 *
 * OpenXR builds its action sets from the Default Mapping Contexts when its XR session starts, and only sees
 * contexts that are already in memory. With VR Preview the session starts at Play, after Enhanced Input has
 * loaded them. With -xrtrackingonly the session starts while the editor is still starting up, before anything has
 * loaded IMC_Puppeteer, and OpenXR logs 'Default Mapping Contexts contains an Input Mapping Context set to "None"'.
 * Then no button reaches Enhanced Input in monitor mode.
 */
class FVRPuppeteerRuntimeModule : public FDefaultModuleImpl
{
public:
	virtual void StartupModule() override
	{
		if (GIsRunning)
		{
			LoadDefaultMappingContexts();
		}
		else
		{
			PostEngineInitHandle = FCoreDelegates::GetOnPostEngineInit().AddRaw(this, &FVRPuppeteerRuntimeModule::LoadDefaultMappingContexts);
		}
	}

	virtual void ShutdownModule() override
	{
		FCoreDelegates::GetOnPostEngineInit().Remove(PostEngineInitHandle);
		LoadedContexts.Reset();
	}

private:
	void LoadDefaultMappingContexts()
	{
		const UEnhancedInputDeveloperSettings* Settings = GetDefault<UEnhancedInputDeveloperSettings>();
		if (!Settings || !Settings->bEnableDefaultMappingContexts)
		{
			return;
		}
		for (const FDefaultContextSetting& Context : Settings->DefaultMappingContexts)
		{
			if (Context.InputMappingContext.IsNull())
			{
				continue;
			}
			if (const UInputMappingContext* IMC = Context.InputMappingContext.LoadSynchronous())
			{
				LoadedContexts.Emplace(IMC);
				UE_LOG(LogVRPuppeteer, Log, TEXT("Preloaded default mapping context %s for OpenXR"), *IMC->GetPathName());
			}
			else
			{
				UE_LOG(LogVRPuppeteer, Warning, TEXT("Default mapping context %s could not be loaded; OpenXR will not bind its keys"), *Context.InputMappingContext.ToString());
			}
		}
	}

	FDelegateHandle PostEngineInitHandle;
	TArray<TStrongObjectPtr<const UInputMappingContext>> LoadedContexts;
};

IMPLEMENT_MODULE(FVRPuppeteerRuntimeModule, VRPuppeteerRuntime);
