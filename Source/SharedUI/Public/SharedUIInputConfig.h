// Copyright 2026 Nicolas Pauchet. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "InputTriggers.h"
#include "UObject/SoftObjectPtr.h"
#include "SharedUIInputConfig.generated.h"

class UInputAction;
class UInputMappingContext;
class USharedMenuWidget;

/** One Enhanced Input mapping context owned by SharedUI while a menu or modal is active. */
USTRUCT(BlueprintType)
struct SHAREDUI_API FSharedUIInputMappingContext
{
	GENERATED_BODY()

	/** Mapping context activated while SharedUI owns an active menu or modal. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mapping Context")
	TObjectPtr<const UInputMappingContext> MappingContext = nullptr;

	/** Enhanced Input priority used when adding this mapping context. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mapping Context")
	int32 Priority = 1;
};

/** Logical SharedUI state in which a configured action is allowed to execute. */
UENUM(BlueprintType)
enum class ESharedUIActionContext : uint8
{
	Gameplay,
	Menu,
	Modal
};

/** Operation performed when a configured UI action is triggered. */
UENUM(BlueprintType)
enum class ESharedUIActionOperation : uint8
{
	OpenMenu,
	ToggleMenu,
	CloseMenu,
	Back
};

/** One context-sensitive Enhanced Input action rule. */
USTRUCT(BlueprintType)
struct SHAREDUI_API FSharedUIActionBinding
{
	GENERATED_BODY()

	/** Enhanced Input action that triggers this rule. It must be mapped by an active Input Mapping Context. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Action Binding")
	TObjectPtr<const UInputAction> InputAction = nullptr;

	/** Trigger phase used when binding the action. Started is appropriate for most menu commands. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Action Binding")
	ETriggerEvent TriggerEvent = ETriggerEvent::Started;

	/** SharedUI context in which this rule may execute. Add another rule when an action needs multiple contexts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Action Binding")
	ESharedUIActionContext Context = ESharedUIActionContext::Gameplay;

	/** UI operation executed when this rule matches. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Action Binding")
	ESharedUIActionOperation Operation = ESharedUIActionOperation::OpenMenu;

	/** Menu required by OpenMenu and ToggleMenu. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Action Binding", meta = (EditCondition = "Operation == ESharedUIActionOperation::OpenMenu || Operation == ESharedUIActionOperation::ToggleMenu", EditConditionHides))
	TSoftClassPtr<USharedMenuWidget> MenuClass;

};

/** Context-sensitive SharedUI action rules consumed by USharedUIInputComponent. Each action, trigger and context combination should appear once. */
UCLASS(BlueprintType, meta = (DisplayName = "Shared UI - Input Config"))
class SHAREDUI_API USharedUIInputConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	/**
	 * Enhanced Input contexts activated only while SharedUI owns an active menu or modal.
	 * Consuming actions in these contexts can block matching lower-priority
	 * gameplay mappings while GameAndUI input is active.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input Config")
	TArray<FSharedUIInputMappingContext> MenuMappingContexts;

	/** UI action rules. A duplicate action, trigger and context combination is never used and is flagged by data validation. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input Config")
	TArray<FSharedUIActionBinding> ActionBindings;

	/** Returns the rule matching the action, trigger phase, and current UI context. */
	const FSharedUIActionBinding* FindBinding(const UInputAction* InputAction, ETriggerEvent TriggerEvent, ESharedUIActionContext Context) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& ValidationContext) const override;
#endif
};
