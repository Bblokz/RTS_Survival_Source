#include "CoopPatrolMarker.h"

#include "RTS_Survival/GameUI/MiniMap/CustomIcons/UnitGroupMiniMapMarker.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackWave.h"

void FCoopPatrolMarker::Sample(TArray<TWeakObjectPtr<AActor>>& Units)
{
	const bool bWasPresent = bPresent;
	bPresent = RTSUnitGroupMiniMapMarker::UpdateFromUnits(Units, Location, Anchor, Heading);
	if (bPresent && not bWasPresent)
	{
		Anchor = Location;
		Heading = 0.f;
	}
}

void FCoopPatrolMarker::FaceRoute(const FAttackWaveRequest* Movement)
{
	if (Movement && not Movement->Waypoints.IsEmpty())
	{
		Face(Movement->Waypoints[0]);
	}
}

void FCoopPatrolMarker::Face(const FVector& Target)
{
	Heading = (Target - Location).Rotation().Yaw;
}

FCoopRow FCoopPatrolMarker::Row(const uint32 Index) const
{
	const uint32 Id = First + Index;
	if (not bPresent || Location.ContainsNaN())
	{
		return {ECoopRow::Remove, Id, {uint32(ECoopRow::Marker)}};
	}
	// These public, unlabelled icons carry a compressed yaw in the unused label slot.
	// No actor address, visibility permission or unit identity crosses the fog boundary.
	return {ECoopRow::Marker, Id, {0, uint32(EBerlinStage::Patrols), FRotator::CompressAxisToShort(Heading),
		uint32(FMath::RoundToInt(Location.X)), uint32(FMath::RoundToInt(Location.Y)), 0, 0, 0, 0, 0}};
}
