// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "QuickWatchTypes.h"

namespace QuickWatchSession
{
	QUICKWATCH_API FString GetSessionsDirectory();
	QUICKWATCH_API FString GetSettingsFilePath();

	// Versioned JSON Schema v2.0 serialization & deserialization (never serializes raw UObject pointers)
	QUICKWATCH_API bool ExportSessionToJsonString(const FQuickWatchSessionData& Session, FString& OutJsonString);
	QUICKWATCH_API bool ExportSessionToFile(const FQuickWatchSessionData& Session, const FString& FilePath);
	QUICKWATCH_API bool LoadSessionFromJsonString(const FString& JsonString, FQuickWatchSessionData& OutSession, FString& OutError);
	QUICKWATCH_API bool LoadSessionFromFile(const FString& FilePath, FQuickWatchSessionData& OutSession, FString& OutError);

	// Human-readable Markdown debug report generation
	QUICKWATCH_API FString GenerateMarkdownReport(const FQuickWatchSessionData& Session);
	QUICKWATCH_API bool ExportMarkdownReportToFile(const FQuickWatchSessionData& Session, const FString& FilePath);

	// Session-to-session comparison summary
	QUICKWATCH_API FString CompareSessionsReport(const FQuickWatchSessionData& Left, const FQuickWatchSessionData& Right);

	// Export numeric graph series or function history to CSV
	QUICKWATCH_API FString ExportNumericSeriesToCsv(const FString& Label, const FQuickWatchNumericSeries& Series);
	QUICKWATCH_API FString ExportFunctionHistoryToCsv(const TArray<FQuickWatchFunctionCallRecord>& Records);

	// List saved session files on disk
	QUICKWATCH_API void ListSavedSessionFiles(TArray<FString>& OutFilePaths);

	// Settings persistence (Config/QuickWatch/Settings.json)
	QUICKWATCH_API bool LoadSettings(FQuickWatchSettings& OutSettings);
	QUICKWATCH_API bool SaveSettings(const FQuickWatchSettings& InSettings);
}
