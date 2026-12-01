// Copyright 2026 Nicolas Pauchet. All rights reserved.

#include "SharedUISubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/NavigationConfig.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/InputDeviceSubsystem.h"
#include "SharedAnalogCursor.h"
#include "SharedInputSubsystem.h"
#include "SharedUIDeveloperSettings.h"
#include "SharedUILog.h"
#include "UnrealClient.h"
#include "SharedMenuWidget.h"
#include "SharedModalWidget.h"
#include "Widgets/SWidget.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SharedUISubsystem)

namespace SharedUISubsystemPrivate
{
	constexpr int32 MenuZOrder = 100;
	constexpr int32 ModalZOrder = 200;

	// Slate's navigation config is application-wide, not per-player, so these overrides are ref-counted
	// globally on purpose. RequestCount tracks outstanding disable requests and bPrevious* captures the
	// value from before the first one, so only the last release restores it. Making either array a
	// per-subsystem member would let one local player's release re-enable navigation that another
	// player still has disabled.
	// Note: entries hold raw FNavigationConfig* and are never cleared on module shutdown, so a PIE
	// restart can leave stale pointers behind.
	struct FTabNavigationOverrideState
	{
		FNavigationConfig* NavigationConfig = nullptr;
		int32 RequestCount = 0;
		bool bPreviousTabNavigation = true;
	};

	TArray<FTabNavigationOverrideState> TabNavigationOverrideStates;

	struct FAnalogNavigationOverrideState
	{
		FNavigationConfig* NavigationConfig = nullptr;
		int32 RequestCount = 0;
		bool bPreviousAnalogNavigation = true;
	};

	TArray<FAnalogNavigationOverrideState> AnalogNavigationOverrideStates;

	TSharedPtr<FNavigationConfig> AcquireTabNavigationDisableRequest()
	{
		if (!FSlateApplication::IsInitialized())
		{
			return nullptr;
		}

		TSharedPtr<FNavigationConfig> NavigationConfig = FSlateApplication::Get().GetNavigationConfig();
		FTabNavigationOverrideState* ExistingState =
			TabNavigationOverrideStates.FindByPredicate(
				[NavigationConfig](const FTabNavigationOverrideState& State)
				{
					return State.NavigationConfig == NavigationConfig.Get();
				});

		if (ExistingState)
		{
			++ExistingState->RequestCount;
			return NavigationConfig;
		}

		FTabNavigationOverrideState& NewState = TabNavigationOverrideStates.AddDefaulted_GetRef();
		NewState.NavigationConfig = NavigationConfig.Get();
		NewState.RequestCount = 1;
		NewState.bPreviousTabNavigation = NavigationConfig->bTabNavigation;
		NavigationConfig->bTabNavigation = false;

		UE_LOG(LogSharedUI, Log,
			TEXT("Disabled Slate Tab and Shift+Tab focus navigation for SharedUI."));
		return NavigationConfig;
	}

	void ReleaseTabNavigationDisableRequest(const TSharedPtr<FNavigationConfig>& NavigationConfig)
	{
		if (!NavigationConfig.IsValid())
		{
			return;
		}

		const int32 StateIndex = TabNavigationOverrideStates.IndexOfByPredicate(
			[NavigationConfig](const FTabNavigationOverrideState& State)
			{
				return State.NavigationConfig == NavigationConfig.Get();
			});
		if (StateIndex == INDEX_NONE)
		{
			return;
		}

		FTabNavigationOverrideState& State = TabNavigationOverrideStates[StateIndex];
		--State.RequestCount;
		if (State.RequestCount > 0)
		{
			return;
		}

		NavigationConfig->bTabNavigation = State.bPreviousTabNavigation;
		TabNavigationOverrideStates.RemoveAtSwap(StateIndex);

		UE_LOG(LogSharedUI, Log,
			TEXT("Restored Slate Tab focus navigation after the final SharedUI request ended."));
	}

	TSharedPtr<FNavigationConfig> AcquireAnalogNavigationDisableRequest(const int32 UserIndex)
	{
		if (!FSlateApplication::IsInitialized())
		{
			return nullptr;
		}

		FSlateApplication& SlateApplication = FSlateApplication::Get();
		TSharedPtr<FNavigationConfig> NavigationConfig;
		if (const TSharedPtr<FSlateUser> SlateUser = SlateApplication.GetUser(UserIndex))
		{
			NavigationConfig = SlateUser->GetUserNavigationConfig();
		}

		if (!NavigationConfig.IsValid())
		{
			NavigationConfig = SlateApplication.GetNavigationConfig();
		}
		FAnalogNavigationOverrideState* ExistingState =
			AnalogNavigationOverrideStates.FindByPredicate(
				[NavigationConfig](const FAnalogNavigationOverrideState& State)
				{
					return State.NavigationConfig == NavigationConfig.Get();
				});

		if (ExistingState)
		{
			++ExistingState->RequestCount;
			return NavigationConfig;
		}

		FAnalogNavigationOverrideState& NewState = AnalogNavigationOverrideStates.AddDefaulted_GetRef();
		NewState.NavigationConfig = NavigationConfig.Get();
		NewState.RequestCount = 1;
		NewState.bPreviousAnalogNavigation = NavigationConfig->bAnalogNavigation;
		NavigationConfig->bAnalogNavigation = false;

		UE_LOG(LogSharedUI, Log,
			TEXT("Disabled Slate left-stick analog navigation while SharedUI owns that stick for its software cursor."));
		return NavigationConfig;
	}

	void ReleaseAnalogNavigationDisableRequest(const TSharedPtr<FNavigationConfig>& NavigationConfig)
	{
		if (!NavigationConfig.IsValid())
		{
			return;
		}

		const int32 StateIndex =
			AnalogNavigationOverrideStates.IndexOfByPredicate(
				[NavigationConfig](const FAnalogNavigationOverrideState& State)
				{
					return State.NavigationConfig == NavigationConfig.Get();
				});
		if (StateIndex == INDEX_NONE)
		{
			return;
		}

		FAnalogNavigationOverrideState& State = AnalogNavigationOverrideStates[StateIndex];
		--State.RequestCount;
		if (State.RequestCount > 0)
		{
			return;
		}

		NavigationConfig->bAnalogNavigation = State.bPreviousAnalogNavigation;
		AnalogNavigationOverrideStates.RemoveAtSwap(StateIndex);

		UE_LOG(LogSharedUI, Log,
			TEXT("Restored Slate left-stick analog navigation after SharedUI released the cursor stick."));
	}
}

void USharedUISubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency(USharedInputSubsystem::StaticClass());
	Super::Initialize(Collection);
	bAcceptCursorPolicyRefresh = true;

	const USharedUIDeveloperSettings* Settings = GetDefault<USharedUIDeveloperSettings>();
	if (!Settings || !Settings->bEnableTabNavigation)
	{
		TabNavigationConfig = SharedUISubsystemPrivate::AcquireTabNavigationDisableRequest();
	}

	if (FSlateApplication::IsInitialized())
	{
		ApplicationActivationChangedHandle = FSlateApplication::Get()
			.OnApplicationActivationStateChanged()
			.AddUObject(this, &ThisClass::HandleApplicationActivationChanged);
	}

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		InputSubsystem = LocalPlayer->GetSubsystem<USharedInputSubsystem>();
		if (USharedInputSubsystem* Input = InputSubsystem.Get())
		{
			Input->OnInputTypeChanged.AddDynamic(this, &ThisClass::HandleInputTypeChanged);
		}
	}

	TryCreateDefaultGameplayHUD();
	RefreshInputPolicy();
}

void USharedUISubsystem::Deinitialize()
{
	bAcceptCursorPolicyRefresh = false;
	bCursorPolicyRefreshPending = false;

	// Pending one-shot tickers hold only weak references, so a stale fire is already harmless -
	// remove them anyway so nothing runs after this subsystem has torn its state down.
	FTSTicker::GetCoreTicker().RemoveTicker(ActiveLayerFocusRestoreHandle);
	FTSTicker::GetCoreTicker().RemoveTicker(UnderlyingFocusRestoreHandle);
	FTSTicker::GetCoreTicker().RemoveTicker(CursorPolicyRefreshHandle);

	if (ApplicationActivationChangedHandle.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get()
			.OnApplicationActivationStateChanged()
			.Remove(ApplicationActivationChangedHandle);
		ApplicationActivationChangedHandle.Reset();
	}

	if (USharedInputSubsystem* Input = InputSubsystem.Get())
	{
		Input->OnInputTypeChanged.RemoveDynamic(this, &ThisClass::HandleInputTypeChanged);
	}
	InputSubsystem.Reset();

	CloseModalInternal(false);
	CloseMenu();
	RemoveGameplayHUD();
	DeactivateSoftwareCursor();
	SoftwareCursorWidget = nullptr;
	SharedUISubsystemPrivate::ReleaseAnalogNavigationDisableRequest(CursorNavigationConfig);
	CursorNavigationConfig.Reset();
	ReleaseAppliedInputLocks();
	SharedUISubsystemPrivate::ReleaseTabNavigationDisableRequest(TabNavigationConfig);
	TabNavigationConfig.Reset();
	Super::Deinitialize();
}

void USharedUISubsystem::HandleInputTypeChanged(const ESharedInputType NewInputType)
{
	RequestCursorPolicyRefresh();

	// The mouse is always cursor-driven, so hand focus to the layer root. Returning to the gamepad
	// resumes navigation: the software cursor activates parked, and a disabled cursor policy has no
	// cursor to hand over to in the first place.
	if (NewInputType == ESharedInputType::MouseAndKeyboard)
	{
		SuspendLayerFocusForCursor();
	}
	else
	{
		RestoreLayerFocusForNavigation();
	}

	UE_LOG(LogSharedUI, Log,
		TEXT("Input type changed for local player '%s': now '%s'."),
		*GetNameSafe(GetLocalPlayer()),
		*UEnum::GetValueAsString(NewInputType));
}


void USharedUISubsystem::PlayerControllerChanged(APlayerController* NewPlayerController)
{
	Super::PlayerControllerChanged(NewPlayerController);
	DeactivateSoftwareCursor();
	bCursorParkedForGamepadNoCursor = false;
	ReleaseAppliedInputLocks();

	TSubclassOf<UUserWidget> HUDClassToRestore;
	if (IsValid(ActiveGameplayHUD))
	{
		HUDClassToRestore = ActiveGameplayHUD->GetClass();
	}

	CloseModalInternal(false);
	CloseMenu();
	RemoveGameplayHUD();

	if (!IsValid(NewPlayerController))
	{
		return;
	}

	if (IsValid(HUDClassToRestore))
	{
		SetGameplayHUD(HUDClassToRestore);
	}
	else
	{
		TryCreateDefaultGameplayHUD();
	}

	RefreshInputPolicy();
}

UUserWidget* USharedUISubsystem::SetGameplayHUD(TSubclassOf<UUserWidget> HUDClass)
{
	if (!IsValid(HUDClass))
	{
		UE_LOG(LogSharedUI, Warning,
			TEXT("SetGameplayHUD was called without a valid HUD class for local player '%s'."),
			*GetNameSafe(GetLocalPlayer()));
		return ActiveGameplayHUD;
	}

	if (IsValid(ActiveGameplayHUD) && ActiveGameplayHUD->GetClass() == HUDClass)
	{
		if (!ActiveGameplayHUD->IsInViewport() && !ActiveGameplayHUD->AddToPlayerScreen())
		{
			UE_LOG(LogSharedUI, Warning,
				TEXT("Could not re-add gameplay HUD '%s' to the player screen for local player '%s'."),
				*GetNameSafe(ActiveGameplayHUD),
				*GetNameSafe(GetLocalPlayer()));
		}

		RefreshInputPolicy();
		return ActiveGameplayHUD;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UWorld* World = GetWorld();
	APlayerController* PlayerController = LocalPlayer && World
		? LocalPlayer->GetPlayerController(World)
		: nullptr;

	if (!IsValid(PlayerController))
	{
		UE_LOG(LogSharedUI, Warning,
			TEXT("Could not create gameplay HUD '%s': local player '%s' has no valid PlayerController."),
			*GetNameSafe(HUDClass.Get()),
			*GetNameSafe(LocalPlayer));
		return ActiveGameplayHUD;
	}

	UUserWidget* NewGameplayHUD = CreateWidget<UUserWidget>(PlayerController, HUDClass);
	if (!IsValid(NewGameplayHUD))
	{
		UE_LOG(LogSharedUI, Error,
			TEXT("Failed to create gameplay HUD '%s' for local player '%s'."),
			*GetNameSafe(HUDClass.Get()),
			*GetNameSafe(LocalPlayer));
		return ActiveGameplayHUD;
	}

	if (IsValid(ActiveGameplayHUD))
	{
		ActiveGameplayHUD->RemoveFromParent();
	}

	ActiveGameplayHUD = NewGameplayHUD;

	if (!ActiveGameplayHUD->AddToPlayerScreen())
	{
		UE_LOG(LogSharedUI, Warning,
			TEXT("Gameplay HUD '%s' was created but could not be added to the player screen for local player '%s'."),
			*GetNameSafe(ActiveGameplayHUD),
			*GetNameSafe(LocalPlayer));
	}

	RefreshInputPolicy();
	return ActiveGameplayHUD;
}

void USharedUISubsystem::RemoveGameplayHUD()
{
	if (IsValid(ActiveGameplayHUD))
	{
		ActiveGameplayHUD->RemoveFromParent();
	}

	ActiveGameplayHUD = nullptr;
	RefreshInputPolicy();
}

UUserWidget* USharedUISubsystem::GetGameplayHUD() const
{
	return ActiveGameplayHUD;
}

bool USharedUISubsystem::HasGameplayHUD() const
{
	return IsValid(ActiveGameplayHUD) && ActiveGameplayHUD->IsInViewport();
}

USharedMenuWidget* USharedUISubsystem::OpenMenu(TSubclassOf<USharedMenuWidget> MenuClass)
{
	if (!IsValid(MenuClass))
	{
		UE_LOG(LogSharedUI, Warning,
			TEXT("OpenMenu was called without a valid menu class for local player '%s'."),
			*GetNameSafe(GetLocalPlayer()));
		return ActiveMenu;
	}

	if (IsValid(ActiveModal))
	{
		UE_LOG(LogSharedUI, Log,
			TEXT("Menu class '%s' cannot open while modal '%s' is active."),
			*GetNameSafe(MenuClass.Get()),
			*GetNameSafe(ActiveModal));
		return ActiveMenu;
	}

	if (IsValid(ActiveMenu) && ActiveMenu->GetClass() == MenuClass)
	{
		if (!ActiveMenu->IsInViewport()
			&& !ActiveMenu->AddToPlayerScreen(SharedUISubsystemPrivate::MenuZOrder))
		{
			UE_LOG(LogSharedUI, Warning,
				TEXT("Could not re-add menu '%s' to the player screen for local player '%s'."),
				*GetNameSafe(ActiveMenu),
				*GetNameSafe(GetLocalPlayer()));
		}

		RefreshInputPolicy();
		RequestActiveLayerFocusRestore(true);
		return ActiveMenu;
	}

	if (IsValid(ActiveMenu) && !ActiveMenu->CanBeReplacedBy(MenuClass))
	{
		UE_LOG(LogSharedUI, Log,
			TEXT("Menu '%s' blocked replacement by menu class '%s'. Close the active menu first."),
			*GetNameSafe(ActiveMenu),
			*GetNameSafe(MenuClass.Get()));
		return ActiveMenu;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UWorld* World = GetWorld();
	APlayerController* PlayerController = LocalPlayer && World
		? LocalPlayer->GetPlayerController(World)
		: nullptr;

	if (!IsValid(PlayerController))
	{
		UE_LOG(LogSharedUI, Warning,
			TEXT("Could not create menu '%s': local player '%s' has no valid PlayerController."),
			*GetNameSafe(MenuClass.Get()),
			*GetNameSafe(LocalPlayer));
		return ActiveMenu;
	}

	USharedMenuWidget* NewMenu = CreateWidget<USharedMenuWidget>(PlayerController, MenuClass);
	if (!IsValid(NewMenu))
	{
		UE_LOG(LogSharedUI, Error,
			TEXT("Failed to create menu '%s' for local player '%s'."),
			*GetNameSafe(MenuClass.Get()),
			*GetNameSafe(LocalPlayer));
		return ActiveMenu;
	}

	if (IsValid(ActiveMenu))
	{
		ActiveMenu->RemoveFromParent();
	}

	ActiveMenu = NewMenu;

	if (!ActiveMenu->AddToPlayerScreen(SharedUISubsystemPrivate::MenuZOrder))
	{
		UE_LOG(LogSharedUI, Warning,
			TEXT("Menu '%s' was created but could not be added to the player screen for local player '%s'."),
			*GetNameSafe(ActiveMenu),
			*GetNameSafe(LocalPlayer));
	}

	RefreshInputPolicy();
	NotifyActiveMenuChanged();
	RequestActiveLayerFocusRestore(true);
	return ActiveMenu;
}

USharedMenuWidget* USharedUISubsystem::ToggleMenu(TSubclassOf<USharedMenuWidget> MenuClass)
{
	if (IsValid(ActiveModal))
	{
		UE_LOG(LogSharedUI, Log,
			TEXT("Menu class '%s' cannot toggle while modal '%s' is active."),
			*GetNameSafe(MenuClass.Get()),
			*GetNameSafe(ActiveModal));
		return ActiveMenu;
	}

	if (IsValid(MenuClass) && IsValid(ActiveMenu) && ActiveMenu->GetClass() == MenuClass)
	{
		CloseMenu();
		return nullptr;
	}

	return OpenMenu(MenuClass);
}

void USharedUISubsystem::CloseMenu()
{
	if (IsValid(ActiveModal))
	{
		UE_LOG(LogSharedUI, Log,
			TEXT("Menu '%s' cannot close while modal '%s' is active."),
			*GetNameSafe(ActiveMenu),
			*GetNameSafe(ActiveModal));
		return;
	}

	const bool bHadActiveMenu = IsValid(ActiveMenu);
	if (bHadActiveMenu)
	{
		ActiveMenu->RemoveFromParent();
	}

	ActiveMenu = nullptr;
	RefreshInputPolicy();
	if (bHadActiveMenu)
	{
		NotifyActiveMenuChanged();
	}
}

USharedMenuWidget* USharedUISubsystem::GetActiveMenu() const
{
	return ActiveMenu;
}

bool USharedUISubsystem::HasActiveMenu() const
{
	return IsValid(ActiveMenu);
}

USharedModalWidget* USharedUISubsystem::OpenModal(TSubclassOf<USharedModalWidget> ModalClass)
{
	if (!IsValid(ModalClass))
	{
		UE_LOG(LogSharedUI, Warning,
			TEXT("OpenModal was called without a valid modal class for local player '%s'."),
			*GetNameSafe(GetLocalPlayer()));
		return ActiveModal;
	}

	if (IsValid(ActiveModal))
	{
		if (ActiveModal->GetClass() == ModalClass)
		{
			if (!ActiveModal->IsInViewport()
				&& !ActiveModal->AddToPlayerScreen(
					SharedUISubsystemPrivate::ModalZOrder))
			{
				UE_LOG(LogSharedUI, Warning,
					TEXT("Could not re-add modal '%s' to the player screen for local player '%s'."),
					*GetNameSafe(ActiveModal),
					*GetNameSafe(GetLocalPlayer()));
			}

			RefreshInputPolicy();
			RequestActiveLayerFocusRestore(true);
			return ActiveModal;
		}

		UE_LOG(LogSharedUI, Log,
			TEXT("Modal '%s' blocked opening modal class '%s'. Resolve the active modal first."),
			*GetNameSafe(ActiveModal),
			*GetNameSafe(ModalClass.Get()));
		return ActiveModal;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UWorld* World = GetWorld();
	APlayerController* PlayerController = LocalPlayer && World
		? LocalPlayer->GetPlayerController(World)
		: nullptr;
	if (!IsValid(PlayerController))
	{
		UE_LOG(LogSharedUI, Warning,
			TEXT("Could not create modal '%s': local player '%s' has no valid PlayerController."),
			*GetNameSafe(ModalClass.Get()),
			*GetNameSafe(LocalPlayer));
		return ActiveModal;
	}

	USharedModalWidget* NewModal = CreateWidget<USharedModalWidget>(PlayerController, ModalClass);
	if (!IsValid(NewModal))
	{
		UE_LOG(LogSharedUI, Error,
			TEXT("Failed to create modal '%s' for local player '%s'."),
			*GetNameSafe(ModalClass.Get()),
			*GetNameSafe(LocalPlayer));
		return ActiveModal;
	}

	PreviousFocusedWidgetBeforeModal.Reset();
	if (FSlateApplication::IsInitialized())
	{
		if (const TSharedPtr<FSlateUser> SlateUser = LocalPlayer->GetSlateUser())
		{
			PreviousFocusedWidgetBeforeModal = SlateUser->GetFocusedWidget();
		}
	}

	ActiveModal = NewModal;
	if (!ActiveModal->AddToPlayerScreen(SharedUISubsystemPrivate::ModalZOrder))
	{
		UE_LOG(LogSharedUI, Warning,
			TEXT("Modal '%s' was created but could not be added to the player screen for local player '%s'."),
			*GetNameSafe(ActiveModal),
			*GetNameSafe(LocalPlayer));
	}

	RefreshInputPolicy();
	NotifyActiveModalChanged();
	RequestActiveLayerFocusRestore(true);
	return ActiveModal;
}

void USharedUISubsystem::CloseModal()
{
	CloseModalInternal(true);
}

void USharedUISubsystem::CloseModalInternal(const bool bRestoreUnderlyingFocus)
{
	if (!IsValid(ActiveModal))
	{
		PreviousFocusedWidgetBeforeModal.Reset();
		return;
	}

	const TWeakPtr<SWidget> WidgetToRestore = PreviousFocusedWidgetBeforeModal;
	PreviousFocusedWidgetBeforeModal.Reset();

	ActiveModal->RemoveFromParent();
	ActiveModal = nullptr;
	RefreshInputPolicy();
	NotifyActiveModalChanged();
	if (bRestoreUnderlyingFocus)
	{
		RequestUnderlyingFocusRestore(WidgetToRestore);
	}
}

void USharedUISubsystem::NotifyActiveMenuChanged()
{
	// Captured first: a native listener may close or replace the menu before the Blueprint event runs.
	USharedMenuWidget* ChangedMenu = ActiveMenu;
	ActiveMenuChangedEvent.Broadcast(ChangedMenu);
	OnMenuChanged.Broadcast(ChangedMenu);
}

void USharedUISubsystem::NotifyActiveModalChanged()
{
	USharedModalWidget* ChangedModal = ActiveModal;
	ActiveModalChangedEvent.Broadcast(ChangedModal);
	OnModalChanged.Broadcast(ChangedModal);
}

USharedModalWidget* USharedUISubsystem::GetActiveModal() const
{
	return ActiveModal;
}

bool USharedUISubsystem::HasActiveModal() const
{
	return IsValid(ActiveModal);
}

bool USharedUISubsystem::HandleBack()
{
	if (IsValid(ActiveModal))
	{
		// A modal always owns the Back route. When its Back action is disabled,
		// consume the request without allowing it to reach the underlying menu.
		if (!ActiveModal->IsBackActionAllowed())
		{
			return true;
		}

		return ActiveModal->RequestDismiss();
	}

	if (!IsValid(ActiveMenu))
	{
		return false;
	}

	CloseMenu();
	return true;
}

void USharedUISubsystem::RefreshInputPolicy()
{
	const USharedUIDeveloperSettings* Settings = GetDefault<USharedUIDeveloperSettings>();
	const FSharedInputPolicy GameplayFallback = Settings
		? Settings->DefaultGameplayInputPolicy
		: FSharedInputPolicy();

	UUserWidget* PolicyWidget = ActiveGameplayHUD;
	FSharedInputPolicy Policy = GameplayFallback;

	if (IsValid(ActiveMenu))
	{
		PolicyWidget = ActiveMenu;
		Policy = ActiveMenu->GetInputPolicy();
	}

	if (IsValid(ActiveModal))
	{
		PolicyWidget = ActiveModal;
		if (ActiveModal->GetInputPolicyMode()
			== ESharedModalInputPolicyMode::Override)
		{
			Policy = ActiveModal->GetInputPolicyOverride();
		}
		else if (!IsValid(ActiveMenu))
		{
			Policy = ActiveModal->GetStandaloneInputPolicy();
		}
	}

	CurrentInputPolicy = Policy;
	ApplyInputPolicy(CurrentInputPolicy, PolicyWidget);
}

void USharedUISubsystem::TryCreateDefaultGameplayHUD()
{
	if (IsValid(ActiveGameplayHUD))
	{
		return;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UWorld* World = GetWorld();
	APlayerController* PlayerController = LocalPlayer && World
		? LocalPlayer->GetPlayerController(World)
		: nullptr;

	if (!IsValid(PlayerController))
	{
		return;
	}

	const USharedUIDeveloperSettings* Settings = GetDefault<USharedUIDeveloperSettings>();
	if (!Settings || Settings->DefaultGameplayHUDClass.IsNull())
	{
		return;
	}

	UClass* DefaultHUDClass = Settings->DefaultGameplayHUDClass.LoadSynchronous();
	if (!IsValid(DefaultHUDClass))
	{
		UE_LOG(LogSharedUI, Error,
			TEXT("Failed to load the configured Default Gameplay HUD class for local player '%s'."),
			*GetNameSafe(LocalPlayer));
		return;
	}

	SetGameplayHUD(DefaultHUDClass);
}

void USharedUISubsystem::HandleApplicationActivationChanged(bool bIsActive)
{
	if (!bIsActive)
	{
		return;
	}

	RequestCursorPolicyRefresh();

	if (IsValid(ActiveModal) || IsValid(ActiveMenu))
	{
		RequestActiveLayerFocusRestore();
	}
}

void USharedUISubsystem::RequestActiveLayerFocusRestore(const bool bOnlyIfFocusWasLost)
{
	UUserWidget* ActiveLayer = nullptr;
	if (IsValid(ActiveModal))
	{
		ActiveLayer = ActiveModal;
	}
	else if (IsValid(ActiveMenu))
	{
		ActiveLayer = ActiveMenu;
	}
	if (!IsValid(ActiveLayer))
	{
		return;
	}

	// A click that opens/replaces a layer, or reactivating the application, can update focus again after
	// the current callback, so this is deferred by one frame. FTSTicker rather than a world timer: menus
	// commonly pause the game, and the core ticker runs regardless of pause, time dilation or world.
	// A pending request is replaced rather than stacked, so only the most recent one applies.
	FTSTicker::GetCoreTicker().RemoveTicker(ActiveLayerFocusRestoreHandle);

	TWeakObjectPtr<USharedUISubsystem> WeakThis(this);
	TWeakObjectPtr<UUserWidget> WeakLayer(ActiveLayer);
	ActiveLayerFocusRestoreHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
		[WeakThis, WeakLayer, bOnlyIfFocusWasLost](float) -> bool
		{
			USharedUISubsystem* SharedUI = WeakThis.Get();
			if (!IsValid(SharedUI))
			{
				return false;
			}

			SharedUI->ActiveLayerFocusRestoreHandle.Reset();
			if (!WeakLayer.IsValid())
			{
				return false;
			}

			UUserWidget* CurrentLayer = nullptr;
			if (IsValid(SharedUI->ActiveModal))
			{
				CurrentLayer = SharedUI->ActiveModal;
			}
			else if (IsValid(SharedUI->ActiveMenu))
			{
				CurrentLayer = SharedUI->ActiveMenu;
			}
			if (CurrentLayer != WeakLayer.Get() || !SharedUI->CanLayerTakeFocus())
			{
				return false;
			}

			ULocalPlayer* LocalPlayer = SharedUI->GetLocalPlayer();
			UWorld* World = SharedUI->GetWorld();
			APlayerController* PlayerController = LocalPlayer && World ? LocalPlayer->GetPlayerController(World) : nullptr;
			if (!IsValid(PlayerController))
			{
				return false;
			}

			if (bOnlyIfFocusWasLost
				&& (CurrentLayer->HasUserFocus(PlayerController) || CurrentLayer->HasUserFocusedDescendants(PlayerController)))
			{
				return false;
			}

			UE_LOG(LogSharedUI, Log, TEXT("Restoring focus to active UI layer '%s'."), *GetNameSafe(CurrentLayer));
			CurrentLayer->SetUserFocus(PlayerController);
			return false;
		}), 0.0f);
}

void USharedUISubsystem::RequestUnderlyingFocusRestore(TWeakPtr<SWidget> WidgetToRestore)
{
	// Deferred and coalesced for the same reasons as RequestActiveLayerFocusRestore above.
	FTSTicker::GetCoreTicker().RemoveTicker(UnderlyingFocusRestoreHandle);

	TWeakObjectPtr<USharedUISubsystem> WeakThis(this);
	UnderlyingFocusRestoreHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
		[WeakThis, WidgetToRestore](float) -> bool
		{
			USharedUISubsystem* SharedUI = WeakThis.Get();
			if (!IsValid(SharedUI))
			{
				return false;
			}

			SharedUI->UnderlyingFocusRestoreHandle.Reset();
			if (IsValid(SharedUI->ActiveModal) || !SharedUI->CanLayerTakeFocus())
			{
				return false;
			}

			if (FSlateApplication::IsInitialized())
			{
				ULocalPlayer* LocalPlayer = SharedUI->GetLocalPlayer();
				const TSharedPtr<FSlateUser> SlateUser = IsValid(LocalPlayer) ? LocalPlayer->GetSlateUser() : nullptr;
				const TSharedPtr<SWidget> RestoredWidget = WidgetToRestore.Pin();
				if (SlateUser.IsValid()
					&& RestoredWidget.IsValid()
					&& FSlateApplication::Get().FindWidgetWindow(RestoredWidget.ToSharedRef()).IsValid())
				{
					SlateUser->SetFocus(RestoredWidget.ToSharedRef(), EFocusCause::SetDirectly);
					return false;
				}
			}

			SharedUI->RequestActiveLayerFocusRestore();
			return false;
		}), 0.0f);
}

bool USharedUISubsystem::CanLayerTakeFocus() const
{
	return CurrentInputPolicy.InputMode != ESharedInputMode::GameOnly;
}

void USharedUISubsystem::ApplyInputPolicy(const FSharedInputPolicy& Policy, UUserWidget* WidgetToFocus)
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UWorld* World = GetWorld();
	APlayerController* PlayerController = LocalPlayer && World
		? LocalPlayer->GetPlayerController(World)
		: nullptr;

	if (!IsValid(PlayerController))
	{
		DeactivateSoftwareCursor();
		ReleaseAppliedInputLocks();
		return;
	}

	if (InputPolicyPlayerController.Get() != PlayerController)
	{
		ReleaseAppliedInputLocks();
		InputPolicyPlayerController = PlayerController;
	}

	UE_LOG(LogSharedUI, Log,
		TEXT("Applying input policy: Widget='%s', InputMode='%s', ShowCursor=%s, GamepadCursorMode='%s', IgnoreLook=%s, IgnoreMove=%s."),
		*GetNameSafe(WidgetToFocus),
		*UEnum::GetValueAsString(Policy.InputMode),
		Policy.bShowCursor ? TEXT("true") : TEXT("false"),
		*UEnum::GetValueAsString(Policy.GamepadCursorMode),
		Policy.bIgnoreLookInput ? TEXT("true") : TEXT("false"),
		Policy.bIgnoreMoveInput ? TEXT("true") : TEXT("false"));

	// SetInputMode below changes mouse capture, and releasing capture makes the OS restore the cursor
	// to its pre-capture position. That arrives as one large genuine mouse move, which would otherwise
	// read as the player switching to mouse a frame after every gamepad-opened menu - tearing the
	// software cursor down and showing the platform cursor instead.
	if (USharedInputSubsystem* Input = InputSubsystem.Get())
	{
		Input->SuppressMouseMotionDetection();
	}

	const EMouseLockMode MouseLockMode = Policy.bLockMouseToViewport
		? EMouseLockMode::LockAlways
		: EMouseLockMode::DoNotLock;
	TSharedPtr<SWidget> SlateWidgetToFocus;
	if (IsValid(WidgetToFocus))
	{
		SlateWidgetToFocus = WidgetToFocus->TakeWidget();
	}

	switch (Policy.InputMode)
	{
	case ESharedInputMode::GameAndUI:
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetWidgetToFocus(SlateWidgetToFocus);
		InputMode.SetLockMouseToViewportBehavior(MouseLockMode);
		InputMode.SetHideCursorDuringCapture(Policy.bHideCursorDuringCapture);
		PlayerController->SetInputMode(InputMode);
		break;
	}

	case ESharedInputMode::UIOnly:
	{
		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(SlateWidgetToFocus);
		InputMode.SetLockMouseToViewportBehavior(MouseLockMode);
		PlayerController->SetInputMode(InputMode);
		break;
	}

	case ESharedInputMode::GameOnly:
	default:
	{
		FInputModeGameOnly InputMode;
		PlayerController->SetInputMode(InputMode);
		break;
	}
	}

	RequestCursorPolicyRefresh();

	if (bAppliedIgnoreLookInput != Policy.bIgnoreLookInput)
	{
		PlayerController->SetIgnoreLookInput(Policy.bIgnoreLookInput);
		bAppliedIgnoreLookInput = Policy.bIgnoreLookInput;
	}

	if (bAppliedIgnoreMoveInput != Policy.bIgnoreMoveInput)
	{
		PlayerController->SetIgnoreMoveInput(Policy.bIgnoreMoveInput);
		bAppliedIgnoreMoveInput = Policy.bIgnoreMoveInput;
	}
}

void USharedUISubsystem::SuspendLayerFocusForCursor()
{
	UUserWidget* ActiveLayer = IsValid(ActiveModal)
		? static_cast<UUserWidget*>(ActiveModal)
		: static_cast<UUserWidget*>(ActiveMenu);
	APlayerController* PlayerController = InputPolicyPlayerController.Get();
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!IsValid(ActiveLayer) || !IsValid(PlayerController) || !IsValid(LocalPlayer)
		|| !FSlateApplication::IsInitialized() || !CanLayerTakeFocus())
	{
		return;
	}

	const TSharedPtr<SWidget> LayerWidget = ActiveLayer->GetCachedWidget();
	const TSharedPtr<SWidget> FocusedWidget =
		FSlateApplication::Get().GetUserFocusedWidget(LocalPlayer->GetLocalPlayerIndex());

	// Only a child is worth remembering. Recording the root would make the restore a no-op that
	// still suppressed the NavigationEntryWidget fallback.
	if (FocusedWidget.IsValid() && FocusedWidget != LayerWidget)
	{
		LayerFocusBeforeCursor = FocusedWidget;
		LayerFocusBeforeCursorOwner = ActiveLayer;
	}

	ActiveLayer->SetUserFocus(PlayerController);
}

void USharedUISubsystem::RestoreLayerFocusForNavigation()
{
	const TSharedPtr<SWidget> WidgetToFocus = LayerFocusBeforeCursor.Pin();
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!WidgetToFocus.IsValid() || !IsValid(LocalPlayer) || !FSlateApplication::IsInitialized() || !CanLayerTakeFocus())
	{
		return;
	}

	// The layer that owned this focus must still be the active one, or the restore would pull focus out
	// of whatever opened on top of it.
	const UUserWidget* ActiveLayer = IsValid(ActiveModal)
		? static_cast<UUserWidget*>(ActiveModal)
		: static_cast<UUserWidget*>(ActiveMenu);
	if (LayerFocusBeforeCursorOwner.Get() != ActiveLayer)
	{
		LayerFocusBeforeCursor.Reset();
		LayerFocusBeforeCursorOwner.Reset();
		return;
	}

	// A widget that has since been hidden, disabled or detached must not swallow the restore - leaving
	// the root focused lets the layer fall back to its entry widget.
	if (!WidgetToFocus->GetVisibility().IsVisible() || !WidgetToFocus->IsEnabled())
	{
		LayerFocusBeforeCursor.Reset();
		return;
	}

	FSlateApplication::Get().SetUserFocus(
		LocalPlayer->GetLocalPlayerIndex(),
		WidgetToFocus,
		EFocusCause::SetDirectly);
}

void USharedUISubsystem::RequestCursorPolicyRefresh()
{
	if (!bAcceptCursorPolicyRefresh || bCursorPolicyRefreshPending)
	{
		return;
	}

	// Input-method changes are detected while Slate is iterating its input
	// preprocessors. Applying the policy synchronously can then unregister this
	// cursor from a nested mouse-move dispatch and invalidate Slate's ranged-for.
	// Coalesce policy changes and apply the latest authoritative state after the
	// current input dispatch has unwound.
	bCursorPolicyRefreshPending = true;
	TWeakObjectPtr<USharedUISubsystem> WeakThis(this);
	CursorPolicyRefreshHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
		[WeakThis](float) -> bool
		{
			USharedUISubsystem* SharedUI = WeakThis.Get();
			if (!IsValid(SharedUI))
			{
				return false;
			}

			SharedUI->CursorPolicyRefreshHandle.Reset();
			SharedUI->bCursorPolicyRefreshPending = false;
			if (!SharedUI->bAcceptCursorPolicyRefresh)
			{
				return false;
			}

			ULocalPlayer* LocalPlayer = SharedUI->GetLocalPlayer();
			UWorld* World = SharedUI->GetWorld();
			APlayerController* PlayerController = LocalPlayer && World ? LocalPlayer->GetPlayerController(World) : nullptr;
			SharedUI->ApplyCursorPolicy(SharedUI->CurrentInputPolicy, PlayerController);
			return false;
		}), 0.0f);
}

void USharedUISubsystem::ApplyCursorPolicy(const FSharedInputPolicy& Policy, APlayerController* PlayerController)
{
	RefreshCursorNavigationPolicy(Policy);

	if (!IsValid(PlayerController))
	{
		DeactivateSoftwareCursor();
		bCursorParkedForGamepadNoCursor = false;
		return;
	}

	const USharedInputSubsystem* Input = InputSubsystem.Get();
	if (!Input || !Input->IsUsingGamepad())
	{
		DeactivateSoftwareCursor();
		bCursorParkedForGamepadNoCursor = false;
		PlayerController->CurrentMouseCursor = PlayerController->DefaultMouseCursor;
		PlayerController->SetShowMouseCursor(Policy.bShowCursor);
		SetSlateCursorVisibility(Policy.bShowCursor, Policy.bShowCursor);

		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().QueryCursor();
		}
		return;
	}

	if (Policy.GamepadCursorMode != ESharedGamepadCursorMode::Disabled)
	{
		bCursorParkedForGamepadNoCursor = false;
		if (ActivateSoftwareCursor(
			Policy.GamepadCursorMode,
			PlayerController))
		{
			return;
		}
	}

	DeactivateSoftwareCursor();
	PlayerController->CurrentMouseCursor = PlayerController->DefaultMouseCursor;
	PlayerController->SetShowMouseCursor(false);

	if (Policy.GamepadCursorMode == ESharedGamepadCursorMode::Disabled
		&& !bCursorParkedForGamepadNoCursor)
	{
		bCursorParkedForGamepadNoCursor = ParkCursorForGamepadNoCursor();
	}

	SetSlateCursorVisibility(false, false);

	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().QueryCursor();
	}
}

bool USharedUISubsystem::ParkCursorForGamepadNoCursor()
{
	if (!FSlateApplication::IsInitialized())
	{
		return false;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const UWorld* World = GetWorld();
	UGameViewportClient* GameViewport = World
		? World->GetGameViewport()
		: nullptr;
	if (!IsValid(LocalPlayer)
		|| !IsValid(GameViewport)
		|| !GameViewport->GetWindow().IsValid()
		|| !GameViewport->Viewport)
	{
		return false;
	}

	const TSharedPtr<FSlateUser> SlateUser = LocalPlayer->GetSlateUser();
	if (!SlateUser.IsValid())
	{
		return false;
	}

	const FIntPoint ParkedPosition = GameViewport->Viewport->ViewportToVirtualDesktopPixel(FVector2D(0.025f, 0.025f));

	if (USharedInputSubsystem* Input = InputSubsystem.Get())
	{
		Input->NotifySyntheticPointerMove(FVector2D(ParkedPosition));
	}

	SlateUser->SetCursorPosition(ParkedPosition.X, ParkedPosition.Y);

	return true;
}

void USharedUISubsystem::RefreshCursorNavigationPolicy(const FSharedInputPolicy& Policy)
{
	const bool bShouldDisableLeftStickNavigation = Policy.GamepadCursorMode == ESharedGamepadCursorMode::LeftThumbstick;
	if (bShouldDisableLeftStickNavigation)
	{
		if (!CursorNavigationConfig.IsValid()
			&& FSlateApplication::IsInitialized())
		{
			int32 SlateUserIndex = 0;
			if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
			{
				if (const TSharedPtr<FSlateUser> SlateUser = LocalPlayer->GetSlateUser())
				{
					SlateUserIndex = SlateUser->GetUserIndex();
				}
				else
				{
					SlateUserIndex = LocalPlayer->GetLocalPlayerIndex();
				}
			}

			CursorNavigationConfig = SharedUISubsystemPrivate::AcquireAnalogNavigationDisableRequest(SlateUserIndex);
		}

		return;
	}

	SharedUISubsystemPrivate::ReleaseAnalogNavigationDisableRequest(CursorNavigationConfig);
	CursorNavigationConfig.Reset();
}

bool USharedUISubsystem::ActivateSoftwareCursor(const ESharedGamepadCursorMode CursorMode, APlayerController* PlayerController)
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UGameViewportClient* ViewportClient = IsValid(LocalPlayer)
		? LocalPlayer->ViewportClient
		: nullptr;
	const USharedUIDeveloperSettings* Settings = GetDefault<USharedUIDeveloperSettings>();
	if (!IsValid(PlayerController) || !IsValid(LocalPlayer)
		|| !IsValid(ViewportClient) || !Settings
		|| !FSlateApplication::IsInitialized())
	{
		DeactivateSoftwareCursor();
		return false;
	}

	if (bSoftwareCursorActive
		&& (SoftwareCursorPlayerController.Get() != PlayerController
			|| SoftwareCursorViewportClient.Get() != ViewportClient))
	{
		DeactivateSoftwareCursor();
	}

	if (!EnsureSoftwareCursorWidget(PlayerController))
	{
		DeactivateSoftwareCursor();
		return false;
	}

	if (!SoftwareCursorProcessor.IsValid())
	{
		int32 SlateUserIndex = LocalPlayer->GetLocalPlayerIndex();
		if (const TSharedPtr<FSlateUser> SlateUser = LocalPlayer->GetSlateUser())
		{
			SlateUserIndex = SlateUser->GetUserIndex();
		}
		SoftwareCursorProcessor = MakeShared<FSharedAnalogCursor>(*LocalPlayer, SlateUserIndex, CursorMode);

		if (USharedInputSubsystem* Input = InputSubsystem.Get())
		{
			TWeakPtr<FSharedAnalogCursor> WeakCursor = SoftwareCursorProcessor;
			TWeakObjectPtr<USharedInputSubsystem> WeakInput = Input;
			Input->SetSyntheticPointerInputQuery(
				[WeakCursor]()
				{
					const TSharedPtr<FSharedAnalogCursor> Cursor = WeakCursor.Pin();
					return Cursor.IsValid()
						&& Cursor->IsSimulatingPointerInput();
				});
			SoftwareCursorProcessor->SetSyntheticPointerMoveNotifier(
				[WeakInput](const FVector2D& ScreenPosition)
				{
					if (USharedInputSubsystem* PinnedInput = WeakInput.Get())
					{
						PinnedInput->NotifySyntheticPointerMove(ScreenPosition);
					}
				});
		}
	}
	else
	{
		SoftwareCursorProcessor->SetCursorMode(CursorMode);
	}

	ConfigureSoftwareCursor(*Settings);
	FInputDeviceId GamepadInputDeviceId = InputSubsystem.IsValid()
		? InputSubsystem->GetLastGamepadInputDeviceId()
		: INPUTDEVICEID_NONE;
	if (!GamepadInputDeviceId.IsValid())
	{
		if (const UInputDeviceSubsystem* InputDeviceSubsystem = UInputDeviceSubsystem::Get())
		{
			GamepadInputDeviceId =
			InputDeviceSubsystem->GetMostRecentlyUsedInputDeviceId(LocalPlayer->GetPlatformUserId(), EHardwareDevicePrimaryType::Gamepad);
		}
	}
	if (GamepadInputDeviceId.IsValid())
	{
		SoftwareCursorProcessor->SetInputDeviceId(GamepadInputDeviceId);
	}

	if (!bSoftwareCursorProcessorRegistered)
	{
		bSoftwareCursorProcessorRegistered = FSlateApplication::Get()
			.RegisterInputPreProcessor(SoftwareCursorProcessor, 0);
		if (!bSoftwareCursorProcessorRegistered)
		{
			UE_LOG(LogSharedUI, Error,
				TEXT("Failed to register the software cursor input processor for local player '%s'."),
				*GetNameSafe(LocalPlayer));
			return false;
		}
	}

	if (!bSoftwareCursorActive)
	{
		PreviousSoftwareCursorWidget = ViewportClient->GetSoftwareCursorWidget(EMouseCursor::Default);
		bPreviousUseSoftwareCursorWidgets = ViewportClient->GetIsUsingSoftwareCursorWidgets();
		PreviousMouseCursor = PlayerController->CurrentMouseCursor;
		bPreviousShowMouseCursor = PlayerController->ShouldShowMouseCursor();
		SoftwareCursorViewportClient = ViewportClient;
		SoftwareCursorPlayerController = PlayerController;
	}

	ViewportClient->SetSoftwareCursorWidget(EMouseCursor::Default, SoftwareCursorWidget);
	ViewportClient->SetUseSoftwareCursorWidgets(true);

	bSoftwareCursorActive = true;
	PlayerController->CurrentMouseCursor = EMouseCursor::Default;
	// UGameViewportClient can only map a software cursor while
	// APlayerController::GetMouseCursor returns a non-None cursor type.
	PlayerController->SetShowMouseCursor(true);
	SetSlateCursorVisibility(true, false);
	FSlateApplication::Get().QueryCursor();

	UE_LOG(LogSharedUI, Verbose,
		TEXT("Activated software cursor for local player '%s' using '%s'."),
		*GetNameSafe(LocalPlayer),
		*UEnum::GetValueAsString(CursorMode));
	return true;
}

void USharedUISubsystem::DeactivateSoftwareCursor()
{
	// Unwinds in the reverse order Activate applied: Slate processor first so it stops warping a cursor
	// the viewport is about to stop drawing, then viewport state, then controller state. Restoring the
	// viewport before unregistering leaves the software cursor stuck on screen; skipping the controller
	// restore leaves the platform cursor hidden.
	if (!bSoftwareCursorActive
		&& !bSoftwareCursorProcessorRegistered
		&& !SoftwareCursorViewportClient.IsValid()
		&& !SoftwareCursorPlayerController.IsValid())
	{
		// Still reset the processor, so a stick held through deactivation does not carry into the next one.
		if (SoftwareCursorProcessor.IsValid())
		{
			SoftwareCursorProcessor->ResetInput();
		}
		return;
	}

	if (bSoftwareCursorProcessorRegistered && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(SoftwareCursorProcessor);
	}
	bSoftwareCursorProcessorRegistered = false;

	if (SoftwareCursorProcessor.IsValid())
	{
		SoftwareCursorProcessor->ResetInput();
	}

	if (UGameViewportClient* ViewportClient = SoftwareCursorViewportClient.Get())
	{
		ViewportClient->SetSoftwareCursorWidget(EMouseCursor::Default, PreviousSoftwareCursorWidget);
		ViewportClient->SetUseSoftwareCursorWidgets(bPreviousUseSoftwareCursorWidgets);
	}

	if (APlayerController* PlayerController = SoftwareCursorPlayerController.Get())
	{
		PlayerController->CurrentMouseCursor = PreviousMouseCursor;
		PlayerController->SetShowMouseCursor(bPreviousShowMouseCursor);
	}

	bSoftwareCursorActive = false;
	SoftwareCursorViewportClient.Reset();
	SoftwareCursorPlayerController.Reset();
	PreviousSoftwareCursorWidget.Reset();
	PreviousMouseCursor = EMouseCursor::Default;
	bPreviousUseSoftwareCursorWidgets = false;
	bPreviousShowMouseCursor = false;

	// Slate caches the resolved cursor, so without an explicit re-query the platform cursor stays
	// hidden until the next mouse move.
	SetSlateCursorVisibility(false, false);
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().QueryCursor();
	}
}

void USharedUISubsystem::ConfigureSoftwareCursor(const USharedUIDeveloperSettings& Settings)
{
	if (!SoftwareCursorProcessor.IsValid())
	{
		return;
	}

	SoftwareCursorProcessor->SetAcceleration(FMath::Max(Settings.SoftwareCursorAcceleration, 0.0f));
	SoftwareCursorProcessor->SetMaxSpeed(FMath::Max(Settings.SoftwareCursorMaxSpeed, 0.0f));
	SoftwareCursorProcessor->SetDeadZone(FMath::Clamp(Settings.SoftwareCursorDeadZone, 0.0f, 0.99f));
	SoftwareCursorProcessor->SetStickySlowdown(FMath::Clamp(Settings.SoftwareCursorHoverSlowdown, 0.0f, 1.0f));
	SoftwareCursorProcessor->SetMode(Settings.bUseSoftwareCursorAcceleration ? AnalogCursorMode::Accelerated : AnalogCursorMode::Direct);
}

bool USharedUISubsystem::EnsureSoftwareCursorWidget(APlayerController* PlayerController)
{
	const USharedUIDeveloperSettings* Settings = GetDefault<USharedUIDeveloperSettings>();
	if (!Settings || Settings->SoftwareCursorWidgetClass.IsNull())
	{
		UE_LOG(LogSharedUI, Warning,
			TEXT("Software cursor mode was requested, but SharedUIDeveloperSettings has no Software Cursor Widget Class."));
		return false;
	}

	UClass* CursorWidgetClass = Settings->SoftwareCursorWidgetClass.LoadSynchronous();
	if (!IsValid(CursorWidgetClass))
	{
		UE_LOG(LogSharedUI, Error,
			TEXT("Failed to load the configured SharedUI software cursor widget class."));
		return false;
	}

	if (IsValid(SoftwareCursorWidget)
		&& SoftwareCursorWidget->GetClass() == CursorWidgetClass)
	{
		return true;
	}

	SoftwareCursorWidget = CreateWidget<UUserWidget>(PlayerController, CursorWidgetClass);
	if (!IsValid(SoftwareCursorWidget))
	{
		UE_LOG(LogSharedUI, Error,
			TEXT("Failed to create software cursor widget '%s' for local player '%s'."),
			*GetNameSafe(CursorWidgetClass),
			*GetNameSafe(GetLocalPlayer()));
		return false;
	}

	return true;
}

void USharedUISubsystem::SetSlateCursorVisibility(const bool bSlateCursorVisible, const bool bPlatformCursorVisible) const
{
	if (!FSlateApplication::IsInitialized())
	{
		return;
	}

	FSlateApplication& SlateApplication = FSlateApplication::Get();
	SlateApplication.SetPlatformCursorVisibility(bPlatformCursorVisible);

	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (IsValid(LocalPlayer))
	{
		if (const TSharedPtr<FSlateUser> SlateUser = SlateApplication.GetUser(LocalPlayer->GetLocalPlayerIndex()))
		{
			SlateUser->SetCursorVisibility(bSlateCursorVisible);
		}
	}
}

void USharedUISubsystem::ReleaseAppliedInputLocks()
{
	if (APlayerController* PlayerController = InputPolicyPlayerController.Get())
	{
		if (bAppliedIgnoreLookInput)
		{
			PlayerController->SetIgnoreLookInput(false);
		}

		if (bAppliedIgnoreMoveInput)
		{
			PlayerController->SetIgnoreMoveInput(false);
		}
	}

	bAppliedIgnoreLookInput = false;
	bAppliedIgnoreMoveInput = false;
	InputPolicyPlayerController.Reset();
}
