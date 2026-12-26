// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "Subsystems/WorldSubsystem.h"
#include "WorldBuilderAirPatrols.h"
#include "WorldBuilderCoopIntro.h"
#include "WorldBuilderFilms.h"
#include "WorldBuilderMatchFilm.h"
#include "WorldBuilderPlayerScreen.h"
#include "WorldBuilderTriggerEffects.h"
#include "WorldBuilderShownTimer.h"

#include "WorldBuilderMissionSubsystem.generated.h"

class AEnemyAirDrop;
class AEnemyWaveSpawner;
class AMissionManager;
class ARTSAsyncSpawner;
class ASquadController;
class FWorldBuilderTriggerLog;
class FWorldBuilderTriggerRunner;
class FWorldBuilderTriggerWorld;
class UWorldBuilderFilmPlayer;
class UWorldBuilderKeepHQMission;
class UWorldBuilderCatalog;
class UWorldBuilderObjectiveMission;
class UWorldBuilderOwnedUnits;
class UWorldBuilderTerrain;

/**
 * @brief Runs a custom mission map: puts the enemy forces of the map on the field, judges the objectives, and ends the
 * match when they are done, one is lost, or the player's headquarters falls. UWorldBuilderPlaySubsystem starts it on
 * mission maps.
 */
UCLASS()
class UWorldBuilderMissionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/**
	 * @brief Adds the enemy and the objectives; call before any actor begins play.
	 * @param Document The mission map.
	 * @param Terrain Its ground, already applied to the level.
	 */
	void StartMission(const TSharedRef<FWorldBuilderDocument>& Document, UWorldBuilderTerrain& Terrain);

	/**
	 * @brief The same for a co-op match, on the host and after both players arrived. The enemy stands at the third start
	 * and UWorldBuilderCoopDirector decides who wins, so no missions are added.
	 */
	void StartCoopMission(const TSharedRef<FWorldBuilderDocument>& Document, UWorldBuilderTerrain& Terrain);

	bool GetIsMissionRunning() const { return M_Document.IsValid(); }
	/** @return FWorldBuilderObjectiveProgress::Left of each objective, in the order of the map; empty until they start. */
	TArray<int32> GetObjectivesLeft() const;
	/** @return Whether every force that stands on the map from the start has arrived and the objectives watch them. */
	bool GetHasStartedObjectives() const { return bM_HasStartedObjectives; }
	int32 GetCompletedObjectives() const;
	/** @return A bit for each trigger of the map that has run, in the order of the map. */
	int32 CountHappenedTriggers() const;
	/** @param Trigger Place in the list of the map. */
	int32 CountTriggerRuns(int32 Trigger) const;
	/** @param Trigger Place in the list of the map. @return Where its last action with a place was, if it has done one. For tests. */
	TOptional<FVector2D> MapTest_FindLastPlace(int32 Trigger) const;
	/** @return How often an action of the trigger was left out because the match did not know a value. For tests. */
	int32 MapTest_CountSkipped(int32 Trigger) const;
	/** @param Id FWorldBuilderVariable::Id. @return What the triggers have made of the variable. */
	int32 GetVariable(int32 Id) const;
	/** @return How a trigger has ended the match, or Open. */
	EWorldBuilderOutcome GetForcedOutcome() const;
	/** The production of the enemy comes and goes while it builds, so it must have been there and stay away. */
	bool GetIsEnemyBaseGone();
	/** @return In co-op the latest actions of triggers that both players see. */
	TArray<FWorldBuilderShownAction> GetShownActions() const;
	/** @return The timers of triggers that are on the screen. */
	TArray<FWorldBuilderShownTimer> ListShownTimers() const;
	/** @return The shot of the intro on the screen, or INDEX_NONE. */
	int32 GetIntroShot() const;
	/** @return Seconds that the match has run, without the intro; below zero before the intro is over. */
	float GetPlayedSeconds() const;
	/** @return Whether the match has an intro that is over by now. */
	bool GetHasPlayedIntro() const { return bM_HasBegunIntro && bM_HasStartedObjectives; }
	/** @return Whether the intro has begun; in co-op only the host knows, and its director tells both PCs. */
	bool GetHasBegunIntro() const { return bM_HasBegunIntro; }
	/** @return Squads and vehicles of a player in a region; a squad counts once for each soldier in it. */
	int32 CountUnitsIn(const FWorldBuilderPoint& Region, uint8 Player) const;
	/** @return The units of a group, or the placed object with this key, that are still in the level. */
	TArray<AActor*> GetActors(int32 Key) const;
	/** @return How many units of a group came into the level so far, dead or alive; 1 for a placed object. */
	int32 CountArrived(int32 Key) const;
	/** @return The clock and the music that triggers have changed for the person at this PC; also there for the second player. */
	FWorldBuilderPlayerScreen& GetScreen() { return M_Screen; }
	/** Co-op: call on both PCs when the match starts. Without it this PC shows no films. */
	void AddFilmPlayer();
	/**
	 * @brief Plays a flight or shows a title for the person at this PC, as soon as the screen is free. The second player's PC
	 * runs no mission, so the map comes along.
	 * @param Action FlyCamera or ShowTitle, with the values of variables in its text.
	 */
	void PlayFilm(const FWorldBuilderMission& Map, const UWorldBuilderTerrain& Terrain, const FWorldBuilderStatement& Action);
	/** Co-op: plays the intro as the first film of this PC. */
	void PlayCoopIntro(const FWorldBuilderMission& Map, const UWorldBuilderTerrain& Terrain);
	/** Begins and ends films. A mission does this by itself; in co-op the director calls it on both PCs. */
	void AdvanceFilms();
	/** Gives the view back and lets nothing take it again. */
	void EndTakeovers();
	/** @return The camera flights and titles of triggers at this PC, in co-op with the intro. */
	const FWorldBuilderFilms& GetFilms() const { return M_Films; }
	/** @return What the end screen will say instead of the words of the game, or an empty text. */
	const FString& GetEndText() const { return M_EndText; }

private:
	// The match as the triggers see and change it.
	friend class FWorldBuilderTriggerWorld;
	friend class FWorldBuilderUnitOrders;

	/** @return The enemy's player number; a co-op match keeps player 2 for the guest. */
	int32 GetEnemyPlayer() const;
	int32 GetOwnerOf(const FWorldBuilderGroup& Group) const;
	/** Call once for a match. */
	void WatchReplacedSquads();
	void StartForcesTimer();
	void SpawnEnemyController() const;
	/** The enemy with a base of its own, at the first start position after those of the players. */
	void SpawnBaseController() const;
	void AddMissions();
	/** Takes the forces out of the mission that stay away at the difficulty of this match, or that are not finished. */
	void RemoveAbsentGroups() const;
	/** @return Whether the force has units that the game knows, and somewhere to go when it needs that. */
	static bool GetCanCome(const FWorldBuilderGroup& Group);
	/** Takes out targets with the wrong owner: nobody has to destroy their own things. */
	void RemoveWrongTargets() const;
	/** What the player may train; the host does this for both people in co-op. */
	void ApplyPlayerRules() const;
	/** Lets the players train a kind of unit from now on, or not any more. */
	void ChangePlayerRules(EWorldBuilderUnitKind Kind, bool bIsBlocked);
	/** Keeps a strike in memory until it is over. */
	void HoldStrike(class UGlobalAbility& Strike);
	void ReleaseStrike(class UGlobalAbility* Strike);
	/** Waits for the player's unit spawner, which every force on the map needs. */
	void TrySpawnForces();
	/** Units of waves and patrols cost supply and give it back when they die; here the unit limit decides instead. */
	void AddWaveSupply() const;
	void SpawnFirstUnitsOf(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog, ARTSAsyncSpawner& Spawner);
	/** @return How many squads and vehicles the map may still bring in for this player: WorldBuilderUnitLimit. */
	int32 GetRoomFor(int32 Player) const;
	/** Puts the units of a guard, or of a player's force, around their place, as far as there is room for them. */
	void SpawnUnits(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog, ARTSAsyncSpawner& Spawner);
	void HandleUnitSpawned(int32 SpawnId, int32 Key, const FVector2D& Offset, AActor* Unit);
	/**
	 * @brief Sends a unit of a player along the route of its force, as soon as it can take orders.
	 * @param WeakUnit Squad or vehicle.
	 * @param Key Its force.
	 * @param Offset Its place beside the others, kept at every stop.
	 * @param SecondsWaited How long it has waited for its soldiers to load.
	 */
	void OrderAlongRoute(TWeakObjectPtr<AActor> WeakUnit, int32 Key, FVector2D Offset, float SecondsWaited);
	void SpawnWaves(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog);
	void SpawnAirDrop(const FWorldBuilderGroup& Group, const UWorldBuilderCatalog& Catalog);
	/** Attack waves and air drops wait for the patrols, which need their share of the supply first. */
	void StartTimedGroups();
	/** Starts the clock of one force that comes at a time of its own. */
	void StartTimedGroup(const FWorldBuilderGroup& Group);
	/** Sends one of these forces, and stops its timer after the last one. */
	void SendTimedGroup(int32 Key);
	/** @return Living squads and vehicles of a player, those of its base included. */
	int32 CountUnitsOf(int32 Player) const;
	/** @return The place on the ground, where units can stand when there is such a place nearby. */
	FVector GetStandingPlace(const FVector2D& Position) const;

	/** @return What makes the placed buildings and units of the map; never null in a match. */
	const UWorldBuilderOwnedUnits* GetOwnedUnits() const;
	/** @param Units How many units come with this one request. */
	int32 AddPendingSpawn(int32 Key, int32 Player, int32 Units = 1);
	/** Safe to call twice for one spawn: a failed request can report itself in two ways. */
	void FinishPendingSpawn(int32 SpawnId, const TArray<AActor*>& Actors);
	/** One of the units of a pending spawn is there; the others still come. */
	void NoteUnitLanded(int32 SpawnId, AActor* Unit);
	/** @return Whether units with this key are still on their way, as far as they were asked for one by one. */
	bool GetIsPending(int32 Key) const;
	UFUNCTION()
	void HandlePatrolSpawned(AEnemyWaveSpawner* Spawner, const TArray<AActor*>& Units);
	UFUNCTION()
	void HandleWaveSpawned(AEnemyWaveSpawner* Spawner, const TArray<AActor*>& Units);
	void HandleAirDropLanded(AEnemyAirDrop* AirDrop, AActor* Unit, int32 Key);
	/** A patrol that could not spawn at all only reports that it is finished. */
	UFUNCTION()
	void HandlePatrolFinished(AEnemyWaveSpawner* Spawner);
	/** Hands the objectives their targets once all of them are there, or when waiting longer makes no sense. */
	void TryStartObjectives();
	/** @return Whether the match begins with an intro. */
	bool GetHasIntro() const;
	/** Starts the intro when the player's screen is ready. @return Whether it is over, or the map has none. */
	bool TryFinishIntro();
	/** The same for the host of a co-op match, which waits for both players: FWorldBuilderCoopIntroClock. */
	bool TryFinishCoopIntro();
	/** @return What plays the films of this PC, or null. */
	UWorldBuilderKeepHQMission* GetFilmMission() const;
	/** @return Whether the film will play. */
	bool AskFilm(FWorldBuilderFilm Film);
	/** @return The outcome of the objectives; a mission that nothing else can win is won when the enemy base falls. */
	EWorldBuilderOutcome GetOutcomeWithoutTriggers(float PassedSeconds);
	/** Advances every objective and ends a mission that is won or lost; co-op leaves the end to its director. */
	void JudgeObjectives();
	/** Lets the triggers look at the match once. */
	void LookByTriggers(float PassedSeconds);
	void AdvanceAirPatrols();
	/** Lets nothing hold the view once the headquarters is lost, so that the defeat can come. */
	void FreeViewWithoutHQ();
	/** @return Whether the plates of a mission are on the screen; the objectives wait for them. */
	bool GetHasPlates() const;
	/** Lets the triggers of the map begin, together with the objectives. */
	void StartTriggers();
	/** Starts an objective that waited for a trigger; does nothing the second time. */
	void StartObjective(int32 Index);
	/** Changes the title or the description of an objective on this PC; in co-op the director does that on both. */
	void ShowObjectiveText(const FWorldBuilderStatement& Action);
	void ShowObjective(int32 Index);
	void EndMission(EWorldBuilderOutcome Outcome);
	FWorldBuilderObjectiveSight LookAt(const FWorldBuilderObjective& Objective) const;
	/** @return Units and buildings to destroy that are left; for Protect the buildings and forces of which something is left. */
	int32 CountLivingTargets(const FWorldBuilderObjective& Objective) const;
	int32 CountLiving(int32 Key) const;
	/** @return Whether a building or force came to the map and nothing is left of it. */
	bool GetIsLost(int32 Key) const;
	/** Soldiers that crew a gun get another controller; they are still the same unit of their force. */
	void HandleSquadReplaced(const ASquadController& OldSquad, ASquadController& NewSquad);
	/** @return Units in a region of the player, or of both in co-op. */
	int32 CountPlayerUnitsIn(const FWorldBuilderPoint& Region) const;
	void WinMission() const;
	void LoseMission() const;

	/** Units that were asked for and are not there yet. */
	struct FPendingSpawn
	{
		int32 Key = INDEX_NONE;
		int32 Player = 0;
		int32 Units = 1;
	};

	TSharedPtr<FWorldBuilderDocument> M_Document;

	UPROPERTY()
	TObjectPtr<UWorldBuilderTerrain> M_Terrain = nullptr;

	// In the order of the map's objectives.
	UPROPERTY()
	TArray<TObjectPtr<UWorldBuilderObjectiveMission>> M_Objectives;

	// Not in co-op, which has M_FilmPlayer. Starts when the game's interface is ready, on every map.
	UPROPERTY()
	TObjectPtr<UWorldBuilderKeepHQMission> M_KeepHQ = nullptr;

	// Co-op: when the films that were asked for are over on a PC whose player skips none.
	double M_FilmsEndSeconds = 0.0;

	// Only in co-op, on both PCs.
	UPROPERTY()
	TObjectPtr<UWorldBuilderFilmPlayer> M_FilmPlayer = nullptr;

	// Copies that belong to nobody else, as long as their planes and shells are in the air.
	UPROPERTY()
	TArray<TObjectPtr<class UGlobalAbility>> M_Strikes;

	FWorldBuilderPlayerScreen M_Screen;
	FWorldBuilderFilms M_Films;
	FWorldBuilderMatchFilm M_MatchFilm;
	// What a trigger wants the end screen to say; empty for the words of the game.
	FString M_EndText;
	FWorldBuilderAirPatrols M_AirPatrols;
	// By key of the object or group. Units that died stay in the list, as pointers that are no longer valid.
	TMap<int32, TArray<TWeakObjectPtr<AActor>>> M_Actors;
	// Spawns that did not return yet, by spawn id.
	TMap<int32, FPendingSpawn> M_PendingSpawns;
	// Waves and air drops of the enemy that are still coming in, by what brings them, with the units that are not there yet.
	TMap<TWeakObjectPtr<AActor>, int32> M_ComingUnits;
	TMap<TWeakObjectPtr<AEnemyWaveSpawner>, int32> M_PatrolSpawnIds;
	// Attack waves: which group a spawner belongs to.
	TMap<TWeakObjectPtr<AEnemyWaveSpawner>, int32> M_WaveKeys;
	// Attack waves and air drops, by key of the group.
	TMap<int32, FTimerHandle> M_SendTimerHandles;
	TMap<int32, int32> M_SentCounts;
	int32 M_LastSpawnId = 0;
	// In the order of the map's objectives; empty until they start.
	TArray<FWorldBuilderObjectiveProgress> M_Progress;
	double M_JudgedSeconds = 0.0;
	// How long the enemy has been without its base.
	float M_NoBaseSeconds = 0.f;
	bool bM_HadEnemyBase = false;
	// How often each of these forces was sent in the whole match; the other count starts anew when a trigger sends it again.
	TMap<int32, int32> M_ArrivalCounts;
	// Where in M_Actors the units of the latest of these arrivals begin; 0 for the first.
	TMap<int32, int32> M_ArrivalStarts;
	// Both only while a map with triggers runs. The runner keeps a reference to the world, which is therefore first.
	TSharedPtr<FWorldBuilderTriggerWorld> M_TriggerWorld;
	TSharedPtr<FWorldBuilderTriggerRunner> M_TriggerRunner;
	// Only for a match that was started from the builder.
	TSharedPtr<FWorldBuilderTriggerLog> M_TestLog;
	double M_ForcesRequestedSeconds = 0.0;
	bool bM_IsCoop = false;
	bool bM_HasSeenHQ = false;
	bool bM_HasRequestedForces = false;
	bool bM_HasStartedObjectives = false;
	bool bM_HasBegunIntro = false;
	// Only on the host of a co-op match.
	FWorldBuilderCoopIntroClock M_CoopIntro;
	float M_IntroEndSeconds = 0.f;
	FTimerHandle M_StartTimerHandle;
	FTimerHandle M_JudgeTimerHandle;
	FTimerHandle M_EndTimerHandle;
};
