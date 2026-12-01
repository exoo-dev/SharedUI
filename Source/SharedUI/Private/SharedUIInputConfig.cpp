// Copyright 2026 Nicolas Pauchet. All rights reserved.

#include "SharedUIInputConfig.h"

#include "InputAction.h"
#include "Misc/DataValidation.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SharedUIInputConfig)

#define LOCTEXT_NAMESPACE "SharedUIInputConfig"

const FSharedUIActionBinding* USharedUIInputConfig::FindBinding(
	const UInputAction* InputAction,
	ETriggerEvent TriggerEvent,
	ESharedUIActionContext Context) const
{
	if (!IsValid(InputAction))
	{
		return nullptr;
	}

	return ActionBindings.FindByPredicate(
		[InputAction, TriggerEvent, Context](const FSharedUIActionBinding& Binding)
		{
			return Binding.InputAction == InputAction
				&& Binding.TriggerEvent == TriggerEvent
				&& Binding.Context == Context;
		});
}

#if WITH_EDITOR
EDataValidationResult USharedUIInputConfig::IsDataValid(FDataValidationContext& ValidationContext) const
{
	const EDataValidationResult Result = Super::IsDataValid(ValidationContext);

	for (int32 Index = 0; Index < ActionBindings.Num(); ++Index)
	{
		const FSharedUIActionBinding& Binding = ActionBindings[Index];
		if (!IsValid(Binding.InputAction))
		{
			continue;
		}

		// FindBinding returns the first match, so any later rule with the same key can never run.
		const FSharedUIActionBinding* FirstMatch = FindBinding(Binding.InputAction, Binding.TriggerEvent, Binding.Context);
		if (FirstMatch != &Binding)
		{
			ValidationContext.AddWarning(FText::Format(
				LOCTEXT("DuplicateActionBinding", "Action Binding {0} repeats action '{1}' with the same trigger ({2}) and context ({3}) as an earlier rule, so it is never used."),
				Index,
				FText::FromString(GetNameSafe(Binding.InputAction)),
				UEnum::GetDisplayValueAsText(Binding.TriggerEvent),
				UEnum::GetDisplayValueAsText(Binding.Context)));
		}
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
