using UnrealBuildTool;

public class VRPuppeteerEditor : ModuleRules
{
	public VRPuppeteerEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"Slate",
			"SlateCore",
			"VRPuppeteerRuntime",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd",
			"ApplicationCore", // clipboard (character setup)
			"PropertyEditor",
			"PythonScriptPlugin", // the starter rig builder
			"EnhancedInput", // Set up project: the default mapping context
			"AssetTools",
			"WorkspaceMenuStructure",
			// Bake: Level Sequences, Control Rig tracks, spawnables
			"AssetRegistry",
			"ControlRig",
			"ControlRigEditor",
			"LevelSequence",
			"LevelSequenceEditor",
			"MovieScene",
			"MovieSceneTracks",
			"RigVM",
			"SequencerScripting",
			// Rig setup: measuring the skin (lids)
			"AnimationCore",
			"MeshDescription",
			"SkeletalMeshDescription",
			// Face capture: this PC's address for the Live Link Face app
			"Sockets",
		});
	}
}
