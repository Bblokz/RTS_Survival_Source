// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "RTS_Survival/Missions/Warsaw/Rules/WarsawTypes.h"

#include "WarsawStage.generated.h"

class AWarsawDirector;

/**
 * @brief Parent of every stage Blueprint of Ger_Warschau. It turns the events of the director into events a graph can
 * read, and it finishes by itself, without intro or film, when a checkpoint starts behind it. The graph therefore
 * starts in "On Stage Begins", never in "BP On Mission Start".
 */
UCLASS(Abstract, Blueprintable, EditInlineNew)
class RTS_SURVIVAL_API UWarsawStage : public UMissionBase
{
	GENERATED_BODY()

public:
	virtual void OnCleanUpMission() override;

	// For the director, which lets only one film run.
	bool GetIsShowingFilm() const { return GetIsCameraTourPlaying(); }
	void CutFilm() { CancelActiveCameraTour(); }

protected:
	virtual void OnMissionStartedNative() override;
	virtual void OnCameraTourFinishedNative(int32 ID, bool bWasShown) override;

	// Main stages: the stage of the clock this Blueprint belongs to. It is over once the clock is past it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Warsaw")
	EWarsawStageId ClockStage = EWarsawStageId::Praga;

	// Side stages: over once this target is done, whatever the clock says.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Warsaw")
	bool bIsSideStage = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Warsaw", meta = (EditCondition = "bIsSideStage"))
	EWarsawSite Site = EWarsawSite::WeighStation;

	// The grain truck of Praga is a side stage without a site.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Warsaw", meta = (EditCondition = "bIsSideStage"))
	bool bIsGrainTruckStage = false;

	// ----- Events for the graph -----

	/** @param bIsFresh False when a checkpoint starts inside this stage: no film and no order then. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnStageBegins(bool bIsFresh);

	// The clock moved past this stage, or the side target is done. The graph ends with "On Mission Complete".
	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnStageIsOver();

	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnPocketJoined(EWarsawPocket Pocket);

	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnPocketFallen(EWarsawPocket Pocket);

	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnPocketStarving(EWarsawPocket Pocket);

	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnConvoyDeparts(EWarsawRoad Road, int32 Number);

	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnRaidDeparts(EWarsawRaidTarget Target);

	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnSecondWayOpened();

	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnLateDivisionCalled(float SecondsUntilItEnters);

	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnLateDivisionEnters();

	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnSiloBurnt(int32 Silo);

	// The mission is won or lost while this stage runs; it gets no "On Stage Is Over" then. Play the end film.
	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnMissionWon(float SeedShare);

	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnMissionLost(bool bIsVaultBurnt);

	// Shown to its end, skipped, or not shown because the screen was busy.
	UFUNCTION(BlueprintImplementableEvent, Category = "Warsaw")
	void OnFilmOver(FName Film);

	// ----- Films (DA_Warschau_Films) -----

public:
	/** @brief Plays a film; the mission clock stands still. @return False when another film runs: its line goes by radio. */
	UFUNCTION(BlueprintCallable, Category = "Warsaw|Film")
	bool PlayFilm(FName Film);

	UFUNCTION(BlueprintPure, Category = "Warsaw")
	AWarsawDirector* GetDirector() const { return M_Director.Get(); }

protected:

	// The film of the landing that was held.
	UFUNCTION(BlueprintCallable, Category = "Warsaw|Film")
	void PlayLandingFilm();

	// The first pocket that joins and the first that falls get their film, later ones only the line.
	UFUNCTION(BlueprintCallable, Category = "Warsaw|Film")
	void PlayPocketFilm(EWarsawPocket Pocket);

	UFUNCTION(BlueprintCallable, Category = "Warsaw|Film")
	void PlayBreachFilm();

	// Victory by the seed saved, or the defeat; the result screen follows by itself.
	UFUNCTION(BlueprintCallable, Category = "Warsaw|Film")
	void PlayEndFilm();

	// ----- Steps for the graph -----

	/** @brief Shows (and speaks, once recorded) the message with this hook name from DA_Warschau_Cues. */
	UFUNCTION(BlueprintCallable, Category = "Warsaw")
	void Say(FName Cue) const;

	/**
	 * @brief New words on the plate of this stage. By value, so a graph can type them into the node.
	 * @param Description {MapKey} in it becomes the player's key of the tactical map.
	 */
	UFUNCTION(BlueprintCallable, Category = "Warsaw")
	void SetPlate(FText Title, FText Description);

	/** @brief Marks a layout point on the minimap for as long as this stage runs. */
	UFUNCTION(BlueprintCallable, Category = "Warsaw")
	void MarkPoint(FName PointId, EMinimapIconType Icon);

	UFUNCTION(BlueprintCallable, Category = "Warsaw")
	void ClearMarks();

	/** @return A layout point (hq, vault, slip_n ...) on the ground. */
	UFUNCTION(BlueprintPure, Category = "Warsaw")
	FVector GetPoint(FName PointId) const;

private:
	void Begin();
	void ShowMapKey();
	bool GetIsOver() const;
	void FinishSilently();
	/** @return True when the event ended the mission. */
	bool HearEnd(const FWarsawEvent& Event);
	void HearPlay(const FWarsawEvent& Event);

	UFUNCTION()
	void HearDirector(const FWarsawEvent& Event);

	UPROPERTY()
	TWeakObjectPtr<AWarsawDirector> M_Director;

	TArray<FName> M_Marks;
	FName M_Film;
	bool bM_HasBegun = false;
};
