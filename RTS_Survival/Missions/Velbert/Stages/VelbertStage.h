// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"

#include "VelbertStage.generated.h"

class AVelbertDirector;

/** What a side stage waits for. */
UENUM(BlueprintType)
enum class EVelbertSideTarget : uint8
{
	Site,
	BrokenBridge,
	// The first ammunition truck that is shot.
	AmmoTruck,
	// The first fire basket that burns.
	FireBasket
};

/**
 * @brief Parent of every stage Blueprint of Ger_Velbert. It turns the events of the director into events a graph can
 * read, and it finishes by itself, without intro or film, when a checkpoint starts behind it. The graph therefore
 * starts in "On Stage Begins", never in "BP On Mission Start".
 */
UCLASS(Abstract, Blueprintable, EditInlineNew)
class RTS_SURVIVAL_API UVelbertStage : public UMissionBase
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
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert")
	EVelbertStageId ClockStage = EVelbertStageId::DarkStart;

	// Side stages: over once this target is done, whatever the clock says.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert")
	bool bIsSideStage = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert", meta = (EditCondition = "bIsSideStage"))
	EVelbertSideTarget SideTarget = EVelbertSideTarget::Site;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Velbert", meta = (EditCondition = "bIsSideStage"))
	EVelbertSite Site = EVelbertSite::ControlBunker;

	// ----- Events for the graph -----

	/** @param bIsFresh False when a checkpoint starts inside this stage: no film and no order then. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Velbert")
	void OnStageBegins(bool bIsFresh);

	// The clock moved past this stage, or the side target is done. The graph ends with "On Mission Complete".
	UFUNCTION(BlueprintImplementableEvent, Category = "Velbert")
	void OnStageIsOver();

	// Any event of the clock, in the order it was decided.
	UFUNCTION(BlueprintImplementableEvent, Category = "Velbert")
	void OnClockEvent(EVelbertEventType Type, EVelbertPlace Place, int32 Number, float Value);

	// The lie of this stage was switched.
	UFUNCTION(BlueprintImplementableEvent, Category = "Velbert")
	void OnLieSwitched(bool bIsLit);

	// The inspection column drives onto the map.
	UFUNCTION(BlueprintImplementableEvent, Category = "Velbert")
	void OnColumnEnters();

	// The mission is won or lost while this stage runs; it gets no "On Stage Is Over" then. Play the end film.
	UFUNCTION(BlueprintImplementableEvent, Category = "Velbert")
	void OnMissionWon(bool bHasLieHeld);

	UFUNCTION(BlueprintImplementableEvent, Category = "Velbert")
	void OnMissionLost(bool bIsHqLost);

	// Shown to its end, skipped, or not shown because it is missing or the screen was busy. It always comes, so a graph may wait for it.
	UFUNCTION(BlueprintImplementableEvent, Category = "Velbert")
	void OnFilmOver(FName Film);

	// ----- Films (DA_Velbert_Films) -----

public:
	/** @brief Plays a film; the mission clock stands still. @return False when another film runs: its line goes by radio. */
	UFUNCTION(BlueprintCallable, Category = "Velbert|Film")
	bool PlayFilm(FName Film);

	UFUNCTION(BlueprintPure, Category = "Velbert")
	AVelbertDirector* GetDirector() const { return M_Director.Get(); }

	/**
	 * @return The film of the broken lie that names its cause.
	 * @param bHasStoodAtCanvas The column has been at the third lie; only then can it have seen that everything is canvas.
	 */
	static FName ChooseBreakFilm(const FVelbertState& State, bool bHasStoodAtCanvas);

protected:

	// The lie broke: by three clues, or because the howitzers are gone.
	UFUNCTION(BlueprintCallable, Category = "Velbert|Film")
	void PlayBreakFilm();

	// The victory with or without the lie, or the defeat; the result screen follows by itself.
	UFUNCTION(BlueprintCallable, Category = "Velbert|Film")
	void PlayEndFilm();

	// ----- Steps for the graph -----

	/** @brief Shows (and speaks, once recorded) the message with this hook name from DA_Velbert_Cues. */
	UFUNCTION(BlueprintCallable, Category = "Velbert")
	void Say(FName Cue) const;

	/**
	 * @brief New words on the plate of this stage. By value, so a graph can type them into the node.
	 * @param Description {MapKey} in it becomes the player's key of the tactical map.
	 */
	UFUNCTION(BlueprintCallable, Category = "Velbert")
	void SetPlate(FText Title, FText Description);

	/** @brief Marks a layout point on the minimap for as long as this stage runs. */
	UFUNCTION(BlueprintCallable, Category = "Velbert")
	void MarkPoint(FName PointId, EMinimapIconType Icon);

	UFUNCTION(BlueprintCallable, Category = "Velbert")
	void ClearMarks();

	/** @return A layout point (hq, workshop, lie_1 ...) on the ground. */
	UFUNCTION(BlueprintPure, Category = "Velbert")
	FVector GetPoint(FName PointId) const;

private:
	void Begin();
	void ShowMapKey();
	/** @brief The key of the tactical map stands in the words of the plate; the player can change it at any time. */
	void ListenToMapKey();
	void StopListeningToMapKey();
	void ShowPlate();
	/** @brief In the next tick, as after a real film: the graph is still in the node that asked for it. */
	void TellFilmOver(FName Film);
	bool GetIsOver() const;
	bool GetIsSideTargetDone() const;
	/** @return True for a side target that helps nobody any more; its plate goes away without a word. */
	bool GetIsTooLate() const;
	void FinishSilently();
	/** @brief Gives an event to the graph under its own name. */
	void TellGraph(const FVelbertEvent& Event);
	/** @return True when the event ended the mission. */
	bool HearEnd(const FVelbertEvent& Event);

	UFUNCTION()
	void HearDirector(const FVelbertEvent& Event);

	UPROPERTY()
	TWeakObjectPtr<AVelbertDirector> M_Director;

	// The words as they were given, with {MapKey} in them.
	FText M_PlateTitle;
	FText M_PlateDescription;
	FDelegateHandle M_MapKeyHandle;

	TArray<FName> M_Marks;
	FName M_Film;
	bool bM_HasBegun = false;
	bool bM_HasShotTruck = false;
};
