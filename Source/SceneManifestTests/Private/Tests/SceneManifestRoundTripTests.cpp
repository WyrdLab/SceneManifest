// SceneManifest.Import.RoundTripThroughFile: actors exported to a file in each non-native system, then imported
// from it, come back with the transforms they had.
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "SceneManifestTestHelpers.h"

using namespace SceneManifestTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestRoundTripThroughFileTest,
	"SceneManifest.Import.RoundTripThroughFile", TestFlags)
bool FSceneManifestRoundTripThroughFileTest::RunTest(const FString& Parameters)
{
	// Exported from a transient level (ExportActorsToManifest), imported into the editor world (ImportFromManifest,
	// which reads the file's metadata). The file rounds a location to 4 decimals of its unit (metres here: 0.01 cm),
	// an angle to 4 decimals of a degree and a scale to 6 decimals; the tolerances allow that.
	FEditorLevel Level;
	FEditorWorldScope Scope;
	if (!TestNotNull(TEXT("an editor world"), Scope.World))
	{
		return true;
	}
	struct FCase { const TCHAR* Label; FTransform Transform; };
	const FCase Cases[] = {
		{ TEXT("SMTest_TripA"), FTransform(FRotator(30.0, 45.0, 60.0), FVector(120.0, -340.0, 55.0), FVector(1.0, 2.0, 0.5)) },
		{ TEXT("SMTest_TripB"), FTransform(FRotator(-75.0, 170.0, -20.0), FVector(-12.5, 0.0, 999.0), FVector(3.0, 3.0, 3.0)) },
		{ TEXT("SMTest_TripC"), FTransform(FRotator(89.0, -100.0, 135.0), FVector(1.0, 2.0, 3.0), FVector(0.25, 1.0, 4.0)) },
	};
	TArray<AActor*> Actors;
	for (const FCase& C : Cases)
	{
		Actors.Add(SpawnCube(Level.World, C.Label, C.Label, {}, C.Transform));
	}

	const EManifestCoordinateSystem Systems[] = { EManifestCoordinateSystem::LH_YUp, EManifestCoordinateSystem::RH_YUp, EManifestCoordinateSystem::RH_ZUp };
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SceneManifestTests/RoundTrip.json"));
	for (const EManifestCoordinateSystem System : Systems)
	{
		const FString Name = USceneManifestLibrary::CoordinateSystemToString(System);
		USceneManifestConfig* Config = NewObject<USceneManifestConfig>(GetTransientPackage());
		Config->CoordinateSettings.CoordinateSystem = System;
		Config->CoordinateSettings.Units = EManifestUnits::Meters;
		Config->CoordinateSettings.AdditionalScale = 2.0f;
		Config->CoordinateSettings.Offset = FVector(1.0, -2.0, 3.0);
		if (!TestTrue(Name + TEXT(": exported"), USceneManifestLibrary::ExportActorsToManifest(Config, Actors, Path).bSuccess))
		{
			continue;
		}
		const FManifestImportResult Imported = USceneManifestLibrary::ImportFromManifest(nullptr, Path);
		TestEqual(Name + TEXT(": all imported"), Imported.SpawnedCount, (int32)UE_ARRAY_COUNT(Cases));
		for (const FCase& C : Cases)
		{
			const TArray<AActor*> Back = Scope.AddedWithLabel(FString(C.Label) + TEXT("_StaticMeshComponent0"));
			if (!TestEqual(FString::Printf(TEXT("%s %s: one imported actor"), *Name, C.Label), Back.Num(), 1))
			{
				continue;
			}
			const FTransform Got = Back[0]->GetActorTransform();
			TestTrue(FString::Printf(TEXT("%s %s: location %s"), *Name, C.Label, *Got.GetLocation().ToString()),
				Got.GetLocation().Equals(C.Transform.GetLocation(), 0.02));
			const double Angle = RotationAngleDeg(Got.Rotator(), C.Transform.Rotator());
			TestTrue(FString::Printf(TEXT("%s %s: rotation %s, %.3g degrees off"), *Name, C.Label, *Got.Rotator().ToString(), Angle), Angle < 1e-3);
			TestTrue(FString::Printf(TEXT("%s %s: scale %s"), *Name, C.Label, *Got.GetScale3D().ToString()),
				Got.GetScale3D().Equals(C.Transform.GetScale3D(), 1e-5));
			Scope.World->DestroyActor(Back[0]);
		}
	}
	IFileManager::Get().Delete(*Path);
	return true;
}
