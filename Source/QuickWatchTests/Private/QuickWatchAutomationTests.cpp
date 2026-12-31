// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "QuickWatchTestFixtures.h"
#include "QuickWatchReflection.h"
#include "QuickWatchSession.h"
#include "QuickWatchSubsystem.h"
#include "HAL/PlatformTime.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FQuickWatchReflectionPrimitivesTest,
	"QuickWatch.Reflection.PrimitivesAndMath",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FQuickWatchReflectionPrimitivesTest::RunTest(const FString& Parameters)
{
	UQuickWatchTestObject* Obj = NewObject<UQuickWatchTestObject>();
	TestNotNull(TEXT("Created test object"), Obj);

	FQuickWatchTypedValue Val;
	TestTrue(TEXT("Read bool"), QuickWatchReflection::ReadTypedValue(Obj, TEXT("bIsAlive"), Val));
	TestEqual(TEXT("Bool kind"), Val.Kind, EQuickWatchValueKind::Bool);
	TestTrue(TEXT("Bool value"), Val.BoolVal);

	TestTrue(TEXT("Read float"), QuickWatchReflection::ReadTypedValue(Obj, TEXT("Health"), Val));
	TestEqual(TEXT("Float kind"), Val.Kind, EQuickWatchValueKind::Double);
	TestEqual(TEXT("Float value"), Val.DoubleVal, 100.0, 1e-4);

	TestTrue(TEXT("Read int64"), QuickWatchReflection::ReadTypedValue(Obj, TEXT("Score"), Val));
	TestEqual(TEXT("Int64 value"), Val.IntVal, 123456789LL);

	TestTrue(TEXT("Read FVector"), QuickWatchReflection::ReadTypedValue(Obj, TEXT("Velocity"), Val));
	TestEqual(TEXT("Vector kind"), Val.Kind, EQuickWatchValueKind::Vector);
	TestEqual(TEXT("Vector X"), Val.VectorVal.X, 100.0, 1e-4);

	TestTrue(TEXT("Read FRotator"), QuickWatchReflection::ReadTypedValue(Obj, TEXT("Facing"), Val));
	TestEqual(TEXT("Rotator kind"), Val.Kind, EQuickWatchValueKind::Rotator);
	TestEqual(TEXT("Rotator Yaw"), Val.RotatorVal.Yaw, 90.0, 1e-4);

	TestTrue(TEXT("Read Enum"), QuickWatchReflection::ReadTypedValue(Obj, TEXT("State"), Val));
	TestEqual(TEXT("Enum kind"), Val.Kind, EQuickWatchValueKind::Enum);

	// Test live write & toggle
	FString Err;
	TestTrue(TEXT("Write float"), QuickWatchReflection::WriteValue(Obj, TEXT("Health"), TEXT("42.5"), Err));
	TestEqual(TEXT("Updated Health"), Obj->Health, 42.5f, 1e-3f);

	TestTrue(TEXT("Toggle bool"), QuickWatchReflection::ToggleBoolValue(Obj, TEXT("bIsAlive")));
	TestFalse(TEXT("Toggled bIsAlive"), Obj->bIsAlive);

	// Test zero-param getter & action
	TestTrue(TEXT("Read zero-param pure getter"), QuickWatchReflection::ReadTypedValue(Obj, TEXT("GetHealthPercent"), Val));
	TestEqual(TEXT("HealthPercent value"), Val.DoubleVal, 0.425, 1e-3);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FQuickWatchReflectionContainersTest,
	"QuickWatch.Reflection.NestedStructsAndContainers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FQuickWatchReflectionContainersTest::RunTest(const FString& Parameters)
{
	UQuickWatchTestObject* Obj = NewObject<UQuickWatchTestObject>();
	Obj->ActiveBuffs.Add(FName(TEXT("Haste")));
	Obj->Counters.Add(TEXT("Kills"), 7);

	FQuickWatchTypedValue NestedVal;
	TestTrue(TEXT("Read nested struct int"), QuickWatchReflection::ReadTypedValue(Obj, TEXT("Stats.Level"), NestedVal));
	TestEqual(TEXT("Nested Level"), NestedVal.IntVal, 5LL);

	TArray<FQuickWatchPropertyNode> ArrChildren;
	QuickWatchReflection::ExpandPropertyPath(Obj, TEXT("InventoryIds"), ArrChildren);
	TestEqual(TEXT("Expanded TArray count"), ArrChildren.Num(), 3);

	TArray<FQuickWatchPropertyNode> MapChildren;
	QuickWatchReflection::ExpandPropertyPath(Obj, TEXT("Counters"), MapChildren);
	TestEqual(TEXT("Expanded TMap count"), MapChildren.Num(), 1);

	TArray<FQuickWatchPropertyNode> SetChildren;
	QuickWatchReflection::ExpandPropertyPath(Obj, TEXT("ActiveBuffs"), SetChildren);
	TestEqual(TEXT("Expanded TSet count"), SetChildren.Num(), 1);

	// Null reference safety
	FQuickWatchTypedValue NullRef;
	TestTrue(TEXT("Read null object ref safely"), QuickWatchReflection::ReadTypedValue(Obj, TEXT("LinkedTarget"), NullRef));
	TestEqual(TEXT("Null ref formatted"), NullRef.StringVal, TEXT("<None>"));

	// Invalidated object safety
	FQuickWatchTypedValue DestroyedVal;
	TestFalse(TEXT("Null root target fails safely"), QuickWatchReflection::ReadTypedValue(nullptr, TEXT("Health"), DestroyedVal));
	TestEqual(TEXT("Destroyed text"), DestroyedVal.StringVal, TEXT("<Destroyed>"));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FQuickWatchComparisonTest,
	"QuickWatch.Comparison.ObjectAndSnapshotDiff",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FQuickWatchComparisonTest::RunTest(const FString& Parameters)
{
	UQuickWatchTestObject* A = NewObject<UQuickWatchTestObject>();
	UQuickWatchTestObject* B = NewObject<UQuickWatchTestObject>();
	A->Health = 100.0f;
	B->Health = 65.0f;
	B->Ammo = 12;

	const FQuickWatchObjectDiffResult Diff = QuickWatchReflection::CompareObjects(A, B, false, 2);
	TestTrue(TEXT("Same class"), Diff.bSameClass);
	TestTrue(TEXT("Has differences"), Diff.DifferentCount >= 2);
	TestTrue(TEXT("Has matching properties"), Diff.MatchingCount > 0);

	// Snapshot-to-snapshot comparison
	const FQuickWatchObjectSnapshot Snap1 = QuickWatchReflection::CaptureObjectSnapshot(A, TEXT("Before"));
	A->Health = 20.0f;
	const FQuickWatchObjectSnapshot Snap2 = QuickWatchReflection::CaptureObjectSnapshot(A, TEXT("After"));
	const FQuickWatchObjectDiffResult SnapDiff = QuickWatchReflection::CompareSnapshots(Snap1, Snap2);
	TestEqual(TEXT("Snapshot diff count"), SnapDiff.DifferentCount, 1);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FQuickWatchFunctionBrowserTest,
	"QuickWatch.Functions.BrowserIntrospection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FQuickWatchFunctionBrowserTest::RunTest(const FString& Parameters)
{
	TArray<FQuickWatchFunctionInfo> Funcs;
	QuickWatchReflection::EnumerateClassFunctions(UQuickWatchTestObject::StaticClass(), Funcs, false);

	bool bFoundReset = false;
	bool bFoundGetter = false;
	for (const FQuickWatchFunctionInfo& F : Funcs)
	{
		if (F.FunctionName == TEXT("ResetHealth"))
		{
			bFoundReset = true;
			TestTrue(TEXT("ResetHealth zero-param callable"), F.bIsZeroParamCallable);
		}
		else if (F.FunctionName == TEXT("GetHealthPercent"))
		{
			bFoundGetter = true;
			TestEqual(TEXT("Return type float"), F.ReturnTypeName, TEXT("float"));
		}
	}

	TestTrue(TEXT("Found ResetHealth"), bFoundReset);
	TestTrue(TEXT("Found GetHealthPercent"), bFoundGetter);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FQuickWatchSessionSerializationTest,
	"QuickWatch.Session.JsonSerializationLoadAndReport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FQuickWatchSessionSerializationTest::RunTest(const FString& Parameters)
{
	FQuickWatchSessionData Src;
	Src.Metadata.SessionId = TEXT("TEST123");
	Src.Metadata.SessionName = TEXT("UnitTestSession");
	Src.Metadata.EngineVersion = TEXT("5.8.0");
	Src.Metadata.ProjectName = TEXT("TestProj");
	Src.Metadata.WorldName = TEXT("TestMap");
	Src.Metadata.DurationSeconds = 12.5;
	Src.Metadata.TotalEventsCaptured = 2;

	FQuickWatchTimelineEvent Ev1;
	Ev1.EventId = 1;
	Ev1.EventType = EQuickWatchTimelineEventType::VariableChange;
	Ev1.SourceKind = EQuickWatchEventSource::Sampled;
	Ev1.ObjectName = TEXT("Player_0");
	Ev1.PropertyOrFunction = TEXT("Health");
	Ev1.PreviousValue = TEXT("100.00");
	Ev1.CurrentValue = TEXT("75.00");
	Src.TimelineEvents.Add(Ev1);

	FQuickWatchTimelineEvent Ev2;
	Ev2.EventId = 2;
	Ev2.EventType = EQuickWatchTimelineEventType::Bookmark;
	Ev2.SourceKind = EQuickWatchEventSource::Instrumented;
	Ev2.Message = TEXT("Boss phase 2");
	Src.TimelineEvents.Add(Ev2);

	FString JsonStr;
	TestTrue(TEXT("Export JSON"), QuickWatchSession::ExportSessionToJsonString(Src, JsonStr));
	TestFalse(TEXT("JSON non-empty"), JsonStr.IsEmpty());

	FQuickWatchSessionData Loaded;
	FString Err;
	TestTrue(TEXT("Load JSON"), QuickWatchSession::LoadSessionFromJsonString(JsonStr, Loaded, Err));
	TestEqual(TEXT("Session name round-trip"), Loaded.Metadata.SessionName, TEXT("UnitTestSession"));
	TestEqual(TEXT("Timeline event count round-trip"), Loaded.TimelineEvents.Num(), 2);
	TestEqual(TEXT("SourceKind Sampled preserved"), Loaded.TimelineEvents[0].SourceKind, EQuickWatchEventSource::Sampled);
	TestEqual(TEXT("SourceKind Instrumented preserved"), Loaded.TimelineEvents[1].SourceKind, EQuickWatchEventSource::Instrumented);

	const FString Report = QuickWatchSession::GenerateMarkdownReport(Loaded);
	TestTrue(TEXT("Report contains session title"), Report.Contains(TEXT("UnitTestSession")));
	TestTrue(TEXT("Report contains bookmark"), Report.Contains(TEXT("Boss phase 2")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FQuickWatchPerformanceScalingTest,
	"QuickWatch.Performance.ReflectionScaling",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FQuickWatchPerformanceScalingTest::RunTest(const FString& Parameters)
{
	UQuickWatchTestObject* Obj = NewObject<UQuickWatchTestObject>();
	TArray<FString> Segments;
	QuickWatchReflection::ParsePathSegments(FName(TEXT("Health")), Segments);

	const double Start = FPlatformTime::Seconds();
	FQuickWatchTypedValue Val;
	for (int32 Iter = 0; Iter < 1000; ++Iter)
	{
		QuickWatchReflection::ReadTypedValueBySegments(Obj, Segments, Val, 2);
	}
	const double ElapsedMs = (FPlatformTime::Seconds() - Start) * 1000.0;

	AddInfo(FString::Printf(TEXT("1,000 typed property reads completed in %.3f ms"), ElapsedMs));
	TestTrue(TEXT("1000 reads under 50ms budget"), ElapsedMs < 50.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
