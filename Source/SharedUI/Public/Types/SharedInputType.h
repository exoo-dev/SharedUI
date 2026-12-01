// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "SharedInputType.generated.h"

UENUM(BlueprintType)
enum class ESharedInputType : uint8
{
	MouseAndKeyboard UMETA(DisplayName = "Mouse and Keyboard"),
	Gamepad UMETA(DisplayName = "Gamepad")
};
