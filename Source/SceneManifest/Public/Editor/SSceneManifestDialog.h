#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class USceneManifestConfig;

DECLARE_DELEGATE(FOnDialogClosed);

/**
 * Simple dialog for Scene Manifest export/import operations.
 * Provides config asset picker and action buttons.
 */
class SCENEMANIFEST_API SSceneManifestDialog : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSceneManifestDialog) 
		: _InitialConfig(nullptr)
	{}
		SLATE_EVENT(FOnDialogClosed, OnClosed)
		SLATE_ARGUMENT(USceneManifestConfig*, InitialConfig)
	SLATE_END_ARGS()

	/**
	 * Build the dialog: the config picker, the Export All, Export Selected and Import buttons (each runs
	 * its USceneManifestLibrary call with the picked config and reports it in a notification), and Close.
	 * @param InArgs  InitialConfig: the config the picker starts with (held weakly; null: none). OnClosed:
	 *                run when the Close button closes the dialog, not when its window is closed another way.
	 */
	void Construct(const FArguments& InArgs);

	/**
	 * The config the picker holds now.
	 * @return The picked config; null when none is picked, or when the picked one has been deleted (it is held weakly).
	 */
	USceneManifestConfig* GetConfig() const;

	/**
	 * Put a config in the picker, as picking it there would.
	 * @param Config  The config; null leaves the picker as it is (clear it in the picker itself).
	 */
	void SelectConfig(USceneManifestConfig* Config);

private:
	// Button handlers
	FReply OnExportAllClicked();
	FReply OnExportSelectedClicked();
	FReply OnImportClicked();
	FReply OnCloseClicked();

	// Config picker
	FString OnGetConfigPath() const;
	void OnConfigSelected(const FAssetData& AssetData);

	// Helpers
	void CloseDialog();
	void ShowResultNotification(const FText& Message, bool bSuccess);

private:
	FOnDialogClosed OnClosed;
	TWeakObjectPtr<USceneManifestConfig> SelectedConfig;
	TWeakPtr<SWindow> ParentWindow;
};
