// Copyright 2026 Nicolas Pauchet. All rights reserved.

#include "SharedUIInputComponent.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "InputMappingContext.h"
#include "SharedUIInputConfig.h"
#include "SharedInputSubsystem.h"
#include "SharedUIDeveloperSettings.h"
#include "SharedUILog.h"
#include "SharedUISubsystem.h"
#include "SharedMenuWidget.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SharedUIInputComponent)

USharedUIInputComponent::USharedUIInputComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(false);
}

void USharedUIInputComponent::BeginPlay()
{
	Super::BeginPlay();
	RefreshInputBindings();
}

void USharedUIInputComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetMenuMappingContextsActive(false);
	UnbindSharedUISubsystem();
	ClearInputBindings();
	ResolvedInputConfig = nullptr;
	Super::EndPlay(EndPlayReason);
}

void USharedUIInputComponent::SetInputConfig(USharedUIInputConfig* NewInputConfig)
{
	InputConfigOverride = NewInputConfig;

	if (HasBegunPlay())
	{
		RefreshInputBindings();
	}
}

USharedUIInputConfig* USharedUIInputComponent::GetInputConfig() const
{
	return ResolvedInputConfig;
}

void USharedUIInputComponent::RefreshInputBindings()
{
	SetMenuMappingContextsActive(false);
	ClearInputBindings();
	ResolvedInputConfig = nullptr;

	APlayerController* PlayerController = Cast<APlayerController>(GetOwner());
	if (!IsValid(PlayerController) || !PlayerController->IsLocalController())
	{
		return;
	}

	ULocalPlayer* LocalPlayer = PlayerController->GetLocalPlayer();
	USharedUISubsystem* SharedUI = IsValid(LocalPlayer)
		? LocalPlayer->GetSubsystem<USharedUISubsystem>()
		: nullptr;
	USharedInputSubsystem* Input = IsValid(LocalPlayer)
		? LocalPlayer->GetSubsystem<USharedInputSubsystem>()
		: nullptr;
	BindSharedUISubsystem(SharedUI, Input);

	ResolvedInputConfig = ResolveInputConfig();
	if (!IsValid(ResolvedInputConfig))
	{
		return;
	}

	SetMenuMappingContextsActive(IsValid(SharedUI) && (SharedUI->HasActiveMenu() || SharedUI->HasActiveModal()));

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerController->InputComponent);
	if (!IsValid(EnhancedInputComponent))
	{
		UE_LOG(LogSharedUI, Warning,
			TEXT("PlayerController '%s' does not currently have an Enhanced Input component. Call RefreshInputBindings after input setup completes."),
			*GetNameSafe(PlayerController));
		return;
	}

	BoundInputComponent = EnhancedInputComponent;

	for (int32 BindingIndex = 0; BindingIndex < ResolvedInputConfig->ActionBindings.Num(); ++BindingIndex)
	{
		const FSharedUIActionBinding& Binding = ResolvedInputConfig->ActionBindings[BindingIndex];
		if (!IsValid(Binding.InputAction) || Binding.TriggerEvent == ETriggerEvent::None)
		{
			continue;
		}

		bool bAlreadyBound = false;
		for (int32 PreviousIndex = 0; PreviousIndex < BindingIndex; ++PreviousIndex)
		{
			const FSharedUIActionBinding& PreviousBinding = ResolvedInputConfig->ActionBindings[PreviousIndex];
			if (PreviousBinding.InputAction == Binding.InputAction
				&& PreviousBinding.TriggerEvent == Binding.TriggerEvent)
			{
				bAlreadyBound = true;
				break;
			}
		}

		if (bAlreadyBound)
		{
			continue;
		}

		FEnhancedInputActionEventBinding& EventBinding = EnhancedInputComponent->BindAction(
			Binding.InputAction.Get(),
			Binding.TriggerEvent,
			this,
			&ThisClass::HandleConfiguredAction,
			Binding.InputAction.Get(),
			Binding.TriggerEvent);

		BindingHandles.Add(EventBinding.GetHandle());
	}
}

USharedUIInputConfig* USharedUIInputComponent::ResolveInputConfig() const
{
	if (IsValid(InputConfigOverride))
	{
		return InputConfigOverride;
	}

	const USharedUIDeveloperSettings* Settings = GetDefault<USharedUIDeveloperSettings>();
	return Settings && !Settings->DefaultInputConfig.IsNull()
		? Settings->DefaultInputConfig.LoadSynchronous()
		: nullptr;
}

void USharedUIInputComponent::ClearInputBindings()
{
	if (UEnhancedInputComponent* EnhancedInputComponent = BoundInputComponent.Get())
	{
		for (const uint32 BindingHandle : BindingHandles)
		{
			EnhancedInputComponent->RemoveBindingByHandle(BindingHandle);
		}
	}

	BindingHandles.Reset();
	BoundInputComponent.Reset();
	ActionsAwaitingRelease.Reset();
}

void USharedUIInputComponent::BindSharedUISubsystem(USharedUISubsystem* SharedUI, USharedInputSubsystem* Input)
{
	if (BoundSharedUISubsystem.Get() == SharedUI
		&& BoundInputSubsystem.Get() == Input
		&& PhysicalInputReleasedHandle.IsValid()
		&& ActiveMenuChangedHandle.IsValid()
		&& ActiveModalChangedHandle.IsValid())
	{
		return;
	}

	UnbindSharedUISubsystem();
	if (!IsValid(SharedUI) || !IsValid(Input))
	{
		return;
	}

	BoundSharedUISubsystem = SharedUI;
	BoundInputSubsystem = Input;
	PhysicalInputReleasedHandle = Input->OnPhysicalInputReleased()
		.AddUObject(this, &ThisClass::HandlePhysicalInputReleased);
	ActiveMenuChangedHandle = SharedUI->OnActiveMenuChanged()
		.AddUObject(this, &ThisClass::HandleActiveMenuChanged);
	ActiveModalChangedHandle = SharedUI->OnActiveModalChanged()
		.AddUObject(this, &ThisClass::HandleActiveModalChanged);
}

void USharedUIInputComponent::UnbindSharedUISubsystem()
{
	if (USharedInputSubsystem* Input = BoundInputSubsystem.Get();
		IsValid(Input) && PhysicalInputReleasedHandle.IsValid())
	{
		Input->OnPhysicalInputReleased().Remove(PhysicalInputReleasedHandle);
	}

	if (USharedUISubsystem* SharedUI = BoundSharedUISubsystem.Get();
		IsValid(SharedUI))
	{
		if (ActiveMenuChangedHandle.IsValid())
		{
			SharedUI->OnActiveMenuChanged().Remove(ActiveMenuChangedHandle);
		}
		if (ActiveModalChangedHandle.IsValid())
		{
			SharedUI->OnActiveModalChanged().Remove(ActiveModalChangedHandle);
		}
	}

	PhysicalInputReleasedHandle.Reset();
	ActiveMenuChangedHandle.Reset();
	ActiveModalChangedHandle.Reset();
	BoundInputSubsystem.Reset();
	BoundSharedUISubsystem.Reset();
	ActionsAwaitingRelease.Reset();
}

void USharedUIInputComponent::SetMenuMappingContextsActive(const bool bActive)
{
	APlayerController* PlayerController = Cast<APlayerController>(GetOwner());
	ULocalPlayer* LocalPlayer = IsValid(PlayerController)
		? PlayerController->GetLocalPlayer()
		: nullptr;
	UEnhancedInputLocalPlayerSubsystem* EnhancedInput = IsValid(LocalPlayer) ? LocalPlayer->GetSubsystem< UEnhancedInputLocalPlayerSubsystem>() : nullptr;

	if (!IsValid(EnhancedInput))
	{
		AddedMenuMappingContexts.Reset();
		return;
	}

	if (!bActive)
	{
		for (const TWeakObjectPtr<const UInputMappingContext>&
			MappingContext : AddedMenuMappingContexts)
		{
			if (MappingContext.IsValid())
			{
				EnhancedInput->RemoveMappingContext(MappingContext.Get());
			}
		}

		AddedMenuMappingContexts.Reset();
		return;
	}

	if (!IsValid(ResolvedInputConfig))
	{
		return;
	}

	FModifyContextOptions Options;
	Options.bIgnoreAllPressedKeysUntilRelease = true;

	for (const FSharedUIInputMappingContext& Entry :
		ResolvedInputConfig->MenuMappingContexts)
	{
		const UInputMappingContext* MappingContext = Entry.MappingContext.Get();
		const TWeakObjectPtr<const UInputMappingContext>
			WeakMappingContext(MappingContext);
		if (!IsValid(MappingContext)
			|| AddedMenuMappingContexts.Contains(WeakMappingContext))
		{
			continue;
		}

		EnhancedInput->AddMappingContext(MappingContext, Entry.Priority, Options);
		AddedMenuMappingContexts.Add(WeakMappingContext);
	}
}

void USharedUIInputComponent::HandleActiveMenuChanged(USharedMenuWidget* NewActiveMenu)
{
	static_cast<void>(NewActiveMenu);
	SynchronizeMenuMappingContexts();
}

void USharedUIInputComponent::HandleActiveModalChanged(USharedModalWidget* NewActiveModal)
{
	static_cast<void>(NewActiveModal);
	SynchronizeMenuMappingContexts();
}

void USharedUIInputComponent::SynchronizeMenuMappingContexts()
{
	const USharedUISubsystem* SharedUI = BoundSharedUISubsystem.Get();
	SetMenuMappingContextsActive(IsValid(SharedUI) && (SharedUI->HasActiveMenu() || SharedUI->HasActiveModal()));
}

// Stops a key held across a UI state change from immediately re-triggering its action: hold Escape to
// open a menu, the menu's mapping context binds Escape to Back, and the still-down key closes what just
// opened. Records every mapped key that is physically down when the action fires, and blocks the action
// until all of them come up.
//
// It queries all of the action's mapped keys rather than just the triggering one because any of them
// being held could re-fire it, and it asks USharedInputSubsystem rather than Enhanced Input because
// Enhanced Input's action state resets when mapping contexts change - only the raw physical layer still
// knows the key never came up. That is why this component depends on the input subsystem at all.
void USharedUIInputComponent::ArmActionReleaseGate(const UInputAction* InputAction, USharedInputSubsystem* Input)
{
	if (!IsValid(InputAction) || !IsValid(Input))
	{
		return;
	}

	APlayerController* PlayerController = Cast<APlayerController>(GetOwner());
	ULocalPlayer* LocalPlayer = IsValid(PlayerController)
		? PlayerController->GetLocalPlayer()
		: nullptr;
	UEnhancedInputLocalPlayerSubsystem* EnhancedInput = IsValid(LocalPlayer) ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!IsValid(EnhancedInput))
	{
		return;
	}

	TSet<FKey> PressedMappedKeys;
	for (const FKey& MappedKey :
		EnhancedInput->QueryKeysMappedToAction(InputAction))
	{
		if (Input->IsPhysicalInputDown(MappedKey))
		{
			PressedMappedKeys.Add(MappedKey);
		}
	}

	if (!PressedMappedKeys.IsEmpty())
	{
		ActionsAwaitingRelease.Add(InputAction, MoveTemp(PressedMappedKeys));
	}
}

void USharedUIInputComponent::HandlePhysicalInputReleased(const FKey& ReleasedKey)
{
	for (auto ActionIt = ActionsAwaitingRelease.CreateIterator();
		ActionIt;
		++ActionIt)
	{
		ActionIt.Value().Remove(ReleasedKey);
		if (ActionIt.Value().IsEmpty())
		{
			ActionIt.RemoveCurrent();
		}
	}
}

void USharedUIInputComponent::HandleConfiguredAction(const UInputAction* InputAction, ETriggerEvent TriggerEvent)
{
	APlayerController* PlayerController = Cast<APlayerController>(GetOwner());
	ULocalPlayer* LocalPlayer = IsValid(PlayerController) ? PlayerController->GetLocalPlayer() : nullptr;
	USharedUISubsystem* SharedUI = IsValid(LocalPlayer)
		? LocalPlayer->GetSubsystem<USharedUISubsystem>()
		: nullptr;
	USharedInputSubsystem* Input = IsValid(LocalPlayer)
		? LocalPlayer->GetSubsystem<USharedInputSubsystem>()
		: nullptr;

	if (!IsValid(SharedUI) || !IsValid(ResolvedInputConfig))
	{
		return;
	}

	if (ActionsAwaitingRelease.Contains(InputAction))
	{
		UE_LOG(LogSharedUI, VeryVerbose,	TEXT("Ignoring UI action '%s' until its originating physical input is released."),	*GetNameSafe(InputAction));
		return;
	}

	// Active layers are subsystem-owned state. Do not infer logical UI context from
	// viewport attachment, visibility, focus, or the currently applied input mode.
	const ESharedUIActionContext CurrentContext = SharedUI->HasActiveModal()
		? ESharedUIActionContext::Modal
		: SharedUI->HasActiveMenu()
			? ESharedUIActionContext::Menu
			: ESharedUIActionContext::Gameplay;

	const FSharedUIActionBinding* Binding = ResolvedInputConfig->FindBinding(InputAction, TriggerEvent, CurrentContext);
	if (!Binding)
	{
		return;
	}

	UE_LOG(LogSharedUI, Log,
		TEXT("Executing UI action binding: Action='%s', CurrentContext='%s', RuleContext='%s', Operation='%s'."),
		*GetNameSafe(InputAction),
		*UEnum::GetValueAsString(CurrentContext),
		*UEnum::GetValueAsString(Binding->Context),
		*UEnum::GetValueAsString(Binding->Operation));

	// A single physical actuation may be re-evaluated after changing an active UI layer
	// changes focus and input mode. Require its mapped key/button to be released
	// before this action can execute in the new logical UI context.
	ArmActionReleaseGate(InputAction, Input);

	if (Binding->Operation == ESharedUIActionOperation::Back)
	{
		SharedUI->HandleBack();
		return;
	}

	if (Binding->Operation == ESharedUIActionOperation::CloseMenu)
	{
		SharedUI->CloseMenu();
		return;
	}

	if (Binding->MenuClass.IsNull())
	{
		UE_LOG(LogSharedUI, Warning,
			TEXT("Input action '%s' uses operation '%s' but has no Menu Class in its SharedUI input binding."),
			*GetNameSafe(InputAction),
			*UEnum::GetValueAsString(Binding->Operation));
		return;
	}

	UClass* LoadedMenuClass = Binding->MenuClass.LoadSynchronous();
	if (!IsValid(LoadedMenuClass))
	{
		UE_LOG(LogSharedUI, Warning,
			TEXT("Input action '%s' could not load Menu Class '%s' for operation '%s'."),
			*GetNameSafe(InputAction),
			*Binding->MenuClass.ToString(),
			*UEnum::GetValueAsString(Binding->Operation));
		return;
	}

	if (Binding->Operation == ESharedUIActionOperation::ToggleMenu)
	{
		SharedUI->ToggleMenu(LoadedMenuClass);
	}
	else
	{
		SharedUI->OpenMenu(LoadedMenuClass);
	}
}
