// USceneManifestLibrary, part 4 of 4: writing the manifest's JSON text (the other parts: see SceneManifestLibrary.cpp).
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "SceneManifestEntryFields.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

// ============================================================================
// NUMERIC PRECISION HELPERS
// ============================================================================

/** Default decimal places for different value types */
static constexpr int32 LOCATION_DECIMAL_PLACES = 4;
static constexpr int32 ROTATION_DECIMAL_PLACES = 4;
static constexpr int32 SCALE_DECIMAL_PLACES = 6;

/** 
 * Format a double as a clean string with specified decimal places.
 * Removes trailing zeros and unnecessary decimal points.
 * NOTE: a finite Value only: printf writes a NaN or an infinity as a bare word JSON cannot hold (MakeNumber writes
 * those as null).
 */
static FString FormatNumberClean(double Value, int32 DecimalPlaces)
{
	// Handle very small values that are essentially zero
	if (FMath::Abs(Value) < 1e-10)
	{
		return TEXT("0");
	}
	
	// Format with fixed precision
	FString Result = FString::Printf(TEXT("%.*f"), DecimalPlaces, Value);
	
	// Remove trailing zeros after decimal point
	if (Result.Contains(TEXT(".")))
	{
		while (Result.EndsWith(TEXT("0")))
		{
			Result.LeftChopInline(1);
		}
		if (Result.EndsWith(TEXT(".")))
		{
			Result.LeftChopInline(1);
		}
	}
	
	return Result;
}

/**
 * One number of the file: FormatNumberClean's text, rounded to DecimalPlaces, written as it is, or null when Value is
 * not finite (NaN, +inf, -inf).
 * NOTE: an FJsonValueNumberString, which FJsonSerializer writes raw (its PreferStringRepresentation), so the rounded
 * text is what the file holds: a plain FJsonValueNumber goes through the print policy's WriteDouble, which writes
 * 17 significant digits (0.96 as 0.95999999999999996). So no number reaches the print policy, and it needs no
 * non-finite guard (RS's RS::Json::Serialize guards its policy instead: it writes doubles).
 */
static TSharedRef<FJsonValue> MakeNumber(double Value, int32 DecimalPlaces)
{
	if (!FMath::IsFinite(Value))
	{
		return MakeShared<FJsonValueNull>();
	}
	return MakeShared<FJsonValueNumberString>(FormatNumberClean(Value, DecimalPlaces));
}

/** A vector as an { "X", "Y", "Z" } object of MakeNumber numbers. */
static TSharedRef<FJsonValue> MakeVector(const FVector& V, int32 DecimalPlaces)
{
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetField(TEXT("X"), MakeNumber(V.X, DecimalPlaces));
	Obj->SetField(TEXT("Y"), MakeNumber(V.Y, DecimalPlaces));
	Obj->SetField(TEXT("Z"), MakeNumber(V.Z, DecimalPlaces));
	return MakeShared<FJsonValueObject>(Obj);
}

/** A rotator as a { "Pitch", "Yaw", "Roll" } object of MakeNumber numbers. */
static TSharedRef<FJsonValue> MakeRotator(const FRotator& R, int32 DecimalPlaces)
{
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetField(TEXT("Pitch"), MakeNumber(R.Pitch, DecimalPlaces));
	Obj->SetField(TEXT("Yaw"), MakeNumber(R.Yaw, DecimalPlaces));
	Obj->SetField(TEXT("Roll"), MakeNumber(R.Roll, DecimalPlaces));
	return MakeShared<FJsonValueObject>(Obj);
}

/** An array of strings. */
static TArray<TSharedPtr<FJsonValue>> MakeStrings(const TArray<FString>& Strings)
{
	TArray<TSharedPtr<FJsonValue>> Out;
	for (const FString& S : Strings)
	{
		Out.Add(MakeShared<FJsonValueString>(S));
	}
	return Out;
}

/**
 * The engine's pretty print policy with every line ended by \n alone. TPrettyJsonPrintPolicy ends a line with
 * LINE_TERMINATOR, which is \r\n on Windows; the hand-written writer before it wrote \n, so a manifest written again
 * would otherwise differ on every line. TJsonWriter calls PrintPolicy::WriteLineTerminator, so this one is used.
 */
struct FManifestPrintPolicy : public TPrettyJsonPrintPolicy<TCHAR>
{
	static inline void WriteLineTerminator(FArchive* Stream)
	{
		TJsonPrintPolicy<TCHAR>::WriteChar(Stream, TEXT('\n'));
	}
};

/**
 * The manifest as text, written by the engine's FJsonSerializer (FManifestPrintPolicy), so every string and key is
 * escaped as JSON needs: a quote, a backslash and every control character (U+0001-001F, as \uXXXX or its short
 * escape); an apostrophe is written as it is. Members are written in the order they are set (FJsonObject keeps
 * insertion order).
 */
static FString SerializeManifestToJsonString(
	const FManifestMetadata& Metadata,
	const TArray<FManifestEntry>& Entries)
{
	const TSharedRef<FJsonObject> Manifest = MakeShared<FJsonObject>();
	Manifest->SetStringField(TEXT("Version"), Metadata.Version);
	Manifest->SetStringField(TEXT("CoordinateSystem"), USceneManifestLibrary::CoordinateSystemToString(Metadata.CoordinateSystem));
	Manifest->SetStringField(TEXT("Units"), USceneManifestLibrary::UnitsToString(Metadata.Units));
	Manifest->SetField(TEXT("AdditionalScale"), MakeNumber(Metadata.AdditionalScale, 6));
	Manifest->SetField(TEXT("Offset"), MakeVector(Metadata.Offset, LOCATION_DECIMAL_PLACES));

	TArray<TSharedPtr<FJsonValue>> EntryValues;
	for (const FManifestEntry& Entry : Entries)
	{
		const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(TEXT("EntryType"), Entry.EntryType == EManifestEntryType::TargetActor ? TEXT("TargetActor") : TEXT("StaticMesh"));

		// Identity
		Obj->SetStringField(TEXT("Name"), Entry.Name);
		Obj->SetStringField(TEXT("ActorClass"), Entry.ActorClass);

		// Source tracking (only if populated)
		if (!Entry.SourceActorClass.IsEmpty())
		{
			Obj->SetStringField(TEXT("SourceActorClass"), Entry.SourceActorClass);
		}
		if (!Entry.SourceActorName.IsEmpty())
		{
			Obj->SetStringField(TEXT("SourceActorName"), Entry.SourceActorName);
		}
		if (!Entry.SourceComponentName.IsEmpty())
		{
			Obj->SetStringField(TEXT("SourceComponentName"), Entry.SourceComponentName);
		}
		if (!Entry.FolderPath.IsEmpty())
		{
			Obj->SetStringField(TEXT("FolderPath"), Entry.FolderPath);
		}

		Obj->SetArrayField(TEXT("Tags"), MakeStrings(Entry.Tags));

		// Transform with clean numbers
		Obj->SetField(TEXT("Location"), MakeVector(Entry.Location, LOCATION_DECIMAL_PLACES));
		Obj->SetField(TEXT("Rotation"), MakeRotator(Entry.Rotation, ROTATION_DECIMAL_PLACES));
		Obj->SetField(TEXT("Scale"), MakeVector(Entry.Scale, SCALE_DECIMAL_PLACES));

		// Mesh fields - only for StaticMesh entries
		if (Entry.EntryType == EManifestEntryType::StaticMesh)
		{
			Obj->SetStringField(TEXT("MeshPath"), Entry.MeshPath);
			Obj->SetArrayField(TEXT("MaterialPaths"), MakeStrings(Entry.MaterialPaths));
		}

		// Custom fields, each as a string. One named like a fixed field would be read back AS that field (the parser
		// compares keys ignoring case), and would replace it here (FJsonObject's keys ignore case too): not written.
		for (const TPair<FString, FString>& Pair : Entry.CustomFields)
		{
			if (SceneManifest::IsFixedEntryField(Pair.Key))
			{
				UE_LOG(LogTemp, Warning, TEXT("SceneManifest: custom field '%s' of entry '%s' has the name of a fixed field and is not written"),
					*Pair.Key, *Entry.Name);
				continue;
			}
			Obj->SetStringField(Pair.Key, Pair.Value);
		}

		EntryValues.Add(MakeShared<FJsonValueObject>(Obj));
	}

	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetObjectField(TEXT("Manifest"), Manifest);
	Root->SetArrayField(TEXT("Entries"), EntryValues);

	FString Json;
	const TSharedRef<TJsonWriter<TCHAR, FManifestPrintPolicy>> Writer = TJsonWriterFactory<TCHAR, FManifestPrintPolicy>::Create(&Json);
	FJsonSerializer::Serialize(Root, Writer);
	Json += TEXT("\n");
	return Json;
}

// ============================================================================
// UTILITY FUNCTIONS
// ============================================================================

FString USceneManifestLibrary::SerializeEntriesToJson(const TArray<FManifestEntry>& Entries, const FManifestMetadata& Metadata)
{
	return SerializeManifestToJsonString(Metadata, Entries);
}
