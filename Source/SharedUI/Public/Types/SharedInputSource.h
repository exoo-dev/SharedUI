// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "SharedInputSource.generated.h"

/** Device behind the most recent deliberate input; splits Mouse and Keyboard into its two halves. */
UENUM(BlueprintType)
enum class ESharedInputSource : uint8
{
	Pointer UMETA(DisplayName = "Pointer"),
	Keyboard UMETA(DisplayName = "Keyboard"),
	Gamepad UMETA(DisplayName = "Gamepad")
};
