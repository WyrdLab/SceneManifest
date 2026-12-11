// SceneManifest.Dialog.ReopenTakesConfig: opening the dialog with a config while it is already open selects that
// config (a config's Content Browser action "Open Scene Manifest" runs OpenManifestDialogWithConfig).
#include "Core/SceneManifestTypes.h"
#include "Editor/SSceneManifestDialog.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/AutomationTest.h"
#include "Modules/ModuleManager.h"
#include "SceneManifestModule.h"
#include "SceneManifestTestHelpers.h"
#include "Widgets/SWindow.h"

using namespace SceneManifestTests;

namespace
{
	/** The open Scene Manifest dialog: the content of the top-level window the module opened, or null. */
	TSharedPtr<SSceneManifestDialog> FindDialog(TSharedPtr<SWindow>& OutWindow)
	{
		for (const TSharedRef<SWindow>& Window : FSlateApplication::Get().GetTopLevelWindows())
		{
			if (Window->GetTitle().ToString() == TEXT("Scene Manifest") && Window->GetContent()->GetType() == TEXT("SSceneManifestDialog"))
			{
				OutWindow = Window;
				return StaticCastSharedRef<SSceneManifestDialog>(Window->GetContent());
			}
		}
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestDialogReopenTest,
	"SceneManifest.Dialog.ReopenTakesConfig", TestFlags)
bool FSceneManifestDialogReopenTest::RunTest(const FString& Parameters)
{
	if (!TestTrue(TEXT("Slate is up"), FSlateApplication::IsInitialized()))
	{
		return true;
	}
	TSharedPtr<SWindow> Window;
	if (!TestFalse(TEXT("no dialog open before the test"), FindDialog(Window).IsValid()))
	{
		return true;
	}
	USceneManifestConfig* A = NewObject<USceneManifestConfig>(GetTransientPackage(), TEXT("SMTest_DialogConfigA"));
	USceneManifestConfig* B = NewObject<USceneManifestConfig>(GetTransientPackage(), TEXT("SMTest_DialogConfigB"));
	FSceneManifestModule& Module = FModuleManager::GetModuleChecked<FSceneManifestModule>(TEXT("SceneManifest"));

	Module.OpenManifestDialogWithConfig(A);
	const TSharedPtr<SSceneManifestDialog> Dialog = FindDialog(Window);
	if (!TestTrue(TEXT("the dialog opened"), Dialog.IsValid()))
	{
		return true;
	}
	TestTrue(TEXT("opened with A: A is selected"), Dialog->GetConfig() == A);

	Module.OpenManifestDialogWithConfig(B);
	TSharedPtr<SWindow> Again;
	TestTrue(TEXT("still one dialog"), FindDialog(Again) == Dialog);
	TestTrue(TEXT("opened again with B: B is selected"), Dialog->GetConfig() == B);

	Module.OpenManifestDialog();
	TestTrue(TEXT("opened again with no config (the menu, the toolbar): B stays selected"), Dialog->GetConfig() == B);

	Window->RequestDestroyWindow();
	FSlateApplication::Get().DestroyWindowImmediately(Window.ToSharedRef());
	return true;
}
