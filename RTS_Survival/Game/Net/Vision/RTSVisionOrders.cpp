#include "RTSVisionOrders.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

bool FRTSVisionOrders::Participates(const FRTSVisionBindings& Vision, AActor& Actor)
{
	const auto* Entry = Vision.M_Entries.Find(&Actor);
	if (Entry)
	{
		return not Entry->bTemporary && not Entry->bRetired;
	}
	return Actor.IsA<AFieldMine>() || Actor.IsA<ASquadUnit>() || Actor.FindComponentByClass<UFowComp>()
		|| FRTSNetHostPawnRegistry::GetIsUnitPawn(Actor);
}

bool FRTSVisionOrders::StaticSample(const AActor& Actor)
{
	return Actor.GetAttachParentActor() || (not Actor.IsA<ASquadUnit>() && not FRTSNetHostPawnRegistry::GetIsUnitPawn(Actor));
}
