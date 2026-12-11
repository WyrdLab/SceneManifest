// SceneManifest.Import.ReplaceOnlyWhatItSpawns: a replace import deletes an existing actor only when the entry with
// its label would spawn an actor of exactly its class: a StaticMesh entry an AStaticMeshActor, a TargetActor entry
// the config's TargetActorSpawnClass (else an ATargetPoint). Subclasses and other kinds are never deleted.
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "Engine/PointLight.h"
#include "Engine/TargetPoint.h"
#include "Misc/AutomationTest.h"
#include "SceneManifestTestActors.h"
#include "SceneManifestTestHelpers.h"

using namespace SceneManifestTests;

namespace
{
	template <typename ActorType>
	TWeakObjectPtr<AActor> SpawnLabelled(UWorld* World, const TCHAR* Label, std::initializer_list<const TCHAR*> Tags = {})
	{
		ActorType* A = World->SpawnActor<ActorType>(ActorType::StaticClass(), FTransform::Identity);
		A->SetActorLabel(Label, /*bMarkDirty*/ false);
		for (const TCHAR* Tag : Tags) { A->Tags.Add(FName(Tag)); }
		return A;
	}

	FManifestEntry Entry(EManifestEntryType Type, const TCHAR* Name)
	{
		FManifestEntry E;
		E.EntryType = Type;
		E.Name = Name;
		E.MeshPath = Type == EManifestEntryType::StaticMesh ? CubeMeshPath() : TEXT("");
		return E;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestReplaceOnlyWhatItSpawnsTest,
	"SceneManifest.Import.ReplaceOnlyWhatItSpawns", TestFlags)
bool FSceneManifestReplaceOnlyWhatItSpawnsTest::RunTest(const FString& Parameters)
{
	FEditorWorldScope Scope;
	if (!TestNotNull(TEXT("an editor world"), Scope.World))
	{
		return true;
	}
	// (a) a mesh actor tagged as a target, beside a TargetActor entry with its label
	const TWeakObjectPtr<AActor> TaggedMesh = SpawnLabelled<AStaticMeshActor>(Scope.World, TEXT("SMTest_Crate"), { TEXT("ManifestTarget") });
	// (b) a hand-placed target point, beside a StaticMesh entry with its label
	const TWeakObjectPtr<AActor> Point = SpawnLabelled<ATargetPoint>(Scope.World, TEXT("SMTest_Door"));
	// (c) a subclass of AStaticMeshActor (a Blueprint of one), beside a StaticMesh entry with its label
	const TWeakObjectPtr<AActor> Subclass = SpawnLabelled<ASceneManifestTestMeshSubclass>(Scope.World, TEXT("SMTest_Shelf"));
	// (e) the exact classes, which are replaced
	const TWeakObjectPtr<AActor> ExactMesh = SpawnLabelled<AStaticMeshActor>(Scope.World, TEXT("SMTest_Table"));
	const TWeakObjectPtr<AActor> ExactPoint = SpawnLabelled<ATargetPoint>(Scope.World, TEXT("SMTest_Spawn"));

	USceneManifestConfig* Config = NewObject<USceneManifestConfig>(GetTransientPackage());
	Config->bReplaceExisting = true;
	FManifestImportResult Result = USceneManifestLibrary::SpawnFromEntriesWithCoordinates(Config, {
		Entry(EManifestEntryType::TargetActor, TEXT("SMTest_Crate")), Entry(EManifestEntryType::StaticMesh, TEXT("SMTest_Door")),
		Entry(EManifestEntryType::StaticMesh, TEXT("SMTest_Shelf")), Entry(EManifestEntryType::StaticMesh, TEXT("SMTest_Table")),
		Entry(EManifestEntryType::TargetActor, TEXT("SMTest_Spawn")) }, FManifestCoordinateSettings());
	AddInfo(FString::Join(Result.Messages, TEXT(" | ")));
	TestEqual(TEXT("all five spawned"), Result.SpawnedCount, 5);
	TestTrue(TEXT("(a) a TargetActor entry keeps a mesh actor tagged ManifestTarget"), TaggedMesh.IsValid());
	TestTrue(TEXT("(b) a StaticMesh entry keeps a target point"), Point.IsValid());
	TestTrue(TEXT("(c) a StaticMesh entry keeps a subclass of AStaticMeshActor"), Subclass.IsValid());
	TestFalse(TEXT("(e) a StaticMesh entry replaces an AStaticMeshActor"), ExactMesh.IsValid());
	TestFalse(TEXT("(e) a TargetActor entry replaces an ATargetPoint (no TargetActorSpawnClass)"), ExactPoint.IsValid());

	// (d) TargetActorSpawnClass AActor: only a bare AActor is that class, so a light keeps its label
	const TWeakObjectPtr<AActor> Light = SpawnLabelled<APointLight>(Scope.World, TEXT("SMTest_Lamp"));
	const TWeakObjectPtr<AActor> Bare = SpawnLabelled<AActor>(Scope.World, TEXT("SMTest_Bare"));
	Config->TargetActorSpawnClass = AActor::StaticClass();
	Result = USceneManifestLibrary::SpawnFromEntriesWithCoordinates(Config, {
		Entry(EManifestEntryType::TargetActor, TEXT("SMTest_Lamp")), Entry(EManifestEntryType::TargetActor, TEXT("SMTest_Bare")) },
		FManifestCoordinateSettings());
	AddInfo(FString::Join(Result.Messages, TEXT(" | ")));
	TestTrue(TEXT("(d) TargetActorSpawnClass AActor keeps a point light"), Light.IsValid());
	TestFalse(TEXT("(e) TargetActorSpawnClass AActor replaces a bare AActor"), Bare.IsValid());
	return true;
}
