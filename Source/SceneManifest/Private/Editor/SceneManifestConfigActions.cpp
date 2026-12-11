#include "Editor/SceneManifestConfigActions.h"
#include "SceneManifestModule.h"
#include "Core/SceneManifestTypes.h"
#include "ToolMenus.h"
#include "Modules/ModuleManager.h"

#define LOCTEXT_NAMESPACE "SceneManifestConfigActions"

FText FSceneManifestConfigActions::GetName() const
{
	return LOCTEXT("SceneManifestConfig", "Scene Manifest Config");
}

FColor FSceneManifestConfigActions::GetTypeColor() const
{
	return FColor(201, 29, 85); // Default DataAsset red
}

UClass* FSceneManifestConfigActions::GetSupportedClass() const
{
	return USceneManifestConfig::StaticClass();
}

uint32 FSceneManifestConfigActions::GetCategories()
{
	return EAssetTypeCategories::Misc;
}

void FSceneManifestConfigActions::GetActions(const TArray<UObject*>& InObjects, FToolMenuSection& Section)
{
	// Get the first selected config
	TArray<TWeakObjectPtr<USceneManifestConfig>> Configs;
	for (UObject* Obj : InObjects)
	{
		if (USceneManifestConfig* Config = Cast<USceneManifestConfig>(Obj))
		{
			Configs.Add(Config);
		}
	}

	if (Configs.Num() == 0)
	{
		return;
	}

	// Add "Open Scene Manifest" action
	Section.AddMenuEntry(
		"OpenSceneManifest",
		LOCTEXT("OpenSceneManifest", "Open Scene Manifest"),
		LOCTEXT("OpenSceneManifestTooltip", "Open Scene Manifest dialog with this config"),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateLambda([Configs]()
			{
				if (Configs.Num() > 0 && Configs[0].IsValid())
				{
					FSceneManifestModule& Module = FModuleManager::GetModuleChecked<FSceneManifestModule>("SceneManifest");
					Module.OpenManifestDialogWithConfig(Configs[0].Get());
				}
			})
		)
	);
}

#undef LOCTEXT_NAMESPACE
