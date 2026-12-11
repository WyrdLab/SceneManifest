// SceneManifest.Entries.*: the entries BuildManifestEntries builds from actors — their names in every naming mode,
// their fields, and their custom fields.
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "Misc/AutomationTest.h"
#include "SceneManifestTestHelpers.h"

using namespace SceneManifestTests;

namespace
{
	USceneManifestConfig* NewConfig(EManifestNamingMode Mode)
	{
		USceneManifestConfig* Config = NewObject<USceneManifestConfig>(GetTransientPackage());
		Config->NamingSettings.NamingMode = Mode;
		return Config;
	}

	/** A second static mesh component, "Extra", showing the cube on the actor. */
	void AddExtraMesh(AActor* Actor)
	{
		UStaticMeshComponent* Extra = NewObject<UStaticMeshComponent>(Actor, TEXT("Extra"));
		Extra->SetStaticMesh(CubeMesh());
		Extra->SetupAttachment(Actor->GetRootComponent());
		Actor->AddInstanceComponent(Extra);
		Extra->RegisterComponent();
	}

	TArray<FString> Names(const TArray<FManifestEntry>& Entries)
	{
		TArray<FString> Out;
		for (const FManifestEntry& E : Entries)
		{
			Out.Add(E.Name);
		}
		return Out;
	}

	/** The names, sorted with case: for an actor whose components' order is not fixed. */
	TArray<FString> SortedNames(const TArray<FManifestEntry>& Entries)
	{
		TArray<FString> Out = Names(Entries);
		Out.Sort([](const FString& A, const FString& B) { return A.Compare(B, ESearchCase::CaseSensitive) < 0; });
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestNamesNoConfigTest,
	"SceneManifest.Entries.Names.NoConfig", TestFlags)
bool FSceneManifestNamesNoConfigTest::RunTest(const FString& Parameters)
{
	// No config: "<label>_<component>", and a name already given gets _1, _2, ...
	FEditorLevel Level;
	const TArray<AActor*> Actors = {
		SpawnCube(Level.World, TEXT("SM_A"), TEXT("Chair")),
		SpawnCube(Level.World, TEXT("SM_B"), TEXT("Chair")),
		SpawnCube(Level.World, TEXT("SM_C"), TEXT("Chair")),
		SpawnCube(Level.World, TEXT("SM_D"), TEXT("Table")) };
	TestSameTexts(*this, TEXT("names"), Names(USceneManifestLibrary::BuildManifestEntries(nullptr, Actors)),
		{ TEXT("Chair_StaticMeshComponent0"), TEXT("Chair_StaticMeshComponent0_1"), TEXT("Chair_StaticMeshComponent0_2"),
		  TEXT("Table_StaticMeshComponent0") });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestNamesLabelTest,
	"SceneManifest.Entries.Names.ActorLabel", TestFlags)
bool FSceneManifestNamesLabelTest::RunTest(const FString& Parameters)
{
	FEditorLevel Level;
	AActor* Two = SpawnCube(Level.World, TEXT("SM_A"), TEXT("Shelf"));
	AddExtraMesh(Two);
	const TArray<AActor*> Actors = { Two, SpawnCube(Level.World, TEXT("SM_B"), TEXT("Shelf")) };
	TestSameTexts(*this, TEXT("names"), SortedNames(USceneManifestLibrary::BuildManifestEntries(NewConfig(EManifestNamingMode::ActorLabel), Actors)),
		{ TEXT("Shelf_Extra"), TEXT("Shelf_StaticMeshComponent0"), TEXT("Shelf_StaticMeshComponent0_1") });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestNamesActorNameTest,
	"SceneManifest.Entries.Names.ActorName", TestFlags)
bool FSceneManifestNamesActorNameTest::RunTest(const FString& Parameters)
{
	// "<object name>_<component>"; the label is not used.
	FEditorLevel Level;
	AActor* Two = SpawnCube(Level.World, TEXT("SM_Shelf"), TEXT("Shelf"));
	AddExtraMesh(Two);
	const TArray<AActor*> Actors = { Two, SpawnCube(Level.World, TEXT("SM_Lamp"), TEXT("Shelf")) };
	TestSameTexts(*this, TEXT("names"), SortedNames(USceneManifestLibrary::BuildManifestEntries(NewConfig(EManifestNamingMode::ActorName), Actors)),
		{ TEXT("SM_Lamp_StaticMeshComponent0"), TEXT("SM_Shelf_Extra"), TEXT("SM_Shelf_StaticMeshComponent0") });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestNamesDedupedTest,
	"SceneManifest.Entries.Names.ActorNameDeduped", TestFlags)
bool FSceneManifestNamesDedupedTest::RunTest(const FString& Parameters)
{
	// The object name alone; a second component of the same actor gets _1.
	FEditorLevel Level;
	AActor* Two = SpawnCube(Level.World, TEXT("SM_Shelf"), TEXT("Shelf"));
	AddExtraMesh(Two);
	const TArray<AActor*> Actors = { Two, SpawnCube(Level.World, TEXT("SM_Lamp"), TEXT("Lamp")) };
	TestSameTexts(*this, TEXT("names"), Names(USceneManifestLibrary::BuildManifestEntries(NewConfig(EManifestNamingMode::ActorNameDeduped), Actors)),
		{ TEXT("SM_Shelf"), TEXT("SM_Shelf_1"), TEXT("SM_Lamp") });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestNamesSequentialTest,
	"SceneManifest.Entries.Names.SequentialNumbered", TestFlags)
bool FSceneManifestNamesSequentialTest::RunTest(const FString& Parameters)
{
	// The prefix and a counter from 0, zero-padded to SequentialDigits; a class override's NamePrefix replaces the
	// prefix and counts on its own.
	FEditorLevel Level;
	const TArray<AActor*> Actors = {
		SpawnCube(Level.World, TEXT("SM_A"), TEXT("A")),
		SpawnCube(Level.World, TEXT("SM_B"), TEXT("B")),
		SpawnCube(Level.World, TEXT("SM_C"), TEXT("C")) };
	USceneManifestConfig* Config = NewConfig(EManifestNamingMode::SequentialNumbered);
	Config->NamingSettings.SequentialPrefix = TEXT("Obj_");
	Config->NamingSettings.SequentialDigits = 2;
	TestSameTexts(*this, TEXT("prefix"), Names(USceneManifestLibrary::BuildManifestEntries(Config, Actors)),
		{ TEXT("Obj_00"), TEXT("Obj_01"), TEXT("Obj_02") });

	FActorClassOverride Override;
	Override.ActorClass = AStaticMeshActor::StaticClass();
	Override.NamePrefix = TEXT("Prop_");
	Config->ClassOverrides = { Override };
	Config->NamingSettings.SequentialDigits = 4;
	TestSameTexts(*this, TEXT("override prefix"), Names(USceneManifestLibrary::BuildManifestEntries(Config, Actors)),
		{ TEXT("Prop_0000"), TEXT("Prop_0001"), TEXT("Prop_0002") });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestEntryFieldsTest,
	"SceneManifest.Entries.Fields", TestFlags)
bool FSceneManifestEntryFieldsTest::RunTest(const FString& Parameters)
{
	// One StaticMesh entry per exportable component, from the component's world transform in the config's frame;
	// a filtered-out actor gives none, and DefaultFields turned off leave a field at its default.
	FEditorLevel Level;
	const FTransform Where(FRotator(0, 90, 0), FVector(100, 200, 300), FVector(2, 2, 2));
	AStaticMeshActor* Chair = SpawnCube(Level.World, TEXT("SM_Chair"), TEXT("Chair"), { TEXT("Furniture") }, Where);
	AStaticMeshActor* Hidden = SpawnCube(Level.World, TEXT("SM_Hidden"), TEXT("Hidden"));
	Hidden->GetStaticMeshComponent()->SetVisibility(false);
	AStaticMeshActor* Refused = SpawnCube(Level.World, TEXT("SM_Refused"), TEXT("Refused"), { TEXT("NoExport") });

	USceneManifestConfig* Config = NewConfig(EManifestNamingMode::ActorLabel);
	Config->CoordinateSettings.Units = EManifestUnits::Meters;
	Config->ExcludeTags = { FName(TEXT("NoExport")) };
	const TArray<FManifestEntry> Entries = USceneManifestLibrary::BuildManifestEntries(Config, { Chair, Hidden, nullptr, Refused });
	if (!TestEqual(TEXT("one entry: the hidden one, the null and the refused one give none"), Entries.Num(), 1))
	{
		return true;
	}
	const FManifestEntry& E = Entries[0];
	TestTrue(TEXT("StaticMesh"), E.EntryType == EManifestEntryType::StaticMesh);
	TestSameText(*this, TEXT("ActorClass is what import spawns"), E.ActorClass, AStaticMeshActor::StaticClass()->GetPathName());
	TestSameText(*this, TEXT("SourceActorClass"), E.SourceActorClass, AStaticMeshActor::StaticClass()->GetPathName());
	TestSameText(*this, TEXT("SourceActorName is the label"), E.SourceActorName, TEXT("Chair"));
	TestSameText(*this, TEXT("SourceComponentName"), E.SourceComponentName, TEXT("StaticMeshComponent0"));
	TestSameTexts(*this, TEXT("Tags"), E.Tags, { TEXT("Furniture") });
	TestSameText(*this, TEXT("MeshPath"), E.MeshPath, CubeMeshPath());
	TestEqual(TEXT("one material path per slot"), E.MaterialPaths.Num(), Chair->GetStaticMeshComponent()->GetNumMaterials());
	TestTrue(FString::Printf(TEXT("location in metres: %s"), *E.Location.ToString()), E.Location.Equals(FVector(1, 2, 3), 1e-5));
	TestTrue(FString::Printf(TEXT("rotation: %s"), *E.Rotation.ToString()), RotationAngleDeg(E.Rotation, FRotator(0, 90, 0)) < 1e-3);
	TestTrue(FString::Printf(TEXT("scale: %s"), *E.Scale.ToString()), E.Scale.Equals(FVector(2, 2, 2), 1e-5));

	Config->DefaultFields.bIncludeName = false;
	Config->DefaultFields.bIncludeLocation = false;
	Config->DefaultFields.bIncludeMeshPath = false;
	Config->DefaultFields.bIncludeTags = false;
	const TArray<FManifestEntry> Bare = USceneManifestLibrary::BuildManifestEntries(Config, { Chair });
	if (TestEqual(TEXT("fields off: one entry"), Bare.Num(), 1))
	{
		TestTrue(TEXT("fields off: no name"), Bare[0].Name.IsEmpty());
		TestEqual(TEXT("fields off: location at its default"), Bare[0].Location, FVector::ZeroVector);
		TestTrue(TEXT("fields off: no mesh path"), Bare[0].MeshPath.IsEmpty());
		TestEqual(TEXT("fields off: no tags"), Bare[0].Tags.Num(), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestCustomFieldsTest,
	"SceneManifest.Entries.CustomFields", TestFlags)
bool FSceneManifestCustomFieldsTest::RunTest(const FString& Parameters)
{
	// Each source kind; a field not found gets its default unless it is required, then it is left out.
	FEditorLevel Level;
	AStaticMeshActor* Chair = SpawnCube(Level.World, TEXT("SM_Chair"), TEXT("Chair"), { TEXT("Color=Red") });
	Chair->InitialLifeSpan = 2.5f;

	auto Field = [](const TCHAR* Name, ECustomFieldSource Source, const TCHAR* Id, const TCHAR* Default, bool bRequired)
	{
		FCustomFieldDefinition F;
		F.FieldName = Name;
		F.Source = Source;
		F.SourceIdentifier = Id;
		F.DefaultValue = Default;
		F.bRequired = bRequired;
		return F;
	};
	USceneManifestConfig* Config = NewConfig(EManifestNamingMode::ActorLabel);
	Config->GlobalCustomFields = {
		Field(TEXT("Fixed"), ECustomFieldSource::Constant, TEXT("Value"), TEXT(""), false),
		Field(TEXT("Color"), ECustomFieldSource::TagKeyValue, TEXT("color"), TEXT("None"), false),
		Field(TEXT("Size"), ECustomFieldSource::TagKeyValue, TEXT("Size"), TEXT("M"), false),
		Field(TEXT("Must"), ECustomFieldSource::TagKeyValue, TEXT("Must"), TEXT("X"), true),
		Field(TEXT("Life"), ECustomFieldSource::ActorProperty, TEXT("InitialLifeSpan"), TEXT(""), false),
		Field(TEXT("Mobility"), ECustomFieldSource::ComponentProperty, TEXT("StaticMeshComponent.Mobility"), TEXT(""), false) };

	const TArray<FManifestEntry> Entries = USceneManifestLibrary::BuildManifestEntries(Config, { Chair });
	if (!TestEqual(TEXT("one entry"), Entries.Num(), 1))
	{
		return true;
	}
	const TMap<FString, FString>& Custom = Entries[0].CustomFields;
	auto Check = [&](const TCHAR* Key, const TCHAR* Want)
	{
		const FString* Got = Custom.Find(Key);
		TestTrue(FString::Printf(TEXT("%s is '%s' (got '%s')"), Key, Want, Got ? **Got : TEXT("<none>")),
			Got && Got->Equals(Want, ESearchCase::CaseSensitive));
	};
	Check(TEXT("Fixed"), TEXT("Value"));
	Check(TEXT("Color"), TEXT("Red"));
	Check(TEXT("Size"), TEXT("M"));
	Check(TEXT("Life"), *FString::SanitizeFloat(2.5f, 6));
	Check(TEXT("Mobility"), TEXT("Static"));
	TestFalse(TEXT("a required field not found is left out"), Custom.Contains(TEXT("Must")));
	return true;
}
