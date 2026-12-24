// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "TeamWeaponTeamColorTestSubsystem.generated.h"

class ACPPController;
class ACPPTurretsMaster;
class ASquadController;
class ASquadUnit;
class ATeamWeapon;
class ATeamWeaponController;

enum class ETWTeamColorTestStep : uint8
{
	WaitingForWeapon,
	Done
};

/** One German team weapon squad the test spawns for the player and follows. */
struct FTWTeamColorTestSubject
{
	FString Name;
	FString ClassPath;
	FVector SpawnLocation = FVector::ZeroVector;
	TWeakObjectPtr<ATeamWeaponController> Controller;
	ETWTeamColorTestStep Step = ETWTeamColorTestStep::WaitingForWeapon;
};

/** A building expansion with a gun (the Pak 38 emplacement) the test spawns for one player; its turret is checked. */
struct FTWTeamColorBxpTestSubject
{
	FString Name;
	uint8 OwningPlayer = 0;
	TWeakObjectPtr<AActor> Expansion;
	ETWTeamColorTestStep Step = ETWTeamColorTestStep::WaitingForWeapon;
};

/** An infantry squad the test spawns for one player; its soldiers' bodies are checked once all of them stand. */
struct FTWTeamColorSoldierTestSubject
{
	FString Name;
	uint8 OwningPlayer = 0;
	TWeakObjectPtr<ASquadController> Squad;
	ETWTeamColorTestStep Step = ETWTeamColorTestStep::WaitingForWeapon;
};

/**
 * @brief Headless check that team weapons carry the player's team colour (-TeamWeaponTeamColorTest -TWTCAt=X,Y):
 * spawns German team weapon squads for the player with a colour picked, reads custom primitive data 4-7 on the gun,
 * gives the gun to another player (colour must clear) and back (colour must return). Also spawns the Pak 38 building
 * expansion for the player and for an AI player and checks its turret the same way, and a Soviet aircraft (Yak-3) for
 * both: coloured for the player, uncoloured for the AI, and infantry squads (armbands and helmet stripes). Logs RTS_TWTC lines and exits.
 * Run with Tools/TeamColor/run_team_weapon_team_color_test.sh. See Docs/Rendering/TeamColorShaders.md.
 */
UCLASS()
class UTeamWeaponTeamColorTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

private:
	bool TryStartGame();
	void KeepGameRunning() const;
	bool TryGetTestCentre(FVector& OutCentre) const;
	void SpawnSubjects(const FVector& Centre);
	bool SpawnSubject(FTWTeamColorTestSubject& Subject) const;
	void TickSubject(FTWTeamColorTestSubject& Subject);
	void SpawnBxpSubjects(const FVector& Centre);
	void TickBxpSubject(FTWTeamColorBxpTestSubject& Subject);

	/**
	 * @brief Aircraft get their colour in AAircraftMaster::BeginPlay: spawns one for the player and one for an AI
	 * player (owner set before BeginPlay) and checks the colour right away.
	 * @param Centre Where the two aircraft are spawned, side by side.
	 */
	void CheckAircraftSubjects(const FVector& Centre);

	/**
	 * @brief Soviet walls opt into team colour (bShowPlayerTeamColor): spawns one for the player and one for an AI
	 * player and checks the colour at once, then through an owner switch on the player's wall.
	 * @param Centre Where the two walls are spawned, side by side.
	 */
	void CheckSovietWallSubjects(const FVector& Centre);

	/**
	 * @brief The wall must carry the colour only while the player owns it.
	 * @param Name Subject name for the log.
	 * @param Wall The spawned wall expansion.
	 * @param bIsPlayerWall Whether it was spawned for the player.
	 */
	void CheckSovietWallFollowsOwner(const FString& Name, AActor& Wall, bool bIsPlayerWall);

	/**
	 * @brief A gun on a building expansion has no unit to colour it; checks its turret follows the expansion's owner.
	 * @param Subject The expansion, spawned for its player.
	 * @param Turrets Its turrets, weapons set up.
	 */
	void CheckBxpTeamColorFollowsOwner(const FTWTeamColorBxpTestSubject& Subject,
	                                   const TArray<ACPPTurretsMaster*>& Turrets);

	/**
	 * @brief Soldiers get their colour in ASquadUnit::BeginPlay or when the squad hands them its owner: spawns squads
	 * for the player and for an AI player.
	 * @param Centre Where the first squad stands.
	 */
	void SpawnSoldierSubjects(const FVector& Centre);
	void TickSoldierSubject(FTWTeamColorSoldierTestSubject& Subject);

	/**
	 * @brief Only the body may carry the colour: some equipment uses tank camo, which would be repainted.
	 * @param Soldiers Soldiers of one squad or gun crew.
	 * @param Expected Colour their bodies must hold; transparent for none.
	 * @param Subject Squad name for the log.
	 * @param Description What this moment proves.
	 */
	void CheckSoldiersHaveColor(const TArray<ASquadUnit*>& Soldiers, const FLinearColor& Expected,
	                            const FString& Subject, const TCHAR* Description);

	/** @return Whether primitive data 4-7 of the mesh holds this colour; never written counts as transparent. */
	static bool GetHasColor(const UMeshComponent& Mesh, const FLinearColor& Expected);

	/** @return How many mesh components of the turrets hold the expected colour; OutMeshCount gets all of them. */
	int32 CountTurretMeshesWithColor(const TArray<ACPPTurretsMaster*>& Turrets, const FLinearColor& Expected,
	                                 int32& OutMeshCount) const;

	/**
	 * @brief The owner switch is what a captured or re-crewed gun goes through; checks the colour follows it.
	 * @param Subject The squad whose gun is checked.
	 * @param Weapon Its gun, already spawned and crewed.
	 */
	void CheckTeamColorFollowsOwner(const FTWTeamColorTestSubject& Subject, ATeamWeapon& Weapon);

	/** @return How many of the gun's mesh components hold the expected colour in primitive data 4-7. */
	int32 CountMeshesWithColor(const AActor& Weapon, const FLinearColor& Expected, int32& OutMeshCount) const;

	void Check(bool bCondition, const FString& Subject, const TCHAR* Description, const FString& Details);
	void Finish(const TCHAR* Reason);
	float GetGameSeconds() const;

	TArray<FTWTeamColorTestSubject> M_Subjects;
	TArray<FTWTeamColorBxpTestSubject> M_BxpSubjects;
	TArray<FTWTeamColorSoldierTestSubject> M_SoldierSubjects;

	UPROPERTY()
	TWeakObjectPtr<ACPPController> M_PlayerController;

	FLinearColor M_TeamColor = FLinearColor::Transparent;
	double M_StartRealSeconds = 0.0;
	float M_SpawnGameSeconds = 0.f;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	bool bM_IsActive = false;
	bool bM_HasStartedGame = false;
	bool bM_IsFinished = false;
};
