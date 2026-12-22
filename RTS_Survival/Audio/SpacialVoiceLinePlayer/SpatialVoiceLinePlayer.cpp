// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Audio/SpacialVoiceLinePlayer/SpatialVoiceLinePlayer.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "TimerManager.h"
#include "RTSInfantryVoiceCue.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Crc.h"
#include "Sound/SoundBase.h"
#include "UObject/UObjectIterator.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "Components/AudioComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

using namespace DeveloperSettings::GamePlay::Audio;

namespace RTSInfantryVoiceCue
{
	int32 SoundKey(const USoundBase& Sound)
	{
		return int32(FCrc::StrCrc32(*Sound.GetPathName()));
	}

	USoundBase* FindSound(const int32 Key)
	{
		// Blueprint voice banks hold the sounds loaded. Their arrays shuffle independently on each machine.
		static TMap<int32, TWeakObjectPtr<USoundBase>> Sounds;
		if (auto* const Known = Sounds.FindRef(Key).Get())
		{
			return Known;
		}
		// A recording this machine never loaded must not cost a search of every sound at each shout.
		constexpr double SearchAgainSeconds = 30.;
		static double NextSearchSeconds = 0.;
		const double Now = FPlatformTime::Seconds();
		if (Now < NextSearchSeconds)
		{
			return nullptr;
		}
		NextSearchSeconds = Now + SearchAgainSeconds;
		for (TObjectIterator<USoundBase> It; It; ++It)
		{
			if (IsValid(*It) && It->IsAsset())
			{
				Sounds.Add(SoundKey(**It), *It);
			}
		}
		return Sounds.FindRef(Key).Get();
	}

	// The cue only proves that the shout arrived, not that its recording was found.
	void Proof(const AActor& Soldier, const USoundBase& Sound)
	{
		if (FRTSNetCues::GetIsProofOn())
		{
			FRTSNetCues::Proof(&Soldier, TEXT("Voice"), Sound.GetName());
		}
	}

	void Play(const FRTSNetCuePlayArgs& Args)
	{
		if (Args.bEndStateOnly || not IsValid(Args.Target) || not Args.Target->IsA<ASquadUnit>()
			|| Kind(ERTSVoiceLine(Args.Cue.Param)) != Args.Cue.Kind)
		{
			return;
		}
		auto* const Voice = Args.Target->FindComponentByClass<USpatialVoiceLinePlayer>();
		if (not IsValid(Voice))
		{
			return;
		}
		Voice->NetCopy_PlaySoldierSound(FindSound(Args.Cue.Amount));
	}

	void Note(const AActor* Soldier, const ERTSVoiceLine Line, USoundBase* Sound)
	{
		const auto CueKind = Kind(Line);
		if (CueKind == ERTSNetCue::None || not IsValid(Soldier) || not Soldier->IsA<ASquadUnit>()
			|| not IsValid(Sound) || not FRTSNetRole::GetIsNetworkedMatch(Soldier->GetWorld())
			|| FRTSNetRole::GetIsConnectedClient(*Soldier))
		{
			return;
		}
		FRTSNetCue Cue;
		Cue.Kind = CueKind;
		Cue.Param = uint8(Line);
		Cue.Amount = SoundKey(*Sound);
		// The squad override enables spatial speech for every positive owner, including stress.
		constexpr bool bMayGetLost = true;
		FRTSNetCues::Note(*Soldier, Cue, ERTSNetCueAudience::Seers, bMayGetLost);
		Proof(*Soldier, *Sound);
	}

	const bool Registered = []()
	{
		FRTSNetCues::Register(ERTSNetCue::InfantryChatter, Play);
		FRTSNetCues::Register(ERTSNetCue::StressShout, Play);
		return true;
	}();
}

void USpatialVoiceLinePlayer::NetCopy_PlaySoldierSound(USoundBase* Sound) const
{
	const auto* const Soldier = GetOwner();
	if (not IsValid(Soldier) || not IsValid(Sound) || not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	// The host has already passed both cooldowns and chosen the recording.
	UGameplayStatics::PlaySoundAtLocation(this, Sound, Soldier->GetActorLocation(), Soldier->GetActorRotation(),
		1.f, 1.f, 0.f, OverrideAttenuationSettings, nullptr, Soldier);
	RTSInfantryVoiceCue::Proof(*Soldier, *Sound);
}

USpatialVoiceLinePlayer::USpatialVoiceLinePlayer()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void USpatialVoiceLinePlayer::BeginPlay()
{
	Super::BeginPlay();

	BeginPlay_SetupAttenuationOverride();
	BeginPlay_ReportErrorIfnoAttenuation();
	if (BeginPlay_CheckEnabledForSpatialAudio())
	{
		BeginPlay_SetupControllerReference();
	}
}

bool USpatialVoiceLinePlayer::BeginPlay_CheckEnabledForSpatialAudio()
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return false;
	}
	const URTSComponent* RTSComp = Owner->FindComponentByClass<URTSComponent>();
	if (!RTSComp)
	{
		return false;
	}

	// Only enable if owned by the local player.
	bIsEnabledForSpatialAudio = FRTSPlayerStates::IsLocalPlayer(this, RTSComp->GetOwningPlayer());
	return bIsEnabledForSpatialAudio;
}

void USpatialVoiceLinePlayer::OverrideAttenuation(UAudioComponent* AudioComp) const
{
	if (!IsValid(AudioComp))
	{
		return;
	}

	if (OverrideAttenuationSettings)
	{
		AudioComp->AttenuationSettings = OverrideAttenuationSettings;
	}

}

void USpatialVoiceLinePlayer::BeginPlay_SetupControllerReference()
{
	M_PlayerController = FRTS_Statics::GetRTSController(this);
}

bool USpatialVoiceLinePlayer::EnsureControllerIsValid() const
{
	if (not M_PlayerController.IsValid())
	{
		// The pre-game hangar's ability previews fly player 1 aircraft without an RTS controller: no voice lines there.
		if (FRTSNetRole::GetIsConnectedClient(*this) || FRTS_Statics::GetIsInPreGameHangar(this))
		{
			return false;
		}
		RTSFunctionLibrary::ReportError(
			TEXT("No valid controller found for spatial voice line player; ")
			TEXT("component likely on a non-owned unit."));
		return false;
	}
	return true;
}

void USpatialVoiceLinePlayer::PlaySpatialVoiceLine(
	ERTSVoiceLine VoiceLineType,
	const FVector& Location, const bool bIgnorePlayerCooldown)
{
	if (not bIsEnabledForSpatialAudio || bIsOnSpatialCooldown || not EnsureControllerIsValid())
	{
		return;
	}
	
	// Probability check.
	if (not ShouldPlaySpatialVoiceLine(VoiceLineType))
	{
		Debug_SpatialNotAllowed(VoiceLineType, Location);
		return;
	}
	Debug_SpatialAllowed(VoiceLineType, Location);

	// 1) Start spam cooldown immediately
	StartSpatialCooldown();

	UAudioComponent* SpatialAudio = ExecuteSpatialVoiceLine(
		VoiceLineType,
		Location,
		bIgnorePlayerCooldown
	);

	HandleNewSpatialAudio(SpatialAudio, VoiceLineType);
}

void USpatialVoiceLinePlayer::OnOwnerEnteredCombat(const FVector& Location)
{
	// Check first: enemy units have no controller and must not report errors here.
	if (not bIsEnabledForSpatialAudio)
	{
		return;
	}
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const float Now = World->GetTimeSeconds();

	// The in-combat flag drops every few seconds during a fight; only a unit that was quiet for a while is
	// running into the enemy.
	const bool bIsNewEngagement = Now - M_LastEnteredCombatTime >= CombatEntryMinTimeSincePreviousCombat;
	M_LastEnteredCombatTime = Now;
	if (not bIsNewEngagement)
	{
		return;
	}
	if (Now - M_LastCombatVoiceLineTime < CombatEntryRecentFireVoiceLineWindow)
	{
		// Already heard firing; no need to call the contact.
		return;
	}
	if (bIsOnSpatialCooldown || not EnsureControllerIsValid())
	{
		return;
	}

	constexpr ERTSVoiceLine ContactLine = ERTSVoiceLine::AttackStressed;
	if (not ShouldPlaySpatialVoiceLine(ContactLine))
	{
		Debug_SpatialNotAllowed(ContactLine, Location);
		return;
	}
	Debug_SpatialAllowed(ContactLine, Location);

	// Keep the player cooldown so a column that enters combat together gets one voice.
	constexpr bool bIgnorePlayerCooldown = false;
	UAudioComponent* SpatialAudio = ExecuteSpatialVoiceLine(ContactLine, Location, bIgnorePlayerCooldown);
	if (not SpatialAudio)
	{
		// Another unit called the contact; this unit stays free to speak its own fire lines.
		return;
	}
	StartSpatialCooldown();
	HandleNewSpatialAudio(SpatialAudio, ContactLine);
}

void USpatialVoiceLinePlayer::StartSpatialCooldown()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	float FluxPct = 0.f;
	const float Base = GetBaseIntervalBetweenSpatialVoiceLines(FluxPct);
	const float RandPct = FMath::FRandRange(-FluxPct, FluxPct);
	const float Multi = 1.f + RandPct * 0.01f;
	const float CooldownTime = Base * Multi;

	bIsOnSpatialCooldown = true;
	World->GetTimerManager().SetTimer(
		TimerHandle_SpatialCooldown,
		this,
		&USpatialVoiceLinePlayer::ResetSpatialCooldown,
		CooldownTime,
		false
	);
}

void USpatialVoiceLinePlayer::ForcePlaySpatialVoiceLine(
	const ERTSVoiceLine VoiceLineType,
	const FVector& Location)
{
	if (not bIsEnabledForSpatialAudio || not EnsureControllerIsValid())
	{
		return;
	}

	// Disregard player cooldown per vlType.
	constexpr bool bIgnorePlayerCooldown = true;
	Debug_ForceSpatialAudio(VoiceLineType, Location);

	UAudioComponent* SpatialAudio = ExecuteSpatialVoiceLine(
		VoiceLineType,
		Location,
		bIgnorePlayerCooldown
	);

	HandleNewSpatialAudio(SpatialAudio, VoiceLineType);
}


void USpatialVoiceLinePlayer::HandleNewSpatialAudio(UAudioComponent* SpatialAudio, const ERTSVoiceLine VoiceLineType)
{
	// Only save the weak reference to the spatial audio if it could actually be played.
	if (!SpatialAudio)
	{
		return;
	}

	M_LastSpacialAudio = SpatialAudio;
	if (VoiceLineType == ERTSVoiceLine::Fire || VoiceLineType == ERTSVoiceLine::AttackStressed)
	{
		if (const UWorld* World = GetWorld())
		{
			M_LastCombatVoiceLineTime = World->GetTimeSeconds();
		}
	}

	// Apply per-unit overrides (attenuation / concurrency) on the pooled component.
	OverrideAttenuation(SpatialAudio);

	SpatialAudio->Play(0.f);
	RTSInfantryVoiceCue::Note(GetOwner(), VoiceLineType, SpatialAudio->GetSound());
}

void USpatialVoiceLinePlayer::PlayVoiceLineOverRadio(const ERTSVoiceLine VoiceLineType, const bool bForcePlay,
                                                     const bool bQueueIfNotPlayed) const
{
	if (not EnsureControllerIsValid() || not bIsEnabledForSpatialAudio)
	{
		return;
	}
	M_PlayerController->PlayVoiceLine(
		GetOwner(),
		VoiceLineType,
		bForcePlay,
		bQueueIfNotPlayed
	);
}

void USpatialVoiceLinePlayer::ResetSpatialCooldown()
{
	bIsOnSpatialCooldown = false;
}

UAudioComponent* USpatialVoiceLinePlayer::ExecuteSpatialVoiceLine(
	const ERTSVoiceLine VoiceLineType,
	const FVector& Location,
	const bool bIgnorePlayerCooldown)
{
	if (not EnsureControllerIsValid())
	{
		return nullptr;
	}

	return M_PlayerController->PlaySpatialVoiceLine(
		GetOwner(),
		VoiceLineType,
		Location,
		bIgnorePlayerCooldown
	);
}

bool USpatialVoiceLinePlayer::ShouldPlaySpatialVoiceLine(ERTSVoiceLine VoiceLineType) const
{
	const auto& Probs = DeveloperSettings::GamePlay::Audio::SpatialVoiceLinePlayProbability;
	if (const float* Chance = Probs.Find(VoiceLineType))
	{
		return FMath::FRand() <= *Chance;
	}
	if (const UEnum* EnumPtr = StaticEnum<ERTSVoiceLine>())
	{
		const FString EnumName = EnumPtr->GetNameStringByValue(static_cast<int64>(VoiceLineType));
		RTSFunctionLibrary::ReportError("Did not find probability for spatial audio in the mapping. Type: " + EnumName);
	}
	else
	{
		RTSFunctionLibrary::ReportError(
			"Did not find probability for spatial audio, and could not retrieve enum name.");
	}

	return true;
}

float USpatialVoiceLinePlayer::GetBaseIntervalBetweenSpatialVoiceLines(float& OutFluxPercentage) const
{
	OutFluxPercentage = FluxPercentageIntervalBetweenSpatialVoiceLines;
	return BaseIntervalBetweenSpatialVoiceLines;
	
}

void USpatialVoiceLinePlayer::Debug_SpatialNotAllowed(const ERTSVoiceLine& VoiceLine, const FVector& Location) const
{
	if constexpr (DeveloperSettings::Debugging::GAudioController_Compile_DebugSymbols)
	{
		FString EnumName = "Enum Ptr NULL";
		if (const UEnum* EnumPtr = StaticEnum<ERTSVoiceLine>())
		{
			EnumName = EnumPtr->GetNameStringByValue(static_cast<int64>(VoiceLine));
		}
		if (const UWorld* World = GetWorld())
		{
			DrawDebugString(World, Location + FVector(0.f, 0.f, 300.f),
			                FString::Printf(TEXT("Spatial audio blocked by probability %s"), *EnumName),
			                nullptr,
			                FColor::Red,
			                5.f,
			                true,
			                1.5f
			);
		}
	}
}

void USpatialVoiceLinePlayer::Debug_SpatialAllowed(const ERTSVoiceLine& VoiceLine, const FVector& Location) const
{
	if constexpr (DeveloperSettings::Debugging::GAudioController_Compile_DebugSymbols)
	{
		FString EnumName = "Enum Ptr NULL";
		if (const UEnum* EnumPtr = StaticEnum<ERTSVoiceLine>())
		{
			EnumName = EnumPtr->GetNameStringByValue(static_cast<int64>(VoiceLine));
		}
		if (const UWorld* World = GetWorld())
		{
			DrawDebugString(World, Location + FVector(0.f, 0.f, 400.f),
			                FString::Printf(TEXT("Play Spatial Audio %s"), *EnumName),
			                nullptr,
			                FColor::Blue,
			                5.f,
			                true,
			                1.5f
			);
		}
	}
}

void USpatialVoiceLinePlayer::Debug_ForceSpatialAudio(const ERTSVoiceLine& VoiceLine, const FVector& Location) const
{
	
	if constexpr (DeveloperSettings::Debugging::GAudioController_Compile_DebugSymbols)
	{
		FString EnumName = "Enum Ptr NULL";
		if (const UEnum* EnumPtr = StaticEnum<ERTSVoiceLine>())
		{
			EnumName = EnumPtr->GetNameStringByValue(static_cast<int64>(VoiceLine));
		}
		if (const UWorld* World = GetWorld())
		{
			DrawDebugString(World, Location + FVector(0.f, 0.f, 400.f),
			                FString::Printf(TEXT("FORCE Spatial Audio %s"), *EnumName),
			                nullptr,
			                FColor::Purple,
			                5.f,
			                true,
			                1.5f
			);
		}
	}
}

void USpatialVoiceLinePlayer::BeginPlay_SetupAttenuationOverride()
{
	
	if(not IsValid(GetOwner()))
	{
		return;
	}
	const URTSComponent* RTSComp = GetOwner()->FindComponentByClass<URTSComponent>();
	if(not IsValid(RTSComp))
	{
		return;
	}
	const int32 OwnerIndex = RTSComp->GetOwningPlayer();
	const int32 Viewer = FRTSPlayerStates::GetLocalPlayer(this);
	if ((FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
		? OwnerIndex == Viewer || FRTSPlayers::AreAllied(Viewer, OwnerIndex) : OwnerIndex > 0)
	{
		OverrideAttenuationSettings = PlayerSoundUnitAttenuationSettings;
	}
	else
	{
		OverrideAttenuationSettings = EnemySoundUnitAttenuationSettings;
	}
}

void USpatialVoiceLinePlayer::BeginPlay_ReportErrorIfnoAttenuation() const
{
	if(not OverrideAttenuationSettings)
	{
		const FString OwnerName = GetOwner() ? GetOwner()->GetName() : TEXT("Unknown Owner");
				bool bValid = false;
		FString OwnerType = "Unknown Type";
		if(GetOwner())
		{
			ASquadUnit* OwningSquadUnit = Cast<ASquadUnit>(GetOwner());
			if(OwningSquadUnit && OwningSquadUnit->GetRTSComponent())
			{
				OwnerType = OwningSquadUnit->GetRTSComponent()->GetDisplayName(bValid);	
			}
			else
			{
				ATankMaster* OwningTank = Cast<ATankMaster>(GetOwner());
				if(OwningTank && OwningTank->GetRTSComponent())
				{
					OwnerType = OwningTank->GetRTSComponent()->GetDisplayName(bValid);
				}
			}
			
		}
		if(not bValid)
		{
			OwnerType = "RTSCOMPONENT INVALID NAME";
		}
		RTSFunctionLibrary::ReportError(
			TEXT("No spatial attenuation settings set on SpatialVoiceLinePlayer component on ")
			+ OwnerName + "\n Type: " + OwnerType);
	}
}
