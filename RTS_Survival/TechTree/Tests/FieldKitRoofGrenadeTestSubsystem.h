// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/B4HowitzerPit/Tests/B4HowitzerCaptureRig.h"
#include "FieldKitRoofGrenadeTestSubsystem.generated.h"

class AEmbeddedInfantryTurret;
class ASquadController;
class ASquadUnit;
class ATankMaster;
class UEmbeddedTurretMountComponent;
class UEnemyUnitAbilityAIComponent;

UENUM()
enum class EFieldKitRoofGrenadeTestPhase : uint8
{
	WaitingForStart,
	// The hosts are out; the kit is not researched yet, so no grenade gunner may show.
	BeforeResearch,
	// The kit is researched; every host must get exactly one grenade gunner on the expected mesh.
	WaitingForMounts,
	// An enemy vehicle 8 m and enemy infantry 15 m from each gunner, plus attack orders on the vehicle: no shot.
	NotEngagingOthers,
	// Enemy infantry 8 m from each gunner: he must fire at it and the ground must burn.
	EngagingInfantry,
	// Rifle-grenade kit: each host's volley card is ordered at the enemy vehicle or the far squad.
	VolleyCard,
	Finished
};

/** Where a host's grenade gunner must stand. */
UENUM()
enum class EFieldKitRoofGrenadeMount : uint8
{
	// A control vehicle outside the kit: no gunner.
	None,
	// On a mesh of the host's turret actor (Puma turret roof).
	Turret,
	// On a mesh of the host itself (234/3 rear deck).
	Hull
};

/** One vehicle of the roof grenade launcher kit test. */
USTRUCT()
struct FFieldKitRoofGrenadeHostUnderTest
{
	GENERATED_BODY()

	FString Label;
	FString ClassPath;
	EFieldKitRoofGrenadeMount ExpectedMount = EFieldKitRoofGrenadeMount::None;
	bool bSpawnedAfterResearch = false;

	UPROPERTY()
	TWeakObjectPtr<AActor> Vehicle;

	UPROPERTY()
	TWeakObjectPtr<AEmbeddedInfantryTurret> Gunner;

	UPROPERTY()
	TWeakObjectPtr<AActor> EnemyVehicle;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> FarSquad;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> NearSquad;

	// Rifle-grenade kit: a tall wall between the gunner and his near squad, which his lob must clear.
	UPROPERTY()
	TWeakObjectPtr<AActor> CoverWall;

	// Volley card phase: ordered at the enemy vehicle (true) or at the far squad (false), and the target's health then.
	bool bVolleyAtVehicle = false;
	float VolleyTargetStartHealth = -1.f;
	bool bVolleyOrdered = false;

	int32 LastMagazineCount = INDEX_NONE;
	// The gunner aimed at the near squad at the previous sample: a shot seen now was at him even if he has since died.
	bool bLastSampleTargetedNearSquad = false;
	// Highest aim pitch the gunner held while sampled (the rifle-grenade gunner raises his rifle to lob).
	float MaxAimPitch = -90.f;
	int32 ShotsBeforeInfantry = 0;
	int32 ShotsAtInfantry = 0;
	bool bTargetedVehicle = false;
	bool bTargetedFarSquad = false;
	bool bTargetedNearSquad = false;

	// Farthest the gunner's target ever was (2D, cm); must stay within the 10 m range.
	float MaxTargetDistance = 0.f;

	// Last target logged, so each new target is logged once with its distance.
	TWeakObjectPtr<const AActor> LastLoggedTarget;
	float NearSquadStartHealth = -1.f;
};

/**
 * @brief Map test for the Roof Grenade Launcher field kit, started with -FieldKitRoofGrenadeValidate on RTS_ToCopySmall:
 * spawns every Puma and Sd.Kfz. 234/3 variant plus an Sd.Kfz. 231 control, logs their runtime meshes, researches the
 * kit through the player tech manager and checks each gets exactly one grenade gunner on its turret (Puma) or hull
 * (234/3), holding the launcher, with 10 m range. Then, with the hosts' own guns off: an enemy vehicle 8 m and infantry
 * 15 m away (plus attack orders on the vehicle) draw no shot, and infantry 8 m away is fired at and set burning.
 * -FKCapture=<folder> saves pictures of every host. Logs RTS_ROOFGRENADE_TEST; not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UFieldKitRoofGrenadeTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EFieldKitRoofGrenadeTestPhase M_Phase = EFieldKitRoofGrenadeTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	int32 M_FailedCheckCount = 0;
	int32 M_PassedCheckCount = 0;
	int32 M_BaselineGroundFires = 0;
	// Seconds into EngagingInfantry at which every gunner had fired; -1 until then.
	float M_AllFiredSeconds = -1.f;

	// Where each soldier of the 8 m squads stood when first seen; they are kept there.
	TMap<TWeakObjectPtr<ASquadUnit>, FVector> M_PinnedSoldierLocations;

	// Most ground fires seen while engaging; a 4 s fire can be out again before the phase ends.
	int32 M_MaxGroundFiresWhileEngaging = 0;

	// Wall-clock start of the wait for the controller's tech map (game time runs faster under -benchmark).
	double M_TechMapWaitStartRealSeconds = -1.0;
	FVector M_Anchor = FVector::ZeroVector;
	bool bM_ResearchedThroughTechManager = false;

	UPROPERTY()
	TArray<FFieldKitRoofGrenadeHostUnderTest> M_Hosts;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_EnemyKitVehicle;

	UPROPERTY()
	TObjectPtr<UEnemyUnitAbilityAIComponent> M_EnemyAbilityAI;

	bool bM_EnemyAIVolleyOrdered = false;
	// -FKCapture: each volley host is pictured once while his grenades fly.
	bool bM_VolleyCaptured = false;
	void CaptureVolley(const FFieldKitRoofGrenadeHostUnderTest& Host);

	FB4HowitzerCaptureRig M_CaptureRig;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	void EnterPhase(EFieldKitRoofGrenadeTestPhase NewPhase);
	void Finish();

	void TickWaitingForStart();
	void TickBeforeResearch();
	void TickWaitingForMounts();
	void TickNotEngagingOthers();
	void TickEngagingInfantry();

	void InitHostList();
	bool SpawnHost(FFieldKitRoofGrenadeHostUnderTest& Host, const int32 SlotIndex);
	void ResearchKit();
	/** @return True once the controller maps the kit, or after the real-time timeout (the check then fails). */
	bool GetIsTechMapReadyOrTimedOut();
	void CheckHostBeforeResearch(const FFieldKitRoofGrenadeHostUnderTest& Host);
	void CheckHostAfterResearch(FFieldKitRoofGrenadeHostUnderTest& Host);
	void CheckGunnerMountMesh(const FFieldKitRoofGrenadeHostUnderTest& Host);
	void CheckGunnerSandbags(const FFieldKitRoofGrenadeHostUnderTest& Host, const UMeshComponent* MountMesh);
	void CheckGunnerHoldsLauncher(const FFieldKitRoofGrenadeHostUnderTest& Host);
	void CheckGunnerWeapon(const FFieldKitRoofGrenadeHostUnderTest& Host);
	void CheckGunnerIsClean(const FFieldKitRoofGrenadeHostUnderTest& Host);
	void CheckRepeatedMountRequestAddsNothing(const FFieldKitRoofGrenadeHostUnderTest& Host);

	void StartNotEngagingOthers();
	void PlaceOthersAroundGunner(FFieldKitRoofGrenadeHostUnderTest& Host);
	void StartEngagingInfantry();
	void SpawnCoverWall(FFieldKitRoofGrenadeHostUnderTest& Host);
	void FinishEngagingInfantry();
	void CheckLobsClearedWalls();

	void StartVolleyCard();
	// An enemy-owned copy of the first host gets the kit; the enemy ability AI must fire its card at that host.
	void SpawnEnemyKitVehicle();
	void TryEnemyAIVolley();
	void OrderVolley(FFieldKitRoofGrenadeHostUnderTest& Host, const int32 HostIndex);
	void TickVolleyCard();
	void FinishVolleyCard();
	static bool GetHasVolleyCard(AActor* Vehicle, int32& OutCooldownRemaining);
	float GetVehicleHealth(const AActor* Vehicle) const;
	/**
	 * @brief Counts grenades fired (magazine drops) and records what the gunner targets.
	 * @param Host The host whose gunner is sampled.
	 * @param InOutShots Shot counter of the current phase.
	 * @param bOnlyShotsAtNearSquad Count only shots while the target is the host's own 8 m squad.
	 */
	void SampleGunner(FFieldKitRoofGrenadeHostUnderTest& Host, int32& InOutShots, const bool bOnlyShotsAtNearSquad);

	void LogNewTarget(FFieldKitRoofGrenadeHostUnderTest& Host, const AActor* Target);
	void SilenceHostWeapons() const;
	static void SilenceTankWeapons(const ATankMaster* Tank);
	// The enemy squads walk toward the hosts; keeps the 15 m squads at 15 m from every gunner so they test the range.
	void HoldFarSquadsAway() const;
	void HoldSquadAway(ASquadController* Squad, const TArray<FVector>& GunnerLocations) const;
	void HoldSoldierAwayFrom(ASquadUnit* Soldier, const FVector& GunnerLocation) const;
	void PinNearSquads();
	void PinSoldier(ASquadUnit* Soldier);
	// Rifle-grenade kit: stands the near squad in a line across the gunner's path, beyond the cover wall.
	void LineUpSoldierBehindWall(const FFieldKitRoofGrenadeHostUnderTest& Host, ASquadUnit* Soldier,
	                             int32 SoldierIndex, int32 SoldierCount);
	void KeepHostsAlive() const;
	void MatchEnemySoldiersToSquadOwner() const;
	void LogHostMeshes(const FFieldKitRoofGrenadeHostUnderTest& Host) const;
	void CaptureHost(const FFieldKitRoofGrenadeHostUnderTest& Host);

	TArray<AEmbeddedInfantryTurret*> GetMountedRoofGunners(const AActor* Vehicle) const;
	TArray<UEmbeddedTurretMountComponent*> GetKitMounts(const AActor* Vehicle) const;
	bool GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const;
	FVector GetGroundNear(const FVector& Location) const;
	AActor* SpawnUnitForPlayer(const FString& ClassPath, const FTransform& Transform, uint8 OwningPlayer) const;
	ASquadController* SpawnEnemySquad(const FVector& GroundLocation) const;
	float GetSquadHealth(ASquadController* Squad) const;
	bool GetIsSoldierOfSquad(const AActor* Actor, ASquadController* Squad) const;
	int32 GetActiveGroundFireCount() const;
};
