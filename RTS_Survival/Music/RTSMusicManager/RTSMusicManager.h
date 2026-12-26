// RTSMusicManager.h

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "RTS_Survival/Music/RTSMusicTypes.h"
#include "RTSMusicManager.generated.h"

class UAudioComponent;
class UWorld;

// Fired when a mission's music request ends, so the dynamic battle music can take the music back.
DECLARE_MULTICAST_DELEGATE(FOnScriptedMusicReleased);
// Fired when a dynamic battle music track that was asked to play once has finished.
DECLARE_MULTICAST_DELEGATE(FOnDynamicMusicPlayedOnce);

/**
 * @class URTSMusicManager
 * @brief Central music controller that persists in the GameInstance and handles all background music playback.
 *
 * This object is instantiated by the GameInstance and manages music playback throughout the game,
 * with track definitions provided once at startup. It supports playing music based on type,
 * looping tracks, randomization, and optional fading between tracks.
 *
 * @details
 * === How to use ===
 * 1. In your GameInstance blueprint, call:
 *    - `URTSGameInstance::GetMusicManager()->InitMusicManager(...)`
 *      to provide your array of `FRTSMusicTypes`, one for each music category.
 * 2. In your PlayerController (on every level load), call:
 *    - `URTSGameInstance::GetMusicManager()->SetupMusicManagerForNewWorld(this, ERTSMusicType::MainTheme)`
 *      passing in `this` as the world context object and the starting track type.
 * 3. To switch music at runtime:
 *    - Call `PlayNewMusicTracks(...)` to play a different category of music, optionally with fade-out.
 *    - Call `PlayMusicLoop(...)` to loop a track multiple times and then switch to a different one.
 * 4. (Optional) In `EndPlay()` of your PlayerController, call `TeardownForOldWorld()` to explicitly clean up.
 *
 * @note All sound playback is handled through a single 2D UAudioComponent created per-world,
 * @note and attached to the world context (typically the PlayerController) via `SpawnSound2D(...)`.
 *
 * @note Music does not persist across level transitions; a new audio component is created
 * @note in every world when `SetupMusicManagerForNewWorld()` is called.
 *
 * @note You are responsible for calling `SetupMusicManagerForNewWorld()` in every new level’s PlayerController.
 *
 * === Lifecycle Overview ===
 * @note The MusicManager itself is created once in the GameInstance (`NewObject<URTSMusicManager>`) during `Init()`.
 * @note It is stored in a UPROPERTY and optionally `AddToRoot()` to prevent garbage collection.
 * @note The music manager lives for the entire game session unless explicitly removed.
 *
 * @note The UAudioComponent is created using `UGameplayStatics::SpawnSound2D()` per level load.
 * @note It is NOT persistent across level transitions (`bPersistAcrossLevelTransition = false`).
 * @note It is explicitly stopped and destroyed when the PlayerController or world unloads.
 * @note A new component is spawned in the new world when the PlayerController calls `SetupMusicManagerForNewWorld()`.
 *
 * @note This design ensures no overlap of audio between maps, avoids duplicate playback bugs,
 * @note and guarantees a clean music state for each level load.
 *
 * === Scripted requests and dynamic battle music ===
 * @note PlayNewMusicTracks and PlayMusicLoop are scripted requests (missions, menus). On a map that runs the
 * @note dynamic battle music (URTSDynamicMusicSubsystem) they always win over it. A scripted request ends once its
 * @note category has played through, or when ReleaseScriptedMusic is called; the dynamic battle music then decides
 * @note what follows and the request's exhaustion fallback is not played.
 */

UCLASS(Blueprintable)
class URTSMusicManager : public UObject
{
    GENERATED_BODY()

public:
    ERTSMusicType GetCurrentMusicType() const { return M_CurrentMusicType; }

    /** Name of the sound the music audio component holds; "none" without one. */
    FString GetCurrentTrackName() const;

    /** @brief Initialize with your music type definitions. */
    UFUNCTION(BlueprintCallable, Category="Music")
    void InitMusicManagerTracks(const TArray<FRTSMusicTypes>& InMusicTypes);

    /**
     * @brief Set up for a new world and play initial track.
     * @param InWorldContextObject  The context for spawning audio (typically PlayerController).
     * @param MusicTypeStart        Which music type to start immediately.
     * @param MusicPlayedOnExhaustion Category to switch to after every starting track finishes; None keeps repeating.
     */
    UFUNCTION(BlueprintCallable, Category="Music")
    void SetupMusicManagerForNewWorld(UObject* InWorldContextObject, ERTSMusicType MusicTypeStart,
        ERTSMusicType MusicPlayedOnExhaustion = ERTSMusicType::None);

    /**
     * @brief Switch to a new music category at runtime.
     * @param NewMusicType  Category to play.
     * @param bFade         If true, fade out current track over 5s before switching.
     * @param MusicPlayedOnExhaustion Category to switch to after every requested track finishes; None keeps repeating.
     */
    UFUNCTION(BlueprintCallable, Category="Music")
    void PlayNewMusicTracks(ERTSMusicType NewMusicType, bool bFade = false,
        ERTSMusicType MusicPlayedOnExhaustion = ERTSMusicType::None);

    /**
     * @brief Loop the current track a number of extra times, then pick a new one.
     * @param NewMusicType   Category to play.
     * @param NumLoops       Number of extra loops (plays 1 + NumLoops).
     * @param bFadeIntoLoop  If true, fade out before first loop.
     * @param MusicPlayedOnExhaustion Category to switch to after all tracks and their extra loops finish; None keeps repeating.
     */
    UFUNCTION(BlueprintCallable, Category="Music")
    void PlayMusicLoop(ERTSMusicType NewMusicType, int32 NumLoops, bool bFadeIntoLoop = false,
        ERTSMusicType MusicPlayedOnExhaustion = ERTSMusicType::None);

    /** @brief Stop immediately (no fade) and cancel looping. */
    UFUNCTION(BlueprintCallable, Category="Music")
    void StopMusic();

    /**
     * @brief Ends a mission's music request early, so the dynamic battle music picks the music again.
     * Without the dynamic battle music on this map the current music just keeps playing.
     */
    UFUNCTION(BlueprintCallable, Category="Music")
    void ReleaseScriptedMusic();

    /**
     * @brief Entry of the dynamic battle music; refused while a mission's music request is active.
     * @param NewMusicType Category to play.
     * @param FadeOutSeconds Fade of the current track before the switch; 0 cuts.
     * @param FadeInSeconds Fade of the new track; 0 starts at full volume.
     * @param bPlayOnce Plays one track, then stops and fires OnDynamicMusicPlayedOnce instead of the next track.
     * @return True when the category plays (or already played); false when refused or not possible.
     */
    bool PlayDynamicMusic(ERTSMusicType NewMusicType, float FadeOutSeconds, float FadeInSeconds,
        bool bPlayOnce = false);

    /**
     * @brief Dynamic battle music state without music: fades the playing track out and plays nothing after it, so
     * only the map ambience is heard. Refused while a mission's music request is active.
     * @param FadeOutSeconds Fade of the playing track; 0 cuts.
     * @return True when the music is (or goes) silent; false when refused or not possible.
     */
    bool FadeOutDynamicMusic(float FadeOutSeconds);

    /** @brief The world whose dynamic battle music is running; null switches it off. Dies with that world. */
    void SetDynamicMusicWorld(UWorld* DynamicMusicWorld);

    bool GetIsDynamicMusicEnabled() const { return M_DynamicMusicWorld.IsValid(); }

    bool GetIsScriptedMusicActive() const { return bM_ScriptedMusicActive; }

    /** @return What plays all tracks; a film of a custom map silences it for its own music. Can be null. */
    UAudioComponent* GetMusicComponent() const { return M_AudioComponent.Get(); }

    bool GetHasTracksForType(ERTSMusicType MusicType) const;

    /** @return Whether a music request can play right now; reports nothing when it cannot. */
    bool GetCanPlayMusic() const;

    FOnScriptedMusicReleased OnScriptedMusicReleased;

    FOnDynamicMusicPlayedOnce OnDynamicMusicPlayedOnce;

    /** @brief Tear down the audio component and clear world context. */
    UFUNCTION(BlueprintCallable, Category="Music")
    void TeardownForOldWorld();

private:
    /** @brief Finds definition struct for a music type, or nullptr if none. */
    const FRTSMusicTypes* FindMusicDef(ERTSMusicType MusicType) const;

    /** @brief Returns a random track index from Def, excluding CurrentIndex if possible. */
    int32 GetNextRandomTrackIndex(const FRTSMusicTypes& Def, int32 CurrentIndex) const;

    /** @brief Configures looping state for PlayMusicLoop(). */
    void SetupLoopState(ERTSMusicType MusicType, int32 NumLoops, bool bFadeIntoLoop);

    /** @brief Stops current track and immediately plays at M_CurrentTrackIndex. */
    void StopAndPlayCurrentTrack();

    /** @brief Prevent interrupted audio from advancing the playlist or counting as completed. */
    void CancelPendingTrackCompletion();

    void ResetMusicExhaustion(ERTSMusicType MusicPlayedOnExhaustion);

    /** @brief Consume the fallback once so its category can repeat normally. */
    bool TryPlayMusicOnExhaustion();

    /** @brief Fades out current track, then calls OnFadeFinished(). */
    void FadeOutCurrentTrack(float FadeDurationSeconds);

    /**
     * @brief Shared path of scripted and dynamic category switches.
     * @param NewMusicType Category to play.
     * @param FadeOutSeconds Fade of the current track before the switch; 0 cuts.
     * @param FadeInSeconds Fade of the new track; 0 starts at full volume.
     * @param MusicPlayedOnExhaustion Category to switch to after every requested track finishes.
     * @return True when the category plays or already played.
     */
    bool StartMusicCategory(ERTSMusicType NewMusicType, float FadeOutSeconds, float FadeInSeconds,
        ERTSMusicType MusicPlayedOnExhaustion, bool bPlayOnce = false);

    /** @brief A mission took the music; only counts on a map that runs the dynamic battle music. */
    void MarkScriptedMusicActive();

    /** @brief Whether the scripted request must end once its category has played through. */
    bool GetEndsScriptedMusicOnExhaustion() const;

    /** @return True when the dynamic battle music started a track after the release. */
    bool TryReleaseScriptedMusicOnExhaustion();

    /** @brief Last track played of this category, so a return to it starts on another track. */
    int32 GetLastTrackIndexForType(ERTSMusicType MusicType) const;

    /** @brief Plays the track at M_CurrentTrackIndex on M_AudioComponent. */
    void PlayCurrentTrack();

    /** @brief Destroys the existing audio component if any. */
    void DestroyAudioComponent();

    /** @brief Spawns a new audio component for SoundToPlay. */
    bool SetupAudioComponent(USoundBase* SoundToPlay);

    /** @brief Keeps music audible when gameplay is paused by end-state menus. */
    void ConfigureAudioComponentForPausedPlayback() const;

    /** @brief Called when a track finishes playing. */
    UFUNCTION()
    void OnTrackFinished();

    /** @brief Called after fade-out completes. */
    UFUNCTION()
    void OnFadeFinished();

    /** @brief Plays the track at the given index (internal). */
    void PlayTrack(int32 TrackIndex);

    /** @brief Chooses the next track index for non-looped playback. */
    int32 ChooseNextTrackIndex() const;

    /** @brief Avoid repeats while waiting to exhaust the requested category. */
    int32 ChooseUnplayedTrackIndex(const FRTSMusicTypes& MusicDefinition) const;

    /** @brief Reports error when no tracks exist for MusicType. */
    void OnNoMusicForType(ERTSMusicType MusicType);

    /** @brief Checks that M_WorldContextObject is valid. */
    bool EnsureValidWorldContext() const;

    /** @brief Checks that M_AudioComponent is valid. */
    bool EnsureValidAudioComponent() const;

private:
    /** Your bucketed playlists from InitMusicManagerTracks. */
    UPROPERTY()
    TArray<FRTSMusicTypes> M_MusicDefinitions;

    /** What music type we’re currently playing. */
    ERTSMusicType M_CurrentMusicType = ERTSMusicType::None;

    ERTSMusicType M_MusicPlayedOnExhaustion = ERTSMusicType::None;

    // Track completion, rather than selection, so interrupted songs do not exhaust the category.
    TSet<int32> M_CompletedTrackIndices;

    /** Index within the current music type’s track array. */
    int32 M_CurrentTrackIndex = INDEX_NONE;

    /** World context object for spawning sounds & timers. */
    UPROPERTY()
    TWeakObjectPtr<UObject> M_WorldContextObject;

    /** The currently playing audio component. */
    UPROPERTY()
    TWeakObjectPtr<UAudioComponent> M_AudioComponent;

    // Fade-out end on the core ticker (real time): a world timer stalls while the game is paused, but the music
    // keeps playing then, so a pause mid-fade would leave silence.
    FTSTicker::FDelegateHandle M_FadeTickerHandle;

    // Fade-in of the next track that starts; consumed by that track.
    float M_PendingFadeInSeconds = 0.f;

    TMap<ERTSMusicType, int32> M_LastTrackIndexPerType;

    // A mission's request holds the music; the dynamic battle music waits until it is released.
    bool bM_ScriptedMusicActive = false;

    // Set while the dynamic battle music runs in this world.
    UPROPERTY()
    TWeakObjectPtr<UWorld> M_DynamicMusicWorld;

    // The playing track is a dynamic one-off (long no combat music): when it ends nothing follows it.
    bool bM_DynamicPlayOnce = false;

    // Counts started categories, to see whether a release made the dynamic battle music start one.
    uint32 M_PlayRequestSerial = 0;

    /** Are we in loop mode? */
    bool bM_LoopMode = false;

    /** Number of extra loops to play (Play 1 + M_LoopCount times). */
    int32 M_LoopCount = 0;

    /** Remaining loops of the current track. */
    int32 M_LoopsRemaining = 0;

    /** Fade before looping first time? */
    bool bM_LoopFade = false;
};
