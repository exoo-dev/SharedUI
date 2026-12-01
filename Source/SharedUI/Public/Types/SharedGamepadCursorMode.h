// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "SharedGamepadCursorMode.generated.h"

UENUM(BlueprintType)
enum class ESharedGamepadCursorMode : uint8
{
	Disabled UMETA(DisplayName = "Disabled"),
	LeftThumbstick UMETA(DisplayName = "Left Thumbstick"),
	RightThumbstick UMETA(DisplayName = "Right Thumbstick")
};