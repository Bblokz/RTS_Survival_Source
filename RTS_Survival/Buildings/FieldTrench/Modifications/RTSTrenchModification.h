// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/TrenchModificationTypes.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Weapons/Turret/TurretOwner/TurretOwner.h"

#include "RTSTrenchModification.generated.h"

struct FRTSNetRuntimeActorState;
struct FRTSNetRuntimeActorApplyContext;
class ACPPTurretsMaster;
class ARTSFieldTrench;
class ASquadUnit;
class UAnimInstance;
class UAnimMontage;
class UAnimSequenceBase;
class UChildActorComponent;
class UFowComp;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * @brief Where a trench position stands on a piece of trench: the cover socket its soldier holds, and the spot on
 * the trench floor, on the centreline beside that socket, where its post stands and its gun turns.
 */
struct FTrenchModificationSlot
{
	FName OperatorSocketName;
	// World location of the cover socket: where the soldier holds, on the trench floor.
	FVector OperatorSocketLocation = FVector::ZeroVector;
	FVector PivotLocation = FVector::ZeroVector;
	// The way the gun looks until it has a target: from the soldier's socket across the post, so he stands behind it.
	float FacingYaw = 0.0f;
};

/**
 * @brief What the soldier at a trench position plays: the loop he holds while he works it, and a shot or a reload
 * on top. The clips are plain sequences (the gun pits' crew clips); each is played as a montage made on the spot in
 * the soldier's full body slot, so they need no montage assets of their own.
 */
USTRUCT()
struct FTrenchOperatorAnimationState
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UAnimSequenceBase> IdleLoop;

	UPROPERTY()
	TObjectPtr<UAnimSequenceBase> Fire;

	UPROPERTY()
	TObjectPtr<UAnimSequenceBase> Reload;

	// The montages now playing on the operator's mesh; they belong to his anim instance.
	UPROPERTY()
	TObjectPtr<UAnimMontage> PlayingLoop;

	UPROPERTY()
	TObjectPtr<UAnimMontage> PlayingAction;
};

/**
 * @brief A fitting set onto one built piece of a runtime field trench (ARTSFieldTrench::AddModification): an MG 42,
 * Panzerschreck, mortar or DShK on its post, or an unarmed observation scope. The gun is an existing pit turret
 * Blueprint spawned as a child actor with its animated crew hidden; the soldier who holds the cover socket behind it
 * is its crew: while he is there the gun searches and fires, he stands up to it when it has a target and walks
 * around the post with it, so it covers every direction whichever way it was set.
 * Belongs to its trench piece: it goes when the piece is removed or sold, and it cannot be damaged on its own.
 * Also shown, as a ghost, by the placement that lets the player pick the piece (UTrenchModificationPlacementComponent).
 */
UCLASS()
class ARTSTrenchModification : public AActor, public ITurretOwner
{
	GENERATED_BODY()

public:
	ARTSTrenchModification();

	/** @brief Identify the piece that owns the selection and sale preview.
	 * @param ParentId Runtime address of its trench.
	 * @param State Receives the post type, owner and link.
	 */
	void NetCopy_ReadPosition(uint32 ParentId, FRTSNetRuntimeActorState& State) const;
	/** @brief Build only the presentation, including the gun used by weapon replay.
	 * @param Context Resolves a trench that may still be loading.
	 * @param State Authoritative owner, type and piece.
	 * @return True when the position and its link are ready.
	 */
	bool NetCopy_ShowPosition(const FRTSNetRuntimeActorApplyContext& Context, const FRTSNetRuntimeActorState& State);
	void NetCopy_Unlink();
	bool NetCopy_GetIsOperatorActive() const { return bM_OperatorActive; }
	/**
	 * @brief Client: put a soldier at the gun he works on the host, or take him off it.
	 * @param Soldier The soldier; the host has already placed him behind his gun.
	 * @param bOnGun Whether he works it.
	 * @return Whether he stands at a gun now; false while the gun has not arrived here yet.
	 */
	static bool NetCopy_ShowOperator(ASquadUnit& Soldier, bool bOnGun);

	/**
	 * @brief Builds the position: its post and, for an armed type, its gun. Call once, right after spawning.
	 * @param Type A trench position type, see TrenchModifications::FindDefinition.
	 * @param OwningPlayer Whose gun it is; the player of the trench.
	 * @param Slot Where on the trench it stands.
	 * @param bIsPreview A ghost for the placement: never manned, its gun never fires.
	 */
	void InitTrenchModification(
		const EBuildingExpansionType Type,
		const int32 OwningPlayer,
		const FTrenchModificationSlot& Slot,
		const bool bIsPreview);

	/** @brief Moves the ghost onto another slot. */
	void MoveToSlot(const FTrenchModificationSlot& Slot);

	/** @brief Colours the ghost as a position that can be set here or one that cannot. */
	void SetPreviewIsValid(const bool bIsValid);

	/** @brief The trench whose piece the position stands on; its gun shoots through that trench's walls. */
	void SetTrench(ARTSFieldTrench* Trench);

	/** @brief A soldier was placed on a cover socket of the trench; he becomes the crew when it is this one's. */
	void OnSoldierTookCoverSocket(ASquadUnit* SquadUnit);
	/** Try the current occupants before installing the post changes the available sockets. */
	void CrewFromOccupiedPiece();

	/** @brief Lets the crew go and silences the gun; called before the position is removed. */
	void ReleaseOperator();

	/**
	 * @brief The crew's squad was ordered to attack this ground. The gun takes the order when it reaches the spot, so
	 * the soldier stays at the gun instead of walking off with his own weapon.
	 * @param GroundLocation Where to fire.
	 * @return False without a gun or when it cannot reach the spot; the soldier then uses his own weapon.
	 */
	bool TryTakeAttackGroundOrder(const FVector& GroundLocation);
	/** @brief The squad's attack ground order ended: the gun picks its own targets again. */
	void ClearAttackGroundOrder();
	bool GetHasAttackGroundOrder() const { return bM_HasAttackGroundOrder; }
	/** @return Whether the gun can fire at this spot from where it stands: in range and inside its arc. */
	bool GetCanGunReachLocation(const FVector& Location) const;

	void SetPaidCost(const TMap<ERTSResourceType, int32>& PaidCost) { M_PaidCost = PaidCost; }
	/** @return What the player paid to set the position; empty for one set for free (AI, script). */
	const TMap<ERTSResourceType, int32>& GetPaidCost() const { return M_PaidCost; }

	EBuildingExpansionType GetModificationType() const { return M_Type; }
	const FTrenchModificationSlot& GetSlot() const { return M_Slot; }
	int32 GetOwningPlayerOfPosition() const { return M_OwningPlayer; }
	ASquadUnit* GetOperator() const { return M_Operator.Get(); }
	bool GetIsManned() const { return M_Operator.IsValid(); }
	class UTexture2D* GetOperatorIcon() const { return M_OperatorIcon; }
	bool GetIsPreview() const { return bM_IsPreview; }
	/** @return The gun; null for an unarmed position and until the gun is spawned. */
	ACPPTurretsMaster* GetGun() const;
	/** @return The way the gun points in the world, in degrees; the slot's facing without a gun. */
	float GetGunWorldYaw() const;
	/** @return Whether the position gives its player sight right now (a manned observation post). */
	bool GetIsGivingVision() const { return bM_IsGivingVision; }

#if RTS_WITH_MAP_TESTS
	/** @return Whether the soldier at the position plays its loop, its shot or its reload. */
	bool MapTest_IsOperatorPosePlaying() const;
	/** @return Whether the soldier plays the shot or the reload right now. */
	bool MapTest_IsOperatorActionPlaying() const;
	int32 MapTest_GetOperatorFireAnimationCount() const { return M_MapTestOperatorFireAnimations; }
	int32 MapTest_GetOperatorReloadAnimationCount() const { return M_MapTestOperatorReloadAnimations; }
	/** @return How long the gun's last reload takes, acted out or not; zero before its first. */
	float MapTest_GetLastReloadSeconds() const { return M_MapTestLastReloadSeconds; }
	/** @return How many shots the gun has fired since the position was set. */
	/**
	 * @brief Where the gun's barrel points as drawn: from the gun mesh's origin to its muzzle socket.
	 * @param OutYaw World yaw in degrees.
	 * @return False without a gun mesh that has a muzzle socket.
	 */
	bool MapTest_GetDrawnBarrelWorldYaw(float& OutYaw) const;
	/** @return How far the soldier stands from his place at the gun as it is turned now, in cm; far without one. */
	float MapTest_GetOperatorOffPlaceCm() const;
	int32 MapTest_GetShotsFired() const { return M_MapTestShotsFired; }
	/** @return How many of those shots left the gun while nobody worked it; any is a fault. */
	int32 MapTest_GetUnmannedShotsFired() const { return M_MapTestUnmannedShotsFired; }
#endif

protected:
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ITurretOwner
	virtual int GetOwningPlayer() override { return M_OwningPlayer; }
	virtual void OnTurretOutOfRange(const FVector TargetLocation, ACPPTurretsMaster* CallingTurret) override;
	virtual void OnTurretInRange(ACPPTurretsMaster* CallingTurret) override;
	virtual void OnMountedWeaponTargetDestroyed(
		ACPPTurretsMaster* CallingTurret,
		UHullWeaponComponent* CallingHullWeapon,
		AActor* DestroyedActor,
		const bool bWasDestroyedByOwnWeapons) override;
	virtual void OnFireWeapon(ACPPTurretsMaster* CallingTurret) override;
	virtual void OnTurretWeaponReloadStart(
		ACPPTurretsMaster* CallingTurret,
		const int32 WeaponIndex,
		const float ReloadTime) override;
	virtual void OnProjectileHit(const bool bBounced) override;
	virtual FRotator GetOwnerRotation() const override { return GetActorRotation(); }
	// The gun only searches and fires while a soldier works it.
	virtual bool GetCanMountedWeaponsEngage() const override;

	// What the gun stands on: post, step, mortar bed or the scissor scope.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Trench Position")
	TObjectPtr<UStaticMeshComponent> PillarMesh;

private:
	UPROPERTY()
	TObjectPtr<UChildActorComponent> M_GunChildActor;

	// Only on an observation post: joins the fog of war while a soldier of the human mans the post.
	UPROPERTY()
	TObjectPtr<UFowComp> M_VisionComponent;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_PreviewMaterial;

	UPROPERTY()
	TMap<ERTSResourceType, int32> M_PaidCost;

	UPROPERTY()
	TObjectPtr<class UTexture2D> M_OperatorIcon;
	UPROPERTY()
	FTrenchOperatorAnimationState M_OperatorAnimations;

	/** @brief Keeps the working soldier in his loop between shots and reloads; a ducked one plays none of them. */
	void UpdateOperatorPose(ASquadUnit& Soldier, const bool bActive);
	/**
	 * @brief Plays a shot or a reload once on the working soldier, over his loop.
	 * @param Sequence The clip; null plays nothing.
	 * @param PlayRate How fast, so a reload ends when the gun is loaded.
	 * @return Whether it started.
	 */
	bool PlayOperatorAction(UAnimSequenceBase* Sequence, const float PlayRate);
	/** @return Whether a shot or reload still has more to show than the blend back into the loop takes. */
	bool GetIsOperatorActionPlaying(const UAnimInstance& Anim) const;
	void StopOperatorAnimations(UAnimInstance& Anim);
	void LoadOperatorAnimations(const FTrenchModificationDefinition& Definition);
	UAnimInstance* GetOperatorAnimInstance() const;
	void NetCopy_StartOperator(ASquadUnit& Soldier);
	void NetCopy_EndOperator();
	void NetCopy_KeepOperatorPose();
	FTimerHandle M_NetOperatorTimer;

	TWeakObjectPtr<class ASquadController> M_LastOperatorSquad;
	bool bM_OperatorActive = false;
	TWeakObjectPtr<ASquadUnit> M_Operator;
	TWeakObjectPtr<ARTSFieldTrench> M_Trench;

	FTrenchModificationSlot M_Slot;
	EBuildingExpansionType M_Type = EBuildingExpansionType::BXT_Invalid;
	int32 M_OwningPlayer = INDEX_NONE;
	float M_TimeUntilOperatorSearch = 0.0f;
	// An unmanned gun calls a soldier of its trench over now and then.
	float M_TimeUntilCrewCall = 0.0f;
	// Where around the post the soldier stands, as the yaw he looks along; follows the gun's yaw at walking pace.
	float M_OperatorYaw = 0.0f;
	// Where the operator stands now in the gun's frame: behind its pivot, left of its barrel's line, above the trench
	// floor. It moves from where he took the gun to the place of the position's definition.
	FVector M_OperatorPlace = FVector::ZeroVector;
	bool bM_IsPreview = false;
	bool bM_OperatorFollowsGun = false;
	bool bM_IsGivingVision = false;
	bool bM_GunCrewHidden = false;
	// A ground spot the crew's squad ordered attacked. Kept here and given to the gun again each time it wakes up,
	// because a gun that goes silent (its soldier ducks) and wakes again is set back to picking its own targets.
	FVector M_OrderedGroundLocation = FVector::ZeroVector;
	bool bM_HasAttackGroundOrder = false;

#if RTS_WITH_MAP_TESTS
	int32 M_MapTestShotsFired = 0;
	int32 M_MapTestUnmannedShotsFired = 0;
	int32 M_MapTestOperatorFireAnimations = 0;
	int32 M_MapTestOperatorReloadAnimations = 0;
	float M_MapTestLastReloadSeconds = 0.0f;
#endif

	const FTrenchModificationDefinition* GetDefinition() const;
	bool GetIsValidPillarMesh() const;
	void InitPillar(const FTrenchModificationDefinition& Definition);
	void InitGun(const FTrenchModificationDefinition& Definition);
	void InitVision(const FTrenchModificationDefinition& Definition);
	void PlaceOnSlot();
	/** @brief Hides the animated crew the pit turret brings: the soldier in the trench is the crew here. */
	void HideGunCrew();
	void ApplyPreviewMaterial();
	void ApplyPreviewMaterialToActor(const AActor& Actor) const;

	bool GetCanBeOperatedBy(const ASquadUnit& SquadUnit) const;
	void TakeOperator(ASquadUnit& SquadUnit);
	/** @brief Looks, a few times a second, for a soldier who already holds the operator socket. */
	void TickSearchForOperator(const float DeltaSeconds);
	ASquadUnit* FindSoldierOnOperatorSocket();
	/** Try same-piece crew first. AI can dispatch idle infantry if the piece has no eligible occupant. */
	void TickCallForCrew(const float DeltaSeconds);
	void RequestOperatorForPiece();
	void CallIdleInfantry(int64 PointId);
	void TickMannedGun(ASquadUnit& Operator, const float DeltaSeconds);
	/** @brief Sets the woken gun on the squad's ordered ground, or on picking its own targets without an order. */
	void StartGunEngagement(ACPPTurretsMaster& Gun) const;
	/** @brief Keeps the soldier behind the gun, standing or ducked: on the circle around the post, looking along the barrel. */
	void MoveOperatorWithGun(ASquadUnit& Operator, const float DeltaSeconds);
	/**
	 * @brief Where the soldier's feet stand for a place in the gun's frame, so the gun and its tests agree on it.
	 * @param Place Behind the pivot, left of the barrel's line, above the trench floor.
	 * @param Yaw The way the gun points, in world degrees.
	 */
	FVector GetOperatorFeetLocation(const FVector& Place, const float Yaw) const;
	void StopMovingOperator(ASquadUnit& Operator);
	void SetIsGivingVision(const bool bGiveVision);
};
