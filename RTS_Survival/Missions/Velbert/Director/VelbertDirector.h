// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertRules.h"

#include "VelbertDirector.generated.h"

class AEnemyController;
class UVelbertCheckpoints;
class UVelbertColumnPart;
class UVelbertCommandsPart;
class UVelbertCues;
class UVelbertEnemyPart;
class UVelbertFilms;
class UVelbertForces;
class UVelbertGunsPart;
class UVelbertInfantryRingPart;
class UVelbertLedgerPart;
class UVelbertLayout;
class UVelbertPart;
class UVelbertCameraPart;
class UVelbertPlayerPart;
class UVelbertRepairPart;
class UVelbertScenesPart;
class UVelbertScreenPart;
class UVelbertSitesPart;
class UVelbertSpotterPart;
class UVelbertStage;
class UVelbertTuning;
struct FVelbertCheckpoint;
struct FVelbertFilm;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnVelbertEvent, const FVelbertEvent&, Event);

/**
 * @brief Runs the mission of Ger_Velbert: one actor on the map (tag VEL_Director). It lets FVelbertRules think and hands
 * every decision to its parts, which change the world and report back what happened there.
 * Play and skip-forward use the same path: rules -> events -> parts -> Match.
 * @note Place BP_VelbertDirector, which holds the data assets.
 */
UCLASS(Blueprintable, HideCategories = (Rendering, Collision, Input, HLOD, Physics, LOD, Cooking, Replication))
class RTS_SURVIVAL_API AVelbertDirector : public AActor
{
	GENERATED_BODY()

public:
	AVelbertDirector();

	/** @return The director of this map, or null on any other map. */
	UFUNCTION(BlueprintPure, Category = "Velbert", meta = (WorldContext = "Context", DisplayName = "Get Velbert Director"))
	static AVelbertDirector* Get(const UObject* Context);

	// ----- For the stages -----

	// Every event of play, after the world was changed.
	UPROPERTY(BlueprintAssignable, Category = "Velbert")
	FOnVelbertEvent OnVelbertEvent;

	// The starting state is in the world; fired once.
	FSimpleMulticastDelegate OnReady;

	UFUNCTION(BlueprintPure, Category = "Velbert")
	bool GetIsReady() const { return bM_IsReady; }

	UFUNCTION(BlueprintPure, Category = "Velbert")
	const FVelbertState& GetState() const { return M_Rules.GetState(); }

	/** @return True when the stage began in play, not by a checkpoint inside it. */
	bool GetIsPlayedInto(EVelbertStageId Stage) const { return M_PlayedInto.Contains(Stage); }
	const FVelbertFilm* FindFilm(FName Film) const;
	void NoteFilm(UVelbertStage& Stage, FName Film);
	/** @return The film that runs now, or None. */
	FName GetFilm() const { return GetIsFilmPlaying() ? M_Film : NAME_None; }
	/** @brief The main stage that runs now; it plays the films that no stage asked for. */
	void NoteMainStage(UVelbertStage& Stage);
	/** @return False when the film does not exist, no stage runs, or another film goes on. */
	bool PlayFilm(FName Film);
	/** @brief Ends a running film at once: the end of the mission goes first. */
	void CutFilm();
	/** @return True while a film runs; the mission clock stands still so long. */
	UFUNCTION(BlueprintPure, Category = "Velbert")
	bool GetIsFilmPlaying() const;

	// ----- For the parts -----

	const FVelbertRules& GetRules() const { return M_Rules; }

	/** @brief Report what happened in the world through this; the events come with the next step. */
	FVelbertRules& EditRules() { return M_Rules; }

	const UVelbertTuning& GetTuning() const { return *Tuning; }
	const UVelbertLayout& GetLayout() const { return *Layout; }
	const UVelbertForces& GetForces() const { return *Forces; }
	const UVelbertCues* GetCues() const { return Cues; }
	const UVelbertCheckpoints* GetCheckpoints() const { return Checkpoints; }
	AEnemyController* GetEnemy() const { return M_Enemy.Get(); }
	ERTSGameDifficulty GetDifficulty() const { return M_Difficulty; }

	/** @return The layout point on the ground (navmesh first, then a trace), or false when the id is unknown. */
	bool TryGetGround(FName PointId, FVector& OutGround) const;
	FVector GetGround(const FVector2D& Place) const;
	/** @return The path of the layout on the ground; empty when unknown. */
	TArray<FVector> GetGroundPath(FName PathId) const;

	/** @return The first actor with this tag (VEL_Mill_1 ...), or null; missing ones are reported once at the start. */
	AActor* FindTagged(FName Tag) const;
	/** @brief Sets the state of a VEL_ actor when it differs. Missing actors are skipped. */
	void SetTaggedState(FName Tag, int32 State, bool bInstant) const;

	UVelbertSitesPart* GetSites() const { return Sites; }
	UVelbertCommandsPart* GetCommands() const { return Commands; }
	UVelbertGunsPart* GetGuns() const { return Guns; }
	UVelbertSpotterPart* GetSpotter() const { return Spotter; }
	UVelbertEnemyPart* GetEnemyPart() const { return EnemyPart; }
	UVelbertColumnPart* GetColumn() const { return Column; }
	UVelbertPlayerPart* GetPlayerPart() const { return PlayerPart; }
	UVelbertCameraPart* GetCameraPart() const { return Camera; }
	UVelbertScenesPart* GetScenes() const { return Scenes; }
	UVelbertScreenPart* GetScreen() const { return Screen; }

	// ----- Developer -----

	// Times the speed of the mission clock only; units keep their speed.
	void SetTimeLapse(float Speed) { M_TimeLapse = FMath::Clamp(Speed, 0.f, 100.f); }
	float GetTimeLapse() const { return M_TimeLapse; }
	/** @brief Lets this much mission time pass now, with all its events. */
	void SkipSeconds(float Seconds);
	// The checkpoint this match started from; None for a normal start.
	FName GetStartCheckpoint() const { return M_StartCheckpoint; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertTuning> Tuning;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertLayout> Layout;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertForces> Forces;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertCheckpoints> Checkpoints;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertCues> Cues;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertFilms> Films;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertSitesPart> Sites;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertCommandsPart> Commands;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertGunsPart> Guns;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertSpotterPart> Spotter;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertEnemyPart> EnemyPart;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertColumnPart> Column;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertPlayerPart> PlayerPart;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertRepairPart> Repair;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertCameraPart> Camera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertScenesPart> Scenes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertScreenPart> Screen;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertInfantryRingPart> InfantryRings;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Velbert")
	TObjectPtr<UVelbertLedgerPart> Ledger;

private:
	void WaitUntilReady();
	bool GetHasData() const;
	void StartMission();
	void StepMission();
	/** @brief Hands the waiting events to the parts and the stages, then makes the world match. */
	void HandOut();
	void ReportMissingActors() const;
	TArray<UVelbertPart*> GetParts() const;

	FVelbertRules M_Rules;

	UPROPERTY()
	TWeakObjectPtr<AEnemyController> M_Enemy;

	// The stage whose film was started last.
	UPROPERTY()
	TWeakObjectPtr<UVelbertStage> M_FilmStage;
	FName M_Film;

	UPROPERTY()
	TWeakObjectPtr<UVelbertStage> M_MainStage;

	TSet<EVelbertStageId> M_PlayedInto;

	ERTSGameDifficulty M_Difficulty = ERTSGameDifficulty::Normal;
	FTimerHandle M_Timer;
	double M_LastStep = 0.0;
	float M_TimeLapse = 1.f;
	bool bM_IsReady = false;
	bool bM_IsHandingOut = false;
	FName M_StartCheckpoint;
};
