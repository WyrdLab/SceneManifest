#include "SceneManifestModule.h"
#include "Editor/SceneManifestStyle.h"
#include "Editor/SceneManifestConfigActions.h"
#include "Editor/SSceneManifestDialog.h"

#include "ToolMenus.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "Widgets/SWindow.h"
#include "Framework/Application/SlateApplication.h"

#define LOCTEXT_NAMESPACE "FSceneManifestModule"

void FSceneManifestModule::StartupModule()
{
	UE_LOG(LogTemp, Log, TEXT("SceneManifest: Module loaded"));

	FSceneManifestStyle::Initialize();
	FSceneManifestStyle::ReloadTextures();

	// Register asset type actions for right-click context menu
	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
	ConfigAssetActions = MakeShareable(new FSceneManifestConfigActions());
	AssetTools.RegisterAssetTypeActions(ConfigAssetActions.ToSharedRef());

	UToolMenus::RegisterStartupCallback(
		FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FSceneManifestModule::RegisterMenus));
}

void FSceneManifestModule::ShutdownModule()
{
	UE_LOG(LogTemp, Log, TEXT("SceneManifest: Module unloaded"));

	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);

	// Unregister asset type actions
	if (FModuleManager::Get().IsModuleLoaded("AssetTools") && ConfigAssetActions.IsValid())
	{
		IAssetTools& AssetTools = FModuleManager::GetModuleChecked<FAssetToolsModule>("AssetTools").Get();
		AssetTools.UnregisterAssetTypeActions(ConfigAssetActions.ToSharedRef());
	}

	FSceneManifestStyle::Shutdown();
}

void FSceneManifestModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);

	// Add to Window menu - opens the same dialog as toolbar
	{
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Window");
		FToolMenuSection& Section = Menu->FindOrAddSection("LevelEditor");
		
		Section.AddMenuEntry(
			"SceneManifest",
			LOCTEXT("SceneManifestMenu", "Scene Manifest"),
			LOCTEXT("SceneManifestMenuTooltip", "Open Scene Manifest export/import dialog"),
			FSceneManifestStyle::GetToolbarIcon(),
			FUIAction(FExecuteAction::CreateRaw(this, &FSceneManifestModule::OpenManifestDialog))
		);
	}

	// Add toolbar button that opens our dialog
	{
		UToolMenu* ToolbarMenu = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar");
		FToolMenuSection& Section = ToolbarMenu->FindOrAddSection("PluginTools");

		FToolMenuEntry& Entry = Section.AddEntry(FToolMenuEntry::InitToolBarButton(
			"SceneManifest",
			FUIAction(FExecuteAction::CreateRaw(this, &FSceneManifestModule::OpenManifestDialog)),
			LOCTEXT("SceneManifestButton", "Scene Manifest"),
			LOCTEXT("SceneManifestButtonTooltip", "Open Scene Manifest export/import dialog"),
			FSceneManifestStyle::GetToolbarIcon()
		));
	}
}

void FSceneManifestModule::OpenManifestDialog()
{
	OpenManifestDialogWithConfig(nullptr);
}

void FSceneManifestModule::OpenManifestDialogWithConfig(USceneManifestConfig* Config)
{
	UE_LOG(LogTemp, Log, TEXT("SceneManifest: OpenManifestDialog called"));

	// If window already exists, select the config it is opened with, and bring it to front
	if (ManifestDialogWindow.IsValid())
	{
		if (TSharedPtr<SSceneManifestDialog> Dialog = ManifestDialog.Pin())
		{
			Dialog->SelectConfig(Config);
		}
		ManifestDialogWindow.Pin()->BringToFront();
		return;
	}

	// Create the dialog window as a standalone top-level window
	TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(LOCTEXT("DialogWindowTitle", "Scene Manifest"))
		.ClientSize(FVector2D(350, 320))
		.SupportsMinimize(false)
		.SupportsMaximize(false)
		.IsTopmostWindow(false)
		.SizingRule(ESizingRule::FixedSize)
		.AutoCenter(EAutoCenter::PreferredWorkArea);

	TSharedRef<SSceneManifestDialog> DialogContent = SNew(SSceneManifestDialog)
		.InitialConfig(Config)
		.OnClosed(FOnDialogClosed::CreateLambda([this]()
		{
			ManifestDialogWindow.Reset();
		}));

	Window->SetContent(DialogContent);

	// Add as independent window (not parented to main editor)
	FSlateApplication::Get().AddWindow(Window, true);
	ManifestDialogWindow = Window;
	ManifestDialog = DialogContent;
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FSceneManifestModule, SceneManifest)
