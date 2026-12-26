// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Missions/Warsaw/Rules/WarsawRules.h"

#include "WarsawDirector.generated.h"

class AEnemyController;
class UWarsawCheckpoints;
class UWarsawConvoysPart;
class UWarsawCues;
class UWarsawEnemyPart;
class UWarsawFilms;
class UWarsawForces;
class UWarsawLayout;
class UWarsawPart;
class UWarsawPlayerPart;
class UWarsawPolesPart;
class UWarsawScreenPart;
class UWarsawSitesPart;
class UWarsawTrucksPart;
class UWarsawStage;
class UWarsawTuning;
struct FWarsawCheckpoint;
struct FWarsawFilm;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWarsawEvent, const FWarsawEvent&, Event);

/**
 * @brief Runs the mission of Ger_Warschau: one actor on the map (tag WAR_Director). It lets FWarsawRules think and hands
 * every decision to its parts, which change the world and report back what happened there.
 * Play and skip-forward use the same path: rules -> events -> parts -> Match.
 * @note Place BP_WarsawDirector, which holds the data assets.
 */
UCLASS(Blueprintable, HideCategories = (Rendering, Collision, Input, HLOD, Physics, LOD, Cooking, Replication))
class RTS_SURVIVAL_API AWarsawDirector : public AActor
{
	GENERATED_BODY()

public:
	AWarsawDirector();

	/** @return The director of this map, or null on any other map. */
	UFUNCTION(BlueprintPure, Category = "Warsaw", meta = (WorldContext = "Context", DisplayName = "Get Warsaw Director"))
	static AWarsawDirector* Get(const UObject* Context);

	// ----- For the stages -----

	// Every event of play, after the world was changed.
	UPROPERTY(BlueprintAssignable, Category = "Warsaw")
	FOnWarsawEvent OnWarsawEvent;

	// The starting state is in the world; fired once.
	FSimpleMulticastDelegate OnReady;

	UFUNCTION(BlueprintPure, Category = "Warsaw")
	bool GetIsReady() const { return bM_IsReady; }

	UFUNCTION(BlueprintPure, Category = "Warsaw")
	const FWarsawState& GetState() const { return M_Rules.GetState(); }

	/** @return True when the stage began in play, not by a checkpoint inside it. */
	bool GetIsPlayedInto(EWarsawStageId Stage) const { return M_PlayedInto.Contains(Stage); }
	const FWarsawFilm* FindFilm(FName Film) const;
	void NoteFilm(UWarsawStage& Stage);
	/** @brief Ends a running film at once: the breach and the end of the mission go first. */
	void CutFilm();
	/** @return True while a film runs; the mission clock stands still so long. */
	UFUNCTION(BlueprintPure, Category = "Warsaw")
	bool GetIsFilmPlaying() const;

	// ----- For the parts -----

	const FWarsawRules& GetRules() const { return M_Rules; }

	/** @brief Report what happened in the world through this; the events come with the next step. */
	FWarsawRules& EditRules() { return M_Rules; }

	const UWarsawTuning& GetTuning() const { return *Tuning; }
	const UWarsawLayout& GetLayout() const { return *Layout; }
	const UWarsawForces& GetForces() const { return *Forces; }
	const UWarsawCues* GetCues() const { return Cues; }
	const UWarsawCheckpoints* GetCheckpoints() const { return Checkpoints; }
	AEnemyController* GetEnemy() const { return M_Enemy.Get(); }
	ERTSGameDifficulty GetDifficulty() const { return M_Difficulty; }

	/** @return The layout point on the ground (navmesh first, then a trace), or false when the id is unknown. */
	bool TryGetGround(FName PointId, FVector& OutGround) const;
	FVector GetGround(const FVector2D& Place) const;
	/** @return The path of the layout on the ground; empty when unknown. */
	TArray<FVector> GetGroundPath(FName PathId) const;

	/** @return The first actor with this tag (WAR_MainGate ...), or null; missing ones are reported once at the start. */
	AActor* FindTagged(FName Tag) const;
	/** @brief Sets the state of a WAR_ actor when it differs. Missing actors are skipped. */
	void SetTaggedState(FName Tag, int32 State, bool bInstant) const;

	UWarsawSitesPart* GetSites() const { return Sites; }
	UWarsawTrucksPart* GetTrucks() const { return Trucks; }
	UWarsawConvoysPart* GetConvoys() const { return Convoys; }
	UWarsawEnemyPart* GetEnemyPart() const { return EnemyPart; }
	UWarsawPolesPart* GetPoles() const { return Poles; }
	UWarsawPlayerPart* GetPlayerPart() const { return PlayerPart; }
	UWarsawScreenPart* GetScreen() const { return Screen; }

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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Warsaw")
	TObjectPtr<UWarsawTuning> Tuning;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Warsaw")
	TObjectPtr<UWarsawLayout> Layout;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Warsaw")
	TObjectPtr<UWarsawForces> Forces;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Warsaw")
	TObjectPtr<UWarsawCheckpoints> Checkpoints;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Warsaw")
	TObjectPtr<UWarsawCues> Cues;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Warsaw")
	TObjectPtr<UWarsawFilms> Films;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TObjectPtr<UWarsawSitesPart> Sites;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TObjectPtr<UWarsawTrucksPart> Trucks;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TObjectPtr<UWarsawConvoysPart> Convoys;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TObjectPtr<UWarsawEnemyPart> EnemyPart;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TObjectPtr<UWarsawPolesPart> Poles;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TObjectPtr<UWarsawPlayerPart> PlayerPart;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Warsaw")
	TObjectPtr<UWarsawScreenPart> Screen;

private:
	void WaitUntilReady();
	bool GetHasData() const;
	void StartMission();
	void StepMission();
	/** @brief Hands the waiting events to the parts and the stages, then makes the world match. */
	void HandOut();
	void ReportMissingActors() const;
	TArray<UWarsawPart*> GetParts() const;

	FWarsawRules M_Rules;

	UPROPERTY()
	TWeakObjectPtr<AEnemyController> M_Enemy;

	// The stage whose film was started last.
	UPROPERTY()
	TWeakObjectPtr<UWarsawStage> M_FilmStage;

	TSet<EWarsawStageId> M_PlayedInto;

	ERTSGameDifficulty M_Difficulty = ERTSGameDifficulty::Normal;
	FTimerHandle M_Timer;
	double M_LastStep = 0.0;
	float M_TimeLapse = 1.f;
	bool bM_IsReady = false;
	bool bM_IsHandingOut = false;
	FName M_StartCheckpoint;
};
