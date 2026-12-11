// SceneManifest.Coordinates.Axes.* and .Rotation.DefiningProperty / .GimbalLock: every target frame's rotation is
// UE's rotation seen through that frame's axis remap, RH_YUp's remap is glTF's, and the format's Version says so.
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "HAL/FileManager.h"
#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "SceneManifestTestHelpers.h"

using namespace SceneManifestTests;

namespace
{
	const EManifestCoordinateSystem AllSystems[] = {
		EManifestCoordinateSystem::LH_ZUp, EManifestCoordinateSystem::LH_YUp,
		EManifestCoordinateSystem::RH_YUp, EManifestCoordinateSystem::RH_ZUp };

	FString Name(EManifestCoordinateSystem System) { return USceneManifestLibrary::CoordinateSystemToString(System); }

	/** cm, no extra scale, no offset: ConvertLocationToTarget is then the axis remap alone, a linear map. */
	FManifestCoordinateSettings Axes(EManifestCoordinateSystem System)
	{
		FManifestCoordinateSettings S;
		S.CoordinateSystem = System;
		return S;
	}

	FVector RandomUnit(FRandomStream& Rng) { return Rng.GetUnitVector(); }

	FRotator RandomRotator(FRandomStream& Rng)
	{
		return FRotator(Rng.FRandRange(-180.0, 180.0), Rng.FRandRange(-180.0, 180.0), Rng.FRandRange(-180.0, 180.0));
	}

	/** The defining property, both ways, for one UE rotation and one target rotation over Directions directions:
	 *  remap(R_ue v) = R_target remap(v), with R_target = ConvertRotationToTarget(R_ue), and the same with
	 *  R_ue = ConvertRotationToUE(R_target). Returns the largest miss (unit vectors, so a length). */
	double WorstMiss(const FManifestCoordinateSettings& S, const FRotator& UE, const FRotator& Target, FRandomStream& Rng, int32 Directions)
	{
		const FRotator ToTarget = S.ConvertRotationToTarget(UE);
		const FRotator ToUE = S.ConvertRotationToUE(Target);
		double Worst = 0.0;
		for (int32 i = 0; i < Directions; ++i)
		{
			const FVector V = RandomUnit(Rng);
			Worst = FMath::Max(Worst, (S.ConvertLocationToTarget(UE.RotateVector(V)) - ToTarget.RotateVector(S.ConvertLocationToTarget(V))).Size());
			Worst = FMath::Max(Worst, (S.ConvertLocationToTarget(ToUE.RotateVector(V)) - Target.RotateVector(S.ConvertLocationToTarget(V))).Size());
		}
		return Worst;
	}

	/** Its tolerance, a length on unit vectors. NOTE: not double precision: UE builds a rotator's matrix
	 *  (FRotationTranslationMatrix, which RotateVector and the conversion both use) with a FLOAT degrees-to-radians
	 *  factor, GlobalVectorConstants::DEG_TO_RAD (RotationTranslationMatrix.h:50, UnrealMathVectorConstants.h.inl:93,
	 *  UE 5.8), so its angles are good to about 1e-8 relative. Measured worst miss 3.4e-8; the old rules missed by 2. */
	constexpr double Tolerance = 1e-6;

	/** The round-trip tolerance, degrees (measured worst 3.1e-6, from the same float factor). */
	constexpr double TripToleranceDeg = 1e-5;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestRHYUpIsGltfTest,
	"SceneManifest.Coordinates.Axes.RHYUpIsGltf", TestFlags)
bool FSceneManifestRHYUpIsGltfTest::RunTest(const FString& Parameters)
{
	// RH_YUp is glTF's frame: UE (X, Y, Z) -> (X, Z, Y), as UE's own glTF exporter converts (GLTFCoreUtilities.cpp).
	const FManifestCoordinateSettings S = Axes(EManifestCoordinateSystem::RH_YUp);
	TestEqual(TEXT("to target"), S.ConvertLocationToTarget(FVector(1, 2, 3)), FVector(1, 3, 2));
	TestEqual(TEXT("back to UE"), S.ConvertLocationToUE(FVector(1, 3, 2)), FVector(1, 2, 3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestHandednessTest,
	"SceneManifest.Coordinates.Axes.Handedness", TestFlags)
bool FSceneManifestHandednessTest::RunTest(const FString& Parameters)
{
	// Each remap is a signed permutation of the axes whose determinant is the handedness change: +1 to a
	// left-handed frame (UE's own handedness), -1 to a right-handed one.
	for (const EManifestCoordinateSystem System : AllSystems)
	{
		const FManifestCoordinateSettings S = Axes(System);
		const FVector X = S.ConvertLocationToTarget(FVector::XAxisVector);
		const FVector Y = S.ConvertLocationToTarget(FVector::YAxisVector);
		const FVector Z = S.ConvertLocationToTarget(FVector::ZAxisVector);
		const double Det = FVector::DotProduct(X, FVector::CrossProduct(Y, Z));
		const bool bRightHanded = System == EManifestCoordinateSystem::RH_YUp || System == EManifestCoordinateSystem::RH_ZUp;
		TestEqual(FString::Printf(TEXT("%s: determinant"), *Name(System)), Det, bRightHanded ? -1.0 : 1.0, 1e-12);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestScaleFollowsRemapTest,
	"SceneManifest.Coordinates.Axes.ScaleFollowsRemap", TestFlags)
bool FSceneManifestScaleFollowsRemapTest::RunTest(const FString& Parameters)
{
	// A scale goes to the axis its UE axis goes to, never changing sign: the absolute values of the remap.
	const FVector S3(2, 3, 5);
	for (const EManifestCoordinateSystem System : AllSystems)
	{
		const FManifestCoordinateSettings S = Axes(System);
		const FVector Want = S.ConvertLocationToTarget(FVector(S3.X, 0, 0)).GetAbs() + S.ConvertLocationToTarget(FVector(0, S3.Y, 0)).GetAbs()
			+ S.ConvertLocationToTarget(FVector(0, 0, S3.Z)).GetAbs();
		TestEqual(FString::Printf(TEXT("%s: scale"), *Name(System)), S.ConvertScaleToTarget(S3), Want);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestRotationDefiningPropertyTest,
	"SceneManifest.Coordinates.Rotation.DefiningProperty", TestFlags)
bool FSceneManifestRotationDefiningPropertyTest::RunTest(const FString& Parameters)
{
	// For every system, over 3,000 random rotations (both ways) and 4 random directions each: converting a rotated
	// direction equals rotating the converted direction.
	FRandomStream Rng(8808);
	for (const EManifestCoordinateSystem System : AllSystems)
	{
		const FManifestCoordinateSettings S = Axes(System);
		double Worst = 0.0;
		FRotator WorstAt;
		for (int32 i = 0; i < 3000; ++i)
		{
			const FRotator UE = RandomRotator(Rng);
			const double Miss = WorstMiss(S, UE, RandomRotator(Rng), Rng, 4);
			if (Miss > Worst) { Worst = Miss; WorstAt = UE; }
		}
		TestTrue(FString::Printf(TEXT("%s: worst miss %.3g (at %s), tolerance %.0e"), *Name(System), Worst, *WorstAt.ToString(), Tolerance),
			Worst <= Tolerance);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestRotationGimbalLockTest,
	"SceneManifest.Coordinates.Rotation.GimbalLock", TestFlags)
bool FSceneManifestRotationGimbalLockTest::RunTest(const FString& Parameters)
{
	// Pitch at exactly +-90 (yaw and roll then turn about one axis): the defining property and both round trips hold.
	FRandomStream Rng(9090);
	const double Pitches[] = { 90.0, -90.0 };
	const double Angles[] = { -180.0, -135.0, -30.0, 0.0, 45.0, 90.0, 170.0 };
	for (const EManifestCoordinateSystem System : AllSystems)
	{
		const FManifestCoordinateSettings S = Axes(System);
		double Worst = 0.0;
		double WorstTrip = 0.0;
		for (const double Pitch : Pitches)
		{
			for (const double Yaw : Angles)
			{
				for (const double Roll : Angles)
				{
					const FRotator R(Pitch, Yaw, Roll);
					Worst = FMath::Max(Worst, WorstMiss(S, R, R, Rng, 8));
					WorstTrip = FMath::Max(WorstTrip, FMath::Max(RotationAngleDeg(S.ConvertRotationToUE(S.ConvertRotationToTarget(R)), R),
						RotationAngleDeg(S.ConvertRotationToTarget(S.ConvertRotationToUE(R)), R)));
				}
			}
		}
		TestTrue(FString::Printf(TEXT("%s: worst miss %.3g, tolerance %.0e"), *Name(System), Worst, Tolerance), Worst <= Tolerance);
		TestTrue(FString::Printf(TEXT("%s: worst round trip %.3g degrees, tolerance %.0e"), *Name(System), WorstTrip, TripToleranceDeg),
			WorstTrip <= TripToleranceDeg);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestDisplayNamesTest,
	"SceneManifest.Coordinates.Axes.DisplayNames", TestFlags)
bool FSceneManifestDisplayNamesTest::RunTest(const FString& Parameters)
{
	// Blender is Z-up, so it is not named beside RH_YUp; glTF is.
	const UEnum* Enum = StaticEnum<EManifestCoordinateSystem>();
	TestSameText(*this, TEXT("RH_YUp"), Enum->GetDisplayNameTextByValue((int64)EManifestCoordinateSystem::RH_YUp).ToString(),
		TEXT("Right-Hand Y-Up (glTF/Maya)"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestVersionTest,
	"SceneManifest.Json.Version", TestFlags)
bool FSceneManifestVersionTest::RunTest(const FString& Parameters)
{
	// Version 2.0: rotations (and RH_YUp locations) follow the derived rules; a 1.0 file used the old ones.
	TestSameText(*this, TEXT("the default"), FManifestMetadata().Version, TEXT("2.0"));
	FEditorLevel Level;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SceneManifestTests/Version.json"));
	const FManifestExportResult Result = USceneManifestLibrary::ExportActorsToManifest(
		nullptr, { SpawnCube(Level.World, TEXT("SM_Version"), TEXT("Version")) }, Path);
	FString Text;
	if (TestTrue(TEXT("written"), Result.bSuccess && FFileHelper::LoadFileToString(Text, *Path)))
	{
		TestSameText(*this, TEXT("written by an export"), USceneManifestLibrary::ParseManifestMetadata(Text).Version, TEXT("2.0"));
	}
	IFileManager::Get().Delete(*Path);
	return true;
}
