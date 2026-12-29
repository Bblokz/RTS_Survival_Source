// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Player/PlayerAudioController/PlayerAudioController.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerStart.h"
#include "RTS_Survival/Game/Net/Smoke/M3/RTSOwnerSmoke.h"
#include "RTS_Survival/Game/Net/Players/RTSControllerBinding.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "RTS_Survival/Audio/RTSNoticeRouting.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "PCGCommon.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundEffectSource.h"
#include "RTS_Survival/Audio/Pooling/RTSPooledAudio.h"
#include "RTS_Survival/Audio/Settings/RTSSpatialAudioSettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Audio/RTSVoiceLineHelpers/RTS_VoiceLineHelpers.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
UPlayerAudioController::UPlayerAudioController()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}
#include "RTS_Survival/Game/Net/Players/RTSLocalAudio.inl"
void UPlayerAudioController::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	if (bM_RemoteAudio)
	{
		return;
	}
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Tick_UpdateSpatialAudioPool(DeltaTime);
	Tick_UpdateOffMapAbilityAudioPool(DeltaTime);
}
#include "RTS_Survival/Player/PlayerAudioController/PlayerAudioController_PlayVoiceLine.inl"
void UPlayerAudioController::PlayCustomOneShot2DSound(TObjectPtr<USoundBase> Sound)
{
	if (bM_RemoteAudio)
	{
		return;
	}
	if (not IsValid(Sound))
	{
		return;
	}
	// todo create 2d sound that auto destroys and play the sound on that component.
	
}
void UPlayerAudioController::PlayOffMapAbilitySound(USoundBase* Sound)
{
	if (bM_RemoteAudio)
	{
		return;
	}
	if (not IsValid(Sound))
	{
		return;
	}
	UAudioComponent* AudioComponent = AcquireOffMapAbilityAudioComponent();
	if (not IsValid(AudioComponent))
	{
		DebugAudioController(TEXT("Off-map ability audio pool exhausted."));
		return;
	}
	ConfigureOffMapAbilityAudioComponent(AudioComponent, Sound);
	PlayConfiguredOffMapAbilityAudioComponent(AudioComponent);
}
float UPlayerAudioController::PlayAnnouncerVoiceLine(const EAnnouncerVoiceLineType Type,
                                                     const bool bQueueIfNotPlayed,
                                                     const bool InterruptRegularVoiceLines)
{
	if (bM_RemoteAudio)
	{
		return 0.f;
	}
	RTSNoticeRouting::Count(GetWorld(), TEXT("Announcer"));
	const bool bIsCustomLine = Type == EAnnouncerVoiceLineType::Custom;
	if (bIsCustomLine)
	{
		RTSFunctionLibrary::ReportError(
			"PlayerAudioController is asked to play a custom line using the wrong function: "
			"PlayAnnouncerVoiceLine. Use PlayCustomAnnouncerVoiceLine instead.");
		return 0;
	}
	if (bM_SuppressRegularVoiceLines)
	{
		return 0 ;
	}
	if (GetHasToPlayAnnouncerLineAs2DSound(Type))
	{
		PlayAnnouncerLineAs2DSound(Type);
		return 0 ;
	}
	if (not GetIsValidVoiceLineAudioComp())
	{
		RTSFunctionLibrary::ReportError(
			"PlayerAudioController cannot play announcer voice lines without a valid voice line audio component.");
		return 0;
	}
	USoundBase* VoiceLine = GetAnnouncerVoiceLineFromType(Type);
	const float Duration = IsValid(VoiceLine) ? VoiceLine->GetDuration() : 0.f;
	UWorld* World = GetWorld();
	if (not IsValid(World) || not IsValid(VoiceLine))
	{
		return Duration;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	// if same type as last and on cooldown; do not spam the player.
	if (IsSameAnnouncerVoiceLineAsPrevious(Type) && IsAnnouncerVoiceLineOnCooldown(Type, Now))
	{
		DebugAudioController("Announcer Voiceline of same type is on cooldown.");
		return  Duration;
	}
	// If a current announcer voice line is playing then do not play nor queue.
	if (M_CurrentVoiceLineState.IsCurrentVoiceLineAnnouncerVoiceLine())
	{
		if (bQueueIfNotPlayed)
		{
			QueueAnnouncerLineIfNoAnnouncerLineIsQueued(Type, VoiceLine);
		}
		return Duration;
	}
	if (M_CurrentVoiceLineState.IsCurrentVoiceLineRTSVoiceLine())
	{
		if (InterruptRegularVoiceLines)
		{
			// Interrupt regular voice line.
			M_VoiceLineAudioComponent->Stop();
			// Make sure the rts voice line enum is erased from state.
			M_CurrentVoiceLineState.Reset();
		}
		else
		{
			if (bQueueIfNotPlayed)
			{
				QueueAnnouncerLineIfNoAnnouncerLineIsQueued(Type, VoiceLine);
			}
			return Duration;
		}
	}
	// Global per-type cooldown for non-custom announcer lines.
	if (IsAnnouncerVoiceLineOnCooldown(Type, Now))
	{
		if (bQueueIfNotPlayed)
		{
			QueueAnnouncerLineIfNoAnnouncerLineIsQueued(Type, VoiceLine);
		}
		return Duration;
	}
	// Record that this is now the “current” line
	M_CurrentVoiceLineState.SetCurrentVoiceLineAsAnnouncerVoiceLine(Type);
	// Calculate its full block‐out time
	const float NextAllowedTime = GetAnnouncerVoiceLineEndTimeAfterCooldown(Type, VoiceLine, Now);
	M_AnnouncerPlayCooldownEndTimes.Add(Type, NextAllowedTime);
	// Fire it off
	M_VoiceLineAudioComponent->SetSound(VoiceLine);
	M_VoiceLineAudioComponent->Play();
	return Duration;
}
void UPlayerAudioController::PlayCustomAnnouncerVoiceLine(
	USoundBase* CustomVoiceLineSound,
	const bool bQueueIfNotPlayed)
{
	if (bM_RemoteAudio)
	{
		return;
	}
	if (not GetIsValidVoiceLineAudioComp() || not IsValid(CustomVoiceLineSound))
	{
		return;
	}
	// If a custom announcer voice line is playing then do not play; optionally queue one extra custom line.
	if (M_CurrentVoiceLineState.IsCurrentCustomAnnouncerVoiceLine())
	{
		if (not bQueueIfNotPlayed)
		{
			return;
		}
		if (M_QueuedAnnouncerVoiceLineEntry.IsCustomVoiceLine())
		{
			RTSFunctionLibrary::ReportError(
				"Custom announcer voice line will be lost! There is already a custom line queued "
				"and so the extra line that comes up now and is attempted to be queued will be lost!");
			return;
		}
		QueueAnnouncerLineIfNoAnnouncerLineIsQueued(EAnnouncerVoiceLineType::Custom, CustomVoiceLineSound);
		return;
	}
	// Interrupt any regular announcer or RTS voice lines.
	if (M_VoiceLineAudioComponent->IsPlaying())
	{
		M_VoiceLineAudioComponent->Stop();
	}
	M_CurrentVoiceLineState.Reset();

	M_VoiceLineAudioComponent->SetSound(CustomVoiceLineSound);
	M_VoiceLinePlaybackWave.Reset();
	M_VoiceLinePlaybackSeconds = -1.0f;
	M_VoiceLineAudioComponent->Play();

	// Record that this is now the “current” line.
	M_CurrentVoiceLineState.SetCurrentVoiceLineAsAnnouncerVoiceLine(EAnnouncerVoiceLineType::Custom);
}

void UPlayerAudioController::StopCustomAnnouncerVoiceLine(const USoundBase* CustomVoiceLineSound)
{
	if (CustomVoiceLineSound == nullptr || not GetIsValidVoiceLineAudioComp())
	{
		return;
	}
	if (M_QueuedAnnouncerVoiceLineEntry.IsQueuedLineACustomAnnouncerLine()
		&& M_QueuedAnnouncerVoiceLineEntry.VoiceLine == CustomVoiceLineSound)
	{
		M_QueuedAnnouncerVoiceLineEntry.Reset();
	}
	if (not M_CurrentVoiceLineState.IsCurrentCustomAnnouncerVoiceLine()
		|| M_VoiceLineAudioComponent->GetSound() != CustomVoiceLineSound)
	{
		return;
	}
	M_CurrentVoiceLineState.Reset();
	M_VoiceLineAudioComponent->Stop();
}

void UPlayerAudioController::SetSuppressRegularVoiceLines(const bool bSuppress)
{
	if (bM_SuppressRegularVoiceLines == bSuppress)
	{
		return;
	}

	bM_SuppressRegularVoiceLines = bSuppress;

	if (not bM_SuppressRegularVoiceLines)
	{
		return;
	}

	M_QueuedVoiceLineEntry.Reset();
	if (not M_QueuedAnnouncerVoiceLineEntry.IsCustomVoiceLine())
	{
		M_QueuedAnnouncerVoiceLineEntry.Reset();
	}

	if (M_CurrentVoiceLineState.IsCurrentCustomAnnouncerVoiceLine())
	{
		return;
	}

	if (not GetIsValidVoiceLineAudioComp())
	{
		return;
	}

	if (M_VoiceLineAudioComponent->IsPlaying())
	{
		M_VoiceLineAudioComponent->Stop();
	}
	M_CurrentVoiceLineState.Reset();
}

UAudioComponent* UPlayerAudioController::PlaySpatialVoiceLine(
	const AActor* PrimarySelectedUnit,
	ERTSVoiceLine VoiceLineType,
	const FVector& Location, const bool bIgnorePlayerCooldown)
{
	RTSNoticeRouting::Count(GetWorld(), TEXT("Spatial"));
	if (VoiceLineType == ERTSVoiceLine::None)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Attempted to play None as spatial voice line"));
		return nullptr;
	}
	if (bM_SuppressRegularVoiceLines)
	{
		return nullptr;
	}

	ERTSVoiceLineUnitType UnitType;
	if (not GetValidVoiceLineTypeForUnit(PrimarySelectedUnit, UnitType))
	{
		if constexpr (DeveloperSettings::Debugging::GAudioController_Compile_DebugSymbols)
		{
			const FString UnitTypeString = UEnum::GetValueAsString(UnitType);
			const FString VoiceLineTypeString = UEnum::GetValueAsString(VoiceLineType);
			DrawDebugString(GetWorld(), Location + FVector(0.f, 0.f, 500.f),
			                FText::FromString("Cannot play audio: " + VoiceLineTypeString +
				                " for unit type: " + UnitTypeString).ToString() + "\n missing voice line type data.",
			                nullptr, FColor::Red, 15.f, false, 2);
		}
		return nullptr;
	}

	// We do not care about force play when playing spatial voice lines.
	bool bForcePlayDummy = false;
	AdjustVoiceLineForCombatSituation(PrimarySelectedUnit, VoiceLineType, UnitType, bForcePlayDummy);

	const float Now = GetWorld()->GetTimeSeconds();
	if (not bIgnorePlayerCooldown)
	{
		const float NextAllowed = M_SpatialCooldownEndTimes.FindRef(VoiceLineType);
		if (Now < NextAllowed)
		{
			DebugAudioController("Spatial audio on Player-Cooldown, type:" + UEnum::GetValueAsString(VoiceLineType));
			return nullptr; // still cooling down for this line type
		}
	}

	// Determine the cooldown for this line type:
	// 1) Check per-type overrides in DeveloperSettings::GamePlay::Audio::SpatialVoiceLineCooldowns.
	const float* const CustomCooldownPtr =
		DeveloperSettings::GamePlay::Audio::SpatialVoiceLineCooldowns.Find(VoiceLineType);

	// 2) Fall back to CoolDownBetweenSpatialAudioOfSameType if no entry is found.
	const float SpatialCooldown = CustomCooldownPtr != nullptr
		                              ? *CustomCooldownPtr
		                              : DeveloperSettings::GamePlay::Audio::CoolDownBetweenSpatialAudioOfSameType;

	M_SpatialCooldownEndTimes.Add(
		VoiceLineType,
		Now + SpatialCooldown
	);


	USoundBase* Line = GetVoiceLineFromTypes(UnitType, VoiceLineType);
	if (not IsValid(Line))
	{
		return nullptr;
	}
	return SpawnSpatialVoiceLineOneShot(Line, Location, PrimarySelectedUnit, bIgnorePlayerCooldown);
}


bool UPlayerAudioController::GetHasVoiceLine(const AActor* Unit, const ERTSVoiceLine VoiceLineType) const
{
	ERTSVoiceLineUnitType UnitType = ERTSVoiceLineUnitType::None;
	// The look for the voice of a unit reports an error for these two.
	const bool bIsUnit = IsValid(Unit) && IsValid(Unit->FindComponentByClass<URTSComponent>());
	if (not bIsUnit || not GetValidVoiceLineTypeForUnit(Unit, UnitType))
	{
		return false;
	}
	const FUnitVoiceLinesData* const UnitData = M_UnitVoiceLineData.Find(UnitType);
	const FVoiceLineData* const Line = UnitData != nullptr ? UnitData->VoiceLines.Find(VoiceLineType) : nullptr;
	// Entries whose sound is gone cost an error report each.
	return Line != nullptr && not Line->VoiceLines.IsEmpty() &&
		not Line->VoiceLines.ContainsByPredicate([](const USoundBase* const Sound) { return not IsValid(Sound); });
}

USoundBase* UPlayerAudioController::GetNextVoiceLine(
	const ERTSVoiceLineUnitType UnitType,
	const ERTSVoiceLine VoiceLineType)
{
	// 1) Ensure we have data for this unit type
	if (!M_UnitVoiceLineData.Contains(UnitType))
	{
		OnCannotFindUnitType(UnitType, VoiceLineType);
		return nullptr;
	}

	// 2) Grab the real FVoiceLineData in the map
	FUnitVoiceLinesData& UnitData = M_UnitVoiceLineData[UnitType];
	FVoiceLineData* VoiceLinesPtr = nullptr;
	if (!UnitData.GetVoiceLinesForType(VoiceLineType, VoiceLinesPtr))
	{
		return nullptr;
	}

	// 3) Calling GetVoiceLine() advances the internal index and returns the asset
	if (FRTSStartGate::Matches && VoiceLinesPtr->VoiceLines.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Empty VoiceLine array! In FVoiceLineData::GetVoiceLine() unit=%s cue=%s"),
			*UEnum::GetValueAsString(UnitType), *UEnum::GetValueAsString(VoiceLineType)));
		return nullptr;
	}
	return VoiceLinesPtr->GetVoiceLine();
}

void UPlayerAudioController::InitPlayerAudioPauseTimes(const TMap<ERTSVoiceLine, float> ExtraPauseTimes,
                                                       USoundConcurrency* VoiceLineSpatialConcurrency,
                                                       USoundAttenuation*
                                                       VoiceLineSpatialAttenuation,
                                                       const TMap<EAnnouncerVoiceLineType, float> PauseTimesAnnouncer)
{
	M_AudioPauseTimes = ExtraPauseTimes;
	M_VoiceLineAttenuationSettings = VoiceLineSpatialAttenuation;
	M_VoiceLineConcurrencySettings = VoiceLineSpatialConcurrency;
	// Announcer: PauseTimesAnnouncer holds the designer "extra pause" per type.
	M_AnnouncerExtraPauseTimes = PauseTimesAnnouncer;
	M_AnnouncerPlayCooldownEndTimes.Reset();
}

#include "RTS_Survival/Game/Net/Players/RTSGuestVoice.inl"

void UPlayerAudioController::InitUnitVoiceLine(const FRTSVoiceLineSettings NewUnitVoiceLines)
{
	if (M_UnitVoiceLineData.Contains(NewUnitVoiceLines.VoiceLineType))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Duplicate InitUnitVoiceLine for type: ") +
			UEnum::GetValueAsString(NewUnitVoiceLines.VoiceLineType));
		return;
	}

	FUnitVoiceLinesData Data;
	Data.UnitVoiceLineType = NewUnitVoiceLines.VoiceLineType;
	Data.VoiceLines = NewUnitVoiceLines.VoiceLines;
	M_UnitVoiceLineData.Add(NewUnitVoiceLines.VoiceLineType, MoveTemp(Data));
}

void UPlayerAudioController::InitAnnouncerVoiceLines(const FAnnouncerVoiceLineData AnnouncerVoiceLines)
{
	M_AnnouncerVoiceLineData = AnnouncerVoiceLines;
}


void UPlayerAudioController::PlayAudio(USoundBase* VoiceLine,
                                       const ERTSVoiceLine VoiceLineType,
                                       const bool bForcePlay, bool bQueueIfNotPlayed)
{
	if (not GetIsValidVoiceLineAudioComp() || !IsValid(VoiceLine) || !GetWorld())
	{
		return;
	}
	const bool bIsPlayingAnnouncer = M_CurrentVoiceLineState.IsCurrentVoiceLineAnnouncerVoiceLine();
	if (bIsPlayingAnnouncer)
	{
		// Do not play nor queue.
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();

	// If same type as last and on cooldown; regardless of force play do not spam the player!
	if (IsSameRTSVoiceLineAsPrevious(VoiceLineType) && IsRTSVoiceLineOnCooldown(Now))
	{
		DebugAudioController("Voiceline of same type is on cooldown.");
		return;
	}
	// If not forced, bail out if still playing anything
	if (!bForcePlay)
	{
		if (IsRTSVoiceLineOnCooldown(Now))
		{
			// Check if we want to queue the line to play after the current one finishes.
			if (bQueueIfNotPlayed)
			{
				// Only queues if no announcer line is queued.
				QueueVoiceLine(VoiceLine, VoiceLineType, bForcePlay);
			}
			return;
		}
	}
	else
	{
		// Force‐play: interrupt whatever's playing now
		if (M_VoiceLineAudioComponent->IsPlaying())
		{
			M_VoiceLineAudioComponent->Stop();
			// clean up previous state
			M_CurrentVoiceLineState.Reset();
		}
	}

	// Record that this is now the “current” line
	M_CurrentVoiceLineState.SetCurrentVoiceLineAsRTSVoiceLine(VoiceLineType);

	// Calculate its full block‐out time
	const float Duration = GetRTSVoiceLineEndTimeAfterCooldown(VoiceLineType, VoiceLine, Now);
	M_VoiceLineCooldownEndTime = Duration;

	// Fire it off
	M_VoiceLineAudioComponent->SetSound(VoiceLine);
	M_VoiceLineAudioComponent->Play();
}

void UPlayerAudioController::HandleAudioFinished()
{
	M_CurrentVoiceLineState.Reset();
	if (M_QueuedAnnouncerVoiceLineEntry.IsValid())
	{
		if (M_QueuedAnnouncerVoiceLineEntry.IsCustomVoiceLine())
		{
			PlayCustomAnnouncerVoiceLine(M_QueuedAnnouncerVoiceLineEntry.VoiceLine, false);
		}
		else
		{
			PlayAnnouncerVoiceLine(
				M_QueuedAnnouncerVoiceLineEntry.VoiceLineType, false, true);
		}
		M_QueuedAnnouncerVoiceLineEntry.Reset();
		return;
	}
	if (not M_QueuedVoiceLineEntry.IsValid())
	{
		return;
	}
	PlayAudio(
		M_QueuedVoiceLineEntry.VoiceLine,
		M_QueuedVoiceLineEntry.VoiceLineType,
		M_QueuedVoiceLineEntry.bForcePlay,
		/*bQueueIfNotPlayed=*/ false
	);
	M_QueuedVoiceLineEntry.Reset();
}

void UPlayerAudioController::QueueVoiceLine(
	USoundBase* VoiceLine,
	const ERTSVoiceLine VoiceLineType,
	const bool bForcePlay
)
{
	if (M_QueuedAnnouncerVoiceLineEntry.IsValid())
	{
		DebugAudioController("Did not queue regular voice line as announcer is queued!");
		return;
	}
	M_QueuedVoiceLineEntry.VoiceLine = VoiceLine;
	M_QueuedVoiceLineEntry.VoiceLineType = VoiceLineType;
	M_QueuedVoiceLineEntry.bForcePlay = bForcePlay;
	DebugAudioController(TEXT("Queued voice line for later playback"));
}

bool UPlayerAudioController::GetIsValidVoiceLineAudioComp() const
{
	if (IsValid(M_VoiceLineAudioComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("No valid voice line audio component on player audio controller!"
		"\n See: UPlayerAudioController::GetIsValidVoiceLineAudioComp() for more details.");
	return false;
}

float UPlayerAudioController::GetVoiceLinePlaybackSeconds(const USoundBase* VoiceLine) const
{
	constexpr float NotPlaying = -1.0f;
	if (VoiceLine == nullptr || not GetIsValidVoiceLineAudioComp())
	{
		return NotPlaying;
	}
	if (not M_VoiceLineAudioComponent->IsPlaying() || M_VoiceLineAudioComponent->Sound != VoiceLine)
	{
		return NotPlaying;
	}
	// Positions are reported per sound wave; a sound cue never matches and gets no timed subtitle.
	if (M_VoiceLinePlaybackWave.Get() != VoiceLine)
	{
		return NotPlaying;
	}
	return M_VoiceLinePlaybackSeconds;
}

void UPlayerAudioController::OnVoiceLinePlaybackPercent(const UAudioComponent* AudioComponent,
                                                        const USoundWave* PlayingSoundWave,
                                                        const float PlaybackPercent)
{
	if (PlayingSoundWave == nullptr)
	{
		return;
	}
	M_VoiceLinePlaybackWave = PlayingSoundWave;
	M_VoiceLinePlaybackSeconds = PlaybackPercent * PlayingSoundWave->Duration;
}


float UPlayerAudioController::GetRTSVoiceLineEndTimeAfterCooldown(const ERTSVoiceLine VoiceLineType,
                                                                  const USoundBase* ValidVoiceLine,
                                                                  const float Now) const
{
	const float Duration = ValidVoiceLine->GetDuration();
	const float ExtraPause = M_AudioPauseTimes.FindRef(VoiceLineType);
	return Now + Duration + ExtraPause;
}

float UPlayerAudioController::GetAnnouncerVoiceLineEndTimeAfterCooldown(
	const EAnnouncerVoiceLineType VoiceLineType,
	const USoundBase* ValidVoiceLine,
	const float Now) const
{
	const float Duration = ValidVoiceLine != nullptr ? ValidVoiceLine->GetDuration() : 0.0f;
	const float ExtraPause = M_AnnouncerExtraPauseTimes.FindRef(VoiceLineType);
	return Now + Duration + ExtraPause;
}


bool UPlayerAudioController::GetValidVoiceLineTypeForUnit(
	const AActor* PrimarySelectedUnit,
	ERTSVoiceLineUnitType& OutVoiceLineUnitType)
{
	if (!IsValid(PrimarySelectedUnit))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Invalid primary unit provided for GetValidVoiceLine"));
		return false;
	}

	if (PDUnits::GetIsOfGrowth(PrimarySelectedUnit))
	{
		// Creatures do not speak.
		OutVoiceLineUnitType = ERTSVoiceLineUnitType::None;
		return false;
	}

	const auto* RTSComp = PrimarySelectedUnit
		->FindComponentByClass<URTSComponent>();
	if (!IsValid(RTSComp))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Invalid RTSComponent provided for GetValidVoiceLine"));
		return false;
	}

	OutVoiceLineUnitType = RTSComp->GetUnitVoiceLineType();
	// A squad with its own voice (team weapon crews: PAK, FLAK) speaks with it, whatever soldier Blueprint it uses.
	if (const ASquadUnit* const SquadUnit = Cast<ASquadUnit>(PrimarySelectedUnit))
	{
		const ASquadController* const Squad = SquadUnit->GetHasSquadController()
			                                      ? SquadUnit->GetSquadControllerChecked().Get()
			                                      : nullptr;
		const URTSComponent* const SquadRTSComp = IsValid(Squad) ? Squad->FindComponentByClass<URTSComponent>() : nullptr;
		if (IsValid(SquadRTSComp) && SquadRTSComp->GetUnitVoiceLineType() != ERTSVoiceLineUnitType::None)
		{
			OutVoiceLineUnitType = SquadRTSComp->GetUnitVoiceLineType();
		}
	}
	if (OutVoiceLineUnitType == ERTSVoiceLineUnitType::None)
	{
		RTSFunctionLibrary::PrintString("The unit: " + PrimarySelectedUnit->GetName() +
			" has no voice line type set. " +
			"\n Forgot to set the VoiceLineUnitType in the RTSComponent?");
		return false;
	}
	return OutVoiceLineUnitType != ERTSVoiceLineUnitType::None;
}

USoundBase* UPlayerAudioController::GetVoiceLineFromTypes(
	const ERTSVoiceLineUnitType UnitType,
	const ERTSVoiceLine VoiceLineType)
{
	if (!M_UnitVoiceLineData.Contains(UnitType))
	{
		OnCannotFindUnitType(UnitType, VoiceLineType);
		return nullptr;
	}

	FUnitVoiceLinesData& UnitData = M_UnitVoiceLineData[UnitType];
	// Soviet units have few lines of a player's army yet; the rest stays silent.
	if (not UnitData.VoiceLines.Contains(VoiceLineType) && ShieldRailPlayerStart::GetPlaysShieldRails(this))
	{
		return nullptr;
	}
	FVoiceLineData* VoiceLinesPtr = nullptr;
	if (!UnitData.GetVoiceLinesForType(VoiceLineType, VoiceLinesPtr))
	{
		return nullptr;
	}

	if (FRTSStartGate::Matches && VoiceLinesPtr->VoiceLines.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Empty VoiceLine array! In FVoiceLineData::GetVoiceLine() unit=%s cue=%s"),
			*UEnum::GetValueAsString(UnitType), *UEnum::GetValueAsString(VoiceLineType)));
		return nullptr;
	}
	return VoiceLinesPtr->GetVoiceLine();
}

USoundBase* UPlayerAudioController::GetAnnouncerVoiceLineFromType(const EAnnouncerVoiceLineType VoiceLineType)
{
	if (VoiceLineType == EAnnouncerVoiceLineType::Custom)
	{
		RTSFunctionLibrary::ReportError(
			"Attempted to find announcer voice line in hasmap for CUSTOM type this is unexpected"
			"as custom voice lines should be provided manually!");
		return nullptr;
	}
	// The player controller Blueprint fills the announcer lines in its BeginPlay; every map boots paused behind the
	// start screen before that (one "GamePaused" request per map), and there is no announcer to play yet.
	if (M_AnnouncerVoiceLineData.VoiceLines.IsEmpty())
	{
		return nullptr;
	}
	FVoiceLineData* VoiceLinesPtr = nullptr;
	if (not M_AnnouncerVoiceLineData.GetVoiceLinesForType(VoiceLineType, VoiceLinesPtr))
	{
		return nullptr;
	}
	return VoiceLinesPtr->GetVoiceLine();
}

void UPlayerAudioController::QueueAnnouncerLineIfNoAnnouncerLineIsQueued(const EAnnouncerVoiceLineType VoiceLineType,
                                                                         USoundBase* VoiceLine)
{
	if (M_QueuedAnnouncerVoiceLineEntry.IsValid())
	{
		DebugAudioController("Did not queue announcer voice line as one (announcer line) is already queued!");
		return;
	}
	M_QueuedAnnouncerVoiceLineEntry.VoiceLineType = VoiceLineType;
	M_QueuedAnnouncerVoiceLineEntry.VoiceLine = VoiceLine;
}


void UPlayerAudioController::OnCannotFindUnitType(
	ERTSVoiceLineUnitType UnitType,
	ERTSVoiceLine VoiceLineType)
{
	const FString UnitTypeString = UEnum::GetValueAsString(UnitType);
	const FString VoiceLineTypeString = UEnum::GetValueAsString(VoiceLineType);

	RTSFunctionLibrary::ReportError(
		FString::Printf(
			TEXT("Cannot find data for unit type '%s' while requesting voice line '%s'"),
			*UnitTypeString, *VoiceLineTypeString));
}

bool UPlayerAudioController::IsRTSVoiceLineOnCooldown(const float Now)
{
	if (not GetIsValidVoiceLineAudioComp())
	{
		return false;
	}
	if (Now < M_VoiceLineCooldownEndTime)
	{
		return true;
	}
	return false;
}

bool UPlayerAudioController::IsSameRTSVoiceLineAsPrevious(const ERTSVoiceLine VoiceLineType) const
{
	return M_CurrentVoiceLineState.GetCurrentRTSVoiceLine() == VoiceLineType;
}

bool UPlayerAudioController::IsAnnouncerVoiceLineOnCooldown(
	const EAnnouncerVoiceLineType VoiceLineType,
	const float Now)
{
	if (not GetIsValidVoiceLineAudioComp())
	{
		return false;
	}

	const float* const CooldownEnd = M_AnnouncerPlayCooldownEndTimes.Find(VoiceLineType);
	if (CooldownEnd == nullptr)
	{
		return false;
	}

	return Now < *CooldownEnd;
}

bool UPlayerAudioController::IsSameAnnouncerVoiceLineAsPrevious(const EAnnouncerVoiceLineType VoiceLineType) const
{
	return M_CurrentVoiceLineState.GetCurrentAnnouncerVoiceLine() == VoiceLineType;
}

void UPlayerAudioController::DebugAudioController(const FString& Message) const
{
	if constexpr (DeveloperSettings::Debugging::GAudioController_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(Message, FColor::Blue);
	}
}

void UPlayerAudioController::AdjustVoiceLineForCombatSituation(const AActor* PrimarySelectedUnit,
                                                               ERTSVoiceLine& OutVoiceLineType,
                                                               const ERTSVoiceLineUnitType VoiceLineUnitType,
                                                               bool& OutOverrideForcePlay)
{
	const URTSComponent* RTSComp = PrimarySelectedUnit->FindComponentByClass<URTSComponent>();
	const UHealthComponent* HealthComponent = PrimarySelectedUnit->FindComponentByClass<UHealthComponent>();
	if (not IsValid(RTSComp) || not IsValid(HealthComponent))
	{
		return;
	}
	const bool bIsInCombat = RTSComp->GetIsUnitInCombat();
	const bool bIsDamaged = HealthComponent->GetHealthPercentage() <= 0.8f;
	// For selection voice line use repair request if damaged and not in combat. If in combat use Stressed otherwise
	// use the regular selection voice line.
	if (OutVoiceLineType == ERTSVoiceLine::Select)
	{
		DetermineSelectionVoiceLine(
			VoiceLineUnitType,
			bIsInCombat, bIsDamaged, OutVoiceLineType, OutOverrideForcePlay
		);
		return;
	}
	// For the attack voice line either use regular, excited or stressed depending on damage and combat.
	if (OutVoiceLineType == ERTSVoiceLine::Attack)
	{
		DetermineAttackVoiceLine(bIsInCombat, bIsDamaged, OutVoiceLineType);
		return;
	}
	// If the unit is in combat get the stressed voice line.
	if (bIsInCombat)
	{
		OutVoiceLineType = FRTS_VoiceLineHelpers::GetStressedVoiceLineVersion(OutVoiceLineType);
	}
}

void UPlayerAudioController::AdjustVoiceLineForExpandedNomadic(const AActor* ValidPrimarySelectedUnit,
                                                               ERTSVoiceLine& OutVoiceLineType) const
{
	const ANomadicVehicle* Nomadic = Cast<ANomadicVehicle>(ValidPrimarySelectedUnit);
	if (not IsValid(Nomadic))
	{
		return;
	}
	if (Nomadic->GetNomadicStatus() != ENomadStatus::Truck)
	{
		OutVoiceLineType = ERTSVoiceLine::ExpandedNomadic;
	}
}

void UPlayerAudioController::DetermineSelectionVoiceLine(
	const ERTSVoiceLineUnitType UnitType,
	const bool bIsInCombat,
	const bool bIsDamaged,
	ERTSVoiceLine& OutVoiceLineType,
	bool& OutOverrideForcePlay)
{
	const float Now = GetWorld()->GetTimeSeconds();
	float& WindowStart = M_SelectionWindowStartTimes.FindOrAdd(UnitType);
	int32& Count = M_SelectionCounts.FindOrAdd(UnitType);

	if (not bIsInCombat && bIsDamaged)
	{
		OutVoiceLineType = ERTSVoiceLine::SelectNeedRepairs;
		DebugAudioController(TEXT("Selection: NeedRepairs"));
		return;
	}

	if (bIsInCombat)
	{
		OutVoiceLineType = ERTSVoiceLine::SelectStressed;
		DebugAudioController(TEXT("Selection: Stressed"));
		return;
	}

	// Quick‐select window logic
	if (Now - WindowStart > SelectionAnnoyWindow)
	{
		WindowStart = Now;
		Count = 1;
	}
	else
	{
		++Count;
		if (Count >= SelectionAnnoyThreshold)
		{
			OutVoiceLineType = ERTSVoiceLine::SelectAnnoyed;
			DebugAudioController(TEXT("Selection: Annoyed!"));
			// Force play annoyed voice line!
			OutOverrideForcePlay = true;
			// reset for next cycle
			Count = 0;
			WindowStart = Now;
			return;
		}
	}

	OutVoiceLineType = ERTSVoiceLine::Select;
	DebugAudioController(FString::Printf(TEXT("Selection count %d"), Count));
}

void UPlayerAudioController::DetermineAttackVoiceLine(const bool bIsInCombat, const bool bIsDamaged,
                                                      ERTSVoiceLine& OutVoiceLineType) const
{
	if (bIsInCombat && bIsDamaged)
	{
		DebugAudioController("Unit attack voice line Stressed");
		OutVoiceLineType = ERTSVoiceLine::AttackStressed;
		return;
	}
	if (bIsInCombat)
	{
		DebugAudioController("Unit attack voice line Excited");
		OutVoiceLineType = ERTSVoiceLine::AttackExcited;
	}
}

UAudioComponent* UPlayerAudioController::SpawnSpatialVoiceLineOneShot(
	USoundBase* VoiceLine,
	const FVector& Location,
	const AActor* Owner,
	const bool bIsForceRequest)
{
	if (not IsValid(VoiceLine))
	{
		return nullptr;
	}

	UAudioComponent* AudioComp = AcquirePooledSpatialAudioComponent(bIsForceRequest);
	if (AudioComp == nullptr)
	{
		// For non-forced requests, this just means the pool is exhausted.
		DebugAudioController("Audio Spatial Pool Exhausted!");
		return nullptr;
	}

	AudioComp->SetSound(VoiceLine);

	if (IsValid(Owner))
	{
		AudioComp->SetWorldLocation(Location);
		AudioComp->SetWorldRotation(Owner->GetActorRotation());
	}
	else
	{
		AudioComp->SetWorldLocation(Location);
	}

	return AudioComp;
}


void UPlayerAudioController::BeginPlay_InitSpatialAudioPool()
{
	if (bM_RemoteAudio)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("UPlayerAudioController::BeginPlay_InitSpatialAudioPool - World is null."));
		return;
	}

	const URTSSpatialAudioSettings* Settings = GetDefault<URTSSpatialAudioSettings>();
	if (Settings == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT(
			"URTSSpatialAudioSettings missing. Ensure DefaultEngine.ini has [/Script/RTS_Survival.RTSSpatialAudioSettings]."));
		return;
	}

	const int32 PoolSize = FMath::Max(1, Settings->DefaultPoolSize);
	M_DefaultSpatialAttenuation = Settings->DefaultSpatialAttenuation.LoadSynchronous();
	if (not IsValid(M_DefaultSpatialAttenuation))
	{
		RTSFunctionLibrary::ReportWarning(TEXT(
			"URTSSpatialAudioSettings::DefaultSpatialAttenuation is not set; "
			"pooled spatial audio will not use a default attenuation override."));
	}

	Init_CreateSpatialAudioPoolOwner();
	if (not GetIsValidSpatialAudioPoolOwner())
	{
		return;
	}

	Init_SpawnSpatialAudioPool(PoolSize);
}

void UPlayerAudioController::EndPlay_ShutdownSpatialAudioPool()
{
	for (FRTSPooledSpatialAudioInstance& Instance : M_SpatialAudioPoolInstances)
	{
		if (IsValid(Instance.Component))
		{
			Instance.Component->Stop();
			Instance.Component->DestroyComponent();
		}
	}
	M_SpatialAudioPoolInstances.Empty();
	M_SpatialAudioFreeList.Reset();
	M_SpatialAudioActiveList.Reset();

	if (IsValid(M_SpatialAudioPoolOwner))
	{
		M_SpatialAudioPoolOwner->Destroy();
		M_SpatialAudioPoolOwner = nullptr;
	}

	M_DefaultSpatialAttenuation = nullptr;
}


void UPlayerAudioController::Init_CreateSpatialAudioPoolOwner()
{
	if (IsValid(M_SpatialAudioPoolOwner))
	{
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError(TEXT("Init_CreateSpatialAudioPoolOwner: World is null."));
		return;
	}

	FActorSpawnParameters Params;
	Params.Name = TEXT("RTS_PooledSpatialAudioOwner");
	Params.ObjectFlags = RF_Transient;

	M_SpatialAudioPoolOwner = World->SpawnActor<ARTSPooledAudio>(
		ARTSPooledAudio::StaticClass(),
		FTransform::Identity,
		Params);

	if (not IsValid(M_SpatialAudioPoolOwner))
	{
		RTSFunctionLibrary::ReportError(TEXT("Failed to spawn ARTSPooledAudio."));
	}
}

void UPlayerAudioController::Init_SpawnSpatialAudioPool(const int32 PoolSize)
{
	if (not GetIsValidSpatialAudioPoolOwner())
	{
		return;
	}

	M_SpatialAudioPoolInstances.SetNum(PoolSize, EAllowShrinking::No);
	M_SpatialAudioFreeList.Reset();
	M_SpatialAudioFreeList.Reserve(PoolSize);
	M_SpatialAudioActiveList.Reset();
	M_SpatialAudioActiveList.Reserve(PoolSize);

	USceneComponent* RootComp = M_SpatialAudioPoolOwner->GetRootComponent();

	for (int32 i = 0; i < PoolSize; ++i)
	{
		UAudioComponent* AudioComp = NewObject<UAudioComponent>(M_SpatialAudioPoolOwner);
		if (not IsValid(AudioComp))
		{
			RTSFunctionLibrary::ReportError(FString::Printf(
				TEXT("Spatial audio pool: Failed to create UAudioComponent for pool index %d."), i));
			continue;
		}

		// [CRITICAL] This ensures components are kept alive after playing
		AudioComp->bAutoActivate = false;
		AudioComp->bAutoDestroy = false;
		AudioComp->bStopWhenOwnerDestroyed = true;
		AudioComp->SetUISound(false);

		// Default attenuation + from existing state.
		if (IsValid(M_DefaultSpatialAttenuation))
		{
			AudioComp->AttenuationSettings = M_DefaultSpatialAttenuation;
		}
		if (IsValid(RootComp))
		{
			AudioComp->AttachToComponent(
				RootComp,
				FAttachmentTransformRules::KeepRelativeTransform);
		}

		AudioComp->RegisterComponent();

		FRTSPooledSpatialAudioInstance NewInst;
		NewInst.Component = AudioComp;
		NewInst.bIsActive = false;
		NewInst.StartTimeSeconds = -1.0f;

		M_SpatialAudioPoolInstances[i] = NewInst;
		M_SpatialAudioFreeList.Add(i);
	}
}

bool UPlayerAudioController::GetIsValidSpatialAudioPoolOwner() const
{
	if (IsValid(M_SpatialAudioPoolOwner))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError(TEXT(
		"UPlayerAudioController::M_SpatialAudioPoolOwner was not created. "
		"Check BeginPlay_InitSpatialAudioPool / Init_CreateSpatialAudioPoolOwner."));
	return false;
}

int32 UPlayerAudioController::FindOldestActiveSpatialAudioIndex() const
{
	int32 OldestIndex = INDEX_NONE;
	float OldestTime = TNumericLimits<float>::Max();

	for (const int32 PoolIndex : M_SpatialAudioActiveList)
	{
		if (!M_SpatialAudioPoolInstances.IsValidIndex(PoolIndex))
		{
			continue;
		}

		const FRTSPooledSpatialAudioInstance& Instance = M_SpatialAudioPoolInstances[PoolIndex];
		if (!Instance.bIsActive || Instance.StartTimeSeconds < 0.0f)
		{
			continue;
		}
		if (Instance.StartTimeSeconds < OldestTime)
		{
			OldestTime = Instance.StartTimeSeconds;
			OldestIndex = PoolIndex;
		}
	}
	return OldestIndex;
}

int32 UPlayerAudioController::AllocateSpatialAudioIndex(const bool bIsForceRequest)
{
	if (M_SpatialAudioPoolInstances.Num() <= 0)
	{
		return INDEX_NONE;
	}

	if (M_SpatialAudioFreeList.Num() > 0)
	{
		const int32 PoolIndex = M_SpatialAudioFreeList.Pop(EAllowShrinking::No);
		return PoolIndex;
	}

	if (not bIsForceRequest)
	{
		// Pool exhausted and we are not allowed to interrupt anyone: just do not play.
		return INDEX_NONE;
	}

	const int32 OldestIndex = FindOldestActiveSpatialAudioIndex();
	if (OldestIndex == INDEX_NONE)
	{
		return INDEX_NONE;
	}

	// Force interrupt the oldest active instance; we will immediately reuse its component.
	FRTSPooledSpatialAudioInstance& Instance = M_SpatialAudioPoolInstances[OldestIndex];
	if (IsValid(Instance.Component))
	{
		Instance.Component->Stop();
		Instance.Component->SetSound(nullptr);
	}
	Instance.bIsActive = false;
	Instance.StartTimeSeconds = -1.0f;

	// Keep it in the active list; AcquirePooledSpatialAudioComponent will ensure it stays unique.
	return OldestIndex;
}


void UPlayerAudioController::MarkSpatialIndexDormant(const int32 Index)
{
	if (!M_SpatialAudioPoolInstances.IsValidIndex(Index))
	{
		return;
	}

	FRTSPooledSpatialAudioInstance& Instance = M_SpatialAudioPoolInstances[Index];
	if (!Instance.bIsActive)
	{
		// Already dormant, nothing to do.
		return;
	}

	// [New Logic] Debug visualization when returning to pool
	if constexpr (DeveloperSettings::Debugging::GAudioController_Compile_DebugSymbols)
	{
		if (IsValid(Instance.Component) && GetWorld())
		{
			// Draw "Free" text at the location where the sound just finished
			DrawDebugString(
				GetWorld(),
				Instance.Component->GetComponentLocation(),
				FString::Printf(TEXT("Pool Freed: %d"), Index),
				nullptr,
				FColor::Green,
				1.5f // Duration
			);
		}
	}

	Instance.bIsActive = false;
	Instance.StartTimeSeconds = -1.0f;

	if (IsValid(Instance.Component))
	{
		Instance.Component->SetSound(nullptr);
	}

	const int32 ActiveIdx = M_SpatialAudioActiveList.Find(Index);
	if (ActiveIdx != INDEX_NONE)
	{
		M_SpatialAudioActiveList.RemoveAtSwap(ActiveIdx, 1, EAllowShrinking::No);
	}

	M_SpatialAudioFreeList.Add(Index);
}


void UPlayerAudioController::Tick_UpdateSpatialAudioPool(const float DeltaTime)
{
	if (M_SpatialAudioActiveList.Num() == 0)
	{
		return;
	}

	// Iterate backwards so we can safely remove from the active list via MarkSpatialIndexDormant
	for (int32 ActiveListIndex = M_SpatialAudioActiveList.Num() - 1; ActiveListIndex >= 0; --ActiveListIndex)
	{
		const int32 PoolIndex = M_SpatialAudioActiveList[ActiveListIndex];
		if (!M_SpatialAudioPoolInstances.IsValidIndex(PoolIndex))
		{
			M_SpatialAudioActiveList.RemoveAtSwap(ActiveListIndex, 1, EAllowShrinking::No);
			continue;
		}

		FRTSPooledSpatialAudioInstance& PooledInstance = M_SpatialAudioPoolInstances[PoolIndex];
		if (!PooledInstance.bIsActive)
		{
			M_SpatialAudioActiveList.RemoveAtSwap(ActiveListIndex, 1, EAllowShrinking::No);
			continue;
		}

		// [Logic Check] If component is invalid OR has stopped playing, recycle it.
		if (!IsValid(PooledInstance.Component) || !PooledInstance.Component->IsPlaying())
		{
			// This will trigger the debug string and return it to M_SpatialAudioFreeList
			MarkSpatialIndexDormant(PoolIndex);
		}
	}
}


UAudioComponent* UPlayerAudioController::AcquirePooledSpatialAudioComponent(const bool bIsForceRequest)
{
	const int32 PoolIndex = AllocateSpatialAudioIndex(bIsForceRequest);
	if (PoolIndex == INDEX_NONE)
	{
		return nullptr;
	}

	if (!M_SpatialAudioPoolInstances.IsValidIndex(PoolIndex))
	{
		return nullptr;
	}

	FRTSPooledSpatialAudioInstance& Instance = M_SpatialAudioPoolInstances[PoolIndex];
	if (!IsValid(Instance.Component))
	{
		RTSFunctionLibrary::ReportError(TEXT("Spatial audio pool entry has invalid UAudioComponent."));
		return nullptr;
	}

	Instance.bIsActive = true;

	if (UWorld* World = GetWorld())
	{
		Instance.StartTimeSeconds = World->GetTimeSeconds();
	}
	else
	{
		Instance.StartTimeSeconds = 0.0f;
	}

	if (M_SpatialAudioActiveList.Find(PoolIndex) == INDEX_NONE)
	{
		M_SpatialAudioActiveList.Add(PoolIndex);
	}

	return Instance.Component;
}

void UPlayerAudioController::BeginPlay_InitOffMapAbilityAudioPool()
{
	if (bM_RemoteAudio)
	{
		return;
	}
	BeginPlay_CacheOffMapAbilityAudioSourceLocation();
	Init_CreateSpatialAudioPoolOwner();
	if (not GetIsValidSpatialAudioPoolOwner())
	{
		return;
	}

	const int32 PoolSize = FMath::Max(M_OffMapAbilityAudioSettings.PoolSize, 1);
	Init_SpawnOffMapAbilityAudioPool(PoolSize);
}

void UPlayerAudioController::BeginPlay_CacheOffMapAbilityAudioSourceLocation()
{
	M_OffMapAbilityAudioSourceLocation = BuildOffMapAbilityAudioSourceLocation();
}

FVector UPlayerAudioController::BuildOffMapAbilityAudioSourceLocation() const
{
	const FVector PlayerStartLocation = GetPlayerStartLocationForOffMapAudio();
	const FVector BattlefieldCenter = GetBattlefieldCenterForOffMapAudio();
	const FVector ListenerLocation = GetListenerLocationForOffMapAudio();
	FVector DirectionFromBattlefieldToPlayerStart = PlayerStartLocation - BattlefieldCenter;
	DirectionFromBattlefieldToPlayerStart.Z = 0.0f;

	if (DirectionFromBattlefieldToPlayerStart.IsNearlyZero() && IsValid(GetOwner()))
	{
		DirectionFromBattlefieldToPlayerStart = GetOwner()->GetActorForwardVector();
	}
	if (DirectionFromBattlefieldToPlayerStart.IsNearlyZero())
	{
		DirectionFromBattlefieldToPlayerStart = FVector::ForwardVector;
	}

	DirectionFromBattlefieldToPlayerStart.Normalize();
	return ListenerLocation + DirectionFromBattlefieldToPlayerStart * M_OffMapAbilityAudioSettings.OffMapDistance;
}



FVector UPlayerAudioController::GetListenerLocationForOffMapAudio() const
{
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return FVector::ZeroVector;
	}

	const APlayerController* PlayerController = Cast<APlayerController>(Owner);
	if (not IsValid(PlayerController))
	{
		return Owner->GetActorLocation();
	}

	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);
	return ViewLocation;
}

FVector UPlayerAudioController::GetBattlefieldCenterForOffMapAudio() const
{
	AFowManager* FowManager =  FRTS_Statics::GetFowManager(this);
	if (not IsValid(FowManager))
	{
		return GetListenerLocationForOffMapAudio();
	}
	return FowManager->GetActorLocation();
		
}

void UPlayerAudioController::Init_SpawnOffMapAbilityAudioPool(const int32 PoolSize)
{
	if (not GetIsValidSpatialAudioPoolOwner())
	{
		return;
	}

	M_OffMapAbilityAudioPoolInstances.SetNum(PoolSize, EAllowShrinking::No);
	M_OffMapAbilityAudioFreeList.Reset();
	M_OffMapAbilityAudioFreeList.Reserve(PoolSize);
	M_OffMapAbilityAudioActiveList.Reset();
	M_OffMapAbilityAudioActiveList.Reserve(PoolSize);

	USceneComponent* RootComponent = M_SpatialAudioPoolOwner->GetRootComponent();
	for (int32 PoolIndex = 0; PoolIndex < PoolSize; ++PoolIndex)
	{
		UAudioComponent* AudioComponent = NewObject<UAudioComponent>(M_SpatialAudioPoolOwner);
		if (not IsValid(AudioComponent))
		{
			RTSFunctionLibrary::ReportError(FString::Printf(
				TEXT("Off-map ability audio pool failed to create UAudioComponent for pool index %d."), PoolIndex));
			continue;
		}

		AudioComponent->bAutoActivate = false;
		AudioComponent->bAutoDestroy = false;
		AudioComponent->bStopWhenOwnerDestroyed = true;
		AudioComponent->SetUISound(false);
		if (IsValid(RootComponent))
		{
			AudioComponent->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepRelativeTransform);
		}
		AudioComponent->RegisterComponent();

		FRTSPooledSpatialAudioInstance NewInstance;
		NewInstance.Component = AudioComponent;
		M_OffMapAbilityAudioPoolInstances[PoolIndex] = NewInstance;
		M_OffMapAbilityAudioFreeList.Add(PoolIndex);
	}
}

void UPlayerAudioController::EndPlay_ShutdownOffMapAbilityAudioPool()
{
	for (FRTSPooledSpatialAudioInstance& Instance : M_OffMapAbilityAudioPoolInstances)
	{
		if (IsValid(Instance.Component))
		{
			Instance.Component->Stop();
			Instance.Component->DestroyComponent();
		}
	}
	M_OffMapAbilityAudioPoolInstances.Empty();
	M_OffMapAbilityAudioFreeList.Reset();
	M_OffMapAbilityAudioActiveList.Reset();
}

void UPlayerAudioController::Tick_UpdateOffMapAbilityAudioPool(const float DeltaTime)
{
	if (M_OffMapAbilityAudioActiveList.Num() == 0)
	{
		return;
	}

	for (int32 ActiveListIndex = M_OffMapAbilityAudioActiveList.Num() - 1; ActiveListIndex >= 0; --ActiveListIndex)
	{
		const int32 PoolIndex = M_OffMapAbilityAudioActiveList[ActiveListIndex];
		if (not M_OffMapAbilityAudioPoolInstances.IsValidIndex(PoolIndex))
		{
			M_OffMapAbilityAudioActiveList.RemoveAtSwap(ActiveListIndex, 1, EAllowShrinking::No);
			continue;
		}

		const FRTSPooledSpatialAudioInstance& PooledInstance = M_OffMapAbilityAudioPoolInstances[PoolIndex];
		if (PooledInstance.bIsActive && IsValid(PooledInstance.Component) && PooledInstance.Component->IsPlaying())
		{
			continue;
		}

		MarkOffMapAbilityAudioIndexDormant(PoolIndex);
	}
}

UAudioComponent* UPlayerAudioController::AcquireOffMapAbilityAudioComponent()
{
	const int32 PoolIndex = AllocateOffMapAbilityAudioIndex();
	if (PoolIndex == INDEX_NONE || not M_OffMapAbilityAudioPoolInstances.IsValidIndex(PoolIndex))
	{
		return nullptr;
	}

	FRTSPooledSpatialAudioInstance& Instance = M_OffMapAbilityAudioPoolInstances[PoolIndex];
	if (not IsValid(Instance.Component))
	{
		RTSFunctionLibrary::ReportError(TEXT("Off-map ability audio pool entry has invalid UAudioComponent."));
		return nullptr;
	}

	Instance.bIsActive = true;
	Instance.StartTimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	if (M_OffMapAbilityAudioActiveList.Find(PoolIndex) == INDEX_NONE)
	{
		M_OffMapAbilityAudioActiveList.Add(PoolIndex);
	}
	return Instance.Component;
}

int32 UPlayerAudioController::AllocateOffMapAbilityAudioIndex()
{
	if (M_OffMapAbilityAudioFreeList.Num() > 0)
	{
		return M_OffMapAbilityAudioFreeList.Pop(EAllowShrinking::No);
	}

	return FindOldestActiveOffMapAbilityAudioIndex();
}

int32 UPlayerAudioController::FindOldestActiveOffMapAbilityAudioIndex() const
{
	int32 OldestIndex = INDEX_NONE;
	float OldestTime = TNumericLimits<float>::Max();
	for (const int32 PoolIndex : M_OffMapAbilityAudioActiveList)
	{
		if (not M_OffMapAbilityAudioPoolInstances.IsValidIndex(PoolIndex))
		{
			continue;
		}

		const FRTSPooledSpatialAudioInstance& Instance = M_OffMapAbilityAudioPoolInstances[PoolIndex];
		if (not Instance.bIsActive || Instance.StartTimeSeconds < 0.0f)
		{
			continue;
		}
		if (Instance.StartTimeSeconds >= OldestTime)
		{
			continue;
		}

		OldestTime = Instance.StartTimeSeconds;
		OldestIndex = PoolIndex;
	}
	return OldestIndex;
}

void UPlayerAudioController::MarkOffMapAbilityAudioIndexDormant(const int32 Index)
{
	if (not M_OffMapAbilityAudioPoolInstances.IsValidIndex(Index))
	{
		return;
	}

	FRTSPooledSpatialAudioInstance& Instance = M_OffMapAbilityAudioPoolInstances[Index];
	Instance.bIsActive = false;
	Instance.StartTimeSeconds = -1.0f;
	if (IsValid(Instance.Component))
	{
		Instance.Component->Stop();
		Instance.Component->SetSound(nullptr);
	}

	const int32 ActiveIndex = M_OffMapAbilityAudioActiveList.Find(Index);
	if (ActiveIndex != INDEX_NONE)
	{
		M_OffMapAbilityAudioActiveList.RemoveAtSwap(ActiveIndex, 1, EAllowShrinking::No);
	}
	if (M_OffMapAbilityAudioFreeList.Find(Index) == INDEX_NONE)
	{
		M_OffMapAbilityAudioFreeList.Add(Index);
	}
}

void UPlayerAudioController::ConfigureOffMapAbilityAudioComponent(UAudioComponent* AudioComponent, USoundBase* Sound) const
{
	if (not IsValid(AudioComponent) || not IsValid(Sound))
	{
		return;
	}

	const float PitchMin = FMath::Min(M_OffMapAbilityAudioSettings.PitchMin, M_OffMapAbilityAudioSettings.PitchMax);
	const float PitchMax = FMath::Max(M_OffMapAbilityAudioSettings.PitchMin, M_OffMapAbilityAudioSettings.PitchMax);
	AudioComponent->SetSound(Sound);
	AudioComponent->SetWorldLocation(M_OffMapAbilityAudioSourceLocation);
	AudioComponent->SetVolumeMultiplier(M_OffMapAbilityAudioSettings.VolumeMultiplier);
	AudioComponent->SetPitchMultiplier(FMath::RandRange(PitchMin, PitchMax));
	AudioComponent->SetLowPassFilterEnabled(true);
	AudioComponent->SetLowPassFilterFrequency(M_OffMapAbilityAudioSettings.LowPassFilterFrequency);
	AudioComponent->AttenuationSettings = M_OffMapAbilityAudioSettings.Attenuation;
	AudioComponent->ConcurrencySet.Add( M_OffMapAbilityAudioSettings.Concurrency);
	AudioComponent->SourceEffectChain = M_OffMapAbilityAudioSettings.SourceEffectChain;
}

void UPlayerAudioController::PlayConfiguredOffMapAbilityAudioComponent(UAudioComponent* AudioComponent)
{
	if (not IsValid(AudioComponent))
	{
		return;
	}

	const float MinDelay = FMath::Min(M_OffMapAbilityAudioSettings.MinPropagationDelay,
	                                M_OffMapAbilityAudioSettings.MaxPropagationDelay);
	const float MaxDelay = FMath::Max(M_OffMapAbilityAudioSettings.MinPropagationDelay,
	                                M_OffMapAbilityAudioSettings.MaxPropagationDelay);
	const float Delay = FMath::RandRange(MinDelay, MaxDelay);
	AudioComponent->Play(Delay);
}


bool UPlayerAudioController::GetHasToPlayAnnouncerLineAs2DSound(const EAnnouncerVoiceLineType Type) const
{
	switch (Type)
	{
	case EAnnouncerVoiceLineType::GamePaused:
	case EAnnouncerVoiceLineType::GameResumed:
		return true;
	default:
		return false;
	}
}

void UPlayerAudioController::PlayAnnouncerLineAs2DSound(EAnnouncerVoiceLineType Type)
{
	if (bM_RemoteAudio)
	{
		return;
	}
	USoundBase* VoiceLine = GetAnnouncerVoiceLineFromType(Type);
	if (not IsValid(VoiceLine))
	{
		return;
	}
	UGameplayStatics::PlaySound2D(
		this,
		VoiceLine);
}
