#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"
#include "SceneManifestTypes.generated.h"

// ============================================================================
// COORDINATE SYSTEM (must be first - used by other types)
// ============================================================================

/**
 * Coordinate system handedness and axis orientation.
 * Separate from units for clarity.
 */
UENUM(BlueprintType)
enum class EManifestCoordinateSystem : uint8
{
	/** Left-handed, Z-up (Unreal Engine default) */
	LH_ZUp		UMETA(DisplayName = "Left-Hand Z-Up (UE)"),

	/** Left-handed, Y-up: UE's (X, Y, Z) is (X, Z, -Y). Not Unity's axes (Unity's X is right, Z forward) */
	LH_YUp		UMETA(DisplayName = "Left-Hand Y-Up"),

	/** Right-handed, Y-up (glTF, Maya, OpenGL): UE's (X, Y, Z) is (X, Z, Y) */
	RH_YUp		UMETA(DisplayName = "Right-Hand Y-Up (glTF/Maya)"),

	/** Right-handed, Z-up (3ds Max, some CAD): UE's (X, Y, Z) is (X, -Y, Z) */
	RH_ZUp		UMETA(DisplayName = "Right-Hand Z-Up (3ds Max)")
};

/**
 * Unit of measurement for coordinates.
 */
UENUM(BlueprintType)
enum class EManifestUnits : uint8
{
	/** Centimeters (UE default) */
	Centimeters		UMETA(DisplayName = "Centimeters (cm)"),

	/** Millimeters */
	Millimeters		UMETA(DisplayName = "Millimeters (mm)"),

	/** Meters */
	Meters			UMETA(DisplayName = "Meters (m)"),

	/** Inches */
	Inches			UMETA(DisplayName = "Inches (in)"),

	/** Feet */
	Feet			UMETA(DisplayName = "Feet (ft)")
};

/**
 * Coordinate conversion settings.
 */
USTRUCT(BlueprintType)
struct SCENEMANIFEST_API FManifestCoordinateSettings
{
	GENERATED_BODY()

	/** Target coordinate system (handedness and up axis) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Coordinates")
	EManifestCoordinateSystem CoordinateSystem = EManifestCoordinateSystem::LH_ZUp;

	/** Units of the manifest's locations and Offset: export converts UE's cm to them, and an import that uses
	 *  these settings converts back to cm */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Coordinates")
	EManifestUnits Units = EManifestUnits::Centimeters;

	/** Multiplies every location after the unit and axis conversion, before Offset is added; an entry's Scale is
	 *  not changed. An import that uses these settings divides it out again (not when it is nearly 0) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Coordinates")
	float AdditionalScale = 1.0f;

	/** Offset to apply after conversion (in target coordinate space) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Coordinates")
	FVector Offset = FVector::ZeroVector;

	/**
	 * Convert a location FROM UE TO target system
	 * In order: scaled from cm to Units (mm x10, m x0.01, in x0.393701, ft x0.0328084), axes remapped for
	 * CoordinateSystem (LH_ZUp as is; LH_YUp (X, Z, -Y); RH_YUp (X, Z, Y), glTF's, as UE's own glTF
	 * exporter converts; RH_ZUp (X, -Y, Z)), multiplied by AdditionalScale, then Offset added. The two RH
	 * remaps have determinant -1 (they change handedness), the two LH ones +1.
	 * @param UELocation  The location in UE's frame, cm.
	 * @return The location in the target frame, in Units (Offset is added as given, in that frame).
	 */
	FVector ConvertLocationToTarget(const FVector& UELocation) const;

	/**
	 * Convert a location FROM target system TO UE
	 * ConvertLocationToTarget's steps undone in reverse order: Offset subtracted, divided by AdditionalScale
	 * (skipped when it is nearly zero, |AdditionalScale| <= 1e-8, so the result is then no inverse), axes
	 * remapped back, then divided by the unit factor.
	 * @param TargetLocation  The location in the target frame, in Units.
	 * @return The location in UE's frame, cm.
	 */
	FVector ConvertLocationToUE(const FVector& TargetLocation) const;

	/**
	 * Convert a rotation FROM UE TO target system
	 * The UE rotation seen through ConvertLocationToTarget's axis remap M (as a 3x3 matrix): R_target =
	 * M R_ue M^-1, so converting a rotated direction equals rotating the converted direction. It is written
	 * as Euler angles by UE's own matrix-to-rotator (FMatrix::Rotator()), so Pitch is in [-90, 90]; LH_ZUp
	 * (M the identity) returns UERotation as given. Units, AdditionalScale and Offset do not apply.
	 * NOTE: no target tool's Euler convention is known (none was checked, and the manifest names none), so
	 * the angles are UE's convention applied in the target frame: the rotation FRotationMatrix(Pitch, Yaw,
	 * Roll) builds, read on the target's own X, Y and Z axes (Roll about X, then Pitch about Y, then Yaw
	 * about Z, fixed axes), with UE's signs: a positive Pitch turns +X toward +Z, a positive Yaw +X toward
	 * +Y, a positive Roll +Y toward -Z. As rows, v' = v M: +X goes to (cP cY, cP sY, sP), +Y to
	 * (sR sP cY - cR sY, sR sP sY + cR cY, -sR cP), +Z to (-(cR sP cY + sR sY), cY sR - cR sP sY, cR cP)
	 * (Ref: FRotationTranslationMatrix, RotationTranslationMatrix.h, UE 5.8). In a Y-up frame Yaw therefore
	 * turns about a horizontal axis. A reader must rebuild the rotation that way, not by its own tool's Euler
	 * order or signs. Manifest Version 2.0 on; a 1.0 file used other
	 * rules.
	 * @param UERotation  The rotation in UE's frame, degrees.
	 * @return The rotation in the target frame, degrees.
	 */
	FRotator ConvertRotationToTarget(const FRotator& UERotation) const;

	/**
	 * Convert a rotation FROM target system TO UE
	 * The inverse of ConvertRotationToTarget: R_ue = M^-1 R_target M, written by FMatrix::Rotator() (LH_ZUp:
	 * TargetRotation as given), with the same Euler convention (see ConvertRotationToTarget). Import of
	 * export is the same rotation, though not always the same angles.
	 * @param TargetRotation  The rotation in the target frame, degrees.
	 * @return The rotation in UE's frame, degrees.
	 */
	FRotator ConvertRotationToUE(const FRotator& TargetRotation) const;

	/**
	 * Convert a scale FROM UE TO target system
	 * Each axis's scale goes where the axis remap sends that axis (the absolute values of M), keeping its
	 * sign: a scale is not a direction.
	 * @param UEScale  The scale on UE's axes.
	 * @return UEScale with Y and Z swapped for LH_YUp and RH_YUp, as is otherwise; no sign changes, and
	 *         Units and AdditionalScale do not apply.
	 */
	FVector ConvertScaleToTarget(const FVector& UEScale) const;

	/**
	 * Convert a scale FROM target system TO UE
	 * @param TargetScale  The scale on the target frame's axes.
	 * @return TargetScale with Y and Z swapped for LH_YUp and RH_YUp, as is otherwise (the inverse of
	 *         ConvertScaleToTarget); no sign changes, and Units and AdditionalScale do not apply.
	 */
	FVector ConvertScaleToUE(const FVector& TargetScale) const;

private:
	float GetUnitScaleFactor() const;
	FVector RemapAxesToTarget(const FVector& V) const;
	FVector RemapAxesToUE(const FVector& V) const;
};

// ============================================================================
// ENTRY TYPE
// ============================================================================

/**
 * Type of manifest entry - determines import behavior.
 */
UENUM(BlueprintType)
enum class EManifestEntryType : uint8
{
	/** Standard static mesh entry - spawns AStaticMeshActor */
	StaticMesh		UMETA(DisplayName = "Static Mesh"),

	/** Target/marker actor - spawns ATargetPoint or configured class */
	TargetActor		UMETA(DisplayName = "Target Actor")
};

// ============================================================================
// MANIFEST METADATA (embedded in JSON for self-describing files)
// ============================================================================

/**
 * Metadata embedded in manifest JSON files for self-describing exports.
 * On import, this determines coordinate conversion automatically, unless the config's
 * bForceCoordinateSettings is on.
 */
USTRUCT(BlueprintType)
struct SCENEMANIFEST_API FManifestMetadata
{
	GENERATED_BODY()

	/** Format version, the one every export writes. 2.0: rotations derived from the axis remap, and RH_YUp's remap
	 *  (X, Z, Y); a 1.0 file used other rotation rules and (-X, Z, Y) for RH_YUp */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Metadata")
	FString Version = TEXT("2.0");

	/** Coordinate system (handedness and up axis). On import, a name that is none of the four (compared ignoring
	 *  case) reads as LH_ZUp, with no message */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Metadata")
	EManifestCoordinateSystem CoordinateSystem = EManifestCoordinateSystem::LH_ZUp;

	/** Unit of measurement. On import, a name that is none of the five, nor mm, m, in or ft (compared ignoring
	 *  case), reads as Centimeters, with no message */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Metadata")
	EManifestUnits Units = EManifestUnits::Centimeters;

	/** Additional scale factor applied during export */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Metadata")
	float AdditionalScale = 1.0f;

	/** Offset applied during export (in target coordinate space) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Metadata")
	FVector Offset = FVector::ZeroVector;

	/** Whether the JSON holds a "Manifest" object (set by ParseManifestMetadata, also when Error is set) */
	UPROPERTY(BlueprintReadOnly, Category = "Metadata")
	bool bWasPresent = false;

	/** Set by ParseManifestMetadata, saying why, when the "Manifest" object holds an AdditionalScale that is null, not a
	 *  JSON number or not finite as a float, or an Offset that is neither an object nor a text UE reads as a vector, or
	 *  an object with X, Y or Z missing, null, not a JSON number or not finite; empty otherwise (a field left out is
	 *  fine). ImportFromManifest refuses such a file. Not written to a file */
	UPROPERTY(BlueprintReadOnly, Category = "Metadata")
	FString Error;

	/**
	 * Build coordinate settings from this metadata
	 * @return Settings holding this metadata's CoordinateSystem, Units, AdditionalScale and Offset.
	 */
	FManifestCoordinateSettings ToCoordinateSettings() const
	{
		FManifestCoordinateSettings Settings;
		Settings.CoordinateSystem = CoordinateSystem;
		Settings.Units = Units;
		Settings.AdditionalScale = AdditionalScale;
		Settings.Offset = Offset;
		return Settings;
	}

	/**
	 * Populate from coordinate settings
	 * @param Settings  Its CoordinateSystem, Units, AdditionalScale and Offset are copied in; Version and
	 *                  bWasPresent are left as they are.
	 */
	void FromCoordinateSettings(const FManifestCoordinateSettings& Settings)
	{
		CoordinateSystem = Settings.CoordinateSystem;
		Units = Settings.Units;
		AdditionalScale = Settings.AdditionalScale;
		Offset = Settings.Offset;
	}
};

// ============================================================================
// MANIFEST ENTRY - The core exported/imported data
// ============================================================================

/**
 * A single entry in the manifest representing one scene object.
 * This is the JSON-serializable format.
 */
USTRUCT(BlueprintType)
struct SCENEMANIFEST_API FManifestEntry
{
	GENERATED_BODY()

	// --- Entry Type ---

	/** Type of entry - determines how it's imported */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Type")
	EManifestEntryType EntryType = EManifestEntryType::StaticMesh;

	// --- Identity ---

	/** The entry's name. Export makes it from NamingSettings (mesh entries) or the actor's label (target actors),
	 *  adding _1, _2 ... to a repeat (compared ignoring case; in SequentialNumbered nothing is deduplicated). Import
	 *  gives it to the new actor as its label, and replace import matches labels on it, case-sensitively */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity")
	FString Name;

	/** The class path export recorded: AStaticMeshActor for a mesh entry (what import spawns), the actor's own class
	 *  for a target actor. Import does not use it; SourceActorClass holds a mesh's original class */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity")
	FString ActorClass;

	/** Actor tags */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identity")
	TArray<FString> Tags;

	//~ --- Transform (in target coordinate system) ---

	/** Where the actor is (for a mesh entry, its component), in the file's coordinate system and Units, with
	 *  AdditionalScale and Offset applied */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transform")
	FVector Location = FVector::ZeroVector;

	/** Its rotation, degrees, in the file's coordinate system: UE's Pitch, Yaw and Roll convention, read on that
	 *  system's own axes */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transform")
	FRotator Rotation = FRotator::ZeroRotator;

	/** Its scale on the file's axes (Y and Z swapped for the two Y-up systems); Units and AdditionalScale do not
	 *  apply */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Transform")
	FVector Scale = FVector::OneVector;

	// --- Mesh/Visual ---

	/** Static mesh asset path */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh")
	FString MeshPath;

	/** Material paths assigned to the mesh */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh")
	TArray<FString> MaterialPaths;

	// --- Source Tracking (for potential future reconstruction) ---

	/** Original actor class this component came from (e.g., Blueprint path) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	FString SourceActorClass;

	/** Original actor name/label */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	FString SourceActorName;

	/** Component name within the original actor */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Source")
	FString SourceComponentName;

	/** Folder path in the World Outliner (e.g., "Environment/Props") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organization")
	FString FolderPath;

	// --- Custom Fields ---

	/** Extra fields, written as string members of the entry; keys ignore case, and one named like a fixed field is
	 *  not written. Import reads every other member into it (a number as UE's text for it, 1e2 as 100; a bool as
	 *  true or false; anything else as empty) and applies none of them to the spawned actor */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Custom")
	TMap<FString, FString> CustomFields;

	// --- Helpers ---

	/**
	 * Set one custom field; SerializeEntriesToJson writes it as a string field of the entry.
	 * @param Key    The field's name; a value already held under the same key, compared ignoring case
	 *               (CustomFields is a TMap<FString>), is replaced.
	 * @param Value  The value.
	 */
	void SetCustomField(const FString& Key, const FString& Value);
};

// ============================================================================
// CUSTOM FIELD DEFINITIONS
// ============================================================================

/** Where a custom field's value comes from (FCustomFieldDefinition::Source). */
UENUM(BlueprintType)
enum class ECustomFieldSource : uint8
{
	/** The actor's property named SourceIdentifier, found by reflection, as the text UE exports for it */
	ActorProperty,

	/** A component's property: SourceIdentifier is <class>.<property>, read from the first component whose class
	 *  name contains <class> (ignoring case) and that has the property */
	ComponentProperty,

	/** An actor tag "Key=Value": SourceIdentifier is the key (compared ignoring case); the value is the text after
	 *  the first = */
	TagKeyValue,

	/** SourceIdentifier itself; always found */
	Constant
};

/** One custom field export adds to each entry it applies to, as a string member of the entry's JSON. */
USTRUCT(BlueprintType)
struct SCENEMANIFEST_API FCustomFieldDefinition
{
	GENERATED_BODY()

	/** The member's name in the entry's JSON. Names ignore case: a later field of the same name, when it is written,
	 *  replaces an earlier one, and one named like a fixed field (Name, Tags, Location, ...) is not written */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Field")
	FString FieldName;

	/** How to get this field's value */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Field")
	ECustomFieldSource Source = ECustomFieldSource::ActorProperty;

	/** What Source reads: the property name (ActorProperty), <component class>.<property> (ComponentProperty), the
	 *  tag key (TagKeyValue) or the value itself (Constant) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Field")
	FString SourceIdentifier;

	/** Written when the value is not found and bRequired is off (a Constant is always found) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Field")
	FString DefaultValue;

	/** If true, a value that is not found leaves this field out of the entry (the entry is still exported); if
	 *  false, DefaultValue is written */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Field")
	bool bRequired = false;
};

/** Extra export settings for one actor class and its subclasses (USceneManifestConfig::ClassOverrides). */
USTRUCT(BlueprintType)
struct SCENEMANIFEST_API FActorClassOverride
{
	GENERATED_BODY()

	/** The class this override applies to, with its subclasses; unset, it applies to none */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Override")
	TSubclassOf<AActor> ActorClass;

	/** Custom fields extracted for this class, after GlobalCustomFields (one of the same name, when it is written,
	 *  replaces the global one) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Override")
	TArray<FCustomFieldDefinition> AdditionalFields;

	/** In SequentialNumbered naming only: replaces SequentialPrefix for this class's mesh entries, numbered on its
	 *  own. The other naming modes do not use it */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Override")
	FString NamePrefix;
};

// ============================================================================
// DEFAULT FIELD TOGGLES
// ============================================================================

/** Which standard fields export fills. A field turned off is still written, at its default (empty, or 0, 0, 0,
 *  or a scale of 1). */
USTRUCT(BlueprintType)
struct SCENEMANIFEST_API FDefaultFieldSettings
{
	GENERATED_BODY()

	/** Fill Name (from NamingSettings, or a target actor's label); off, every Name is empty */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fields")
	bool bIncludeName = true;

	/** Fill ActorClass: AStaticMeshActor for a mesh entry, the actor's own class for a target actor */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fields")
	bool bIncludeActorClass = true;

	/** Fill Tags with the actor's tags */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fields")
	bool bIncludeTags = true;

	/** Fill Location; off, every Location is written as 0, 0, 0 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fields")
	bool bIncludeLocation = true;

	/** Fill Rotation; off, every Rotation is written as 0, 0, 0 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fields")
	bool bIncludeRotation = true;

	/** Fill Scale; off, every Scale is written as 1, 1, 1 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fields")
	bool bIncludeScale = true;

	/** Fill MeshPath. Off, the file's mesh entries cannot be imported: import skips a mesh entry with no MeshPath */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fields")
	bool bIncludeMeshPath = true;

	/** Fill MaterialPaths, one per material slot; off, import keeps each mesh's own materials */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fields")
	bool bIncludeMaterialPaths = true;
};

// ============================================================================
// NAMING SETTINGS
// ============================================================================

/** How export names a static-mesh entry. Except in SequentialNumbered, a name already used (compared ignoring
 *  case) gets _1, _2 ... added. */
UENUM(BlueprintType)
enum class EManifestNamingMode : uint8
{
	/** The actor's object name (not its label), then _ and the component's name */
	ActorName,

	/** The actor's label (its name in the Outliner), then _ and the component's name */
	ActorLabel,

	/** SequentialPrefix (or a class override's NamePrefix) and a counter from 0, zero-padded to SequentialDigits */
	SequentialNumbered,

	/** The actor's object name alone; its second mesh gets _1 */
	ActorNameDeduped
};

/** How export names static-mesh entries (USceneManifestConfig::NamingSettings). */
USTRUCT(BlueprintType)
struct SCENEMANIFEST_API FManifestNamingSettings
{
	GENERATED_BODY()

	/** How a mesh entry's name is made. A target actor's entry always takes the actor's label */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Naming")
	EManifestNamingMode NamingMode = EManifestNamingMode::ActorLabel;

	/** The text before the number (a class override's NamePrefix replaces it for that class) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Naming", 
		meta = (EditCondition = "NamingMode == EManifestNamingMode::SequentialNumbered"))
	FString SequentialPrefix = TEXT("Object_");

	/** The number's least width, zero-padded (3: Object_000); a larger number takes more digits */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Naming",
		meta = (EditCondition = "NamingMode == EManifestNamingMode::SequentialNumbered", ClampMin = "1", ClampMax = "6"))
	int32 SequentialDigits = 3;
};

// ============================================================================
// MAIN CONFIG DATA ASSET
// ============================================================================

/**
 * Main configuration for Scene Manifest export/import.
 * Create instances of this DataAsset to configure different export profiles.
 * 
 * Note: Import spawns a StaticMesh entry as an AStaticMeshActor regardless of the original actor
 * class, and a TargetActor entry as TargetActorSpawnClass, or an ATargetPoint when that is unset.
 */
UCLASS(BlueprintType)
class SCENEMANIFEST_API USceneManifestConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	//~ --- Coordinate Conversion ---

	/** The coordinate system, units, scale and offset export writes in, and records in the file. Import uses them
	 *  only with bForceCoordinateSettings (SpawnFromEntries always); otherwise the file's own, or UE's own (LH_ZUp,
	 *  cm) when it has none */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Coordinates")
	FManifestCoordinateSettings CoordinateSettings;

	/** If true, import uses CoordinateSettings, not the file's metadata. A file whose metadata holds a bad
	 *  AdditionalScale or Offset is still refused */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Coordinates")
	bool bForceCoordinateSettings = false;

	//~ --- Field Selection ---

	/** Which standard fields export fills; a field turned off is still written, at its default */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fields")
	FDefaultFieldSettings DefaultFields;

	/** Custom fields to extract for all actors */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fields", meta = (TitleProperty = "FieldName"))
	TArray<FCustomFieldDefinition> GlobalCustomFields;

	//~ --- Class-Specific Overrides ---

	/** Per-class extras. The first entry, in list order, whose class is the actor's class or a parent of it adds
	 *  its AdditionalFields and, in SequentialNumbered naming, its NamePrefix */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Overrides", meta = (TitleProperty = "ActorClass"))
	TArray<FActorClassOverride> ClassOverrides;

	//~ --- Naming ---

	/** How export names static-mesh entries; a target actor's entry always takes the actor's label */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Naming")
	FManifestNamingSettings NamingSettings;

	// --- Filtering ---

	/** If it holds a set class, only export actors of these classes (or their children) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filtering")
	TArray<TSubclassOf<AActor>> IncludeOnlyClasses;

	/** Exclude actors of these classes */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filtering")
	TArray<TSubclassOf<AActor>> ExcludeClasses;

	/** If not empty, only export actors with at least one of these tags */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filtering")
	TArray<FName> RequireTags;

	/** Exclude actors with any of these tags */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Filtering")
	TArray<FName> ExcludeTags;

	// --- Import Settings ---

	/** If true, each entry's actor replaces the existing actors whose label is exactly its name and whose class is
	 *  exactly the one it spawns (AStaticMeshActor for a StaticMesh entry; TargetActorSpawnClass, else ATargetPoint,
	 *  for a TargetActor entry; never a subclass): they are deleted once it has spawned
	 *  (USceneManifestLibrary::SpawnFromEntriesWithCoordinates) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Import")
	bool bReplaceExisting = false;

	// --- Target Actor Settings ---

	/** Tag that makes an actor a target actor: one TargetActor entry at its transform, its own meshes not exported.
	 *  An ATargetPoint is one without the tag; None turns the tag off. A target the filters refuse gives no entry,
	 *  and its meshes are exported only through a listed parent actor that passes */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Actors")
	FName TargetActorTag = FName(TEXT("ManifestTarget"));

	/** Class to spawn for TargetActor entries on import (default: ATargetPoint) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Actors")
	TSubclassOf<AActor> TargetActorSpawnClass;

	// --- Helpers ---

	/**
	 * Find the class override that applies to an actor class: the first entry of ClassOverrides, in list
	 * order, whose class is set and is the class looked up or one of its parents (not the most specific).
	 * @param ActorClass   The class looked up; null finds none.
	 * @param OutOverride  Set to a copy of the override found; left as it was when none is.
	 * @return true when an override applies.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest")
	bool GetClassOverride(TSubclassOf<AActor> ActorClass, FActorClassOverride& OutOverride) const;

	/**
	 * Whether an actor passes this config's filters, checked in order: IncludeOnlyClasses (when it holds a
	 * set entry, its class is one of them or a child of one), ExcludeClasses (not one of them nor a child),
	 * RequireTags (when not empty, it holds at least one) and ExcludeTags (it holds none). Unset class
	 * entries never match, so an IncludeOnlyClasses list of unset entries only does not filter; tags are
	 * FNames, compared ignoring case.
	 * @param Actor  The actor; null fails.
	 * @return true when it passes all four.
	 */
	UFUNCTION(BlueprintCallable, Category = "Scene Manifest")
	bool PassesFilter(AActor* Actor) const;

	/**
	 * The custom fields to extract for an actor.
	 * @param Actor  The actor; null gets the global fields only.
	 * @return GlobalCustomFields, then the AdditionalFields of the override GetClassOverride finds for the
	 *         actor's class. Nothing is deduplicated: a field name listed twice is extracted twice, and the
	 *         later value set replaces the earlier one in the entry (SetCustomField).
	 */
	TArray<FCustomFieldDefinition> GetCustomFieldsForActor(AActor* Actor) const;
};

// ============================================================================
// EXPORT/IMPORT RESULTS
// ============================================================================

/** What an export did (ExportToManifest, ExportSelectedToManifest, ExportAllToManifest, ExportActorsToManifest). */
USTRUCT(BlueprintType)
struct SCENEMANIFEST_API FManifestExportResult
{
	GENERATED_BODY()

	/** True when the file was written */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	bool bSuccess = false;

	/** The file written; empty unless bSuccess */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	FString OutputPath;

	/** Entries built: one per target actor and per exported mesh component (counted also when no file was
	 *  written) */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	int32 ExportedCount = 0;

	// FIXME: two over-counts (SceneManifestLibraryExport.cpp BuildEntriesFromActors). (a) A target actor the
	// filters refuse is counted in the first pass, but is not added to ProcessedAsTarget, so the second pass counts
	// each of its meshes again: an actor tagged ManifestTarget and an excluded tag, with one mesh, gives 2. (b) Export
	// Selected on a target parent whose child actor is not selected counts the child's mesh, with no filter set: the
	// parent reaches it (child actors included) and does not export it, being a target, and no one else does.
	/** Target actors, and mesh components, that the config's filters left out. Hidden or meshless components,
	 *  world infrastructure and an exported target actor's own meshes are left out uncounted. Over-counted in two
	 *  cases (a known bug) */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	int32 SkippedCount = 0;

	/** What happened, one line each: why nothing was written, or (not for ExportActorsToManifest) the counts and
	 *  the path */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	TArray<FString> Messages;

	/** The entries built, in file order: the target actors first, then the meshes */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	TArray<FManifestEntry> Entries;
};

/** What an import did (ImportFromManifest, SpawnFromEntries, SpawnFromEntriesWithCoordinates). */
USTRUCT(BlueprintType)
struct SCENEMANIFEST_API FManifestImportResult
{
	GENERATED_BODY()

	/** True when at least one actor spawned */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	bool bSuccess = false;

	/** The file chosen, also when it then fails to read; empty when no file was chosen, and for the Spawn calls */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	FString SourcePath;

	/** Actors spawned */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	int32 SpawnedCount = 0;

	/** Entries that spawned nothing (a mesh that did not load, a failed spawn). Entries the parser skipped are not
	 *  counted; their lines are in Messages */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	int32 SkippedCount = 0;

	/** One line each: the spawn's own first (Messages[0] is its first line), then the skipped entries, the
	 *  coordinate settings used and, for a file below Version 2.0, a line saying so. A file refused before
	 *  spawning has its reason first */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	TArray<FString> Messages;

	/** The actors spawned, in entry order */
	UPROPERTY(BlueprintReadOnly, Category = "Result")
	TArray<AActor*> AffectedActors;
};
