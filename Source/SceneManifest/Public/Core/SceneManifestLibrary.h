#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "SceneManifestLibrary.generated.h"

class UStaticMeshComponent;
class UDataTable;
class FJsonValue;

/**
 * Blueprint function library for Scene Manifest export/import operations.
 * 
 * Simplified for static mesh workflow:
 * - Export: a StaticMesh entry per visible static mesh component, and a TargetActor entry per
 *   target actor (an ATargetPoint, or an actor with the config's TargetActorTag)
 * - Import: Spawns an AStaticMeshActor per static mesh entry, and a TargetActor entry as the
 *   config's TargetActorSpawnClass, or an ATargetPoint
 */
UCLASS()
class SCENEMANIFEST_API USceneManifestLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// ========================================================================
	// EXPORT FUNCTIONS
	// ========================================================================

	/**
	 * Export actors to a JSON manifest file.
	 * Two passes over the editor world's actors (or the editor's selection), each actor once: each target
	 * actor (IsTargetActor) becomes a TargetActor entry; then each exportable static mesh component
	 * (ShouldExportComponent) of every other actor, child actors' components included, becomes a
	 * StaticMesh entry, once: a child actor's (UChildActorComponent) meshes are exported through its parent
	 * when the parent is among the actors, is no target actor and passes the filter, and on their own
	 * otherwise; a target actor's own meshes are not exported. With a Config, an actor its PassesFilter
	 * refuses is skipped (in the second pass, the actor whose pass exports the mesh is the one filtered).
	 * ExportActorsToManifest and BuildManifestEntries build their entries the same way. Transforms are
	 * converted to Config's CoordinateSettings (no Config: UE's own, cm), and the file's "Manifest"
	 * metadata records the same settings. The file (SerializeEntriesToJson) is written UTF-8 without a
	 * BOM, replacing any file there; the save dialog opens in the project's Saved folder with the name
	 * "<Level>_Manifest.json", or "<Level>_Selected_Manifest.json" for a selection.
	 * @param Config - Export configuration (can be null for defaults)
	 * @param bSelectedOnly - If true, only export selected actors
	 * @param OutputPath - File path (empty = show save dialog)
	 * @return bSuccess only when the file was written; OutputPath is set then, and Messages holds one
	 *         summary line. Otherwise Messages[0] says why: no actors ("No actors selected" or "No actors
	 *         found in level"), no entries ("No exportable content found"), no path (the dialog was
	 *         cancelled) or a failed write; Entries and the counts may be filled even then. ExportedCount
	 *         counts the entries; SkippedCount counts the target actors the filter refused, and each
	 *         exportable component no listed actor's pass would export, once. Every actor goes through the
	 *         second pass, a target actor too, for its child actors' meshes; only an exported target actor's
	 *         own meshes are left out there. So a target actor the filter refused is counted once in the first
	 *         pass and again for each exportable component of its own in the second.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Export")
	static FManifestExportResult ExportToManifest(
		USceneManifestConfig* Config,
		bool bSelectedOnly = false,
		const FString& OutputPath = TEXT(""));

	/**
	 * Convenience: Export selected actors only
	 * ExportToManifest with bSelectedOnly true: the editor's selected actors.
	 * @param Config      Export configuration, or null for defaults.
	 * @param OutputPath  File path; empty shows the save dialog, named "<Level>_Selected_Manifest.json".
	 * @return ExportToManifest's result.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Export")
	static FManifestExportResult ExportSelectedToManifest(
		USceneManifestConfig* Config,
		const FString& OutputPath = TEXT(""));

	/**
	 * Convenience: Export all actors in level
	 * ExportToManifest with bSelectedOnly false: every actor of the editor world.
	 * @param Config      Export configuration, or null for defaults.
	 * @param OutputPath  File path; empty shows the save dialog, named "<Level>_Manifest.json".
	 * @return ExportToManifest's result.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Export")
	static FManifestExportResult ExportAllToManifest(
		USceneManifestConfig* Config,
		const FString& OutputPath = TEXT(""));

	/**
	 * Export a specific array of actors
	 * The entries are built as ExportToManifest builds them (its two passes: target actors, then the other
	 * actors' static mesh components), converted and written as it does.
	 * @param Config      Export configuration, or null for defaults; an actor its PassesFilter refuses is
	 *                    skipped.
	 * @param Actors      The actors; null entries are skipped, an actor listed twice is exported once, and a
	 *                    child actor listed beside its parent is exported once, as ExportToManifest says.
	 * @param OutputPath  File path; empty shows the save dialog, named "<Level>_Manifest.json".
	 * @return bSuccess only when the file was written; OutputPath is set then, and no message is added.
	 *         Otherwise Messages[0] says why: "No actors provided", "No exportable content found in provided
	 *         actors", "Export cancelled" (no path) or a failed write. ExportedCount and SkippedCount count
	 *         as ExportToManifest's do.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Export")
	static FManifestExportResult ExportActorsToManifest(
		USceneManifestConfig* Config,
		const TArray<AActor*>& Actors,
		const FString& OutputPath = TEXT(""));

	/**
	 * Build manifest entries without writing to file
	 * The entries ExportActorsToManifest would write for the same arguments.
	 * @param Config  Export configuration, or null for defaults; an actor its PassesFilter refuses is
	 *                skipped.
	 * @param Actors  The actors, as ExportActorsToManifest takes them.
	 * @return A TargetActor entry per target actor (IsTargetActor), in list order, then a StaticMesh entry
	 *         per exportable static mesh component of the other actors, in actor then component order, in
	 *         Config's coordinate settings; empty when there is none.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Export")
	static TArray<FManifestEntry> BuildManifestEntries(
		USceneManifestConfig* Config,
		const TArray<AActor*>& Actors);

	// ========================================================================
	// IMPORT FUNCTIONS
	// ========================================================================

	/**
	 * Import actors from a JSON manifest file.
	 * A TargetActor entry spawns as Config's TargetActorSpawnClass or an ATargetPoint; every other entry
	 * as an AStaticMeshActor (SpawnFromEntriesWithCoordinates).
	 * The file is read with ParseManifestJson. Coordinates: Config's settings when its
	 * bForceCoordinateSettings is set; else the file's "Manifest" metadata when it has one; else UE's own
	 * (cm), with a Warning, and Config's settings are not used then. The open dialog starts in the
	 * project's Saved folder.
	 * @param Config - Import configuration (can be null for defaults)
	 * @param InputPath - File path (empty = show open dialog)
	 * @return SpawnFromEntriesWithCoordinates' result (bSuccess when at least one actor spawned), with
	 *         SourcePath the file read, and after its Messages (so Messages[0] is still the spawn's first
	 *         line, the reason when nothing spawned): ParseManifestJson's line per entry skipped, then the
	 *         line saying which coordinate settings were used ("Using config coordinate
	 *         settings (forced override)", "Using JSON metadata: <system>, <units>, scale <s>" or "No
	 *         coordinate metadata in the file: using UE's own (LH_ZUp, Centimeters)"), then, for a file whose
	 *         metadata Version is a number below 2.0, "Written by SceneManifest <Version>: its transforms are
	 *         read by the 2.0 rules (...)", also logged as a Warning (the file is read as it is, not
	 *         converted; a file with no Version gets no line). Before any spawn:
	 *         bSuccess false and Messages[0] one of "Import cancelled - no file selected", "Failed to read
	 *         file: <path>", "No valid entries found in manifest" (also when the JSON does not parse) or
	 *         "Refused: the manifest's metadata is not usable: <ParseManifestMetadata's Error>" (even with
	 *         bForceCoordinateSettings), followed by the lines for the entries skipped.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Import")
	static FManifestImportResult ImportFromManifest(
		USceneManifestConfig* Config,
		const FString& InputPath = TEXT(""));

	/**
	 * Spawn actors from parsed manifest entries
	 * The entries' coordinates are read as Config's CoordinateSettings (no Config: UE's own, cm), whatever
	 * its bForceCoordinateSettings; then SpawnFromEntriesWithCoordinates.
	 * @param Config   Import configuration, or null for defaults.
	 * @param Entries  The entries, e.g. from ParseManifestJson.
	 * @return SpawnFromEntriesWithCoordinates' result.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Import")
	static FManifestImportResult SpawnFromEntries(
		USceneManifestConfig* Config,
		const TArray<FManifestEntry>& Entries);

	/**
	 * Parse JSON string to manifest entries (no spawning)
	 * The root must be an object with an "Entries" array; JSON keys, and the fixed field names below, are
	 * compared ignoring case. Per entry: EntryType "TargetActor" (ignoring case) or else StaticMesh;
	 * Location, Rotation and Scale each as an object of three finite JSON numbers (X, Y, Z; Pitch, Yaw,
	 * Roll) or as UE's text form (InitFromString), a field the entry lacks kept at its default; every other
	 * key becomes a custom field (a string as it is; a number re-printed by FString::SanitizeFloat, so 1e2
	 * reads "100" and 0.50 "0.5"; a bool as "true" or "false"; a null, array or object as an empty string,
	 * which FJsonValue::AsString logs).
	 * @param JsonString   The manifest's text.
	 * @param OutMessages  One line is added per entry skipped, "Skipped entry <index> ('<Name>'): <why>",
	 *                     each also logged as a Warning: an entry that is not an object, a StaticMesh entry
	 *                     with no MeshPath, or a transform field whose number is missing, null (what the
	 *                     writer writes for a NaN or an infinity), not a JSON number or not finite, or whose
	 *                     text InitFromString refuses.
	 * @return The entries, in file order, the skipped ones left out. Empty, with a Warning, when the JSON does
	 *         not parse or has no "Entries" array.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Import")
	static TArray<FManifestEntry> ParseManifestJson(const FString& JsonString, TArray<FString>& OutMessages);

	/**
	 * Extract metadata from manifest JSON (returns default with bWasPresent=false if not found)
	 * @param JsonString  The manifest's text.
	 * @return The root's "Manifest" object, with bWasPresent true: Version, CoordinateSystem and Units
	 *         (through StringToCoordinateSystem and StringToUnits, so an unknown name reads as LH_ZUp or
	 *         Centimeters), AdditionalScale and Offset, each field the object lacks left at its default (a
	 *         null Version, CoordinateSystem or Units also reads as its default). Error is set,
	 *         with a Warning, and the field left at its default, when AdditionalScale is present but null, not
	 *         a JSON number (a string "2" is not one), or not finite as a float (a bare nan, 1e39); or when
	 *         Offset is present but is neither an object nor a text UE reads as a vector (an array, a
	 *         number), or is an object with X, Y or Z missing, null, not a JSON number or not finite, or a
	 *         text that is not finite.
	 *         A default struct with bWasPresent false, and a Warning, when the JSON does not parse, its
	 *         root is not an object, or it has no "Manifest" object.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Import")
	static FManifestMetadata ParseManifestMetadata(const FString& JsonString);

	/**
	 * Spawn actors from parsed manifest entries with explicit coordinate settings
	 * Into the editor world (GEditor's editor world context, not a PIE world). Each entry spawns, whatever
	 * collides, named after its Name (the engine makes a taken name unique) and labelled with it: a
	 * TargetActor entry as Config's TargetActorSpawnClass or an ATargetPoint; any other as an
	 * AStaticMeshActor with the entry's mesh and materials (an empty or unloadable material path keeps the
	 * slot's material) and a SourceClass=, SourceActor= or SourceComponent= tag for each source field set.
	 * Tags, scale and folder path are applied; custom fields are not. With Config's bReplaceExisting, every
	 * actor that was in the world before the call, whose label is exactly an entry's Name (with case) and
	 * whose class is EXACTLY the one that entry spawns (a StaticMesh entry: AStaticMeshActor; a TargetActor
	 * entry: Config's TargetActorSpawnClass, else ATargetPoint), is destroyed once that entry's actor has
	 * spawned; an entry that spawns nothing leaves them. A subclass (a Blueprint of either) or any other
	 * class is never touched.
	 * @param Config              Import configuration, or null for defaults.
	 * @param Entries             The entries.
	 * @param CoordinateSettings  The frame the entries' transforms are in; they are converted to UE's.
	 * @return bSuccess when at least one actor spawned. AffectedActors holds the spawned actors,
	 *         SpawnedCount their number, SkippedCount the entries that spawned nothing (a StaticMesh entry
	 *         with no MeshPath or whose mesh does not load, or a failed spawn).
	 *         Messages: one line per entry, each followed by a "Deleted existing: <label>" line per actor it
	 *         replaced (or "Could not delete existing: <label> (<object name>)" when the engine refuses), or by
	 *         one "Kept existing: <Name> (<n> actor(s); its replacement did not spawn)" line, then a summary. With no editor
	 *         world: bSuccess false and the one message "Error: No valid world context".
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Import")
	static FManifestImportResult SpawnFromEntriesWithCoordinates(
		USceneManifestConfig* Config,
		const TArray<FManifestEntry>& Entries,
		const FManifestCoordinateSettings& CoordinateSettings);

	// ========================================================================
	// COORDINATE CONVERSION (Blueprint-exposed)
	// ========================================================================

	/**
	 * Convert a location from UE's frame to a target frame (FManifestCoordinateSettings::
	 * ConvertLocationToTarget, for Blueprints).
	 * @param Settings    The target frame.
	 * @param UELocation  The location in UE's frame, cm.
	 * @return The location in the target frame, in Settings' Units.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Coordinates")
	static FVector ConvertLocationToTarget(
		const FManifestCoordinateSettings& Settings,
		const FVector& UELocation);

	/**
	 * Convert a location from a target frame to UE's (FManifestCoordinateSettings::ConvertLocationToUE,
	 * for Blueprints).
	 * @param Settings        The target frame.
	 * @param TargetLocation  The location in the target frame, in Settings' Units.
	 * @return The location in UE's frame, cm.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Coordinates")
	static FVector ConvertLocationToUE(
		const FManifestCoordinateSettings& Settings,
		const FVector& TargetLocation);

	/**
	 * Convert a transform from UE's frame to a target frame, for Blueprints.
	 * @param Settings     The target frame.
	 * @param UELocation   The location in UE's frame, cm.
	 * @param UERotation   The rotation in UE's frame, degrees.
	 * @param UEScale      The scale on UE's axes.
	 * @param OutLocation  Set to UELocation converted (FManifestCoordinateSettings::ConvertLocationToTarget).
	 * @param OutRotation  Set to UERotation converted (ConvertRotationToTarget).
	 * @param OutScale     Set to UEScale converted (ConvertScaleToTarget).
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Coordinates")
	static void ConvertTransformToTarget(
		const FManifestCoordinateSettings& Settings,
		const FVector& UELocation,
		const FRotator& UERotation,
		const FVector& UEScale,
		FVector& OutLocation,
		FRotator& OutRotation,
		FVector& OutScale);

	/**
	 * Convert a transform from a target frame to UE's, for Blueprints.
	 * @param Settings        The target frame.
	 * @param TargetLocation  The location in the target frame, in Settings' Units.
	 * @param TargetRotation  The rotation in the target frame, degrees.
	 * @param TargetScale     The scale on the target frame's axes.
	 * @param OutLocation     Set to TargetLocation converted (FManifestCoordinateSettings::ConvertLocationToUE).
	 * @param OutRotation     Set to TargetRotation converted (ConvertRotationToUE).
	 * @param OutScale        Set to TargetScale converted (ConvertScaleToUE).
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Coordinates")
	static void ConvertTransformToUE(
		const FManifestCoordinateSettings& Settings,
		const FVector& TargetLocation,
		const FRotator& TargetRotation,
		const FVector& TargetScale,
		FVector& OutLocation,
		FRotator& OutRotation,
		FVector& OutScale);

	// ========================================================================
	// UTILITY FUNCTIONS
	// ========================================================================

	/**
	 * Get the primary static mesh component from an actor
	 * @param Actor  The actor; null gives null.
	 * @return An AStaticMeshActor's own component (even with no mesh set); else the root component when
	 *         it is a static mesh component with a mesh; else the first of the actor's own static mesh
	 *         components (child actors not searched) with a mesh; else null.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Utility")
	static UStaticMeshComponent* GetPrimaryStaticMeshComponent(AActor* Actor);

	/**
	 * Get all static mesh components from an actor
	 * @param Actor             The actor; null gives an empty array.
	 * @param bIncludeChildren  Also those of its child actors (UChildActorComponent), recursively; actors
	 *                          merely attached to it are not searched.
	 * @return Every static mesh component found, with or without a mesh, visible or not.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Utility")
	static TArray<UStaticMeshComponent*> GetAllStaticMeshComponents(AActor* Actor, bool bIncludeChildren = true);

	/**
	 * Collect all valid static mesh components from the level or selection
	 * No config filter applies, and target actors are not set apart.
	 * @param bSelectedOnly  true: the editor's selected actors; false: every actor of the editor world.
	 * @return Each static mesh component of those actors, child actors' included, that
	 *         ShouldExportComponent accepts, in actor then component order; a child actor whose parent is
	 *         among those actors is reached through its parent only, so each component is listed once.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Utility")
	static TArray<UStaticMeshComponent*> CollectStaticMeshComponents(bool bSelectedOnly);

	/**
	 * Check if a static mesh component should be exported
	 * @param Component  The component; null is not exported.
	 * @return false for a component with no mesh, one not visible (IsVisible), or one with no owner; false
	 *         when the owner is a world settings, volume, brush, light, camera, player start or default pawn
	 *         actor (or a subclass), or its object name (not its label) starts, ignoring case, with
	 *         WorldSettings, AbstractNav, NavigationData, AtmosphericFog, SkyAtmosphere, SkyLight or
	 *         ExponentialHeightFog; true otherwise.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Utility")
	static bool ShouldExportComponent(UStaticMeshComponent* Component);

	/**
	 * Check if an actor is a TargetActor (has the target tag)
	 * @param Actor   The actor; null is not a target.
	 * @param Config  Its TargetActorTag is the tag; null uses "ManifestTarget".
	 * @return true for an ATargetPoint (or a subclass), whatever its tags, or an actor holding the tag
	 *         (FNames, compared ignoring case; a None tag marks nothing).
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Utility")
	static bool IsTargetActor(AActor* Actor, USceneManifestConfig* Config);

	/**
	 * Serialize entries to JSON string with embedded metadata
	 * Written by the engine's FJsonSerializer (pretty, tab-indented, one member per line, each line ended by
	 * \n alone on every platform), so every string and key is escaped as JSON needs (a quote, a backslash,
	 * control characters; an apostrophe as it is) and the text is strict JSON. The numbers are rounded: locations, rotations and Offset to 4 decimals, scales
	 * and AdditionalScale to 6, trailing zeros dropped and |x| < 1e-10 written as 0; a NaN or an infinity is
	 * written as null (ParseManifestJson then skips that entry).
	 * @param Entries   The entries, written in order. A custom field named like a fixed field (Name, Tags, ...,
	 *                  in any case) is not written, with a Warning: the parser would read it as that field.
	 * @param Metadata  Written as the "Manifest" object: Version, CoordinateSystem, Units, AdditionalScale
	 *                  and Offset (bWasPresent is not written).
	 * @return The JSON text, {"Manifest": {...}, "Entries": [...]}. Each entry holds EntryType, Name,
	 *         ActorClass, then SourceActorClass, SourceActorName, SourceComponentName and FolderPath each
	 *         only when not empty, then Tags, Location, Rotation, Scale, then MeshPath and MaterialPaths for
	 *         a StaticMesh entry only, then each custom field as a string. A field a config's DefaultFields
	 *         turned off is still written, at its default.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest|Utility")
	static FString SerializeEntriesToJson(const TArray<FManifestEntry>& Entries, const FManifestMetadata& Metadata);

	/**
	 * Convert coordinate system enum to string
	 * @param System  The coordinate system.
	 * @return Its name: "LH_ZUp", "LH_YUp", "RH_YUp" or "RH_ZUp" ("LH_ZUp" for a value outside the enum).
	 */
	static FString CoordinateSystemToString(EManifestCoordinateSystem System);

	/**
	 * Convert string to coordinate system enum
	 * @param String  The name, compared ignoring case.
	 * @return LH_YUp, RH_YUp or RH_ZUp for their names; LH_ZUp for anything else, an empty or unknown
	 *         name included.
	 */
	static EManifestCoordinateSystem StringToCoordinateSystem(const FString& String);

	/**
	 * Convert units enum to string
	 * @param Units  The unit.
	 * @return "Centimeters", "Millimeters", "Meters", "Inches" or "Feet" ("Centimeters" for a value outside
	 *         the enum).
	 */
	static FString UnitsToString(EManifestUnits Units);

	/**
	 * Convert string to units enum
	 * @param String  The name or symbol, compared ignoring case.
	 * @return Millimeters for "Millimeters" or "mm", Meters for "Meters" or "m", Inches for "Inches" or
	 *         "in", Feet for "Feet" or "ft"; Centimeters for anything else ("cm", empty and unknown names
	 *         included).
	 */
	static EManifestUnits StringToUnits(const FString& String);

private:
	// Internal helpers
	static TArray<AActor*> CollectActors(bool bSelectedOnly);

	/** Whether Actor is a child actor (UChildActorComponent) whose parent, or a parent of it, is in Actors: its
	 *  components are then reached through that parent (GetComponents with child actors included). For
	 *  CollectStaticMeshComponents, which has no filter and no target pass; BuildEntriesFromActors decides per mesh. */
	static bool IsExportedThroughParent(AActor* Actor, const TSet<AActor*>& Actors);

	/** The entries of ExportToManifest, ExportActorsToManifest and BuildManifestEntries, added to Result with its
	 *  ExportedCount and SkippedCount: the target-actor pass, then the static mesh pass (see ExportToManifest). */
	static void BuildEntriesFromActors(
		USceneManifestConfig* Config,
		const TArray<AActor*>& Actors,
		FManifestExportResult& Result);
	
	static FManifestEntry BuildEntryFromComponent(
		UStaticMeshComponent* Component,
		USceneManifestConfig* Config,
		int32 Index,
		TMap<FString, int32>& NameCounters);

	static FManifestEntry BuildEntryFromTargetActor(
		AActor* Actor,
		USceneManifestConfig* Config,
		int32 Index,
		TMap<FString, int32>& NameCounters);
	
	static FString GenerateNameForComponent(
		UStaticMeshComponent* Component,
		USceneManifestConfig* Config,
		int32 Index,
		TMap<FString, int32>& NameCounters);
	
	static AActor* SpawnActorFromEntry(
		const FManifestEntry& Entry,
		USceneManifestConfig* Config,
		const FManifestCoordinateSettings& CoordSettings,
		UWorld* World,
		FString& OutMessage);

	static AActor* SpawnStaticMeshActorFromEntry(
		const FManifestEntry& Entry,
		USceneManifestConfig* Config,
		const FManifestCoordinateSettings& CoordSettings,
		UWorld* World,
		FString& OutMessage);

	static AActor* SpawnTargetActorFromEntry(
		const FManifestEntry& Entry,
		USceneManifestConfig* Config,
		const FManifestCoordinateSettings& CoordSettings,
		UWorld* World,
		FString& OutMessage);
	
	static bool ExtractCustomFieldValue(
		AActor* Actor,
		const FCustomFieldDefinition& FieldDef,
		FString& OutValue);

	static bool ParseSingleEntry(
		const TSharedPtr<FJsonValue>& JsonValue,
		FManifestEntry& OutEntry,
		FString& OutWhy);

	static FString GetSavePath(const FString& ProvidedPath, bool bSelectedOnly = false);
	static FString GetLoadPath(const FString& ProvidedPath);
	
	/** Get the current level name for default filenames */
	static FString GetCurrentLevelName();
};
