// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSAudioMixSubsystem.h"

#include "AudioMixerBlueprintLibrary.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"
#include "RTS_Survival/Audio/RTSAudioCameraPawn.h"
#include "RTS_Survival/Audio/Settings/RTSAudioDeveloperSettings.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "Sound/SoundEffectSubmix.h"
#include "Sound/SoundSubmix.h"

// -LogCmds="LogRTSAudioMix Verbose" logs when the ground ear switches on and off.
DEFINE_LOG_CATEGORY_STATIC(LogRTSAudioMix, Log, All);

namespace RTSAudioMix
{
	static TAutoConsoleVariable<int32> CVarGroundEar(
		TEXT("RTS.Audio.GroundEar"),
		1,
		TEXT("1 hears distances from near the ground under the camera, 0 from the camera itself (as before; A/B)."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarMixGlue(
		TEXT("RTS.Audio.MixGlue"),
		1,
		TEXT("1 runs the weapon/SFX glue compressors and the bus limiter, 0 switches them off (A/B)."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarDucking(
		TEXT("RTS.Audio.Ducking"),
		1,
		TEXT("1 lets big guns and explosions duck the other SFX and the music, 0 switches ducking off (A/B)."),
		ECVF_Default);

	// Effect chain swaps fade over this long so a switch does not click.
	constexpr float ChainFadeSeconds = 0.15f;
	// Only re-send the ear position when its height moved more than this (cm).
	constexpr float EarHeightTolerance = 10.f;

	template <typename T>
	T* LoadSoft(const TSoftObjectPtr<T>& Soft, TArray<TObjectPtr<UObject>>& KeepAlive)
	{
		if (Soft.IsNull())
		{
			return nullptr;
		}
		T* Loaded = Soft.LoadSynchronous();
		if (IsValid(Loaded))
		{
			KeepAlive.Add(Loaded);
		}
		return Loaded;
	}
}

bool URTSAudioMixSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld();
}

void URTSAudioMixSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	LoadMixAssets();
}

void URTSAudioMixSubsystem::Deinitialize()
{
	ClearGroundEar(IsValid(GetWorld()) ? GetWorld()->GetFirstPlayerController() : nullptr);
	M_KeepAlive.Empty();
	Super::Deinitialize();
}

void URTSAudioMixSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateGroundEar();
	UpdateMixSwitches();
}

TStatId URTSAudioMixSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSAudioMixSubsystem, STATGROUP_Tickables);
}

void URTSAudioMixSubsystem::LoadMixAssets()
{
	const URTSAudioDeveloperSettings* const Settings = GetDefault<URTSAudioDeveloperSettings>();
	if (Settings == nullptr)
	{
		return;
	}
	M_Mix.Bus = RTSAudioMix::LoadSoft(Settings->BusSubmix, M_KeepAlive);
	M_Mix.HeavyWeapons = RTSAudioMix::LoadSoft(Settings->HeavyWeaponsSubmix, M_KeepAlive);
	M_Mix.Sfx = RTSAudioMix::LoadSoft(Settings->SfxSubmix, M_KeepAlive);
	M_Mix.Music = RTSAudioMix::LoadSoft(Settings->MusicSubmix, M_KeepAlive);
	M_Mix.HeavyWeaponsGlue = RTSAudioMix::LoadSoft(Settings->HeavyWeaponsGlue, M_KeepAlive);
	M_Mix.SfxGlue = RTSAudioMix::LoadSoft(Settings->SfxGlue, M_KeepAlive);
	M_Mix.BusLimiter = RTSAudioMix::LoadSoft(Settings->BusLimiter, M_KeepAlive);
	M_Mix.SfxDuck = RTSAudioMix::LoadSoft(Settings->SfxDuck, M_KeepAlive);
	M_Mix.MusicDuck = RTSAudioMix::LoadSoft(Settings->MusicDuck, M_KeepAlive);
	// Optional: without the submixes the switches do nothing (the routing in the sound classes still applies).
	bM_HasMixAssets = IsValid(M_Mix.Bus) && IsValid(M_Mix.HeavyWeapons) && IsValid(M_Mix.Sfx);
}

void URTSAudioMixSubsystem::UpdateMixSwitches()
{
	if (not bM_HasMixAssets)
	{
		return;
	}
	const int32 Glue = RTSAudioMix::CVarMixGlue.GetValueOnGameThread() != 0 ? 1 : 0;
	const int32 Ducking = RTSAudioMix::CVarDucking.GetValueOnGameThread() != 0 ? 1 : 0;
	if (Glue == M_AppliedGlue && Ducking == M_AppliedDucking)
	{
		return;
	}
	const bool bFirstApply = M_AppliedGlue < 0;
	M_AppliedGlue = Glue;
	M_AppliedDucking = Ducking;
	const bool bAllOn = Glue == 1 && Ducking == 1;
	if (bFirstApply && bAllOn)
	{
		// The asset chains are the full mix; nothing to override.
		return;
	}
	TArray<USoundEffectSubmixPreset*> SfxChain;
	if (Glue == 1 && IsValid(M_Mix.SfxGlue))
	{
		SfxChain.Add(M_Mix.SfxGlue);
	}
	if (Ducking == 1 && IsValid(M_Mix.SfxDuck))
	{
		SfxChain.Add(M_Mix.SfxDuck);
	}
	TArray<USoundEffectSubmixPreset*> GlueOnly;
	TArray<USoundEffectSubmixPreset*> LimiterOnly;
	if (IsValid(M_Mix.HeavyWeaponsGlue))
	{
		GlueOnly.Add(M_Mix.HeavyWeaponsGlue);
	}
	if (IsValid(M_Mix.BusLimiter))
	{
		LimiterOnly.Add(M_Mix.BusLimiter);
	}
	ApplyChain(M_Mix.HeavyWeapons, Glue == 1 ? GlueOnly : TArray<USoundEffectSubmixPreset*>(), bAllOn);
	ApplyChain(M_Mix.Bus, Glue == 1 ? LimiterOnly : TArray<USoundEffectSubmixPreset*>(), bAllOn);
	ApplyChain(M_Mix.Sfx, SfxChain, bAllOn);
	TArray<USoundEffectSubmixPreset*> MusicChain;
	if (Ducking == 1 && IsValid(M_Mix.MusicDuck))
	{
		MusicChain.Add(M_Mix.MusicDuck);
	}
	ApplyChain(M_Mix.Music, MusicChain, bAllOn);
}

void URTSAudioMixSubsystem::ApplyChain(USoundSubmix* Submix, const TArray<USoundEffectSubmixPreset*>& Chain,
                                       const bool bUseAssetChain) const
{
	if (not IsValid(Submix))
	{
		return;
	}
	if (bUseAssetChain)
	{
		UAudioMixerBlueprintLibrary::ClearSubmixEffectChainOverride(this, Submix, RTSAudioMix::ChainFadeSeconds);
		return;
	}
	UAudioMixerBlueprintLibrary::SetSubmixEffectChainOverride(this, Submix, Chain, RTSAudioMix::ChainFadeSeconds);
}

void URTSAudioMixSubsystem::UpdateGroundEar()
{
	UWorld* World = GetWorld();
	APlayerController* PlayerController = IsValid(World) ? World->GetFirstPlayerController() : nullptr;
	if (not IsValid(PlayerController))
	{
		return;
	}
	const APawn* const CameraPawn = Cast<ACameraPawn>(RTSAudioCameraPawn::Find(PlayerController));
	// Camera tours, cinematics and capture tools take the view: hear from their camera then.
	const bool bUseGroundEar = RTSAudioMix::CVarGroundEar.GetValueOnGameThread() != 0 && IsValid(CameraPawn)
		&& PlayerController->GetViewTarget() == CameraPawn;
	if (not bUseGroundEar)
	{
		ClearGroundEar(PlayerController);
		return;
	}
	const float Height = GetEarHeight(*CameraPawn);
	if (bM_EarOverrideActive && FMath::Abs(Height - M_AppliedEarHeight) < RTSAudioMix::EarHeightTolerance)
	{
		return;
	}
	PlayerController->SetAudioListenerAttenuationOverride(CameraPawn->GetRootComponent(), FVector(0.f, 0.f, Height));
	if (not bM_EarOverrideActive)
	{
		UE_LOG(LogRTSAudioMix, Verbose, TEXT("Ground ear on: follows %s, %.0f cm up."), *CameraPawn->GetName(), Height);
	}
	bM_EarOverrideActive = true;
	M_AppliedEarHeight = Height;
}

float URTSAudioMixSubsystem::GetEarHeight(const APawn& CameraPawn) const
{
	const URTSAudioDeveloperSettings* const Settings = GetDefault<URTSAudioDeveloperSettings>();
	if (Settings == nullptr)
	{
		return 0.f;
	}
	const USpringArmComponent* const Arm = CameraPawn.FindComponentByClass<USpringArmComponent>();
	const float ArmLength = IsValid(Arm) ? Arm->TargetArmLength : Settings->EarZoomedOutArmLength;
	const float Span = FMath::Max(1.f, Settings->EarZoomedOutArmLength - Settings->EarZoomedInArmLength);
	const float Alpha = FMath::Clamp((ArmLength - Settings->EarZoomedInArmLength) / Span, 0.f, 1.f);
	return FMath::Lerp(Settings->EarHeightZoomedIn, Settings->EarHeightZoomedOut, Alpha);
}

void URTSAudioMixSubsystem::ClearGroundEar(APlayerController* PlayerController)
{
	if (not bM_EarOverrideActive)
	{
		return;
	}
	UE_LOG(LogRTSAudioMix, Verbose, TEXT("Ground ear off."));
	bM_EarOverrideActive = false;
	M_AppliedEarHeight = -1.f;
	if (IsValid(PlayerController))
	{
		PlayerController->ClearAudioListenerAttenuationOverride();
	}
}
