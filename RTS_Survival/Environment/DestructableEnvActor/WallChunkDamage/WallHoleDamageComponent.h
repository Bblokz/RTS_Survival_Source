// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallDamageShared.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleField.h"

#include "WallSectionFallMotion.h"
#include "WallSectionFallSettings.h"
#include "WallHoleDamageComponent.generated.h"

class UHealthComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTexture2D;
class UNiagaraSystem;
class UStaticMesh;
class UStaticMeshComponent;
struct FDamageEvent;

namespace WallHoleMask
{
	// Custom primitive data layout the procedural hole materials read (Tools/WallChunks/make_wall_holes_material.py).
	// 8..10: grid cells, one bit per cell, 20 per float. 11..34: 6 holes as (mesh X, mesh Y, mesh Z, radius).
	inline constexpr int32 FirstGridPrimitiveDataIndex = 8;
	inline constexpr int32 CellsPerGridFloat = 20;
	inline constexpr int32 MaxGridFloats = 3;
	inline constexpr int32 MaxGridCells = CellsPerGridFloat * MaxGridFloats;
	inline constexpr int32 FirstHolePrimitiveDataIndex = 11;
	inline constexpr int32 FloatsPerHole = 4;
	inline constexpr int32 MaxHoles = 6;
}

// Which mesh axis the wall runs along; the grid of knock-out cells lies on that axis and Z. Must match the material
// instance's WallGridAlongY (0 for AlongX, 1 for AlongY) and WallGridColumns (0 for NoGrid).
UENUM(BlueprintType)
enum class EWallHoleGridAxis : uint8
{
	AlongX,
	AlongY,
	// Towers and other shapes that are not one flat wall: holes only; full slots merge the two nearest holes.
	NoGrid
};

// Where the hole mask lives. Custom primitive data holds 6 holes (shared masters of towers, pits, trees, gates); the
// field texture holds any number of holes and tank breaches (the `_WallHolesField` masters, Rus concrete walls).
UENUM(BlueprintType)
enum class EWallHoleMaskStorage : uint8
{
	CustomPrimitiveData,
	FieldTexture
};

// Field-texture mode: the wall face unrolled along a centre line into a small CPU-written mask (WallHoleField.h).
USTRUCT(BlueprintType)
struct FWallHoleFieldSettings
{
	GENERATED_BODY()

	// Mesh-space XY centre line of the wall, 2 or 3 points (L corners). Empty: the long axis of the mesh bounds.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	TArray<FVector2D> WallPathPoints;

	// Wall thickness in cm; 0 takes the short side of the mesh bounds (straight walls only).
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles", meta=(ClampMin="0.0"))
	float WallThickness = 0.f;

	// Mask resolution in cm; the noise in the material adds the detail between texels.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles", meta=(ClampMin="2.0"))
	float TexelSize = 6.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles", meta=(ClampMin="16", ClampMax="1024"))
	int32 MaxTexels = 512;

	// Separate holes kept; past this a new hit widens the nearest hole instead.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles", meta=(ClampMin="6"))
	int32 MaxHoles = 160;
};

USTRUCT(BlueprintType)
struct FWallHoleGridSettings
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	EWallHoleGridAxis GridAxis = EWallHoleGridAxis::AlongX;

	// Must match the material instance's WallGridCellSize; columns and rows come from the mesh bounds the same way
	// (round(size / cell), the last column and row take the remainder).
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	float CellSize = 150.f;

	// A hole at least this share of a cell wide knocks out the whole cell it hit (structural failure).
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	float CellBreakRadiusShare = 0.75f;

	// When all hole slots are used, the oldest hole turns into the cells it covers; cells within its radius plus this
	// share of a cell go.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	float BakeReachShare = 0.35f;

	// A hit inside an existing hole grows it instead of taking a slot: new radius = distance + this x hit radius.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	float GrowRadiusShare = 0.7f;

	// Holes smaller than this are not worth a slot.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	float MinHoleRadius = 12.f;

	// Moves the hole sphere back toward the shooter by this share of its radius, so it bites a shallow scoop instead of
	// a ball centred on the surface. Round, thin shapes (tree trunks) use about 0.5 so a hole doesn't cut them through;
	// walls keep 0. The bite is radius x (1 - share) deep and 2 x radius x sqrt(1 - share²) wide.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles", meta=(ClampMin="0.0", ClampMax="0.9"))
	float HoleCentreOutsetShare = 0.f;

	// Face area each flying piece stands for (cm²).
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	float AreaPerDebrisPiece = 4500.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	int32 MaxPiecesPerHit = 12;

	// Spacing of the pieces thrown when the wall collapses.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	float CollapsePieceSpacing = 110.f;

	// Most pieces one collapse throws (big towers).
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	int32 MaxCollapsePieces = 120;
};

// Where a hit's debris starts on a closed shape (towers, trees): the struck surface and the way out of it, mesh space.
// Pieces sampled inside the hole sphere would start inside a hollow tower and fly into it, out of sight.
struct FWallHolePieceAnchor
{
	FVector SurfacePoint = FVector::ZeroVector;
	FVector Outward = FVector::ZeroVector;

	bool GetIsSet() const { return not Outward.IsNearlyZero(); }
};

USTRUCT()
struct FWallHole
{
	GENERATED_BODY()

	// Sphere centre in the wall mesh's space (on the struck surface).
	UPROPERTY()
	FVector Centre = FVector::ZeroVector;

	UPROPERTY()
	float Radius = 0.f;

	// Field mode: the hole on the unrolled wall (along the path, height) and the face it was struck on.
	UPROPERTY()
	float U = 0.f;

	UPROPERTY()
	float Z = 0.f;

	UPROPERTY()
	bool bIsFrontSide = true;
};

/**
 * @brief Procedural wall holes without extra geometry (WallHitMasking.md options A + B): a hit writes a noise-edged
 * sphere hole into custom primitive data, big hits and overflowing holes knock out whole grid cells, and the missing
 * part flies off as pooled Niagara debris. ADestructableEnvActor, AHPActorObjectsMaster (building expansions) and
 * ANomadicVehicle (only while it stands as a building) forward hits; every heal of the owner's UHealthComponent closes the newest damage first.
 * @note Set WallMeshComponentName, DamagedMaterials (masked _WallHoles instances per slot), DebrisMeshes and
 * GridSettings (axis and cell size matching the material instance).
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent), BlueprintType)
class UWallHoleDamageComponent : public UActorComponent
{
	GENERATED_BODY()
	friend struct FRTSFacetReadback;

public:
	UWallHoleDamageComponent();

	/**
	 * @brief Called by the owner after it applied the damage; cuts a hole at the hit.
	 * @param DamageAmount Damage after the owner's reduction.
	 * @param DamageEvent A point event carries the impact; any other event uses the causer's position (splash).
	 * @param DamageCauser The projectile, bomb or ability actor; may be null.
	 * @param HealthBefore Owner health before this hit.
	 * @param HealthAfter Owner health after this hit.
	 */
	void OnOwnerDamaged(float DamageAmount, const FDamageEvent& DamageEvent, const AActor* DamageCauser,
	                    float HealthBefore, float HealthAfter);

	/**
	 * @brief Repairs bring the wall back: the newest holes and cells close until the damage fits the health again.
	 * @param HealthAfter Owner health after the repair.
	 * @param MaxHealth Owner max health.
	 */
	void OnOwnerHealed(float HealthAfter, float MaxHealth);

	/**
	 * @brief Closes every hole at once and puts the intact materials back, without a repair. A nomadic building that
	 * packs up into its truck uses it: the damage belongs to the mesh that is going away.
	 */
	void ClearAllDamage();

	/**
	 * @brief Keeps the direction of a hit that may kill the owner, so the collapse throws its pieces that way. The
	 * owner dies inside its own TakeDamage, before OnOwnerDamaged could tell.
	 */
	void NoteIncomingShot(const FDamageEvent& DamageEvent, const AActor* DamageCauser);

	// Owners with a known max health (building expansions) set it on every hit and repair.
	void SetOwnerMaxHealth(const float MaxHealth)
	{
		M_MaxOwnerHealth = MaxHealth;
		bM_HasKnownMaxHealth = true;
	}

	/**
	 * @brief Throws everything still standing as debris. Runs once.
	 * @param bHideAndDestroyOwner Destructible walls vanish and die after the debris; building expansions keep their
	 * mesh for their own death (vertical sink).
	 */
	UFUNCTION(BlueprintCallable, Category="WallHoles")
	void CollapseIntoPieces(bool bHideAndDestroyOwner = true);

	UFUNCTION(BlueprintPure, Category="WallHoles")
	int32 GetHoleCount() const { return M_Holes.Num(); }

	UFUNCTION(BlueprintPure, Category="WallHoles")
	int32 GetBreachCount() const { return M_Breaches.Num(); }

	// Removed share of the wall face (holes, cells, breaches), 0..1.
	UFUNCTION(BlueprintPure, Category="WallHoles")
	float GetRemovedFaceShare() const;

	// Highest health seen on the owner (environment walls) or its known max (building expansions).
	float GetKnownMaxOwnerHealth() const { return M_MaxOwnerHealth; }

	bool GetIsFieldMode() const { return MaskStorage == EWallHoleMaskStorage::FieldTexture; }
	bool GetHasCollapsed() const { return bM_HasCollapsed; }

	// The unrolled wall of field mode; uninitialised in custom primitive data mode or before BeginPlay.
	const FWallHoleField& GetField() const { return M_Field; }

	/**
	 * @brief Cuts or widens a tank breach (field mode only); throws the newly broken part along the tank's travel.
	 * A new breach that removes nothing (a tank through an existing gap) is not kept.
	 * @param InOutBreachIndex INDEX_NONE starts a new breach and receives its index; later calls widen that breach.
	 * @param Breach The breach as it stands now (interval the hull covered, hull height, how far the top has fallen).
	 * @param WorldTravelDirection The tank's travel; debris falls that way and a later collapse throws that way.
	 * @param DebrisSpeedScale Toppling slabs fly slower than shell debris.
	 * @param NoDebrisZone Unrolled (U, Z) box where no debris starts (inside the hull); an invalid box keeps all.
	 * @return Face area this call removed, cm².
	 */
	float ApplyBreach(int32& InOutBreachIndex, const FWallHoleFieldBreach& Breach, const FVector& WorldTravelDirection,
	                  float DebrisSpeedScale, const FBox2D& NoDebrisZone);

	// ---- Sections that fall as pieces (WallHoleSectionFalls.cpp) ----
	/** @return Whether parts of this wall that lose their hold come off as large pieces of the wall. */
	bool GetDoSectionsFall() const;
	bool GetHasFallenSections() const { return bM_HasFallenSections; }
	/**
	 * @brief The dying wall breaks along a ragged line: what is above it topples the way of the last hit. Runs once.
	 * @return False for walls whose sections do not fall; nothing was done then.
	 */
	bool FallOnOwnerDeath();
	// A section came off by a hit (not a breach, not a repair or a snapshot): collision and sight can follow.
	FSimpleMulticastDelegate OnSectionFell;
	// Something of the wall went, or came back: holes, fallen sections and every step of a breach, on host and guests
	// (field mode only).
	FSimpleMulticastDelegate OnFieldChanged;

	/** @return True when a tank breach has removed the wall at this world point (field mode). */
	bool GetIsWorldPointInBreach(const FVector& WorldPoint) const;

	// Pieces the wall breaks into (its debris meshes), for rubble that stays.
	const TArray<TObjectPtr<UStaticMesh>>& GetDebrisMeshes() const { return DebrisMeshes; }

	// For ruins that change to sections: their holes move along (RuinSections/).
	const TArray<FWallHole>& GetHoles() const { return M_Holes; }
	/** @return The holes as the network sends them. A guest has only these; host and guest get the same numbers here. */
	TArray<FWallHole> GetHolesAsSent() const;
	const TArray<TObjectPtr<UMaterialInterface>>& GetDamagedMaterials() const { return DamagedMaterials; }
	const FWallChunkHoleSettings& GetHoleSettings() const { return HoleSettings; }

	// The hole materials are drawn grey until the driver is ready for them. Whoever binds this can keep the whole look until
	// then and calls ShowHoles afterwards (RuinSections/RuinLookWarmUp). Unbound: they show at once.
	DECLARE_DELEGATE_RetVal(bool, FMayShowHoles);
	FMayShowHoles MayShowHoles;
	void ShowHoles();

	// Direction of the last shell (or tank travel) that struck the wall; zero before the first hit.
	FVector GetLastShotDirection() const { return M_LastShotDirection; }

	// A wall that crumbles in place on death (UWallTankBreachComponent) keeps its field materials when the owner dies,
	// instead of the intact ones being put back for the owner's own death.
	void SetKeepDamageOnOwnerDeath(const bool bKeep) { bM_KeepDamageOnOwnerDeath = bKeep; }

#if WITH_EDITOR
	// Authoring (RTS.WallBreach.ConfigureRusWall): switch a wall template to field mode.
	void Editor_SetFieldMode(const TArray<UMaterialInterface*>& InDamagedMaterials, const TArray<FVector2D>& PathPoints,
	                         float Thickness);
	void Editor_SetDamagedMaterials(const TArray<UMaterialInterface*>& InDamagedMaterials);
	// Authoring of a hole component added to a Blueprint that had none (the airport wire fence).
	void Editor_SetUp(const FName InWallMeshComponentName, const TArray<UStaticMesh*>& InDebrisMeshes,
	                  const bool bInCollapseIntoChunksOnDeath)
	{
		Modify();
		WallMeshComponentName = InWallMeshComponentName;
		DebrisMeshes.Reset();
		for (UStaticMesh* const Mesh : InDebrisMeshes)
		{
			DebrisMeshes.Add(Mesh);
		}
		CollapseSettings.bCollapseIntoChunksOnDeath = bInCollapseIntoChunksOnDeath;
	}

	// Authoring: shells fly through this wall's openings (RTS.WallHoles.SetShellPassThrough).
	void Editor_SetLetShellsPassThrough(const bool bLetThrough)
	{
		Modify();
		bLetShellsPassThrough = bLetThrough;
	}

	// Authoring (RTS.WallHoles.SetSectionFall).
	void Editor_SetSectionFall(const FWallSectionFallSettings& Settings)
	{
		Modify();
		SectionFall = Settings;
	}
	const FWallSectionFallSettings& Editor_GetSectionFall() const { return SectionFall; }

	// Authoring: a wall that crumbles in place (UWallTankBreachComponent) must not also collapse and vanish on death.
	void Editor_SetCollapseIntoChunksOnDeath(const bool bCollapse)
	{
		Modify();
		CollapseSettings.bCollapseIntoChunksOnDeath = bCollapse;
	}

	// Authoring: the wall's own debris pieces (shell holes, breaches, rubble) replace the ones it had.
	void Editor_SetDebrisMeshes(const TArray<UStaticMesh*>& InDebrisMeshes)
	{
		Modify();
		DebrisMeshes.Reset();
		for (UStaticMesh* const Mesh : InDebrisMeshes)
		{
			DebrisMeshes.Add(Mesh);
		}
	}
#endif

	/** @return The breach at this index; null when out of range. */
	const FWallHoleFieldBreach* GetBreach(const int32 BreachIndex) const
	{
		return M_Breaches.IsValidIndex(BreachIndex) ? &M_Breaches[BreachIndex] : nullptr;
	}

	UFUNCTION(BlueprintPure, Category="WallHoles")
	int32 GetHiddenCellCount() const;

	// The mesh this component cuts holes into; null before BeginPlay. Owners with several hole components route hits by it.
	UStaticMeshComponent* GetWallMeshComponent() const { return M_WallMesh; }

	// Opted-in flat walls let shells fly through their openings (WallChunkDamage.md "Shells through walls").
	bool GetLetsShellsPassThrough() const { return bLetShellsPassThrough; }

	/**
	 * @brief Whether a shell's path through the wall at this point runs through an opening on both faces. The collision
	 * has no holes, so the projectile asks this instead of trusting its trace.
	 * @param WorldPoint Where the shell struck the wall's collision.
	 * @param WorldDirection The shell's travel.
	 * @return True on a collapsed wall, or where the entry and the exit face are both removed; false on walls that do
	 * not let shells through, on towers and other closed shapes, and for grazing shots that would run inside the wall.
	 */
	bool GetIsOpenThroughAt(const FVector& WorldPoint, const FVector& WorldDirection) const;

	/**
	 * @brief Test hit without a projectile, for tuning.
	 * @param WorldLocation Impact point on the wall.
	 * @param ShotDirection Direction the shell travelled.
	 * @param CalibreMm Calibre the hole is sized for.
	 * @return Face area this hit removed, in m².
	 */
	UFUNCTION(BlueprintCallable, Category="WallHoles|Debug")
	float Debug_FireTestHit(FVector WorldLocation, FVector ShotDirection, float CalibreMm);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	FName WallMeshComponentName = TEXT("StaticMesh");

	// Masked materials per slot, swapped in on the first hole; the intact wall keeps its opaque ones.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	TArray<TObjectPtr<UMaterialInterface>> DamagedMaterials;

	// Pieces the missing parts fly off as, scaled to the area each stands for.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	TArray<TObjectPtr<UStaticMesh>> DebrisMeshes;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	FWallChunkHoleSettings HoleSettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	FWallHoleGridSettings GridSettings;

	// FieldTexture needs DamagedMaterials on a `_WallHolesField` master; the grid is not used then.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	EWallHoleMaskStorage MaskStorage = EWallHoleMaskStorage::CustomPrimitiveData;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles",
		meta=(EditCondition="MaskStorage == EWallHoleMaskStorage::FieldTexture"))
	FWallHoleFieldSettings FieldSettings;

	// bCollapseIntoChunksOnDeath: destructible walls hide and die; building expansions throw the debris and keep
	// their own death.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	FWallChunkCollapseSettings CollapseSettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles")
	FWallSectionFallSettings SectionFall;

	// Shells fly through openings that go through the wall. AP-type shells whose own hole goes through fly on;
	// HE and HEAT only pass through openings already there. Flat walls only: field mode or a grid along X or Y.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="WallHoles|PassThrough")
	bool bLetShellsPassThrough = false;

public:
	/** @brief Keep damage beyond the first world record independently recoverable.
	 * @param Bytes Page data or one changed hole.
	 * @param bDelta True for a single change.
	 * @param bEffects Allow flying fragments.
	 * @param bOverflow Select the tail starting at hole 150.
	 */
	void NetCopy_ApplyHoles(TConstArrayView<uint8> Bytes, bool bDelta, bool bEffects, bool bOverflow);
	/** @brief Recover missing events without replaying debris or sound for old damage.
	 * @param Bytes Facet payload after the version.
	 * @param bDelta True for a Break, false for a complete replacement.
	 * @param bEffects Allow the live break presentation.
	 */
	void NetCopy_ApplyBreaches(TConstArrayView<uint8> Bytes, bool bDelta, bool bEffects);
private:
	/** @brief Restore one component without overwriting an independently delivered tail.
	 * @param Bytes Whole facet.
	 * @param Offset Next unread byte, advanced on success.
	 * @param bOverflow Select the second page.
	 * @return False for incomplete data or an unavailable mesh.
	 */
	bool NetReadPage(TConstArrayView<uint8> Bytes, int32& Offset, bool bOverflow);
	void NetReadCells(TConstArrayView<uint8> Bytes);

	uint16 M_NetBreakVersion = 0;

	uint16 M_NetOverflowVersion = 0;
	uint16 M_NetBreachVersion = 0;
	TArray<uint8> M_NetBreachDirections;
	// Coalesce crossing steps without losing a parked tank's last cut.
	TArray<int32> M_NetPendingBreaches;
	FTimerHandle M_NetBreachTimer;
	void NetFlushBreach();
	void NetPublishBreach(int32 Index);
	/** @brief Keep the slot rollover and shot direction together for the presentation.
	 * @param ChangedIndex Host slot, or INDEX_NONE for repairs.
	 * @param Direction World shot direction.
	 * @param bReplaced The oldest slot was recycled.
	 */
	void NetNoteHoles(int32 ChangedIndex, const FVector& Direction, bool bReplaced = false);
	void NetNoteBreach(int32 Index, const FVector& Direction);
	void NetPackHole(TArray<uint8>& Bytes, const FWallHole& Hole) const;
	FWallHole NetReadHole(TConstArrayView<uint8> Bytes) const;
	void NetRefreshMask();
	/** @brief Reuse the local debris settings while keeping the host cut.
	 * @param Index Destination slot.
	 * @param Hole Decoded host shape.
	 * @param Yaw Packed shot heading.
	 * @param bReplaced Bake the oldest slot first.
	 * @param bEffects Allow debris.
	 */
	void NetPlayHole(int32 Index, const FWallHole& Hole, uint8 Yaw, bool bReplaced, bool bEffects);
	/** @brief Detect the transition to a fallen top once across repairs and retransmission.
	 * @param Index Host breach slot.
	 * @param Bytes One encoded breach.
	 * @param bEffects Allow contact and falling effects.
	 */
	void NetApplyBreach(int32 Index, TConstArrayView<uint8> Bytes, bool bEffects);

	void BeginPlay_FindWallMesh();
	void CacheWallShape();
	// Building expansions swap their mesh when construction finishes; the grid and bounds follow the current mesh.
	void EnsureWallShapeIsCurrent();
	void BeginPlay_CacheDebrisAreas();
	void BeginPlay_BindOwnerDeath();
	// Owners with a health component (building expansions, garrisons, health walls) close holes on every heal.
	void BeginPlay_BindOwnerHealing();
	void OnOwnerHealthHealed(float HealthAfter, float MaxHealth);

	/**
	 * @brief A hit inside the mesh bounds can still be clear of the mesh (a shell bursting on a pit's gun mid-pit);
	 * such a hole would take a slot and throw debris from the air.
	 * @param MeshSpaceCentre Hole centre in mesh space.
	 * @param Radius Hole radius in mesh space.
	 * @return True when the hole sphere touches the wall mesh's collision, or the mesh has no query collision.
	 */
	bool GetDoesHoleTouchWallMesh(const FVector& MeshSpaceCentre, float Radius) const;

	/** @return Where the hole sphere goes: on the surface, or moved back along the shot by HoleCentreOutsetShare. */
	FVector GetOutsetHoleCentre(const FVector& SurfacePoint, const FTransform& MeshTransform, const FVector& ShotDirection,
	                            float Radius) const;

	/**
	 * @brief Closed shapes (no grid) throw debris from the struck surface outward; walls keep their shell spread and
	 * throw through the face along the shot.
	 * @param SurfacePoint Struck point in mesh space.
	 * @param MeshTransform The wall mesh's transform.
	 * @param ShotDirection World shot direction.
	 * @return An unset anchor for walls with a grid.
	 */
	FWallHolePieceAnchor MakePieceAnchor(const FVector& SurfacePoint, const FTransform& MeshTransform,
	                                     const FVector& ShotDirection) const;

	/**
	 * @brief Grows the hole the hit lands in, or takes a slot (baking or merging the oldest hole when full), and
	 * knocks out the hit cell for a big enough hole.
	 * @param MeshPoint Hole centre in mesh space.
	 * @param Radius Hole radius after the health cap.
	 * @param Anchor Where closed shapes start their pieces; unset for walls.
	 * @param OutPieces Receives the debris for the removed part; a hit on a hole at its size cap still chips the rim.
	 * @return Face area removed (cm²), an estimate that ignores overlaps.
	 */
	float CutHole(const FVector& MeshPoint, float Radius, const FWallHolePieceAnchor& Anchor,
	              TArray<FWallDebrisPiece>& OutPieces);
	float FreeOldestSlot(TArray<FWallDebrisPiece>& OutPieces);
	float BakeOldestHoleIntoCells(TArray<FWallDebrisPiece>& OutPieces);
	void MergeOldestHoleIntoNearest();
	float HideCell(int32 CellIndex, TArray<FWallDebrisPiece>& OutPieces);

	/**
	 * @brief Debris for a removed sphere shell on the wall, one piece per AreaPerDebrisPiece.
	 * @param Centre Hole centre in mesh space.
	 * @param InnerRadius Zero for a new hole, the old radius for a grown one.
	 * @param OuterRadius Outer radius.
	 * @param Anchor When set, pieces start on the struck surface around it instead of inside the sphere shell.
	 * @param OutPieces Receives the pieces.
	 */
	void AddHolePieces(const FVector& Centre, float InnerRadius, float OuterRadius, const FWallHolePieceAnchor& Anchor,
	                   TArray<FWallDebrisPiece>& OutPieces) const;
	/** @return One piece's start in mesh space: around the anchor when set, else inside the removed shell. */
	FVector GetHolePieceStart(const FVector& Centre, float InnerRadius, float OuterRadius,
	                          const FWallHolePieceAnchor& Anchor) const;
	void AddPiece(const FVector& MeshPoint, float PieceArea, TArray<FWallDebrisPiece>& OutPieces) const;

	// Field mode has no knock-out cells.
	bool GetHasGrid() const
	{
		return not GetIsFieldMode() && GridSettings.GridAxis != EWallHoleGridAxis::NoGrid;
	}
	// Position along the wall (mesh X or Y) and height (mesh Z): the grid's plane.
	FVector2D GetGridPoint(const FVector& MeshPoint) const;
	FVector GetMeshPointFromGrid(const FVector2D& GridPoint) const;
	int32 GetCellIndexAt(const FVector& MeshPoint) const;
	void GetCellRect(int32 CellIndex, FVector2D& OutMin, FVector2D& OutMax) const;
	bool GetIsCellHidden(int32 CellIndex) const;
	bool GetIsMeshPointRemoved(const FVector& MeshPoint) const;
	/**
	 * @brief The flat wall's front normal, thickness and the point's offset from its centre plane, mesh space.
	 * @return False for closed shapes (no grid in slot mode) and before the shape is known.
	 */
	bool GetFlatWallFaceAt(const FVector& MeshPoint, FVector& OutMeshFaceNormal, float& OutThickness,
	                       float& OutCentreOffset) const;
	/**
	 * @brief Corner walls (field paths of two segments): whether the shell's path runs on into the other leg. The
	 * projectile ignores the whole mesh once through, so it would cross that leg without a hole.
	 */
	bool GetDoesPathCrossOtherLeg(const FVector& MeshPoint, const FVector& MeshDirection) const;
	// Field mode counts the breaches only when asked: the shell hole budget ignores what tanks broke.
	float GetRemovedAreaEstimate(bool bIncludeBreaches = true) const;
	float GetFaceArea() const;
	float GetAllowedRemovedArea(float HealthFractionAfter) const;

	float ApplyHit(const FVector& WorldHit, const FVector& ShotDirection, float HoleRadius, float AllowedArea);
	void WriteMask();

	// ---- Field mode (WallHoleField.h) ----
	void InitField();
	/**
	 * @brief Field-mode hit: a new hole on the struck face (through to the other face when wider than the wall is
	 * thick); a hit deep inside an opening flies through it, one near the rim bites a new circle out of the edge.
	 * @param MeshSurfacePoint Struck point in mesh space.
	 * @param ShotDirection World shot direction, zero for splash.
	 * @param Radius Hole radius after the health cap.
	 * @param OutPieces Receives the debris of the broken part.
	 * @param OutExitNormal World face normal the debris leaves by; zero when unknown.
	 * @return Face area removed, cm².
	 */
	float CutFieldHole(const FVector& MeshSurfacePoint, const FVector& ShotDirection, float Radius,
	                   TArray<FWallDebrisPiece>& OutPieces, FVector& OutExitNormal);
	/** @return Index of the hole a hit at (U, Z) on this face lands in; INDEX_NONE when it lands on intact wall. */
	int32 FindFieldHoleAt(float U, float Z, bool bIsFrontSide) const;
	/** @return Index of the hole whose rim lies nearest to (U, Z) on this face; INDEX_NONE when there are none. */
	int32 FindNearestFieldHole(float U, float Z, bool bIsFrontSide) const;
	// Grows a hole to NewRadius (clamped to the max hole radius) and throws the broken ring.
	void GrowFieldHole(int32 HoleIndex, float NewRadius, TArray<FWallDebrisPiece>& OutPieces);
	FWallHoleFieldHole MakeFieldHole(const FWallHole& Hole) const;
	void AddFieldRingPieces(float U, float Z, bool bIsFrontSide, float InnerRadius, float OuterRadius,
	                        TArray<FWallDebrisPiece>& OutPieces) const;
	void RebuildField();
	/**
	 * @brief Drops wall the holes and breaches cut loose from the ground (floating chunks, thin drips).
	 * @param OutPieces Receives debris for each piece that falls; null when nothing should fly (a field rebuild).
	 * @return Face area removed, cm².
	 */
	float RemoveFieldIslands(TArray<FWallDebrisPiece>* OutPieces);
	/**
	 * @brief One look at what hangs loose; RemoveFieldIslands repeats it while sections fall.
	 * @param OutPieces As RemoveFieldIslands.
	 * @param bOutSectionFell Set when a part large enough to fall as pieces came off.
	 */
	float RemoveFieldIslandsOnce(TArray<FWallDebrisPiece>* OutPieces, bool& bOutSectionFell);
	/** @brief What a breach step opened falls: shoved ahead of the hull, down over it, or the whole run at once. */
	bool StartBreachFall(const FWallHoleField& Before, const FWallHoleFieldBreach& Breach);
	// The span rule and the wall's openings, before the first damage.
	void PrepareSectionFalls();
	/** @return Whether these texels are large enough to fall as pieces. */
	bool GetIsSection(const FWallHoleField& Before, TConstArrayView<int32> Texels) const;
	/**
	 * @brief Lets a section fall; the caller takes it out of the field.
	 * @param Before The field with the section still in it.
	 * @param Texels Texels of the section.
	 * @param Kind Why it comes off.
	 * @param WorldDirection Travel of the shell or the hull; zero when unknown.
	 * @param RubbleShare How much of its own rubble it leaves (a breach leaves some already).
	 * @return False when no piece could be made; the wall's debris has to do then.
	 */
	bool StartSectionFall(const FWallHoleField& Before, TConstArrayView<int32> Texels, EWallFallKind Kind,
	                      const FVector& WorldDirection, float RubbleShare);
	TArray<UMaterialInterface*> MakePieceMaterials(const FWallHoleFieldChunk& Piece) const;
	// A wall of which only a stump is left dies: nobody can see what would still be standing there.
	void DieWhenWhollyFallen();
	// Ruins with slot holes sink whole; they only get the dust, sounds and rubble.
	void PlaySlotWallCollapse() const;
	/** @return Jittered points of wall still standing around a breach (debris starts), none inside the hull zone. */
	TArray<FVector2D> GetStandingBreachCandidates(const FWallHoleFieldBreach& Breach, float PieceSpacing,
	                                              const FBox2D& NoDebrisZone) const;
	void AddFieldCollapsePieces(int32 PieceBudget, float PieceArea, TArray<FWallDebrisPiece>& OutPieces) const;
	/** @return World front-face normal at U, flipped to point along WorldDirection; zero when the direction is unknown. */
	FVector GetFieldExitNormal(float U, const FVector& WorldDirection) const;
	void SwapToFieldMaterials();
	void SetFieldMaterialParameters(UMaterialInstanceDynamic* FieldMaterial) const;
	void SwapToDamagedMaterials();
	void RestoreIntactMaterials();
	void OnDestructibleOwnerDied();
	// Owners that keep their own death (mesh swaps, geometry collections): the hole materials come off first, so a
	// destroyed mesh swapped in never shows the masked hole material.
	void OnDestructibleOwnerDied_KeepOwnDeath();
	void OnBuildingOwnerDied();
	// Throws the pieces only when the vehicle died standing as a building; a sale broadcasts the same delegate.
	void OnNomadicOwnerDied();
	// True while a building expansion shows its construction, placement or packing look, or a nomadic vehicle is
	// anything but a finished building.
	bool GetIsOwnerInTransition() const;

	/**
	 * @brief Boxes to spread collapse pieces over for shapes without a grid: the mesh's simple collision elements,
	 * so an L-shaped wall or a tower on legs throws pieces where it has material, not across empty bounds.
	 * @param OutBoxes Receives the element boxes in mesh space; the mesh bounds when it has no simple collision.
	 * @param OutWeights Receives each box's share of the pieces (its side area).
	 */
	void GetCollapseSampleBoxes(TArray<FBox>& OutBoxes, TArray<float>& OutWeights) const;

	bool GetIsValidWallMesh() const;
	bool GetIsValidDebrisSystem() const;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_WallMesh;

	// Oldest first; repairs close the newest.
	UPROPERTY()
	TArray<FWallHole> M_Holes;

	// Bit per grid cell, CellsPerGridFloat per word; written from FirstGridPrimitiveDataIndex.
	uint32 M_CellWords[WallHoleMask::MaxGridFloats] = {};

	// Knock-out order of the cells, so repairs close the newest first.
	TArray<int32> M_CellOrder;

	// The mesh the bounds and grid were read from.
	TWeakObjectPtr<const UStaticMesh> M_CachedShapeMesh;

	FBox M_MeshBounds = FBox(ForceInit);
	int32 M_Columns = 1;
	int32 M_Rows = 1;

	// Field mode: the unrolled-wall mask, its texture and one dynamic material per slot that reads it.
	FWallHoleField M_Field;

	// Tank breaches cut into the field, oldest first.
	TArray<FWallHoleFieldBreach> M_Breaches;

	UPROPERTY()
	TObjectPtr<UTexture2D> M_FieldTexture;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> M_FieldMaterials;

	// Rough face area of each debris mesh (cm²), to scale a piece to the area it stands for.
	TArray<float> M_DebrisMeshAreas;

	float M_MaxOwnerHealth = 0.f;
	FVector M_LastShotDirection = FVector::ZeroVector;

	TSoftObjectPtr<UNiagaraSystem> M_DebrisSystem;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> M_LoadedDebrisSystem;

	FDelegateHandle M_OwnerDiedHandle;

	UPROPERTY()
	TWeakObjectPtr<UHealthComponent> M_OwnerHealth;

	FDelegateHandle M_OwnerHealedHandle;

	// Per slot, the material shown before the first hole swapped in the masked one; put back after a full repair.
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> M_IntactMaterials;

	bool bM_HasCollapsed = false;
	bool bM_KnowsMasonry = false;
	bool bM_HasFallenSections = false;
	bool bM_HasFallenOnDeath = false;

	// Set by a breach component that crumbles the wall in place on death: the field materials stay on.
	bool bM_KeepDamageOnOwnerDeath = false;

	// Environment walls have no max health field: their max is the highest health seen.
	bool bM_HasKnownMaxHealth = false;
	void NoteOwnerHealth(const float Health)
	{
		M_MaxOwnerHealth = bM_HasKnownMaxHealth ? M_MaxOwnerHealth : FMath::Max(M_MaxOwnerHealth, Health);
	}
};
