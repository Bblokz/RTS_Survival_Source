// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawCueQueue.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawFilmBars.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawMarks.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawTalk.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawVoice.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyTypes.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawPart.h"

#include "WarsawScreenPart.generated.h"

class ACPPController;
class AConvoy;
class AEnemyConvoyRoute;
class UHealthComponent;
class UMainGameUI;
class UWarsawMapPlate;
struct FWarsawCueLine;

/**
 * @brief Everything the player reads and hears of this mission: minimap marks and messages in the battlefield view, and
 * the plate with pockets, trucks, convoys and vault in the tactical map. The main HUD gets nothing (owner, 2026-12-25).
 * It only shows the state of the director and the trucks part.
 * @note Without a viewport it builds no widgets; the messages are still decided and logged.
 */
UCLASS()
class RTS_SURVIVAL_API UWarsawScreenPart : public UWarsawPart
{
	GENERATED_BODY()

public:
	/**
	 * @brief Plays a message of DA_Warschau_Cues; a missing one is silent (logged once).
	 * @param Cue Group of lines.json, for example Warsaw_Orders. WarsawTalk.h lists what the mission says by itself.
	 */
	void Say(FName Cue);
	/** @return True while anybody speaks, also a film or another system. */
	bool GetIsAnybodySpeaking() const { return M_Voice.GetSpeaker() != EWarsawSpeaker::Nobody; }
	/** @return World seconds at which this message last began to play; unset before. */
	TOptional<double> GetPlayedAt(FName Cue) const;

	/** @return The plate in the tactical map, or null while there is no HUD. */
	UWarsawMapPlate* GetPlate() const { return M_Plate; }

	virtual void Match(const FWarsawState& State, bool bInstant) override;
	virtual void Hear(const FWarsawEvent& Event) override;
	virtual void Step(float Seconds) override;
	virtual void ApplyCheckpoint(const FWarsawCheckpoint& Checkpoint) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// ----- Widgets -----
	/** @return The player's main HUD, or null while it is not there (or never comes). */
	UMainGameUI* GetMainHud() const;
	void TryBuildWidgets();
	void BuildPlate(ACPPController& Viewer);
	/** @brief Cinematics, camera tours, the tech tree and "hide all UI" all hide the main HUD; this follows it. */
	void OnMainHudVisibility(ESlateVisibility Visibility);
	void Refresh();
	void ShowMarks();
	/** @brief Rings and names the pockets, in the tactical map only. */
	void ShowPlaces(const FWarsawHudModel& Model) const;
	void LookAt(EWarsawPocket Pocket) const;
	FVector GetPlaceOf(EWarsawPocket Pocket) const;

	// ----- Messages -----
	void StartTalk();
	FWarsawTalkFacts ReadFacts();
	void ReadRaidGoals(FWarsawTalkFacts& Facts) const;
	/** @return True when the headquarters lost health since the last call while an enemy was near. */
	bool ReadIsHeadquartersHit();
	void SayDue();
	void Queue(const FWarsawSaying& Saying);
	void PlayNext();

	UFUNCTION()
	void OnFirstBloom(FVector Location);

	UFUNCTION()
	void OnConvoyFinished(AEnemyConvoyRoute* Route, AConvoy* Convoy, EConvoyOutcome Outcome);

	UPROPERTY()
	TObjectPtr<UWarsawMapPlate> M_Plate = nullptr;

	TWeakObjectPtr<ACPPController> M_Viewer;
	TWeakObjectPtr<UMainGameUI> M_MainHud;
	FDelegateHandle M_HudHandle;
	bool bM_IsHudHidden = false;

	FWarsawFilmBars M_FilmBars;
	FWarsawMarks M_Marks;
	FWarsawRaidClocks M_RaidClocks;

	FWarsawTalk M_Talk;
	FWarsawCueQueue M_Queue;
	FWarsawVoice M_Voice;
	TSet<FName> M_ReportedCues;
	TMap<FName, double> M_PlayedAt;
	TWeakObjectPtr<UHealthComponent> M_Headquarters;
	float M_HeadquartersHealth = 0.f;
	int32 M_EscapedConvoys = 0;
	bool bM_IsTalking = false;
	bool bM_WasFilmPlaying = false;
};
