// SceneManifest.Json.*: SerializeEntriesToJson, then ParseManifestJson / ParseManifestMetadata on its text.
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "Misc/AutomationTest.h"
#include "SceneManifestTestHelpers.h"

using namespace SceneManifestTests;

namespace
{
	FManifestEntry MeshEntry()
	{
		FManifestEntry E;
		E.EntryType = EManifestEntryType::StaticMesh;
		E.Name = TEXT("Chair_StaticMeshComponent0");
		E.ActorClass = TEXT("/Script/Engine.StaticMeshActor");
		E.Tags = { TEXT("Furniture"), TEXT("Indoor") };
		E.Location = FVector(1.5, -2.25, 300.0);
		E.Rotation = FRotator(10.0, -20.0, 30.125);
		E.Scale = FVector(1.0, 2.0, 0.5);
		E.MeshPath = CubeMeshPath();
		E.MaterialPaths = { TEXT("/Game/Materials/M_Wood.M_Wood"), FString() };
		E.SourceActorClass = TEXT("/Script/Engine.StaticMeshActor");
		E.SourceActorName = TEXT("Chair");
		E.SourceComponentName = TEXT("StaticMeshComponent0");
		E.FolderPath = TEXT("Props/Indoor");
		E.SetCustomField(TEXT("Color"), TEXT("Red"));
		E.SetCustomField(TEXT("Weight"), TEXT("12"));
		return E;
	}

	FManifestEntry TargetEntry()
	{
		FManifestEntry E;
		E.EntryType = EManifestEntryType::TargetActor;
		E.Name = TEXT("SpawnPoint");
		E.ActorClass = TEXT("/Script/Engine.TargetPoint");
		E.Location = FVector(-100.0, 0.0, 50.0);
		E.Rotation = FRotator(0.0, 90.0, 0.0);
		E.Scale = FVector(1.0, 1.0, 1.0);
		// A TargetActor entry is written without its mesh fields.
		E.MeshPath = CubeMeshPath();
		E.MaterialPaths = { TEXT("/Game/Materials/M_Wood.M_Wood") };
		return E;
	}

	FManifestMetadata Metadata(EManifestCoordinateSystem System = EManifestCoordinateSystem::LH_ZUp,
		EManifestUnits Units = EManifestUnits::Centimeters)
	{
		FManifestMetadata M;
		M.Version = TEXT("1.0");
		M.CoordinateSystem = System;
		M.Units = Units;
		M.AdditionalScale = 2.5f;
		M.Offset = FVector(1.0, -2.0, 3.5);
		return M;
	}

	void TestSameEntry(FAutomationTestBase& Test, const FString& What, const FManifestEntry& Got, const FManifestEntry& Want)
	{
		Test.TestTrue(What + TEXT(": EntryType"), Got.EntryType == Want.EntryType);
		TestSameText(Test, What + TEXT(": Name"), Got.Name, Want.Name);
		TestSameText(Test, What + TEXT(": ActorClass"), Got.ActorClass, Want.ActorClass);
		TestSameTexts(Test, What + TEXT(": Tags"), Got.Tags, Want.Tags);
		Test.TestEqual(What + TEXT(": Location"), Got.Location, Want.Location);
		Test.TestEqual(What + TEXT(": Rotation"), Got.Rotation, Want.Rotation);
		Test.TestEqual(What + TEXT(": Scale"), Got.Scale, Want.Scale);
		TestSameText(Test, What + TEXT(": MeshPath"), Got.MeshPath, Want.MeshPath);
		TestSameTexts(Test, What + TEXT(": MaterialPaths"), Got.MaterialPaths, Want.MaterialPaths);
		TestSameText(Test, What + TEXT(": SourceActorClass"), Got.SourceActorClass, Want.SourceActorClass);
		TestSameText(Test, What + TEXT(": SourceActorName"), Got.SourceActorName, Want.SourceActorName);
		TestSameText(Test, What + TEXT(": SourceComponentName"), Got.SourceComponentName, Want.SourceComponentName);
		TestSameText(Test, What + TEXT(": FolderPath"), Got.FolderPath, Want.FolderPath);
		Test.TestEqual(What + TEXT(": custom field count"), Got.CustomFields.Num(), Want.CustomFields.Num());
		for (const TPair<FString, FString>& Pair : Want.CustomFields)
		{
			const FString* Value = Got.CustomFields.Find(Pair.Key);
			Test.TestTrue(FString::Printf(TEXT("%s: custom field %s is %s"), *What, *Pair.Key, *Pair.Value),
				Value && Value->Equals(Pair.Value, ESearchCase::CaseSensitive));
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestJsonRoundTripEntriesTest,
	"SceneManifest.Json.RoundTrip.Entries", TestFlags)
bool FSceneManifestJsonRoundTripEntriesTest::RunTest(const FString& Parameters)
{
	// Every field the writer writes reads back as it was, in order; a TargetActor entry loses its mesh fields (they are
	// not written for it).
	const TArray<FManifestEntry> Entries = { MeshEntry(), TargetEntry() };
	const FString Json = USceneManifestLibrary::SerializeEntriesToJson(Entries, Metadata());
	TArray<FString> Skipped;
	const TArray<FManifestEntry> Parsed = USceneManifestLibrary::ParseManifestJson(Json, Skipped);
	TestSameTexts(*this, TEXT("no entry skipped"), Skipped, {});
	if (!TestEqual(TEXT("entry count"), Parsed.Num(), 2))
	{
		AddInfo(Json);
		return true;
	}
	TestSameEntry(*this, TEXT("mesh entry"), Parsed[0], Entries[0]);
	FManifestEntry WantTarget = Entries[1];
	WantTarget.MeshPath.Reset();
	WantTarget.MaterialPaths.Reset();
	TestSameEntry(*this, TEXT("target entry"), Parsed[1], WantTarget);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestJsonRoundTripMetadataTest,
	"SceneManifest.Json.RoundTrip.Metadata", TestFlags)
bool FSceneManifestJsonRoundTripMetadataTest::RunTest(const FString& Parameters)
{
	// The "Manifest" object reads back as written, for every system and unit, and says it was there.
	const EManifestCoordinateSystem Systems[] = { EManifestCoordinateSystem::LH_ZUp, EManifestCoordinateSystem::LH_YUp,
		EManifestCoordinateSystem::RH_YUp, EManifestCoordinateSystem::RH_ZUp };
	const EManifestUnits Units[] = { EManifestUnits::Centimeters, EManifestUnits::Millimeters, EManifestUnits::Meters,
		EManifestUnits::Inches, EManifestUnits::Feet };
	for (const EManifestCoordinateSystem System : Systems)
	{
		for (const EManifestUnits Unit : Units)
		{
			const FManifestMetadata Want = Metadata(System, Unit);
			const FString What = USceneManifestLibrary::CoordinateSystemToString(System) + TEXT(" ") + USceneManifestLibrary::UnitsToString(Unit);
			const FManifestMetadata Got = USceneManifestLibrary::ParseManifestMetadata(
				USceneManifestLibrary::SerializeEntriesToJson({ MeshEntry() }, Want));
			TestTrue(What + TEXT(": present"), Got.bWasPresent);
			TestSameText(*this, What + TEXT(": Version"), Got.Version, Want.Version);
			TestTrue(What + TEXT(": CoordinateSystem"), Got.CoordinateSystem == System);
			TestTrue(What + TEXT(": Units"), Got.Units == Unit);
			TestEqual(What + TEXT(": AdditionalScale"), Got.AdditionalScale, Want.AdditionalScale);
			TestEqual(What + TEXT(": Offset"), Got.Offset, Want.Offset);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestJsonRoundingTest,
	"SceneManifest.Json.Numbers.Rounding", TestFlags)
bool FSceneManifestJsonRoundingTest::RunTest(const FString& Parameters)
{
	// Locations and rotations are written to 4 decimals, scales and AdditionalScale to 6, and |x| < 1e-10 as 0.
	FManifestEntry E = MeshEntry();
	E.Location = FVector(1.23456789, -0.00004, 1e-11);
	E.Rotation = FRotator(12.345678, -0.123449, 359.99999);
	E.Scale = FVector(0.1234567, 1.0000004, 2.0);
	FManifestMetadata M = Metadata();
	M.AdditionalScale = 0.1234567f;

	const FString Json = USceneManifestLibrary::SerializeEntriesToJson({ E }, M);
	TArray<FString> Skipped;
	const TArray<FManifestEntry> Parsed = USceneManifestLibrary::ParseManifestJson(Json, Skipped);
	TestSameTexts(*this, TEXT("no entry skipped"), Skipped, {});
	if (!TestEqual(TEXT("entry count"), Parsed.Num(), 1))
	{
		AddInfo(Json);
		return true;
	}
	TestEqual(TEXT("location X, 4 decimals"), Parsed[0].Location.X, 1.2346, 1e-9);
	TestEqual(TEXT("location Y, 4 decimals"), Parsed[0].Location.Y, 0.0, 1e-9);
	TestEqual(TEXT("location Z, below 1e-10"), Parsed[0].Location.Z, 0.0, 1e-9);
	TestEqual(TEXT("pitch"), Parsed[0].Rotation.Pitch, 12.3457, 1e-9);
	TestEqual(TEXT("yaw"), Parsed[0].Rotation.Yaw, -0.1234, 1e-9);
	TestEqual(TEXT("roll"), Parsed[0].Rotation.Roll, 360.0, 1e-9);
	TestEqual(TEXT("scale X, 6 decimals"), Parsed[0].Scale.X, 0.123457, 1e-9);
	TestEqual(TEXT("scale Y, 6 decimals"), Parsed[0].Scale.Y, 1.0, 1e-9);
	TestEqual(TEXT("AdditionalScale, 6 decimals"), USceneManifestLibrary::ParseManifestMetadata(Json).AdditionalScale, 0.123457f, 1e-7f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestJsonParseRulesTest,
	"SceneManifest.Json.Parse.Rules", TestFlags)
bool FSceneManifestJsonParseRulesTest::RunTest(const FString& Parameters)
{
	// Hand-written text the writer never makes, read by the documented rules.
	const FString Json = TEXT(R"JSON({
		"Entries": [
			{ "EntryType": "targetactor", "name": "Lower", "Location": "X=1 Y=2 Z=3" },
			{ "EntryType": "Something", "Name": "Mesh", "MeshPath": "/Engine/BasicShapes/Cube.Cube",
			  "Rotation": { "Pitch": 0, "Yaw": 45, "Roll": 0 }, "Hundred": 1e2, "Half": 0.50, "Flag": true, "Text": "as is" },
			42,
			{ "EntryType": "StaticMesh", "Name": "NoMesh" }
		]
	})JSON");
	AddExpectedMessagePlain(TEXT("SceneManifest: Skipped entry 2 (''): not an object"), ELogVerbosity::Warning);
	AddExpectedMessagePlain(TEXT("SceneManifest: Skipped entry 3 ('NoMesh'): a StaticMesh entry with no MeshPath"), ELogVerbosity::Warning);
	TArray<FString> Messages;
	const TArray<FManifestEntry> Parsed = USceneManifestLibrary::ParseManifestJson(Json, Messages);
	TestSameTexts(*this, TEXT("a line per entry skipped"), Messages,
		{ TEXT("Skipped entry 2 (''): not an object"), TEXT("Skipped entry 3 ('NoMesh'): a StaticMesh entry with no MeshPath") });
	if (!TestEqual(TEXT("a non-object entry and a mesh entry with no MeshPath are dropped"), Parsed.Num(), 2))
	{
		return true;
	}

	const FManifestEntry& Lower = Parsed[0];
	TestTrue(TEXT("EntryType is read ignoring case"), Lower.EntryType == EManifestEntryType::TargetActor);
	TestSameText(*this, TEXT("keys are read ignoring case"), Lower.Name, TEXT("Lower"));
	TestEqual(TEXT("a location in UE's text form"), Lower.Location, FVector(1, 2, 3));
	TestEqual(TEXT("a missing rotation keeps its default"), Lower.Rotation, FRotator::ZeroRotator);
	TestEqual(TEXT("a missing scale keeps its default"), Lower.Scale, FVector::OneVector);
	TestEqual(TEXT("a fixed field in another case is no custom field"), Lower.CustomFields.Num(), 0);

	const FManifestEntry& Mesh = Parsed[1];
	TestTrue(TEXT("an unknown EntryType reads as StaticMesh"), Mesh.EntryType == EManifestEntryType::StaticMesh);
	TestEqual(TEXT("a rotation object"), Mesh.Rotation, FRotator(0, 45, 0));
	const TPair<const TCHAR*, const TCHAR*> Custom[] = {
		{ TEXT("Hundred"), TEXT("100") }, { TEXT("Half"), TEXT("0.5") }, { TEXT("Flag"), TEXT("true") }, { TEXT("Text"), TEXT("as is") } };
	TestEqual(TEXT("custom field count"), Mesh.CustomFields.Num(), 4);
	for (const TPair<const TCHAR*, const TCHAR*>& Pair : Custom)
	{
		const FString* Value = Mesh.CustomFields.Find(Pair.Key);
		TestTrue(FString::Printf(TEXT("custom %s reads '%s' (got '%s')"), Pair.Key, Pair.Value, Value ? **Value : TEXT("<none>")),
			Value && Value->Equals(Pair.Value, ESearchCase::CaseSensitive));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestJsonParseRefusedTest,
	"SceneManifest.Json.Parse.NoEntries", TestFlags)
bool FSceneManifestJsonParseRefusedTest::RunTest(const FString& Parameters)
{
	// Text that does not parse, or has no "Entries" array, gives no entries, and no metadata.
	TArray<FString> Ignored;
	AddExpectedMessagePlain(TEXT("SceneManifest: Failed to parse JSON"), ELogVerbosity::Warning);
	TestEqual(TEXT("not JSON"), USceneManifestLibrary::ParseManifestJson(TEXT("{ not json"), Ignored).Num(), 0);
	AddExpectedMessagePlain(TEXT("JSON does not contain valid 'Entries' array"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);
	TestEqual(TEXT("no Entries"), USceneManifestLibrary::ParseManifestJson(TEXT("{ \"Manifest\": {} }"), Ignored).Num(), 0);
	TestEqual(TEXT("a root array"), USceneManifestLibrary::ParseManifestJson(TEXT("[ {} ]"), Ignored).Num(), 0);
	AddExpectedMessagePlain(TEXT("No coordinate metadata found"), ELogVerbosity::Warning);
	TestFalse(TEXT("no Manifest object"), USceneManifestLibrary::ParseManifestMetadata(TEXT("{ \"Entries\": [] }")).bWasPresent);
	return true;
}
