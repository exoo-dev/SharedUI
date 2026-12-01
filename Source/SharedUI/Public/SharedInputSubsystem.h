// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "Types/SharedInputSource.h"
#include "Types/SharedInputType.h"
#include "SharedInputSubsystem.generated.h"

class FSharedInputPreProcessor;

/** Broadcasts (to Blueprints) whenever the active input type changes. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSharedInputTypeChanged, ESharedInputType, NewInputType);

/** Broadcasts (to Blueprints) whenever the last input source changes. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSharedInputSourceChanged, ESharedInputSource, NewInputSource);

/** Native event carrying a single physical key/button. */
DECLARE_MULTICAST_DELEGATE_OneParam(FSharedInputPhysicalKeyEvent, const FKey& /*Key*/);

/**
 * Per-local-player subsystem that tracks which input type (keyboard/mouse vs gamepad)
 * is currently in use and surfaces raw physical key press/release notifications.
 *
 * A Slate input pre-processor (FSharedInputPreProcessor) observes device input before any
 * UI consumes it and reports back through this subsystem, which owns the interpreted state.
 */
UCLASS()
class SHAREDUI_API USharedInputSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem Interface
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ End USubsystem Interface

	/** The input type most recently observed for this local player. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Input")
	ESharedInputType GetCurrentInputType() const { return CurrentInputType; }

	/** Whether the active input type is a gamepad. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Input")
	bool IsUsingGamepad() const { return CurrentInputType == ESharedInputType::Gamepad; }

	/** Device behind the most recent press or past-threshold move; tells keyboard navigation apart from the mouse. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Input")
	ESharedInputSource GetLastInputSource() const { return LastInputSource; }

	/** Broadcasts whenever the active input type changes. */
	UPROPERTY(BlueprintAssignable, Category = "SharedUI|Input")
	FSharedInputTypeChanged OnInputTypeChanged;

	/** Broadcasts whenever the last input source changes, e.g. from Keyboard to Pointer. */
	UPROPERTY(BlueprintAssignable, Category = "SharedUI|Input")
	FSharedInputSourceChanged OnLastInputSourceChanged;

	/** Native event fired when a physical input is pressed (before any UI consumes it). */
	FSharedInputPhysicalKeyEvent& OnPhysicalInputPressed() { return PhysicalInputPressedEvent; }

	/** Native event fired when a previously pressed physical input is released. */
	FSharedInputPhysicalKeyEvent& OnPhysicalInputReleased() { return PhysicalInputReleasedEvent; }

	/** Whether the given physical key/button is currently held (as observed by the pre-processor). */
	bool IsPhysicalInputDown(const FKey& Key) const;

	/** Last device ID carried by an accepted gamepad button or analog event. */
	FInputDeviceId GetLastGamepadInputDeviceId() const { return LastGamepadInputDeviceId; }

	/** Supplies a predicate the pre-processor uses to ignore synthetic (analog-cursor) pointer input. */
	void SetSyntheticPointerInputQuery(TFunction<bool()> InQuery) { SyntheticPointerInputQuery = MoveTemp(InQuery); }

	/** Whether an owner is currently dispatching synthetic pointer input (e.g. a software cursor warp). */
	bool IsDispatchingSyntheticPointer() const { return SyntheticPointerInputQuery && SyntheticPointerInputQuery(); }

	/** Records a programmatic cursor warp so a delayed platform pointer event can be ignored. */
	void NotifySyntheticPointerMove(const FVector2D& ScreenPosition);

	/**
	 * Ignores mouse motion briefly, for cursor movement this application caused rather than the player.
	 *
	 * Changing input mode releases mouse capture, and the OS then restores the cursor to its pre-capture
	 * position - which arrives as one large, genuine mouse move. Without this it reads as "the player
	 * switched to mouse" one frame after every gamepad-opened menu.
	 */
	void SuppressMouseMotionDetection();

private:
	// Raw device signals, reported only by the pre-processor. The split is deliberate: the
	// pre-processor observes and interprets nothing, while the subsystem applies the
	// developer-settings thresholds and owns the resulting state.
	friend class FSharedInputPreProcessor;

	/** A gamepad button was pressed: switches to Gamepad and records the device ID. */
	void HandleGamepadButtonInput(FInputDeviceId DeviceId);
	/** A gamepad axis moved: switches to Gamepad only if past the analog threshold. */
	void HandleGamepadAnalogInput(float AbsoluteAnalogValue, FInputDeviceId DeviceId);
	/** A keyboard key: switches to Mouse and Keyboard. */
	void HandleKeyboardInput();
	/** A mouse button or wheel event: switches to Mouse and Keyboard. */
	void HandlePointerInput();
	/** The mouse moved: counts as pointer input only once accumulated motion passes the threshold. */
	void HandleMouseMovement(const FVector2D& CursorDelta);
	/** Relays a raw physical press observed by the pre-processor. */
	void HandlePhysicalInputPressed(const FKey& Key) { PhysicalInputPressedEvent.Broadcast(Key); }
	/** Relays a raw physical release observed by the pre-processor. */
	void HandlePhysicalInputReleased(const FKey& Key) { PhysicalInputReleasedEvent.Broadcast(Key); }

	/** Sets the source and the input type it implies, then broadcasts whichever changed; both are updated first. */
	void SetLastInputSource(ESharedInputSource NewInputSource);

	/** Releases held physical inputs when the application loses focus so no press is left stuck. */
	void HandleApplicationActivationChanged(bool bIsActive);

	ESharedInputType CurrentInputType = ESharedInputType::MouseAndKeyboard;
	ESharedInputSource LastInputSource = ESharedInputSource::Pointer;

	/** Last device ID carried by an accepted gamepad button or analog event. */
	FInputDeviceId LastGamepadInputDeviceId = INPUTDEVICEID_NONE;

	/** Net mouse motion accumulated since the last input-type change, gated by the move threshold. */
	FVector2D AccumulatedMouseDelta = FVector2D::ZeroVector;

	/** Mouse motion arriving before this time is discarded. See SuppressMouseMotionDetection. */
	double SuppressMouseMotionUntilTime = 0.0;

	/** Slate pre-processor doing the raw device observation. Owns no interpreted state. */
	TSharedPtr<FSharedInputPreProcessor> PreProcessor;
	bool bPreProcessorRegistered = false;

	/** Predicate reporting whether synthetic pointer input is currently being dispatched. */
	TFunction<bool()> SyntheticPointerInputQuery;

	FSharedInputPhysicalKeyEvent PhysicalInputPressedEvent;
	FSharedInputPhysicalKeyEvent PhysicalInputReleasedEvent;

	FDelegateHandle ApplicationActivationChangedHandle;
};
