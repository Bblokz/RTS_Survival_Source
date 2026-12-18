// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Audio/FarLaunch/FarLaunchAudioSubsystem.h"
#include "RTS_Survival/Audio/RTSNoticeRouting.h"

#include "Engine/Engine.h"
#include "Curves/RichCurve.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Audio/FarLaunch/FarLaunchAudioDataAsset.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Audio/Settings/RTSAudioDeveloperSettings.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

namespace FarLaunchAudio
{
	static TAutoConsoleVariable<int32> CVarFarLaunchLayers(
		TEXT("RTS.Audio.FarLaunchLayers"),
		1,
		TEXT("1 plays weapon launch sounds with their far layer (heard far away), 0 plays them as before (A/B)."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarFarImpactLayers(
		TEXT("RTS.Audio.FarImpactLayers"),
		1,
		TEXT("1 plays weapon impact sounds (shell hits, explosions, bounces) with their far layer, 0 as before (A/B)."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarSkipSilentFarLayers(
		TEXT("RTS.Audio.SkipSilentFarLayers"),
		1,
		TEXT("1 skips a far layer (launch or impact) when the listener is inside the distance where its far attenuation is "
			"still silent, so close-up shots do not hold far voices; 0 always plays it."),
		ECVF_Default);

	static TAutoConsoleVariable<int32> CVarCalibreLoudness(
		TEXT("RTS.Audio.CalibreLoudness"),
		1,
		TEXT("1 evens out cannon launch sounds and makes them louder the bigger the calibre (Project Settings > RTS Audio "
			"Settings > Calibre Loudness), 0 plays every launch sound at its own level as before (A/B)."),
		ECVF_Default);

	// Curve values at or below this count as silent when finding where a far attenuation starts to be heard.
	constexpr float SilentCurveValue = 1.e-4f;

	void PlayPlain(UWorld* World, USoundBase* Sound, const FVector& Location, USoundAttenuation* Attenuation,
	               USoundConcurrency* Concurrency, const float VolumeMultiplier = 1.f)
	{
		UGameplayStatics::PlaySoundAtLocation(World, Sound, Location, FRotator::ZeroRotator, VolumeMultiplier, 1.f, 0.f,
		                                      Attenuation, Concurrency);
	}

	/** @return Calibre boost (dB) of the Calibre Loudness curve. */
	float GetCalibreBoostDb(const URTSAudioDeveloperSettings& Settings, const float CalibreMm)
	{
		const float Span = FMath::Max(1.f, Settings.MaxBoostCalibreMm - Settings.MinBoostCalibreMm);
		const float Alpha = FMath::Clamp((CalibreMm - Settings.MinBoostCalibreMm) / Span, 0.f, 1.f);
		return Settings.TopCalibreBoostDb * FMath::Pow(Alpha, FMath::Max(0.1f, Settings.CalibreBoostExponent));
	}

	/**
	 * @return Volume multiplier that brings one launch sound to its Calibre Loudness level; 1 when it keeps its own level.
	 * @param Entry The launch sound's entry in the far launch data (nullptr: not listed).
	 * @param WeaponCalibreMm Calibre of the firing weapon; 0 or less uses the entry's DefaultCalibreMm.
	 */
	float GetLaunchLoudnessMultiplier(const FFarLaunchSound* Entry, const float WeaponCalibreMm)
	{
		if (Entry == nullptr || Entry->LoudnessGroup == ELaunchLoudnessGroup::None
			|| CVarCalibreLoudness.GetValueOnGameThread() == 0)
		{
			return 1.f;
		}
		const URTSAudioDeveloperSettings* const Settings = GetDefault<URTSAudioDeveloperSettings>();
		if (Settings == nullptr)
		{
			return 1.f;
		}
		float TargetDb = Settings->ReferenceShotLevelDb + Entry->LevelOffsetDb;
		if (Entry->LoudnessGroup == ELaunchLoudnessGroup::NonCannon)
		{
			TargetDb += Settings->NonCannonOffsetDb;
		}
		else
		{
			const float CalibreMm = WeaponCalibreMm > 0.f ? WeaponCalibreMm : Entry->DefaultCalibreMm;
			TargetDb += GetCalibreBoostDb(*Settings, CalibreMm);
			if (CalibreMm >= Settings->LargeCalibreThresholdMm)
			{
				TargetDb += Settings->LargeCalibreExtraDb;
			}
			if (Entry->LoudnessGroup == ELaunchLoudnessGroup::Autocannon)
			{
				TargetDb += Settings->AutocannonOffsetDb;
			}
		}
		return FMath::Pow(10.f, (TargetDb - Entry->MeasuredShotLevelDb) / 20.f);
	}

	/** @return Bounce Loudness boost (dB): the scaled calibre curve difference to the reference calibre, capped. */
	float GetBounceBoostDb(const URTSAudioDeveloperSettings& Settings, const float WeaponCalibreMm)
	{
		if (WeaponCalibreMm <= Settings.BounceReferenceCalibreMm)
		{
			return 0.f;
		}
		const float CurveDifferenceDb = GetCalibreBoostDb(Settings, WeaponCalibreMm)
			- GetCalibreBoostDb(Settings, Settings.BounceReferenceCalibreMm);
		return FMath::Clamp(CurveDifferenceDb * Settings.BounceCalibreBoostScale, 0.f, Settings.BounceMaxBoostDb);
	}

	const FFarLaunchSound* FindLayer(const TMap<TObjectPtr<USoundBase>, FFarLaunchSound>& Layers,
	                                 const TMap<EFarLaunchSizeClass, FFarLaunchSizeClassAudio>& Classes,
	                                 USoundBase* Sound, const FFarLaunchSizeClassAudio*& OutClassAudio)
	{
		OutClassAudio = nullptr;
		const FFarLaunchSound* const FarLayer = Layers.Find(Sound);
		if (FarLayer == nullptr || not IsValid(FarLayer->FarSound))
		{
			return nullptr;
		}
		const FFarLaunchSizeClassAudio* const ClassAudio = Classes.Find(FarLayer->SizeClass);
		if (ClassAudio == nullptr || not IsValid(ClassAudio->NearAttenuation) || not IsValid(ClassAudio->FarAttenuation))
		{
			return nullptr;
		}
		OutClassAudio = ClassAudio;
		return FarLayer;
	}

	/**
	 * @return Distance (cm) inside which the far attenuation is silent: the last zero key of its custom curve before it
	 * fades in. 0 for other distance models.
	 */
	float GetSilentFarRadius(const USoundAttenuation& FarAttenuation)
	{
		const FSoundAttenuationSettings& Settings = FarAttenuation.Attenuation;
		const FRichCurve* const Curve = Settings.CustomAttenuationCurve.GetRichCurveConst();
		if (Settings.DistanceAlgorithm != EAttenuationDistanceModel::Custom || Curve == nullptr)
		{
			return 0.f;
		}
		float LastSilentTime = 0.f;
		for (const FRichCurveKey& Key : Curve->GetConstRefOfKeys())
		{
			if (Key.Value > SilentCurveValue)
			{
				break;
			}
			LastSilentTime = Key.Time;
		}
		return LastSilentTime * Settings.FalloffDistance + Settings.AttenuationShapeExtents.X;
	}

	/** @return Where the local player hears from: the attenuation override (ground ear) if set, else the listener. */
	bool GetListenerLocation(const APlayerController& PlayerController, FVector& OutLocation)
	{
		if (not PlayerController.IsLocalController())
		{
			return false;
		}
		if (PlayerController.GetAudioListenerAttenuationOverridePosition(OutLocation))
		{
			return true;
		}
		FVector FrontDirection;
		FVector RightDirection;
		PlayerController.GetAudioListenerPosition(OutLocation, FrontDirection, RightDirection);
		return true;
	}

	/** @return Whether every local listener is inside the far attenuation's silent radius around Location. */
	bool GetIsFarLayerSilentForListeners(const UWorld* World, const FVector& Location,
	                                     const USoundAttenuation& FarAttenuation)
	{
		if (CVarSkipSilentFarLayers.GetValueOnGameThread() == 0 || not IsValid(World))
		{
			return false;
		}
		const double SilentRadius = GetSilentFarRadius(FarAttenuation);
		bool bAnyListener = false;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* const PlayerController = It->Get();
			FVector ListenerLocation;
			if (not IsValid(PlayerController) || not GetListenerLocation(*PlayerController, ListenerLocation))
			{
				continue;
			}
			if (FVector::DistSquared(ListenerLocation, Location) >= FMath::Square(SilentRadius))
			{
				return false;
			}
			bAnyListener = true;
		}
		return bAnyListener;
	}

	/** @return The far audio subsystem of the context's world; OutWorld is set whenever that world is valid. */
	UFarLaunchAudioSubsystem* GetSubsystem(const UObject* WorldContextObject, UWorld*& OutWorld)
	{
		OutWorld = nullptr;
		if (GEngine == nullptr)
		{
			return nullptr;
		}
		UWorld* const World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
		if (not IsValid(World))
		{
			return nullptr;
		}
		OutWorld = World;
		return World->GetSubsystem<UFarLaunchAudioSubsystem>();
	}
}

bool UFarLaunchAudioSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld();
}

void UFarLaunchAudioSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	LoadData();
}

void UFarLaunchAudioSubsystem::PlayLaunchSound(USoundBase* LaunchSound, const FVector& Location,
                                               USoundAttenuation* WeaponAttenuation,
                                               USoundConcurrency* WeaponConcurrency, const float WeaponCalibreMm)
{
	if (not IsValid(LaunchSound))
	{
		return;
	}
	UWorld* World = GetWorld();
	// The same multiplier goes on the close-up shot and its far layer, so the hand-over between them stays level.
	const float Volume = FarLaunchAudio::GetLaunchLoudnessMultiplier(FindLaunchEntry(LaunchSound), WeaponCalibreMm);
	const FFarLaunchSizeClassAudio* ClassAudio = nullptr;
	const FFarLaunchSound* const FarLayer = FindFarLayer(LaunchSound, ClassAudio);
	if (FarLayer == nullptr)
	{
		FarLaunchAudio::PlayPlain(World, LaunchSound, Location, WeaponAttenuation, WeaponConcurrency, Volume);
		return;
	}
	FarLaunchAudio::PlayPlain(World, LaunchSound, Location, ClassAudio->NearAttenuation, WeaponConcurrency, Volume);
	if (FarLaunchAudio::GetIsFarLayerSilentForListeners(World, Location, *ClassAudio->FarAttenuation))
	{
		return;
	}
	FarLaunchAudio::PlayPlain(World, FarLayer->FarSound, Location, ClassAudio->FarAttenuation,
	                          ClassAudio->FarConcurrency, Volume);
}

float UFarLaunchAudioSubsystem::GetLaunchVolumeMultiplier(USoundBase* LaunchSound, const float WeaponCalibreMm) const
{
	return FarLaunchAudio::GetLaunchLoudnessMultiplier(FindLaunchEntry(LaunchSound), WeaponCalibreMm);
}

const FFarLaunchSound* UFarLaunchAudioSubsystem::FindLaunchEntry(USoundBase* LaunchSound) const
{
	if (not IsValid(M_Data) || not IsValid(LaunchSound))
	{
		return nullptr;
	}
	return M_Data->FarLayersByLaunchSound.Find(LaunchSound);
}

bool UFarLaunchAudioSubsystem::HasFarLayer(USoundBase* LaunchSound) const
{
	const FFarLaunchSizeClassAudio* ClassAudio = nullptr;
	return FindFarLayer(LaunchSound, ClassAudio) != nullptr;
}

void UFarLaunchAudioSubsystem::PlayLaunchSoundAtLocation(const UObject* WorldContextObject, USoundBase* LaunchSound,
                                                         const FVector& Location,
                                                         USoundAttenuation* WeaponAttenuation,
                                                         USoundConcurrency* WeaponConcurrency,
                                                         const float WeaponCalibreMm)
{
	if (not IsValid(LaunchSound) || GEngine == nullptr)
	{
		return;
	}
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	RTSNoticeRouting::Count(World, TEXT("Launch"));
	if (not IsValid(World))
	{
		return;
	}
	UFarLaunchAudioSubsystem* const Subsystem = World->GetSubsystem<UFarLaunchAudioSubsystem>();
	if (not IsValid(Subsystem))
	{
		FarLaunchAudio::PlayPlain(World, LaunchSound, Location, WeaponAttenuation, WeaponConcurrency);
		return;
	}
	Subsystem->PlayLaunchSound(LaunchSound, Location, WeaponAttenuation, WeaponConcurrency, WeaponCalibreMm);
}

float UFarLaunchAudioSubsystem::GetBounceVolumeMultiplier(const float WeaponCalibreMm)
{
	if (FarLaunchAudio::CVarCalibreLoudness.GetValueOnGameThread() == 0)
	{
		return 1.f;
	}
	const URTSAudioDeveloperSettings* const Settings = GetDefault<URTSAudioDeveloperSettings>();
	if (Settings == nullptr)
	{
		return 1.f;
	}
	return FMath::Pow(10.f, FarLaunchAudio::GetBounceBoostDb(*Settings, WeaponCalibreMm) / 20.f);
}

void UFarLaunchAudioSubsystem::PlayImpactSound(USoundBase* ImpactSound, const FVector& Location,
                                               USoundAttenuation* WeaponAttenuation,
                                               USoundConcurrency* WeaponConcurrency, const float VolumeMultiplier)
{
	if (not IsValid(ImpactSound))
	{
		return;
	}
	USoundAttenuation* const NearAttenuation = PlayImpactFarLayer(ImpactSound, Location, WeaponAttenuation,
	                                                              VolumeMultiplier);
	FarLaunchAudio::PlayPlain(GetWorld(), ImpactSound, Location, NearAttenuation, WeaponConcurrency, VolumeMultiplier);
}

USoundAttenuation* UFarLaunchAudioSubsystem::PlayImpactFarLayer(USoundBase* ImpactSound, const FVector& Location,
                                                                USoundAttenuation* WeaponAttenuation,
                                                                const float VolumeMultiplier)
{
	if (GetIsImpactAttenuationWithoutFarLayer(WeaponAttenuation))
	{
		return WeaponAttenuation;
	}
	const FFarLaunchSizeClassAudio* ClassAudio = nullptr;
	const FFarLaunchSound* const FarLayer = FindImpactFarLayer(ImpactSound, ClassAudio);
	if (FarLayer == nullptr)
	{
		return WeaponAttenuation;
	}
	if (not FarLaunchAudio::GetIsFarLayerSilentForListeners(GetWorld(), Location, *ClassAudio->FarAttenuation))
	{
		FarLaunchAudio::PlayPlain(GetWorld(), FarLayer->FarSound, Location, ClassAudio->FarAttenuation,
		                          ClassAudio->FarConcurrency, VolumeMultiplier);
	}
	return ClassAudio->NearAttenuation;
}

bool UFarLaunchAudioSubsystem::HasImpactFarLayer(USoundBase* ImpactSound) const
{
	const FFarLaunchSizeClassAudio* ClassAudio = nullptr;
	return FindImpactFarLayer(ImpactSound, ClassAudio) != nullptr;
}

void UFarLaunchAudioSubsystem::PlayImpactSoundAtLocation(const UObject* WorldContextObject, USoundBase* ImpactSound,
                                                         const FVector& Location,
                                                         USoundAttenuation* WeaponAttenuation,
                                                         USoundConcurrency* WeaponConcurrency,
                                                         const float VolumeMultiplier)
{
	if (not IsValid(ImpactSound))
	{
		return;
	}
	UWorld* World = nullptr;
	UFarLaunchAudioSubsystem* const Subsystem = FarLaunchAudio::GetSubsystem(WorldContextObject, World);
	RTSNoticeRouting::Count(World, TEXT("Impact"));
	if (IsValid(Subsystem))
	{
		Subsystem->PlayImpactSound(ImpactSound, Location, WeaponAttenuation, WeaponConcurrency, VolumeMultiplier);
		return;
	}
	if (World != nullptr)
	{
		FarLaunchAudio::PlayPlain(World, ImpactSound, Location, WeaponAttenuation, WeaponConcurrency, VolumeMultiplier);
	}
}

USoundAttenuation* UFarLaunchAudioSubsystem::PlayImpactFarLayerAtLocation(const UObject* WorldContextObject,
                                                                          USoundBase* ImpactSound,
                                                                          const FVector& Location,
                                                                          USoundAttenuation* WeaponAttenuation,
                                                                          const float VolumeMultiplier)
{
	if (not IsValid(ImpactSound))
	{
		return WeaponAttenuation;
	}
	UWorld* World = nullptr;
	UFarLaunchAudioSubsystem* const Subsystem = FarLaunchAudio::GetSubsystem(WorldContextObject, World);
	if (not IsValid(Subsystem))
	{
		return WeaponAttenuation;
	}
	return Subsystem->PlayImpactFarLayer(ImpactSound, Location, WeaponAttenuation, VolumeMultiplier);
}

void UFarLaunchAudioSubsystem::LoadData()
{
	const URTSAudioDeveloperSettings* const Settings = GetDefault<URTSAudioDeveloperSettings>();
	if (Settings == nullptr || Settings->FarLaunchAudioData.IsNull())
	{
		// Optional: without data every launch sound plays as before.
		return;
	}
	M_Data = Settings->FarLaunchAudioData.LoadSynchronous();
	if (not IsValid(M_Data))
	{
		RTSFunctionLibrary::ReportError(TEXT("UFarLaunchAudioSubsystem: could not load the Far Launch Audio Data ")
			+ Settings->FarLaunchAudioData.ToString() + TEXT("; weapons play without far layers."));
	}
}

const FFarLaunchSound* UFarLaunchAudioSubsystem::FindFarLayer(USoundBase* LaunchSound,
                                                              const FFarLaunchSizeClassAudio*& OutClassAudio) const
{
	OutClassAudio = nullptr;
	if (FarLaunchAudio::CVarFarLaunchLayers.GetValueOnGameThread() == 0 || not IsValid(M_Data)
		|| not IsValid(LaunchSound))
	{
		return nullptr;
	}
	return FarLaunchAudio::FindLayer(M_Data->FarLayersByLaunchSound, M_Data->SizeClasses, LaunchSound, OutClassAudio);
}

const FFarLaunchSound* UFarLaunchAudioSubsystem::FindImpactFarLayer(USoundBase* ImpactSound,
                                                                    const FFarLaunchSizeClassAudio*& OutClassAudio)
const
{
	OutClassAudio = nullptr;
	if (FarLaunchAudio::CVarFarImpactLayers.GetValueOnGameThread() == 0 || not IsValid(M_Data)
		|| not IsValid(ImpactSound))
	{
		return nullptr;
	}
	return FarLaunchAudio::FindLayer(M_Data->FarLayersByImpactSound, M_Data->ImpactSizeClasses, ImpactSound,
	                                 OutClassAudio);
}

bool UFarLaunchAudioSubsystem::GetIsImpactAttenuationWithoutFarLayer(const USoundAttenuation* WeaponAttenuation) const
{
	return IsValid(M_Data) && WeaponAttenuation != nullptr
		&& M_Data->ImpactAttenuationsWithoutFarLayer.Contains(WeaponAttenuation);
}
