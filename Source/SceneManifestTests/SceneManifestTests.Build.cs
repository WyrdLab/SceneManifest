// SceneManifestTests.Build.cs
// Test-only module holding the UE Automation tests of the SceneManifest plugin (SceneManifest.*).
// Editor type (SceneManifest.uplugin), so it loads in the editor, UnrealEditor-Cmd -nullrhi included, and never ships.
using UnrealBuildTool;

public class SceneManifestTests : ModuleRules
{
	public SceneManifestTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// No unity build: each test file compiles alone, so none leans on a neighbour's includes.
		bUseUnity = false;

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"SceneManifest",
			// The tests read the written manifests back with the engine's JSON reader (FJsonSerializer).
			"Json",
			// GEditor: the import and whole-level export run in the editor world.
			"UnrealEd",
			// The dialog test opens SSceneManifestDialog's window.
			"Slate",
			"SlateCore",
		});
	}
}
