// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Types/SharedGamepadCursorMode.h"
#include "Types/SharedInputMode.h"
#include "SharedInputPolicy.generated.h"

USTRUCT(BlueprintType)
struct FSharedInputPolicy
{
	GENERATED_BODY()

	/** How input is routed between gameplay and the UI while this policy is effective. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input Policy")
	ESharedInputMode InputMode = ESharedInputMode::GameOnly;

	/** Whether keyboard/mouse input displays a cursor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input Policy")
	bool bShowCursor = false;

	/** Whether a gamepad cursor is enabled and which thumbstick exclusively controls it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input Policy")
	ESharedGamepadCursorMode GamepadCursorMode = ESharedGamepadCursorMode::Disabled;
	
	/** Whether the mouse cursor is confined to the game viewport bounds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input Policy")
	bool bLockMouseToViewport = true;

	/** Whether the cursor is hidden while the viewport is capturing the mouse (click, drag). Only affect GameAndUI input mode. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input Policy")
	bool bHideCursorDuringCapture = true;

	/** Prevents gameplay look input. No effect in UIOnly, where gameplay input is already blocked.  */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input Policy")
	bool bIgnoreLookInput = false;

	/** Prevents gameplay movement input. No effect in UIOnly, where gameplay input is already blocked. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input Policy")
	bool bIgnoreMoveInput = false;
};
