// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Types/SharedInputPolicy.h"
#include "UObject/SoftObjectPtr.h"
#include "SharedUIDeveloperSettings.generated.h"

class USharedUIInputConfig;
class UUserWidget;

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Shared UI"))
class SHAREDUI_API USharedUIDeveloperSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Gameplay HUD root used when the game has not selected a more specific class. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "HUD")
	TSoftClassPtr<UUserWidget> DefaultGameplayHUDClass;

	/** Input rules used by Shared UI Input Components without a per-controller override. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Input")
	TSoftObjectPtr<USharedUIInputConfig> DefaultInputConfig;

	/** Fallback policy used when no menu is active and the HUD does not provide one. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Input")
	FSharedInputPolicy DefaultGameplayInputPolicy;

	/** Minimum absolute gamepad-axis value accepted as an intentional input-type change. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Input Type Detection", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GamepadAnalogThreshold = 0.2f;

	/** Minimum net physical mouse displacement, in Slate units, required to select keyboard/mouse. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Input Type Detection", meta = (ClampMin = "0.0"))
	float MouseMoveThreshold = 4.0f;

	/**
	 * Whether Tab and Shift+Tab perform Slate Next/Previous focus navigation.
	 * Disable this when Tab can be bound to an Enhanced Input menu action.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Navigation")
	bool bEnableTabNavigation = false;

	/** Widget rendered by the game viewport while a gamepad software cursor is active. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Software Cursor")
	TSoftClassPtr<UUserWidget> SoftwareCursorWidgetClass;

	/** Cursor acceleration in Slate units per second squared. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Software Cursor", meta = (ClampMin = "0.0"))
	float SoftwareCursorAcceleration = 1000.0f;

	/** Maximum cursor speed in Slate units per second. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Software Cursor", meta = (ClampMin = "0.0"))
	float SoftwareCursorMaxSpeed = 1500.0f;

	/** Radial dead zone applied before cursor motion begins. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Software Cursor", meta = (ClampMin = "0.0", ClampMax = "0.99"))
	float SoftwareCursorDeadZone = 0.15f;

	/** Speed multiplier applied while the cursor is over an interactable widget. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Software Cursor", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SoftwareCursorHoverSlowdown = 0.5f;

	/** Accelerate toward maximum speed instead of mapping stick pressure directly to speed. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Software Cursor")
	bool bUseSoftwareCursorAcceleration = true;

	virtual FName GetCategoryName() const override;
};
