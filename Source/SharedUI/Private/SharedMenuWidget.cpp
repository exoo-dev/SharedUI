// Copyright 2026 Nicolas Pauchet. All rights reserved.

#include "SharedMenuWidget.h"

#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "Framework/Application/SlateApplication.h"
#include "InputAction.h"
#include "SharedInputSubsystem.h"
#include "SharedUILog.h"
#include "SharedUISubsystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SharedMenuWidget)

USharedMenuWidget::USharedMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);

	InputPolicy.InputMode = ESharedInputMode::GameAndUI;
	InputPolicy.bShowCursor = true;
	InputPolicy.bIgnoreLookInput = true;
	InputPolicy.bIgnoreMoveInput = true;
}

void USharedMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// UUserWidget defaults to SelfHitTestInvisible. A managed menu must be a
	// hit-testable focus boundary so empty-space clicks cannot reach SViewport.
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);
}

FReply USharedMenuWidget::NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent)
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
	// the menu, preserving local-player/split-screen correctness.
	return FReply::Handled().SetUserFocus(
		EntryWidget->TakeWidget(),
		InFocusEvent.GetCause());
}

FSharedInputPolicy USharedMenuWidget::GetInputPolicy() const
{
	return InputPolicy;
}

void USharedMenuWidget::SetInputPolicy(const FSharedInputPolicy& NewInputPolicy)
{
	InputPolicy = NewInputPolicy;

	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (USharedUISubsystem* SharedUI = LocalPlayer->GetSubsystem<USharedUISubsystem>())
		{
			if (SharedUI->GetActiveMenu() == this)
			{
				SharedUI->RefreshInputPolicy();
			}
		}
	}
}

bool USharedMenuWidget::CanBeReplacedBy_Implementation(TSubclassOf<USharedMenuWidget> RequestedMenuClass) const
{
	return ReplacementPolicy == ESharedMenuReplacementPolicy::AllowReplacement;
}

FReply USharedMenuWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!InKeyEvent.IsRepeat() && IsCloseInputKey(InKeyEvent.GetKey()))
	{
		UE_LOG(LogSharedUI, Log,
			TEXT("Menu '%s' received its close input action from key '%s'."),
			*GetNameSafe(this),
			*InKeyEvent.GetKey().ToString());

		if (HandleBackAction())
		{
			return FReply::Handled();
		}
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply USharedMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FReply SuperReply = Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	if (SuperReply.IsEventHandled())
	{
		return SuperReply;
	}

	if (!InKeyEvent.IsRepeat()
		&& FSlateApplication::Get().GetNavigationActionFromKey(InKeyEvent) == EUINavigationAction::Back)
	{
		UE_LOG(LogSharedUI, Log,
			TEXT("Menu '%s' received semantic Back input from key '%s'."),
			*GetNameSafe(this),
			*InKeyEvent.GetKey().ToString());

		if (HandleBackAction())
		{
			return FReply::Handled();
		}
	}

	return FReply::Unhandled();
}

FReply USharedMenuWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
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

FNavigationReply USharedMenuWidget::NativeOnNavigation(const FGeometry& InGeometry,	const FNavigationEvent& InNavigationEvent, const FNavigationReply& InDefaultReply)
{
	APlayerController* PlayerController = GetOwningPlayer();

	// Only redirect while the menu root itself owns focus. If a child already
	// owns focus, normal navigation should continue.
	if (PlayerController && HasUserFocus(PlayerController))
	{
		UWidget* EntryWidget = NavigationEntryWidget.Resolve(WidgetTree);

		if (EntryWidget)
		{
			return FNavigationReply::Explicit(EntryWidget->TakeWidget());
		}
	}

	// Same containment as USharedModalWidget, and for the same reason: UMG's default Escape lets focus
	// leave the menu. It rarely shows today only because the HUD beneath is usually non-focusable.
	if (bContainNavigation && InDefaultReply.GetBoundaryRule() == EUINavigationRule::Escape)
	{
		return FNavigationReply::Stop();
	}

	return InDefaultReply;
}

bool USharedMenuWidget::IsCloseInputKey(const FKey& Key) const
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

bool USharedMenuWidget::HandleBackAction_Implementation()
{
	ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	USharedUISubsystem* SharedUI = IsValid(LocalPlayer)
		? LocalPlayer->GetSubsystem<USharedUISubsystem>()
		: nullptr;

	return IsValid(SharedUI)
		&& SharedUI->GetActiveMenu() == this
		&& SharedUI->HandleBack();
}

