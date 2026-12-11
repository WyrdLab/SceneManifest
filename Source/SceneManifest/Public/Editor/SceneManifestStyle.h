#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateStyle.h"
#include "Styling/SlateTypes.h"

/**
 * Slate style set for Scene Manifest plugin UI elements.
 */
class FSceneManifestStyle
{
public:
	/**
	 * Create and register the style set, once (a second call does nothing). Its content root is the
	 * plugin's Resources folder; a SceneManifestIcon.svg there, else a SceneManifestIcon.png, becomes the
	 * toolbar icon.
	 */
	static void Initialize();
	/**
	 * Unregister and release the style set. Only after Initialize: with no set, dereferencing it fails a
	 * check(); an ensure fails when something else still holds the set.
	 */
	static void Shutdown();

	/**
	 * Make the Slate renderer reload every texture resource (all of them, not only this set's); nothing
	 * when Slate is not initialized.
	 */
	static void ReloadTextures();

	/**
	 * The style set.
	 * @return The set Initialize made; only between Initialize and Shutdown (outside them, dereferencing
	 *         the set fails a check()).
	 */
	static const ISlateStyle& Get();
	/**
	 * The style set's name.
	 * @return "SceneManifestStyle", the name the set is registered under.
	 */
	static FName GetStyleSetName();

	/**
	 * Get toolbar icon - returns custom icon if available, otherwise default
	 * @return "SceneManifest.ToolbarIcon" of this set when Initialize found a custom icon file, else the
	 *         editor's "Icons.Documentation".
	 */
	static FSlateIcon GetToolbarIcon();

private:
	static TSharedRef<class FSlateStyleSet> Create();
	static TSharedPtr<class FSlateStyleSet> StyleInstance;
	static bool bHasCustomIcon;
};
