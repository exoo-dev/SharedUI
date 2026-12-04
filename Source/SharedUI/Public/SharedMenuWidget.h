// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "Types/SharedInputPolicy.h"
#include "SharedMenuWidget.generated.h"

class UInputAction;

UENUM(BlueprintType)
enum class ESharedMenuReplacementPolicy : uint8
{
	BlockReplacement UMETA(DisplayName = "Block Replacement"),
	AllowReplacement UMETA(DisplayName = "Allow Replacement"),
};

/**
 * Base class for menus owned by USharedUISubsystem.
 * A menu declares the input policy it wants; the subsystem stays the authority that applies it.
 */
UCLASS(Abstract, Blueprintable, meta = (DisplayName = "Shared Menu Widget"))
class SHAREDUI_API USharedMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	USharedMenuWidget(const FObjectInitializer& ObjectInitializer);

	/** Returns the input policy requested while this menu is active. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Menu")
	FSharedInputPolicy GetInputPolicy() const;

	/** Changes this menu's policy and reapplies it immediately when this is the active menu. */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Menu")
	void SetInputPolicy(const FSharedInputPolicy& NewInputPolicy);
	
	/**
	 * Returns whether this active menu permits the requested menu to replace it.
	 * Override this to implement class-specific or state-dependent replacement rules.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintPure, Category = "SharedUI|Menu")
	bool CanBeReplacedBy(TSubclassOf<USharedMenuWidget> RequestedMenuClass) const;
	virtual bool CanBeReplacedBy_Implementation(TSubclassOf<USharedMenuWidget> RequestedMenuClass) const;

	/**
	 * Handles semantic UI Back input. The default implementation asks the
	 * owning local player's SharedUI subsystem to close this menu.
	 * Override this for internal page navigation before calling the parent.
	 */
	UFUNCTION(BlueprintNativeEvent, Category = "SharedUI|Menu")
	bool HandleBackAction();
	virtual bool HandleBackAction_Implementation();

protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FNavigationReply NativeOnNavigation(const FGeometry& InGeometry, const FNavigationEvent& InNavigationEvent, const FNavigationReply& InDefaultReply) override;
	
	/**
	 * Optional Enhanced Input action whose currently mapped keyboard/gamepad keys
	 * invoke this menu's Back behavior before child UMG widgets can consume them.
	 * Leave unset when normal Slate or PlayerController routing is sufficient.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shared Menu", AdvancedDisplay)
	TObjectPtr<const UInputAction> CloseInputAction = nullptr;

	
private:
	bool IsCloseInputKey(const FKey& Key) const;

	/** Whether the open-time entry focus has already been applied, so later root focus does not repeat it. */
	bool bAppliedOpenNavigationFocus = false;

	/** Widget that receives focus on the first directional navigation input. */
	UPROPERTY(EditDefaultsOnly, Category = "Shared Menu|Navigation")
	FWidgetChild NavigationEntryWidget;

	/** Focuses NavigationEntryWidget as soon as the menu opens, but only on gamepad. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shared Menu|Navigation", meta = (AllowPrivateAccess = true))
	bool bFocusNavigationEntryOnOpenForGamepad = false;

	/** Keeps directional navigation inside this menu. Disable only for a menu that should let focus leave. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shared Menu|Navigation", meta = (AllowPrivateAccess = true))
	bool bContainNavigation = true;
	
	/** Controls whether a different managed menu may replace this active menu. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shared Menu", meta = (AllowPrivateAccess = true))
	ESharedMenuReplacementPolicy ReplacementPolicy = ESharedMenuReplacementPolicy::BlockReplacement;
	
	/** Policy requested while this menu is the highest active SharedUI layer. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shared Menu", meta = (AllowPrivateAccess = true))
	FSharedInputPolicy InputPolicy;
	
};
