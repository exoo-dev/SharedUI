// Copyright 2026 Nicolas Pauchet. All rights reserved.

#include "SharedAnalogCursor.h"

#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SWidget.h"
#include "SharedUISubsystem.h"
#include "Widgets/SViewport.h"

FSharedAnalogCursor::FSharedAnalogCursor(ULocalPlayer& InLocalPlayer, const int32 InOwnerUserIndex, const ESharedGamepadCursorMode InCursorMode)
	: OwnerUserIndex(InOwnerUserIndex)
	, LocalPlayer(&InLocalPlayer)
	, CursorMode(InCursorMode)
{
}

int32 FSharedAnalogCursor::GetOwnerUserIndex() const
{
	return OwnerUserIndex;
}

void FSharedAnalogCursor::Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor)
{
	if (bInitialParkPending)
	{
		if (const TSharedPtr<FSlateUser> SlateUser = SlateApp.GetUser(OwnerUserIndex))
		{
			bInitialParkPending = false;
			EnterNavigationMode(SlateApp, SlateUser.ToSharedRef());
		}
	}

	// Skip the analog integration entirely while navigation owns the UI, so a resting stick offset
	// cannot drift the parked cursor back over a widget and re-hover it.
	if (!bCursorMode)
	{
		return;
	}

	FAnalogCursor::Tick(DeltaTime, SlateApp, Cursor);
}

void FSharedAnalogCursor::EnterNavigationMode(FSlateApplication& SlateApp, const TSharedRef<FSlateUser>& SlateUser)
{
	// Captured before parking, including on the initial park, so the first return to cursor mode
	// resumes at a sensible position rather than in the park corner.
	UnparkedCursorPosition = SlateUser->GetCursorPosition();
	bHasUnparkedPosition = true;

	bCursorMode = false;
	ClearAnalogValues();
	CurrentSpeed = FVector2D::ZeroVector;
	CurrentOffset = FVector2D::ZeroVector;

	// Parking is what actually clears hover. SetCursorVisibility only stops the cursor being drawn -
	// hover follows the pointer position, so a merely hidden cursor keeps whatever is beneath it
	// highlighted. Forcing the move dispatches a mouse-move, which is what makes Slate recompute the
	// widgets under the cursor. UpdateCursorPosition clamps into the player's viewport, so a far
	// negative position lands in its corner. Finite on purpose: the clamp passes the value through
	// untouched when no viewport widget exists yet, and it is cast to int32 downstream.
	constexpr float ParkOffset = -100000.0f;
	UpdateCursorPosition(SlateApp, SlateUser, FVector2D(ParkOffset, ParkOffset), /*bForce*/ true);
	SlateUser->SetCursorVisibility(false);

	// Hand focus back to where the player left it. When there is nothing to restore the layer root
	// keeps focus, so the first directional input falls back to its NavigationEntryWidget.
	if (USharedUISubsystem* SharedUI = GetSharedUISubsystem())
	{
		SharedUI->RestoreLayerFocusForNavigation();
	}
}

USharedUISubsystem* FSharedAnalogCursor::GetSharedUISubsystem() const
{
	ULocalPlayer* Player = LocalPlayer.Get();
	return IsValid(Player)
		? Player->GetSubsystem<USharedUISubsystem>()
		: nullptr;
}

void FSharedAnalogCursor::EnterCursorMode(FSlateApplication& SlateApp, const TSharedRef<FSlateUser>& SlateUser)
{
	if (bCursorMode)
	{
		return;
	}

	bCursorMode = true;
	SlateUser->SetCursorVisibility(true);

	if (bHasUnparkedPosition)
	{
		UpdateCursorPosition(SlateApp, SlateUser, UnparkedCursorPosition, /*bForce*/ true);
	}

	if (USharedUISubsystem* SharedUI = GetSharedUISubsystem())
	{
		SharedUI->SuspendLayerFocusForCursor();
	}
}

bool FSharedAnalogCursor::IsNavigationKey(const FKey& Key) const
{
	if (Key == EKeys::Gamepad_DPad_Up
		|| Key == EKeys::Gamepad_DPad_Down
		|| Key == EKeys::Gamepad_DPad_Left
		|| Key == EKeys::Gamepad_DPad_Right)
	{
		return true;
	}

	// Slate navigates from the left stick only (FNavigationConfig binds Gamepad_LeftX/LeftY), so the
	// right stick never navigates and needs no special handling here.
	if (CursorMode == ESharedGamepadCursorMode::LeftThumbstick)
	{
		return false;
	}

	return Key == EKeys::Gamepad_LeftStick_Up
		|| Key == EKeys::Gamepad_LeftStick_Down
		|| Key == EKeys::Gamepad_LeftStick_Left
		|| Key == EKeys::Gamepad_LeftStick_Right;
}

bool FSharedAnalogCursor::HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent)
{
	if (!IsRelevantInput(InKeyEvent))
	{
		return false;
	}
	if (InKeyEvent.GetInputDeviceId().IsValid())
	{
		CursorInputDeviceId = InKeyEvent.GetInputDeviceId();
	}

	// Any navigation input hands the UI back to focus: park the cursor so it stops hovering, and
	// leave the key unconsumed so Slate performs the navigation.
	if (bCursorMode && IsNavigationKey(InKeyEvent.GetKey()))
	{
		if (const TSharedPtr<FSlateUser> SlateUser = SlateApp.GetUser(InKeyEvent))
		{
			EnterNavigationMode(SlateApp, SlateUser.ToSharedRef());
		}
	}

	// Directional stick keys are generated in addition to analog-axis events.
	// Consume only the configured cursor stick so the other stick can navigate.
	if (IsStickDirectionKey(InKeyEvent.GetKey()))
	{
		return IsSelectedStickDirectionKey(InKeyEvent.GetKey());
	}

	if (InKeyEvent.GetKey() == EKeys::Virtual_Gamepad_Accept.GetVirtualKey())
	{
		if (!InKeyEvent.IsRepeat())
		{
			// Accept belongs to whichever input the player last used. While navigation owns the UI the
			// key has to reach the focused widget - consuming it here is what made D-pad clicks dead.
			bSimulatingAcceptClick = bCursorMode;
			if (!bSimulatingAcceptClick)
			{
				return false;
			}

			if (const TSharedPtr<FSlateUser> SlateUser = SlateApp.GetUser(InKeyEvent))
			{
				const bool bIsPrimaryUser = FSlateApplication::CursorUserIndex == SlateUser->GetUserIndex();
				const FPointerEvent MouseEvent(
					CursorInputDeviceId,
					FSlateApplication::CursorPointerIndex,
					SlateUser->GetCursorPosition(),
					SlateUser->GetPreviousCursorPosition(),
					bIsPrimaryUser
						? SlateApp.GetPressedMouseButtons()
						: FTouchKeySet::EmptySet,
					EKeys::LeftMouseButton,
					0.0f,
					bIsPrimaryUser
						? SlateApp.GetModifierKeys()
						: FModifierKeysState(),
					SlateUser->GetUserIndex());

					TGuardValue<bool> SimulatingPointerInputGuard(bIsSimulatingPointerInput, true);
				return SlateApp.ProcessMouseButtonDownEvent(nullptr, MouseEvent);
			}
		}

		// Repeats follow whatever the initial press decided, so a held Accept never switches routes.
		return bSimulatingAcceptClick;
	}

	return false;
}

bool FSharedAnalogCursor::HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent)
{
	if (!IsRelevantInput(InKeyEvent))
	{
		return false;
	}
	if (InKeyEvent.GetInputDeviceId().IsValid())
	{
		CursorInputDeviceId = InKeyEvent.GetInputDeviceId();
	}

	if (IsStickDirectionKey(InKeyEvent.GetKey()))
	{
		return IsSelectedStickDirectionKey(InKeyEvent.GetKey());
	}

	if (InKeyEvent.GetKey() != EKeys::Virtual_Gamepad_Accept.GetVirtualKey())
	{
		return false;
	}

	// Follow whatever the matching key-down decided, not the mode as it stands now. Releasing a press
	// the cursor never made would send a mouse-up with no mouse-down and swallow the release the
	// focused widget is waiting for.
	if (!bSimulatingAcceptClick)
	{
		return false;
	}

	if (!InKeyEvent.IsRepeat())
	{
		bSimulatingAcceptClick = false;

		if (const TSharedPtr<FSlateUser> SlateUser = SlateApp.GetUser(InKeyEvent))
		{
			const bool bIsPrimaryUser = FSlateApplication::CursorUserIndex == SlateUser->GetUserIndex();
			const FPointerEvent MouseEvent(
				CursorInputDeviceId,
				FSlateApplication::CursorPointerIndex,
				SlateUser->GetCursorPosition(),
				SlateUser->GetPreviousCursorPosition(),
				bIsPrimaryUser
					? SlateApp.GetPressedMouseButtons()
					: FTouchKeySet::EmptySet,
				EKeys::LeftMouseButton,
				0.0f,
				bIsPrimaryUser
					? SlateApp.GetModifierKeys()
					: FModifierKeysState(),
				SlateUser->GetUserIndex());

				TGuardValue<bool> SimulatingPointerInputGuard(bIsSimulatingPointerInput, true);
			return SlateApp.ProcessMouseButtonUpEvent(MouseEvent);
		}
	}

	return true;
}

bool FSharedAnalogCursor::HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent)
{
	if (!IsRelevantInput(InAnalogInputEvent))
	{
		return false;
	}

	if (!IsSelectedStickAxisKey(InAnalogInputEvent.GetKey()))
	{
		return false;
	}
	if (InAnalogInputEvent.GetInputDeviceId().IsValid())
	{
		CursorInputDeviceId = InAnalogInputEvent.GetInputDeviceId();
	}

	// Deliberate movement of the cursor stick hands interaction back to the cursor. Gated on the dead
	// zone so a resting stick cannot unpark it while the player is navigating.
	if (!bCursorMode && FMath::Abs(InAnalogInputEvent.GetAnalogValue()) > DeadZone)
	{
		if (const TSharedPtr<FSlateUser> SlateUser = SlateApp.GetUser(InAnalogInputEvent))
		{
			EnterCursorMode(SlateApp, SlateUser.ToSharedRef());
		}
	}

	// Let FAnalogCursor cache both axes at their native precision. Movement is
	// calculated below from the selected stick as one radial FVector2D.
	FAnalogCursor::HandleAnalogInputEvent(SlateApp, InAnalogInputEvent);
	return true;
}

void FSharedAnalogCursor::SetCursorMode(const ESharedGamepadCursorMode InCursorMode)
{
	if (CursorMode == InCursorMode)
	{
		return;
	}

	CursorMode = InCursorMode;
	ResetInput();
}

void FSharedAnalogCursor::SetInputDeviceId(const FInputDeviceId InInputDeviceId)
{
	if (InInputDeviceId.IsValid())
	{
		CursorInputDeviceId = InInputDeviceId;
	}
}

void FSharedAnalogCursor::ResetInput()
{
	ClearAnalogValues();
	CurrentSpeed = FVector2D::ZeroVector;
	CurrentOffset = FVector2D::ZeroVector;

	// Deactivation never delivers the key-up for a held Accept, so drop the latch rather than carry a
	// stale press into the next activation, and start parked again from a clean position.
	bSimulatingAcceptClick = false;
	bCursorMode = false;
	bHasUnparkedPosition = false;
	bInitialParkPending = true;
}

bool FSharedAnalogCursor::IsStickDirectionKey(const FKey& Key)
{
	return Key == EKeys::Gamepad_LeftStick_Up
		|| Key == EKeys::Gamepad_LeftStick_Down
		|| Key == EKeys::Gamepad_LeftStick_Left
		|| Key == EKeys::Gamepad_LeftStick_Right
		|| Key == EKeys::Gamepad_RightStick_Up
		|| Key == EKeys::Gamepad_RightStick_Down
		|| Key == EKeys::Gamepad_RightStick_Left
		|| Key == EKeys::Gamepad_RightStick_Right;
}

bool FSharedAnalogCursor::IsSelectedStickDirectionKey(const FKey& Key) const
{
	if (CursorMode == ESharedGamepadCursorMode::LeftThumbstick)
	{
		return Key == EKeys::Gamepad_LeftStick_Up
			|| Key == EKeys::Gamepad_LeftStick_Down
			|| Key == EKeys::Gamepad_LeftStick_Left
			|| Key == EKeys::Gamepad_LeftStick_Right;
	}

	return Key == EKeys::Gamepad_RightStick_Up
		|| Key == EKeys::Gamepad_RightStick_Down
		|| Key == EKeys::Gamepad_RightStick_Left
		|| Key == EKeys::Gamepad_RightStick_Right;
}

bool FSharedAnalogCursor::IsSelectedStickAxisKey(const FKey& Key) const
{
	if (CursorMode == ESharedGamepadCursorMode::LeftThumbstick)
	{
		return Key == EKeys::Gamepad_LeftX || Key == EKeys::Gamepad_LeftY;
	}

	return Key == EKeys::Gamepad_RightX || Key == EKeys::Gamepad_RightY;
}

FVector2D FSharedAnalogCursor::ClampPositionToPlayerViewport(const FVector2D& ScreenPosition) const
{
	const ULocalPlayer* ResolvedLocalPlayer = LocalPlayer.Get();
	const UGameViewportClient* ViewportClient = IsValid(ResolvedLocalPlayer)
		? ResolvedLocalPlayer->ViewportClient.Get()
		: nullptr;
	const TSharedPtr<SViewport> ViewportWidget = IsValid(ViewportClient)
		? ViewportClient->GetGameViewportWidget()
		: nullptr;
	if (!ViewportWidget.IsValid())
	{
		return ScreenPosition;
	}

	const FGeometry& ViewportGeometry = ViewportWidget->GetCachedGeometry();
	const FVector2D ViewportSize = ViewportGeometry.GetLocalSize();
	if (ViewportSize.X <= 2.0f || ViewportSize.Y <= 2.0f)
	{
		return ScreenPosition;
	}

	FVector2D PlayerMinimum(
		ViewportSize.X * FMath::Clamp(ResolvedLocalPlayer->Origin.X, 0.0, 1.0),
		ViewportSize.Y * FMath::Clamp(ResolvedLocalPlayer->Origin.Y, 0.0, 1.0));
	FVector2D PlayerMaximum(
	ViewportSize.X * FMath::Clamp(ResolvedLocalPlayer->Origin.X + ResolvedLocalPlayer->Size.X, 0.0, 1.0),
		ViewportSize.Y * FMath::Clamp(
			ResolvedLocalPlayer->Origin.Y + ResolvedLocalPlayer->Size.Y,
			0.0,
			1.0));

	// Until split-screen layout has initialized, fall back to the complete game viewport.
	if (PlayerMaximum.X - PlayerMinimum.X <= 2.0f
		|| PlayerMaximum.Y - PlayerMinimum.Y <= 2.0f)
	{
		PlayerMinimum = FVector2D::ZeroVector;
		PlayerMaximum = ViewportSize;
	}

	constexpr float EdgePadding = 1.0f;
	const FVector2D LocalPosition = ViewportGeometry.AbsoluteToLocal(ScreenPosition);
	const FVector2D ClampedLocalPosition(
	FMath::Clamp(LocalPosition.X, PlayerMinimum.X + EdgePadding, PlayerMaximum.X - EdgePadding),
		FMath::Clamp(
			LocalPosition.Y,
			PlayerMinimum.Y + EdgePadding,
			PlayerMaximum.Y - EdgePadding));
	return ViewportGeometry.LocalToAbsolute(ClampedLocalPosition);
}

FVector2D FSharedAnalogCursor::CalculateTickedCursorPosition(const float DeltaTime, FSlateApplication& SlateApp, TSharedPtr<FSlateUser> SlateUser)
{
	if (!SlateUser.IsValid())
	{
		return FVector2D::ZeroVector;
	}

	const FVector2D OldPosition = SlateUser->GetCursorPosition();
	const EAnalogStick AnalogStick = CursorMode == ESharedGamepadCursorMode::LeftThumbstick ? EAnalogStick::Left : EAnalogStick::Right;
	const FVector2D RawInput = GetAnalogValues(AnalogStick);
	const float RawMagnitude = FMath::Min(RawInput.Size(), 1.0f);

	FVector2D AdjustedInput = FVector2D::ZeroVector;
	if (RawMagnitude > DeadZone)
	{
		const float AdjustedMagnitude = (RawMagnitude - DeadZone) / FMath::Max(1.0f - DeadZone, UE_SMALL_NUMBER);
		AdjustedInput = RawInput.GetSafeNormal() * AdjustedMagnitude;
	}

	float SpeedMultiplier = 1.0f;
	const FWidgetPath WidgetPath = SlateApp.LocateWindowUnderMouse(OldPosition, SlateApp.GetInteractiveTopLevelWindows(), false, SlateUser->GetUserIndex());
	if (WidgetPath.IsValid())
	{
		for (const FArrangedWidget& ArrangedWidget :
			WidgetPath.Widgets.GetInternalArray())
		{
			if (ArrangedWidget.Widget->IsInteractable())
			{
				SpeedMultiplier = StickySlowdown;
				break;
			}
		}
	}

	const FVector2D TargetSpeed = AdjustedInput * MaxSpeed;
	if (Mode == AnalogCursorMode::Accelerated)
	{
		CurrentSpeed = FMath::Vector2DInterpConstantTo(CurrentSpeed, TargetSpeed, DeltaTime, Acceleration);
	}
	else
	{
		CurrentSpeed = TargetSpeed;
	}

	CurrentOffset += CurrentSpeed * DeltaTime * SpeedMultiplier;
	const FVector2D NewPosition = OldPosition + CurrentOffset;
	CurrentOffset.X = FGenericPlatformMath::Frac(NewPosition.X);
	CurrentOffset.Y = FGenericPlatformMath::Frac(NewPosition.Y);

	return NewPosition;
}

void FSharedAnalogCursor::UpdateCursorPosition(FSlateApplication& SlateApp, TSharedRef<FSlateUser> SlateUser, const FVector2D& NewPosition, const bool bForce)
{
	// FAnalogCursor dispatches a synthetic mouse-move event after moving the
	// Slate cursor. Mark that nested dispatch so SharedUI does not treat its own
	// virtual pointer as a physical keyboard/mouse device change.
	TGuardValue<bool> SimulatingPointerInputGuard(bIsSimulatingPointerInput, true);

	const FVector2D OldPosition = SlateUser->GetCursorPosition();
	const FVector2D ClampedNewPosition = ClampPositionToPlayerViewport(NewPosition);
	const int32 NewIntPosX = ClampedNewPosition.X;
	const int32 NewIntPosY = ClampedNewPosition.Y;
	const int32 OldIntPosX = OldPosition.X;
	const int32 OldIntPosY = OldPosition.Y;
	if (!bForce && OldIntPosX == NewIntPosX && OldIntPosY == NewIntPosY)
	{
		return;
	}

	SlateUser->SetCursorPosition(NewIntPosX, NewIntPosY);
	if (!CursorInputDeviceId.IsValid())
	{
		return;
	}

	const FVector2D UpdatedPosition = SlateUser->GetCursorPosition();
	if (SyntheticPointerMoveNotifier)
	{
		SyntheticPointerMoveNotifier(UpdatedPosition);
	}
	const bool bIsPrimaryUser = FSlateApplication::CursorUserIndex == SlateUser->GetUserIndex();
	const FPointerEvent MouseEvent(
		CursorInputDeviceId,
		FSlateApplication::CursorPointerIndex,
		UpdatedPosition,
		OldPosition,
		bIsPrimaryUser
			? SlateApp.GetPressedMouseButtons()
			: FTouchKeySet::EmptySet,
		EKeys::Invalid,
		0.0f,
		bIsPrimaryUser
			? SlateApp.GetModifierKeys()
			: FModifierKeysState(),
		SlateUser->GetUserIndex());
	SlateApp.ProcessMouseMoveEvent(MouseEvent);
}
