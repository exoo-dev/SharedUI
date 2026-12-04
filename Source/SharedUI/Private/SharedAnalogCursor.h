// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/AnalogCursor.h"
#include "Types/SharedGamepadCursorMode.h"
#include "UObject/WeakObjectPtr.h"

struct FKey;
class FSlateUser;
class ULocalPlayer;
class USharedUISubsystem;

/**
 * Per-local-player analog cursor used while a SharedUI software-cursor policy
 * is active.
 *
 * The configured stick drives a radial FVector2D cursor while the D-pad remains
 * available to normal Slate navigation.
 *
 * Gamepad Accept is a single button that has to mean either "click at the cursor" or "activate the
 * focused widget", so the cursor tracks which of the two the player last used and routes Accept to
 * it. Navigation parks and hides the cursor; moving the cursor stick restores it where it was.
 */
class FSharedAnalogCursor final : public FAnalogCursor
{
public:
	explicit FSharedAnalogCursor(ULocalPlayer& InLocalPlayer, int32 InOwnerUserIndex, ESharedGamepadCursorMode InCursorMode);

	virtual int32 GetOwnerUserIndex() const override;
	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override;
	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override;
	virtual bool HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override;
	virtual bool HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent) override;
	virtual const TCHAR* GetDebugName() const override
	{
		return TEXT("SharedAnalogCursor");
	}

	void SetCursorMode(ESharedGamepadCursorMode InCursorMode);
	ESharedGamepadCursorMode GetCursorMode() const { return CursorMode; }
	void SetInputDeviceId(FInputDeviceId InInputDeviceId);
	bool IsSimulatingPointerInput() const { return bIsSimulatingPointerInput; }
	void SetSyntheticPointerMoveNotifier(TFunction<void(const FVector2D&)> InNotifier)
	{
		SyntheticPointerMoveNotifier = MoveTemp(InNotifier);
	}
	void ResetInput();

private:
	static bool IsStickDirectionKey(const FKey& Key);
	bool IsSelectedStickDirectionKey(const FKey& Key) const;
	bool IsSelectedStickAxisKey(const FKey& Key) const;

	/** Whether a key drives UMG navigation: the D-pad, plus the left stick when it is not the cursor stick. */
	bool IsNavigationKey(const FKey& Key) const;

	/** Parks and hides the cursor so navigation owns the UI, remembering where the cursor was. */
	void EnterNavigationMode(FSlateApplication& SlateApp, const TSharedRef<FSlateUser>& SlateUser);

	/** Restores the cursor to its pre-park position and hands interaction back to it. */
	void EnterCursorMode(FSlateApplication& SlateApp, const TSharedRef<FSlateUser>& SlateUser);

	USharedUISubsystem* GetSharedUISubsystem() const;
	FVector2D ClampPositionToPlayerViewport(const FVector2D& ScreenPosition) const;
	virtual FVector2D CalculateTickedCursorPosition(float DeltaTime, FSlateApplication& SlateApp, TSharedPtr<FSlateUser> SlateUser) override;
	virtual void UpdateCursorPosition(
		FSlateApplication& SlateApp,
		TSharedRef<FSlateUser> SlateUser,
		const FVector2D& NewPosition,
		bool bForce = false) override;

	int32 OwnerUserIndex = 0;
	TWeakObjectPtr<ULocalPlayer> LocalPlayer;
	ESharedGamepadCursorMode CursorMode = ESharedGamepadCursorMode::LeftThumbstick;
	FInputDeviceId CursorInputDeviceId = INPUTDEVICEID_NONE;
	TFunction<void(const FVector2D&)> SyntheticPointerMoveNotifier;

	/** Momentary: true only while a synthetic pointer event is being dispatched, so the input subsystem can ignore it. */
	bool bIsSimulatingPointerInput = false;

	/** True while the cursor owns interaction; false while D-pad navigation does. Starts parked. */
	bool bCursorMode = false;

	/** Applied on the first tick, which is the earliest point a Slate user exists to park against. */
	bool bInitialParkPending = true;

	/** Where the cursor sat before navigation parked it, so cursor mode resumes there rather than at the park spot. */
	FVector2D UnparkedCursorPosition = FVector2D::ZeroVector;
	bool bHasUnparkedPosition = false;

	/**
	 * Spans key-down to key-up: whether the in-flight Accept was routed to the cursor as a synthetic
	 * click rather than left for the focused widget.
	 *
	 * Latched because the mode can change mid-press - holding Accept and then nudging the cursor
	 * stick would otherwise send a mouse-up with no matching mouse-down and leave the focused widget
	 * pressed forever, since SButton's default click method needs both halves.
	 */
	bool bSimulatingAcceptClick = false;
};
