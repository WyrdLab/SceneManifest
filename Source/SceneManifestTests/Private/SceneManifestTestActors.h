// Actor classes only the SceneManifest tests use.
#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMeshActor.h"
#include "SceneManifestTestActors.generated.h"

/** A subclass of AStaticMeshActor, as a Blueprint of one is: an import never spawns it, so a replace import must
 *  never delete it. */
UCLASS(NotPlaceable, Transient)
class ASceneManifestTestMeshSubclass : public AStaticMeshActor
{
	GENERATED_BODY()
};
