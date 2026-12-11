// The fixed fields of a manifest entry: one list, read by the writer (SceneManifestLibraryJson.cpp) and the parser
// (SceneManifestLibraryImport.cpp), so a custom field the writer writes is one the parser reads back as custom.
#pragma once

#include "CoreMinimal.h"

namespace SceneManifest
{
	/**
	 * Whether Key names one of an entry's fixed fields (EntryType, Name, ActorClass, MeshPath, Tags, Location, Rotation,
	 * Scale, MaterialPaths, SourceActorClass, SourceActorName, SourceComponentName, FolderPath).
	 * NOTE: compared ignoring case, as the parser reads keys: FJsonObject holds its members in a
	 * TMap<UE::FSharedString> on UE 5.8 (Dom/JsonObject.h; FSharedString compares and hashes ignoring case), so
	 * "name" IS "Name" to it.
	 * @param Key  The field name.
	 * @return true for a fixed field's name, in any case.
	 */
	inline bool IsFixedEntryField(FStringView Key)
	{
		static const FStringView Fixed[] = {
			TEXTVIEW("EntryType"), TEXTVIEW("Name"), TEXTVIEW("ActorClass"), TEXTVIEW("MeshPath"), TEXTVIEW("Tags"),
			TEXTVIEW("Location"), TEXTVIEW("Rotation"), TEXTVIEW("Scale"), TEXTVIEW("MaterialPaths"),
			TEXTVIEW("SourceActorClass"), TEXTVIEW("SourceActorName"), TEXTVIEW("SourceComponentName"),
			TEXTVIEW("FolderPath") };
		for (const FStringView& Name : Fixed)
		{
			if (Key.Equals(Name, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}
}
