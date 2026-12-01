// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/ICursor.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "Templates/SubclassOf.h"
#include "Types/SharedInputPolicy.h"
#include "Types/SharedInputType.h"
#include "Containers/Ticker.h"
#include "SharedUISubsystem.generated.h"

class APlayerController;
class FSharedAnalogCursor;
class FNavigationConfig;
class SWidget;
class UGameViewportClient;
class USharedInputSubsystem;
class USharedMenuWidget;
class USharedModalWidget;
class UUserWidget;

DECLARE_MULTICAST_DELEGATE_OneParam(FSharedActiveMenuChanged, USharedMenuWidget*);
DECLARE_MULTICAST_DELEGATE_OneParam(FSharedActiveModalChanged, USharedModalWidget*);

/** Broadcasts (to Blueprints) whenever the active menu changes. Null when the menu closed. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSharedMenuChanged, USharedMenuWidget*, Menu);

/** Broadcasts (to Blueprints) whenever the active modal changes. Null when the modal closed. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSharedModalChanged, USharedModalWidget*, Modal);

UCLASS()
class SHAREDUI_API USharedUISubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void PlayerControllerChanged(APlayerController* NewPlayerController) override;

	/**
	 * Creates and displays the requested gameplay HUD for this local player.
	 *
	 * If an instance of the exact class is already active, it is returned and
	 * re-added to the player screen if necessary. A different class replaces
	 * the current HUD only after the new widget has been created successfully.
	 * Passing an invalid class leaves the current HUD unchanged.
	 */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|HUD")
	UUserWidget* SetGameplayHUD(TSubclassOf<UUserWidget> HUDClass);

	/** Removes the active gameplay HUD from its parent and releases it. */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|HUD")
	void RemoveGameplayHUD();

	/** Returns the gameplay HUD instance owned by this subsystem, if any. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|HUD")
	UUserWidget* GetGameplayHUD() const;

	/** Returns whether a valid gameplay HUD is currently attached to the player screen. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|HUD")
	bool HasGameplayHUD() const;

	/**
	 * Creates and displays a menu. A different active menu is replaced only when
	 * that menu's CanBeReplacedBy policy permits the requested class.
	 */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Menu")
	USharedMenuWidget* OpenMenu(TSubclassOf<USharedMenuWidget> MenuClass);

	/**
	 * Closes the requested menu when that exact class is active; otherwise asks
	 * OpenMenu to open it subject to the active menu's replacement policy.
	 */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Menu")
	USharedMenuWidget* ToggleMenu(TSubclassOf<USharedMenuWidget> MenuClass);

	/** Removes and releases the active menu. */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Menu")
	void CloseMenu();

	/** Returns the active menu instance, if any. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Menu")
	USharedMenuWidget* GetActiveMenu() const;

	/** Returns whether a valid menu is currently attached to the player screen. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Menu")
	bool HasActiveMenu() const;

	/** Native notification emitted whenever the authoritative active menu changes. */
	FSharedActiveMenuChanged& OnActiveMenuChanged()	{ return ActiveMenuChangedEvent; }

	/** Creates and displays a modal above the active menu. A second modal is not permitted. */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Modal")
	USharedModalWidget* OpenModal(TSubclassOf<USharedModalWidget> ModalClass);

	/** Removes and releases the active modal. */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Modal")
	void CloseModal();

	/** Returns the active modal instance, if any. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Modal")
	USharedModalWidget* GetActiveModal() const;

	/** Returns whether a valid modal is currently attached to the player screen. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Modal")
	bool HasActiveModal() const;

	/** Native notification emitted whenever the authoritative active modal changes. */
	FSharedActiveModalChanged& OnActiveModalChanged() {	return ActiveModalChangedEvent;	}

	/** The active menu changed, after its input policy was applied. Menu is null when the menu closed. */
	UPROPERTY(BlueprintAssignable, Category = "SharedUI|Menu")
	FSharedMenuChanged OnMenuChanged;

	/** The active modal changed, after its input policy was applied. Modal is null when the modal closed. */
	UPROPERTY(BlueprintAssignable, Category = "SharedUI|Modal")
	FSharedModalChanged OnModalChanged;

	/** Handles Back on the highest active layer: modal first, then menu. */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Input")
	bool HandleBack();

	/**
	 * Resolves and reapplies the policy declared by the highest active UI layer.
	 * Call this before broadcasting a layer change, so listeners observe a settled policy.
	 */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Input")
	void RefreshInputPolicy();

	/** Returns the policy currently requested by the highest active UI layer. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Input")
	FSharedInputPolicy GetCurrentInputPolicy() const { return CurrentInputPolicy; }

	/** Returns whether this local player currently owns an active gamepad software cursor. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Cursor")
	bool IsSoftwareCursorActive() const { return bSoftwareCursorActive; }

	/**
	 * Moves focus to the active layer root so no child keeps a focus highlight while a cursor drives
	 * the UI, remembering the child that had it.
	 *
	 * The root is focused rather than nothing: clearing focus outright would disable the layer's own
	 * navigation redirect and its focus-based Back handling.
	 */
	void SuspendLayerFocusForCursor();

	/**
	 * Returns focus to the child remembered by SuspendLayerFocusForCursor.
	 *
	 * Does nothing when there is no valid child, which leaves the root focused so the layer's first
	 * directional input falls back to its NavigationEntryWidget.
	 */
	void RestoreLayerFocusForNavigation();

private:
	void TryCreateDefaultGameplayHUD();
	void CloseModalInternal(bool bRestoreUnderlyingFocus);

	/** Broadcasts the native and Blueprint menu-change events with the same payload. */
	void NotifyActiveMenuChanged();

	/** Broadcasts the native and Blueprint modal-change events with the same payload. */
	void NotifyActiveModalChanged();
	void HandleApplicationActivationChanged(bool bIsActive);
	void RequestActiveLayerFocusRestore(bool bOnlyIfFocusWasLost = false);
	void RequestUnderlyingFocusRestore(TWeakPtr<SWidget> WidgetToRestore);

	/** False under a GameOnly policy: the game viewport keeps focus so gameplay input keeps flowing. */
	bool CanLayerTakeFocus() const;
	void ApplyInputPolicy(const FSharedInputPolicy& Policy, UUserWidget* WidgetToFocus);
	void RequestCursorPolicyRefresh();
	void ApplyCursorPolicy(const FSharedInputPolicy& Policy, APlayerController* PlayerController);
	void RefreshCursorNavigationPolicy(const FSharedInputPolicy& Policy);
	bool ActivateSoftwareCursor(ESharedGamepadCursorMode CursorMode, APlayerController* PlayerController);
	void DeactivateSoftwareCursor();
	void ConfigureSoftwareCursor(const class USharedUIDeveloperSettings& Settings);
	bool EnsureSoftwareCursorWidget(APlayerController* PlayerController);
	bool ParkCursorForGamepadNoCursor();
	void SetSlateCursorVisibility(bool bSlateCursorVisible, bool bPlatformCursorVisible) const;
	void ReleaseAppliedInputLocks();

	/** Reacts to the input subsystem selecting a different device by re-resolving the cursor policy. */
	UFUNCTION()
	void HandleInputTypeChanged(ESharedInputType NewInputType);

	/** The root gameplay widget owned by this local player. */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> ActiveGameplayHUD = nullptr;

	/** The single menu currently displayed above the gameplay HUD. */
	UPROPERTY(Transient)
	TObjectPtr<USharedMenuWidget> ActiveMenu = nullptr;

	FSharedActiveMenuChanged ActiveMenuChangedEvent;

	/** The single modal currently displayed above the active menu. */
	UPROPERTY(Transient)
	TObjectPtr<USharedModalWidget> ActiveModal = nullptr;

	FSharedActiveModalChanged ActiveModalChangedEvent;

	/** Focus owned by the underlying layer immediately before the current modal opened. */
	TWeakPtr<SWidget> PreviousFocusedWidgetBeforeModal;

	/** Layer child focused before a cursor took over, restored when navigation resumes. */
	TWeakPtr<SWidget> LayerFocusBeforeCursor;

	/** Layer that owned LayerFocusBeforeCursor. Guards against restoring into a layer that is no
	    longer the active one - a menu child must not steal focus from a modal opened over it. */
	TWeakObjectPtr<UUserWidget> LayerFocusBeforeCursorOwner;

	/** Authoritative input-policy state resolved from the highest active SharedUI layer. */
	UPROPERTY(Transient)
	FSharedInputPolicy CurrentInputPolicy;

	/** Per-player input detection this subsystem consumes for cursor decisions and synthetic-pointer glue. */
	TWeakObjectPtr<USharedInputSubsystem> InputSubsystem;

	/** Viewport cursor widget retained and reused between software-cursor activations. */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> SoftwareCursorWidget = nullptr;

	/** Non-UObject Slate input processor registered only while software cursor mode is active. */
	TSharedPtr<FSharedAnalogCursor> SoftwareCursorProcessor;

	/** Viewport state temporarily replaced while SharedUI owns the software cursor. */
	TWeakObjectPtr<UGameViewportClient> SoftwareCursorViewportClient;
	TWeakObjectPtr<APlayerController> SoftwareCursorPlayerController;
	TSharedPtr<SWidget> PreviousSoftwareCursorWidget;
	TEnumAsByte<EMouseCursor::Type> PreviousMouseCursor = EMouseCursor::Default;
	bool bPreviousUseSoftwareCursorWidgets = false;
	bool bPreviousShowMouseCursor = false;
	bool bSoftwareCursorProcessorRegistered = false;
	bool bSoftwareCursorActive = false;
	bool bCursorParkedForGamepadNoCursor = false;
	bool bCursorPolicyRefreshPending = false;
	bool bAcceptCursorPolicyRefresh = true;

	/** One-shot next-frame tickers. FTSTicker rather than world timers: menus pause the game, and the
	    core ticker is unaffected by pause, time dilation or world teardown. Each is replaced rather
	    than stacked, so only the most recent request applies. */
	FTSTicker::FDelegateHandle ActiveLayerFocusRestoreHandle;
	FTSTicker::FDelegateHandle UnderlyingFocusRestoreHandle;
	FTSTicker::FDelegateHandle CursorPolicyRefreshHandle;

	/** Controller receiving the input policy currently owned by SharedUI. */
	TWeakObjectPtr<APlayerController> InputPolicyPlayerController;

	/** Tracks only the ignore contribution applied by this subsystem, preserving other systems' stacks. */
	bool bAppliedIgnoreLookInput = false;
	bool bAppliedIgnoreMoveInput = false;

	/** Slate navigation config on which this subsystem holds a Tab-navigation disable request. */
	TSharedPtr<FNavigationConfig> TabNavigationConfig;

	/** Relevant user navigation config whose left-stick analog navigation is temporarily disabled. */
	TSharedPtr<FNavigationConfig> CursorNavigationConfig;

	FDelegateHandle ApplicationActivationChangedHandle;
};
