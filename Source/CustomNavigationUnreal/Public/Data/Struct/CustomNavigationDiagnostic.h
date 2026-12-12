// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationDiagnosticCode.h"
#include "Data/Enums/CustomNavigationDiagnosticSeverity.h"
#include "CustomNavigationDiagnostic.generated.h"

/** One diagnostic entry. Plain data, safe to copy between threads. */
USTRUCT(BlueprintType)
struct CUSTOMNAVIGATIONUNREAL_API FCustomNavDiagnostic
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Navigation")
	ECustomNavDiagnosticSeverity Severity = ECustomNavDiagnosticSeverity::Info;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Navigation")
	ECustomNavDiagnosticCode Code = ECustomNavDiagnosticCode::None;

	/** Pipeline stage, e.g. "Collect", "Validate", "Rasterize", "PolyMesh". */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Navigation")
	FName Stage;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Navigation")
	FString Message;

	/** Source the diagnostic refers to, if any (FCustomNavSourceKey::ToString). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Navigation")
	FString Source;

	/** Triangle index inside the source chunk, or INDEX_NONE. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Navigation")
	int32 TriangleIndex = INDEX_NONE;

	FString ToString() const;
};
