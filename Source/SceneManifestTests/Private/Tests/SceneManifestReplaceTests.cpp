// SceneManifest.Import.Replace*: a replace import (bReplaceExisting) deletes the existing actors that have an
// entry's label exactly, of the classes an import spawns, and only once that entry's actor has spawned.
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "Engine/Note.h"
#include "Engine/PointLight.h"
#include "Misc/AutomationTest.h"
#include "SceneManifestTestHelpers.h"

using namespace SceneManifestTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestReplaceExistingTest,
	"SceneManifest.Import.ReplaceExisting", TestFlags)
bool FSceneManifestReplaceExistingTest::RunTest(const FString& Parameters)
{
	FEditorWorldScope Scope;
	if (!TestNotNull(TEXT("an editor world"), Scope.World))
	{
		return true;
	}
	// Existing: two chairs with one label, a marker of the config's custom target class, and a lamp whose entry's mesh
	// no longer loads.
	const TWeakObjectPtr<AActor> OldChairA = SpawnCube(Scope.World, TEXT("SMTest_OldChairA"), TEXT("SMTest_Chair"));
	const TWeakObjectPtr<AActor> OldChairB = SpawnCube(Scope.World, TEXT("SMTest_OldChairB"), TEXT("SMTest_Chair"));
	ANote* Note = Scope.World->SpawnActor<ANote>();
	Note->SetActorLabel(TEXT("SMTest_Marker"), /*bMarkDirty*/ false);
	const TWeakObjectPtr<AActor> OldMarker = Note;
	const TWeakObjectPtr<AActor> OldLamp = SpawnCube(Scope.World, TEXT("SMTest_OldLamp"), TEXT("SMTest_Lamp"));

	USceneManifestConfig* Config = NewObject<USceneManifestConfig>(GetTransientPackage());
	Config->bReplaceExisting = true;
	Config->TargetActorSpawnClass = ANote::StaticClass();

	FManifestEntry Chair;
	Chair.Name = TEXT("SMTest_Chair");
	Chair.MeshPath = CubeMeshPath();
	FManifestEntry Marker;
	Marker.EntryType = EManifestEntryType::TargetActor;
	Marker.Name = TEXT("SMTest_Marker");
	FManifestEntry Lamp;
	Lamp.Name = TEXT("SMTest_Lamp");
	Lamp.MeshPath = TEXT("/Game/SceneManifestTests/DoesNotExist.DoesNotExist");

	// LoadObject may warn that the missing mesh was not found; whether it does is not what is tested.
	AddExpectedMessage(TEXT("DoesNotExist"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1);
	const FManifestImportResult Result = USceneManifestLibrary::SpawnFromEntriesWithCoordinates(
		Config, { Chair, Marker, Lamp }, FManifestCoordinateSettings());
	AddInfo(FString::Join(Result.Messages, TEXT(" | ")));
	TestEqual(TEXT("two spawned"), Result.SpawnedCount, 2);
	TestEqual(TEXT("the lamp skipped"), Result.SkippedCount, 1);

	TestFalse(TEXT("both old chairs are deleted"), OldChairA.IsValid() || OldChairB.IsValid());
	const TArray<AActor*> Chairs = Scope.AddedWithLabel(TEXT("SMTest_Chair"));
	TestEqual(TEXT("one chair left: the new one"), Chairs.Num(), 1);
	TestTrue(TEXT("the new chair is an AStaticMeshActor"), Chairs.Num() == 1 && Chairs[0]->IsA<AStaticMeshActor>());

	TestFalse(TEXT("the old marker (the custom target class) is deleted"), OldMarker.IsValid());
	const TArray<AActor*> Markers = Scope.AddedWithLabel(TEXT("SMTest_Marker"));
	TestEqual(TEXT("one marker left: the new one"), Markers.Num(), 1);
	TestTrue(TEXT("the new marker is of the custom target class"), Markers.Num() == 1 && Markers[0]->IsA<ANote>());

	TestTrue(TEXT("the old lamp is kept: its replacement did not spawn"), OldLamp.IsValid());
	TestEqual(TEXT("one lamp: the old one"), Scope.AddedWithLabel(TEXT("SMTest_Lamp")).Num(), 1);
	return true;
}

namespace
{
	int32 CountMessages(const FManifestImportResult& Result, const FString& Start)
	{
		return Result.Messages.FilterByPredicate([&Start](const FString& M) { return M.StartsWith(Start, ESearchCase::CaseSensitive); }).Num();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestReplaceOnlyImportClassesTest,
	"SceneManifest.Import.ReplaceOnlyImportClasses", TestFlags)
bool FSceneManifestReplaceOnlyImportClassesTest::RunTest(const FString& Parameters)
{
	// Only actors of the classes an import spawns are replaced: AStaticMeshActor, ATargetPoint and the config's
	// TargetActorSpawnClass. A light, or another actor tagged as a target, whose label is an entry's name stays.
	FEditorWorldScope Scope;
	if (!TestNotNull(TEXT("an editor world"), Scope.World))
	{
		return true;
	}
	APointLight* Light = Scope.World->SpawnActor<APointLight>();
	Light->SetActorLabel(TEXT("SMTest_Light"), /*bMarkDirty*/ false);
	const TWeakObjectPtr<AActor> OldLight = Light;
	ANote* Tagged = Scope.World->SpawnActor<ANote>();
	Tagged->SetActorLabel(TEXT("SMTest_Tagged"), /*bMarkDirty*/ false);
	Tagged->Tags.Add(FName(TEXT("ManifestTarget")));
	const TWeakObjectPtr<AActor> OldTagged = Tagged;

	USceneManifestConfig* Config = NewObject<USceneManifestConfig>(GetTransientPackage());
	Config->bReplaceExisting = true;
	FManifestEntry Mesh;
	Mesh.Name = TEXT("SMTest_Light");
	Mesh.MeshPath = CubeMeshPath();
	FManifestEntry Target;
	Target.EntryType = EManifestEntryType::TargetActor;
	Target.Name = TEXT("SMTest_Tagged");
	const FManifestImportResult Result = USceneManifestLibrary::SpawnFromEntriesWithCoordinates(Config, { Mesh, Target }, FManifestCoordinateSettings());
	AddInfo(FString::Join(Result.Messages, TEXT(" | ")));
	TestEqual(TEXT("both spawned"), Result.SpawnedCount, 2);
	TestTrue(TEXT("the light is kept"), OldLight.IsValid());
	TestTrue(TEXT("the tagged note is kept (no TargetActorSpawnClass, so ATargetPoint is the target class)"), OldTagged.IsValid());
	TestEqual(TEXT("nothing deleted"), CountMessages(Result, TEXT("Deleted existing")), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestReplaceLabelCaseTest,
	"SceneManifest.Import.ReplaceMatchesLabelCase", TestFlags)
bool FSceneManifestReplaceLabelCaseTest::RunTest(const FString& Parameters)
{
	// Labels match with case: entry "SMTest_Lamp" (its mesh loads) replaces "SMTest_Lamp" only; entry "SMTest_lamp"
	// (its mesh is missing) keeps "SMTest_lamp". A kept label is said once per entry, however many actors it has.
	FEditorWorldScope Scope;
	if (!TestNotNull(TEXT("an editor world"), Scope.World))
	{
		return true;
	}
	const TWeakObjectPtr<AActor> Upper = SpawnCube(Scope.World, TEXT("SMTest_OldLampUpper"), TEXT("SMTest_Lamp"));
	const TWeakObjectPtr<AActor> Lower = SpawnCube(Scope.World, TEXT("SMTest_OldLampLower"), TEXT("SMTest_lamp"));
	const TWeakObjectPtr<AActor> GoneA = SpawnCube(Scope.World, TEXT("SMTest_OldGoneA"), TEXT("SMTest_Gone"));
	const TWeakObjectPtr<AActor> GoneB = SpawnCube(Scope.World, TEXT("SMTest_OldGoneB"), TEXT("SMTest_Gone"));

	USceneManifestConfig* Config = NewObject<USceneManifestConfig>(GetTransientPackage());
	Config->bReplaceExisting = true;
	FManifestEntry Loads;
	Loads.Name = TEXT("SMTest_Lamp");
	Loads.MeshPath = CubeMeshPath();
	FManifestEntry Missing;
	Missing.Name = TEXT("SMTest_lamp");
	Missing.MeshPath = TEXT("/Game/SceneManifestTests/DoesNotExist.DoesNotExist");
	FManifestEntry AlsoMissing = Missing;
	AlsoMissing.Name = TEXT("SMTest_Gone");

	// LoadObject may warn that the missing mesh was not found; whether it does is not what is tested.
	AddExpectedMessage(TEXT("DoesNotExist"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1);
	const FManifestImportResult Result = USceneManifestLibrary::SpawnFromEntriesWithCoordinates(
		Config, { Loads, Missing, AlsoMissing }, FManifestCoordinateSettings());
	AddInfo(FString::Join(Result.Messages, TEXT(" | ")));
	TestFalse(TEXT("\"SMTest_Lamp\" is replaced"), Upper.IsValid());
	TestTrue(TEXT("\"SMTest_lamp\" is kept: its own entry spawned nothing"), Lower.IsValid());
	TestTrue(TEXT("both \"SMTest_Gone\" are kept"), GoneA.IsValid() && GoneB.IsValid());
	TestEqual(TEXT("one \"Deleted existing: SMTest_Lamp\""), CountMessages(Result, TEXT("Deleted existing: SMTest_Lamp")), 1);
	TestEqual(TEXT("no \"Deleted existing: SMTest_lamp\""), CountMessages(Result, TEXT("Deleted existing: SMTest_lamp")), 0);
	TestEqual(TEXT("one \"Kept existing: SMTest_lamp\""), CountMessages(Result, TEXT("Kept existing: SMTest_lamp")), 1);
	TestEqual(TEXT("one \"Kept existing: SMTest_Gone\" for its two actors"), CountMessages(Result, TEXT("Kept existing: SMTest_Gone")), 1);
	return true;
}
