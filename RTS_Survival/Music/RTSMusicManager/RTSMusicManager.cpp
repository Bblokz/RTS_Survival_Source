// RTSMusicManager.cpp

#include "RTSMusicManager.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "Components/AudioComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSMusicManagerConstants
{
    // Fade-out of a scripted (mission or menu) switch that asks for a fade.
    constexpr float ScriptedFadeOutSeconds = 5.f;
}

void URTSMusicManager::InitMusicManagerTracks(const TArray<FRTSMusicTypes>& InMusicTypes)
{
    M_MusicDefinitions = InMusicTypes;
}

void URTSMusicManager::SetupMusicManagerForNewWorld(
    UObject* InWorldContextObject,
    const ERTSMusicType MusicTypeStart,
    const ERTSMusicType MusicPlayedOnExhaustion)
{
    TeardownForOldWorld();
    M_WorldContextObject = InWorldContextObject;
    bM_LoopMode          = false;
    M_CurrentMusicType   = MusicTypeStart;
    ResetMusicExhaustion(MusicPlayedOnExhaustion);

    const FRTSMusicTypes* DefPtr = FindMusicDef(MusicTypeStart);
    if (not DefPtr || DefPtr->MusicTracks.Num() == 0)
    {
        OnNoMusicForType(MusicTypeStart);
        return;
    }

    M_CurrentTrackIndex = 0;
    SetupAudioComponent(DefPtr->MusicTracks[0]);
}

void URTSMusicManager::PlayNewMusicTracks(
    const ERTSMusicType NewMusicType,
    const bool bFade,
    const ERTSMusicType MusicPlayedOnExhaustion)
{
    const float FadeOutSeconds = bFade ? RTSMusicManagerConstants::ScriptedFadeOutSeconds : 0.f;
    constexpr float NoFadeInSeconds = 0.f;
    if (StartMusicCategory(NewMusicType, FadeOutSeconds, NoFadeInSeconds, MusicPlayedOnExhaustion))
    {
        MarkScriptedMusicActive();
    }
}

bool URTSMusicManager::PlayDynamicMusic(
    const ERTSMusicType NewMusicType,
    const float FadeOutSeconds,
    const float FadeInSeconds,
    const bool bPlayOnce)
{
    if (bM_ScriptedMusicActive || not GetCanPlayMusic())
    {
        return false;
    }
    return StartMusicCategory(NewMusicType, FadeOutSeconds, FadeInSeconds, ERTSMusicType::None, bPlayOnce);
}

bool URTSMusicManager::FadeOutDynamicMusic(const float FadeOutSeconds)
{
    if (bM_ScriptedMusicActive || not GetCanPlayMusic())
    {
        return false;
    }
    bM_LoopMode = false;
    bM_DynamicPlayOnce = false;
    M_PendingFadeInSeconds = 0.f;
    ResetMusicExhaustion(ERTSMusicType::None);
    M_CurrentMusicType = ERTSMusicType::None;
    // Counts as a request, so a release that ends in silence does not start the exhausted category again.
    ++M_PlayRequestSerial;
    // Unbinds OnTrackFinished and drops a pending fade-to-next-track: nothing may follow the fade.
    CancelPendingTrackCompletion();
    if (not M_AudioComponent->IsPlaying())
    {
        return true;
    }
    if (FadeOutSeconds > 0.f)
    {
        // Stops the component when the fade ends; a later request fades it out again or restarts it.
        M_AudioComponent->FadeOut(FadeOutSeconds, 0.f);
        return true;
    }
    M_AudioComponent->Stop();
    return true;
}

bool URTSMusicManager::StartMusicCategory(
    const ERTSMusicType NewMusicType,
    const float FadeOutSeconds,
    const float FadeInSeconds,
    const ERTSMusicType MusicPlayedOnExhaustion,
    const bool bPlayOnce)
{
    if (not EnsureValidWorldContext() || not EnsureValidAudioComponent())
    {
        return false;
    }
    bM_DynamicPlayOnce = bPlayOnce;
    if (M_CurrentMusicType == NewMusicType && M_AudioComponent->IsPlaying())
    {
        // Keep the current song and progress when updating the same category's fallback.
        M_MusicPlayedOnExhaustion = MusicPlayedOnExhaustion;
        return true;
    }

    bM_LoopMode = false;

    const FRTSMusicTypes* DefPtr = FindMusicDef(NewMusicType);
    if (not DefPtr || DefPtr->MusicTracks.Num() == 0)
    {
        OnNoMusicForType(NewMusicType);
        return false;
    }

    M_CurrentMusicType   = NewMusicType;
    ResetMusicExhaustion(MusicPlayedOnExhaustion);
    M_CurrentTrackIndex  = GetNextRandomTrackIndex(*DefPtr, GetLastTrackIndexForType(NewMusicType));
    M_PendingFadeInSeconds = FadeInSeconds;
    ++M_PlayRequestSerial;

    if (FadeOutSeconds > 0.f && M_AudioComponent->IsPlaying())
    {
        FadeOutCurrentTrack(FadeOutSeconds);
        return true;
    }

    StopAndPlayCurrentTrack();
    return true;
}

void URTSMusicManager::PlayMusicLoop(
    const ERTSMusicType NewMusicType,
    const int32 NumLoops,
    const bool bFadeIntoLoop,
    const ERTSMusicType MusicPlayedOnExhaustion)
{
    if (not EnsureValidWorldContext() || not EnsureValidAudioComponent())
    {
        return;
    }

    const FRTSMusicTypes* DefPtr = FindMusicDef(NewMusicType);
    if (not DefPtr || DefPtr->MusicTracks.Num() == 0)
    {
        OnNoMusicForType(NewMusicType);
        return;
    }

    SetupLoopState(NewMusicType, NumLoops, bFadeIntoLoop);
    bM_DynamicPlayOnce = false;
    ResetMusicExhaustion(MusicPlayedOnExhaustion);
    M_CurrentTrackIndex = GetNextRandomTrackIndex(*DefPtr, GetLastTrackIndexForType(NewMusicType));
    M_PendingFadeInSeconds = 0.f;
    ++M_PlayRequestSerial;
    MarkScriptedMusicActive();

    if (bM_LoopFade && M_AudioComponent->IsPlaying())
    {
        FadeOutCurrentTrack(RTSMusicManagerConstants::ScriptedFadeOutSeconds);
        return;
    }

    StopAndPlayCurrentTrack();
}

void URTSMusicManager::StopMusic()
{
    bM_LoopMode = false;
    bM_DynamicPlayOnce = false;
    M_PendingFadeInSeconds = 0.f;
    ResetMusicExhaustion(ERTSMusicType::None);
    CancelPendingTrackCompletion();
    if (M_AudioComponent.Get() && M_AudioComponent->IsPlaying())
    {
        M_AudioComponent->OnAudioFinished.RemoveDynamic(
            this,
            &URTSMusicManager::OnTrackFinished
        );
        M_AudioComponent->Stop();
    }
}

void URTSMusicManager::TeardownForOldWorld()
{
    StopMusic();
    DestroyAudioComponent();
    M_WorldContextObject = nullptr;
    // The manager outlives the map: no override or dynamic music state may reach the next one.
    bM_ScriptedMusicActive = false;
    M_DynamicMusicWorld = nullptr;
    M_LastTrackIndexPerType.Reset();
}

void URTSMusicManager::ReleaseScriptedMusic()
{
    if (not bM_ScriptedMusicActive)
    {
        return;
    }
    bM_ScriptedMusicActive = false;
    // The mission's loop count must not carry over into the music that follows.
    bM_LoopMode = false;
    if (GetIsDynamicMusicEnabled())
    {
        UE_LOG(LogTemp, Log, TEXT("RTSMusicManager: mission music %s released to the dynamic battle music."),
               *UEnum::GetValueAsString(M_CurrentMusicType));
        OnScriptedMusicReleased.Broadcast();
    }
}

void URTSMusicManager::SetDynamicMusicWorld(UWorld* DynamicMusicWorld)
{
    M_DynamicMusicWorld = DynamicMusicWorld;
    // Requests from before the dynamic battle music started (opening music) are not overrides.
    bM_ScriptedMusicActive = false;
}

bool URTSMusicManager::GetHasTracksForType(const ERTSMusicType MusicType) const
{
    const FRTSMusicTypes* const MusicDefinition = FindMusicDef(MusicType);
    return MusicDefinition != nullptr && not MusicDefinition->MusicTracks.IsEmpty();
}

bool URTSMusicManager::GetCanPlayMusic() const
{
    return M_WorldContextObject.IsValid() && M_AudioComponent.IsValid();
}

void URTSMusicManager::MarkScriptedMusicActive()
{
    if (not GetIsDynamicMusicEnabled() || bM_ScriptedMusicActive)
    {
        return;
    }
    bM_ScriptedMusicActive = true;
    UE_LOG(LogTemp, Log, TEXT("RTSMusicManager: mission music %s overrides the dynamic battle music."),
           *UEnum::GetValueAsString(M_CurrentMusicType));
    // The request may continue a category the dynamic battle music already played; count its tracks from here.
    M_CompletedTrackIndices.Reset();
}

bool URTSMusicManager::GetEndsScriptedMusicOnExhaustion() const
{
    return bM_ScriptedMusicActive && GetIsDynamicMusicEnabled();
}

bool URTSMusicManager::TryReleaseScriptedMusicOnExhaustion()
{
    if (not GetEndsScriptedMusicOnExhaustion())
    {
        return false;
    }
    const uint32 SerialBeforeRelease = M_PlayRequestSerial;
    ReleaseScriptedMusic();
    return M_PlayRequestSerial != SerialBeforeRelease;
}

int32 URTSMusicManager::GetLastTrackIndexForType(const ERTSMusicType MusicType) const
{
    const int32* const LastTrackIndex = M_LastTrackIndexPerType.Find(MusicType);
    return LastTrackIndex != nullptr ? *LastTrackIndex : INDEX_NONE;
}



const FRTSMusicTypes* URTSMusicManager::FindMusicDef(const ERTSMusicType MusicType) const
{
    for (const auto& Def : M_MusicDefinitions)
    {
        if (Def.MusicType == MusicType)
        {
            return &Def;
        }
    }
    return nullptr;
}

int32 URTSMusicManager::GetNextRandomTrackIndex(
    const FRTSMusicTypes& Def,
    const int32 CurrentIndex) const
{
    const int32 Num = Def.MusicTracks.Num();
    if (Num <= 1)
    {
        return Num == 1 ? 0 : INDEX_NONE;
    }

    int32 NewIndex;
    do
    {
        NewIndex = FMath::RandRange(0, Num - 1);
    }
    // Ensure to not play the same track twice.
    while (NewIndex == CurrentIndex);

    return NewIndex;
}

void URTSMusicManager::SetupLoopState(
    const ERTSMusicType MusicType,
    const int32 NumLoops,
    const bool bFadeIntoLoop)
{
    bM_LoopMode      = true;
    M_LoopCount      = FMath::Max(0, NumLoops);
    M_LoopsRemaining = M_LoopCount;
    bM_LoopFade      = bFadeIntoLoop;
    M_CurrentMusicType = MusicType;
}

void URTSMusicManager::StopAndPlayCurrentTrack()
{
    if (not EnsureValidAudioComponent())
    {
        return;
    }

    CancelPendingTrackCompletion();
    M_AudioComponent->Stop();
    PlayCurrentTrack();
}

void URTSMusicManager::CancelPendingTrackCompletion()
{
    if (M_FadeTickerHandle.IsValid())
    {
        FTSTicker::GetCoreTicker().RemoveTicker(M_FadeTickerHandle);
        M_FadeTickerHandle.Reset();
    }

    if (UAudioComponent* AudioComponent = M_AudioComponent.Get())
    {
        AudioComponent->OnAudioFinished.RemoveDynamic(this, &URTSMusicManager::OnTrackFinished);
    }
}

void URTSMusicManager::ResetMusicExhaustion(const ERTSMusicType MusicPlayedOnExhaustion)
{
    M_MusicPlayedOnExhaustion = MusicPlayedOnExhaustion;
    M_CompletedTrackIndices.Reset();
}

bool URTSMusicManager::TryPlayMusicOnExhaustion()
{
    if (M_MusicPlayedOnExhaustion == ERTSMusicType::None)
    {
        return false;
    }

    const ERTSMusicType MusicTypeOnExhaustion = M_MusicPlayedOnExhaustion;
    ResetMusicExhaustion(ERTSMusicType::None);
    const FRTSMusicTypes* MusicDefinition = FindMusicDef(MusicTypeOnExhaustion);
    if (not MusicDefinition || MusicDefinition->MusicTracks.IsEmpty())
    {
        OnNoMusicForType(MusicTypeOnExhaustion);
        return false;
    }

    bM_LoopMode = false;
    M_CurrentMusicType = MusicTypeOnExhaustion;
    M_CurrentTrackIndex = GetNextRandomTrackIndex(*MusicDefinition, INDEX_NONE);
    PlayCurrentTrack();
    return true;
}

void URTSMusicManager::FadeOutCurrentTrack(const float FadeDurationSeconds)
{
    if (not EnsureValidAudioComponent() || not EnsureValidWorldContext())
    {
        return;
    }

    CancelPendingTrackCompletion();
    M_AudioComponent->FadeOut(FadeDurationSeconds, 0.f);
    TWeakObjectPtr<URTSMusicManager> WeakThis(this);
    M_FadeTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateLambda([WeakThis](float /*DeltaSeconds*/)
        {
            if (not WeakThis.IsValid())
            {
                return false;
            }
            WeakThis->M_FadeTickerHandle.Reset();
            // The ticker outlives a map change, the audio component does not.
            if (WeakThis->GetCanPlayMusic())
            {
                WeakThis->OnFadeFinished();
            }
            // One shot.
            return false;
        }),
        FadeDurationSeconds
    );
}

void URTSMusicManager::PlayCurrentTrack()
{
    PlayTrack(M_CurrentTrackIndex);
}

void URTSMusicManager::DestroyAudioComponent()
{
    if (M_AudioComponent.Get())
    {
        M_AudioComponent->OnAudioFinished.RemoveDynamic(
            this,
            &URTSMusicManager::OnTrackFinished
        );
        M_AudioComponent->DestroyComponent();
        M_AudioComponent = nullptr;
    }
}

bool URTSMusicManager::SetupAudioComponent(USoundBase* SoundToPlay)
{
    if (not EnsureValidWorldContext())
    {
        return false;
    }

    DestroyAudioComponent();

    UWorld* World = GEngine->GetWorldFromContextObjectChecked(M_WorldContextObject.Get());
    if (not World)
    {
        RTSFunctionLibrary::ReportError(
            TEXT("RTSMusicManager: invalid world!")
        );
        return false;
    }

    M_AudioComponent = UGameplayStatics::SpawnSound2D(
        World,
        SoundToPlay,
        1.f,  // VolumeMultiplier
        1.f,  // PitchMultiplier
        0.f,  // StartTime
        nullptr,
        false, // bPersistAcrossLevelTransition
        false  // bAutoDestroy
    );

    if (not EnsureValidAudioComponent())
    {
        return false;
    }

    ConfigureAudioComponentForPausedPlayback();
    M_AudioComponent->OnAudioFinished.AddDynamic(
        this,
        &URTSMusicManager::OnTrackFinished
    );
    return true;
}

void URTSMusicManager::ConfigureAudioComponentForPausedPlayback() const
{
    if (not EnsureValidAudioComponent())
    {
        return;
    }

    M_AudioComponent->SetUISound(true);
    M_AudioComponent->SetTickableWhenPaused(true);
}



void URTSMusicManager::OnFadeFinished()
{
    // FadeOut stops playback; ensure it has stopped before restoring the completion delegate.
    StopAndPlayCurrentTrack();
}

void URTSMusicManager::OnTrackFinished()
{
    if (bM_LoopMode && M_LoopsRemaining > 0)
    {
        --M_LoopsRemaining;
        PlayCurrentTrack();
        return;
    }

    if (bM_DynamicPlayOnce)
    {
        // A one-off of the dynamic battle music: it decides what follows (silence on a map without no combat music).
        bM_DynamicPlayOnce = false;
        M_CurrentMusicType = ERTSMusicType::None;
        CancelPendingTrackCompletion();
        OnDynamicMusicPlayedOnce.Broadcast();
        return;
    }

    M_CompletedTrackIndices.Add(M_CurrentTrackIndex);
    int32 NextTrackIndex = ChooseNextTrackIndex();
    if (NextTrackIndex == INDEX_NONE)
    {
        // On a map with dynamic battle music that system decides what follows a mission's music; the exhaustion
        // fallback only plays when it started nothing.
        if (TryReleaseScriptedMusicOnExhaustion() || TryPlayMusicOnExhaustion())
        {
            return;
        }
        NextTrackIndex = ChooseNextTrackIndex();
    }
    if (NextTrackIndex == INDEX_NONE)
    {
        return;
    }

    M_CurrentTrackIndex = NextTrackIndex;
    M_LoopsRemaining = M_LoopCount;
    PlayCurrentTrack();
}

void URTSMusicManager::PlayTrack(const int32 TrackIndex)
{
    if (not EnsureValidAudioComponent())
    {
        return;
    }

    const FRTSMusicTypes* DefPtr = FindMusicDef(M_CurrentMusicType);
    if (not DefPtr || not DefPtr->MusicTracks.IsValidIndex(TrackIndex))
    {
        return;
    }

    USoundBase* Sound = DefPtr->MusicTracks[TrackIndex];
    if (not Sound)
    {
        return;
    }

    M_LastTrackIndexPerType.Add(M_CurrentMusicType, TrackIndex);
    const float FadeInSeconds = M_PendingFadeInSeconds;
    M_PendingFadeInSeconds = 0.f;
    M_AudioComponent->OnAudioFinished.AddUniqueDynamic(this, &URTSMusicManager::OnTrackFinished);
    M_AudioComponent->SetSound(Sound);
    if (FadeInSeconds > 0.f)
    {
        M_AudioComponent->FadeIn(FadeInSeconds, 1.f);
        return;
    }
    M_AudioComponent->Play();
}

int32 URTSMusicManager::ChooseNextTrackIndex() const
{
    const FRTSMusicTypes* DefPtr = FindMusicDef(M_CurrentMusicType);
    if (not DefPtr)
    {
        return INDEX_NONE;
    }

    if (M_MusicPlayedOnExhaustion != ERTSMusicType::None || GetEndsScriptedMusicOnExhaustion())
    {
        return ChooseUnplayedTrackIndex(*DefPtr);
    }

    return GetNextRandomTrackIndex(*DefPtr, M_CurrentTrackIndex);
}

int32 URTSMusicManager::ChooseUnplayedTrackIndex(const FRTSMusicTypes& MusicDefinition) const
{
    TArray<int32> UnplayedTrackIndices;
    for (int32 TrackIndex = 0; TrackIndex < MusicDefinition.MusicTracks.Num(); ++TrackIndex)
    {
        if (not M_CompletedTrackIndices.Contains(TrackIndex))
        {
            UnplayedTrackIndices.Add(TrackIndex);
        }
    }
    if (UnplayedTrackIndices.IsEmpty())
    {
        return INDEX_NONE;
    }
    const int32 RandomIndex = FMath::RandRange(0, UnplayedTrackIndices.Num() - 1);
    return UnplayedTrackIndices[RandomIndex];
}

void URTSMusicManager::OnNoMusicForType(ERTSMusicType MusicType)
{
    RTSFunctionLibrary::ReportError(
        TEXT("RTSMusicManager: no tracks for music type ")
        + UEnum::GetValueAsString(MusicType)
    );
}

bool URTSMusicManager::EnsureValidWorldContext() const
{
    if (M_WorldContextObject.IsValid())
    {
        // Check before spawning the first track and before validating the component on later requests.
        // World Settings is available even when the controller starts music before mission BeginPlay.
        static const FName DisableMusicTag(TEXT("RTS.DisableMusic"));
        const UWorld* const World = GEngine
            ? GEngine->GetWorldFromContextObject(M_WorldContextObject.Get(), EGetWorldErrorMode::ReturnNull)
            : nullptr;
        const AWorldSettings* const Settings = IsValid(World) ? World->GetWorldSettings() : nullptr;
        return not IsValid(Settings) || not Settings->ActorHasTag(DisableMusicTag);
    }

    RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
        this, TEXT("M_WorldContextObject"), TEXT("EnsureValidWorldContext"), this
    );
    return false;
}

bool URTSMusicManager::EnsureValidAudioComponent() const
{
    if (M_AudioComponent.IsValid())
    {
        return true;
    }
    // Without an audio device (no output device, -nosound) SpawnSound2D makes no component: no music, no error.
    if (not GEngine || not GEngine->GetMainAudioDevice().IsValid())
    {
        return false;
    }

    RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
        this, TEXT("M_AudioComponent"), TEXT("EnsureValidAudioComponent"), this
    );
    return false;
}

FString URTSMusicManager::GetCurrentTrackName() const
{
    return M_AudioComponent.IsValid() && IsValid(M_AudioComponent->Sound)
               ? M_AudioComponent->Sound->GetName()
               : FString(TEXT("none"));
}
