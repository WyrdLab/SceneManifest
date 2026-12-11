// USceneManifestLibrary, part 1 of 4: the enum names, collecting actors and components, the coordinate wrappers,
// the component utilities and the file dialogs. Export: SceneManifestLibraryExport.cpp; import (parse and spawn):
// SceneManifestLibraryImport.cpp; JSON writing: SceneManifestLibraryJson.cpp.
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"

#include "Camera/CameraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Brush.h"
#include "Engine/Light.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/Volume.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/Paths.h"

#if WITH_EDITOR
#include "Editor.h"
#include "EditorUtilityLibrary.h"
#include "DesktopPlatformModule.h"
#include "IDesktopPlatform.h"
#endif

// ============================================================================
// COORDINATE SYSTEM STRING CONVERSION
// ============================================================================

FString USceneManifestLibrary::CoordinateSystemToString(EManifestCoordinateSystem System)
{
	switch (System)
	{
	case EManifestCoordinateSystem::LH_ZUp:
		return TEXT("LH_ZUp");
	case EManifestCoordinateSystem::LH_YUp:
		return TEXT("LH_YUp");
	case EManifestCoordinateSystem::RH_YUp:
		return TEXT("RH_YUp");
	case EManifestCoordinateSystem::RH_ZUp:
		return TEXT("RH_ZUp");
	default:
		return TEXT("LH_ZUp");
	}
}

EManifestCoordinateSystem USceneManifestLibrary::StringToCoordinateSystem(const FString& String)
{
	if (String.Equals(TEXT("LH_YUp"), ESearchCase::IgnoreCase))
	{
		return EManifestCoordinateSystem::LH_YUp;
	}
	if (String.Equals(TEXT("RH_YUp"), ESearchCase::IgnoreCase))
	{
		return EManifestCoordinateSystem::RH_YUp;
	}
	if (String.Equals(TEXT("RH_ZUp"), ESearchCase::IgnoreCase))
	{
		return EManifestCoordinateSystem::RH_ZUp;
	}
	// Default to UE native
	return EManifestCoordinateSystem::LH_ZUp;
}

FString USceneManifestLibrary::UnitsToString(EManifestUnits Units)
{
	switch (Units)
	{
	case EManifestUnits::Centimeters:
		return TEXT("Centimeters");
	case EManifestUnits::Millimeters:
		return TEXT("Millimeters");
	case EManifestUnits::Meters:
		return TEXT("Meters");
	case EManifestUnits::Inches:
		return TEXT("Inches");
	case EManifestUnits::Feet:
		return TEXT("Feet");
	default:
		return TEXT("Centimeters");
	}
}

EManifestUnits USceneManifestLibrary::StringToUnits(const FString& String)
{
	if (String.Equals(TEXT("Millimeters"), ESearchCase::IgnoreCase) || String.Equals(TEXT("mm"), ESearchCase::IgnoreCase))
	{
		return EManifestUnits::Millimeters;
	}
	if (String.Equals(TEXT("Meters"), ESearchCase::IgnoreCase) || String.Equals(TEXT("m"), ESearchCase::IgnoreCase))
	{
		return EManifestUnits::Meters;
	}
	if (String.Equals(TEXT("Inches"), ESearchCase::IgnoreCase) || String.Equals(TEXT("in"), ESearchCase::IgnoreCase))
	{
		return EManifestUnits::Inches;
	}
	if (String.Equals(TEXT("Feet"), ESearchCase::IgnoreCase) || String.Equals(TEXT("ft"), ESearchCase::IgnoreCase))
	{
		return EManifestUnits::Feet;
	}
	// Default
	return EManifestUnits::Centimeters;
}

// ============================================================================
// COMPONENT VALIDATION
// ============================================================================

bool USceneManifestLibrary::ShouldExportComponent(UStaticMeshComponent* Component)
{
	if (!Component)
	{
		return false;
	}

	// Must have a valid mesh
	if (!Component->GetStaticMesh())
	{
		return false;
	}

	// Must be visible
	if (!Component->IsVisible())
	{
		return false;
	}

	// Check the owning actor - skip world infrastructure
	AActor* Owner = Component->GetOwner();
	if (!Owner)
	{
		return false;
	}

	// Exclude common non-exportable actors
	if (Owner->IsA<AWorldSettings>() ||
		Owner->IsA<AVolume>() ||
		Owner->IsA<ABrush>() ||
		Owner->IsA<ALight>() ||
		Owner->IsA<ACameraActor>() ||
		Owner->IsA<APlayerStart>() ||
		Owner->IsA<ADefaultPawn>())
	{
		return false;
	}

	// Exclude by name patterns
	FString ActorName = Owner->GetName();
	if (ActorName.StartsWith(TEXT("WorldSettings")) ||
		ActorName.StartsWith(TEXT("AbstractNav")) ||
		ActorName.StartsWith(TEXT("NavigationData")) ||
		ActorName.StartsWith(TEXT("AtmosphericFog")) ||
		ActorName.StartsWith(TEXT("SkyAtmosphere")) ||
		ActorName.StartsWith(TEXT("SkyLight")) ||
		ActorName.StartsWith(TEXT("ExponentialHeightFog")))
	{
		return false;
	}

	return true;
}

bool USceneManifestLibrary::IsTargetActor(AActor* Actor, USceneManifestConfig* Config)
{
	if (!Actor)
	{
		return false;
	}

	// ATargetPoint is always a target actor
	if (Actor->IsA<ATargetPoint>())
	{
		return true;
	}

	// Other actors can be marked as targets via tag
	FName TargetTag = Config ? Config->TargetActorTag : FName(TEXT("ManifestTarget"));
	
	if (!TargetTag.IsNone() && Actor->Tags.Contains(TargetTag))
	{
		return true;
	}

	return false;
}

TArray<UStaticMeshComponent*> USceneManifestLibrary::CollectStaticMeshComponents(bool bSelectedOnly)
{
	TArray<UStaticMeshComponent*> Result;

#if WITH_EDITOR
	TArray<AActor*> Actors = CollectActors(bSelectedOnly);
	const TSet<AActor*> ActorSet(Actors);
	
	for (AActor* Actor : Actors)
	{
		// A child actor whose parent is listed: its components come with the parent's (child actors included below)
		if (!Actor || IsExportedThroughParent(Actor, ActorSet))
		{
			continue;
		}

		// Get all static mesh components from this actor
		TArray<UStaticMeshComponent*> Components;
		Actor->GetComponents<UStaticMeshComponent>(Components, true);

		for (UStaticMeshComponent* SMC : Components)
		{
			if (ShouldExportComponent(SMC))
			{
				Result.Add(SMC);
			}
		}
	}
#endif

	return Result;
}

// ============================================================================
// COORDINATE CONVERSION UTILITIES
// ============================================================================

FVector USceneManifestLibrary::ConvertLocationToTarget(
	const FManifestCoordinateSettings& Settings,
	const FVector& UELocation)
{
	return Settings.ConvertLocationToTarget(UELocation);
}

FVector USceneManifestLibrary::ConvertLocationToUE(
	const FManifestCoordinateSettings& Settings,
	const FVector& TargetLocation)
{
	return Settings.ConvertLocationToUE(TargetLocation);
}

void USceneManifestLibrary::ConvertTransformToTarget(
	const FManifestCoordinateSettings& Settings,
	const FVector& UELocation,
	const FRotator& UERotation,
	const FVector& UEScale,
	FVector& OutLocation,
	FRotator& OutRotation,
	FVector& OutScale)
{
	OutLocation = Settings.ConvertLocationToTarget(UELocation);
	OutRotation = Settings.ConvertRotationToTarget(UERotation);
	OutScale = Settings.ConvertScaleToTarget(UEScale);
}

void USceneManifestLibrary::ConvertTransformToUE(
	const FManifestCoordinateSettings& Settings,
	const FVector& TargetLocation,
	const FRotator& TargetRotation,
	const FVector& TargetScale,
	FVector& OutLocation,
	FRotator& OutRotation,
	FVector& OutScale)
{
	OutLocation = Settings.ConvertLocationToUE(TargetLocation);
	OutRotation = Settings.ConvertRotationToUE(TargetRotation);
	OutScale = Settings.ConvertScaleToUE(TargetScale);
}

// ============================================================================
// UTILITY FUNCTIONS
// ============================================================================

UStaticMeshComponent* USceneManifestLibrary::GetPrimaryStaticMeshComponent(AActor* Actor)
{
	if (!Actor)
	{
		return nullptr;
	}

	// For StaticMeshActor, get its component directly
	if (AStaticMeshActor* SMActor = Cast<AStaticMeshActor>(Actor))
	{
		return SMActor->GetStaticMeshComponent();
	}

	// Try root component first
	UStaticMeshComponent* RootSMC = Cast<UStaticMeshComponent>(Actor->GetRootComponent());
	if (RootSMC && RootSMC->GetStaticMesh())
	{
		return RootSMC;
	}

	// Find first static mesh component with a valid mesh
	TArray<UStaticMeshComponent*> Components;
	Actor->GetComponents<UStaticMeshComponent>(Components);
	
	for (UStaticMeshComponent* SMC : Components)
	{
		if (SMC && SMC->GetStaticMesh())
		{
			return SMC;
		}
	}

	return nullptr;
}

TArray<UStaticMeshComponent*> USceneManifestLibrary::GetAllStaticMeshComponents(AActor* Actor, bool bIncludeChildren)
{
	TArray<UStaticMeshComponent*> Components;
	if (Actor)
	{
		Actor->GetComponents<UStaticMeshComponent>(Components, bIncludeChildren);
	}
	return Components;
}

// ============================================================================
// INTERNAL HELPERS
// ============================================================================

bool USceneManifestLibrary::IsExportedThroughParent(AActor* Actor, const TSet<AActor*>& Actors)
{
	for (AActor* Parent = Actor ? Actor->GetParentActor() : nullptr; Parent; Parent = Parent->GetParentActor())
	{
		if (Actors.Contains(Parent))
		{
			return true;
		}
	}
	return false;
}

TArray<AActor*> USceneManifestLibrary::CollectActors(bool bSelectedOnly)
{
	TArray<AActor*> Result;

#if WITH_EDITOR
	if (bSelectedOnly)
	{
		Result = UEditorUtilityLibrary::GetSelectionSet();
	}
	else
	{
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (World)
		{
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				Result.Add(*It);
			}
		}
	}
#endif

	return Result;
}

FString USceneManifestLibrary::GetCurrentLevelName()
{
#if WITH_EDITOR
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (World)
	{
		FString LevelName = World->GetMapName();
		
		// Remove any path prefix and streaming level prefixes
		LevelName = FPaths::GetBaseFilename(LevelName);
		
		// Remove common prefixes like "UEDPIE_0_" from PIE sessions
		if (LevelName.StartsWith(TEXT("UEDPIE_")))
		{
			int32 UnderscoreIndex;
			if (LevelName.FindChar('_', UnderscoreIndex))
			{
				// Find second underscore
				FString Remainder = LevelName.Mid(UnderscoreIndex + 1);
				if (Remainder.FindChar('_', UnderscoreIndex))
				{
					LevelName = Remainder.Mid(UnderscoreIndex + 1);
				}
			}
		}
		
		// Clean up any invalid filename characters
		LevelName = FPaths::MakeValidFileName(LevelName);
		
		if (!LevelName.IsEmpty())
		{
			return LevelName;
		}
	}
#endif
	return TEXT("Scene");
}

FString USceneManifestLibrary::GetSavePath(const FString& ProvidedPath, bool bSelectedOnly)
{
	if (!ProvidedPath.IsEmpty())
	{
		return ProvidedPath;
	}

#if WITH_EDITOR
	IDesktopPlatform* Platform = FDesktopPlatformModule::Get();
	if (Platform)
	{
		// Build default filename from level name
		FString LevelName = GetCurrentLevelName();
		FString DefaultFilename;
		if (bSelectedOnly)
		{
			DefaultFilename = FString::Printf(TEXT("%s_Selected_Manifest.json"), *LevelName);
		}
		else
		{
			DefaultFilename = FString::Printf(TEXT("%s_Manifest.json"), *LevelName);
		}
		
		TArray<FString> OutFiles;

		if (Platform->SaveFileDialog(
			nullptr,
			TEXT("Save Scene Manifest"),
			FPaths::ProjectSavedDir(),
			DefaultFilename,
			TEXT("JSON Files (*.json)|*.json"),
			EFileDialogFlags::None,
			OutFiles) && OutFiles.Num() > 0)
		{
			return OutFiles[0];
		}
	}
#endif

	return FString();
}

FString USceneManifestLibrary::GetLoadPath(const FString& ProvidedPath)
{
	if (!ProvidedPath.IsEmpty())
	{
		return ProvidedPath;
	}

#if WITH_EDITOR
	IDesktopPlatform* Platform = FDesktopPlatformModule::Get();
	if (Platform)
	{
		TArray<FString> OutFiles;

		if (Platform->OpenFileDialog(
			nullptr,
			TEXT("Open Scene Manifest"),
			FPaths::ProjectSavedDir(),
			TEXT(""),
			TEXT("JSON Files (*.json)|*.json"),
			EFileDialogFlags::None,
			OutFiles) && OutFiles.Num() > 0)
		{
			return OutFiles[0];
		}
	}
#endif

	return FString();
}
