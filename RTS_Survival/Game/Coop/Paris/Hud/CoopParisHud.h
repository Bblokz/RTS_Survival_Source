// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "RTS_Survival/Game/Coop/Paris/Hud/CoopParisCueQueue.h"
#include "RTS_Survival/Game/Coop/Paris/Hud/CoopParisHudModel.h"
#include "RTS_Survival/Game/Coop/Paris/Hud/CoopParisVoice.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisMap.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisSnapshot.h"
#include "RTS_Survival/Game/Coop/Players/Sound/CoopSoundscape.h"
#include "UObject/Object.h"

#include "CoopParisHud.generated.h"

class ACoopParisMissionManager;
class ACPPController;
class AFowManager;
class UCoopCueCatalogue;
class UCoopHudOverlay;
class UCoopMissionStage;
class UCoopParisOverlay;
class UCoopParisStatePanel;
class UW_Mission;

/** What one frame of the match looks like to the HUD. */
struct FCoopParisHudFrame
{
	// Simulation milliseconds, the same on both PCs.
	int64 Now = 0;
	bool bIsFilmOnScreen = false;
	const FCoopParisSnapshot* Snapshot = nullptr;
	const TArray<FCoopParisCueRow>* Cues = nullptr;
};

/**
 * @brief The screen of one player: the stage plates with their live texts, the marks on the minimap, the spoken lines,
 * the music and the result. How the match stands is shown in the tactical map only. It only reads the replicated
 * snapshot, so both PCs run the same code.
 */
UCLASS(Transient)
class UCoopParisHud : public UObject
{
	GENERATED_BODY()

public:
	/** @param LocalPlayer Seat of this PC, 1 or 2. @return False when the HUD of the controller is not ready yet. */
	bool Start(ACPPController& Viewer, const ACoopParisMissionManager& Manager, const FCoopParisMap& Map,
	           uint8 LocalPlayer);
	void Show(const FCoopParisHudFrame& Frame);
	void Close();

private:
	struct FShownMark
	{
		FName Name;
		EMinimapIconType Icon = EMinimapIconType::None;
	};

	bool GetIsValidOverlay() const;
	bool GetIsValidIcons() const;
	bool GetIsValidPlaceholder() const;
	bool GetIsValidState() const;

	void ShowVoice(const FCoopParisHudFrame& Frame);
	void ShowPlates(const FCoopParisHudFrame& Frame);
	/** @return Whether the pool had a widget for it. */
	bool ShowPlate(const FCoopParisHudFrame& Frame, ECoopParisStage Stage, float Opacity);
	void ReleasePlate(ECoopParisStage Stage);
	void ShowMarks(const TArray<FCoopParisMark>& Marks);
	/** Rings and names on the tactical map only; none while the hold is not shown. */
	void ShowCrownNames(const FCoopParisBar& Bar) const;
	void AddMark(AFowManager& Fog, const FCoopParisMark& Mark);
	void RemoveMark(uint32 Id);
	void ShowResult(const FCoopParisSnapshot& Snapshot);
	/** Takes everything but the result off the screen. */
	void Clear();

	// The result.
	UPROPERTY()
	TObjectPtr<UCoopParisOverlay> M_Overlay = nullptr;
	// The hold, the crowns, the nests and the countdowns, in the tactical map.
	UPROPERTY()
	TObjectPtr<UCoopParisStatePanel> M_State = nullptr;
	// Berlin's widget that keeps icons over places in the world.
	UPROPERTY()
	TObjectPtr<UCoopHudOverlay> M_Icons = nullptr;
	// The plates want a mission; this one does nothing.
	UPROPERTY()
	TObjectPtr<UCoopMissionStage> M_Placeholder = nullptr;
	UPROPERTY()
	TObjectPtr<UCoopCueCatalogue> M_Cues = nullptr;

	TWeakObjectPtr<ACPPController> M_Viewer;
	TWeakObjectPtr<const ACoopParisMissionManager> M_Manager;
	TMap<ECoopParisStage, TWeakObjectPtr<UW_Mission>> M_Plates;
	TMap<uint32, FShownMark> M_Marks;
	FCoopParisMap M_Map;
	FCoopParisPlateFades M_Fades;
	FCoopParisCrownNews M_CrownNews;
	FCoopParisCueQueue M_Queue;
	FCoopParisVoice M_Voice;
	FCoopSoundscape M_Soundscape;
	// How the main HUD was before the result covered it.
	TOptional<ESlateVisibility> M_HudVisibility;
	int32 M_MetroSeconds = 0;
	uint8 M_LocalPlayer = 0;
	bool bM_ShowsResult = false;
	bool bM_WasFilmOnScreen = false;
	bool bM_HasReportedPool = false;
};
