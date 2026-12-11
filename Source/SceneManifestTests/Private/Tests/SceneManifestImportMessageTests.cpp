// SceneManifest.Import.SaysWhichCoordinates: ImportFromManifest's result says which coordinate settings it read
// the file in: the config's (forced), the file's metadata, or UE's own when the file has none.
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "Engine/TargetPoint.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "SceneManifestTestHelpers.h"

using namespace SceneManifestTests;

namespace
{
	/** Import Text from a file in the editor world; the actors it spawns are destroyed with Scope. */
	FManifestImportResult ImportText(USceneManifestConfig* Config, const FString& Text)
	{
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SceneManifestTests/Import.json"));
		FFileHelper::SaveStringToFile(Text, *Path);
		const FManifestImportResult Result = USceneManifestLibrary::ImportFromManifest(Config, Path);
		IFileManager::Get().Delete(*Path);
		return Result;
	}

	bool HasMessage(const FManifestImportResult& Result, const TCHAR* Start)
	{
		return Result.Messages.ContainsByPredicate([Start](const FString& M) { return M.StartsWith(Start, ESearchCase::CaseSensitive); });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestImportCoordinatesMessageTest,
	"SceneManifest.Import.SaysWhichCoordinates", TestFlags)
bool FSceneManifestImportCoordinatesMessageTest::RunTest(const FString& Parameters)
{
	FEditorWorldScope Scope;
	if (!TestNotNull(TEXT("an editor world"), Scope.World))
	{
		return true;
	}
	const FString Entries = TEXT(R"JSON("Entries": [ { "EntryType": "TargetActor", "Name": "SMTest_ImportPoint" } ])JSON");
	const FString WithMetadata = TEXT("{ \"Manifest\": { \"CoordinateSystem\": \"RH_ZUp\", \"Units\": \"Meters\", \"AdditionalScale\": 2 }, ")
		+ Entries + TEXT(" }");

	FManifestImportResult Result = ImportText(nullptr, WithMetadata);
	TestTrue(TEXT("the file's metadata: imported"), Result.bSuccess);
	TestTrue(TEXT("the file's metadata: said"), HasMessage(Result, TEXT("Using JSON metadata: RH_ZUp, Meters, scale 2.00")));
	TestTrue(TEXT("the spawn summary is kept too"), HasMessage(Result, TEXT("Spawned 1 actors, skipped 0")));

	USceneManifestConfig* Config = NewObject<USceneManifestConfig>(GetTransientPackage());
	Config->bForceCoordinateSettings = true;
	Result = ImportText(Config, WithMetadata);
	TestTrue(TEXT("forced: said"), HasMessage(Result, TEXT("Using config coordinate settings (forced override)")));

	AddExpectedMessagePlain(TEXT("No coordinate metadata found"), ELogVerbosity::Warning);
	Result = ImportText(nullptr, TEXT("{ ") + Entries + TEXT(" }"));
	TestTrue(TEXT("no metadata: imported"), Result.bSuccess);
	TestTrue(TEXT("no metadata: said"), HasMessage(Result, TEXT("No coordinate metadata in the file: using UE's own (LH_ZUp, Centimeters)")));
	if (!HasMessage(Result, TEXT("Using")) && !HasMessage(Result, TEXT("No coordinate")))
	{
		AddInfo(FString::Join(Result.Messages, TEXT(" | ")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestImportFailureLineFirstTest,
	"SceneManifest.Import.FailureLineFirst", TestFlags)
bool FSceneManifestImportFailureLineFirstTest::RunTest(const FString& Parameters)
{
	// When nothing spawns, Messages[0] is the spawn's own reason: the line the dialog's failure notification shows
	// (SSceneManifestDialog shows Messages[0]); the coordinates line is in the result too, after it.
	FEditorWorldScope Scope;
	if (!TestNotNull(TEXT("an editor world"), Scope.World))
	{
		return true;
	}
	AddExpectedMessage(TEXT("DoesNotExist"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1);
	const FManifestImportResult Result = ImportText(nullptr, TEXT(R"JSON({ "Manifest": { "CoordinateSystem": "LH_ZUp", "Units": "Centimeters" },
		"Entries": [ { "EntryType": "StaticMesh", "Name": "SMTest_NoMesh", "MeshPath": "/Game/SceneManifestTests/DoesNotExist.DoesNotExist" } ] })JSON"));
	TestFalse(TEXT("nothing spawned"), Result.bSuccess);
	const FString First = Result.Messages.Num() > 0 ? Result.Messages[0] : FString();
	TestTrue(FString::Printf(TEXT("Messages[0] is the reason (got '%s')"), *First),
		First.StartsWith(TEXT("Skipped 'SMTest_NoMesh' - could not load mesh"), ESearchCase::CaseSensitive));
	TestTrue(TEXT("the coordinates line is still there"), HasMessage(Result, TEXT("Using JSON metadata: LH_ZUp, Centimeters")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestImportBadMetadataTest,
	"SceneManifest.Import.BadMetadataRefused", TestFlags)
bool FSceneManifestImportBadMetadataTest::RunTest(const FString& Parameters)
{
	// A metadata number that is null, not finite (a bare nan, which the engine's reader takes), or missing from a
	// present Offset refuses the import: nothing spawns at a NaN. Fields left out entirely keep their defaults.
	FEditorWorldScope Scope;
	if (!TestNotNull(TEXT("an editor world"), Scope.World))
	{
		return true;
	}
	const FString Entries = TEXT(R"JSON("Entries": [ { "EntryType": "TargetActor", "Name": "SMTest_MetaPoint" } ])JSON");
	const TCHAR* Bad[] = {
		TEXT(R"JSON("AdditionalScale": null)JSON"),
		TEXT(R"JSON("AdditionalScale": nan)JSON"),
		TEXT(R"JSON("Offset": { "X": 0, "Y": nan, "Z": 0 })JSON"),
		TEXT(R"JSON("Offset": { "X": 0, "Y": 0 })JSON"),
		TEXT(R"JSON("AdditionalScale": "2")JSON"),
		TEXT(R"JSON("AdditionalScale": 1e39)JSON"),
		TEXT(R"JSON("Offset": [ 0, 0, 0 ])JSON") };
	AddExpectedMessagePlain(TEXT("SceneManifest: refused metadata"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains,
		(int32)UE_ARRAY_COUNT(Bad) + 1);
	for (const TCHAR* Field : Bad)
	{
		const FManifestImportResult Result = ImportText(nullptr,
			FString::Printf(TEXT("{ \"Manifest\": { \"CoordinateSystem\": \"LH_ZUp\", %s }, %s }"), Field, *Entries));
		const FString First = Result.Messages.Num() > 0 ? Result.Messages[0] : FString();
		TestFalse(FString::Printf(TEXT("%s: refused"), Field), Result.bSuccess);
		TestTrue(FString::Printf(TEXT("%s: says why (got '%s')"), Field, *First), First.StartsWith(TEXT("Refused: the manifest's metadata"), ESearchCase::CaseSensitive));
		TestEqual(FString::Printf(TEXT("%s: nothing spawned"), Field), Scope.AddedWithLabel(TEXT("SMTest_MetaPoint")).Num(), 0);
	}
	// A config that forces its own coordinates does not use the file's metadata, and the file is refused all the same
	USceneManifestConfig* Forced = NewObject<USceneManifestConfig>(GetTransientPackage());
	Forced->bForceCoordinateSettings = true;
	const FManifestImportResult ForcedResult = ImportText(Forced, TEXT("{ \"Manifest\": { \"AdditionalScale\": null }, ") + Entries + TEXT(" }"));
	TestFalse(TEXT("forced coordinates: refused all the same"), ForcedResult.bSuccess);
	TestEqual(TEXT("forced coordinates: nothing spawned"), Scope.AddedWithLabel(TEXT("SMTest_MetaPoint")).Num(), 0);

	const FManifestImportResult Plain = ImportText(nullptr, TEXT("{ \"Manifest\": { \"CoordinateSystem\": \"LH_ZUp\" }, ") + Entries + TEXT(" }"));
	TestTrue(TEXT("no AdditionalScale and no Offset: imported, at their defaults"), Plain.bSuccess);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestImportOldVersionTest,
	"SceneManifest.Import.OldVersionWarns", TestFlags)
bool FSceneManifestImportOldVersionTest::RunTest(const FString& Parameters)
{
	// A file written by SceneManifest 1.0 imports as before, with one line (and a Warning) saying its transforms are
	// read by the 2.0 rules; never as Messages[0] of a failed import. No Version, or 2.0: no line.
	FEditorWorldScope Scope;
	if (!TestNotNull(TEXT("an editor world"), Scope.World))
	{
		return true;
	}
	const TCHAR* Line = TEXT("Written by SceneManifest 1.0:");
	const FString Point = TEXT(R"JSON("Entries": [ { "EntryType": "TargetActor", "Name": "SMTest_VersionPoint" } ])JSON");
	AddExpectedMessagePlain(TEXT("SceneManifest: Written by SceneManifest 1.0:"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);

	FManifestImportResult Result = ImportText(nullptr, TEXT("{ \"Manifest\": { \"Version\": \"1.0\" }, ") + Point + TEXT(" }"));
	TestTrue(TEXT("1.0: imported"), Result.bSuccess);
	TestEqual(TEXT("1.0: one line"), Result.Messages.FilterByPredicate([Line](const FString& M) { return M.StartsWith(Line, ESearchCase::CaseSensitive); }).Num(), 1);

	AddExpectedMessage(TEXT("DoesNotExist"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1);
	Result = ImportText(nullptr, TEXT(R"JSON({ "Manifest": { "Version": "1.0" }, "Entries": [ { "EntryType": "StaticMesh",
		"Name": "SMTest_VersionMesh", "MeshPath": "/Game/SceneManifestTests/DoesNotExist.DoesNotExist" } ] })JSON"));
	TestFalse(TEXT("1.0, nothing spawned: failed"), Result.bSuccess);
	TestTrue(TEXT("1.0, failed: Messages[0] is the reason"), Result.Messages.Num() > 0
		&& Result.Messages[0].StartsWith(TEXT("Skipped 'SMTest_VersionMesh'"), ESearchCase::CaseSensitive));
	TestTrue(TEXT("1.0, failed: the line is there too"), HasMessage(Result, Line));

	Result = ImportText(nullptr, TEXT("{ \"Manifest\": { \"CoordinateSystem\": \"LH_ZUp\" }, ") + Point + TEXT(" }"));
	TestFalse(TEXT("no Version: no line"), HasMessage(Result, TEXT("Written by SceneManifest")));
	Result = ImportText(nullptr, TEXT("{ \"Manifest\": { \"Version\": \"2.0\" }, ") + Point + TEXT(" }"));
	TestFalse(TEXT("2.0: no line"), HasMessage(Result, TEXT("Written by SceneManifest")));
	return true;
}
