// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BuildRadiusZoneDecal/BuildRadiusZoneDecal.h"
#include "PlayerBuildRadiusManager.generated.h"


class UBuildRadiusComp;

/**
 * @brief Manages the player's build radii within the game environment.
 *
 * This component is responsible for tracking all build radius components (`UBuildRadiusComp`) associated with the player's buildings or units that support build radii. While the player places a building it shows the area those radii cover as one zone with a single border: a single decal (`ABuildRadiusZoneDecal`) whose material merges every radius, so overlapping radii never show inner arcs.
 *
 * @details
 * **Key Responsibilities:**
 * - **Registration Management:** Keeps track of all `UBuildRadiusComp` instances by registering new components and unregistering them when they are no longer needed.
 * - **Validation:** Ensures all registered radius components are valid and removes any that are invalid or have been destroyed.
 * - **Display Logic:** Collects the enabled radii that are not completely covered by another enabled radius and hands them to the zone decal. While shown, the zone is refreshed on a short timer so radii that are enabled, disabled, resized or destroyed during placement update the border.
 * - **Debugging Support:** Draws the circles handed to the zone when GBuildRadius_Compile_DebugSymbols is on.
 *
 * **Usage Workflow:**
 * 1. **Registration:** As buildings or units with build radii are created, their `UBuildRadiusComp` components should be registered using `RegisterBuildRadiusComponent()`.
 * 2. **Display Control:** Use `ShowBuildRadius(true)` to display the build radii when needed (e.g., when entering build mode) and `ShowBuildRadius(false)` to hide them.
 * 3. **Construction Support:** Retrieve the list of enabled build radii for construction purposes using `GetBuildRadiiForConstruction()`.
 * 4. **Unregistration:** When a building or unit is destroyed or no longer supports a build radius, its `UBuildRadiusComp` should be unregistered using `UnregisterBuildRadiusComponent()`.
 *
 * **Integration with Player Controller:**
 * This component is intended to be part of the player's controller (`CPPPlayerController`), which calls `ShowBuildRadius()` to control the visibility of the build radii based on the game's state.
 *
 * @note The build radii components are now registered and deregistered by the nomadic vehicles that use them in beginplay and
 * begindestroy respecitvely.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPlayerBuildRadiusManager : public UActorComponent
{
    GENERATED_BODY()

public:
    /**
     * @brief Constructs the `UPlayerBuildRadiusManager` component, setting default values.
     *
     * Initializes the component by disabling ticking and preparing it for use within the game.
     */
    UPlayerBuildRadiusManager();

    /**
     * @brief Shows or hides the player's build zone: the merged area of all enabled build radii.
     *
     * @param bShow A boolean flag indicating whether to show (`true`) or hide (`false`) the build radii.
     * @param ZoneStyle Barrier shows every radius times BarrierBuildRadiusMlt in the barrier colour; kept until the
     * next show.
     */
    void ShowBuildRadius(const bool bShow, const EBuildRadiusZoneStyle ZoneStyle = EBuildRadiusZoneStyle::Regular);

    /**
     * @brief Retrieves the list of enabled build radii for construction purposes.
     *
     * @return An array of pointers to `UBuildRadiusComp` representing the enabled build radii.
     * @note This function ensures that the radii are valid and currently enabled before returning them.
     */
    TArray<UBuildRadiusComp*> GetBuildRadiiForConstruction();

    /**
     * @brief Registers a build radius component with the manager.
     *
     * Adds the specified `RadiusComp` to the internal list of build radii for tracking and management.
     *
     * @param RadiusComp The build radius component to register; used to track and manage build radii associated with the player's assets.
     * @note Only valid components that are not already registered are added.
     */
    void RegisterBuildRadiusComponent(UBuildRadiusComp* RadiusComp);

    /**
     * @brief Unregisters a build radius component from the manager.
     *
     * Removes the specified `RadiusComp` from the internal list, stopping its management by this component. This is typically called when a building or unit is destroyed or no longer supports a build radius.
     *
     * @param RadiusComp The build radius component to unregister; used to remove it from tracking.
     * @note If the component is not found in the manager, an error is reported for debugging purposes.
     */
    void UnregisterBuildRadiusComponent(UBuildRadiusComp* RadiusComp);

protected:
    /**
     * @brief Called when the game starts; performs any necessary initialization.
     */
    virtual void BeginPlay() override;

    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    /** Array of build radius components from buildings that support build radii */
    UPROPERTY()
    TArray<UBuildRadiusComp*> M_BuildRadii;

    // Spawned on the first show; draws every shown radius as one merged zone.
    UPROPERTY()
    TObjectPtr<ABuildRadiusZoneDecal> M_ZoneDecal;

    // The circles last handed to the zone decal; the refresh timer only re-pushes when these change.
    TArray<FBuildRadiusZoneCircle> M_ShownZoneCircles;

    FTimerHandle M_ZoneRefreshTimer;

    bool bM_IsZoneShown = false;

    // Kept so the refresh timer and (un)registrations redraw the zone with the radius scale it was shown with.
    EBuildRadiusZoneStyle M_ZoneStyle = EBuildRadiusZoneStyle::Regular;

    /**
     * @brief Validates and cleans up the list of build radius components.
     *
     * Removes any invalid or destroyed radius components from the internal list to maintain integrity and prevent errors.
     *
     * @note This function is called internally to ensure the build radius list remains accurate.
     */
    void EnsureRadiiAreValid();

    /**
     * @brief Retrieves the list of enabled build radii from the manager.
     *
     * Filters the internal list of registered radii to include only those that are currently enabled.
     *
     * @return An array of pointers to `UBuildRadiusComp` representing the enabled build radii.
     */
    TArray<UBuildRadiusComp*> GetEnabledRadii() const;

    /**
     * @brief Checks if a radius lies entirely inside another enabled radius, so the zone can skip it.
     * @param ValidRadiusComp The radius to test; must be valid with a valid owner.
     * @param EnabledRadii The enabled radii it is compared against.
     * @param RadiusMultiplier Scales every radius, as the zone style draws them.
     * @return true if another enabled radius fully contains it.
     */
    static bool IsRadiusCompletelyCovered(const UBuildRadiusComp* ValidRadiusComp,
                                          const TArray<UBuildRadiusComp*>& EnabledRadii,
                                          const float RadiusMultiplier);

    /** @return How much every radius is scaled for the current zone style. */
    float GetZoneRadiusMultiplier() const;

    /** @return The circles of the enabled radii that add area to the zone, largest first. */
    TArray<FBuildRadiusZoneCircle> CollectZoneCircles() const;

    // Collects the circles again and pushes them to the zone decal when they changed since the last push.
    void RefreshZone();

    bool GetHaveZoneCirclesChanged(const TArray<FBuildRadiusZoneCircle>& NewCircles) const;

    void StartZoneRefreshTimer();
    void StopZoneRefreshTimer();

    ABuildRadiusZoneDecal* GetOrSpawnZoneDecal();
    bool GetIsValidZoneDecal() const;

    void DebugDrawZoneCircles(const TArray<FBuildRadiusZoneCircle>& Circles) const;
};
