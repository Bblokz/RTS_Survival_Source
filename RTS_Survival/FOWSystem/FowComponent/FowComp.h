// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/GameUI/MiniMap/RTSMinimapIconHelpers.h"
#include "FowComp.generated.h"

enum class EFowBehaviour : uint8;
class AFowManager;

struct FFowCompMiniMapRuntimeState
{
	FVector M_WorldLocation = FVector::ZeroVector;
	bool bM_HasCachedWorldLocation = false;
	bool bM_ShouldDrawMiniMapIcon = false;
};

/**
 * @brief This component determines the Fog of War functionality of its owning actor.
 *
 * It can be set to either active or passive Fog of War behavior:
 * - **Active**: The unit creates a vision bubble of a specified radius.
 * - Fow_PassiveEnemyVision : The unit is hidden or shown depending on its position relative to the Fog of War and creates
 * vision for the enemy.
 * - **Passive**: The unit is hidden or shown depending on its position relative to the Fog of War.
 * @note After creation, make sure to call `StartFow` with the desired Fog of War type.
 * @note Make sure to specify the vision radius.
 * @post The component will start participating in the Fog of War system after initialization of the system.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UFowComp : public UActorComponent
{
    GENERATED_BODY()

public:
    /**
     * @brief Constructs the UFowComp with default values.
     *
     * Initializes the component and sets default properties.
     */
    UFowComp();

    /**
     * @brief Sets the vision radius for active Fog of War components.
     *
     * @param NewVisionRadius The new vision radius to set; determines the size of the vision bubble.
     * @note A value of zero or less will not update the vision radius.
     */
    UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Fow")
    void SetVisionRadius(const float NewVisionRadius);

    /**
     * @brief Starts the Fog of War participation after a short delay.
     *
     * @param FowComponentBehaviour Determines whether the owner will have a vision bubble or be hidden/shown based on the Fog of War.
     * @param bStartImmediately Whether to ignore the delay start and start immediately; this can be used on units that
     * are not asynced spawned.
     * @note Without bStartImmediately There is a delay before participation starts to ensure the unit is fully initialized.
     * @post The component will begin participating in the Fog of War system.
     */
    UFUNCTION(BlueprintCallable, NotBlueprintable)
    void StartFow(const EFowBehaviour FowComponentBehaviour, const bool bStartImmediately = false);

	/**
	 * @brief Joins the fog now instead of after the start delay; a passive owner is hidden until the fog shows it.
	 * For units that appear in the open the moment they spawn, like the AI's building-trained units: the start delay
	 * covers the player trainer's hidden pre-spawn, and such a unit would stay visible through the fog until it ran
	 * out. Called before StartFow, the next StartFow starts this way.
	 * @note Does nothing without a fog manager (maps without fog), so it never hides a unit for good.
	 */
	void StartFowNowHiddenUntilSeen();

    /**
     * @brief Called when the Fog of War visibility is updated for this component.
     *
     * @param Visibility The visibility value received from the Fog of War system; ranges from 0.0 (hidden) to 1.0 (fully visible).
     * @note Updates the owner's visibility or tags based on the component's Fog of War behavior.
     */
    void OnFowVisibilityUpdated(const float Visibility);

    /**
     * @brief Stops the component's participation in the Fog of War system.
     *
     * Removes the component from the Fog of War manager's lists and stops any pending timers.
     */
    void StopFowParticipation();
	bool Retired() const
	{
		return bM_Retired;
	}
    void StopForRetirement()
    {
        bM_Retired = true;
        StopFowParticipation();
    }

    /**
     * @brief Gets the vision radius of the component.
     *
     * @return The vision radius of the component.
     */
    inline float GetVisionRadius() const { return VisionRadius * M_TemporaryVisionMultiplier; };

    /** @return The vision radius without the temporary multiplier; read this to change it and set it again. */
    float GetBaseVisionRadius() const { return VisionRadius; }

    /**
     * @brief Scales the vision while something lasts, such as a raised observation mast; veterancy and field kits
     * may change the radius itself meanwhile.
     * @param Multiplier Above zero; 1 ends the effect.
     */
    void SetTemporaryVisionMultiplier(const float Multiplier);

	/**
	 * @brief Hides the owner from everybody who is not on its side, wherever they have vision, as in a cloud.
	 * A moment and not a switch: two clouds over one unit cannot end each other's hiding, and a cloud that dies
	 * leaves nobody hidden for good.
	 * @param WorldSeconds Time of the world it lasts until; 0 ends it now.
	 */
	void SetHiddenFromHostilesUntil(double WorldSeconds);
	bool GetIsHiddenFromHostiles() const;

	/**
	 * @brief What a visibility grid says about the spot of a unit, without those the unit is hidden from.
	 * @param SeenBy Bits of the players whose vision reaches the spot.
	 * @return The same bits, unless the unit is hidden: then only those of its own side.
	 */
	static uint8 GetMaskThroughHiding(const AActor& Unit, uint8 SeenBy);

    /**
     * @brief Gets the Fog of War behavior of the component.
     *
     * @return The Fog of War behavior (active or passive).
     */
	inline EFowBehaviour GetFowBehaviour() const { return M_FowBehaviour; };

	/**
	 * @brief Names the player that sees through this component, for owners without an RTS component (a flare, a
	 * vision bubble). It then no longer follows the owning actor.
	 * @param Player Owner index 1..MaxPlayers; an invalid owner suppresses match vision. See GetVisionOwner.
	 */
	void SetVisionOwner(const int32 Player);
	void SetMatchVisionOwner(int32 Player);

	/**
	 * @return Owner index of the player that sees through this component: the player that owns the owning actor
	 * as it was when the component joined the fog or last changed owner. When no player owns it (no RTS component,
	 * neutral or unset owner) a match returns INDEX_NONE. Outside a match the behaviour decides: an active component belongs to player 1, every other one to
	 * the first AI player.
	 */
	int32 GetVisionOwner() const;

	/** @return Whether the component gives a player vision: it has a radius and is not only hidden and shown. */
	bool GetIsVisionSource() const;

	inline const FMinimapIconSettings& GetMiniMapIconSettings() const { return M_MinimapIconSettings; }
	inline const FFowCompMiniMapRuntimeState& GetMiniMapRuntimeState() const { return M_MiniMapRuntimeState; }

	bool GetShouldDrawMiniMapIcon() const;

	void CacheMiniMapWorldLocation(const FVector& WorldLocation);

	void SetShouldDrawMiniMapIcon(const bool bShouldDrawMiniMapIcon);

	/** @brief Leaves the icon of this unit off the minimap for everybody, whoever sees it, until it is set to false. */
	void SetIsKeptOffMiniMap(bool bIsKeptOff);
	bool GetIsKeptOffMiniMap() const { return bM_IsKeptOffMiniMap; }

protected:
    /**
     * @brief Called when the game starts.
     *
     * Initializes references and prepares the component for participation.
     */
    virtual void BeginPlay() override;

    /**
     * @brief Called when the component is destroyed.
     *
     * Cleans up and stops participation in the Fog of War system.
     *
     * @param EndPlayReason The reason why the play has ended.
     */
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    /** The vision radius for active Fog of War components. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Fow")
    float VisionRadius;

private:
    float M_TemporaryVisionMultiplier = 1.f;
	double M_HiddenFromHostilesUntil = 0.0;
	// Nobody was ever hidden this way: the readers need not look for the component.
	static bool bM_HasHiddenAnybody;

	// The answer of the fog, or 0 while the owner is hidden from those that answer is about.
	float GetVisibilityThroughHiding(float FogVisibility) const;
    bool bM_Retired = false;
    bool bM_IsKeptOffMiniMap = false;
	void BeginPlay_InitMiniMapIconSettings();

	void UpdateMiniMapIconSettingsFromOwnerRTSComponent();

    /** Reference to the Fog of War manager handling this component. */
    UPROPERTY()
    TWeakObjectPtr<AFowManager> M_FowManager;

    /**
     * @brief Checks if the Fog of War manager reference is valid.
     *
     * @return True if the manager is valid; false otherwise.
     * @note Attempts to retrieve the manager if not already valid.
     */
    bool GetIsValidFowManager();

	void UpdateMiniMapIconSizeFromFowManager();

    /**
     * @brief Starts participation in the Fog of War system after a specified delay.
     *
     * @param Seconds The delay in seconds before starting participation.
     * @note Used to ensure the unit is fully initialized before participating.
     */
    void StartFowParticipationInSeconds(const float Seconds);

    /**
     * @brief Callback function when it's time to start participating in the Fog of War.
     *
     * Adds the component to the Fog of War manager.
     */
    void OnFowStartParticipation();

    /** Timer handle for delaying the start of Fog of War participation. */
    FTimerHandle M_FowParticpationHandle;

    /** The Fog of War behavior of this component (active or passive). */
    EFowBehaviour M_FowBehaviour;

	// Set once StartFow picked a behaviour; before that an owner change has nothing to switch.
	bool bM_HasStartedFow = false;

	// StartFowNowHiddenUntilSeen came before StartFow: that start joins at once, hidden until seen.
	bool bM_StartNowHiddenRequested = false;

	// Player that owns the owning actor, read when the component joins the fog and on every owner change.
	// INDEX_NONE while no player owns it. Only legacy fog falls back to the behaviour.
	int32 M_VisionOwner = INDEX_NONE;

	// SetVisionOwner chose the player; the owning actor is no longer asked.
	bool bM_HasExplicitVisionOwner = false;

	// Reads the player that owns the owning actor into M_VisionOwner, unless SetVisionOwner chose one.
	void RefreshVisionOwnerFromOwningActor();

	// True while the fog hides the owner and the owner was not hidden already when the fog came; decides whether
	// the owner carries TagUnitHiddenByFog (only while its collision is on). Passive behaviours only.
	bool bM_OwnerHiddenByFog = false;

	/**
	 * @brief The owning unit changed player at runtime: a unit that went from the human to an AI player (or back)
	 * swaps between giving the human vision and being hidden by the human's fog.
	 * @param OldOwner Player the unit belonged to.
	 * @param NewOwner Player the unit belongs to now.
	 */
	void OnOwnerOwningPlayerChanged(uint8 OldOwner, uint8 NewOwner);

	/**
	 * @brief Changes the behaviour of a component that already started; leaves the manager's list of the old
	 * behaviour first, as the manager picks the list to remove from by the behaviour.
	 * @param NewBehaviour Behaviour that fits the new owner.
	 */
	void SwitchFowBehaviour(EFowBehaviour NewBehaviour);

	// Takes the enemy-vision tag and the fog mark off the owner and shows it again if the fog was what hid it.
	void ClearFogStateOnOwner() const;

	UPROPERTY()
	EAllUnitType M_UnitType = EAllUnitType::UNType_None;

	UPROPERTY()
	uint8 M_UnitSubtype = 0;

	bool bM_ShouldUseTinyMiniMapIcon = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MiniMap", meta = (AllowPrivateAccess = "true"))
	FMinimapIconSettings M_MinimapIconSettings;

	// Runtime minimap state is updated by the FOW manager and reused when rebuilding minimap icon draw data.
	FFowCompMiniMapRuntimeState M_MiniMapRuntimeState;
};
