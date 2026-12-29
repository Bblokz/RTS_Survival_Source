// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertCueQueue.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertFilmBars.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertMarks.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertTalk.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertVoice.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPart.h"

#include "UObject/ScriptDelegateFwd.h"

#include "VelbertScreenPart.generated.h"

class ACPPController;
class AVelbertRepairLamps;
class UHealthComponent;
class UMainGameUI;
class UVelbertMapPlate;

/** The health of one building at the last look. */
struct FVelbertHealthWatch
{
	TWeakObjectPtr<UHealthComponent> Health;
	float Last = 0.f;
};

/**
 * @brief Everything the player reads and hears of this mission: marks on both maps, messages, the control panel in the
 * tactical map, and in the world the repair lamps at the mills. The main HUD gets nothing. It only shows the state of the
 * director and its parts.
 * @note Without a viewport it builds no widgets; the messages are still decided and logged.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertScreenPart : public UVelbertPart
{
	GENERATED_BODY()

public:
	/** @brief Plays a message of DA_Velbert_Cues; a missing one is silent (logged once). */
	void Say(FName Cue);
	/** @return True while anybody speaks, also a film or another system. */
	bool GetIsAnybodySpeaking() const;
	/** @return World seconds at which this message last began to play; unset before. */
	TOptional<double> GetPlayedAt(FName Cue) const;

	/** @return The control panel, or null while there is no HUD. */
	UVelbertMapPlate* GetPlate() const { return M_Plate; }
	/** @brief Does what a button of the control panel does now; the commands part decides whether it may. */
	void Press(EVelbertPlateButton Button);

	virtual void Match(const FVelbertState& State, bool bInstant) override;
	virtual void Hear(const FVelbertEvent& Event) override;
	virtual void Step(float Seconds) override;

	/** @brief Bound by VelbertDeathLink; the Purple Death came free for the first time. */
	UFUNCTION()
	void OnDeathFreed(FVector Location);

protected:
	virtual void OnBegin() override;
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
	/** @brief Hides what this part has put on the maps, over the units and into the world. */
	void TakeAllAway();
	FScriptDelegate MakeDeathListener();

	// ----- In the world -----
	void PlaceLamps();
	/** @brief The same share at every mill that works; needs no HUD. */
	void ShowLamps();

	// ----- What stands on the map -----
	FVelbertHudFacts ReadHudFacts() const;
	FVelbertMapFacts ReadMapFacts() const;
	bool GetIsSeen(const FVector& Place) const;
	bool GetAreGunsSeen() const;

	// ----- Messages -----
	void StartTalk();
	FVelbertTalkFacts ReadTalkFacts();
	/** @return True when it lost health since the last call while Shield units were near. */
	bool ReadIsHit(const AActor* Building, FVelbertHealthWatch& Watch) const;
	bool ReadIsAnyMillHit();
	void ReadColumnAndBaskets(FVelbertTalkFacts& Facts) const;
	/** @return Which of the tanks that this player gets are Panthers, by number from 1. */
	TSet<int32> ReadPanthers() const;
	void Queue(FName Group);
	void PlayNext();

	UPROPERTY()
	TObjectPtr<UVelbertMapPlate> M_Plate = nullptr;

	TWeakObjectPtr<ACPPController> M_Viewer;
	TWeakObjectPtr<UMainGameUI> M_MainHud;
	FDelegateHandle M_HudHandle;
	bool bM_IsHudHidden = false;
	bool bM_HasBridgePoint = false;

	// By mill; null where the map has no such mill.
	UPROPERTY()
	TArray<TObjectPtr<AVelbertRepairLamps>> M_RepairLamps;

	FVelbertFilmBars M_FilmBars;
	FVelbertMarks M_Marks;
	FVelbertSalvoWatch M_Salvo;

	FVelbertTalk M_Talk;
	FVelbertCueQueue M_Queue;
	FVelbertVoice M_Voice;
	TSet<FName> M_ReportedCues;
	TMap<FName, double> M_PlayedAt;
	FVelbertHealthWatch M_Headquarters;
	FVelbertHealthWatch M_Mills[FVelbertState::MillCount];
	bool bM_IsTalking = false;
	bool bM_WasFilmPlaying = false;
};
