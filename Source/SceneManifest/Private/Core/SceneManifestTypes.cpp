#include "Core/SceneManifestTypes.h"

#include "Math/RotationMatrix.h"

float FManifestCoordinateSettings::GetUnitScaleFactor() const
{
	// UE uses centimeters internally
	// Returns the factor to convert FROM centimeters TO target units
	switch (Units)
	{
	case EManifestUnits::Centimeters:
		return 1.0f;
	case EManifestUnits::Millimeters:
		return 10.0f;       // 1 cm = 10 mm
	case EManifestUnits::Meters:
		return 0.01f;       // 1 cm = 0.01 m
	case EManifestUnits::Inches:
		return 0.393701f;   // 1 cm â‰ˆ 0.393701 in
	case EManifestUnits::Feet:
		return 0.0328084f;  // 1 cm â‰ˆ 0.0328084 ft
	default:
		return 1.0f;
	}
}

FVector FManifestCoordinateSettings::RemapAxesToTarget(const FVector& V) const
{
	// UE: X=Forward, Y=Right, Z=Up (Left-handed, Z-up)
	switch (CoordinateSystem)
	{
	case EManifestCoordinateSystem::LH_ZUp:
		// Same as UE
		return V;

	case EManifestCoordinateSystem::LH_YUp:
		// LH Z-up -> LH Y-up: Z becomes Y, Y becomes -Z
		return FVector(V.X, V.Z, -V.Y);

	case EManifestCoordinateSystem::RH_YUp:
		// UE (LH Z-up) -> RH Y-up (glTF/Maya): swap Y/Z, which also changes handedness
		// Ref: UE's own glTF exporter, FGLTFCoreUtilities::ConvertVector (GLTFExporter/Private/Utilities/
		// GLTFCoreUtilities.cpp:11-15, UE 5.8): "glTF uses a right-handed coordinate system, with Y up" -> (X, Z, Y)
		return FVector(V.X, V.Z, V.Y);

	case EManifestCoordinateSystem::RH_ZUp:
		// UE (LH Z-up) -> RH Z-up (3ds Max)
		// Flip Y for handedness change
		return FVector(V.X, -V.Y, V.Z);

	default:
		return V;
	}
}

FVector FManifestCoordinateSettings::RemapAxesToUE(const FVector& V) const
{
	// Inverse of RemapAxesToTarget
	switch (CoordinateSystem)
	{
	case EManifestCoordinateSystem::LH_ZUp:
		return V;

	case EManifestCoordinateSystem::LH_YUp:
		// LH Y-up -> LH Z-up (UE)
		return FVector(V.X, -V.Z, V.Y);

	case EManifestCoordinateSystem::RH_YUp:
		// RH Y-up -> UE (LH Z-up): the Y/Z swap is its own inverse
		return FVector(V.X, V.Z, V.Y);

	case EManifestCoordinateSystem::RH_ZUp:
		// RH Z-up -> UE (LH Z-up)
		return FVector(V.X, -V.Y, V.Z);

	default:
		return V;
	}
}

FVector FManifestCoordinateSettings::ConvertLocationToTarget(const FVector& UELocation) const
{
	// 1. Apply unit scale (cm -> target units)
	float Scale = GetUnitScaleFactor();
	FVector Scaled = UELocation * Scale;
	
	// 2. Remap axes for coordinate system
	FVector Remapped = RemapAxesToTarget(Scaled);
	
	// 3. Apply additional scale
	Remapped *= AdditionalScale;
	
	// 4. Apply offset
	Remapped += Offset;
	
	return Remapped;
}

FVector FManifestCoordinateSettings::ConvertLocationToUE(const FVector& TargetLocation) const
{
	// Inverse operations in reverse order
	
	// 1. Remove offset
	FVector V = TargetLocation - Offset;
	
	// 2. Remove additional scale
	if (!FMath::IsNearlyZero(AdditionalScale))
	{
		V /= AdditionalScale;
	}
	
	// 3. Remap axes back to UE
	V = RemapAxesToUE(V);
	
	// 4. Convert units back to cm
	float Scale = GetUnitScaleFactor();
	if (!FMath::IsNearlyZero(Scale))
	{
		V /= Scale;
	}

	return V;
}

/** The axis remap Remap as a matrix in UE's row-vector convention (FMatrix::TransformVector, v * M): row i is where
 *  UE's axis i goes, so a vector v goes to v * M = Remap(v). */
template <typename RemapFn>
static FMatrix AxisMatrix(RemapFn&& Remap)
{
	return FMatrix(FPlane(Remap(FVector::XAxisVector), 0.0), FPlane(Remap(FVector::YAxisVector), 0.0),
		FPlane(Remap(FVector::ZAxisVector), 0.0), FPlane(0.0, 0.0, 0.0, 1.0));
}

FRotator FManifestCoordinateSettings::ConvertRotationToTarget(const FRotator& UERotation) const
{
	if (CoordinateSystem == EManifestCoordinateSystem::LH_ZUp)
	{
		// The remap is the identity: the rotation is UE's own, its angles kept as given
		return UERotation;
	}
	// R_target = M^-1-then-R_ue-then-M: a target vector is taken to UE's frame, rotated there, and taken back,
	// so remap(R_ue v) = R_target remap(v). Row vectors, so the product reads left to right.
	const FMatrix ToUE = AxisMatrix([this](const FVector& V) { return RemapAxesToUE(V); });
	const FMatrix ToTarget = AxisMatrix([this](const FVector& V) { return RemapAxesToTarget(V); });
	return (ToUE * FRotationMatrix(UERotation) * ToTarget).Rotator();
}

FRotator FManifestCoordinateSettings::ConvertRotationToUE(const FRotator& TargetRotation) const
{
	// Inverse of ConvertRotationToTarget: R_ue = M-then-R_target-then-M^-1
	if (CoordinateSystem == EManifestCoordinateSystem::LH_ZUp)
	{
		return TargetRotation;
	}
	const FMatrix ToUE = AxisMatrix([this](const FVector& V) { return RemapAxesToUE(V); });
	const FMatrix ToTarget = AxisMatrix([this](const FVector& V) { return RemapAxesToTarget(V); });
	return (ToTarget * FRotationMatrix(TargetRotation) * ToUE).Rotator();
}

FVector FManifestCoordinateSettings::ConvertScaleToTarget(const FVector& UEScale) const
{
	// Each scale goes to the axis its UE axis goes to, its sign kept: the absolute values of the remap's matrix
	// (a scale is S in UE's frame, M S M^-1 = a diagonal of the same numbers, moved, in the target's)
	return RemapAxesToTarget(FVector::XAxisVector).GetAbs() * UEScale.X
		+ RemapAxesToTarget(FVector::YAxisVector).GetAbs() * UEScale.Y
		+ RemapAxesToTarget(FVector::ZAxisVector).GetAbs() * UEScale.Z;
}

FVector FManifestCoordinateSettings::ConvertScaleToUE(const FVector& TargetScale) const
{
	return RemapAxesToUE(FVector::XAxisVector).GetAbs() * TargetScale.X
		+ RemapAxesToUE(FVector::YAxisVector).GetAbs() * TargetScale.Y
		+ RemapAxesToUE(FVector::ZAxisVector).GetAbs() * TargetScale.Z;
}

// ============================================================================
// FManifestEntry Implementation
// ============================================================================

void FManifestEntry::SetCustomField(const FString& Key, const FString& Value)
{
	CustomFields.Add(Key, Value);
}

// ============================================================================
// USceneManifestConfig Implementation
// ============================================================================

bool USceneManifestConfig::GetClassOverride(TSubclassOf<AActor> ActorClass, FActorClassOverride& OutOverride) const
{
	if (!ActorClass)
	{
		return false;
	}
	for (const FActorClassOverride& Override : ClassOverrides)
	{
		if (Override.ActorClass && ActorClass->IsChildOf(Override.ActorClass))
		{
			OutOverride = Override;
			return true;
		}
	}
	return false;
}

bool USceneManifestConfig::PassesFilter(AActor* Actor) const
{
	if (!Actor)
	{
		return false;
	}

	UClass* ActorClass = Actor->GetClass();

	// Check include list: only its set entries count (an unset one, as the details panel adds a row, includes no
	// class), so a list with none set does not filter
	bool bHasIncludeClass = false;
	bool bInIncludeList = false;
	for (const TSubclassOf<AActor>& Class : IncludeOnlyClasses)
	{
		if (Class)
		{
			bHasIncludeClass = true;
			if (ActorClass->IsChildOf(Class))
			{
				bInIncludeList = true;
				break;
			}
		}
	}
	if (bHasIncludeClass && !bInIncludeList)
	{
		return false;
	}

	// Check exclude list
	for (const TSubclassOf<AActor>& Class : ExcludeClasses)
	{
		if (Class && ActorClass->IsChildOf(Class))
		{
			return false;
		}
	}

	// Check required tags
	if (RequireTags.Num() > 0)
	{
		bool bHasTag = false;
		for (const FName& Tag : RequireTags)
		{
			if (Actor->Tags.Contains(Tag))
			{
				bHasTag = true;
				break;
			}
		}
		if (!bHasTag)
		{
			return false;
		}
	}

	// Check exclude tags
	for (const FName& Tag : ExcludeTags)
	{
		if (Actor->Tags.Contains(Tag))
		{
			return false;
		}
	}

	return true;
}

TArray<FCustomFieldDefinition> USceneManifestConfig::GetCustomFieldsForActor(AActor* Actor) const
{
	TArray<FCustomFieldDefinition> Fields = GlobalCustomFields;

	if (Actor)
	{
		FActorClassOverride Override;
		if (GetClassOverride(Actor->GetClass(), Override))
		{
			Fields.Append(Override.AdditionalFields);
		}
	}

	return Fields;
}
