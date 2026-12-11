#pragma once

#include "CoreMinimal.h"
#include "AssetTypeActions_Base.h"

class USceneManifestConfig;

/**
 * Asset type actions for USceneManifestConfig.
 * Adds right-click context menu options in Content Browser.
 */
class FSceneManifestConfigActions : public FAssetTypeActions_Base
{
public:
	// FAssetTypeActions_Base interface
	virtual FText GetName() const override;
	virtual FColor GetTypeColor() const override;
	virtual UClass* GetSupportedClass() const override;
	virtual uint32 GetCategories() override;
	
	virtual bool HasActions(const TArray<UObject*>& InObjects) const override { return true; }
	virtual void GetActions(const TArray<UObject*>& InObjects, struct FToolMenuSection& Section) override;
};
