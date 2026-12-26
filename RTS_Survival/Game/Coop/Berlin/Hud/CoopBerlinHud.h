#pragma once

#include "CoopHudModel.h"
#include "RTS_Survival/Game/Coop/Players/Sound/CoopSoundscape.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Components/SlateWrapperTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "CoopBerlinHud.generated.h"

class ACPPController;
class AFowManager;
class ACoopBerlinBindings;
class ACoopMissionManager;
class UAudioComponent;
class UCoopHudOverlay;
class UCoopMissionStage;
class UW_Mission;
class UW_MissionTimer;
enum class EMinimapIconType : uint8;

struct FRTSDynamicMusicProfile;

namespace CoopBerlinAudio
{
	FRTSDynamicMusicProfile BattleProfile();
}

struct FCoopHudIcon
{
	FName Name;
	FVector Location;
	EMinimapIconType Type;
	float Heading = 0.f;
};

/** @brief Feed one local picture per sample. The world owns the presenter across connection changes. */
UCLASS()
class UCoopBerlinHud : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UCoopBerlinHud* Get(UWorld& World);
	/**
	 * @brief Reconcile presentation on either seat without executing stage events.
	 * @param Picture Current filtered journal sample.
	 */
	void Present(const FCoopMissionPicture& Picture);
	void Close();
	virtual void Deinitialize() override;

private:
	FCoopHudModel M_Model;
#if RTS_WITH_MAP_TESTS
	TMap<uint32, FVector2D> M_PatrolOrigins;
	bool bM_PatrolLogged = false;
#endif
	FCoopSoundscape M_Soundscape;
	TOptional<uint32> M_SuspendedAt;
	bool bM_PoolReported = false;
	TOptional<ESlateVisibility> M_PreDebriefVisibility;

	static void StopSpeech(ACPPController& Viewer);
	void ReportPlateShortage();
	void ClearPresentation(ACPPController* Viewer);

	UPROPERTY()
	TWeakObjectPtr<ACoopBerlinBindings> M_Bindings;

	UPROPERTY()
	TWeakObjectPtr<UCoopCueCatalogue> M_Catalogue;

	// UW_Mission requires an association. Only this inert instance is reachable from its buttons.
	UPROPERTY()
	TObjectPtr<UCoopMissionStage> M_Placeholder;

	UPROPERTY()
	TMap<uint64, TWeakObjectPtr<UW_Mission>> M_Plates;

	UPROPERTY()
	TMap<uint32, TObjectPtr<UW_MissionTimer>> M_Timers;

	UPROPERTY()
	TMap<uint32, TObjectPtr<UAudioComponent>> M_Loops;

	UPROPERTY()
	TObjectPtr<UCoopHudOverlay> M_Overlay;

	TMap<uint32, FCoopHudIcon> M_Icons;
	TMap<uint32, uint32> M_PingExpiry;
	TMap<uint32, uint32> M_Subtitles;

	bool Bind(ACPPController& Viewer);
	bool GetIsValidBindings() const;
	bool GetIsValidCatalogue() const;
	bool GetIsValidPlaceholder() const;
	bool GetIsValidOverlay() const;
	void ReleasePlates();
	void ReleaseTimers();
	/**
	 * @brief Keep pooled widgets and their expanded state across samples.
	 * @param Viewer Local controller with the initialized game UI.
	 * @param Manager Source of authored stage text.
	 * @param Stamp Simulation milliseconds for the completion fade.
	 */
	void PresentPlates(ACPPController& Viewer, const ACoopMissionManager& Manager, uint32 Stamp);
	void PresentTimers(ACPPController& Viewer, const ACoopMissionManager& Manager);
	static void RemoveMarker(AFowManager& Fog, uint32 Id, FName Name);
	void PresentMarkers(ACPPController& Viewer, uint32 Stamp);
	/** @brief Frames the Forge station's living parts on the minimap with one green area while its plate is open. */
	void PresentStationArea();
	/** @brief Shows the seconds of the relay transfer above the bunker once somebody took it. */
	void PresentRelayProgress() const;
	const FCoopHudPlate* FindOpenPlate(EBerlinStage Stage) const;
	void RemoveObjectiveSites();
	void PresentLoops(ACPPController& Viewer, uint32 Stamp);
	/**
	 * @brief Route a new edge to local media without invoking mission actions.
	 * @param Viewer Owner of the portrait and announcer queues.
	 * @param Cue Valid live row accepted by the model.
	 */
	void PlayCue(ACPPController& Viewer, const FCoopRow& Cue);
	void PresentNextVoice(ACPPController& Viewer, uint32 Stamp);
	/**
	 * @brief Keep caption lifetime aligned with speech across a film takeover.
	 * @param Viewer Local owner of the voice channel.
	 * @param Stamp Simulation milliseconds at this sample.
	 */
	void PresentVoices(ACPPController& Viewer, uint32 Stamp);
	void PresentSubtitle(ACPPController& Viewer, uint32 Stamp);
};
