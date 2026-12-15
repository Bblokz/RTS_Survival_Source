// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FieldKitZeissTestSubsystem.generated.h"

class ABuildingExpansion;
class AInfantryWeaponMaster;
class ASquadController;
enum class ESquadSubtype : uint8;

UENUM()
enum class EFieldKitZeissTestPhase : uint8
{
	WaitingForStart,
	WaitingForSquads,
	WaitingForTierTwo,
	WaitingForTechMap,
	AfterResearch,
	Finished
};

/** One squad of the test: who owns it and whether it was trained after the research. */
USTRUCT()
struct FFieldKitZeissSquadUnderTest
{
	GENERATED_BODY()

	FString Label;
	int32 Player = 1;
	bool bSpawnedAfterResearch = false;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> Squad;
};

/** What the after-research pass saw on the kit weapons. */
struct FFieldKitZeissWeaponTally
{
	int32 KitWeaponsWithOptic = 0;
	int32 Stg44WithOptic = 0;
	int32 Fg42WithOptic = 0;
};

/**
 * @brief -FieldKitZeissValidate on RTS_ToCopySmall: the Sniper Loft research must wait for the Communication Center
 * (tier 2); after Tech_FieldKit_ZeissOptics every StG 44 of the player and an FG 42 handed to a player soldier show the
 * _Zeiss mesh with the beam slot and default sockets, a squad trained later too; enemy and other weapons keep theirs.
 * Logs RTS_FIELDKIT_ZEISS; not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UFieldKitZeissTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EFieldKitZeissTestPhase M_Phase = EFieldKitZeissTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	int32 M_FailedCheckCount = 0;
	int32 M_PassedCheckCount = 0;
	FVector M_Anchor = FVector::ZeroVector;
	bool bM_RequestedLateSquad = false;
	double M_TechMapWaitStartRealSeconds = -1.0;

	UPROPERTY()
	TArray<FFieldKitZeissSquadUnderTest> M_Squads;

	UPROPERTY()
	TWeakObjectPtr<ABuildingExpansion> M_SniperLoft;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_TierTwoBuilding;

	// Only the Hazmat Vultures carry the FG 42: the test hands one to a player soldier to check its Blueprint and mesh.
	UPROPERTY()
	TWeakObjectPtr<AInfantryWeaponMaster> M_StandaloneFg42;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	void EnterPhase(EFieldKitZeissTestPhase NewPhase);
	void Finish();

	void TickWaitingForStart();
	void TickWaitingForSquads();
	void TickWaitingForTierTwo();
	void TickWaitingForTechMap();
	void TickAfterResearch();

	void RequestSquad(const FString& Label, ESquadSubtype Subtype, int32 Player, bool bSpawnedAfterResearch,
	                  const FVector& Location);
	void SpawnSniperLoft();
	void CheckResearchLockedWithoutTierTwo();
	void SpawnTierTwoBuilding();
	void ResearchKit();
	void SpawnStandaloneFg42();
	void CheckSquadWeapons(const FFieldKitZeissSquadUnderTest& Entry, bool bAfterResearch,
	                       FFieldKitZeissWeaponTally& InOutTally);
	void CheckOneWeapon(const FFieldKitZeissSquadUnderTest& Entry, const AInfantryWeaponMaster* Weapon,
	                    bool bAfterResearch, FFieldKitZeissWeaponTally& InOutTally);
	bool GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const;
};
