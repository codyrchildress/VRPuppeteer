using UnrealBuildTool;

public class VRPuppeteerRuntime : ModuleRules
{
	public VRPuppeteerRuntime(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"HeadMountedDisplay",
			"ControlRig",
			"RigVM",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"AnimationCore", // two-bone IK (Puppet Reach)
			"AssetRegistry",
			"OptimusCore", // DG_PuppetSquash deformer variables
			"ComputeFramework", // included by OptimusDeformerInstance.h
		});
	}
}
