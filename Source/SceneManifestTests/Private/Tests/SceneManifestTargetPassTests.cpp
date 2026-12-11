// SceneManifest.Export.TargetPassForGivenActors: BuildManifestEntries and ExportActorsToManifest set target actors
// apart as the whole-level export does: an ATargetPoint, or an actor with the target tag, is one TargetActor entry.
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "Engine/TargetPoint.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "SceneManifestTestHelpers.h"

using namespace SceneManifestTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestTargetPassTest,
	"SceneManifest.Export.TargetPassForGivenActors", TestFlags)
bool FSceneManifestTargetPassTest::RunTest(const FString& Parameters)
{
	FEditorLevel Level;
	FActorSpawnParameters P;
	P.Name = FName(TEXT("TP_Spawn"));
	ATargetPoint* Point = Level.World->SpawnActor<ATargetPoint>(ATargetPoint::StaticClass(), FTransform(FVector(10, 20, 30)), P);
	Point->SetActorLabel(TEXT("Spawn"), /*bMarkDirty*/ false);
	AStaticMeshActor* Marker = SpawnCube(Level.World, TEXT("SM_Marker"), TEXT("Marker"), { TEXT("ManifestTarget") });
	AStaticMeshActor* Chair = SpawnCube(Level.World, TEXT("SM_Chair"), TEXT("Chair"));
	const TArray<AActor*> Actors = { Chair, Point, Marker };

	auto Check = [this](const FString& What, const TArray<FManifestEntry>& Entries)
	{
		// Target actors first (the whole-level export's first pass), then the meshes of the others.
		if (!TestEqual(What + TEXT(": three entries"), Entries.Num(), 3))
		{
			for (const FManifestEntry& E : Entries) { AddInfo(E.Name); }
			return;
		}
		TestTrue(What + TEXT(": the target point is a TargetActor entry"), Entries[0].EntryType == EManifestEntryType::TargetActor);
		TestSameText(*this, What + TEXT(": named by its label"), Entries[0].Name, TEXT("Spawn"));
		TestEqual(What + TEXT(": at its location"), Entries[0].Location, FVector(10, 20, 30));
		TestTrue(What + TEXT(": the tagged actor is a TargetActor entry"), Entries[1].EntryType == EManifestEntryType::TargetActor);
		TestSameText(*this, What + TEXT(": named by its label"), Entries[1].Name, TEXT("Marker"));
		TestTrue(What + TEXT(": a TargetActor entry has no mesh"), Entries[1].MeshPath.IsEmpty());
		TestTrue(What + TEXT(": the chair is a StaticMesh entry"), Entries[2].EntryType == EManifestEntryType::StaticMesh);
		TestSameText(*this, What + TEXT(": the chair's name"), Entries[2].Name, TEXT("Chair_StaticMeshComponent0"));
	};
	Check(TEXT("BuildManifestEntries"), USceneManifestLibrary::BuildManifestEntries(nullptr, Actors));

	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SceneManifestTests/TargetPass.json"));
	const FManifestExportResult Result = USceneManifestLibrary::ExportActorsToManifest(nullptr, Actors, Path);
	TestTrue(TEXT("ExportActorsToManifest wrote its file"), Result.bSuccess);
	TestEqual(TEXT("ExportActorsToManifest: ExportedCount"), Result.ExportedCount, 3);
	Check(TEXT("ExportActorsToManifest"), Result.Entries);
	IFileManager::Get().Delete(*Path);

	// A target point alone is no longer "nothing to export".
	const FManifestExportResult Alone = USceneManifestLibrary::ExportActorsToManifest(nullptr, { Point }, Path);
	TestTrue(TEXT("a target point alone is exported"), Alone.bSuccess && Alone.Entries.Num() == 1);
	IFileManager::Get().Delete(*Path);
	return true;
}
