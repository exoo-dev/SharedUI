// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "SharedInputMode.generated.h"

UENUM(BlueprintType)
enum class ESharedInputMode : uint8
{
	GameOnly UMETA(DisplayName = "Game Only"),
	GameAndUI UMETA(DisplayName = "Game and UI"),
	UIOnly UMETA(DisplayName = "UI Only")
};