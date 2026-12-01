// Copyright 2026 Nicolas Pauchet. All rights reserved.

#include "SharedInputSubsystem.h"

#include "SharedUIDeveloperSettings.h"
#include "SharedInputPreProcessor.h"
#include "Framework/Application/SlateApplication.h"

namespace SharedInputSubsystemPrivate
{
	// Long enough to cover the frame the capture-release warp arrives on, short enough that a player
	// reaching for the mouse in the same instant is not ignored.
	constexpr double MouseMotionSuppressionSeconds = 0.1;
}

void USharedInputSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (!FSlateApplication::IsInitialized())
	{
		return;
	}

	PreProcessor = MakeShared<FSharedInputPreProcessor>(*this);
	bPreProcessorRegistered = FSlateApplication::Get().RegisterInputPreProcessor(PreProcessor, EInputPreProcessorType::PreGame);
	if (!bPreProcessorRegistered)
	{
		PreProcessor.Reset();
		return;
	}

	ApplicationActivationChangedHandle = FSlateApplication::Get()
		.OnApplicationActivationStateChanged()
		.AddUObject(this, &USharedInputSubsystem::HandleApplicationActivationChanged);
}

void USharedInputSubsystem::Deinitialize()
{
	if (ApplicationActivationChangedHandle.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get()
			.OnApplicationActivationStateChanged()
			.Remove(ApplicationActivationChangedHandle);
	}
	ApplicationActivationChangedHandle.Reset();

	if (PreProcessor.IsValid())
	{
		if (bPreProcessorRegistered && FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(PreProcessor);
		}
		PreProcessor.Reset();
	}
	bPreProcessorRegistered = false;
	SyntheticPointerInputQuery = nullptr;

	Super::Deinitialize();
}

void USharedInputSubsystem::HandleApplicationActivationChanged(const bool bIsActive)
{
	if (!bIsActive && PreProcessor.IsValid())
	{
		PreProcessor->ResetPressedInputs();
	}
}

bool USharedInputSubsystem::IsPhysicalInputDown(const FKey& Key) const
{
	return PreProcessor.IsValid() && PreProcessor->IsPhysicalInputDown(Key);
}

void USharedInputSubsystem::NotifySyntheticPointerMove(const FVector2D& ScreenPosition)
{
	if (PreProcessor.IsValid())
	{
		PreProcessor->NotifySyntheticPointerMove(ScreenPosition);
	}
}

void USharedInputSubsystem::HandleGamepadButtonInput(const FInputDeviceId DeviceId)
{
	if (DeviceId.IsValid())
	{
		LastGamepadInputDeviceId = DeviceId;
	}
	SetLastInputSource(ESharedInputSource::Gamepad);
}

void USharedInputSubsystem::HandleGamepadAnalogInput(const float AbsoluteAnalogValue, const FInputDeviceId DeviceId)
{
	if (AbsoluteAnalogValue < GetDefault<USharedUIDeveloperSettings>()->GamepadAnalogThreshold)
	{
		return;
	}
	HandleGamepadButtonInput(DeviceId);
}

void USharedInputSubsystem::HandleKeyboardInput()
{
	SetLastInputSource(ESharedInputSource::Keyboard);
}

void USharedInputSubsystem::HandlePointerInput()
{
	SetLastInputSource(ESharedInputSource::Pointer);
}

void USharedInputSubsystem::SuppressMouseMotionDetection()
{
	AccumulatedMouseDelta = FVector2D::ZeroVector;
	SuppressMouseMotionUntilTime = FPlatformTime::Seconds() + SharedInputSubsystemPrivate::MouseMotionSuppressionSeconds;
}

void USharedInputSubsystem::HandleMouseMovement(const FVector2D& CursorDelta)
{
	// The warp that follows a capture change lands a frame or so later, so discard rather than
	// accumulate: adding it would still trip the threshold on the next genuine move.
	if (FPlatformTime::Seconds() < SuppressMouseMotionUntilTime)
	{
		AccumulatedMouseDelta = FVector2D::ZeroVector;
		return;
	}

	const float MouseMoveThreshold = GetDefault<USharedUIDeveloperSettings>()->MouseMoveThreshold;
	AccumulatedMouseDelta += CursorDelta;
	if (MouseMoveThreshold <= 0.0f	|| AccumulatedMouseDelta.SizeSquared() >= FMath::Square(MouseMoveThreshold))
	{
		HandlePointerInput();
	}
}

void USharedInputSubsystem::SetLastInputSource(const ESharedInputSource NewInputSource)
{
	// Any accepted device switch clears pending mouse motion so accumulation starts fresh.
	AccumulatedMouseDelta = FVector2D::ZeroVector;

	const ESharedInputType NewInputType = NewInputSource == ESharedInputSource::Gamepad
		? ESharedInputType::Gamepad
		: ESharedInputType::MouseAndKeyboard;

	const bool bInputTypeChanged = CurrentInputType != NewInputType;
	const bool bInputSourceChanged = LastInputSource != NewInputSource;
	CurrentInputType = NewInputType;
	LastInputSource = NewInputSource;

	if (bInputTypeChanged)
	{
		OnInputTypeChanged.Broadcast(NewInputType);
	}
	if (bInputSourceChanged)
	{
		OnLastInputSourceChanged.Broadcast(NewInputSource);
	}
}
