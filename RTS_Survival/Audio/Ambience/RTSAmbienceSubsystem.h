// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Audio/Ambience/RTSAmbienceType.h"

#include "RTSAmbienceSubsystem.generated.h"

class ARTSPooledAudio;
class UAudioComponent;
class URTSAmbienceDataAsset;
class USoundBase;
class USoundClass;
struct FRTSAmbienceOneShotGroup;

/** Where the looping bed of URTSAmbienceSubsystem is in its playlist. */
USTRUCT()
struct FRTSAmbienceBedState
{
	GENERATED_BODY()

	// Indices into BedTracks of the entries that have a sound, in play order.
	TArray<int32> M_PlayableTracks;

	// Position in M_PlayableTracks of the track on the active slot.
	int32 M_PlaylistPosition = INDEX_NONE;

	// Which of the two bed components plays the current track; the other one fades the previous track out.
	int32 M_ActiveSlot = 0;

	// World time the current track started; a track that ends right after it started was culled (volume slider at
	// zero), not played, and must not make the playlist spin.
	double M_TrackStartTime = 0.0;

	// Either the crossfade into the next track or the retry after a culled track; never both.
	FTimerHandle M_NextTrackTimer;

	bool bM_IsRunning = false;
};

/**
 * @brief Plays the ambience of a map: one looping bed (tracks crossfade into each other in order, then start again)
 * and loose sounds per group on their own frequency. The same everywhere on the map: 2D, no attenuation.
 * The mission manager starts it with its Ambience Type; other maps can call StartAmbience themselves.
 * Mix: the Ambience sound class goes straight to the master submix (never ducked or compressed by the battle mix) and
 * every voice plays with always-play priority (never culled in a big fight). Pauses with the game.
 * Settings: Project Settings > Game > RTS Audio Settings > Ambience. Console: RTS.Audio.Ambience <Type|Stop>,
 * RTS.Audio.AmbienceNextTrack, RTS.Audio.AmbienceOneShot [Group]; -LogCmds="LogRTSAmbience Verbose" logs every sound.
 */
UCLASS()
class RTS_SURVIVAL_API URTSAmbienceSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	static URTSAmbienceSubsystem* Get(const UObject* WorldContextObject);

	/** Starts the ambience assigned to AmbienceType in the RTS Audio Settings; None stops the ambience. */
	UFUNCTION(BlueprintCallable, Category = "Ambience")
	void StartAmbience(ERTSAmbienceType AmbienceType);

	/** Starts an ambience asset directly (auditioning, maps without a type). */
	UFUNCTION(BlueprintCallable, Category = "Ambience")
	void StartAmbienceFromData(URTSAmbienceDataAsset* AmbienceData);

	UFUNCTION(BlueprintCallable, Category = "Ambience")
	void StopAmbience(float FadeOutSeconds = 3.f);

	ERTSAmbienceType GetCurrentAmbienceType() const { return M_CurrentType; }

	// Console and test helpers: crossfade to the next bed track now / play a loose sound of a group now.
	void DebugSkipToNextBedTrack();
	void DebugPlayOneShot(int32 GroupIndex);

	/** @return One line with the bed track, playlist position and playing loose sounds, for logs and tests. */
	FString GetDebugStateString() const;

private:
	UPROPERTY()
	TObjectPtr<URTSAmbienceDataAsset> M_Data = nullptr;

	// Forced on every ambience component, so the Ambience volume slider governs sounds whatever class the asset has.
	UPROPERTY()
	TObjectPtr<USoundClass> M_SoundClass = nullptr;

	UPROPERTY()
	TObjectPtr<ARTSPooledAudio> M_ComponentOwner = nullptr;

	// Two components: one plays the current track while the other fades the previous one out.
	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> M_BedComponents;

	// One component per one-shot group, so a group never overlaps itself.
	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> M_OneShotComponents;

	UPROPERTY()
	FRTSAmbienceBedState M_Bed;

	TArray<FTimerHandle> M_OneShotTimers;
	TArray<int32> M_LastOneShotSoundIndices;

	ERTSAmbienceType M_CurrentType = ERTSAmbienceType::None;

	bool GetIsValidData() const;
	bool GetIsValidComponentOwner() const;
	bool GetHasAudioDevice() const;

	URTSAmbienceDataAsset* LoadAmbienceData(ERTSAmbienceType AmbienceType) const;
	void LoadSoundClass();

	/** @return False when the owner actor or a component could not be made; nothing plays then. */
	bool EnsureComponents(int32 OneShotGroupCount);
	UAudioComponent* CreateAmbienceComponent();
	void StopAllSounds(float FadeOutSeconds);
	void ClearTimers();

	// ------------------------------- Bed ------------------------------- //

	void StartBed();

	/**
	 * @brief Starts a playlist entry on the free bed component and schedules its hand-over to the next entry.
	 * @param PlaylistPosition Position in M_Bed.M_PlayableTracks.
	 * @param FadeInSeconds Fade-in of the new track; the track that played before is faded out over the same time.
	 */
	void PlayBedTrack(int32 PlaylistPosition, float FadeInSeconds);
	void ScheduleNextBedTrack(const USoundBase& Track);
	void HandleNextBedTrackDue();
	void HandleBedTrackEndedEarly();
	void HandleAudioFinished(UAudioComponent* FinishedComponent);

	/** @return Seconds one pass of the track takes; 0 for a sound that never ends by itself. */
	float GetBedTrackSeconds(const USoundBase& Track) const;
	float GetCrossfadeSeconds(const USoundBase& Track) const;
	int32 GetNextPlaylistPosition() const;
	USoundBase* GetBedTrackAt(int32 PlaylistPosition) const;

	// ------------------------------- One shots ------------------------------- //

	void StartOneShots();
	void ScheduleOneShot(int32 GroupIndex, bool bIsFirst);
	void HandleOneShotDue(int32 GroupIndex);
	void PlayOneShot(int32 GroupIndex);

	/** @return Index into the group's Sounds of a playable sound other than the one played last; INDEX_NONE without one. */
	int32 PickOneShotSoundIndex(const FRTSAmbienceOneShotGroup& Group, int32 LastSoundIndex) const;
	int32 GetNumPlayingOneShots() const;
};
