#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FToolBarBuilder;
class FMenuBuilder;
class USceneManifestConfig;
class SWindow;
class IAssetTypeActions;

/**
 * Scene Manifest plugin module.
 * Provides toolbar integration for export/import operations.
 */
class SCENEMANIFEST_API FSceneManifestModule : public IModuleInterface
{
public:
	// IModuleInterface
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	/**
	 * Opens the manifest dialog popup
	 * OpenManifestDialogWithConfig(nullptr): a new dialog starts with no config picked, an open one keeps
	 * its pick. The Window menu's and the level editor toolbar's Scene Manifest entries run it.
	 */
	void OpenManifestDialog();

	/**
	 * Opens the manifest dialog with a specific config pre-selected
	 * A fixed-size 350 x 320 top-level window, not parented to the editor's. One at a time: when the
	 * dialog is already open it is brought to the front, and a Config given is selected in it
	 * (SSceneManifestDialog::SelectConfig), so a config's Content Browser action "Open Scene Manifest"
	 * selects that config whether the dialog is open or not.
	 * @param Config  The config the dialog's picker starts with, or takes when the dialog is open; null
	 *                starts with none, and leaves an open dialog's pick as it is.
	 */
	void OpenManifestDialogWithConfig(USceneManifestConfig* Config);

private:
	// Menu/Toolbar registration
	void RegisterMenus();

private:
	TWeakPtr<SWindow> ManifestDialogWindow;
	TWeakPtr<class SSceneManifestDialog> ManifestDialog;
	TSharedPtr<class IAssetTypeActions> ConfigAssetActions;
};
