// USceneManifestLibrary, part 2 of 4: export, from actors to manifest entries and the file (the other parts: see
// SceneManifestLibrary.cpp).
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"

// ============================================================================
// EXPORT FUNCTIONS
// ============================================================================

FManifestExportResult USceneManifestLibrary::ExportToManifest(
	USceneManifestConfig* Config,
	bool bSelectedOnly,
	const FString& OutputPath)
{
	FManifestExportResult Result;

	// Collect all actors first
	TArray<AActor*> AllActors = CollectActors(bSelectedOnly);
	
	if (AllActors.Num() == 0)
	{
		Result.Messages.Add(bSelectedOnly ?
			TEXT("No actors selected") : 
			TEXT("No actors found in level"));
		return Result;
	}

	BuildEntriesFromActors(Config, AllActors, Result);

	if (Result.Entries.Num() == 0)
	{
		Result.Messages.Add(TEXT("No exportable content found"));
		return Result;
	}

	// Get output path
	FString FinalPath = GetSavePath(OutputPath, bSelectedOnly);
	if (FinalPath.IsEmpty())
	{
		Result.Messages.Add(TEXT("Export cancelled - no output path"));
		return Result;
	}

	// Build metadata from config; Version is the format's own (FManifestMetadata's default)
	FManifestMetadata Metadata;
	if (Config)
	{
		Metadata.FromCoordinateSettings(Config->CoordinateSettings);
	}
	else
	{
		// Default to UE native coordinates
		Metadata.CoordinateSystem = EManifestCoordinateSystem::LH_ZUp;
		Metadata.Units = EManifestUnits::Centimeters;
		Metadata.AdditionalScale = 1.0f;
		Metadata.Offset = FVector::ZeroVector;
	}

	// Serialize and write
	FString JsonContent = SerializeEntriesToJson(Result.Entries, Metadata);

	if (FFileHelper::SaveStringToFile(JsonContent, *FinalPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		Result.bSuccess = true;
		Result.OutputPath = FinalPath;
		
		// Count by type for message
		int32 MeshCount = 0, TargetCount = 0;
		for (const FManifestEntry& E : Result.Entries)
		{
			if (E.EntryType == EManifestEntryType::TargetActor) TargetCount++;
			else MeshCount++;
		}
		Result.Messages.Add(FString::Printf(TEXT("Exported %d static meshes, %d target actors to %s"), 
			MeshCount, TargetCount, *FinalPath));
	}
	else
	{
		Result.Messages.Add(FString::Printf(TEXT("Failed to write file: %s"), *FinalPath));
	}

	return Result;
}

FManifestExportResult USceneManifestLibrary::ExportSelectedToManifest(
	USceneManifestConfig* Config,
	const FString& OutputPath)
{
	return ExportToManifest(Config, true, OutputPath);
}

FManifestExportResult USceneManifestLibrary::ExportAllToManifest(
	USceneManifestConfig* Config,
	const FString& OutputPath)
{
	return ExportToManifest(Config, false, OutputPath);
}

FManifestExportResult USceneManifestLibrary::ExportActorsToManifest(
	USceneManifestConfig* Config,
	const TArray<AActor*>& Actors,
	const FString& OutputPath)
{
	FManifestExportResult Result;

	if (Actors.Num() == 0)
	{
		Result.Messages.Add(TEXT("No actors provided"));
		return Result;
	}

	BuildEntriesFromActors(Config, Actors, Result);

	if (Result.Entries.Num() == 0)
	{
		Result.Messages.Add(TEXT("No exportable content found in provided actors"));
		return Result;
	}

	FString FinalPath = GetSavePath(OutputPath, false);
	if (FinalPath.IsEmpty())
	{
		Result.Messages.Add(TEXT("Export cancelled"));
		return Result;
	}

	// Build metadata from config; Version is the format's own (FManifestMetadata's default)
	FManifestMetadata Metadata;
	if (Config)
	{
		Metadata.FromCoordinateSettings(Config->CoordinateSettings);
	}
	else
	{
		Metadata.CoordinateSystem = EManifestCoordinateSystem::LH_ZUp;
		Metadata.Units = EManifestUnits::Centimeters;
		Metadata.AdditionalScale = 1.0f;
		Metadata.Offset = FVector::ZeroVector;
	}

	FString JsonContent = SerializeEntriesToJson(Result.Entries, Metadata);

	if (FFileHelper::SaveStringToFile(JsonContent, *FinalPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		Result.bSuccess = true;
		Result.OutputPath = FinalPath;
	}
	else
	{
		Result.Messages.Add(FString::Printf(TEXT("Failed to write: %s"), *FinalPath));
	}

	return Result;
}

TArray<FManifestEntry> USceneManifestLibrary::BuildManifestEntries(
	USceneManifestConfig* Config,
	const TArray<AActor*>& Actors)
{
	FManifestExportResult Result;
	BuildEntriesFromActors(Config, Actors, Result);
	return Result.Entries;
}

void USceneManifestLibrary::BuildEntriesFromActors(
	USceneManifestConfig* Config,
	const TArray<AActor*>& Actors,
	FManifestExportResult& Result)
{
	// Each actor once, in list order; no nulls
	TArray<AActor*> AllActors;
	for (AActor* Actor : Actors)
	{
		if (Actor)
		{
			AllActors.AddUnique(Actor);
		}
	}

	TMap<FString, int32> NameCounters;
	TSet<AActor*> ProcessedAsTarget; // Track actors processed as targets

	// First pass: collect TargetActors
	for (AActor* Actor : AllActors)
	{
		if (IsTargetActor(Actor, Config))
		{
			// Apply config filter if provided
			if (Config && !Config->PassesFilter(Actor))
			{
				Result.SkippedCount++;
				continue;
			}

			FManifestEntry Entry = BuildEntryFromTargetActor(Actor, Config, Result.Entries.Num(), NameCounters);
			Result.Entries.Add(Entry);
			Result.ExportedCount++;
			ProcessedAsTarget.Add(Actor);
		}
	}

	// Second pass: collect StaticMeshComponents from non-target actors. GetComponents with child actors included
	// reaches a child actor's meshes from its own pass AND from each listed parent's, so each mesh is exported by one
	// of them only: the topmost of its owner and the owner's listed parents whose mesh pass exports (it is no target
	// actor, and the filter passes it). A child is skipped only when such a parent takes it; under a refused or a
	// target parent it is exported on its own. A target actor's own meshes are not exported at all.
	const TSet<AActor*> ActorSet(AllActors);
	auto Exports = [Config, &ProcessedAsTarget](AActor* Actor)
	{
		return !ProcessedAsTarget.Contains(Actor) && (!Config || Config->PassesFilter(Actor));
	};
	for (AActor* Actor : AllActors)
	{
		// Get all static mesh components from this actor
		TArray<UStaticMeshComponent*> Components;
		Actor->GetComponents<UStaticMeshComponent>(Components, true);

		for (UStaticMeshComponent* SMC : Components)
		{
			if (!ShouldExportComponent(SMC) || ProcessedAsTarget.Contains(SMC->GetOwner()))
			{
				continue;
			}

			// The owner and its listed parents, the topmost first
			TArray<AActor*, TInlineAllocator<4>> Listed;
			for (AActor* A = SMC->GetOwner(); A; A = A->GetParentActor())
			{
				if (ActorSet.Contains(A))
				{
					Listed.Insert(A, 0);
				}
			}
			// The actor whose pass this is reached the mesh through its child actors, so it is above the owner even
			// when the parent links do not say so (GetParentActor null on the way): put it first, or the mesh would
			// be exported, and counted, by no one.
			if (!Listed.Contains(Actor))
			{
				Listed.Insert(Actor, 0);
			}
			AActor* const* Exporter = Listed.FindByPredicate(Exports);
			if (!Exporter)
			{
				// No one exports it: counted once as refused, by the topmost
				if (Listed.Num() > 0 && Listed[0] == Actor)
				{
					Result.SkippedCount++;
				}
				continue;
			}
			if (*Exporter != Actor)
			{
				continue;
			}

			FManifestEntry Entry = BuildEntryFromComponent(SMC, Config, Result.Entries.Num(), NameCounters);
			Result.Entries.Add(Entry);
			Result.ExportedCount++;
		}
	}
}

// ============================================================================
// INTERNAL HELPERS
// ============================================================================

FManifestEntry USceneManifestLibrary::BuildEntryFromComponent(
	UStaticMeshComponent* Component,
	USceneManifestConfig* Config,
	int32 Index,
	TMap<FString, int32>& NameCounters)
{
	FManifestEntry Entry;

	if (!Component || !Component->GetStaticMesh())
	{
		return Entry;
	}

	AActor* Owner = Component->GetOwner();

	// Set entry type explicitly
	Entry.EntryType = EManifestEntryType::StaticMesh;

	// Get config settings or use defaults
	FDefaultFieldSettings Fields;
	FManifestCoordinateSettings CoordSettings;
	
	if (Config)
	{
		Fields = Config->DefaultFields;
		CoordSettings = Config->CoordinateSettings;
	}

	// Name - generated from component
	if (Fields.bIncludeName)
	{
		Entry.Name = GenerateNameForComponent(Component, Config, Index, NameCounters);
	}

	// Actor class - we store StaticMeshActor since that's what import creates
	if (Fields.bIncludeActorClass)
	{
		Entry.ActorClass = AStaticMeshActor::StaticClass()->GetPathName();
	}

	// Source tracking - store original actor/component info
	if (Owner)
	{
		Entry.SourceActorClass = Owner->GetClass()->GetPathName();
		Entry.SourceActorName = Owner->GetActorLabel();
		Entry.SourceComponentName = Component->GetName();
		
		// Capture outliner folder path
		FName FolderPathName = Owner->GetFolderPath();
		if (!FolderPathName.IsNone())
		{
			Entry.FolderPath = FolderPathName.ToString();
		}
	}

	// Tags from owner actor
	if (Fields.bIncludeTags && Owner)
	{
		for (const FName& Tag : Owner->Tags)
		{
			Entry.Tags.Add(Tag.ToString());
		}
	}

	// Transform - USE COMPONENT'S WORLD TRANSFORM, not actor transform
	FTransform WorldTransform = Component->GetComponentTransform();
	FVector Location = WorldTransform.GetLocation();
	FRotator Rotation = WorldTransform.GetRotation().Rotator();
	FVector Scale = WorldTransform.GetScale3D();

	if (Fields.bIncludeLocation)
	{
		Entry.Location = CoordSettings.ConvertLocationToTarget(Location);
	}
	if (Fields.bIncludeRotation)
	{
		Entry.Rotation = CoordSettings.ConvertRotationToTarget(Rotation);
	}
	if (Fields.bIncludeScale)
	{
		Entry.Scale = CoordSettings.ConvertScaleToTarget(Scale);
	}

	// Mesh path
	if (Fields.bIncludeMeshPath)
	{
		Entry.MeshPath = Component->GetStaticMesh()->GetPathName();
	}

	// Materials
	if (Fields.bIncludeMaterialPaths)
	{
		for (int32 i = 0; i < Component->GetNumMaterials(); i++)
		{
			UMaterialInterface* Mat = Component->GetMaterial(i);
			Entry.MaterialPaths.Add(Mat ? Mat->GetPathName() : TEXT(""));
		}
	}

	// Custom fields from config
	if (Config && Owner)
	{
		TArray<FCustomFieldDefinition> CustomFields = Config->GetCustomFieldsForActor(Owner);
		for (const FCustomFieldDefinition& FieldDef : CustomFields)
		{
			FString Value;
			bool bFound = ExtractCustomFieldValue(Owner, FieldDef, Value);
			
			if (bFound || !FieldDef.bRequired)
			{
				Entry.SetCustomField(FieldDef.FieldName, Value);
			}
		}
	}

	return Entry;
}

FManifestEntry USceneManifestLibrary::BuildEntryFromTargetActor(
	AActor* Actor,
	USceneManifestConfig* Config,
	int32 Index,
	TMap<FString, int32>& NameCounters)
{
	FManifestEntry Entry;

	if (!Actor)
	{
		return Entry;
	}

	// Set entry type
	Entry.EntryType = EManifestEntryType::TargetActor;

	// Get config settings or use defaults
	FDefaultFieldSettings Fields;
	FManifestCoordinateSettings CoordSettings;
	
	if (Config)
	{
		Fields = Config->DefaultFields;
		CoordSettings = Config->CoordinateSettings;
	}

	// Name - use actor label with deduplication
	if (Fields.bIncludeName)
	{
		FString BaseName = Actor->GetActorLabel();
		if (BaseName.IsEmpty())
		{
			BaseName = Actor->GetName();
		}
		
		if (!NameCounters.Contains(BaseName))
		{
			NameCounters.Add(BaseName, 0);
			Entry.Name = BaseName;
		}
		else
		{
			int32 Counter = ++NameCounters[BaseName];
			Entry.Name = FString::Printf(TEXT("%s_%d"), *BaseName, Counter);
		}
	}

	// Actor class - store original class
	if (Fields.bIncludeActorClass)
	{
		Entry.ActorClass = Actor->GetClass()->GetPathName();
	}

	// Folder path
	FName FolderPathName = Actor->GetFolderPath();
	if (!FolderPathName.IsNone())
	{
		Entry.FolderPath = FolderPathName.ToString();
	}

	// Tags - include all tags
	if (Fields.bIncludeTags)
	{
		for (const FName& Tag : Actor->Tags)
		{
			Entry.Tags.Add(Tag.ToString());
		}
	}

	// Transform - actor's world transform
	FVector Location = Actor->GetActorLocation();
	FRotator Rotation = Actor->GetActorRotation();
	FVector Scale = Actor->GetActorScale3D();

	if (Fields.bIncludeLocation)
	{
		Entry.Location = CoordSettings.ConvertLocationToTarget(Location);
	}
	if (Fields.bIncludeRotation)
	{
		Entry.Rotation = CoordSettings.ConvertRotationToTarget(Rotation);
	}
	if (Fields.bIncludeScale)
	{
		Entry.Scale = CoordSettings.ConvertScaleToTarget(Scale);
	}

	// No mesh data for target actors

	// Custom fields from config
	if (Config)
	{
		TArray<FCustomFieldDefinition> CustomFields = Config->GetCustomFieldsForActor(Actor);
		for (const FCustomFieldDefinition& FieldDef : CustomFields)
		{
			FString Value;
			bool bFound = ExtractCustomFieldValue(Actor, FieldDef, Value);
			
			if (bFound || !FieldDef.bRequired)
			{
				Entry.SetCustomField(FieldDef.FieldName, Value);
			}
		}
	}

	return Entry;
}

FString USceneManifestLibrary::GenerateNameForComponent(
	UStaticMeshComponent* Component,
	USceneManifestConfig* Config,
	int32 Index,
	TMap<FString, int32>& NameCounters)
{
	if (!Component)
	{
		return FString::Printf(TEXT("SM_%03d"), Index);
	}

	AActor* Owner = Component->GetOwner();
	
	// Default: ActorLabel_ComponentName or just mesh name if no owner
	if (!Config)
	{
		FString BaseName;
		if (Owner)
		{
			BaseName = Owner->GetActorLabel() + TEXT("_") + Component->GetName();
		}
		else if (Component->GetStaticMesh())
		{
			BaseName = Component->GetStaticMesh()->GetName();
		}
		else
		{
			BaseName = TEXT("SM");
		}

		// Dedupe
		if (!NameCounters.Contains(BaseName))
		{
			NameCounters.Add(BaseName, 0);
			return BaseName;
		}
		else
		{
			int32 Counter = ++NameCounters[BaseName];
			return FString::Printf(TEXT("%s_%d"), *BaseName, Counter);
		}
	}

	// Check for class override with custom prefix
	FString Prefix;
	if (Owner)
	{
		FActorClassOverride Override;
		if (Config->GetClassOverride(Owner->GetClass(), Override) && !Override.NamePrefix.IsEmpty())
		{
			Prefix = Override.NamePrefix;
		}
	}

	const FManifestNamingSettings& Settings = Config->NamingSettings;

	switch (Settings.NamingMode)
	{
	case EManifestNamingMode::ActorName:
		{
			// ActorName_ComponentName
			FString BaseName = Owner ? (Owner->GetName() + TEXT("_") + Component->GetName()) : Component->GetName();
			if (!NameCounters.Contains(BaseName))
			{
				NameCounters.Add(BaseName, 0);
				return BaseName;
			}
			int32 Counter = ++NameCounters[BaseName];
			return FString::Printf(TEXT("%s_%d"), *BaseName, Counter);
		}

	case EManifestNamingMode::ActorLabel:
		{
			// ActorLabel_ComponentName
			FString BaseName = Owner ? (Owner->GetActorLabel() + TEXT("_") + Component->GetName()) : Component->GetName();
			if (!NameCounters.Contains(BaseName))
			{
				NameCounters.Add(BaseName, 0);
				return BaseName;
			}
			int32 Counter = ++NameCounters[BaseName];
			return FString::Printf(TEXT("%s_%d"), *BaseName, Counter);
		}

	case EManifestNamingMode::SequentialNumbered:
		{
			FString UsePrefix = Prefix.IsEmpty() ? Settings.SequentialPrefix : Prefix;

			if (!NameCounters.Contains(UsePrefix))
			{
				NameCounters.Add(UsePrefix, 0);
			}
			int32 Counter = NameCounters[UsePrefix]++;

			FString CounterStr = FString::FromInt(Counter);
			while (CounterStr.Len() < Settings.SequentialDigits)
			{
				CounterStr = TEXT("0") + CounterStr;
			}
			return UsePrefix + CounterStr;
		}

	case EManifestNamingMode::ActorNameDeduped:
		{
			FString BaseName = Owner ? Owner->GetName() : TEXT("SM");
			if (!NameCounters.Contains(BaseName))
			{
				NameCounters.Add(BaseName, 0);
				return BaseName;
			}
			else
			{
				int32 Counter = ++NameCounters[BaseName];
				return FString::Printf(TEXT("%s_%d"), *BaseName, Counter);
			}
		}

	default:
		return FString::Printf(TEXT("SM_%03d"), Index);
	}
}

bool USceneManifestLibrary::ExtractCustomFieldValue(
	AActor* Actor,
	const FCustomFieldDefinition& FieldDef,
	FString& OutValue)
{
	if (!Actor)
	{
		OutValue = FieldDef.DefaultValue;
		return false;
	}

	switch (FieldDef.Source)
	{
	case ECustomFieldSource::Constant:
		OutValue = FieldDef.SourceIdentifier;
		return true;

	case ECustomFieldSource::TagKeyValue:
		for (const FName& Tag : Actor->Tags)
		{
			FString TagStr = Tag.ToString();
			FString Key, Value;
			if (TagStr.Split(TEXT("="), &Key, &Value) && Key.Equals(FieldDef.SourceIdentifier, ESearchCase::IgnoreCase))
			{
				OutValue = Value;
				return true;
			}
		}
		OutValue = FieldDef.DefaultValue;
		return false;

	case ECustomFieldSource::ActorProperty:
		{
			FProperty* Prop = Actor->GetClass()->FindPropertyByName(FName(*FieldDef.SourceIdentifier));
			if (Prop)
			{
				void* ValuePtr = Prop->ContainerPtrToValuePtr<void>(Actor);
				Prop->ExportTextItem_Direct(OutValue, ValuePtr, nullptr, Actor, PPF_None);
				return true;
			}
		}
		OutValue = FieldDef.DefaultValue;
		return false;

	case ECustomFieldSource::ComponentProperty:
		{
			FString CompClass, PropName;
			if (FieldDef.SourceIdentifier.Split(TEXT("."), &CompClass, &PropName))
			{
				TArray<UActorComponent*> Components;
				Actor->GetComponents(Components);
				for (UActorComponent* Comp : Components)
				{
					if (Comp->GetClass()->GetName().Contains(CompClass))
					{
						FProperty* Prop = Comp->GetClass()->FindPropertyByName(FName(*PropName));
						if (Prop)
						{
							void* ValuePtr = Prop->ContainerPtrToValuePtr<void>(Comp);
							Prop->ExportTextItem_Direct(OutValue, ValuePtr, nullptr, Comp, PPF_None);
							return true;
						}
					}
				}
			}
		}
		OutValue = FieldDef.DefaultValue;
		return false;

	default:
		OutValue = FieldDef.DefaultValue;
		return false;
	}
}
