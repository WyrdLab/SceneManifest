// SceneManifest.Filter.NullClassHasNoOverride and .UnsetIncludeIgnored: a null or unset class is never matched,
// and never stops an actor.
#include "Core/SceneManifestTypes.h"
#include "Engine/TargetPoint.h"
#include "Misc/AutomationTest.h"
#include "SceneManifestTestHelpers.h"

using namespace SceneManifestTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestNullClassOverrideTest,
	"SceneManifest.Filter.NullClassHasNoOverride", TestFlags)
bool FSceneManifestNullClassOverrideTest::RunTest(const FString& Parameters)
{
	// A null class looked up past an override whose class is set: none found, the out value left as it was.
	USceneManifestConfig* Config = NewObject<USceneManifestConfig>(GetTransientPackage());
	FActorClassOverride Any;
	Any.ActorClass = AActor::StaticClass();
	Any.NamePrefix = TEXT("Any");
	Config->ClassOverrides = { Any };
	FActorClassOverride Found;
	Found.NamePrefix = TEXT("Untouched");
	TestFalse(TEXT("a null class: no override"), Config->GetClassOverride(nullptr, Found));
	TestSameText(*this, TEXT("the out value is left as it was"), Found.NamePrefix, TEXT("Untouched"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestUnsetIncludeTest,
	"SceneManifest.Filter.UnsetIncludeIgnored", TestFlags)
bool FSceneManifestUnsetIncludeTest::RunTest(const FString& Parameters)
{
	// An IncludeOnlyClasses list holding only unset entries (as the details panel leaves a new row) includes no class
	// and so does not filter: every actor passes, as with an empty list.
	FEditorLevel Level;
	AStaticMeshActor* Mesh = Level.World->SpawnActor<AStaticMeshActor>();
	ATargetPoint* Target = Level.World->SpawnActor<ATargetPoint>();
	USceneManifestConfig* Config = NewObject<USceneManifestConfig>(GetTransientPackage());
	Config->IncludeOnlyClasses = { nullptr, nullptr };
	TestTrue(TEXT("only unset entries: a mesh actor passes"), Config->PassesFilter(Mesh));
	TestTrue(TEXT("only unset entries: a target point passes"), Config->PassesFilter(Target));
	Config->IncludeOnlyClasses = { nullptr, ATargetPoint::StaticClass() };
	TestFalse(TEXT("a set entry beside them still filters"), Config->PassesFilter(Mesh));
	TestTrue(TEXT("a set entry beside them still includes"), Config->PassesFilter(Target));
	return true;
}
