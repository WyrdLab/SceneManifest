// SceneManifest.Json.Write.* and .Parse.BadTransformSkipped: the written text is strict JSON whatever the strings
// and numbers hold (a quote, an apostrophe, a backslash, control characters, NaN, an infinity), and reads back.
#include "Core/SceneManifestLibrary.h"
#include "Core/SceneManifestTypes.h"
#include "Dom/JsonObject.h"
#include "Misc/AutomationTest.h"
#include "SceneManifestTestHelpers.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

using namespace SceneManifestTests;

namespace
{
	/** The first thing in Text that strict JSON (RFC 8259) refuses and the engine's reader may take, or empty: a bare
	 *  word outside a string other than true, false and null (`nan` and `inf` are what printf writes for a non-finite
	 *  number), or a raw control character (U+0000-001F) inside a string. */
	FString FirstStrictJsonProblem(const FString& Text)
	{
		bool bInString = false;
		for (int32 i = 0; i < Text.Len(); ++i)
		{
			const TCHAR C = Text[i];
			if (bInString)
			{
				if (C < 0x20) { return FString::Printf(TEXT("a raw control character U+%04X in a string at %d"), (int32)C, i); }
				if (C == TEXT('\\')) { ++i; }
				else if (C == TEXT('"')) { bInString = false; }
				continue;
			}
			if (C == TEXT('"')) { bInString = true; continue; }
			if (FChar::IsAlpha(C))
			{
				int32 j = i;
				while (j < Text.Len() && FChar::IsAlpha(Text[j])) { ++j; }
				const FString Word = Text.Mid(i, j - i);
				// An exponent (1e+300) is a letter inside a number: skip it with the number.
				const bool bExponent = (Word == TEXT("e") || Word == TEXT("E")) && i > 0 && FChar::IsDigit(Text[i - 1]);
				if (!bExponent && !Word.Equals(TEXT("true"), ESearchCase::CaseSensitive)
					&& !Word.Equals(TEXT("false"), ESearchCase::CaseSensitive) && !Word.Equals(TEXT("null"), ESearchCase::CaseSensitive))
				{
					return FString::Printf(TEXT("the bare word '%s' at %d"), *Word, i);
				}
				i = j - 1;
			}
		}
		return FString();
	}

	/** The text is strict JSON and the engine's reader takes it; OutRoot is its root object. */
	bool IsStrictJson(FAutomationTestBase& Test, const FString& Text, TSharedPtr<FJsonObject>& OutRoot)
	{
		const FString Problem = FirstStrictJsonProblem(Text);
		Test.TestTrue(FString::Printf(TEXT("strict JSON (found %s)"), *Problem), Problem.IsEmpty());
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		const bool bRead = FJsonSerializer::Deserialize(Reader, OutRoot) && OutRoot.IsValid();
		Test.TestTrue(TEXT("the engine's reader reads it"), bRead);
		if (!Problem.IsEmpty() || !bRead)
		{
			Test.AddInfo(Text);
		}
		return Problem.IsEmpty() && bRead;
	}

	/** The first entry's member Key's sub-member Sub (Location's X, ...), as the engine's reader holds it. */
	TSharedPtr<FJsonValue> EntryNumber(const TSharedPtr<FJsonObject>& Root, const TCHAR* Key, const TCHAR* Sub)
	{
		const TArray<TSharedPtr<FJsonValue>>* Entries;
		const TSharedPtr<FJsonObject>* Entry;
		const TSharedPtr<FJsonObject>* Obj;
		if (Root.IsValid() && Root->TryGetArrayField(TEXT("Entries"), Entries) && Entries->Num() > 0
			&& (*Entries)[0]->TryGetObject(Entry) && (*Entry)->TryGetObjectField(Key, Obj))
		{
			return (*Obj)->TryGetField(Sub);
		}
		return nullptr;
	}

	/** How many times Key appears in Text, ignoring case. */
	int32 CountKeys(const FString& Text, const TCHAR* Key)
	{
		int32 Count = 0;
		for (int32 At = Text.Find(Key, ESearchCase::IgnoreCase); At != INDEX_NONE; At = Text.Find(Key, ESearchCase::IgnoreCase, ESearchDir::FromStart, At + 1))
		{
			++Count;
		}
		return Count;
	}

	FString Ctrl(std::initializer_list<int32> Codes)
	{
		FString Out;
		for (const int32 C : Codes) { Out.AppendChar((TCHAR)C); }
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestJsonWriteEscapingTest,
	"SceneManifest.Json.Write.Escaping", TestFlags)
bool FSceneManifestJsonWriteEscapingTest::RunTest(const FString& Parameters)
{
	// Every string the writer writes, keys included, holding what JSON must escape; read back exactly.
	FManifestEntry E;
	E.EntryType = EManifestEntryType::StaticMesh;
	E.Name = TEXT("Bob's Chair");
	E.ActorClass = TEXT("/Script/Engine.Say\"Hi\"");
	E.SourceActorClass = TEXT("C:\\Path\\To\\Class");
	E.SourceActorName = TEXT("Tab\there");
	E.SourceComponentName = TEXT("Ctrl") + Ctrl({ 0x01, 0x1F, 0x08, 0x0C, 0x0D, 0x0A }) + TEXT("End");
	E.FolderPath = TEXT("Props/\"Quoted\"/Back\\slash");
	E.Tags = { TEXT("it's"), TEXT("say \"hi\""), TEXT("line\nbreak") };
	E.MeshPath = TEXT("/Game/Bob's/SM_\"Chair\".SM_Chair");
	E.MaterialPaths = { TEXT("/Game/M_\\\"Q\".M"), FString() };
	E.SetCustomField(TEXT("Key \"quoted\" it's"), TEXT("value's \"q\" \\ \r\n") + Ctrl({ 0x02 }));
	FManifestMetadata M;
	M.Version = TEXT("1.0 \"beta\" o'clock");

	const FString Json = USceneManifestLibrary::SerializeEntriesToJson({ E }, M);
	TSharedPtr<FJsonObject> Root;
	IsStrictJson(*this, Json, Root);

	TArray<FString> Skipped;
	const TArray<FManifestEntry> Parsed = USceneManifestLibrary::ParseManifestJson(Json, Skipped);
	if (!TestEqual(TEXT("the entry reads back"), Parsed.Num(), 1))
	{
		return true;
	}
	const FManifestEntry& P = Parsed[0];
	TestSameText(*this, TEXT("Name"), P.Name, E.Name);
	TestSameText(*this, TEXT("ActorClass"), P.ActorClass, E.ActorClass);
	TestSameText(*this, TEXT("SourceActorClass"), P.SourceActorClass, E.SourceActorClass);
	TestSameText(*this, TEXT("SourceActorName"), P.SourceActorName, E.SourceActorName);
	TestSameText(*this, TEXT("SourceComponentName"), P.SourceComponentName, E.SourceComponentName);
	TestSameText(*this, TEXT("FolderPath"), P.FolderPath, E.FolderPath);
	TestSameTexts(*this, TEXT("Tags"), P.Tags, E.Tags);
	TestSameText(*this, TEXT("MeshPath"), P.MeshPath, E.MeshPath);
	TestSameTexts(*this, TEXT("MaterialPaths"), P.MaterialPaths, E.MaterialPaths);
	const FString* Custom = P.CustomFields.Find(TEXT("Key \"quoted\" it's"));
	TestTrue(TEXT("the custom key reads back"), Custom != nullptr);
	if (Custom)
	{
		TestSameText(*this, TEXT("the custom value"), *Custom, E.CustomFields[TEXT("Key \"quoted\" it's")]);
	}
	TestSameText(*this, TEXT("Version"), USceneManifestLibrary::ParseManifestMetadata(Json).Version, M.Version);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestJsonWriteNonFiniteTest,
	"SceneManifest.Json.Write.NonFiniteIsNull", TestFlags)
bool FSceneManifestJsonWriteNonFiniteTest::RunTest(const FString& Parameters)
{
	// A NaN or an infinity is written as null, in an entry's transform and in the metadata; the finite numbers
	// beside them are written as before.
	FManifestEntry E;
	E.EntryType = EManifestEntryType::TargetActor;
	E.Name = TEXT("Bad");
	E.Location = FVector(NAN, INFINITY, 1.5);
	E.Rotation = FRotator(-INFINITY, 10.0, 0.0);
	E.Scale = FVector(1.0, NAN, 2.0);
	FManifestMetadata M;
	M.AdditionalScale = NAN;
	M.Offset = FVector(INFINITY, 0.0, 3.0);

	const FString Json = USceneManifestLibrary::SerializeEntriesToJson({ E }, M);
	TSharedPtr<FJsonObject> Root;
	if (!IsStrictJson(*this, Json, Root))
	{
		return true;
	}
	struct FCase { const TCHAR* Key; const TCHAR* Sub; double Finite; };
	const FCase Nulls[] = { { TEXT("Location"), TEXT("X"), 0 }, { TEXT("Location"), TEXT("Y"), 0 }, { TEXT("Rotation"), TEXT("Pitch"), 0 },
		{ TEXT("Scale"), TEXT("Y"), 0 } };
	for (const FCase& C : Nulls)
	{
		const TSharedPtr<FJsonValue> V = EntryNumber(Root, C.Key, C.Sub);
		TestTrue(FString::Printf(TEXT("%s.%s is null"), C.Key, C.Sub), V.IsValid() && V->IsNull());
	}
	const FCase Numbers[] = { { TEXT("Location"), TEXT("Z"), 1.5 }, { TEXT("Rotation"), TEXT("Yaw"), 10.0 }, { TEXT("Scale"), TEXT("Z"), 2.0 } };
	for (const FCase& C : Numbers)
	{
		const TSharedPtr<FJsonValue> V = EntryNumber(Root, C.Key, C.Sub);
		TestTrue(FString::Printf(TEXT("%s.%s is still %g"), C.Key, C.Sub, C.Finite), V.IsValid() && V->Type == EJson::Number && V->AsNumber() == C.Finite);
	}
	const TSharedPtr<FJsonObject>* Manifest;
	if (TestTrue(TEXT("a Manifest object"), Root->TryGetObjectField(TEXT("Manifest"), Manifest)))
	{
		const TSharedPtr<FJsonValue> Scale = (*Manifest)->TryGetField(TEXT("AdditionalScale"));
		TestTrue(TEXT("AdditionalScale is null"), Scale.IsValid() && Scale->IsNull());
		const TSharedPtr<FJsonObject>* Offset;
		if (TestTrue(TEXT("an Offset object"), (*Manifest)->TryGetObjectField(TEXT("Offset"), Offset)))
		{
			const TSharedPtr<FJsonValue> X = (*Offset)->TryGetField(TEXT("X"));
			TestTrue(TEXT("Offset.X is null"), X.IsValid() && X->IsNull());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestJsonWriteFixedKeyTest,
	"SceneManifest.Json.Write.FixedFieldNameIsNotCustom", TestFlags)
bool FSceneManifestJsonWriteFixedKeyTest::RunTest(const FString& Parameters)
{
	// A custom field named like a fixed field (the parser takes those names, ignoring case, as the fixed fields) is not
	// written: each key appears once, and the fixed field reads back as itself.
	FManifestEntry E;
	E.EntryType = EManifestEntryType::StaticMesh;
	E.Name = TEXT("Real");
	E.MeshPath = CubeMeshPath();
	E.Tags = { TEXT("RealTag") };
	E.SetCustomField(TEXT("name"), TEXT("Fake"));
	E.SetCustomField(TEXT("Tags"), TEXT("FakeTags"));
	E.SetCustomField(TEXT("Kept"), TEXT("Yes"));
	AddExpectedMessagePlain(TEXT("has the name of a fixed field and is not written"), ELogVerbosity::Warning,
		EAutomationExpectedMessageFlags::Contains, 2);

	const FString Json = USceneManifestLibrary::SerializeEntriesToJson({ E }, FManifestMetadata());
	TestEqual(TEXT("one \"Tags\" key, in any case"), CountKeys(Json, TEXT("\"Tags\":")), 1);
	TestEqual(TEXT("one \"Name\" key, in any case"), CountKeys(Json, TEXT("\"Name\":")), 1);
	TArray<FString> Skipped;
	const TArray<FManifestEntry> Parsed = USceneManifestLibrary::ParseManifestJson(Json, Skipped);
	if (TestEqual(TEXT("one entry"), Parsed.Num(), 1))
	{
		TestSameText(*this, TEXT("Name is the fixed field"), Parsed[0].Name, TEXT("Real"));
		TestSameTexts(*this, TEXT("Tags are the fixed field"), Parsed[0].Tags, { TEXT("RealTag") });
		TestEqual(TEXT("one custom field"), Parsed[0].CustomFields.Num(), 1);
		TestTrue(TEXT("the other custom field is written"), Parsed[0].CustomFields.Contains(TEXT("Kept")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestJsonParseBadTransformTest,
	"SceneManifest.Json.Parse.BadTransformSkipped", TestFlags)
bool FSceneManifestJsonParseBadTransformTest::RunTest(const FString& Parameters)
{
	// An entry whose transform holds a null, a missing or a non-numeric number (or a non-finite one, which the engine's
	// reader takes from a bare nan) is skipped; the good entry beside them is kept.
	const FString Json = TEXT(R"JSON({ "Entries": [
		{ "EntryType": "TargetActor", "Name": "NullX", "Location": { "X": null, "Y": 0, "Z": 0 } },
		{ "EntryType": "TargetActor", "Name": "NoY", "Location": { "X": 0, "Z": 0 } },
		{ "EntryType": "TargetActor", "Name": "TextYaw", "Rotation": { "Pitch": 0, "Yaw": "1.5", "Roll": 0 } },
		{ "EntryType": "TargetActor", "Name": "BoolScale", "Scale": { "X": true, "Y": 1, "Z": 1 } },
		{ "EntryType": "TargetActor", "Name": "BadText", "Location": "not a vector" },
		{ "EntryType": "TargetActor", "Name": "Good", "Location": { "X": 1, "Y": 2, "Z": 3 },
		  "Rotation": { "Pitch": 0, "Yaw": 90, "Roll": 0 }, "Scale": "X=1 Y=1 Z=2" }
	] })JSON");
	AddExpectedMessagePlain(TEXT("SceneManifest: Skipped entry"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 5);
	TArray<FString> Skipped;
	const TArray<FManifestEntry> Parsed = USceneManifestLibrary::ParseManifestJson(Json, Skipped);
	TestSameTexts(*this, TEXT("a line per entry skipped, saying why"), Skipped, {
		TEXT("Skipped entry 0 ('NullX'): Location.X is null"),
		TEXT("Skipped entry 1 ('NoY'): Location.Y is missing"),
		TEXT("Skipped entry 2 ('TextYaw'): Rotation.Yaw is not a number"),
		TEXT("Skipped entry 3 ('BoolScale'): Scale.X is not a number"),
		TEXT("Skipped entry 4 ('BadText'): Location is neither an object of numbers nor a text UE reads as one") });
	if (TestEqual(TEXT("only the good entry is kept"), Parsed.Num(), 1))
	{
		TestSameText(*this, TEXT("the good entry"), Parsed[0].Name, TEXT("Good"));
		TestEqual(TEXT("its scale, in UE's text form"), Parsed[0].Scale, FVector(1, 1, 2));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSceneManifestJsonWriteLineFeedsTest,
	"SceneManifest.Json.Write.LineFeedsOnly", TestFlags)
bool FSceneManifestJsonWriteLineFeedsTest::RunTest(const FString& Parameters)
{
	// Lines end with \n alone on every platform, as the hand-written writer wrote them, so a manifest written again
	// does not differ on every line.
	FManifestEntry E;
	E.Name = TEXT("Lines");
	E.MeshPath = CubeMeshPath();
	E.Tags = { TEXT("A"), TEXT("B") };
	const FString Json = USceneManifestLibrary::SerializeEntriesToJson({ E }, FManifestMetadata());
	int32 CR = INDEX_NONE;
	TestFalse(FString::Printf(TEXT("no \\r (first at %d)"), Json.FindChar(TEXT('\r'), CR) ? CR : -1), Json.FindChar(TEXT('\r'), CR));
	TestTrue(TEXT("ends with }\\n"), Json.EndsWith(TEXT("}\n"), ESearchCase::CaseSensitive));
	return true;
}
