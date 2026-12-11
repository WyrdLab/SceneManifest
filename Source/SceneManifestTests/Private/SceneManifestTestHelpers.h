// Shared fixtures of the SceneManifest automation tests: a transient level to spawn actors in, the editor world
// the library's whole-level export and its import use, and a static mesh actor with the engine's cube.
#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

namespace SceneManifestTests
{
	/** The flags every SceneManifest test runs with: an editor test, in the engine filter. */
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** The engine's 1 m cube, the mesh every test actor shows. */
	inline UStaticMesh* CubeMesh()
	{
		return LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	}

	/** Its path as the library writes it (UObject::GetPathName). */
	inline const TCHAR* CubeMeshPath() { return TEXT("/Engine/BasicShapes/Cube.Cube"); }

	/** A transient level as the editor holds one (actors have labels; nothing is initialized for play). It is not the
	 *  editor world: the library's whole-level export and its import do not see it (FEditorWorldScope is for those). */
	struct FEditorLevel
	{
		UWorld* World = nullptr;

		FEditorLevel()
		{
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::EditorPreview);
			World = UWorld::CreateWorld(EWorldType::EditorPreview, /*bInformEngineOfWorld*/ false);
			Context.SetCurrentWorld(World);
		}

		~FEditorLevel()
		{
			// The package of a test level is not something to save.
			World->GetPackage()->SetDirtyFlag(false);
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
			CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		}
	};

	/** The editor world (GEditor's editor world context), the one USceneManifestLibrary's whole-level export and its
	 *  import use, held for one test: every actor the test leaves in it is destroyed at the end, and the map's dirty
	 *  flag is put back.
	 *  NOTE: these tests spawn into the map the editor has LOADED (the testbed's startup map, Showcase), not a
	 *  transient one: Export.ChildActorsOnce and every SceneManifest.Import.* test (SaysWhichCoordinates,
	 *  FailureLineFirst, BadMetadataRefused, OldVersionWarns, ReplaceExisting, ReplaceOnlyImportClasses,
	 *  ReplaceMatchesLabelCase, ReplaceOnlyWhatItSpawns, RoundTripThroughFile). The library reads only GEditor's
	 *  editor world (CollectActors, SpawnFromEntriesWithCoordinates, GetCurrentLevelName), so there is no other world
	 *  to give them. This scope destroys what the test added and restores the map PACKAGE's dirty flag, but not the
	 *  per-actor external packages of a one-file-per-actor map, which the spawns and deletions may leave dirty: do not
	 *  save the map after a test run. The proper fix is a world parameter on the import and export entry points, a
	 *  follow-up in the testbed plan (owner, 2026-11-01: the tests stay as they are, with this note). */
	struct FEditorWorldScope
	{
		UWorld* World = nullptr;
		bool bWasDirty = false;
		TSet<AActor*> Before;

		FEditorWorldScope()
		{
			World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
			if (World)
			{
				bWasDirty = World->GetPackage()->IsDirty();
				for (TActorIterator<AActor> It(World); It; ++It)
				{
					Before.Add(*It);
				}
			}
		}

		~FEditorWorldScope()
		{
			if (!World)
			{
				return;
			}
			TArray<AActor*> Added;
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (!Before.Contains(*It))
				{
					Added.Add(*It);
				}
			}
			for (AActor* Actor : Added)
			{
				World->DestroyActor(Actor);
			}
			World->GetPackage()->SetDirtyFlag(bWasDirty);
		}

		/** The actors of the world that the test added and that still exist, with the given label (case-exact). */
		TArray<AActor*> AddedWithLabel(const FString& Label) const
		{
			TArray<AActor*> Out;
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (!Before.Contains(*It) && It->GetActorLabel().Equals(Label, ESearchCase::CaseSensitive))
				{
					Out.Add(*It);
				}
			}
			return Out;
		}
	};

	/** An AStaticMeshActor showing the cube. Name: its object name (exactly, when free). Label: its Outliner label.
	 *  Tags: whole tags, in order. */
	inline AStaticMeshActor* SpawnCube(UWorld* World, const TCHAR* Name, const TCHAR* Label,
		std::initializer_list<const TCHAR*> Tags = {}, const FTransform& Transform = FTransform::Identity)
	{
		FActorSpawnParameters P;
		P.Name = FName(Name);
		P.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
		AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform, P);
		check(A);
		A->GetStaticMeshComponent()->SetStaticMesh(CubeMesh());
		A->SetActorLabel(Label, /*bMarkDirty*/ false);
		for (const TCHAR* Tag : Tags)
		{
			A->Tags.Add(FName(Tag));
		}
		return A;
	}

	/** A text compared WITH case: the automation framework's TestEqual on strings ignores case. */
	inline bool TestSameText(FAutomationTestBase& Test, const FString& What, const FString& Actual, const FString& Expected)
	{
		return Test.TestEqualSensitive(*What, Actual, Expected);
	}

	/** A list of texts compared with case, in order. */
	inline bool TestSameTexts(FAutomationTestBase& Test, const FString& What, const TArray<FString>& Actual, const TArray<FString>& Expected)
	{
		return Test.TestEqualSensitive(*What, FString::Printf(TEXT("%d: [%s]"), Actual.Num(), *FString::Join(Actual, TEXT("|"))),
			FString::Printf(TEXT("%d: [%s]"), Expected.Num(), *FString::Join(Expected, TEXT("|"))));
	}

	/** Whether two rotators are the same rotation (not the same angles): the angle between them, degrees. From the
	 *  difference quaternion's vector part by atan2, which keeps its precision near 0; FQuat::AngularDistance takes an
	 *  acos of a value near 1 and reads ~3e-6 degrees for two identical rotations. */
	inline double RotationAngleDeg(const FRotator& A, const FRotator& B)
	{
		FQuat D = A.Quaternion().Inverse() * B.Quaternion();
		D.Normalize();
		return FMath::RadiansToDegrees(2.0 * FMath::Atan2(FVector(D.X, D.Y, D.Z).Size(), FMath::Abs(D.W)));
	}
}
