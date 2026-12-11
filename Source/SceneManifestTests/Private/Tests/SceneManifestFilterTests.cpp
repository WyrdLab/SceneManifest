// SceneManifest.Filter.*: USceneManifestConfig's PassesFilter and GetClassOverride.
#include "Camera/CameraActor.h"
#include "Core/SceneManifestTypes.h"
#include "Engine/TargetPoint.h"
#include "Misc/AutomationTest.h"
#include "SceneManifestTestHelpers.h"

using namespace SceneManifestTests;

namespace
{
	USceneManifestConfig* NewConfig()
	{
		return NewObject<USceneManifestConfig>(GetTransientPackage());
	}

	template <typename ActorType>
	ActorType* Spawn(UWorld* World, std::initializer_list<const TCHAR*> Tags = {})
	{
		ActorType* A = World->SpawnActor<ActorType>();
		for (const TCHAR* Tag : Tags)
		{
			A->Tags.Add(FName(Tag));
		}
		return A;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestPassesFilterTest,
	"SceneManifest.Filter.PassesFilter", TestFlags)
bool FSceneManifestPassesFilterTest::RunTest(const FString& Parameters)
{
	FEditorLevel Level;
	AStaticMeshActor* Mesh = Spawn<AStaticMeshActor>(Level.World, { TEXT("Keep") });
	ATargetPoint* Target = Spawn<ATargetPoint>(Level.World, { TEXT("Keep"), TEXT("Drop") });
	ACameraActor* Camera = Spawn<ACameraActor>(Level.World);

	USceneManifestConfig* Config = NewConfig();
	TestTrue(TEXT("an empty config passes everything"), Config->PassesFilter(Mesh) && Config->PassesFilter(Target) && Config->PassesFilter(Camera));
	TestFalse(TEXT("a null actor fails"), Config->PassesFilter(nullptr));

	// IncludeOnlyClasses: the class or a child of one listed.
	Config->IncludeOnlyClasses = { AStaticMeshActor::StaticClass() };
	TestTrue(TEXT("include: listed class"), Config->PassesFilter(Mesh));
	TestFalse(TEXT("include: other class"), Config->PassesFilter(Target));
	Config->IncludeOnlyClasses = { AActor::StaticClass() };
	TestTrue(TEXT("include: a child of a listed class"), Config->PassesFilter(Camera));
	Config->IncludeOnlyClasses = { ATargetPoint::StaticClass(), nullptr };
	TestTrue(TEXT("include: an unset entry beside a set one matches nothing"), Config->PassesFilter(Target) && !Config->PassesFilter(Mesh));
	Config->IncludeOnlyClasses.Reset();

	// ExcludeClasses: not one of them nor a child.
	Config->ExcludeClasses = { ACameraActor::StaticClass(), nullptr };
	TestFalse(TEXT("exclude: listed class"), Config->PassesFilter(Camera));
	TestTrue(TEXT("exclude: other class (an unset entry excludes nothing)"), Config->PassesFilter(Mesh));
	Config->ExcludeClasses = { AActor::StaticClass() };
	TestFalse(TEXT("exclude: a child of a listed class"), Config->PassesFilter(Mesh));
	Config->ExcludeClasses.Reset();

	// RequireTags: at least one; ExcludeTags: none. FNames, so case does not matter.
	Config->RequireTags = { FName(TEXT("Missing")), FName(TEXT("keep")) };
	TestTrue(TEXT("require: holds one of them, in another case"), Config->PassesFilter(Mesh));
	TestFalse(TEXT("require: holds none"), Config->PassesFilter(Camera));
	Config->ExcludeTags = { FName(TEXT("Drop")) };
	TestFalse(TEXT("exclude tag: holds it"), Config->PassesFilter(Target));
	TestTrue(TEXT("exclude tag: does not hold it"), Config->PassesFilter(Mesh));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestClassOverrideTest,
	"SceneManifest.Filter.ClassOverride", TestFlags)
bool FSceneManifestClassOverrideTest::RunTest(const FString& Parameters)
{
	USceneManifestConfig* Config = NewConfig();
	FActorClassOverride Found;
	Found.NamePrefix = TEXT("Untouched");
	TestFalse(TEXT("no overrides: none found"), Config->GetClassOverride(AStaticMeshActor::StaticClass(), Found));
	TestSameText(*this, TEXT("none found: the out value is left as it was"), Found.NamePrefix, TEXT("Untouched"));

	FActorClassOverride Unset;
	Unset.NamePrefix = TEXT("Unset");
	FActorClassOverride Any;
	Any.ActorClass = AActor::StaticClass();
	Any.NamePrefix = TEXT("Any");
	FActorClassOverride Meshes;
	Meshes.ActorClass = AStaticMeshActor::StaticClass();
	Meshes.NamePrefix = TEXT("Mesh");
	FCustomFieldDefinition Field;
	Field.FieldName = TEXT("Kind");
	Meshes.AdditionalFields = { Field };

	// The first in list order whose class is set and is the class or a parent of it: not the most specific.
	Config->ClassOverrides = { Unset, Meshes, Any };
	TestTrue(TEXT("a mesh actor: found"), Config->GetClassOverride(AStaticMeshActor::StaticClass(), Found));
	TestSameText(*this, TEXT("a mesh actor: the mesh override"), Found.NamePrefix, TEXT("Mesh"));
	TestEqual(TEXT("a copy of the override, its fields too"), Found.AdditionalFields.Num(), 1);
	TestTrue(TEXT("a target point: found"), Config->GetClassOverride(ATargetPoint::StaticClass(), Found));
	TestSameText(*this, TEXT("a target point: the parent class's override"), Found.NamePrefix, TEXT("Any"));

	Config->ClassOverrides = { Any, Meshes };
	TestTrue(TEXT("list order wins"), Config->GetClassOverride(AStaticMeshActor::StaticClass(), Found));
	TestSameText(*this, TEXT("list order: the first match, a parent class"), Found.NamePrefix, TEXT("Any"));

	Config->ClassOverrides = { Meshes };
	Found.NamePrefix = TEXT("Untouched");
	TestFalse(TEXT("no match"), Config->GetClassOverride(ATargetPoint::StaticClass(), Found));
	TestSameText(*this, TEXT("no match: the out value is left as it was"), Found.NamePrefix, TEXT("Untouched"));
	return true;
}
