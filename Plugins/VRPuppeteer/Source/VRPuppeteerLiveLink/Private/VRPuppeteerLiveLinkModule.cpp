#include "Modules/ModuleManager.h"

#include "PuppetLiveLinkSource.h"

// Live Link side of VRPuppeteer: the monitor front end (UPuppetLiveLinkXRSource) and rig driver A
// (UPuppetLiveLinkRigDriver, publishing through the shared FPuppetLiveLinkSource).
class FVRPuppeteerLiveLinkModule : public FDefaultModuleImpl
{
public:
	virtual void ShutdownModule() override
	{
		FPuppetLiveLinkSource::Shutdown();
	}
};

IMPLEMENT_MODULE(FVRPuppeteerLiveLinkModule, VRPuppeteerLiveLink);
