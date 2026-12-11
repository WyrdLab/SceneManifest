// SceneManifest.Coordinates.*: FManifestCoordinateSettings' conversions and the library's Blueprint wrappers.
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"
#include "SceneManifestTestHelpers.h"

using namespace SceneManifestTests;

namespace
{
	const EManifestCoordinateSystem AllSystems[] = {
		EManifestCoordinateSystem::LH_ZUp, EManifestCoordinateSystem::LH_YUp,
		EManifestCoordinateSystem::RH_YUp, EManifestCoordinateSystem::RH_ZUp };

	const EManifestUnits AllUnits[] = {
		EManifestUnits::Centimeters, EManifestUnits::Millimeters, EManifestUnits::Meters,
		EManifestUnits::Inches, EManifestUnits::Feet };

	FManifestCoordinateSettings Settings(EManifestCoordinateSystem System, EManifestUnits Units = EManifestUnits::Centimeters,
		float AdditionalScale = 1.0f, const FVector& Offset = FVector::ZeroVector)
	{
		FManifestCoordinateSettings S;
		S.CoordinateSystem = System;
		S.Units = Units;
		S.AdditionalScale = AdditionalScale;
		S.Offset = Offset;
		return S;
	}

	FString Name(EManifestCoordinateSystem System) { return USceneManifestLibrary::CoordinateSystemToString(System); }
	FString Name(EManifestUnits Units) { return USceneManifestLibrary::UnitsToString(Units); }

	FRotator RandomRotator(FRandomStream& Rng)
	{
		return FRotator(Rng.FRandRange(-180.0, 180.0), Rng.FRandRange(-180.0, 180.0), Rng.FRandRange(-180.0, 180.0));
	}

	FVector RandomVector(FRandomStream& Rng, double Extent)
	{
		return FVector(Rng.FRandRange(-Extent, Extent), Rng.FRandRange(-Extent, Extent), Rng.FRandRange(-Extent, Extent));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestLocationKnownRemapsTest,
	"SceneManifest.Coordinates.Location.KnownRemaps", TestFlags)
bool FSceneManifestLocationKnownRemapsTest::RunTest(const FString& Parameters)
{
	// cm, no extra scale, no offset: the axis remap alone.
	const FVector V(1, 2, 3);
	struct FCase { EManifestCoordinateSystem System; FVector Target; };
	const FCase Cases[] = {
		{ EManifestCoordinateSystem::LH_ZUp, FVector(1, 2, 3) },
		{ EManifestCoordinateSystem::LH_YUp, FVector(1, 3, -2) },
		{ EManifestCoordinateSystem::RH_YUp, FVector(1, 3, 2) },
		{ EManifestCoordinateSystem::RH_ZUp, FVector(1, -2, 3) },
	};
	for (const FCase& C : Cases)
	{
		const FManifestCoordinateSettings S = Settings(C.System);
		TestEqual(FString::Printf(TEXT("%s: to target"), *Name(C.System)), S.ConvertLocationToTarget(V), C.Target);
		TestEqual(FString::Printf(TEXT("%s: back to UE"), *Name(C.System)), S.ConvertLocationToUE(C.Target), V);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestLocationUnitsTest,
	"SceneManifest.Coordinates.Location.Units", TestFlags)
bool FSceneManifestLocationUnitsTest::RunTest(const FString& Parameters)
{
	// cm in UE to each unit: mm x10, m x0.01, in x0.393701, ft x0.0328084 (the factors are floats).
	const FVector V(100, 200, -300);
	struct FCase { EManifestUnits Units; double Factor; };
	const FCase Cases[] = {
		{ EManifestUnits::Centimeters, 1.0 },
		{ EManifestUnits::Millimeters, 10.0 },
		{ EManifestUnits::Meters, 0.01 },
		{ EManifestUnits::Inches, 0.393701 },
		{ EManifestUnits::Feet, 0.0328084 },
	};
	for (const FCase& C : Cases)
	{
		const FManifestCoordinateSettings S = Settings(EManifestCoordinateSystem::LH_ZUp, C.Units);
		const FVector Target = S.ConvertLocationToTarget(V);
		TestTrue(FString::Printf(TEXT("%s: %s is %s"), *Name(C.Units), *Target.ToString(), *(V * C.Factor).ToString()),
			Target.Equals(V * C.Factor, 1e-4));
		TestTrue(FString::Printf(TEXT("%s: back to cm"), *Name(C.Units)), S.ConvertLocationToUE(Target).Equals(V, 1e-4));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestLocationScaleOffsetTest,
	"SceneManifest.Coordinates.Location.ScaleAndOffset", TestFlags)
bool FSceneManifestLocationScaleOffsetTest::RunTest(const FString& Parameters)
{
	// In order: cm to m, the LH_YUp remap (X, Z, -Y), AdditionalScale, then Offset (in the target frame).
	const FManifestCoordinateSettings S = Settings(EManifestCoordinateSystem::LH_YUp, EManifestUnits::Meters, 2.0f, FVector(10, 20, 30));
	const FVector V(100, 200, 300);
	const FVector Target = S.ConvertLocationToTarget(V);
	TestTrue(FString::Printf(TEXT("to target: %s"), *Target.ToString()), Target.Equals(FVector(12, 26, 26), 1e-5));
	TestTrue(TEXT("back to UE"), S.ConvertLocationToUE(Target).Equals(V, 1e-4));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestLocationRoundTripTest,
	"SceneManifest.Coordinates.Location.RoundTrip", TestFlags)
bool FSceneManifestLocationRoundTripTest::RunTest(const FString& Parameters)
{
	// Every system and unit, with an extra scale and an offset: ToUE undoes ToTarget, and ToTarget undoes ToUE.
	FRandomStream Rng(4401);
	for (const EManifestCoordinateSystem System : AllSystems)
	{
		for (const EManifestUnits Units : AllUnits)
		{
			const FManifestCoordinateSettings S = Settings(System, Units, 1.5f, FVector(3, -4, 5));
			for (int32 i = 0; i < 50; ++i)
			{
				const FVector V = RandomVector(Rng, 10000.0);
				const FVector Back = S.ConvertLocationToUE(S.ConvertLocationToTarget(V));
				const FVector T = RandomVector(Rng, 100.0);
				const FVector TBack = S.ConvertLocationToTarget(S.ConvertLocationToUE(T));
				if (!Back.Equals(V, 1e-6 * 10000.0) || !TBack.Equals(T, 1e-6 * 100.0))
				{
					AddError(FString::Printf(TEXT("%s %s: %s -> %s; %s -> %s"), *Name(System), *Name(Units),
						*V.ToString(), *Back.ToString(), *T.ToString(), *TBack.ToString()));
					break;
				}
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestRotationRoundTripTest,
	"SceneManifest.Coordinates.Rotation.RoundTrip", TestFlags)
bool FSceneManifestRotationRoundTripTest::RunTest(const FString& Parameters)
{
	// Every system: ToUE(ToTarget(r)) is the rotation r, and ToTarget(ToUE(r)) too; compared as rotations, not angles,
	// since one rotation has more than one set of Euler angles. Units, AdditionalScale and Offset do not apply.
	FRandomStream Rng(4402);
	for (const EManifestCoordinateSystem System : AllSystems)
	{
		const FManifestCoordinateSettings S = Settings(System, EManifestUnits::Meters, 3.0f, FVector(1, 2, 3));
		for (int32 i = 0; i < 500; ++i)
		{
			const FRotator R = RandomRotator(Rng);
			const double There = RotationAngleDeg(S.ConvertRotationToUE(S.ConvertRotationToTarget(R)), R);
			const double Back = RotationAngleDeg(S.ConvertRotationToTarget(S.ConvertRotationToUE(R)), R);
			if (There > 1e-4 || Back > 1e-4)
			{
				AddError(FString::Printf(TEXT("%s: %s comes back %.3g and %.3g degrees off"), *Name(System), *R.ToString(), There, Back));
				break;
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestRotationNativeTest,
	"SceneManifest.Coordinates.Rotation.UENativeIsIdentity", TestFlags)
bool FSceneManifestRotationNativeTest::RunTest(const FString& Parameters)
{
	// LH_ZUp is UE's own frame: a rotation goes out as the same rotation, whatever the units.
	FRandomStream Rng(4403);
	const FManifestCoordinateSettings S = Settings(EManifestCoordinateSystem::LH_ZUp, EManifestUnits::Feet, 2.0f, FVector(5, 5, 5));
	for (int32 i = 0; i < 200; ++i)
	{
		const FRotator R = RandomRotator(Rng);
		const double Off = FMath::Max(RotationAngleDeg(S.ConvertRotationToTarget(R), R), RotationAngleDeg(S.ConvertRotationToUE(R), R));
		if (Off > 1e-4)
		{
			AddError(FString::Printf(TEXT("%s is %.3g degrees off"), *R.ToString(), Off));
			break;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestScaleRemapTest,
	"SceneManifest.Coordinates.Scale.Remap", TestFlags)
bool FSceneManifestScaleRemapTest::RunTest(const FString& Parameters)
{
	// A scale follows the axes and never changes sign: Y and Z swap for the Y-up systems; units and AdditionalScale do
	// not apply.
	const FVector V(2, 3, 5);
	struct FCase { EManifestCoordinateSystem System; FVector Target; };
	const FCase Cases[] = {
		{ EManifestCoordinateSystem::LH_ZUp, FVector(2, 3, 5) },
		{ EManifestCoordinateSystem::LH_YUp, FVector(2, 5, 3) },
		{ EManifestCoordinateSystem::RH_YUp, FVector(2, 5, 3) },
		{ EManifestCoordinateSystem::RH_ZUp, FVector(2, 3, 5) },
	};
	for (const FCase& C : Cases)
	{
		const FManifestCoordinateSettings S = Settings(C.System, EManifestUnits::Meters, 4.0f);
		TestEqual(FString::Printf(TEXT("%s: to target"), *Name(C.System)), S.ConvertScaleToTarget(V), C.Target);
		TestEqual(FString::Printf(TEXT("%s: back to UE"), *Name(C.System)), S.ConvertScaleToUE(C.Target), V);
		TestEqual(FString::Printf(TEXT("%s: a mirror keeps its sign"), *Name(C.System)),
			S.ConvertScaleToUE(S.ConvertScaleToTarget(FVector(-1, 2, -3))), FVector(-1, 2, -3));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestLibraryWrappersTest,
	"SceneManifest.Coordinates.LibraryWrappers", TestFlags)
bool FSceneManifestLibraryWrappersTest::RunTest(const FString& Parameters)
{
	// The Blueprint wrappers give exactly what the settings' own methods give.
	const FVector L(120, -45, 300);
	const FRotator R(10, 20, 30);
	const FVector Sc(1, 2, 3);
	for (const EManifestCoordinateSystem System : AllSystems)
	{
		const FManifestCoordinateSettings S = Settings(System, EManifestUnits::Meters, 2.0f, FVector(1, 1, 1));
		FVector OutL, OutS;
		FRotator OutR;
		USceneManifestLibrary::ConvertTransformToTarget(S, L, R, Sc, OutL, OutR, OutS);
		TestEqual(FString::Printf(TEXT("%s: location to target"), *Name(System)), OutL, S.ConvertLocationToTarget(L));
		TestEqual(FString::Printf(TEXT("%s: rotation to target"), *Name(System)), OutR, S.ConvertRotationToTarget(R));
		TestEqual(FString::Printf(TEXT("%s: scale to target"), *Name(System)), OutS, S.ConvertScaleToTarget(Sc));
		TestEqual(FString::Printf(TEXT("%s: ConvertLocationToTarget"), *Name(System)),
			USceneManifestLibrary::ConvertLocationToTarget(S, L), S.ConvertLocationToTarget(L));

		USceneManifestLibrary::ConvertTransformToUE(S, L, R, Sc, OutL, OutR, OutS);
		TestEqual(FString::Printf(TEXT("%s: location to UE"), *Name(System)), OutL, S.ConvertLocationToUE(L));
		TestEqual(FString::Printf(TEXT("%s: rotation to UE"), *Name(System)), OutR, S.ConvertRotationToUE(R));
		TestEqual(FString::Printf(TEXT("%s: scale to UE"), *Name(System)), OutS, S.ConvertScaleToUE(Sc));
		TestEqual(FString::Printf(TEXT("%s: ConvertLocationToUE"), *Name(System)),
			USceneManifestLibrary::ConvertLocationToUE(S, L), S.ConvertLocationToUE(L));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestEnumNamesTest,
	"SceneManifest.Coordinates.EnumNames", TestFlags)
bool FSceneManifestEnumNamesTest::RunTest(const FString& Parameters)
{
	// Each name reads back as its value; names compare ignoring case, unit symbols are accepted, and anything else
	// reads as UE's own (LH_ZUp, Centimeters).
	for (const EManifestCoordinateSystem System : AllSystems)
	{
		TestTrue(*Name(System), USceneManifestLibrary::StringToCoordinateSystem(Name(System)) == System);
		TestTrue(FString::Printf(TEXT("%s lower case"), *Name(System)),
			USceneManifestLibrary::StringToCoordinateSystem(Name(System).ToLower()) == System);
	}
	TestEqual(TEXT("names"), Name(EManifestCoordinateSystem::RH_YUp), FString(TEXT("RH_YUp")));
	TestTrue(TEXT("unknown system"), USceneManifestLibrary::StringToCoordinateSystem(TEXT("Z_Up")) == EManifestCoordinateSystem::LH_ZUp);
	TestTrue(TEXT("empty system"), USceneManifestLibrary::StringToCoordinateSystem(FString()) == EManifestCoordinateSystem::LH_ZUp);

	for (const EManifestUnits Units : AllUnits)
	{
		TestTrue(*Name(Units), USceneManifestLibrary::StringToUnits(Name(Units)) == Units);
		TestTrue(FString::Printf(TEXT("%s upper case"), *Name(Units)), USceneManifestLibrary::StringToUnits(Name(Units).ToUpper()) == Units);
	}
	TestTrue(TEXT("mm"), USceneManifestLibrary::StringToUnits(TEXT("mm")) == EManifestUnits::Millimeters);
	TestTrue(TEXT("m"), USceneManifestLibrary::StringToUnits(TEXT("m")) == EManifestUnits::Meters);
	TestTrue(TEXT("in"), USceneManifestLibrary::StringToUnits(TEXT("in")) == EManifestUnits::Inches);
	TestTrue(TEXT("ft"), USceneManifestLibrary::StringToUnits(TEXT("FT")) == EManifestUnits::Feet);
	TestTrue(TEXT("cm"), USceneManifestLibrary::StringToUnits(TEXT("cm")) == EManifestUnits::Centimeters);
	TestTrue(TEXT("unknown unit"), USceneManifestLibrary::StringToUnits(TEXT("furlongs")) == EManifestUnits::Centimeters);
	return true;
}
