#include "RTS_Survival/Game/Net/RTSNetRole.h"
// Copyright (C) Bas Blokzijl - All rights reserved.

bool ACPPController::SetupPlayerHQReference()
{
	// find all ANomadicVehicle actors in the world
	TArray<AActor*> FoundActors;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), ANomadicVehicle::StaticClass(), FoundActors);
	for (auto EachActor : FoundActors)
	{
		if (ANomadicVehicle* NomadicVehicle = Cast<ANomadicVehicle>(EachActor))
		{
			if (FRTSNetRole::GetIsLingeringDeadPawn(NomadicVehicle) || (FRTSPlayers::HasMatchRoles() && not FRTSPlayerStates::IsLocalPlayer(this, FRTSPlayers::GetOwningPlayerOfActor(NomadicVehicle))))
			{
				continue;
			}
			// todo not faction agnostic!!!
			const bool bIsShieldRailHQ = NomadicVehicle->FindComponentByClass<UShieldRailPlayerHQComponent>() != nullptr;
			if (URTSComponent* Comp = NomadicVehicle->GetRTSComponent(); IsValid(Comp) && (bIsShieldRailHQ || Comp->
				GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_GerHq))
			{
				M_PlayerHQ = NomadicVehicle;
				if (GetIsValidPlayerResourceManager())
				{
					M_PlayerResourceManager->SetupPlayerHQDropOffReference(M_PlayerHQ);
					TryApplyMissionStartingResourcesAfterHQFound();
				}
				break;
			}
		}
	}
	// Do not error report as when this function is used to check whether our HQ truck already spawned at loading profile,
	// and this is not the case then we use a timer to try again and the first try should not error report.
	return GetIsValidPlayerHQ(not bM_IsHQDeliveredAfterStart);
}
