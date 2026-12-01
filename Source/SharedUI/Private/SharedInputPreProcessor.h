// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Framework/Application/IInputProcessor.h"

struct FInputEvent;
class USharedInputSubsystem;

/**
 * Slate input pre-processor that observes device input before any UI has a chance to
 * consume it. It performs no interpretation of its own: every observation is reported
 * back to its owning USharedInputSubsystem, which holds the interpreted state.
 */
class FSharedInputPreProcessor final : public IInputProcessor
{
public:
	explicit FSharedInputPreProcessor(USharedInputSubsystem& InOwner);

	//~ Begin IInputProcessor Interface
	virtual void Tick(float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override;
	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override;
	virtual bool HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override;
	virtual bool HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent) override;
	virtual bool HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& InPointerEvent) override;
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& InPointerEvent) override;
	virtual bool HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& InPointerEvent) override;
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& InPointerEvent) override;
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& SlateApp, const FPointerEvent& InWheelEvent, const FPointerEvent* InGestureEvent) override;
	virtual const TCHAR* GetDebugName() const override { return TEXT("SharedInputPreProcessor"); }
	//~ End IInputProcessor Interface

	/** Returns whether this pre-processor observed a press without a matching release. */
	bool IsPhysicalInputDown(const FKey& Key) const { return PressedInputKeys.Contains(Key); }

	/** Clears stale physical state, reporting releases for held inputs. */
	void ResetPressedInputs();

	/** Records a programmatic cursor warp so a delayed platform event can be ignored. */
	void NotifySyntheticPointerMove(const FVector2D& ScreenPosition);

private:
	struct FPendingSyntheticPointerMove
	{
		FVector2D ScreenPosition = FVector2D::ZeroVector;
		double ExpirationTime = 0.0;
	};

	bool IsRelevantInput(FSlateApplication& SlateApp, const FInputEvent& InputEvent) const;
	bool IsSyntheticPointerEvent(const FPointerEvent& PointerEvent) const;
	bool IsDelayedSyntheticPointerMove(const FPointerEvent& PointerEvent);

	/** The subsystem that owns this pre-processor and holds all interpreted input state. */
	USharedInputSubsystem& Owner;

	TSet<FKey> PressedInputKeys;
	TArray<FPendingSyntheticPointerMove> PendingSyntheticPointerMoves;
};
