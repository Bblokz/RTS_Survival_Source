#pragma once

#include "CoreMinimal.h"

#include "DigInType.generated.h"

UENUM(BlueprintType)
enum class EDigInType : uint8
{
	None,
	GerLightTankWall,
	GerMediumTankWall,
	GerHeavyTankWall,
	RusLightTankWall,
	RusMediumTankWall,
	RusHeavyTankWall,
	// Closed sandbag ring around a soft-skinned Soviet AA truck (GAZ-MM 72-K): front, sides and rear.
	RusAATruckRingWall,
	// Octagonal sandbag ring around a German flak half-track (SdKfz 7 Flak variants, SdKfz 9 37 mm).
	GerFlakTruckRingWall,
	// The SU-76 Zaslon's own folding armour screen; no sandbags.
	RusSu76Screen,
	// Strike and Breakthrough variants: armour the vehicle unfolds itself, no sandbags. Append only.
	// Panzer III M: six side skirts swing out as a screen that is shot off plate by plate.
	GerPz3MSkirtScreen,
	// Sd.Kfz. 251/22 Road bolt: two double-leaf shields beside the hull.
	GerRoadBoltShields,
	// Panzer III Moebelwagen: the gun tub's walls fold out.
	GerMoebelwagenWalls,
	// Sd.Kfz. 251 Assault doors: the rear doors open into a screen, the ramp comes down.
	GerAssaultDoorsScreen,
	// Tent post: folding shields behind a sandbag wall that stays visible.
	GerTentPostScreen,
	// JagdPanther Sturmtor: the gate opens into raised decks for infantry.
	GerSturmtorGate,
};
