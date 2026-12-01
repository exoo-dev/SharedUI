// Copyright 2026 Nicolas Pauchet. All rights reserved.

#include "SharedModalWidget.h"

#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "Framework/Application/SlateApplication.h"
#include "InputAction.h"
#include "SharedInputSubsystem.h"
#include "SharedUILog.h"
#include "SharedUISubsystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SharedModalWidget)

USharedModalWidget::USharedModalWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);

	StandaloneInputPolicy.InputMode = ESharedInputMode::UIOnly;
	StandaloneInputPolicy.bShowCursor = true;
	StandaloneInputPolicy.bIgnoreLookInput = true;
	StandaloneInputPolicy.bIgnoreMoveInput = true;
	InputPolicyOverride = StandaloneInputPolicy;
}

void USharedModalWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A modal is a full-screen focus and hit-test boundary. Its Blueprint should provide a
	// backdrop that fills this root so pointer input cannot reach the underlying menu.
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);
}

FReply USharedModalWidget::NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent)
{
	FReply Reply = Super::NativeOnFocusReceived(InGeometry, InFocusEvent);

	// "On open" means once. The root also receives focus when a cursor takes over the UI or when focus
	// is restored after the application reactivates, and jumping to the entry widget then would discard
	// wherever the player actually was.
	if (!bFocusNavigationEntryOnOpenForGamepad || bAppliedOpenNavigationFocus)
	{
		return Reply;
	}

	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	const USharedInputSubsystem* Input = IsValid(LocalPlayer)
		? LocalPlayer->GetSubsystem<USharedInputSubsystem>()
		: nullptr;

	if (!IsValid(Input) || !Input->IsUsingGamepad())
	{
		return Reply;
	}

	UWidget* EntryWidget = NavigationEntryWidget.Resolve(WidgetTree);

	if (!IsValid(EntryWidget)
		|| !EntryWidget->GetIsEnabled()
		|| !EntryWidget->IsVisible())
	{
		return Reply;
	}

	bAppliedOpenNavigationFocus = true;

	// The reply applies focus to the same Slate user that focused
	// the modal, preserving local-player/split-screen correctness.
	return FReply::Handled().SetUserFocus(
		EntryWidget->TakeWidget(),
		InFocusEvent.GetCause());
}

void USharedModalWidget::SetInputPolicyMode(const ESharedModalInputPolicyMode NewMode)
{
	InputPolicyMode = NewMode;
	RefreshActivePolicy();
}

void USharedModalWidget::SetStandaloneInputPolicy(const FSharedInputPolicy& NewPolicy)
{
	StandaloneInputPolicy = NewPolicy;
	RefreshActivePolicy();
}

void USharedModalWidget::SetInputPolicyOverride(const FSharedInputPolicy& NewPolicy)
{
	InputPolicyOverride = NewPolicy;
	RefreshActivePolicy();
}

bool USharedModalWidget::RequestDismiss_Implementation()
{
	ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	USharedUISubsystem* SharedUI = IsValid(LocalPlayer)	? LocalPlayer->GetSubsystem<USharedUISubsystem>() : nullptr;
	
	if (!IsValid(SharedUI) || SharedUI->GetActiveModal() != this)
	{
		return false;
	}

	SharedUI->CloseModal();
	return true;
}


FReply USharedModalWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!InKeyEvent.IsRepeat() && IsCloseInputKey(InKeyEvent.GetKey()))
	{
		UE_LOG(LogSharedUI, Log,
			TEXT("Modal '%s' received its close input action from key '%s'."),
			*GetNameSafe(this),
			*InKeyEvent.GetKey().ToString());

		if (!bAllowBackAction)
		{
			return FReply::Handled();
		}

		if (RequestDismiss())
		{
			return FReply::Handled();
		}
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply USharedModalWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FReply SuperReply = Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	if (SuperReply.IsEventHandled())
	{
		return SuperReply;
	}

	if (!InKeyEvent.IsRepeat()
		&& FSlateApplication::Get().GetNavigationActionFromKey(InKeyEvent)
			== EUINavigationAction::Back)
	{
		if (!bAllowBackAction || RequestDismiss())
		{
			return FReply::Handled();
		}
	}

	return FReply::Unhandled();
}

FReply USharedModalWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	FReply Reply = Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	if (!Reply.IsEventHandled())
	{
		Reply = FReply::Handled();
	}

	if (!Reply.ShouldSetUserFocus() && !Reply.ShouldReleaseUserFocus())
	{
		Reply.SetUserFocus(TakeWidget(), EFocusCause::Mouse);
	}

	return Reply;
}

FNavigationReply USharedModalWidget::NativeOnNavigation(
	const FGeometry& InGeometry,
	const FNavigationEvent& InNavigationEvent,
	const FNavigationReply& InDefaultReply)
{
	APlayerController* PlayerController = GetOwningPlayer();
	if (PlayerController && HasUserFocus(PlayerController))
	{
		if (UWidget* EntryWidget = NavigationEntryWidget.Resolve(WidgetTree))
		{
			return FNavigationReply::Explicit(EntryWidget->TakeWidget());
		}
	}

	// Escape is UMG's default, so an unconfigured modal lets focus leave for the menu underneath it -
	// which defeats the point of a modal. This only fires once the modal's own subtree has nothing
	// left in that direction, so internal navigation is unaffected. Rules a designer set deliberately
	// (Stop, Wrap, Explicit) are left alone.
	if (bContainNavigation && InDefaultReply.GetBoundaryRule() == EUINavigationRule::Escape)
	{
		return FNavigationReply::Stop();
	}

	return InDefaultReply;
}

bool USharedModalWidget::IsCloseInputKey(const FKey& Key) const
{
	if (!IsValid(CloseInputAction))
	{
		return false;
	}

	ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	const UEnhancedInputLocalPlayerSubsystem* EnhancedInput = IsValid(LocalPlayer)
		? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()
		: nullptr;

	return IsValid(EnhancedInput)
		&& EnhancedInput->QueryKeysMappedToAction(CloseInputAction).Contains(Key);
}

void USharedModalWidget::RefreshActivePolicy() const
{
	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (USharedUISubsystem* SharedUI =
			LocalPlayer->GetSubsystem<USharedUISubsystem>();
			IsValid(SharedUI) && SharedUI->GetActiveModal() == this)
		{
			SharedUI->RefreshInputPolicy();
		}
	}
}
