// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CPPController.h"
#include "RTS_Survival/Units/Tanks/MoveStartSmoke/MoveStartSmoke.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/FOWSystem/FowManager/RTSLocalFog.h"

void ACPPController::UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents)
{
	Super::UpdateHiddenComponents(ViewLocation, HiddenComponents);
	if (FRTSVisionBindings::Matches)
	{
		FRTSLocalFog::Hide(*this, HiddenComponents);
	}
	if (auto* Smoke = GetWorld()->GetSubsystem<UMoveStartSmoke>())
	{
		Smoke->HideUnseen(HiddenComponents);
	}
}

void ACPPController::RefreshVisibleSelection()
{
	if (IsInspectingAlly())
	{
		RefreshInspection();
		return;
	}
	// Deselecting can rebuild the HUD and change the selection arrays.
	const auto RemoveHidden = [this](const auto& Selection, auto Remove)
	{
		using FActor = std::remove_pointer_t<typename std::decay_t<decltype(Selection)>::ElementType>;
		TArray<TWeakObjectPtr<FActor>> Hidden;
		for (auto* Actor : Selection)
		{
			if (not FRTSLocalFog::Allows(Actor))
			{
				Hidden.Add(Actor);
			}
		}
		for (const auto& Weak : Hidden)
		{
			if (auto* Actor = Weak.Get())
			{
				(this->*Remove)(Actor);
			}
		}
	};
	RemoveHidden(TSelectedSquadControllers, &ACPPController::RemoveSquadFromSelectionAndUpdateUI);
	RemoveHidden(TSelectedPawnMasters, &ACPPController::RemovePawnFromSelectionAndUpdateUI);
	RemoveHidden(TSelectedActorsMasters, &ACPPController::RemoveActorFromSelectionAndUpdateUI);
}
