using UnrealBuildTool;

public class VRPuppeteerLiveLink : ModuleRules
{
	public VRPuppeteerLiveLink(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"LiveLinkInterface",
			"VRPuppeteerRuntime",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"LiveLinkXR",
			"ControlRig",
			// The Live Link Face (ARKit) UDP listener
			"Sockets",
			"Networking",
		});
	}
}
