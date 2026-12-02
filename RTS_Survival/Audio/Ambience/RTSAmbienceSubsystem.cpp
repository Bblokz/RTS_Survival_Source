// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSAmbienceSubsystem.h"

#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "RTSAmbienceDataAsset.h"
#include "RTS_Survival/Audio/Pooling/RTSPooledAudio.h"
#include "RTS_Survival/Audio/Settings/RTSAudioDeveloperSettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"

// -LogCmds="LogRTSAmbience Verbose" logs every loose sound that plays or is skipped.
DEFINE_LOG_CATEGORY_STATIC(LogRTSAmbience, Log, All);

namespace RTSAmbience
{
	constexpr int32 BedComponentCount = 2;
	// Highest voice priority the engine knows; bAlwaysPlay on top of it takes the volume weighting out as well.
	constexpr float MaxVoicePriority = 100.f;
	// Part of a track the crossfade may take at most, so a fade-out is over before its component is needed again.
	constexpr float MaxCrossfadeTrackFraction = 0.45f;
	constexpr float MinSecondsToNextTrack = 0.1f;
	// A track that ended this soon after its start was culled (volume slider at zero), not played.
	constexpr double CulledTrackSeconds = 2.0;
	// Wait before a culled track is tried again, so a muted ambience costs one Play() per few seconds.
	constexpr float CulledTrackRetrySeconds = 3.f;
	// Fade-in of a track that starts without a crossfade (the track before it ended early or was culled).
	constexpr float RecoverFadeInSeconds = 0.5f;
	constexpr float MinOneShotIntervalSeconds = 1.f;
	// The first loose sound of a group comes after this part (up to all) of its interval, so groups do not start together.
	constexpr float MinFirstOneShotFraction = 0.15f;
	constexpr float OneShotFadeOutSeconds = 0.5f;
}

#if not UE_BUILD_SHIPPING
namespace RTSAmbienceDebug
{
	URTSAmbienceSubsystem* GetSubsystem(UWorld* World)
	{
		return IsValid(World) ? World->GetSubsystem<URTSAmbienceSubsystem>() : nullptr;
	}

	// RTS.Audio.Ambience <Type|Stop|/Game/Path/To/DA_Ambience_X>: starts the ambience of a level type or of an asset on
	// the open map, to audition it without a mission manager. Without an argument it logs what plays.
	static FAutoConsoleCommandWithWorldAndArgs GAmbienceCommand(
		TEXT("RTS.Audio.Ambience"),
		TEXT("RTS.Audio.Ambience <Type|Stop|asset path>: starts or stops the map ambience; no argument logs its state."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			URTSAmbienceSubsystem* const Subsystem = GetSubsystem(World);
			if (not IsValid(Subsystem))
			{
				return;
			}
			if (Args.IsEmpty())
			{
				UE_LOG(LogRTSAmbience, Display, TEXT("RTS_AMBIENCE_STATE %s"), *Subsystem->GetDebugStateString());
				return;
			}
			if (Args[0].Equals(TEXT("Stop"), ESearchCase::IgnoreCase))
			{
				Subsystem->StopAmbience();
				return;
			}
			if (Args[0].StartsWith(TEXT("/")))
			{
				Subsystem->StartAmbienceFromData(LoadObject<URTSAmbienceDataAsset>(nullptr, *Args[0]));
				return;
			}
			const int64 TypeValue = StaticEnum<ERTSAmbienceType>()->GetValueByNameString(Args[0]);
			if (TypeValue == INDEX_NONE)
			{
				UE_LOG(LogRTSAmbience, Warning, TEXT("RTS.Audio.Ambience: unknown ambience type %s."), *Args[0]);
				return;
			}
			Subsystem->StartAmbience(static_cast<ERTSAmbienceType>(TypeValue));
		}));

	static FAutoConsoleCommandWithWorldAndArgs GAmbienceNextTrackCommand(
		TEXT("RTS.Audio.AmbienceNextTrack"),
		TEXT("Crossfades the ambience bed to its next track now."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (URTSAmbienceSubsystem* const Subsystem = GetSubsystem(World))
			{
				Subsystem->DebugSkipToNextBedTrack();
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs GAmbienceOneShotCommand(
		TEXT("RTS.Audio.AmbienceOneShot"),
		TEXT("RTS.Audio.AmbienceOneShot [Group=0]: plays a loose ambient sound of that group now."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (URTSAmbienceSubsystem* const Subsystem = GetSubsystem(World))
			{
				Subsystem->DebugPlayOneShot(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0);
			}
		}));
}
#endif

bool URTSAmbienceSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld();
}

void URTSAmbienceSubsystem::Deinitialize()
{
	StopAllSounds(0.f);
	M_BedComponents.Empty();
	M_OneShotComponents.Empty();
	if (IsValid(M_ComponentOwner))
	{
		M_ComponentOwner->Destroy();
	}
	M_ComponentOwner = nullptr;
	M_Data = nullptr;
	M_SoundClass = nullptr;
	Super::Deinitialize();
}

URTSAmbienceSubsystem* URTSAmbienceSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* const World = GEngine != nullptr
		? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
		: nullptr;
	return IsValid(World) ? World->GetSubsystem<URTSAmbienceSubsystem>() : nullptr;
}

void URTSAmbienceSubsystem::StartAmbience(const ERTSAmbienceType AmbienceType)
{
	if (AmbienceType == ERTSAmbienceType::None)
	{
		StopAmbience();
		return;
	}
	// Without an audio device (no output device, -nosound, headless) nothing is loaded and nothing is reported.
	if (not GetHasAudioDevice())
	{
		return;
	}
	URTSAmbienceDataAsset* const AmbienceData = LoadAmbienceData(AmbienceType);
	if (not IsValid(AmbienceData))
	{
		return;
	}
	StartAmbienceFromData(AmbienceData);
	M_CurrentType = AmbienceType;
}

void URTSAmbienceSubsystem::StartAmbienceFromData(URTSAmbienceDataAsset* AmbienceData)
{
	StopAllSounds(0.f);
	M_CurrentType = ERTSAmbienceType::None;
	M_Data = AmbienceData;
	if (not IsValid(AmbienceData))
	{
		RTSFunctionLibrary::ReportError(TEXT("URTSAmbienceSubsystem: StartAmbienceFromData got no ambience asset."));
		return;
	}
	if (not GetHasAudioDevice())
	{
		return;
	}
	LoadSoundClass();
	if (not EnsureComponents(AmbienceData->OneShotGroups.Num()))
	{
		return;
	}
	UE_LOG(LogRTSAmbience, Display, TEXT("Starting ambience %s: %d bed tracks, %d one-shot groups."),
	       *AmbienceData->GetName(), AmbienceData->BedTracks.Num(), AmbienceData->OneShotGroups.Num());
	StartBed();
	StartOneShots();
}

void URTSAmbienceSubsystem::StopAmbience(const float FadeOutSeconds)
{
	StopAllSounds(FadeOutSeconds);
	M_CurrentType = ERTSAmbienceType::None;
	M_Data = nullptr;
}

void URTSAmbienceSubsystem::DebugSkipToNextBedTrack()
{
	if (not M_Bed.bM_IsRunning)
	{
		return;
	}
	HandleNextBedTrackDue();
}

void URTSAmbienceSubsystem::DebugPlayOneShot(const int32 GroupIndex)
{
	if (not IsValid(M_Data) || not M_Data->OneShotGroups.IsValidIndex(GroupIndex))
	{
		return;
	}
	PlayOneShot(GroupIndex);
}

FString URTSAmbienceSubsystem::GetDebugStateString() const
{
	const USoundBase* const Track = M_Bed.bM_IsRunning ? GetBedTrackAt(M_Bed.M_PlaylistPosition) : nullptr;
	const UAudioComponent* const ActiveComponent = M_BedComponents.IsValidIndex(M_Bed.M_ActiveSlot)
		? M_BedComponents[M_Bed.M_ActiveSlot].Get()
		: nullptr;
	const UWorld* const World = GetWorld();
	const double TrackSeconds = IsValid(World) && M_Bed.bM_IsRunning
		? World->GetTimeSeconds() - M_Bed.M_TrackStartTime
		: 0.0;
	int32 PlayingBedComponents = 0;
	for (const UAudioComponent* Component : M_BedComponents)
	{
		PlayingBedComponents += IsValid(Component) && Component->IsPlaying() ? 1 : 0;
	}
	return FString::Printf(
		TEXT("type=%s data=%s running=%d track=%s position=%d/%d slot=%d activePlaying=%d bedVoices=%d trackSeconds=%.1f "
		     "oneShotsPlaying=%d soundClass=%s"),
		*UEnum::GetValueAsString(M_CurrentType), *GetNameSafe(M_Data), M_Bed.bM_IsRunning ? 1 : 0, *GetNameSafe(Track),
		M_Bed.M_PlaylistPosition, M_Bed.M_PlayableTracks.Num(), M_Bed.M_ActiveSlot,
		IsValid(ActiveComponent) && ActiveComponent->IsPlaying() ? 1 : 0, PlayingBedComponents, TrackSeconds,
		GetNumPlayingOneShots(), *GetNameSafe(M_SoundClass));
}

bool URTSAmbienceSubsystem::GetIsValidData() const
{
	if (IsValid(M_Data))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Data", "GetIsValidData", this);
	return false;
}

bool URTSAmbienceSubsystem::GetIsValidComponentOwner() const
{
	if (IsValid(M_ComponentOwner))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_ComponentOwner", "GetIsValidComponentOwner", this);
	return false;
}

bool URTSAmbienceSubsystem::GetHasAudioDevice() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) && World->GetAudioDeviceRaw() != nullptr;
}

URTSAmbienceDataAsset* URTSAmbienceSubsystem::LoadAmbienceData(const ERTSAmbienceType AmbienceType) const
{
	const FString TypeName = UEnum::GetValueAsString(AmbienceType);
	const URTSAudioDeveloperSettings* const Settings = GetDefault<URTSAudioDeveloperSettings>();
	const TSoftObjectPtr<URTSAmbienceDataAsset>* const AmbienceData = Settings != nullptr
		? Settings->AmbienceByType.Find(AmbienceType)
		: nullptr;
	if (AmbienceData == nullptr || AmbienceData->IsNull())
	{
		RTSFunctionLibrary::ReportError(TEXT("URTSAmbienceSubsystem: no ambience asset for ") + TypeName
			+ TEXT(" in Project Settings > Game > RTS Audio Settings > Ambience By Type; the map has no ambience."));
		return nullptr;
	}
	URTSAmbienceDataAsset* const LoadedData = AmbienceData->LoadSynchronous();
	if (not IsValid(LoadedData))
	{
		RTSFunctionLibrary::ReportError(TEXT("URTSAmbienceSubsystem: could not load the ambience asset ")
			+ AmbienceData->ToString() + TEXT(" of ") + TypeName + TEXT("; the map has no ambience."));
	}
	return LoadedData;
}

void URTSAmbienceSubsystem::LoadSoundClass()
{
	if (IsValid(M_SoundClass))
	{
		return;
	}
	const URTSAudioDeveloperSettings* const Settings = GetDefault<URTSAudioDeveloperSettings>();
	const TSoftObjectPtr<USoundClass>* const SoundClass = Settings != nullptr
		? Settings->SoundClassesByType.Find(ERTSAudioType::Ambience)
		: nullptr;
	M_SoundClass = SoundClass != nullptr ? SoundClass->LoadSynchronous() : nullptr;
	if (not IsValid(M_SoundClass))
	{
		RTSFunctionLibrary::ReportError(TEXT("URTSAmbienceSubsystem: no Ambience sound class in Project Settings > Game > "
			"RTS Audio Settings > Sound Classes By Type; the Ambience volume slider does not reach the ambience."));
	}
}

bool URTSAmbienceSubsystem::EnsureComponents(const int32 OneShotGroupCount)
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	if (not IsValid(M_ComponentOwner))
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.Name = MakeUniqueObjectName(World, ARTSPooledAudio::StaticClass(), TEXT("AmbienceAudio"));
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParameters.ObjectFlags |= RF_Transient;
		M_ComponentOwner = World->SpawnActor<ARTSPooledAudio>(ARTSPooledAudio::StaticClass(), FTransform::Identity,
		                                                       SpawnParameters);
	}
	if (not GetIsValidComponentOwner())
	{
		return false;
	}
	while (M_BedComponents.Num() < RTSAmbience::BedComponentCount)
	{
		M_BedComponents.Add(CreateAmbienceComponent());
	}
	while (M_OneShotComponents.Num() < OneShotGroupCount)
	{
		M_OneShotComponents.Add(CreateAmbienceComponent());
	}
	return not M_BedComponents.Contains(nullptr) && not M_OneShotComponents.Contains(nullptr);
}

UAudioComponent* URTSAmbienceSubsystem::CreateAmbienceComponent()
{
	UAudioComponent* const Component = NewObject<UAudioComponent>(M_ComponentOwner);
	if (not IsValid(Component))
	{
		RTSFunctionLibrary::ReportError(TEXT("URTSAmbienceSubsystem: failed to create an ambience audio component."));
		return nullptr;
	}
	Component->bAutoActivate = false;
	Component->bAutoDestroy = false;
	Component->bStopWhenOwnerDestroyed = true;
	// 2D: without spatialization the engine also ignores an attenuation asset set on the sound, so the ambience is the
	// same wherever the camera is and at every zoom.
	Component->bAllowSpatialization = false;
	// Not a UI sound: the ambience pauses with the game, together with the timers that drive it.
	Component->SetUISound(false);
	Component->bSuppressSubtitles = true;
	Component->SoundClassOverride = M_SoundClass;
	// Never culled for a free voice, however big the fight: always-play outranks every priority 100 explosion.
	Component->bOverridePriority = true;
	Component->Priority = RTSAmbience::MaxVoicePriority;
	Component->bAlwaysPlay = true;
	if (USceneComponent* const Root = M_ComponentOwner->GetRootComponent())
	{
		Component->SetupAttachment(Root);
	}
	Component->RegisterComponent();
	Component->OnAudioFinishedNative.AddUObject(this, &URTSAmbienceSubsystem::HandleAudioFinished);
	return Component;
}

void URTSAmbienceSubsystem::StopAllSounds(const float FadeOutSeconds)
{
	// Before the components stop: their finished callbacks must not start the next track.
	M_Bed.bM_IsRunning = false;
	ClearTimers();
	for (UAudioComponent* Component : M_BedComponents)
	{
		if (not IsValid(Component) || not Component->IsPlaying())
		{
			continue;
		}
		if (FadeOutSeconds > 0.f)
		{
			Component->FadeOut(FadeOutSeconds, 0.f);
			continue;
		}
		Component->Stop();
	}
	for (UAudioComponent* Component : M_OneShotComponents)
	{
		if (not IsValid(Component) || not Component->IsPlaying())
		{
			continue;
		}
		if (FadeOutSeconds > 0.f)
		{
			Component->FadeOut(FMath::Min(FadeOutSeconds, RTSAmbience::OneShotFadeOutSeconds), 0.f);
			continue;
		}
		Component->Stop();
	}
}

void URTSAmbienceSubsystem::ClearTimers()
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	FTimerManager& TimerManager = World->GetTimerManager();
	TimerManager.ClearTimer(M_Bed.M_NextTrackTimer);
	for (FTimerHandle& OneShotTimer : M_OneShotTimers)
	{
		TimerManager.ClearTimer(OneShotTimer);
	}
}

// ------------------------------- Bed ------------------------------- //

void URTSAmbienceSubsystem::StartBed()
{
	M_Bed = FRTSAmbienceBedState();
	if (not GetIsValidData())
	{
		return;
	}
	for (int32 TrackIndex = 0; TrackIndex < M_Data->BedTracks.Num(); ++TrackIndex)
	{
		if (IsValid(M_Data->BedTracks[TrackIndex]))
		{
			M_Bed.M_PlayableTracks.Add(TrackIndex);
		}
	}
	if (M_Bed.M_PlayableTracks.IsEmpty())
	{
		UE_LOG(LogRTSAmbience, Display, TEXT("%s has no bed tracks; only its loose sounds play."), *M_Data->GetName());
		return;
	}
	M_Bed.bM_IsRunning = true;
	PlayBedTrack(0, M_Data->BedFadeInSeconds);
}

void URTSAmbienceSubsystem::PlayBedTrack(const int32 PlaylistPosition, const float FadeInSeconds)
{
	USoundBase* const Track = GetBedTrackAt(PlaylistPosition);
	const UWorld* const World = GetWorld();
	if (not IsValid(Track) || not IsValid(World) || M_BedComponents.Num() < RTSAmbience::BedComponentCount)
	{
		return;
	}
	const bool bIsFirstTrack = M_Bed.M_PlaylistPosition == INDEX_NONE;
	const int32 IncomingSlot = bIsFirstTrack ? 0 : 1 - M_Bed.M_ActiveSlot;
	UAudioComponent* const Outgoing = bIsFirstTrack ? nullptr : M_BedComponents[M_Bed.M_ActiveSlot].Get();
	UAudioComponent* const Incoming = M_BedComponents[IncomingSlot];
	if (not IsValid(Incoming))
	{
		return;
	}
	// Stopped while it is still the inactive slot, so its finished callback is not read as "the track ended early".
	Incoming->Stop();
	M_Bed.M_ActiveSlot = IncomingSlot;
	M_Bed.M_PlaylistPosition = PlaylistPosition;
	M_Bed.M_TrackStartTime = World->GetTimeSeconds();
	if (IsValid(Outgoing) && Outgoing->IsPlaying())
	{
		Outgoing->FadeOut(FMath::Max(FadeInSeconds, RTSAmbience::RecoverFadeInSeconds), 0.f);
	}
	Incoming->SetSound(Track);
	Incoming->SetVolumeMultiplier(M_Data->BedVolume);
	Incoming->SetPitchMultiplier(1.f);
	if (FadeInSeconds > 0.f)
	{
		Incoming->FadeIn(FadeInSeconds, 1.f);
	}
	else
	{
		Incoming->Play();
	}
	UE_LOG(LogRTSAmbience, Display, TEXT("Bed track %d/%d: %s (fade %.1f s)."), PlaylistPosition + 1,
	       M_Bed.M_PlayableTracks.Num(), *Track->GetName(), FadeInSeconds);
	ScheduleNextBedTrack(*Track);
}

void URTSAmbienceSubsystem::ScheduleNextBedTrack(const USoundBase& Track)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const bool bIsOnlyTrack = M_Bed.M_PlayableTracks.Num() == 1;
	if (bIsOnlyTrack && Track.IsLooping())
	{
		// A single looping asset loops seamlessly by itself.
		return;
	}
	const float TrackSeconds = GetBedTrackSeconds(Track);
	if (TrackSeconds <= 0.f)
	{
		RTSFunctionLibrary::ReportError(TEXT("URTSAmbienceSubsystem: bed track ") + Track.GetName() + TEXT(" of ")
			+ GetNameSafe(M_Data) + TEXT(" loops forever, so the tracks after it never play. Remove its Looping node or "
				"use it as the only track."));
		return;
	}
	const USoundBase* const NextTrack = GetBedTrackAt(GetNextPlaylistPosition());
	const float Crossfade = IsValid(NextTrack)
		? FMath::Min(GetCrossfadeSeconds(Track), GetCrossfadeSeconds(*NextTrack))
		: GetCrossfadeSeconds(Track);
	const float SecondsToNextTrack = FMath::Max(TrackSeconds - Crossfade, RTSAmbience::MinSecondsToNextTrack);
	World->GetTimerManager().SetTimer(M_Bed.M_NextTrackTimer, this, &URTSAmbienceSubsystem::HandleNextBedTrackDue,
	                                  SecondsToNextTrack, false);
}

void URTSAmbienceSubsystem::HandleNextBedTrackDue()
{
	if (not M_Bed.bM_IsRunning || not GetIsValidData())
	{
		return;
	}
	const int32 NextPosition = GetNextPlaylistPosition();
	const USoundBase* const CurrentTrack = GetBedTrackAt(M_Bed.M_PlaylistPosition);
	const USoundBase* const NextTrack = GetBedTrackAt(NextPosition);
	if (not IsValid(CurrentTrack) || not IsValid(NextTrack))
	{
		return;
	}
	PlayBedTrack(NextPosition, FMath::Min(GetCrossfadeSeconds(*CurrentTrack), GetCrossfadeSeconds(*NextTrack)));
}

void URTSAmbienceSubsystem::HandleBedTrackEndedEarly()
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	World->GetTimerManager().ClearTimer(M_Bed.M_NextTrackTimer);
	const double PlayedSeconds = World->GetTimeSeconds() - M_Bed.M_TrackStartTime;
	if (PlayedSeconds >= RTSAmbience::CulledTrackSeconds)
	{
		// Ended before its crossfade was due (time dilation, a cue shorter than its reported length): carry on at once.
		PlayBedTrack(GetNextPlaylistPosition(), RTSAmbience::RecoverFadeInSeconds);
		return;
	}
	// The engine ends a silent non-looping sound right away (Ambience volume at zero, class muted for a capture).
	// Try the same track again after a pause instead of racing through the playlist.
	UE_LOG(LogRTSAmbience, Verbose, TEXT("Bed track ended after %.2f s (silent?); retrying in %.0f s."), PlayedSeconds,
	       RTSAmbience::CulledTrackRetrySeconds);
	FTimerDelegate RetryDelegate = FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (M_Bed.bM_IsRunning && IsValid(M_Data))
		{
			PlayBedTrack(M_Bed.M_PlaylistPosition, RTSAmbience::RecoverFadeInSeconds);
		}
	});
	World->GetTimerManager().SetTimer(M_Bed.M_NextTrackTimer, RetryDelegate, RTSAmbience::CulledTrackRetrySeconds,
	                                  false);
}

void URTSAmbienceSubsystem::HandleAudioFinished(UAudioComponent* FinishedComponent)
{
	if (not M_Bed.bM_IsRunning || M_Bed.M_PlaylistPosition == INDEX_NONE)
	{
		return;
	}
	// A world that ends stops every component before this subsystem is told; nothing may start then.
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || World->bIsTearingDown || not IsValid(M_ComponentOwner)
		|| M_ComponentOwner->IsActorBeingDestroyed())
	{
		return;
	}
	// Only the track that should still be playing matters; the faded-out track and the loose sounds end by design.
	if (not M_BedComponents.IsValidIndex(M_Bed.M_ActiveSlot) || M_BedComponents[M_Bed.M_ActiveSlot] != FinishedComponent)
	{
		return;
	}
	HandleBedTrackEndedEarly();
}

float URTSAmbienceSubsystem::GetBedTrackSeconds(const USoundBase& Track) const
{
	// A looping wave still knows how long one pass is; in a playlist it plays one pass and hands over.
	if (const USoundWave* const Wave = Cast<USoundWave>(&Track))
	{
		return Wave->Duration;
	}
	return Track.IsLooping() ? 0.f : Track.GetDuration();
}

float URTSAmbienceSubsystem::GetCrossfadeSeconds(const USoundBase& Track) const
{
	const float ConfiguredSeconds = IsValid(M_Data) ? M_Data->BedCrossfadeSeconds : 0.f;
	const float TrackSeconds = GetBedTrackSeconds(Track);
	if (TrackSeconds <= 0.f)
	{
		return ConfiguredSeconds;
	}
	return FMath::Min(ConfiguredSeconds, TrackSeconds * RTSAmbience::MaxCrossfadeTrackFraction);
}

int32 URTSAmbienceSubsystem::GetNextPlaylistPosition() const
{
	const int32 TrackCount = M_Bed.M_PlayableTracks.Num();
	if (TrackCount == 0)
	{
		return INDEX_NONE;
	}
	return (FMath::Max(M_Bed.M_PlaylistPosition, 0) + 1) % TrackCount;
}

USoundBase* URTSAmbienceSubsystem::GetBedTrackAt(const int32 PlaylistPosition) const
{
	if (not IsValid(M_Data) || not M_Bed.M_PlayableTracks.IsValidIndex(PlaylistPosition))
	{
		return nullptr;
	}
	const int32 TrackIndex = M_Bed.M_PlayableTracks[PlaylistPosition];
	// The asset can be edited while playing in the editor.
	return M_Data->BedTracks.IsValidIndex(TrackIndex) ? M_Data->BedTracks[TrackIndex].Get() : nullptr;
}

// ------------------------------- One shots ------------------------------- //

void URTSAmbienceSubsystem::StartOneShots()
{
	if (not GetIsValidData())
	{
		return;
	}
	const int32 GroupCount = M_Data->OneShotGroups.Num();
	M_OneShotTimers.SetNum(GroupCount);
	M_LastOneShotSoundIndices.Init(INDEX_NONE, GroupCount);
	for (int32 GroupIndex = 0; GroupIndex < GroupCount; ++GroupIndex)
	{
		const FRTSAmbienceOneShotGroup& Group = M_Data->OneShotGroups[GroupIndex];
		for (const TObjectPtr<USoundBase>& Sound : Group.Sounds)
		{
			if (IsValid(Sound) && Sound->IsLooping())
			{
				RTSFunctionLibrary::ReportError(TEXT("URTSAmbienceSubsystem: one-shot ") + Sound->GetName() + TEXT(" of ")
					+ M_Data->GetName() + TEXT(" is set to loop and would never end; it is not played."));
			}
		}
		if (PickOneShotSoundIndex(Group, INDEX_NONE) != INDEX_NONE)
		{
			ScheduleOneShot(GroupIndex, true);
		}
	}
}

void URTSAmbienceSubsystem::ScheduleOneShot(const int32 GroupIndex, const bool bIsFirst)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not IsValid(M_Data) || not M_Data->OneShotGroups.IsValidIndex(GroupIndex)
		|| not M_OneShotTimers.IsValidIndex(GroupIndex))
	{
		return;
	}
	const FFloatInterval& Interval = M_Data->OneShotGroups[GroupIndex].SecondsBetweenSounds;
	const float MinSeconds = FMath::Max(Interval.Min, RTSAmbience::MinOneShotIntervalSeconds);
	const float MaxSeconds = FMath::Max(Interval.Max, MinSeconds);
	float DelaySeconds = FMath::FRandRange(MinSeconds, MaxSeconds);
	if (bIsFirst)
	{
		DelaySeconds *= FMath::FRandRange(RTSAmbience::MinFirstOneShotFraction, 1.f);
	}
	World->GetTimerManager().SetTimer(
		M_OneShotTimers[GroupIndex],
		FTimerDelegate::CreateUObject(this, &URTSAmbienceSubsystem::HandleOneShotDue, GroupIndex),
		DelaySeconds,
		false);
}

void URTSAmbienceSubsystem::HandleOneShotDue(const int32 GroupIndex)
{
	if (not IsValid(M_Data) || not M_Data->OneShotGroups.IsValidIndex(GroupIndex))
	{
		return;
	}
	PlayOneShot(GroupIndex);
	ScheduleOneShot(GroupIndex, false);
}

void URTSAmbienceSubsystem::PlayOneShot(const int32 GroupIndex)
{
	if (not M_OneShotComponents.IsValidIndex(GroupIndex) || not M_LastOneShotSoundIndices.IsValidIndex(GroupIndex))
	{
		return;
	}
	const FRTSAmbienceOneShotGroup& Group = M_Data->OneShotGroups[GroupIndex];
	UAudioComponent* const Component = M_OneShotComponents[GroupIndex];
	if (not IsValid(Component) || Component->IsPlaying())
	{
		UE_LOG(LogRTSAmbience, Verbose, TEXT("One-shot group %s skipped: its last sound still plays."),
		       *Group.GroupName.ToString());
		return;
	}
	if (GetNumPlayingOneShots() >= M_Data->MaxSimultaneousOneShots)
	{
		UE_LOG(LogRTSAmbience, Verbose, TEXT("One-shot group %s skipped: %d loose sounds already play."),
		       *Group.GroupName.ToString(), M_Data->MaxSimultaneousOneShots);
		return;
	}
	const int32 SoundIndex = PickOneShotSoundIndex(Group, M_LastOneShotSoundIndices[GroupIndex]);
	if (SoundIndex == INDEX_NONE)
	{
		return;
	}
	M_LastOneShotSoundIndices[GroupIndex] = SoundIndex;
	const float Volume = FMath::FRandRange(Group.Volume.Min, FMath::Max(Group.Volume.Min, Group.Volume.Max));
	const float Pitch = FMath::FRandRange(Group.Pitch.Min, FMath::Max(Group.Pitch.Min, Group.Pitch.Max));
	Component->SetSound(Group.Sounds[SoundIndex]);
	Component->SetVolumeMultiplier(Volume);
	Component->SetPitchMultiplier(Pitch);
	Component->Play();
	UE_LOG(LogRTSAmbience, Verbose, TEXT("One-shot group %s: %s, volume %.2f, pitch %.2f."),
	       *Group.GroupName.ToString(), *GetNameSafe(Group.Sounds[SoundIndex]), Volume, Pitch);
}

int32 URTSAmbienceSubsystem::PickOneShotSoundIndex(const FRTSAmbienceOneShotGroup& Group,
                                                   const int32 LastSoundIndex) const
{
	TArray<int32, TInlineAllocator<16>> PlayableIndices;
	for (int32 SoundIndex = 0; SoundIndex < Group.Sounds.Num(); ++SoundIndex)
	{
		const USoundBase* const Sound = Group.Sounds[SoundIndex];
		if (IsValid(Sound) && not Sound->IsLooping())
		{
			PlayableIndices.Add(SoundIndex);
		}
	}
	if (PlayableIndices.IsEmpty())
	{
		return INDEX_NONE;
	}
	// With more than one sound the one played last sits out; with one sound it repeats.
	if (PlayableIndices.Num() > 1)
	{
		PlayableIndices.Remove(LastSoundIndex);
	}
	return PlayableIndices[FMath::RandRange(0, PlayableIndices.Num() - 1)];
}

int32 URTSAmbienceSubsystem::GetNumPlayingOneShots() const
{
	int32 PlayingCount = 0;
	for (const UAudioComponent* Component : M_OneShotComponents)
	{
		PlayingCount += IsValid(Component) && Component->IsPlaying() ? 1 : 0;
	}
	return PlayingCount;
}
