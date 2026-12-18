#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Buildings/BuildingExpansion/PitDefense/PitDefenseComponent.h"

void ABuildingExpansion::NetCopy_PlayDeath(const FRTSNetDeathLook&, const float)
{
	SetUnitDying();
	PlayExpansionDeath();
}

void ABuildingExpansion::PlayExpansionDeath()
{
	StopDeployAnimationForDeath();
	// The moving pieces stop where they are and go down with the building mesh they are attached to.
	M_VatLoopMeshes.Freeze(GetWorld());
	CraneRig_Freeze();
	// Before bp event as the bp event may destroy the actor immediately.
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		OnUnitDies.Broadcast();
	}
	UPitDefenseComponent* PitDefenseComponent = FindComponentByClass<UPitDefenseComponent>();
	if (not IsValid(PitDefenseComponent))
	{
		BP_OnUnitDies();
		return;
	}
	DisableAllWeapons();
	// A pit with its own Blueprint death swaps itself for a wreck there; sinking would bury the pit the wreck replaces.
	if (not GetHasBlueprintDeath())
	{
		PitDefenseComponent->HandlePitDeath();
		return;
	}
	PitDefenseComponent->HandlePitDeathWithoutSink();
	BP_OnUnitDies();
}
