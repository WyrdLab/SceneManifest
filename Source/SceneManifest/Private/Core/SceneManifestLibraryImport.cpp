// USceneManifestLibrary, part 3 of 4: import, from the file to parsed entries and spawned actors (the other parts:
// see SceneManifestLibrary.cpp).
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "SceneManifestEntryFields.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Json.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"

#if WITH_EDITOR
#include "Editor.h"
#endif

// ============================================================================
// IMPORT FUNCTIONS
// ============================================================================

template <typename TValue>
static bool ReadTransformField(const FJsonObject& Entry, const TCHAR* Key, const TCHAR* const (&Names)[3], TValue& Out, FString& OutWhy);

FManifestImportResult USceneManifestLibrary::ImportFromManifest(
	USceneManifestConfig* Config,
	const FString& InputPath)
{
	FManifestImportResult Result;

	FString FinalPath = GetLoadPath(InputPath);
	if (FinalPath.IsEmpty())
	{
		Result.Messages.Add(TEXT("Import cancelled - no file selected"));
		return Result;
	}

	Result.SourcePath = FinalPath;

	// Read file
	FString JsonContent;
	if (!FFileHelper::LoadFileToString(JsonContent, *FinalPath))
	{
		Result.Messages.Add(FString::Printf(TEXT("Failed to read file: %s"), *FinalPath));
		return Result;
	}

	// Parse entries; a skipped entry's line is kept for the result
	TArray<FString> ParseMessages;
	TArray<FManifestEntry> Entries = ParseManifestJson(JsonContent, ParseMessages);
	if (Entries.Num() == 0)
	{
		Result.Messages.Add(TEXT("No valid entries found in manifest"));
		Result.Messages.Append(ParseMessages);
		return Result;
	}

	// Parse metadata for coordinate settings; a bad number in it refuses the file, whatever the config forces: no actor
	// is to spawn at a NaN, and a file that holds one is not to be trusted for the rest
	FManifestMetadata Metadata = ParseManifestMetadata(JsonContent);
	if (!Metadata.Error.IsEmpty())
	{
		Result.Messages.Add(FString::Printf(TEXT("Refused: the manifest's metadata is not usable: %s"), *Metadata.Error));
		Result.Messages.Append(ParseMessages);
		return Result;
	}

	// Determine coordinate settings to use:
	// 1. If config forces override -> use config
	// 2. Else if JSON has metadata -> use metadata
	// 3. Else -> assume UE native (already warned in ParseManifestMetadata)
	FManifestCoordinateSettings CoordSettings;
	
	if (Config && Config->bForceCoordinateSettings)
	{
		CoordSettings = Config->CoordinateSettings;
		Result.Messages.Add(TEXT("Using config coordinate settings (forced override)"));
	}
	else if (Metadata.bWasPresent)
	{
		CoordSettings = Metadata.ToCoordinateSettings();
		Result.Messages.Add(FString::Printf(TEXT("Using JSON metadata: %s, %s, scale %.2f"), 
			*CoordinateSystemToString(Metadata.CoordinateSystem), 
			*UnitsToString(Metadata.Units),
			Metadata.AdditionalScale));
	}
	else
	{
		// Default to UE native - warning already logged by ParseManifestMetadata
		CoordSettings.CoordinateSystem = EManifestCoordinateSystem::LH_ZUp;
		CoordSettings.Units = EManifestUnits::Centimeters;
		CoordSettings.AdditionalScale = 1.0f;
		CoordSettings.Offset = FVector::ZeroVector;
		Result.Messages.Add(TEXT("No coordinate metadata in the file: using UE's own (LH_ZUp, Centimeters)"));
	}

	// A file from before Version 2.0 is read by the 2.0 rules, as it is: no migration. Said, so a changed transform can
	// be told from a bug. A file with no Version reads as the format's own (FManifestMetadata's default), so no line.
	if (Metadata.bWasPresent && Metadata.Version.IsNumeric() && FCString::Atod(*Metadata.Version) < 2.0)
	{
		const FString Line = FString::Printf(TEXT("Written by SceneManifest %s: its transforms are read by the 2.0 rules (2.0 changed "
			"RH_YUp's X axis, and the rotations of every system but LH_ZUp)"), *Metadata.Version);
		UE_LOG(LogTemp, Warning, TEXT("SceneManifest: %s"), *Line);
		Result.Messages.Add(Line);
	}

	// Spawn actors with determined coordinate settings; the spawn's result replaces this one, so the lines said so far
	// (the skipped entries, then the coordinate settings used) are kept after its own.
	// NOTE: after, not in front: Messages[0] stays the spawn's own first line, the reason a failed import gives
	// (SSceneManifestDialog's failure notification shows Messages[0]).
	TArray<FString> Said = MoveTemp(ParseMessages);
	Said.Append(Result.Messages);
	Result = SpawnFromEntriesWithCoordinates(Config, Entries, CoordSettings);
	Result.SourcePath = FinalPath;
	Result.Messages.Append(Said);

	return Result;
}

TArray<FManifestEntry> USceneManifestLibrary::ParseManifestJson(const FString& JsonString, TArray<FString>& OutMessages)
{
	TArray<FManifestEntry> Entries;

	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);
	TSharedPtr<FJsonValue> RootValue;

	if (!FJsonSerializer::Deserialize(Reader, RootValue) || !RootValue.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("SceneManifest: Failed to parse JSON"));
		return Entries;
	}

	// Try new format: { "Manifest": {...}, "Entries": [...] }
	const TSharedPtr<FJsonObject>* RootObj;
	if (RootValue->TryGetObject(RootObj))
	{
		const TArray<TSharedPtr<FJsonValue>>* EntriesArray;
		if ((*RootObj)->TryGetArrayField(TEXT("Entries"), EntriesArray))
		{
			// New format - parse entries from Entries array
			for (int32 Index = 0; Index < EntriesArray->Num(); ++Index)
			{
				FManifestEntry Entry;
				FString Why;
				if (ParseSingleEntry((*EntriesArray)[Index], Entry, Why))
				{
					Entries.Add(Entry);
				}
				else
				{
					const FString Message = FString::Printf(TEXT("Skipped entry %d ('%s'): %s"), Index, *Entry.Name, *Why);
					UE_LOG(LogTemp, Warning, TEXT("SceneManifest: %s"), *Message);
					OutMessages.Add(Message);
				}
			}
			return Entries;
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("SceneManifest: JSON does not contain valid 'Entries' array"));
	return Entries;
}

FManifestMetadata USceneManifestLibrary::ParseManifestMetadata(const FString& JsonString)
{
	FManifestMetadata Metadata;

	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);
	TSharedPtr<FJsonValue> RootValue;

	if (!FJsonSerializer::Deserialize(Reader, RootValue) || !RootValue.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("SceneManifest: No coordinate metadata found - assuming UE native coordinates"));
		return Metadata;
	}

	const TSharedPtr<FJsonObject>* RootObj;
	if (!RootValue->TryGetObject(RootObj))
	{
		UE_LOG(LogTemp, Warning, TEXT("SceneManifest: No coordinate metadata found - assuming UE native coordinates"));
		return Metadata;
	}

	const TSharedPtr<FJsonObject>* ManifestObj;
	if (!(*RootObj)->TryGetObjectField(TEXT("Manifest"), ManifestObj))
	{
		UE_LOG(LogTemp, Warning, TEXT("SceneManifest: No coordinate metadata found - assuming UE native coordinates"));
		return Metadata;
	}

	// Found metadata
	Metadata.bWasPresent = true;

	// Version
	(*ManifestObj)->TryGetStringField(TEXT("Version"), Metadata.Version);

	// Coordinate system
	FString CoordSystemStr;
	if ((*ManifestObj)->TryGetStringField(TEXT("CoordinateSystem"), CoordSystemStr))
	{
		Metadata.CoordinateSystem = StringToCoordinateSystem(CoordSystemStr);
	}

	// Units
	FString UnitsStr;
	if ((*ManifestObj)->TryGetStringField(TEXT("Units"), UnitsStr))
	{
		Metadata.Units = StringToUnits(UnitsStr);
	}

	// Additional scale: when present, a finite JSON number, finite as a float too (the engine's reader takes a bare nan)
	if (const TSharedPtr<FJsonValue> Scale = (*ManifestObj)->TryGetField(TEXT("AdditionalScale")))
	{
		if (Scale->Type != EJson::Number || !FMath::IsFinite((float)Scale->AsNumber()))
		{
			Metadata.Error = FString::Printf(TEXT("AdditionalScale is %s"), Scale->IsNull() ? TEXT("null")
				: Scale->Type != EJson::Number ? TEXT("not a number") : TEXT("not finite"));
		}
		else
		{
			Metadata.AdditionalScale = (float)Scale->AsNumber();
		}
	}

	// Offset: when present, as an entry's Location (three finite numbers, or UE's text form)
	static const TCHAR* const XYZ[3] = { TEXT("X"), TEXT("Y"), TEXT("Z") };
	FString Why;
	if (Metadata.Error.IsEmpty() && !ReadTransformField(**ManifestObj, TEXT("Offset"), XYZ, Metadata.Offset, Why))
	{
		Metadata.Error = Why;
	}

	if (!Metadata.Error.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("SceneManifest: refused metadata: %s"), *Metadata.Error);
	}
	return Metadata;
}

/**
 * Read one of an entry's transform fields, Key (Location, Rotation or Scale), into Out: as an object holding the three
 * members Names, each a finite JSON number, or as UE's text form (InitFromString, "X=1 Y=2 Z=3"), finite too.
 * A field the entry does not have leaves Out as it is.
 * @return false, with OutWhy, when the field is there but is neither, so the entry is to be skipped: a member missing,
 *         null or not a number (a string "1.5" or a bool is not one), a non-finite number (the engine's reader takes a
 *         bare nan), or a text InitFromString refuses.
 */
template <typename TValue>
static bool ReadTransformField(const FJsonObject& Entry, const TCHAR* Key, const TCHAR* const (&Names)[3], TValue& Out, FString& OutWhy)
{
	const TSharedPtr<FJsonValue> Field = Entry.TryGetField(Key);
	if (!Field.IsValid())
	{
		return true;
	}
	const TSharedPtr<FJsonObject>* Obj;
	if (Field->TryGetObject(Obj))
	{
		double Numbers[3];
		for (int32 i = 0; i < 3; ++i)
		{
			const TSharedPtr<FJsonValue> Number = (*Obj)->TryGetField(Names[i]);
			if (!Number.IsValid() || Number->Type != EJson::Number || !FMath::IsFinite(Number->AsNumber()))
			{
				OutWhy = FString::Printf(TEXT("%s.%s is %s"), Key, Names[i],
					!Number.IsValid() ? TEXT("missing") : Number->IsNull() ? TEXT("null")
						: Number->Type != EJson::Number ? TEXT("not a number") : TEXT("not finite"));
				return false;
			}
			Numbers[i] = Number->AsNumber();
		}
		Out = TValue(Numbers[0], Numbers[1], Numbers[2]);
		return true;
	}
	FString Text;
	TValue Parsed = Out;
	if (Field->Type == EJson::String && Field->TryGetString(Text) && Parsed.InitFromString(Text) && !Parsed.ContainsNaN())
	{
		Out = Parsed;
		return true;
	}
	OutWhy = FString::Printf(TEXT("%s is neither an object of numbers nor a text UE reads as one"), Key);
	return false;
}

bool USceneManifestLibrary::ParseSingleEntry(const TSharedPtr<FJsonValue>& JsonValue, FManifestEntry& OutEntry, FString& OutWhy)
{
	const TSharedPtr<FJsonObject>* JsonObj;
	if (!JsonValue->TryGetObject(JsonObj))
	{
		OutWhy = TEXT("not an object");
		return false;
	}

	// Entry type - default to StaticMesh
	FString EntryTypeStr;
	if ((*JsonObj)->TryGetStringField(TEXT("EntryType"), EntryTypeStr))
	{
		if (EntryTypeStr.Equals(TEXT("TargetActor"), ESearchCase::IgnoreCase))
		{
			OutEntry.EntryType = EManifestEntryType::TargetActor;
		}
		else
		{
			OutEntry.EntryType = EManifestEntryType::StaticMesh;
		}
	}

	// Core fields
	(*JsonObj)->TryGetStringField(TEXT("Name"), OutEntry.Name);
	(*JsonObj)->TryGetStringField(TEXT("ActorClass"), OutEntry.ActorClass);
	(*JsonObj)->TryGetStringField(TEXT("MeshPath"), OutEntry.MeshPath);

	// Skip StaticMesh entries without a mesh path (TargetActors don't need one)
	if (OutEntry.EntryType == EManifestEntryType::StaticMesh && OutEntry.MeshPath.IsEmpty())
	{
		OutWhy = TEXT("a StaticMesh entry with no MeshPath");
		return false;
	}

	// Source tracking fields
	(*JsonObj)->TryGetStringField(TEXT("SourceActorClass"), OutEntry.SourceActorClass);
	(*JsonObj)->TryGetStringField(TEXT("SourceActorName"), OutEntry.SourceActorName);
	(*JsonObj)->TryGetStringField(TEXT("SourceComponentName"), OutEntry.SourceComponentName);
	(*JsonObj)->TryGetStringField(TEXT("FolderPath"), OutEntry.FolderPath);

	// Tags
	const TArray<TSharedPtr<FJsonValue>>* TagsArray;
	if ((*JsonObj)->TryGetArrayField(TEXT("Tags"), TagsArray))
	{
		for (const TSharedPtr<FJsonValue>& TagValue : *TagsArray)
		{
			FString Tag;
			if (TagValue->TryGetString(Tag))
			{
				OutEntry.Tags.Add(Tag);
			}
		}
	}

	// Transform - handle both object format and string format; a bad number skips the entry
	static const TCHAR* const XYZ[3] = { TEXT("X"), TEXT("Y"), TEXT("Z") };
	static const TCHAR* const PYR[3] = { TEXT("Pitch"), TEXT("Yaw"), TEXT("Roll") };
	if (!ReadTransformField(**JsonObj, TEXT("Location"), XYZ, OutEntry.Location, OutWhy)
		|| !ReadTransformField(**JsonObj, TEXT("Rotation"), PYR, OutEntry.Rotation, OutWhy)
		|| !ReadTransformField(**JsonObj, TEXT("Scale"), XYZ, OutEntry.Scale, OutWhy))
	{
		return false;
	}

	// Materials
	const TArray<TSharedPtr<FJsonValue>>* MaterialsArray;
	if ((*JsonObj)->TryGetArrayField(TEXT("MaterialPaths"), MaterialsArray))
	{
		for (const TSharedPtr<FJsonValue>& MatValue : *MaterialsArray)
		{
			FString MatPath;
			if (MatValue->TryGetString(MatPath))
			{
				OutEntry.MaterialPaths.Add(MatPath);
			}
		}
	}

	// Custom fields - everything not a fixed field
	for (const auto& Pair : (*JsonObj)->Values)
	{
		if (!SceneManifest::IsFixedEntryField(Pair.Key.ToView()))
		{
			FString Key(Pair.Key.ToView());
			FString Value;
			if (Pair.Value->TryGetString(Value))
			{
				OutEntry.CustomFields.Add(MoveTemp(Key), MoveTemp(Value));
			}
			else
			{
				OutEntry.CustomFields.Add(MoveTemp(Key), Pair.Value->AsString());
			}
		}
	}

	return true;
}

FManifestImportResult USceneManifestLibrary::SpawnFromEntries(
	USceneManifestConfig* Config,
	const TArray<FManifestEntry>& Entries)
{
	// Default to config coordinate settings, or UE native if no config
	FManifestCoordinateSettings CoordSettings;
	if (Config)
	{
		CoordSettings = Config->CoordinateSettings;
	}
	else
	{
		CoordSettings.CoordinateSystem = EManifestCoordinateSystem::LH_ZUp;
		CoordSettings.Units = EManifestUnits::Centimeters;
		CoordSettings.AdditionalScale = 1.0f;
		CoordSettings.Offset = FVector::ZeroVector;
	}
	
	return SpawnFromEntriesWithCoordinates(Config, Entries, CoordSettings);
}

FManifestImportResult USceneManifestLibrary::SpawnFromEntriesWithCoordinates(
	USceneManifestConfig* Config,
	const TArray<FManifestEntry>& Entries,
	const FManifestCoordinateSettings& CoordSettings)
{
	FManifestImportResult Result;

#if WITH_EDITOR
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
#else
	UWorld* World = nullptr;
#endif

	if (!World)
	{
		Result.Messages.Add(TEXT("Error: No valid world context"));
		return Result;
	}

	// Replace existing if configured: the actors already in the world whose class is EXACTLY one an import spawns (an
	// AStaticMeshActor for a StaticMesh entry; for a TargetActor entry the config's TargetActorSpawnClass, else an
	// ATargetPoint), with their labels. Gathered before anything spawns, so an entry's new actor is never among them.
	// NOTE: exact class, never a subclass: a Blueprint of AStaticMeshActor or ATargetPoint, or an
	// AInteractiveFoliageActor, is no actor this import could have spawned, and a TargetActorSpawnClass of AActor would
	// otherwise reach every actor in the world. Each entry then matches only its own kind's class (below).
	UClass* const MeshClass = AStaticMeshActor::StaticClass();
	UClass* const TargetClass = (Config && Config->TargetActorSpawnClass) ? Config->TargetActorSpawnClass.Get() : ATargetPoint::StaticClass();
	TArray<TPair<FString, TWeakObjectPtr<AActor>>> Existing;
	if (Config && Config->bReplaceExisting)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->GetClass() == MeshClass || It->GetClass() == TargetClass)
			{
				Existing.Emplace(It->GetActorLabel(), *It);
			}
		}
	}

	// Spawn new actors
	for (const FManifestEntry& Entry : Entries)
	{
		FString Message;
		AActor* SpawnedActor = SpawnActorFromEntry(Entry, Config, CoordSettings, World, Message);

		if (SpawnedActor)
		{
			Result.AffectedActors.Add(SpawnedActor);
			Result.SpawnedCount++;
		}
		else
		{
			Result.SkippedCount++;
		}

		if (!Message.IsEmpty())
		{
			Result.Messages.Add(Message);
		}

		// The existing actors whose label is exactly this entry's name (case-sensitive: "lamp" is not "Lamp") go only
		// once their replacement is in the world: an entry that spawned nothing (its mesh no longer loads) leaves them.
		// A deleted actor is gone, so a second entry with the same name keeps the first one's new actor.
		// Only the class this entry spawns: a TargetActor entry never replaces a mesh actor, nor a StaticMesh entry a
		// target point.
		UClass* const EntryClass = Entry.EntryType == EManifestEntryType::TargetActor ? TargetClass : MeshClass;
		int32 Kept = 0;
		for (const TPair<FString, TWeakObjectPtr<AActor>>& Old : Existing)
		{
			if (!Old.Value.IsValid() || Old.Value->GetClass() != EntryClass || !Old.Key.Equals(Entry.Name, ESearchCase::CaseSensitive))
			{
				continue;
			}
			if (!SpawnedActor)
			{
				++Kept;
			}
			else if (World->DestroyActor(Old.Value.Get()))
			{
				Result.Messages.Add(FString::Printf(TEXT("Deleted existing: %s"), *Old.Key));
			}
			else
			{
				Result.Messages.Add(FString::Printf(TEXT("Could not delete existing: %s (%s)"), *Old.Key, *Old.Value->GetName()));
			}
		}
		if (Kept > 0)
		{
			Result.Messages.Add(FString::Printf(TEXT("Kept existing: %s (%d actor%s; its replacement did not spawn)"),
				*Entry.Name, Kept, Kept == 1 ? TEXT("") : TEXT("s")));
		}
	}

	Result.bSuccess = Result.SpawnedCount > 0;
	Result.Messages.Add(FString::Printf(TEXT("Spawned %d actors, skipped %d"), Result.SpawnedCount, Result.SkippedCount));
	
	return Result;
}

// ============================================================================
// INTERNAL HELPERS
// ============================================================================

AActor* USceneManifestLibrary::SpawnActorFromEntry(
	const FManifestEntry& Entry,
	USceneManifestConfig* Config,
	const FManifestCoordinateSettings& CoordSettings,
	UWorld* World,
	FString& OutMessage)
{
	if (!World)
	{
		OutMessage = TEXT("Invalid world");
		return nullptr;
	}

	// Dispatch based on entry type
	switch (Entry.EntryType)
	{
	case EManifestEntryType::TargetActor:
		return SpawnTargetActorFromEntry(Entry, Config, CoordSettings, World, OutMessage);
	
	case EManifestEntryType::StaticMesh:
	default:
		return SpawnStaticMeshActorFromEntry(Entry, Config, CoordSettings, World, OutMessage);
	}
}

AActor* USceneManifestLibrary::SpawnStaticMeshActorFromEntry(
	const FManifestEntry& Entry,
	USceneManifestConfig* Config,
	const FManifestCoordinateSettings& CoordSettings,
	UWorld* World,
	FString& OutMessage)
{
	// Verify we have a mesh to work with
	if (Entry.MeshPath.IsEmpty())
	{
		OutMessage = FString::Printf(TEXT("Skipped '%s' - no mesh path"), *Entry.Name);
		return nullptr;
	}

	// Load the mesh
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Entry.MeshPath);
	if (!Mesh)
	{
		OutMessage = FString::Printf(TEXT("Skipped '%s' - could not load mesh: %s"), *Entry.Name, *Entry.MeshPath);
		return nullptr;
	}

	// Convert coordinates back to UE
	FVector Location = CoordSettings.ConvertLocationToUE(Entry.Location);
	FRotator Rotation = CoordSettings.ConvertRotationToUE(Entry.Rotation);
	FVector Scale = CoordSettings.ConvertScaleToUE(Entry.Scale);

	// Spawn AStaticMeshActor
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
	SpawnParams.Name = FName(*Entry.Name);

	AStaticMeshActor* NewActor = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Location, Rotation, SpawnParams);

	if (!NewActor)
	{
		OutMessage = FString::Printf(TEXT("Failed to spawn StaticMeshActor: %s"), *Entry.Name);
		return nullptr;
	}

	// Set scale
	NewActor->SetActorScale3D(Scale);

	// Set the mesh
	UStaticMeshComponent* SMC = NewActor->GetStaticMeshComponent();
	if (SMC)
	{
		SMC->SetStaticMesh(Mesh);

		// Apply materials
		for (int32 i = 0; i < Entry.MaterialPaths.Num(); i++)
		{
			if (!Entry.MaterialPaths[i].IsEmpty())
			{
				UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *Entry.MaterialPaths[i]);
				if (Mat)
				{
					SMC->SetMaterial(i, Mat);
				}
			}
		}
	}

	// Apply tags
	for (const FString& Tag : Entry.Tags)
	{
		NewActor->Tags.Add(FName(*Tag));
	}

	// Store source info as tags for potential future use
	if (!Entry.SourceActorClass.IsEmpty())
	{
		NewActor->Tags.Add(FName(*FString::Printf(TEXT("SourceClass=%s"), *Entry.SourceActorClass)));
	}
	if (!Entry.SourceActorName.IsEmpty())
	{
		NewActor->Tags.Add(FName(*FString::Printf(TEXT("SourceActor=%s"), *Entry.SourceActorName)));
	}
	if (!Entry.SourceComponentName.IsEmpty())
	{
		NewActor->Tags.Add(FName(*FString::Printf(TEXT("SourceComponent=%s"), *Entry.SourceComponentName)));
	}

	// Set a nice label
	NewActor->SetActorLabel(Entry.Name);

	// Set outliner folder path if specified
	if (!Entry.FolderPath.IsEmpty())
	{
		NewActor->SetFolderPath(FName(*Entry.FolderPath));
	}

	OutMessage = FString::Printf(TEXT("Spawned StaticMesh: %s"), *Entry.Name);
	return NewActor;
}

AActor* USceneManifestLibrary::SpawnTargetActorFromEntry(
	const FManifestEntry& Entry,
	USceneManifestConfig* Config,
	const FManifestCoordinateSettings& CoordSettings,
	UWorld* World,
	FString& OutMessage)
{
	// Convert coordinates back to UE
	FVector Location = CoordSettings.ConvertLocationToUE(Entry.Location);
	FRotator Rotation = CoordSettings.ConvertRotationToUE(Entry.Rotation);
	FVector Scale = CoordSettings.ConvertScaleToUE(Entry.Scale);

	// Determine spawn class - use config's TargetActorSpawnClass or default to ATargetPoint
	UClass* SpawnClass = nullptr;
	if (Config && Config->TargetActorSpawnClass)
	{
		SpawnClass = Config->TargetActorSpawnClass;
	}
	if (!SpawnClass)
	{
		SpawnClass = ATargetPoint::StaticClass();
	}

	// Spawn
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
	SpawnParams.Name = FName(*Entry.Name);

	AActor* NewActor = World->SpawnActor<AActor>(SpawnClass, Location, Rotation, SpawnParams);

	if (!NewActor)
	{
		OutMessage = FString::Printf(TEXT("Failed to spawn TargetActor: %s"), *Entry.Name);
		return nullptr;
	}

	// Set scale
	NewActor->SetActorScale3D(Scale);

	// Apply tags
	for (const FString& Tag : Entry.Tags)
	{
		NewActor->Tags.Add(FName(*Tag));
	}

	// Set a nice label
	NewActor->SetActorLabel(Entry.Name);

	// Set outliner folder path if specified
	if (!Entry.FolderPath.IsEmpty())
	{
		NewActor->SetFolderPath(FName(*Entry.FolderPath));
	}

	OutMessage = FString::Printf(TEXT("Spawned TargetActor: %s"), *Entry.Name);
	return NewActor;
}
