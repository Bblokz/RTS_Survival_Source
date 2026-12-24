// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AddOnArmorPanelAudioSubsystem.h"
#include "AddOnArmorPanelLayout.h"
#include "RTS_Survival/RTSComponents/ArmorComponent/Armor.h"

#include "AddOnArmorPanelsComponent.generated.h"

class UArmorCalculation;
class UMeshComponent;
class UNiagaraSystem;
class UStaticMesh;
class UStaticMeshComponent;
struct FModuleStateChange;
struct FVehicleModuleSnapshot;

/**
 * @brief Fires after a change of the hidden panels reached the panel mesh.
 * First parameter: the hidden-panel mask, one bit per panel in layout order. Second: whether panels were just thrown
 * off by damage or death; false for repairs, regrowth and loaded saves.
 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnAddOnArmorPanelsChanged, int32 /*HiddenPanelMask*/, bool /*bThrowsDebris*/);

/** @brief One add-on armour zone: the panels on one hull side and the plates they protect. */
USTRUCT(BlueprintType)
struct FAddOnArmorPanelZoneSettings
{
	GENERATED_BODY()

	// Hull side whose panels (from the hull mesh's panel layout) belong to this zone.
	UPROPERTY(EditDefaultsOnly, Category="AddOnArmor")
	EAddOnArmorPanelSide Side = EAddOnArmorPanelSide::Left;

	// One zone for the panels of both sides, for a turret whose sides share one armour plate; Side is then unused.
	UPROPERTY(EditDefaultsOnly, Category="AddOnArmor")
	bool bCoversBothSides = false;

	// Registered hull plate types behind the panels; each gets AddOnArmorValue on top of its structural armour.
	UPROPERTY(EditDefaultsOnly, Category="AddOnArmor")
	TArray<EArmorPlate> CoveredPlateTypes;

	UPROPERTY(EditDefaultsOnly, Category="AddOnArmor", meta=(ClampMin="0"))
	float AddOnArmorValue = 15.f;
};

/** @brief Runtime state of one installed zone. */
struct FAddOnArmorPanelZoneState
{
	int32 ModuleId = INDEX_NONE;

	// Indices into the hull mesh's panel layout.
	TArray<int32, TInlineAllocator<AddOnArmorPanelMask::MaxPanelsPerMesh>> PanelIndices;

	// Hidden panels in the order they were hidden; repairs bring back the most recent first.
	TArray<int32, TInlineAllocator<AddOnArmorPanelMask::MaxPanelsPerMesh>> HiddenPanelOrder;

	// Last impact on the zone in the panel mesh's space, so it turns with a turret; the next panel to hide is the
	// intact one closest to it.
	FVector LastHitPosition = FVector::ZeroVector;
	bool bHasLastHit = false;
};

/**
 * @brief Add to a tank whose hull mesh was built by RTS.AddOnArmor.BuildPanelHull. The tank installs one AddOnArmor
 * module per zone when its Blueprint finished the module setup; the zone's damage then hides panels of its side
 * (closest to the hits first, all of them once destroyed) and repairs bring them back. Every panel that damage hides
 * flies off as Niagara debris: its debris mesh from the panel layout (the shared panel or its own) in one pooled burst
 * per hit and debris mesh, with
 * one pooled clang per hit for the tank's weight class (UAddOnArmorPanelAudioSubsystem).
 * A tank can have several of these: one per panel mesh, on the hull or, with bM_IsOnTurret, on a turret.
 * Structural plate values in the Blueprint's armour setup must not include the add-on armour.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UAddOnArmorPanelsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAddOnArmorPanelsComponent();

	/**
	 * @brief Called by the tank right before module finalization, a tick after its Blueprint module setup.
	 * @param ArmorCalculation The tank's armour; the hull mesh must already be registered on it.
	 */
	void InstallAddOnArmorZones(UArmorCalculation* ArmorCalculation);

	/** @brief Keeps the panels in line with a committed AddOnArmor transition (damage, repair, service). */
	void OnAddOnArmorModuleStateChanged(const FModuleStateChange& Change);

	/**
	 * @brief Rebuilds every zone's panels from the module state; loads emit no transitions.
	 * @param bThrowDebris Whether panels that go now fly off with their sound, as on a hit.
	 */
	void SyncAllZonesFromModuleState(bool bThrowDebris = false);

	/**
	 * @brief Called when the tank dies, whatever killed it: every panel still on the hull blasts off as debris (one
	 * burst per zone, faster than a hit) with one clang, and the panels stay hidden for the rest of the tank's life.
	 * Fog-hidden tanks only hide their panels. Later module transitions no longer change the panels.
	 * @param KillShotDirection Direction of the killing projectile, or zero; pushes the pieces along the shot.
	 */
	void BlowOffIntactPanelsOnDeath(const FVector& KillShotDirection);

	/**
	 * @brief Heals every zone a little and brings back the panels that fit the new health.
	 * @param HealthFraction Share of each zone's maximum health to add, in (0, 1].
	 */
	void RegrowZones(float HealthFraction);

	FOnAddOnArmorPanelsChanged& GetOnAddOnArmorPanelsChanged() { return M_OnAddOnArmorPanelsChanged; }

	/** @return True when the panels hang on a turret of the vehicle instead of on its hull. */
	bool GetIsOnTurret() const { return bM_IsOnTurret; }

	/**
	 * @param MeshSide Side in the panel mesh's own space, so it stays the same side of a turning turret.
	 * @return False once a panel on this side of the panel mesh is shot off.
	 */
	bool GetIsSideIntact(EAddOnArmorPanelSide MeshSide) const;

	/**
	 * @param Side Side of the vehicle, whatever way the panel mesh is mounted.
	 * @return True while at least one zone panel on this side of the vehicle has not been shot off.
	 */
	bool GetHasIntactPanels(EAddOnArmorPanelSide Side) const;

	UStaticMeshComponent* GetPanelMesh() const { return M_PanelMesh.Get(); }
	int32 GetPanelCount() const { return M_PanelCentres.Num(); }
	bool GetHasBlownOffPanelsOnDeath() const { return bM_HasBlownOffPanelsOnDeath; }

	/** @return Panel centres in the world, indexed like the layout; empty before the zones install. */
	TArray<FVector> GetPanelWorldCentres() const;

	/** @return Bit per panel that is shot off now, in layout order; panels the crew took down are not in it. */
	int32 GetHiddenPanelMask() const { return M_HiddenPanelMask; }

	/**
	 * @brief Takes exactly this panel off, with debris, and lowers its zone's health to match, so repairs bring it back.
	 * For panels whose damage is counted elsewhere, such as plates that are folded out.
	 * @param PanelIndex Layout index of the panel.
	 * @return False when the panel is already gone or belongs to no zone.
	 */
	bool KnockOffPanel(int32 PanelIndex);

	/**
	 * @brief For panels drawn by a moving mesh: their debris and the search for the panel closest to a hit follow it.
	 * @param PanelIndex Layout index of the panel.
	 * @param MeshSpaceCentre New centre in the panel mesh's space; ignored before the zones install.
	 */
	void SetPanelCentreOverride(int32 PanelIndex, const FVector& MeshSpaceCentre);

	/**
	 * @brief The crew carries these panels away: they are not drawn, throw no debris, and a zone of which nothing hangs
	 * on the vehicle any more neither protects nor takes damage.
	 * @param PanelMask Bit per panel that is off the vehicle now; 0 hangs them all back.
	 */
	void SetPanelsTakenDown(int32 PanelMask);
	int32 GetTakenDownPanelMask() const { return M_TakenDownPanelMask; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditDefaultsOnly, Category="AddOnArmor")
	TArray<FAddOnArmorPanelZoneSettings> M_ZoneSettings;

	// The panels hang on a turret (child actor) of the vehicle instead of on its hull, and turn with it. A zone's Side
	// is then the side of the turret.
	UPROPERTY(EditDefaultsOnly, Category="AddOnArmor")
	bool bM_IsOnTurret = false;

	FOnAddOnArmorPanelsChanged M_OnAddOnArmorPanelsChanged;

	// Throws the shot-off panels; its User.DebrisMesh is set per burst to the hull's debris panel.
	UPROPERTY(EditDefaultsOnly, Category="AddOnArmor")
	TSoftObjectPtr<UNiagaraSystem> M_DebrisSystem;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> M_LoadedDebrisSystem;

	// Debris mesh per panel, indexed like the layout: the panel's own mesh or the layout's shared one; null entries
	// throw nothing.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> M_PanelDebrisMeshes;

	// Bit per panel whose debris mesh is its own, already on its side; the shared mesh is a left panel turned around
	// for right panels.
	int32 M_OwnSideDebrisMask = 0;

	// The hull mesh carrying the panel layout and the panel material slot.
	UPROPERTY()
	TWeakObjectPtr<UStaticMeshComponent> M_PanelMesh;

	// Registered armour mesh whose plates the zones cover: the panel mesh itself, or the mesh it is attached to.
	UPROPERTY()
	TWeakObjectPtr<UMeshComponent> M_ArmorMesh;

	UPROPERTY()
	TWeakObjectPtr<UArmorCalculation> M_ArmorCalculation;

	// Panel centres in the panel mesh's space, indexed like the layout, so they follow a turning turret.
	TArray<FVector, TInlineAllocator<AddOnArmorPanelMask::MaxPanelsPerMesh>> M_PanelCentres;

	// Panel sides in the panel mesh's own space, indexed like the layout; the debris mesh is a left-side panel.
	TArray<EAddOnArmorPanelSide, TInlineAllocator<AddOnArmorPanelMask::MaxPanelsPerMesh>> M_PanelMeshSides;

	TArray<FAddOnArmorPanelZoneState> M_Zones;

	// Which armour-off sound the tank plays, from its subtype when the zones install.
	EAddOnArmorOffSoundWeight M_ArmorOffSoundWeight = EAddOnArmorOffSoundWeight::Medium;

	// Bit per hidden panel, written to the panel mesh's custom primitive data.
	int32 M_HiddenPanelMask = 0;

	// The panel KnockOffPanel is taking off now, which then goes before the one closest to the last hit.
	int32 M_PanelToKnockOff = INDEX_NONE;

	// Bit per panel the crew carried away, see SetPanelsTakenDown.
	int32 M_TakenDownPanelMask = 0;

	FDelegateHandle M_ZoneHitHandle;

	// Set when the tank died and its remaining panels blew off; the panels no longer follow the modules.
	bool bM_HasBlownOffPanelsOnDeath = false;

	void UnbindZoneHit();

	bool GetIsValidPanelMesh() const;
	bool GetIsValidArmorCalculation() const;
	bool GetIsValidDebrisSystem() const;

	/** @return The first mesh with a panel layout, on the hull or the turrets, that no other component uses, or null. */
	UStaticMeshComponent* FindPanelMesh(const UAddOnArmorPanelLayout*& OutLayout) const;
	/** @return The static meshes that may carry the panels: the owner's own, or those of its turrets. */
	TArray<UStaticMeshComponent*> GetPanelMeshCandidates() const;
	/** @return True when another panels component of the owner already uses the mesh. */
	bool GetIsPanelMeshClaimed(const UStaticMeshComponent* PanelMesh) const;
	/** @return The panel mesh when registered for armour, else its nearest registered attach parent, or null. */
	UMeshComponent* FindArmorMesh(const UArmorCalculation& ArmorCalculation) const;
	/** @return The mesh of the panels' turret that is registered for armour, never a hull mesh, or null. */
	UMeshComponent* FindTurretArmorMesh(const UArmorCalculation& ArmorCalculation) const;
	FVector GetPanelWorldCentre(int32 PanelIndex) const;
	/** @return The side a zone sorts the panel by: the side of the vehicle, or of the turret for turret panels. */
	EAddOnArmorPanelSide GetPanelZoneSide(int32 PanelIndex) const;
	/** @return The side of the vehicle the panel is on now. */
	EAddOnArmorPanelSide GetPanelVehicleSide(int32 PanelIndex) const;
	/** @return World direction a thrown panel leaves the vehicle in. */
	FVector GetPanelOutwardDirection(int32 PanelIndex, const FTransform& MeshTransform) const;
	bool CachePanelCentres(const UStaticMeshComponent& PanelMesh, const UAddOnArmorPanelLayout& Layout);
	void CacheDebris(const UAddOnArmorPanelLayout& Layout);
	void CacheArmorOffSoundWeight();

	/**
	 * @brief Registers the zone's add-on armour on its plates and installs its module with that coverage.
	 * @param Settings Zone to install; its panels are the cached panels on its side, or all of them.
	 * @return False when the zone has no panels or plates, or the armour rejected the module or its coverage.
	 */
	bool InstallZone(const FAddOnArmorPanelZoneSettings& Settings);

	void OnAddOnArmorZoneHit(int32 ModuleId, const FVector& HullLocalHitPosition);
	int32 FindZoneIndexByModuleId(int32 ModuleId) const;
	/**
	 * @brief Hides or restores the zone's panels to match its module state.
	 * @param ZoneIndex Zone to sync.
	 * @param bThrowDebris Whether newly hidden panels fly off as debris; false for loads, which only restore a state.
	 */
	void SyncZoneFromModuleState(int32 ZoneIndex, bool bThrowDebris);

	/**
	 * @brief Damage hides panels in proportion to the lost module health; yellow keeps one panel, red none.
	 * @param Snapshot Current state of the zone's module.
	 * @param PanelCount Panels of the zone.
	 * @return The number of panels that should be hidden.
	 */
	static int32 GetHiddenPanelTarget(const FVehicleModuleSnapshot& Snapshot, int32 PanelCount);

	/** @return False when every panel of the zone is already hidden. */
	bool HidePanelClosestToLastHit(FAddOnArmorPanelZoneState& Zone);
	/** @brief Closest intact panel to the zone's last hit, or INDEX_NONE; panels in the ignored mask do not count. */
	int32 FindPanelClosestToLastHit(const FAddOnArmorPanelZoneState& Zone, int32 IgnoredPanelMask) const;
	/** Switches the armour of zones off or on after a change of the taken-down or the shot-off panels. */
	void ApplyTakenDownZones() const;
	void RestoreLastHiddenPanel(FAddOnArmorPanelZoneState& Zone);
	FVector GetZoneWorldCentre(const FAddOnArmorPanelZoneState& Zone) const;
	/** @return World location of the zone's last hit, or the zone's centre when it was never hit. */
	FVector GetZoneHitWorldLocation(const FAddOnArmorPanelZoneState& Zone) const;
	void WriteHiddenPanelMask() const;

	/**
	 * @brief Throws the given panels off the hull, one pooled Niagara burst per debris mesh among them (end plates can
	 * have their own); nothing while fog of war hides the owner.
	 * @param Zone Zone the panels belong to; its last hit pushes the pieces away from the impact.
	 * @param PanelIndices Layout indices of the panels that were just hidden.
	 * @param SpeedScale Scales the outward speed and upward kick; death blasts throw harder than hits.
	 * @param ExtraVelocity Added to every piece, e.g. a push along the killing shot.
	 */
	void ThrowPanelDebris(const FAddOnArmorPanelZoneState& Zone, TConstArrayView<int32> PanelIndices,
	                      float SpeedScale = 1.f, const FVector& ExtraVelocity = FVector::ZeroVector) const;
	/**
	 * @brief Spawns one pooled burst of the given panels, which all fly off as the same debris mesh.
	 * @param HitLocation World location the pieces drift away from.
	 * @param DebrisMesh Mesh every piece of the burst draws.
	 * @param PanelIndices Layout indices of the panels in this burst.
	 * @param SpeedScale Scales the outward speed and upward kick.
	 * @param ExtraVelocity Added to every piece.
	 */
	void SpawnDebrisBurst(const FVector& HitLocation, UStaticMesh* DebrisMesh, TConstArrayView<int32> PanelIndices,
	                      float SpeedScale, const FVector& ExtraVelocity) const;
	/**
	 * @brief Plays the weight class's armour-off clang at the zone's last hit; nothing while fog of war hides the owner.
	 * @param Zone Zone that just lost panels.
	 */
	void PlayArmorOffSound(const FAddOnArmorPanelZoneState& Zone) const;
	/** @return World Z of the ground under the location, or the owner's Z when nothing is hit. */
	float GetGroundHeightBelow(const FVector& WorldLocation) const;
};
