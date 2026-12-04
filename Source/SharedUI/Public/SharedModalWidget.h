// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "Types/SharedInputPolicy.h"
#include "SharedModalWidget.generated.h"

class UInputAction;

/** Determines how a modal resolves the input policy it requests from SharedUI. */
UENUM(BlueprintType)
enum class ESharedModalInputPolicyMode : uint8
{
	/** Inherit the active menu policy, or use StandaloneInputPolicy when no menu exists. */
	Inherit,

	/** Always use InputPolicyOverride while this modal is active. */
	Override
};

/**
 * Base class for the single modal layer owned by USharedUISubsystem.
 * A modal takes focus above the active menu without removing it; its policy normally follows that menu.
 */
UCLASS(Abstract, Blueprintable, meta = (DisplayName = "Shared Modal Widget"))
class SHAREDUI_API USharedModalWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	USharedModalWidget(const FObjectInitializer& ObjectInitializer);

	/** Returns how this modal resolves its effective input policy. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Modal")
	ESharedModalInputPolicyMode GetInputPolicyMode() const { return InputPolicyMode; }

	/** Changes the modal policy mode and refreshes SharedUI when this modal is active. */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Modal")
	void SetInputPolicyMode(ESharedModalInputPolicyMode NewMode);

	/** Returns the policy used by an inherited modal when no menu exists underneath it. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Modal")
	FSharedInputPolicy GetStandaloneInputPolicy() const { return StandaloneInputPolicy; }

	/** Changes the policy used by an inherited modal when no menu exists underneath it. */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Modal")
	void SetStandaloneInputPolicy(const FSharedInputPolicy& NewPolicy);

	/** Returns the policy used when InputPolicyMode is Override. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Modal")
	FSharedInputPolicy GetInputPolicyOverride() const {	return InputPolicyOverride; }

	/** Changes the policy used when InputPolicyMode is Override. */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Modal")
	void SetInputPolicyOverride(const FSharedInputPolicy& NewPolicy);

	/** Returns whether Back/Escape may request dismissal of this modal. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Modal")
	bool IsBackActionAllowed() const { return bAllowBackAction;	}

	/** Changes whether Back/Escape may request dismissal of this modal. */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Modal")
	void SetBackActionAllowed(bool bAllowed) { bAllowBackAction = bAllowed;	}

	/**
	 * Handles a request to dismiss this modal. The default closes it through SharedUI.
	 * Override for confirmation/cancellation behavior or to reject dismissal.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "SharedUI|Modal")
	bool RequestDismiss();
	virtual bool RequestDismiss_Implementation();

protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FNavigationReply NativeOnNavigation(const FGeometry& InGeometry, const FNavigationEvent& InNavigationEvent,	const FNavigationReply& InDefaultReply) override;

private:
	bool IsCloseInputKey(const FKey& Key) const;
	void RefreshActivePolicy() const;

	/** Whether the open-time entry focus has already been applied, so later root focus does not repeat it. */
	bool bAppliedOpenNavigationFocus = false;

	/** Optional action whose mapped keys request dismissal before child widgets consume them. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shared Modal|Input",	meta = (AllowPrivateAccess = true, AdvancedDisplay))
	TObjectPtr<const UInputAction> CloseInputAction = nullptr;

	/** Whether semantic Back and CloseInputAction may dismiss this modal. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shared Modal|Input",	meta = (AllowPrivateAccess = true))
	bool bAllowBackAction = true;

	/** Widget that receives focus on the first directional navigation input. */
	UPROPERTY(EditDefaultsOnly, Category = "Shared Modal|Navigation")
	FWidgetChild NavigationEntryWidget;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shared Modal|Navigation", meta = (AllowPrivateAccess = true))
	bool bFocusNavigationEntryOnOpenForGamepad = false;

	/** Keeps directional navigation inside this modal. Disable only for a modal that should let focus leave. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shared Modal|Navigation", meta = (AllowPrivateAccess = true))
	bool bContainNavigation = true;
	
	/** Determines whether the modal inherits or overrides its underlying input policy. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shared Modal|Input",	meta = (AllowPrivateAccess = true))
	ESharedModalInputPolicyMode InputPolicyMode = ESharedModalInputPolicyMode::Inherit;

	/** Used by Inherit when this modal is opened directly above the gameplay HUD. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shared Modal|Input",	meta = (AllowPrivateAccess = true, EditCondition = "InputPolicyMode == ESharedModalInputPolicyMode::Inherit",	EditConditionHides))
	FSharedInputPolicy StandaloneInputPolicy;

	/** Used whenever InputPolicyMode is Override. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shared Modal|Input",	meta = (AllowPrivateAccess = true, EditCondition = "InputPolicyMode == ESharedModalInputPolicyMode::Override", EditConditionHides))
	FSharedInputPolicy InputPolicyOverride;
};
