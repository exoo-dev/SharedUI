// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InputCoreTypes.h"
#include "SharedUIInputComponent.generated.h"

enum class ETriggerEvent : uint8;
class UEnhancedInputComponent;
class UInputAction;
class UInputMappingContext;
class USharedInputSubsystem;
class USharedMenuWidget;
class USharedModalWidget;
class USharedUIInputConfig;
class USharedUISubsystem;

/**
 * Optional PlayerController adapter that turns configured Enhanced Input actions
 * into menu commands on the owning local player's SharedUI subsystem.
 */
UCLASS(ClassGroup = (SharedFramework), PrioritizeCategories = "Shared UI Input Component",
	HideCategories = (Activation, AssetUserData, ComponentReplication, ComponentTick, Cooking, Navigation, Replication),
	meta = (BlueprintSpawnableComponent, DisplayName = "Shared UI Input Component"))
class SHAREDUI_API USharedUIInputComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USharedUIInputComponent();

	/** Replaces the per-controller input config and rebuilds the action bindings. Null uses project settings. */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Input")
	void SetInputConfig(USharedUIInputConfig* NewInputConfig);

	/** Returns the input config currently bound by this component. */
	UFUNCTION(BlueprintPure, Category = "SharedUI|Input")
	USharedUIInputConfig* GetInputConfig() const;

	/** Re-resolves configuration and rebuilds bindings on the owning PlayerController's Enhanced Input component. */
	UFUNCTION(BlueprintCallable, Category = "SharedUI|Input")
	void RefreshInputBindings();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	USharedUIInputConfig* ResolveInputConfig() const;
	void ClearInputBindings();
	void BindSharedUISubsystem(USharedUISubsystem* SharedUI, USharedInputSubsystem* Input);
	void UnbindSharedUISubsystem();
	void SetMenuMappingContextsActive(bool bActive);
	void SynchronizeMenuMappingContexts();
	void HandleActiveMenuChanged(USharedMenuWidget* NewActiveMenu);
	void HandleActiveModalChanged(USharedModalWidget* NewActiveModal);
	void ArmActionReleaseGate(const UInputAction* InputAction, USharedInputSubsystem* Input);
	void HandlePhysicalInputReleased(const FKey& ReleasedKey);
	void HandleConfiguredAction(const UInputAction* InputAction, ETriggerEvent TriggerEvent);

	/** Optional per-controller override. When unset, SharedUIDeveloperSettings.DefaultInputConfig is used. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shared UI Input Component", meta = (AllowPrivateAccess = true))
	TObjectPtr<USharedUIInputConfig> InputConfigOverride = nullptr;

	/** Strong reference to the resolved config while its actions are bound. */
	UPROPERTY(Transient)
	TObjectPtr<USharedUIInputConfig> ResolvedInputConfig = nullptr;

	TWeakObjectPtr<UEnhancedInputComponent> BoundInputComponent;
	TArray<uint32> BindingHandles;

	TWeakObjectPtr<USharedUISubsystem> BoundSharedUISubsystem;
	TWeakObjectPtr<USharedInputSubsystem> BoundInputSubsystem;
	FDelegateHandle PhysicalInputReleasedHandle;
	FDelegateHandle ActiveMenuChangedHandle;
	FDelegateHandle ActiveModalChangedHandle;
	TMap<const UInputAction*, TSet<FKey>> ActionsAwaitingRelease;
	TSet<TWeakObjectPtr<const UInputMappingContext>> AddedMenuMappingContexts;
};
