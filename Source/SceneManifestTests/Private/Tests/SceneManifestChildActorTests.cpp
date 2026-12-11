// SceneManifest.Export.ChildActorsOnce, .ChildOfRefusedParent, .ChildOfTargetParent: a child actor's meshes are
// exported exactly once: through its parent when the parent's mesh pass exports them, else on their own.
#include "Components/ChildActorComponent.h"
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "SceneManifestTestHelpers.h"
#include "UObject/UnrealType.h"

using namespace SceneManifestTests;

namespace
{
	/** A parent showing the cube with a child actor (a static mesh actor showing the cube too). The parent is a plain
	 *  AActor: a child actor of its parent's own class is refused as a cycle. */
	struct FParentWithChild
	{
		AActor* Parent = nullptr;
		UStaticMeshComponent* ParentMesh = nullptr;
		AStaticMeshActor* Child = nullptr;
		UStaticMeshComponent* ChildMesh = nullptr;

		FParentWithChild(UWorld* World, const TCHAR* ParentLabel, const TCHAR* ChildLabel,
			std::initializer_list<const TCHAR*> ParentTags, std::initializer_list<const TCHAR*> ChildTags)
		{
			FActorSpawnParameters P;
			P.Name = FName(ParentLabel);
			Parent = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
			ParentMesh = NewObject<UStaticMeshComponent>(Parent, TEXT("ParentMesh"));
			ParentMesh->SetStaticMesh(CubeMesh());
			Parent->SetRootComponent(ParentMesh);
			Parent->AddInstanceComponent(ParentMesh);
			ParentMesh->RegisterComponent();
			Parent->SetActorLabel(ParentLabel, /*bMarkDirty*/ false);
			for (const TCHAR* Tag : ParentTags) { Parent->Tags.Add(FName(Tag)); }

			UChildActorComponent* ChildComp = NewObject<UChildActorComponent>(Parent, TEXT("ChildSlot"));
			ChildComp->SetChildActorClass(AStaticMeshActor::StaticClass());
			ChildComp->SetupAttachment(Parent->GetRootComponent());
			Parent->AddInstanceComponent(ChildComp);
			ChildComp->RegisterComponent();
			Child = Cast<AStaticMeshActor>(ChildComp->GetChildActor());
			if (Child)
			{
				ChildMesh = Child->GetStaticMeshComponent();
				ChildMesh->SetStaticMesh(CubeMesh());
				Child->SetActorLabel(ChildLabel, /*bMarkDirty*/ false);
				for (const TCHAR* Tag : ChildTags) { Child->Tags.Add(FName(Tag)); }
			}
		}
	};

	/** The StaticMesh entries whose source is Label's actor. */
	int32 MeshEntriesOf(const TArray<FManifestEntry>& Entries, const TCHAR* Label)
	{
		int32 N = 0;
		for (const FManifestEntry& E : Entries)
		{
			N += (E.EntryType == EManifestEntryType::StaticMesh && E.SourceActorName.Equals(Label, ESearchCase::CaseSensitive)) ? 1 : 0;
		}
		return N;
	}

	/** BuildManifestEntries and ExportActorsToManifest (written to a file), both over Actors: the two paths given
	 *  actors. ExportToManifest builds its entries in the same helper, over the editor world's actors. */
	TArray<TPair<FString, FManifestExportResult>> BothPaths(USceneManifestConfig* Config, const TArray<AActor*>& Actors)
	{
		FManifestExportResult Built;
		Built.Entries = USceneManifestLibrary::BuildManifestEntries(Config, Actors);
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SceneManifestTests/Child.json"));
		const FManifestExportResult Exported = USceneManifestLibrary::ExportActorsToManifest(Config, Actors, Path);
		IFileManager::Get().Delete(*Path);
		return { { TEXT("BuildManifestEntries"), Built }, { TEXT("ExportActorsToManifest"), Exported } };
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestChildActorsOnceTest,
	"SceneManifest.Export.ChildActorsOnce", TestFlags)
bool FSceneManifestChildActorsOnceTest::RunTest(const FString& Parameters)
{
	// The whole-level export and CollectStaticMeshComponents read the editor world.
	FEditorWorldScope Scope;
	if (!TestNotNull(TEXT("an editor world"), Scope.World))
	{
		return true;
	}

	// Both tagged so a RequireTags config keeps the rest of the loaded map out.
	const FParentWithChild F(Scope.World, TEXT("SMTest_ChildParent"), TEXT("SMTest_ChildActor"), { TEXT("SMTest_Child") }, { TEXT("SMTest_Child") });
	if (!TestNotNull(TEXT("the child actor was created"), F.Child))
	{
		return true;
	}

	USceneManifestConfig* Config = NewObject<USceneManifestConfig>(GetTransientPackage());
	Config->RequireTags = { FName(TEXT("SMTest_Child")) };
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SceneManifestTests/ChildActorsOnce.json"));
	const FManifestExportResult Result = USceneManifestLibrary::ExportToManifest(Config, /*bSelectedOnly*/ false, Path);
	TestTrue(TEXT("the export wrote its file"), Result.bSuccess);
	IFileManager::Get().Delete(*Path);

	TestEqual(TEXT("the child's mesh: one entry"), MeshEntriesOf(Result.Entries, TEXT("SMTest_ChildActor")), 1);
	TestEqual(TEXT("the parent's own mesh: one entry"), MeshEntriesOf(Result.Entries, TEXT("SMTest_ChildParent")), 1);
	TestEqual(TEXT("two entries in all"), Result.Entries.Num(), 2);

	const TArray<UStaticMeshComponent*> Collected = USceneManifestLibrary::CollectStaticMeshComponents(/*bSelectedOnly*/ false);
	UStaticMeshComponent* ChildMesh = F.ChildMesh;
	UStaticMeshComponent* ParentMesh = F.ParentMesh;
	TestEqual(TEXT("CollectStaticMeshComponents: the child's mesh once"),
		Collected.FilterByPredicate([ChildMesh](const UStaticMeshComponent* C) { return C == ChildMesh; }).Num(), 1);
	TestEqual(TEXT("CollectStaticMeshComponents: the parent's mesh once"),
		Collected.FilterByPredicate([ParentMesh](const UStaticMeshComponent* C) { return C == ParentMesh; }).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestChildOfRefusedParentTest,
	"SceneManifest.Export.ChildOfRefusedParent", TestFlags)
bool FSceneManifestChildOfRefusedParentTest::RunTest(const FString& Parameters)
{
	// The config's filter refuses the parent and passes the child: the parent's pass exports nothing, so the child's
	// mesh is exported on its own, once, and only the parent's own mesh is counted as refused.
	FEditorLevel Level;
	const FParentWithChild F(Level.World, TEXT("SMTest_RefusedParent"), TEXT("SMTest_KeptChild"), { TEXT("SMTest_Refuse") }, {});
	if (!TestNotNull(TEXT("the child actor was created"), F.Child))
	{
		return true;
	}
	USceneManifestConfig* Config = NewObject<USceneManifestConfig>(GetTransientPackage());
	Config->ExcludeTags = { FName(TEXT("SMTest_Refuse")) };
	for (const TPair<FString, FManifestExportResult>& Path : BothPaths(Config, { F.Parent, F.Child }))
	{
		TestEqual(Path.Key + TEXT(": the child's mesh, once"), MeshEntriesOf(Path.Value.Entries, TEXT("SMTest_KeptChild")), 1);
		TestEqual(Path.Key + TEXT(": nothing of the refused parent"), MeshEntriesOf(Path.Value.Entries, TEXT("SMTest_RefusedParent")), 0);
		TestEqual(Path.Key + TEXT(": one entry in all"), Path.Value.Entries.Num(), 1);
	}
	TestEqual(TEXT("ExportActorsToManifest: SkippedCount is the parent's own mesh"), BothPaths(Config, { F.Parent, F.Child })[1].Value.SkippedCount, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestChildOfTargetParentTest,
	"SceneManifest.Export.ChildOfTargetParent", TestFlags)
bool FSceneManifestChildOfTargetParentTest::RunTest(const FString& Parameters)
{
	// The parent is a target actor (tagged): it is one TargetActor entry and has no mesh pass, so the child's mesh is
	// exported on its own, once; the parent's own mesh is not exported.
	FEditorLevel Level;
	const FParentWithChild F(Level.World, TEXT("SMTest_TargetParent"), TEXT("SMTest_MeshChild"), { TEXT("ManifestTarget") }, {});
	if (!TestNotNull(TEXT("the child actor was created"), F.Child))
	{
		return true;
	}
	for (const TPair<FString, FManifestExportResult>& Path : BothPaths(nullptr, { F.Parent, F.Child }))
	{
		const TArray<FManifestEntry>& E = Path.Value.Entries;
		TestEqual(Path.Key + TEXT(": the child's mesh, once"), MeshEntriesOf(E, TEXT("SMTest_MeshChild")), 1);
		TestEqual(Path.Key + TEXT(": no mesh entry of the target parent"), MeshEntriesOf(E, TEXT("SMTest_TargetParent")), 0);
		TestTrue(Path.Key + TEXT(": the parent is a TargetActor entry"), E.Num() > 0 && E[0].EntryType == EManifestEntryType::TargetActor
			&& E[0].Name.Equals(TEXT("SMTest_TargetParent"), ESearchCase::CaseSensitive));
		TestEqual(Path.Key + TEXT(": two entries in all"), E.Num(), 2);
		if (Path.Key == TEXT("ExportActorsToManifest"))
		{
			TestEqual(Path.Key + TEXT(": nothing refused (SkippedCount)"), Path.Value.SkippedCount, 0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestChildWithoutParentLinkTest,
	"SceneManifest.Export.ChildWithoutParentLink", TestFlags)
bool FSceneManifestChildWithoutParentLinkTest::RunTest(const FString& Parameters)
{
	// The parent reaches the child's mesh through its child actor component, but the child's link back
	// (AActor::ParentComponent, so GetParentActor) is null: the parent's pass still exports the mesh, once.
	// The link is cleared through reflection (it is a UPROPERTY with no setter) to make the state.
	FEditorLevel Level;
	const FParentWithChild F(Level.World, TEXT("SMTest_LinkParent"), TEXT("SMTest_UnlinkedChild"), {}, {});
	FWeakObjectProperty* Link = FindFProperty<FWeakObjectProperty>(AActor::StaticClass(), TEXT("ParentComponent"));
	if (!TestNotNull(TEXT("the child actor was created"), F.Child) || !TestNotNull(TEXT("AActor::ParentComponent"), Link))
	{
		return true;
	}
	Link->SetObjectPropertyValue_InContainer(F.Child, nullptr);
	if (!TestNull(TEXT("the child's parent link is null"), F.Child->GetParentActor()))
	{
		return true;
	}
	for (const TPair<FString, FManifestExportResult>& Path : BothPaths(nullptr, { F.Parent }))
	{
		TestEqual(Path.Key + TEXT(": the child's mesh, once"), MeshEntriesOf(Path.Value.Entries, TEXT("SMTest_UnlinkedChild")), 1);
		TestEqual(Path.Key + TEXT(": the parent's mesh, once"), MeshEntriesOf(Path.Value.Entries, TEXT("SMTest_LinkParent")), 1);
	}
	return true;
}
