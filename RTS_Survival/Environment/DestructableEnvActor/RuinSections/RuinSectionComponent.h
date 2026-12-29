// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RuinFallMotion.h"
#include "RuinSectionModel.h"

#include "RuinSectionComponent.generated.h"

class ADestructableEnvActor;
class UBoxComponent;
class UMaterialInterface;
class URuinFallSettings;
class URuinFallSubsystem;
class URuinSectionSet;
class UStaticMesh;
class UStaticMeshComponent;
class UWallHoleDamageComponent;
struct FDamageEvent;
struct FRuinLook;
struct FRuinSectionRow;

/** A shell hole in house space, shared by every section it touches. */
struct FRuinHole
{
	FVector Centre = FVector::ZeroVector;
	float Radius = 0.f;

	/** @return Exactly what arrives at a guest: centre in whole centimetres, radius in steps of two. Rounding twice changes nothing. */
	FRuinHole GetRounded() const;
};

/** An actor or a component that hangs on one section and comes down with it (banner, awning, crows, smoke). */
struct FRuinHanger
{
	TWeakObjectPtr<AActor> Actor;
	TWeakObjectPtr<USceneComponent> Component;
	int32 Section = INDEX_NONE;
};

/**
 * @brief Lets a ruin come down section by section. An intact house stays the one mesh it is; when the first section
 * breaks, the house changes to one mesh per section, each with its own collision, holes and share of health.
 * The host decides, a guest replays. URuinFallSubsystem moves what falls.
 * @note Made at begin play by URuinFallSubsystem::AddSectionsTo, only on maps with a catalog; no Blueprint holds it.
 */
UCLASS()
class URuinSectionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URuinSectionComponent();

	// ---- Called by ADestructableEnvActor on the host
	/**
	 * @brief Puts a hit into the sections; may break some loose and may end in the death of the owner.
	 * @param RawDamage Damage before the owner's reduction; decides whether the hit is strong enough at all.
	 * @param Damage Damage after the reduction.
	 * @param DamageEvent The hit; a point event carries the impact.
	 * @param DamageCauser Projectile, bomb or ability actor; may be null.
	 */
	void HostTakeDamage(float RawDamage, float Damage, const FDamageEvent& DamageEvent, const AActor* DamageCauser);
	/** @brief Damage without a place: the weakest free wall takes it. @return Health taken. */
	float HostTakeDamageWithoutPlace(float Damage);
	/** @brief The owner dies as a whole: everything that still stands comes down. */
	void HostOnOwnerDying();
	/** @return False when nothing stands, so the owner's own points apply. The points suit the nearest turret that aims at this house. */
	bool GetAimPoints(TArray<FVector>& OutLocalPoints) const;
	/**
	 * @brief Points 2 m behind the biggest walls, as a shooter sees them.
	 * @param Shooter World place of the gun; null for the street side of each wall.
	 * @param OutLocalPoints Points in the owner's space, the biggest wall first.
	 */
	bool GetAimPointsFrom(const FVector* Shooter, TArray<FVector>& OutLocalPoints) const;
	/** @return True for a house that falls in sections: whoever shoots at it asks for its points again. */
	bool GetDoAimPointsChange() const { return bM_DoAimPointsFollow && GetIsUsable(); }
	/** @brief Tests compare with weapons that keep the points they once got. */
	void SetDoAimPointsFollow(const bool bFollow) { bM_DoAimPointsFollow = bFollow; }

	// ---- Growth
	float HostWearDown(const FVector& WorldPoint, float RadiusCm, float Damage);
	bool GetNextToWearDown(const FVector& WorldPoint, float RadiusCm, float& OutHealth, FVector& OutMiddle) const;

	// ---- State
	bool GetIsUsable() const { return M_Model.Num() > 0; }
	bool GetIsSplit() const { return bM_IsSplit; }
	const FRuinSectionModel& GetModel() const { return M_Model; }
	const FRuinSectionRow& GetRow(int32 Section) const;
	const URuinFallSettings* GetSettings() const { return Settings; }
	UStaticMeshComponent* GetHouseMesh() const { return M_HouseMesh; }
	UWallHoleDamageComponent* GetHoleComponent() const { return M_HoleComponent; }
	UStaticMeshComponent* GetSectionMesh(int32 Section) const;
	FBox GetWorldBounds(int32 Section) const;
	FTransform GetHouseTransform() const;
	void GetVisibleMeshes(TArray<UStaticMeshComponent*>& OutMeshes) const;
	int32 GetHoleCount() const { return M_Holes.Num(); }
	/** @return True when this section wears the purple coat (custom primitive data 5), also after it was torn off. */
	bool GetHasCoat(int32 Section) const;
	/** @brief Everything this house can show later: its sections and their chunks, whole and with holes. */
	void CollectLooks(TArray<FRuinLook>& OutLooks) const;

	// ---- Network
	void NetCopy_ApplyBreak(TConstArrayView<uint8> Bytes, bool bDelta, bool bEffects);
	/** @brief Guest: a break that had to wait for a frame with time (URuinFallSubsystem::PostponeBreak). */
	void NetApplyWaited(TConstArrayView<uint8> Bytes);
	/** @return True when this house looks as a dead one must: no wall stands, and what is left is neither hidden nor without collision. */
	bool GetFitsDeath() const;
	/** @return The whole state: standing mask, direction and way of every fall, holes. Empty while the house is whole. */
	TArray<uint8> NetPackState() const;
	/** @brief Tests read here what a host sends: the whole state and the change. */
	void SetReceiverForTest(TFunction<void(const TArray<uint8>&, const TArray<uint8>&)> Receiver) { M_TestReceiver = MoveTemp(Receiver); }
	/** @return The section a thing was hung on, also after the thing is gone; INDEX_NONE when it never was. */
	int32 GetHangerSectionForTest(const TWeakObjectPtr<AActor>& Thing) const
	{
		const FRuinHanger* const Found = M_Hangers.FindByPredicate([&Thing](const FRuinHanger& Hanger)
		{
			return Hanger.Actor.HasSameIndexAndSerialNumber(Thing);
		});
		return Found != nullptr ? Found->Section : INDEX_NONE;
	}

	// ---- Called by URuinFallSubsystem while a section falls
	void MoveSection(int32 Section, const FTransform& World) const;
	/** @brief The section is rubble now: its mesh, its hangers and its navigation blocks go. */
	void FinishSection(int32 Section, bool bSilent);
	/**
	 * @brief The section's pieces, dressed like the section; they belong to the caller.
	 * @param Places World transform of each piece, one per mesh.
	 */
	void MakeChunkMeshes(int32 Section, const TArray<UStaticMesh*>& Meshes, const TArray<FTransform>& Places,
	                     TArray<TObjectPtr<UStaticMeshComponent>>& OutMeshes) const;
	/**
	 * @brief Puts a new mesh into the world where it is to be seen first. Registered at the house and moved afterwards, the renderer
	 * takes the way from the house for the speed of the piece and smears it across the picture for one frame.
	 */
	static void RegisterAt(UStaticMeshComponent& Mesh, USceneComponent& Parent, const FTransform& World);
	/** @return True once, after the last wall landed: the old heap can go too. */
	bool TryTakeHeap(int32& OutSection);

	// Sections of this piece. Without it the component does nothing.
	UPROPERTY()
	TObjectPtr<URuinSectionSet> SectionSet;

	UPROPERTY()
	TObjectPtr<URuinFallSettings> Settings;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool GetIsValidOwner() const;
	bool GetIsValidHouseMesh() const;
	URuinFallSubsystem* GetFalls() const;
	void SyncOwnerHealth() const;
	void StopOldDeath() const;

	int32 FindSectionAt(const FVector& WorldPoint) const;
	void HostCutHole(const FVector& WorldPoint, int32 Section, float Damage, const FDamageEvent& DamageEvent,
	                 const AActor* DamageCauser);

	// ---- Falling
	/** @brief Breaks loose every wall without health. @param bWornDown Growth did it. */
	void HostBreakLoose(const FVector& Wanted, bool bWornDown);
	void HostCheckSupport();
	void HostStartFalls(const TArray<FRuinFall>& Falls);
	void HostDropRest();
	FRuinFall MakeFall(int32 Section, ERuinFallMode Mode, const FVector& Wanted, bool bWornDown) const;
	FRuinFall MakeUnsupportedFall(int32 Section, bool bWornDown) const;
	FVector GetWantedDirection(int32 Section, const FVector& WorldPoint, const FVector& Shot, bool bDirect) const;
	void StartFall(const FRuinFall& Fall, bool bEffects);
	void HostDieWhenEmpty();

	// ---- The change from one mesh to sections
	void Split(bool bSilent);
	UStaticMeshComponent* MakeSectionMesh(int32 Section);
	void CopyLook(UStaticMeshComponent& Mesh) const;
	/** @return What a slot of a section or chunk wears before its first hole; null is the mesh's own. */
	UMaterialInterface* GetWornMaterial(int32 Slot) const;
	/** @brief Shows the sections instead of the house once they can be drawn, at most a second later. */
	void ShowSectionsWhenReady();
	void FindHangers();
	void AddHanger(AActor* Actor, USceneComponent* Component);
	int32 FindNearestStanding(const FVector& WorldPoint) const;
	/** @brief The section whose wall is nearest: the boxes of neighbours overlap at their broken edges, so they cannot tell. */
	int32 FindHolder(const FVector& WorldPoint) const;
	void TakeHangersAlong(int32 Section) const;
	void EndHangers(int32 Section, bool bSilent) const;

	// ---- Holes after the change
	void AddHole(const FRuinHole& NewHole);
	/** @brief A hole goes with the last wall it touches, on the host at the same step as on a guest. */
	void ForgetHolesOfFallenWalls();
	void WriteHoles(int32 Section) const;
	bool GetTouches(const FRuinHole& Hole, int32 Section) const;
	void ThrowHoleDebris(const FVector& WorldPoint, float Radius, const FVector& Shot) const;

	// ---- Navigation
	void SplitNavigation();
	void AddNavBox(int32 Section, const FBox& LocalBox);
	void RemoveNavigation(int32 Section);

	// ---- Network
	void NetPublish(const TArray<uint8>& State, const TArray<uint8>& Delta);
	void NetPublishFalls(const TArray<FRuinFall>& Falls);
	void NetPublishHole(const FRuinHole& Hole);
	const FRuinFall* FindFall(int32 Section) const;
	bool GetIsOnStandingWall(const FRuinHole& Hole) const;
	void NetApplyFall(const FRuinFall& Fall, bool bEffects);
	void NetApplyDelta(TConstArrayView<uint8> Bytes, bool bEffects);
	void NetApplyNow(TConstArrayView<uint8> Bytes, bool bDelta, bool bEffects);
	void NetApplyState(TConstArrayView<uint8> Bytes);

	UPROPERTY()
	TObjectPtr<ADestructableEnvActor> M_Owner;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_HouseMesh;

	UPROPERTY()
	TObjectPtr<UWallHoleDamageComponent> M_HoleComponent;

	// One per section, null for sections that are gone.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> M_SectionMeshes;

	UPROPERTY()
	TArray<TObjectPtr<UBoxComponent>> M_NavBoxes;

	// Section of each entry in M_NavBoxes.
	TArray<int32> M_NavBoxSections;

	FRuinSectionModel M_Model;

	// How each fallen section fell, for a guest that joins later.
	TArray<FRuinFall> M_Falls;
	TArray<FRuinHole> M_Holes;
	TArray<FRuinHanger> M_Hangers;

	// Sections that are rubble already.
	TSet<int32> M_Landed;

	FVector M_LastWanted = FVector::ForwardVector;
	FTimerHandle M_SupportTimer;
	FTimerHandle M_ShowTimer;
	double M_SplitSeconds = 0.;
	uint16 M_NetVersion = 0;
	TFunction<void(const TArray<uint8>&, const TArray<uint8>&)> M_TestReceiver;

	// Lowest health share seen by the hole component, which only allows holes to grow with it.
	float M_HoleHealthShare = 1.f;
	/** Aim points of the last question: every weapon that aims at this house asks many times a second. */
	struct FRuinAim
	{
		TArray<FVector> Points;
		double Until = -1.;
		int32 Standing = INDEX_NONE;
	};
	mutable FRuinAim M_Aim;
	/** @brief At most once a second for a house that somebody aims at: looks for the nearest turret and makes the points for it. */
	void RefreshAim(const UWorld& World) const;

	bool bM_IsSplit = false;
	bool bM_DoAimPointsFollow = true;
	bool bM_IsNavigationSplit = false;
	bool bM_IsHeapTaken = false;
	bool bM_IsDying = false;
};
