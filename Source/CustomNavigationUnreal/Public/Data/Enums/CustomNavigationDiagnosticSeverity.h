// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "CustomNavigationDiagnosticSeverity.generated.h"

UENUM(BlueprintType)
enum class ECustomNavDiagnosticSeverity : uint8
{
	Info,
	Warning,
	Error,
};
