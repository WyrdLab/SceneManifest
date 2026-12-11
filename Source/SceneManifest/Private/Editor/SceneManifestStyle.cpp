#include "Editor/SceneManifestStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/SlateStyleRegistry.h"
#include "Styling/SlateStyleMacros.h"
#include "Styling/StyleColors.h"
#include "Styling/AppStyle.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"

#define RootToContentDir Style->RootToContentDir

TSharedPtr<FSlateStyleSet> FSceneManifestStyle::StyleInstance = nullptr;
bool FSceneManifestStyle::bHasCustomIcon = false;

void FSceneManifestStyle::Initialize()
{
	if (!StyleInstance.IsValid())
	{
		StyleInstance = Create();
		FSlateStyleRegistry::RegisterSlateStyle(*StyleInstance);
	}
}

void FSceneManifestStyle::Shutdown()
{
	FSlateStyleRegistry::UnRegisterSlateStyle(*StyleInstance);
	ensure(StyleInstance.IsUnique());
	StyleInstance.Reset();
}

FName FSceneManifestStyle::GetStyleSetName()
{
	static FName StyleSetName(TEXT("SceneManifestStyle"));
	return StyleSetName;
}

FSlateIcon FSceneManifestStyle::GetToolbarIcon()
{
	if (bHasCustomIcon)
	{
		return FSlateIcon(GetStyleSetName(), "SceneManifest.ToolbarIcon");
	}
	// Fallback to built-in icon
	return FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Documentation");
}

TSharedRef<FSlateStyleSet> FSceneManifestStyle::Create()
{
	TSharedRef<FSlateStyleSet> Style = MakeShareable(new FSlateStyleSet("SceneManifestStyle"));
	
	// Set content root to plugin's Resources folder
	TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin("SceneManifest");
	if (Plugin.IsValid())
	{
		FString ResourcesPath = Plugin->GetBaseDir() / TEXT("Resources");
		Style->SetContentRoot(ResourcesPath);
		
		// Check if custom icon exists (SVG or PNG)
		FString SvgPath = ResourcesPath / TEXT("SceneManifestIcon.svg");
		FString PngPath = ResourcesPath / TEXT("SceneManifestIcon.png");
		
		const FVector2D Icon20x20(20.0f, 20.0f);
		
		if (FPaths::FileExists(SvgPath))
		{
			Style->Set("SceneManifest.ToolbarIcon", new IMAGE_BRUSH_SVG(TEXT("SceneManifestIcon"), Icon20x20));
			bHasCustomIcon = true;
			UE_LOG(LogTemp, Log, TEXT("SceneManifest: Using custom SVG icon"));
		}
		else if (FPaths::FileExists(PngPath))
		{
			Style->Set("SceneManifest.ToolbarIcon", new IMAGE_BRUSH(TEXT("SceneManifestIcon"), Icon20x20));
			bHasCustomIcon = true;
			UE_LOG(LogTemp, Log, TEXT("SceneManifest: Using custom PNG icon"));
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("SceneManifest: No custom icon found, using default"));
		}
	}
	
	return Style;
}

void FSceneManifestStyle::ReloadTextures()
{
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().GetRenderer()->ReloadTextureResources();
	}
}

const ISlateStyle& FSceneManifestStyle::Get()
{
	return *StyleInstance;
}
