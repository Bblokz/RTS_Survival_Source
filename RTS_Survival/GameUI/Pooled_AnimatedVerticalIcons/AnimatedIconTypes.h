#pragma once

#include "CoreMinimal.h"
#include "AnimatedIconTypes.generated.h"

UENUM(BlueprintType)
enum class ERTSVerticalAnimatedIcon : uint8
{
	None,
	CommanderBoost,
	RangeBoost,
	Healing,
	AmmoResupply,
	// Command entries are shown next to the cursor by UHoverCommandIconComponent, not as rising world icons.
	// Leave an entry out of the data asset to never preview that command.
	Command_Attack,
	Command_Repair,
	Command_Scavenge,
	Command_HarvestResource,
	Command_PickupItem,
	Command_EnterCargo,
	Command_TowActor,
	Command_ReturnToBase,
	Command_Capture,
	Command_ManTeamWeapon,
	// Harvesting a metal resource; Command_HarvestResource is the radixite (and any other resource) harvest.
	Command_HarvestMetal,
	// A harvester with cargo over a drop-off building that takes it: unload there (UHarvester::GetCargoTypeDeliverableTo).
	Command_ReturnCargo
};

/** @brief Callers can override an icon's default lifetime without changing its shared artwork. */
USTRUCT(BlueprintType)
struct RTS_SURVIVAL_API FRTSVerticalAnimIconSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Animated Icons", meta=(ClampMin="0.0", Units="s"))
	float VisibleDuration = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Animated Icons", meta=(ClampMin="0.0", Units="s"))
	float FadeOutDuration = 0.5f;

	// World-Z travel over both the visible and fade periods; this is not a screen-pixel offset.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Animated Icons", meta=(Units="cm"))
	float DeltaZ = 30.0f;

	bool IsUsable() const;

	/**
	 * @brief Shares one time basis for movement and fading, including zero-length fade periods.
	 * @param ElapsedSeconds World game time since activation.
	 * @param OutWorldOffsetZ Accumulated upward travel in world units.
	 * @param OutOpacity Widget opacity, excluding the texture and tint alpha.
	 * @return Whether the icon is still within its lifetime.
	 */
	bool Evaluate(const double ElapsedSeconds, float& OutWorldOffsetZ, float& OutOpacity) const;
};
