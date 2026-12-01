// Copyright 2026 Nicolas Pauchet. All rights reserved.

#include "SharedInputPreProcessor.h"

#include "SharedInputSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "HAL/PlatformTime.h"

namespace SharedInputPreProcessorPrivate
{
	constexpr double SyntheticPointerMoveLifetimeSeconds = 0.1;
	constexpr float SyntheticPointerPositionTolerance = 1.0f;
	constexpr int32 MaxPendingSyntheticPointerMoves = 16;
}

FSharedInputPreProcessor::FSharedInputPreProcessor(USharedInputSubsystem& InOwner)
	: Owner(InOwner)
{
}

void FSharedInputPreProcessor::Tick(const float DeltaTime, FSlateApplication& SlateApp,	TSharedRef<ICursor> Cursor)
{
}

bool FSharedInputPreProcessor::HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent)
{
	if (!IsRelevantInput(SlateApp, InKeyEvent) || !InKeyEvent.GetKey().IsValid())
	{
		return false;
	}

	const bool bWasAlreadyPressed =	PressedInputKeys.Contains(InKeyEvent.GetKey());
	PressedInputKeys.Add(InKeyEvent.GetKey());

	if (!bWasAlreadyPressed)
	{
		Owner.HandlePhysicalInputPressed(InKeyEvent.GetKey());
	}

	if (InKeyEvent.GetKey().IsGamepadKey())
	{
		Owner.HandleGamepadButtonInput(InKeyEvent.GetInputDeviceId());
	}
	else
	{
		Owner.HandleKeyboardInput();
	}

	return false;
}

bool FSharedInputPreProcessor::HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent)
{
	const FKey ReleasedKey = InKeyEvent.GetKey();
	if (!IsRelevantInput(SlateApp, InKeyEvent) || !ReleasedKey.IsValid())
	{
		return false;
	}

	if (PressedInputKeys.Remove(ReleasedKey) > 0)
	{
		Owner.HandlePhysicalInputReleased(ReleasedKey);
	}

	return false;
}

bool FSharedInputPreProcessor::HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent)
{
	if (!IsRelevantInput(SlateApp, InAnalogInputEvent) || !InAnalogInputEvent.GetKey().IsGamepadKey())
	{
		return false;
	}

	Owner.HandleGamepadAnalogInput(FMath::Abs(InAnalogInputEvent.GetAnalogValue()), InAnalogInputEvent.GetInputDeviceId());
	return false;
}

bool FSharedInputPreProcessor::HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& InPointerEvent)
{
	if (!IsRelevantInput(SlateApp, InPointerEvent))
	{
		return false;
	}

	if (IsSyntheticPointerEvent(InPointerEvent)	|| IsDelayedSyntheticPointerMove(InPointerEvent))
	{
		return false;
	}

	Owner.HandleMouseMovement(InPointerEvent.GetCursorDelta());
	return false;
}

void FSharedInputPreProcessor::NotifySyntheticPointerMove(const FVector2D& ScreenPosition)
{
	const double CurrentTime = FPlatformTime::Seconds();
	PendingSyntheticPointerMoves.RemoveAll([CurrentTime](const FPendingSyntheticPointerMove& Move){ return Move.ExpirationTime < CurrentTime;});

	FPendingSyntheticPointerMove& PendingMove =	PendingSyntheticPointerMoves.AddDefaulted_GetRef();
	PendingMove.ScreenPosition = ScreenPosition;
	PendingMove.ExpirationTime = CurrentTime + SharedInputPreProcessorPrivate::SyntheticPointerMoveLifetimeSeconds;

	if (PendingSyntheticPointerMoves.Num() > SharedInputPreProcessorPrivate::MaxPendingSyntheticPointerMoves)
	{
		PendingSyntheticPointerMoves.RemoveAt(0,PendingSyntheticPointerMoves.Num() - SharedInputPreProcessorPrivate::MaxPendingSyntheticPointerMoves, EAllowShrinking::No);
	}
}

bool FSharedInputPreProcessor::HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& InPointerEvent)
{
	if (IsRelevantInput(SlateApp, InPointerEvent) && !IsSyntheticPointerEvent(InPointerEvent))
	{
		if (const FKey PressedButton = InPointerEvent.GetEffectingButton();	PressedButton.IsValid())
		{
			const bool bWasAlreadyPressed =	PressedInputKeys.Contains(PressedButton);
			PressedInputKeys.Add(PressedButton);

			if (!bWasAlreadyPressed)
			{
				Owner.HandlePhysicalInputPressed(PressedButton);
			}
		}

		Owner.HandlePointerInput();
	}
	return false;
}

bool FSharedInputPreProcessor::HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& InPointerEvent)
{
	const FKey ReleasedButton = InPointerEvent.GetEffectingButton();
	if (!IsRelevantInput(SlateApp, InPointerEvent) || IsSyntheticPointerEvent(InPointerEvent)	|| !ReleasedButton.IsValid())
	{
		return false;
	}

	if (PressedInputKeys.Remove(ReleasedButton) > 0)
	{
		Owner.HandlePhysicalInputReleased(ReleasedButton);
	}

	return false;
}

bool FSharedInputPreProcessor::HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& InPointerEvent)
{
	return HandleMouseButtonDownEvent(SlateApp, InPointerEvent);
}

bool FSharedInputPreProcessor::HandleMouseWheelOrGestureEvent(FSlateApplication& SlateApp, const FPointerEvent& InWheelEvent, const FPointerEvent* InGestureEvent)
{
	const FPointerEvent& EventToConsider = InGestureEvent ? *InGestureEvent : InWheelEvent;
	if (IsRelevantInput(SlateApp, EventToConsider) && !IsSyntheticPointerEvent(EventToConsider))
	{
		Owner.HandlePointerInput();
	}
	return false;
}

void FSharedInputPreProcessor::ResetPressedInputs()
{
	if (PressedInputKeys.IsEmpty())
	{
		return;
	}

	TArray<FKey> ReleasedKeys;
	ReleasedKeys.Reserve(PressedInputKeys.Num());
	for (const FKey& PressedKey : PressedInputKeys)
	{
		ReleasedKeys.Add(PressedKey);
	}
	PressedInputKeys.Reset();

	for (const FKey& ReleasedKey : ReleasedKeys)
	{
		Owner.HandlePhysicalInputReleased(ReleasedKey);
	}
}

bool FSharedInputPreProcessor::IsRelevantInput(FSlateApplication& SlateApp,	const FInputEvent& InputEvent) const
{
	if (!SlateApp.IsActive() && !SlateApp.GetHandleDeviceInputWhenApplicationNotActive())
	{
		return false;
	}

	const ULocalPlayer* ResolvedLocalPlayer = Owner.GetLocalPlayer<ULocalPlayer>();
	if (!IsValid(ResolvedLocalPlayer))
	{
		return false;
	}

	int32 ControllerId = ResolvedLocalPlayer->GetControllerId();
	
#if WITH_EDITOR
	if (GEngine)
	{
		GEngine->RemapGamepadControllerIdForPIE(ResolvedLocalPlayer->ViewportClient,ControllerId);
	}
#endif
	
	if (ControllerId != InputEvent.GetUserIndex())
	{
		return false;
	}

#if WITH_EDITOR
	// Global Slate preprocessors also see editor-window input. In PIE, only
	// accept input routed through this local player's game viewport.
	if (ResolvedLocalPlayer->ViewportClient)
	{
		const TSharedPtr<FSlateUser> SlateUser = SlateApp.GetUser(ControllerId);
		if (!SlateUser.IsValid() || !SlateUser->IsWidgetInFocusPath(ResolvedLocalPlayer->ViewportClient->GetGameViewportWidget()))
		{
			return false;
		}
	}
#endif

	return true;
}

bool FSharedInputPreProcessor::IsSyntheticPointerEvent(const FPointerEvent&) const
{
	return Owner.IsDispatchingSyntheticPointer();
}

bool FSharedInputPreProcessor::IsDelayedSyntheticPointerMove(const FPointerEvent& PointerEvent)
{
	const double CurrentTime = FPlatformTime::Seconds();
	PendingSyntheticPointerMoves.RemoveAll([CurrentTime](const FPendingSyntheticPointerMove& Move)
		{
			return Move.ExpirationTime < CurrentTime;
		});

	const int32 MatchingMoveIndex =	PendingSyntheticPointerMoves.IndexOfByPredicate([&PointerEvent](const FPendingSyntheticPointerMove& Move)
		{
			return PointerEvent.GetScreenSpacePosition().Equals(Move.ScreenPosition,	SharedInputPreProcessorPrivate::SyntheticPointerPositionTolerance);
		});
	
	if (MatchingMoveIndex == INDEX_NONE)
	{
		return false;
	}

	PendingSyntheticPointerMoves.RemoveAt(MatchingMoveIndex,1, EAllowShrinking::No);
	return true;
}
