// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationDiagnostic.h"

/**
 * Bounded diagnostic list. After MaxEntries entries further ones are counted but not stored,
 * so a broken mesh with a million bad triangles does not produce a million messages.
 */
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavDiagnostics
{
	static constexpr int32 MaxEntries = 64;

	TArray<FCustomNavDiagnostic> Entries;
	int32 DroppedCount = 0;
	int32 ErrorCount = 0;
	int32 WarningCount = 0;

	void Add(ECustomNavDiagnosticSeverity Severity, ECustomNavDiagnosticCode Code, FName Stage, FString Message,
	         FString Source = FString(), int32 TriangleIndex = INDEX_NONE);
	void Error(ECustomNavDiagnosticCode Code, FName Stage, FString Message, FString Source = FString(), int32 TriangleIndex = INDEX_NONE)
	{
		Add(ECustomNavDiagnosticSeverity::Error, Code, Stage, MoveTemp(Message), MoveTemp(Source), TriangleIndex);
	}
	void Warning(ECustomNavDiagnosticCode Code, FName Stage, FString Message, FString Source = FString(), int32 TriangleIndex = INDEX_NONE)
	{
		Add(ECustomNavDiagnosticSeverity::Warning, Code, Stage, MoveTemp(Message), MoveTemp(Source), TriangleIndex);
	}
	void Append(const FCustomNavDiagnostics& Other);

	bool HasErrors() const { return ErrorCount > 0; }
	bool Contains(ECustomNavDiagnosticCode Code) const;
	/** First error entry, or nullptr. */
	const FCustomNavDiagnostic* FirstError() const;
	/** Multi-line text for logs. */
	FString ToString() const;
};
