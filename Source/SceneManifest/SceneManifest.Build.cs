// SceneManifest.Build.cs
using UnrealBuildTool;

public class SceneManifest : ModuleRules
{
	public SceneManifest(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			// No public header includes Json; SceneManifestLibrary.h forward-declares FJsonValue.
			"Json",

			// Editor functionality
			"UnrealEd",
			"Blutility",
			"AssetTools",
			
			// UI/Slate
			"Slate",
			"SlateCore",
			"ToolMenus",
			"PropertyEditor",   // SObjectPropertyEntryBox (PropertyCustomizationHelpers.h) in SSceneManifestDialog
			
			// Desktop platform for file dialogs
			"DesktopPlatform",
			
			// Projects for plugin manager
			"Projects"
		});
	}
}
