// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#include "QuickWatchSession.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace QuickWatchSession
{
	FString GetSessionsDirectory()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("QuickWatch"), TEXT("Sessions"));
	}

	FString GetSettingsFilePath()
	{
		return FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("QuickWatch"), TEXT("Settings.json"));
	}

	static FString EventTypeToString(EQuickWatchTimelineEventType Type)
	{
		switch (Type)
		{
		case EQuickWatchTimelineEventType::VariableChange: return TEXT("VariableChange");
		case EQuickWatchTimelineEventType::FunctionCall: return TEXT("FunctionCall");
		case EQuickWatchTimelineEventType::WatchpointTriggered: return TEXT("WatchpointTriggered");
		case EQuickWatchTimelineEventType::DeveloperEvent: return TEXT("DeveloperEvent");
		case EQuickWatchTimelineEventType::ObjectLifecycle: return TEXT("ObjectLifecycle");
		case EQuickWatchTimelineEventType::RpcEvent: return TEXT("RpcEvent");
		case EQuickWatchTimelineEventType::Bookmark: return TEXT("Bookmark");
		default: return TEXT("Unknown");
		}
	}

	static EQuickWatchTimelineEventType StringToEventType(const FString& Str)
	{
		if (Str == TEXT("FunctionCall")) return EQuickWatchTimelineEventType::FunctionCall;
		if (Str == TEXT("WatchpointTriggered")) return EQuickWatchTimelineEventType::WatchpointTriggered;
		if (Str == TEXT("DeveloperEvent")) return EQuickWatchTimelineEventType::DeveloperEvent;
		if (Str == TEXT("ObjectLifecycle")) return EQuickWatchTimelineEventType::ObjectLifecycle;
		if (Str == TEXT("RpcEvent")) return EQuickWatchTimelineEventType::RpcEvent;
		if (Str == TEXT("Bookmark")) return EQuickWatchTimelineEventType::Bookmark;
		return EQuickWatchTimelineEventType::VariableChange;
	}

	static FString EventSourceToString(EQuickWatchEventSource Source)
	{
		return Source == EQuickWatchEventSource::Instrumented ? TEXT("Instrumented") : TEXT("Sampled");
	}

	static EQuickWatchEventSource StringToEventSource(const FString& Str)
	{
		return Str == TEXT("Instrumented") ? EQuickWatchEventSource::Instrumented : EQuickWatchEventSource::Sampled;
	}

	bool ExportSessionToJsonString(const FQuickWatchSessionData& Session, FString& OutJsonString)
	{
		TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();

		// Metadata
		TSharedRef<FJsonObject> MetaObj = MakeShared<FJsonObject>();
		MetaObj->SetStringField(TEXT("schemaVersion"), Session.Metadata.SchemaVersion);
		MetaObj->SetStringField(TEXT("sessionId"), Session.Metadata.SessionId);
		MetaObj->SetStringField(TEXT("sessionName"), Session.Metadata.SessionName);
		MetaObj->SetStringField(TEXT("engineVersion"), Session.Metadata.EngineVersion);
		MetaObj->SetStringField(TEXT("projectName"), Session.Metadata.ProjectName);
		MetaObj->SetStringField(TEXT("worldName"), Session.Metadata.WorldName);
		MetaObj->SetStringField(TEXT("startTimeIso"), Session.Metadata.StartTimeIso);
		MetaObj->SetNumberField(TEXT("durationSeconds"), Session.Metadata.DurationSeconds);
		MetaObj->SetNumberField(TEXT("totalEventsCaptured"), Session.Metadata.TotalEventsCaptured);
		MetaObj->SetNumberField(TEXT("totalEventsDropped"), Session.Metadata.TotalEventsDropped);
		Root->SetObjectField(TEXT("metadata"), MetaObj);

		// Observed Objects (safe descriptors only)
		TArray<TSharedPtr<FJsonValue>> ObjArr;
		for (const FQuickWatchObjectDescriptor& Desc : Session.ObservedObjects)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("sessionObjectId"), static_cast<double>(Desc.SessionObjectId));
			O->SetStringField(TEXT("objectName"), Desc.ObjectName);
			O->SetStringField(TEXT("displayLabel"), Desc.DisplayLabel);
			O->SetStringField(TEXT("className"), Desc.ClassName);
			O->SetStringField(TEXT("outerName"), Desc.OuterName);
			O->SetStringField(TEXT("objectPath"), Desc.ObjectPath);
			O->SetStringField(TEXT("worldName"), Desc.WorldName);
			O->SetStringField(TEXT("netRole"), Desc.NetRoleText);
			O->SetBoolField(TEXT("hasAuthority"), Desc.bHasAuthority);
			O->SetBoolField(TEXT("isLocallyControlled"), Desc.bIsLocallyControlled);
			ObjArr.Add(MakeShared<FJsonValueObject>(O));
		}
		Root->SetArrayField(TEXT("observedObjects"), ObjArr);

		// Timeline Events
		TArray<TSharedPtr<FJsonValue>> EventsArr;
		for (const FQuickWatchTimelineEvent& Ev : Session.TimelineEvents)
		{
			TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetNumberField(TEXT("eventId"), static_cast<double>(Ev.EventId));
			E->SetNumberField(TEXT("timestampSeconds"), Ev.TimestampSeconds);
			E->SetNumberField(TEXT("sessionRelativeSeconds"), Ev.SessionRelativeSeconds);
			E->SetStringField(TEXT("eventType"), EventTypeToString(Ev.EventType));
			E->SetStringField(TEXT("sourceKind"), EventSourceToString(Ev.SourceKind));
			E->SetNumberField(TEXT("objectId"), static_cast<double>(Ev.ObjectId));
			E->SetStringField(TEXT("objectName"), Ev.ObjectName);
			E->SetStringField(TEXT("className"), Ev.ClassName);
			E->SetStringField(TEXT("propertyOrFunction"), Ev.PropertyOrFunction);
			E->SetStringField(TEXT("previousValue"), Ev.PreviousValue);
			E->SetStringField(TEXT("currentValue"), Ev.CurrentValue);
			E->SetStringField(TEXT("message"), Ev.Message);
			E->SetStringField(TEXT("category"), Ev.Category);
			E->SetNumberField(TEXT("durationMs"), Ev.DurationMs);
			EventsArr.Add(MakeShared<FJsonValueObject>(E));
		}
		Root->SetArrayField(TEXT("timelineEvents"), EventsArr);

		// Function Summaries
		TArray<TSharedPtr<FJsonValue>> FnSumArr;
		for (const FQuickWatchFunctionMonitorEntry& Fn : Session.FunctionSummaries)
		{
			TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
			F->SetStringField(TEXT("functionName"), Fn.FunctionName);
			F->SetStringField(TEXT("owningClassName"), Fn.OwningClassName);
			F->SetNumberField(TEXT("invocationCount"), static_cast<double>(Fn.InvocationCount));
			F->SetNumberField(TEXT("avgDurationMs"), Fn.GetAverageDurationMs());
			F->SetNumberField(TEXT("maxDurationMs"), Fn.MaxDurationMs);
			F->SetNumberField(TEXT("lastDurationMs"), Fn.LastDurationMs);
			F->SetNumberField(TEXT("totalDurationMs"), Fn.TotalDurationMs);
			FnSumArr.Add(MakeShared<FJsonValueObject>(F));
		}
		Root->SetArrayField(TEXT("functionSummaries"), FnSumArr);

		// Snapshots
		TArray<TSharedPtr<FJsonValue>> SnapArr;
		for (const FQuickWatchObjectSnapshot& Snap : Session.Snapshots)
		{
			TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();
			S->SetNumberField(TEXT("snapshotId"), static_cast<double>(Snap.SnapshotId));
			S->SetStringField(TEXT("snapshotName"), Snap.SnapshotName);
			S->SetNumberField(TEXT("capturedTimestamp"), Snap.CapturedTimestamp);
			S->SetStringField(TEXT("objectName"), Snap.ObjectDesc.ObjectName);
			S->SetStringField(TEXT("className"), Snap.ObjectDesc.ClassName);

			TSharedRef<FJsonObject> PropsObj = MakeShared<FJsonObject>();
			for (const TPair<FString, FQuickWatchSnapshotProperty>& Pair : Snap.Properties)
			{
				PropsObj->SetStringField(Pair.Key, Pair.Value.FormattedValue);
			}
			S->SetObjectField(TEXT("properties"), PropsObj);
			SnapArr.Add(MakeShared<FJsonValueObject>(S));
		}
		Root->SetArrayField(TEXT("snapshots"), SnapArr);

		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutJsonString);
		return FJsonSerializer::Serialize(Root, Writer);
	}

	bool ExportSessionToFile(const FQuickWatchSessionData& Session, const FString& FilePath)
	{
		FString JsonText;
		if (!ExportSessionToJsonString(Session, JsonText))
		{
			return false;
		}
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(FilePath), true);
		return FFileHelper::SaveStringToFile(JsonText, *FilePath);
	}

	bool LoadSessionFromJsonString(const FString& JsonString, FQuickWatchSessionData& OutSession, FString& OutError)
	{
		OutSession = FQuickWatchSessionData();
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			OutError = TEXT("Failed to parse QuickWatch session JSON.");
			return false;
		}

		const TSharedPtr<FJsonObject>* MetaObj = nullptr;
		if (Root->TryGetObjectField(TEXT("metadata"), MetaObj) && MetaObj && MetaObj->IsValid())
		{
			(*MetaObj)->TryGetStringField(TEXT("schemaVersion"), OutSession.Metadata.SchemaVersion);
			(*MetaObj)->TryGetStringField(TEXT("sessionId"), OutSession.Metadata.SessionId);
			(*MetaObj)->TryGetStringField(TEXT("sessionName"), OutSession.Metadata.SessionName);
			(*MetaObj)->TryGetStringField(TEXT("engineVersion"), OutSession.Metadata.EngineVersion);
			(*MetaObj)->TryGetStringField(TEXT("projectName"), OutSession.Metadata.ProjectName);
			(*MetaObj)->TryGetStringField(TEXT("worldName"), OutSession.Metadata.WorldName);
			(*MetaObj)->TryGetStringField(TEXT("startTimeIso"), OutSession.Metadata.StartTimeIso);
			(*MetaObj)->TryGetNumberField(TEXT("durationSeconds"), OutSession.Metadata.DurationSeconds);
			(*MetaObj)->TryGetNumberField(TEXT("totalEventsCaptured"), OutSession.Metadata.TotalEventsCaptured);
			(*MetaObj)->TryGetNumberField(TEXT("totalEventsDropped"), OutSession.Metadata.TotalEventsDropped);
		}

		const TArray<TSharedPtr<FJsonValue>>* ObjArr = nullptr;
		if (Root->TryGetArrayField(TEXT("observedObjects"), ObjArr) && ObjArr)
		{
			for (const TSharedPtr<FJsonValue>& Val : *ObjArr)
			{
				const TSharedPtr<FJsonObject>* O = nullptr;
				if (!Val.IsValid() || !Val->TryGetObject(O) || !O || !O->IsValid()) continue;
				FQuickWatchObjectDescriptor Desc;
				double ObjIdNum = 0.0;
				if ((*O)->TryGetNumberField(TEXT("sessionObjectId"), ObjIdNum)) Desc.SessionObjectId = static_cast<uint32>(ObjIdNum);
				(*O)->TryGetStringField(TEXT("objectName"), Desc.ObjectName);
				(*O)->TryGetStringField(TEXT("displayLabel"), Desc.DisplayLabel);
				(*O)->TryGetStringField(TEXT("className"), Desc.ClassName);
				(*O)->TryGetStringField(TEXT("outerName"), Desc.OuterName);
				(*O)->TryGetStringField(TEXT("objectPath"), Desc.ObjectPath);
				(*O)->TryGetStringField(TEXT("worldName"), Desc.WorldName);
				(*O)->TryGetStringField(TEXT("netRole"), Desc.NetRoleText);
				(*O)->TryGetBoolField(TEXT("hasAuthority"), Desc.bHasAuthority);
				(*O)->TryGetBoolField(TEXT("isLocallyControlled"), Desc.bIsLocallyControlled);
				OutSession.ObservedObjects.Add(MoveTemp(Desc));
			}
		}

		const TArray<TSharedPtr<FJsonValue>>* EventsArr = nullptr;
		if (Root->TryGetArrayField(TEXT("timelineEvents"), EventsArr) && EventsArr)
		{
			for (const TSharedPtr<FJsonValue>& Val : *EventsArr)
			{
				const TSharedPtr<FJsonObject>* E = nullptr;
				if (!Val.IsValid() || !Val->TryGetObject(E) || !E || !E->IsValid()) continue;
				FQuickWatchTimelineEvent Ev;
				double NumTmp = 0.0;
				if ((*E)->TryGetNumberField(TEXT("eventId"), NumTmp)) Ev.EventId = static_cast<uint64>(NumTmp);
				(*E)->TryGetNumberField(TEXT("timestampSeconds"), Ev.TimestampSeconds);
				(*E)->TryGetNumberField(TEXT("sessionRelativeSeconds"), Ev.SessionRelativeSeconds);
				FString TypeStr, SourceStr;
				if ((*E)->TryGetStringField(TEXT("eventType"), TypeStr)) Ev.EventType = StringToEventType(TypeStr);
				if ((*E)->TryGetStringField(TEXT("sourceKind"), SourceStr)) Ev.SourceKind = StringToEventSource(SourceStr);
				if ((*E)->TryGetNumberField(TEXT("objectId"), NumTmp)) Ev.ObjectId = static_cast<uint32>(NumTmp);
				(*E)->TryGetStringField(TEXT("objectName"), Ev.ObjectName);
				(*E)->TryGetStringField(TEXT("className"), Ev.ClassName);
				(*E)->TryGetStringField(TEXT("propertyOrFunction"), Ev.PropertyOrFunction);
				(*E)->TryGetStringField(TEXT("previousValue"), Ev.PreviousValue);
				(*E)->TryGetStringField(TEXT("currentValue"), Ev.CurrentValue);
				(*E)->TryGetStringField(TEXT("message"), Ev.Message);
				(*E)->TryGetStringField(TEXT("category"), Ev.Category);
				(*E)->TryGetNumberField(TEXT("durationMs"), Ev.DurationMs);
				OutSession.TimelineEvents.Add(MoveTemp(Ev));
			}
		}

		const TArray<TSharedPtr<FJsonValue>>* FnArr = nullptr;
		if (Root->TryGetArrayField(TEXT("functionSummaries"), FnArr) && FnArr)
		{
			for (const TSharedPtr<FJsonValue>& Val : *FnArr)
			{
				const TSharedPtr<FJsonObject>* F = nullptr;
				if (!Val.IsValid() || !Val->TryGetObject(F) || !F || !F->IsValid()) continue;
				FQuickWatchFunctionMonitorEntry Fn;
				double NumTmp = 0.0;
				(*F)->TryGetStringField(TEXT("functionName"), Fn.FunctionName);
				(*F)->TryGetStringField(TEXT("owningClassName"), Fn.OwningClassName);
				if ((*F)->TryGetNumberField(TEXT("invocationCount"), NumTmp)) Fn.InvocationCount = static_cast<uint64>(NumTmp);
				(*F)->TryGetNumberField(TEXT("maxDurationMs"), Fn.MaxDurationMs);
				(*F)->TryGetNumberField(TEXT("lastDurationMs"), Fn.LastDurationMs);
				(*F)->TryGetNumberField(TEXT("totalDurationMs"), Fn.TotalDurationMs);
				OutSession.FunctionSummaries.Add(MoveTemp(Fn));
			}
		}

		return true;
	}

	bool LoadSessionFromFile(const FString& FilePath, FQuickWatchSessionData& OutSession, FString& OutError)
	{
		FString JsonText;
		if (!FFileHelper::LoadFileToString(JsonText, *FilePath))
		{
			OutError = FString::Printf(TEXT("Could not read file: %s"), *FilePath);
			return false;
		}
		return LoadSessionFromJsonString(JsonText, OutSession, OutError);
	}

	FString GenerateMarkdownReport(const FQuickWatchSessionData& Session)
	{
		FString Md;
		Md += FString::Printf(TEXT("# QuickWatch Debug Report: %s\n\n"), *Session.Metadata.SessionName);
		Md += TEXT("## Session Details\n");
		Md += FString::Printf(TEXT("- **Session ID:** `%s`\n"), *Session.Metadata.SessionId);
		Md += FString::Printf(TEXT("- **Engine Version:** %s\n"), *Session.Metadata.EngineVersion);
		Md += FString::Printf(TEXT("- **Project:** %s\n"), *Session.Metadata.ProjectName);
		Md += FString::Printf(TEXT("- **World:** %s\n"), *Session.Metadata.WorldName);
		Md += FString::Printf(TEXT("- **Started (UTC):** %s\n"), *Session.Metadata.StartTimeIso);
		Md += FString::Printf(TEXT("- **Duration:** %.2f s\n"), Session.Metadata.DurationSeconds);
		Md += FString::Printf(TEXT("- **Events Captured / Dropped:** %d / %d\n\n"), Session.Metadata.TotalEventsCaptured, Session.Metadata.TotalEventsDropped);

		Md += FString::Printf(TEXT("## Observed Objects (%d)\n"), Session.ObservedObjects.Num());
		for (const FQuickWatchObjectDescriptor& Desc : Session.ObservedObjects)
		{
			Md += FString::Printf(TEXT("- **%s** (`%s`) | Role: %s | Authority: %s\n"),
				*Desc.DisplayLabel, *Desc.ClassName,
				Desc.NetRoleText.IsEmpty() ? TEXT("N/A") : *Desc.NetRoleText,
				Desc.bHasAuthority ? TEXT("True") : TEXT("False"));
		}
		Md += TEXT("\n");

		// Bookmarks
		TArray<const FQuickWatchTimelineEvent*> Bookmarks;
		TArray<const FQuickWatchTimelineEvent*> Watchpoints;
		for (const FQuickWatchTimelineEvent& Ev : Session.TimelineEvents)
		{
			if (Ev.EventType == EQuickWatchTimelineEventType::Bookmark) Bookmarks.Add(&Ev);
			else if (Ev.EventType == EQuickWatchTimelineEventType::WatchpointTriggered) Watchpoints.Add(&Ev);
		}

		Md += FString::Printf(TEXT("## Bookmarks (%d)\n"), Bookmarks.Num());
		for (const FQuickWatchTimelineEvent* Ev : Bookmarks)
		{
			Md += FString::Printf(TEXT("- **[+%.2fs]** %s\n"), Ev->SessionRelativeSeconds, *Ev->Message);
		}
		Md += TEXT("\n");

		Md += FString::Printf(TEXT("## Triggered Watchpoints (%d)\n"), Watchpoints.Num());
		for (const FQuickWatchTimelineEvent* Ev : Watchpoints)
		{
			Md += FString::Printf(TEXT("- **[+%.2fs]** `%s.%s` = `%s` — %s\n"),
				Ev->SessionRelativeSeconds, *Ev->ObjectName, *Ev->PropertyOrFunction, *Ev->CurrentValue, *Ev->Message);
		}
		Md += TEXT("\n");

		Md += FString::Printf(TEXT("## Function Monitoring Summary (%d)\n"), Session.FunctionSummaries.Num());
		if (Session.FunctionSummaries.Num() > 0)
		{
			Md += TEXT("| Class | Function | Calls | Avg (ms) | Max (ms) | Last (ms) |\n");
			Md += TEXT("|---|---|---:|---:|---:|---:|\n");
			for (const FQuickWatchFunctionMonitorEntry& Fn : Session.FunctionSummaries)
			{
				Md += FString::Printf(TEXT("| %s | %s | %llu | %.3f | %.3f | %.3f |\n"),
					*Fn.OwningClassName, *Fn.FunctionName, Fn.InvocationCount,
					Fn.GetAverageDurationMs(), Fn.MaxDurationMs, Fn.LastDurationMs);
			}
			Md += TEXT("\n");
		}

		Md += FString::Printf(TEXT("## State Change & Event Timeline (Last %d of %d)\n"),
			FMath::Min(Session.TimelineEvents.Num(), 200), Session.TimelineEvents.Num());
		const int32 StartIdx = FMath::Max(0, Session.TimelineEvents.Num() - 200);
		for (int32 Idx = StartIdx; Idx < Session.TimelineEvents.Num(); ++Idx)
		{
			const FQuickWatchTimelineEvent& Ev = Session.TimelineEvents[Idx];
			Md += FString::Printf(TEXT("- `[+%.2fs]` `[%s]` **%s** `%s.%s`: `%s` -> `%s` %s\n"),
				Ev.SessionRelativeSeconds,
				*EventSourceToString(Ev.SourceKind),
				*EventTypeToString(Ev.EventType),
				*Ev.ObjectName,
				*Ev.PropertyOrFunction,
				*Ev.PreviousValue,
				*Ev.CurrentValue,
				*Ev.Message);
		}

		return Md;
	}

	bool ExportMarkdownReportToFile(const FQuickWatchSessionData& Session, const FString& FilePath)
	{
		const FString Report = GenerateMarkdownReport(Session);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(FilePath), true);
		return FFileHelper::SaveStringToFile(Report, *FilePath);
	}

	FString CompareSessionsReport(const FQuickWatchSessionData& Left, const FQuickWatchSessionData& Right)
	{
		FString Out;
		Out += FString::Printf(TEXT("Session Comparison: '%s' vs '%s'\n"), *Left.Metadata.SessionName, *Right.Metadata.SessionName);
		Out += FString::Printf(TEXT("  Duration:       %.2fs  vs  %.2fs\n"), Left.Metadata.DurationSeconds, Right.Metadata.DurationSeconds);
		Out += FString::Printf(TEXT("  Events:         %d  vs  %d\n"), Left.TimelineEvents.Num(), Right.TimelineEvents.Num());
		Out += FString::Printf(TEXT("  Objects:        %d  vs  %d\n"), Left.ObservedObjects.Num(), Right.ObservedObjects.Num());
		Out += FString::Printf(TEXT("  Monitored Fns:  %d  vs  %d\n"), Left.FunctionSummaries.Num(), Right.FunctionSummaries.Num());

		TMap<FString, const FQuickWatchFunctionMonitorEntry*> LeftFns;
		for (const auto& F : Left.FunctionSummaries) LeftFns.Add(F.OwningClassName + TEXT("::") + F.FunctionName, &F);

		for (const auto& RF : Right.FunctionSummaries)
		{
			const FString Key = RF.OwningClassName + TEXT("::") + RF.FunctionName;
			if (const FQuickWatchFunctionMonitorEntry** LF = LeftFns.Find(Key))
			{
				const double DeltaAvg = RF.GetAverageDurationMs() - (*LF)->GetAverageDurationMs();
				Out += FString::Printf(TEXT("  Fn %s: Calls %llu -> %llu | Avg %.3fms -> %.3fms (%+.3fms)\n"),
					*Key, (*LF)->InvocationCount, RF.InvocationCount,
					(*LF)->GetAverageDurationMs(), RF.GetAverageDurationMs(), DeltaAvg);
			}
		}

		return Out;
	}

	FString ExportNumericSeriesToCsv(const FString& Label, const FQuickWatchNumericSeries& Series)
	{
		FString Csv = FString::Printf(TEXT("TimestampSeconds,%s\n"), *Label);
		for (const FQuickWatchNumericSample& S : Series.Samples)
		{
			Csv += FString::Printf(TEXT("%.6f,%.6f\n"), S.Timestamp, S.Value);
		}
		return Csv;
	}

	FString ExportFunctionHistoryToCsv(const TArray<FQuickWatchFunctionCallRecord>& Records)
	{
		FString Csv = TEXT("RecordId,TimestampSeconds,ClassName,FunctionName,ObjectName,DurationMs,IsSlow,Inputs,Outputs,Return\n");
		for (const FQuickWatchFunctionCallRecord& R : Records)
		{
			Csv += FString::Printf(TEXT("%llu,%.6f,\"%s\",\"%s\",\"%s\",%.4f,%s,\"%s\",\"%s\",\"%s\"\n"),
				R.RecordId, R.TimestampSeconds, *R.OwningClassName, *R.FunctionName, *R.TargetObjectName,
				R.DurationMs, R.bIsSlow ? TEXT("true") : TEXT("false"),
				*R.InputsSummary.Replace(TEXT("\""), TEXT("'")),
				*R.OutputsSummary.Replace(TEXT("\""), TEXT("'")),
				*R.ReturnValueSummary.Replace(TEXT("\""), TEXT("'")));
		}
		return Csv;
	}

	void ListSavedSessionFiles(TArray<FString>& OutFilePaths)
	{
		OutFilePaths.Reset();
		const FString Dir = GetSessionsDirectory();
		TArray<FString> FoundFiles;
		IFileManager::Get().FindFiles(FoundFiles, *FPaths::Combine(Dir, TEXT("*.json")), true, false);
		FoundFiles.Sort([](const FString& A, const FString& B) { return A > B; });
		for (const FString& FileName : FoundFiles)
		{
			OutFilePaths.Add(FPaths::Combine(Dir, FileName));
		}
	}

	bool LoadSettings(FQuickWatchSettings& OutSettings)
	{
		FString JsonText;
		if (!FFileHelper::LoadFileToString(JsonText, *GetSettingsFilePath()))
		{
			return false;
		}

		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			return false;
		}

		double Tmp = 0.0;
		if (Root->TryGetNumberField(TEXT("SamplingHz"), Tmp)) OutSettings.SamplingHz = FMath::Clamp(static_cast<float>(Tmp), 1.0f, 60.0f);
		if (Root->TryGetNumberField(TEXT("NumericPrecision"), Tmp)) OutSettings.NumericPrecision = FMath::Clamp(static_cast<int32>(Tmp), 0, 6);
		if (Root->TryGetNumberField(TEXT("MaxTimelineEvents"), Tmp)) OutSettings.MaxTimelineEvents = FMath::Clamp(static_cast<int32>(Tmp), 100, 50000);
		if (Root->TryGetNumberField(TEXT("MaxFunctionCallHistory"), Tmp)) OutSettings.MaxFunctionCallHistory = FMath::Clamp(static_cast<int32>(Tmp), 100, 20000);
		if (Root->TryGetNumberField(TEXT("MaxGraphSamples"), Tmp)) OutSettings.MaxGraphSamples = FMath::Clamp(static_cast<int32>(Tmp), 60, 5000);
		if (Root->TryGetNumberField(TEXT("MaxRecordingDurationSeconds"), Tmp)) OutSettings.MaxRecordingDurationSeconds = FMath::Clamp(Tmp, 10.0, 3600.0);
		if (Root->TryGetNumberField(TEXT("DefaultSlowFunctionThresholdMs"), Tmp)) OutSettings.DefaultSlowFunctionThresholdMs = FMath::Max(0.01, Tmp);
		Root->TryGetBoolField(TEXT("bRecordLifecycleEvents"), OutSettings.bRecordLifecycleEvents);

		const TSharedPtr<FJsonObject>* OverlayObj = nullptr;
		if (Root->TryGetObjectField(TEXT("Overlay"), OverlayObj) && OverlayObj && OverlayObj->IsValid())
		{
			(*OverlayObj)->TryGetBoolField(TEXT("bOverlayEnabled"), OutSettings.OverlayConfig.bOverlayEnabled);
			if ((*OverlayObj)->TryGetNumberField(TEXT("Corner"), Tmp)) OutSettings.OverlayConfig.Corner = static_cast<EQuickWatchOverlayCorner>(FMath::Clamp(static_cast<int32>(Tmp), 0, 3));
			if ((*OverlayObj)->TryGetNumberField(TEXT("FontSize"), Tmp)) OutSettings.OverlayConfig.FontSize = FMath::Clamp(static_cast<int32>(Tmp), 8, 18);
			if ((*OverlayObj)->TryGetNumberField(TEXT("BackgroundOpacity"), Tmp)) OutSettings.OverlayConfig.BackgroundOpacity = FMath::Clamp(static_cast<float>(Tmp), 0.2f, 1.0f);
			if ((*OverlayObj)->TryGetNumberField(TEXT("RefreshHz"), Tmp)) OutSettings.OverlayConfig.RefreshHz = FMath::Clamp(static_cast<float>(Tmp), 1.0f, 60.0f);
			(*OverlayObj)->TryGetStringField(TEXT("ActiveGroupFilter"), OutSettings.OverlayConfig.ActiveGroupFilter);
			(*OverlayObj)->TryGetStringField(TEXT("ObjectOrClassFilter"), OutSettings.OverlayConfig.ObjectOrClassFilter);
			(*OverlayObj)->TryGetBoolField(TEXT("bShowObjectNames"), OutSettings.OverlayConfig.bShowObjectNames);
			(*OverlayObj)->TryGetBoolField(TEXT("bShowClassNames"), OutSettings.OverlayConfig.bShowClassNames);
			(*OverlayObj)->TryGetBoolField(TEXT("bShowInlineSparklines"), OutSettings.OverlayConfig.bShowInlineSparklines);
		}

		auto LoadChord = [](const TSharedPtr<FJsonObject>& Parent, const TCHAR* FieldName, FQuickWatchKeyChord& OutChord)
		{
			const TSharedPtr<FJsonObject>* ChordObj = nullptr;
			if (Parent->TryGetObjectField(FieldName, ChordObj) && ChordObj && ChordObj->IsValid())
			{
				FString KeyStr;
				if ((*ChordObj)->TryGetStringField(TEXT("Key"), KeyStr))
				{
					OutChord.KeyName = KeyStr.IsEmpty() ? NAME_None : FName(*KeyStr);
				}
				(*ChordObj)->TryGetBoolField(TEXT("Ctrl"), OutChord.bCtrl);
				(*ChordObj)->TryGetBoolField(TEXT("Shift"), OutChord.bShift);
				(*ChordObj)->TryGetBoolField(TEXT("Alt"), OutChord.bAlt);
			}
		};

		const TSharedPtr<FJsonObject>* HotkeysObj = nullptr;
		if (Root->TryGetObjectField(TEXT("Hotkeys"), HotkeysObj) && HotkeysObj && HotkeysObj->IsValid())
		{
			LoadChord(*HotkeysObj, TEXT("ToggleMenu"), OutSettings.ToggleMenuKey);
			LoadChord(*HotkeysObj, TEXT("ToggleCallouts"), OutSettings.ToggleCalloutsKey);
			LoadChord(*HotkeysObj, TEXT("CycleFocus"), OutSettings.CycleFocusKey);
		}
		return true;
	}

	bool SaveSettings(const FQuickWatchSettings& InSettings)
	{
		const FString FilePath = GetSettingsFilePath();
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(FilePath), true);

		TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetNumberField(TEXT("SamplingHz"), InSettings.SamplingHz);
		Root->SetNumberField(TEXT("NumericPrecision"), InSettings.NumericPrecision);
		Root->SetNumberField(TEXT("MaxTimelineEvents"), InSettings.MaxTimelineEvents);
		Root->SetNumberField(TEXT("MaxFunctionCallHistory"), InSettings.MaxFunctionCallHistory);
		Root->SetNumberField(TEXT("MaxGraphSamples"), InSettings.MaxGraphSamples);
		Root->SetNumberField(TEXT("MaxRecordingDurationSeconds"), InSettings.MaxRecordingDurationSeconds);
		Root->SetNumberField(TEXT("DefaultSlowFunctionThresholdMs"), InSettings.DefaultSlowFunctionThresholdMs);
		Root->SetBoolField(TEXT("bRecordLifecycleEvents"), InSettings.bRecordLifecycleEvents);

		TSharedRef<FJsonObject> OverlayObj = MakeShared<FJsonObject>();
		OverlayObj->SetBoolField(TEXT("bOverlayEnabled"), InSettings.OverlayConfig.bOverlayEnabled);
		OverlayObj->SetNumberField(TEXT("Corner"), static_cast<int32>(InSettings.OverlayConfig.Corner));
		OverlayObj->SetNumberField(TEXT("FontSize"), InSettings.OverlayConfig.FontSize);
		OverlayObj->SetNumberField(TEXT("BackgroundOpacity"), InSettings.OverlayConfig.BackgroundOpacity);
		OverlayObj->SetNumberField(TEXT("RefreshHz"), InSettings.OverlayConfig.RefreshHz);
		OverlayObj->SetStringField(TEXT("ActiveGroupFilter"), InSettings.OverlayConfig.ActiveGroupFilter);
		OverlayObj->SetStringField(TEXT("ObjectOrClassFilter"), InSettings.OverlayConfig.ObjectOrClassFilter);
		OverlayObj->SetBoolField(TEXT("bShowObjectNames"), InSettings.OverlayConfig.bShowObjectNames);
		OverlayObj->SetBoolField(TEXT("bShowClassNames"), InSettings.OverlayConfig.bShowClassNames);
		OverlayObj->SetBoolField(TEXT("bShowInlineSparklines"), InSettings.OverlayConfig.bShowInlineSparklines);
		Root->SetObjectField(TEXT("Overlay"), OverlayObj);

		auto MakeChordObj = [](const FQuickWatchKeyChord& Chord) -> TSharedRef<FJsonObject>
		{
			TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
			Obj->SetStringField(TEXT("Key"), Chord.KeyName.IsNone() ? FString() : Chord.KeyName.ToString());
			Obj->SetBoolField(TEXT("Ctrl"), Chord.bCtrl);
			Obj->SetBoolField(TEXT("Shift"), Chord.bShift);
			Obj->SetBoolField(TEXT("Alt"), Chord.bAlt);
			return Obj;
		};

		TSharedRef<FJsonObject> HotkeysObj = MakeShared<FJsonObject>();
		HotkeysObj->SetObjectField(TEXT("ToggleMenu"), MakeChordObj(InSettings.ToggleMenuKey));
		HotkeysObj->SetObjectField(TEXT("ToggleCallouts"), MakeChordObj(InSettings.ToggleCalloutsKey));
		HotkeysObj->SetObjectField(TEXT("CycleFocus"), MakeChordObj(InSettings.CycleFocusKey));
		Root->SetObjectField(TEXT("Hotkeys"), HotkeysObj);

		FString OutputString;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutputString);
		if (!FJsonSerializer::Serialize(Root, Writer))
		{
			return false;
		}
		return FFileHelper::SaveStringToFile(OutputString, *FilePath);
	}
}
