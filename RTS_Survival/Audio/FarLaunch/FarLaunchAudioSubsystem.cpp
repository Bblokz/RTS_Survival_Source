// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FarLaunchAudioSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "FarLaunchAudioDataAsset.h"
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

	void PlayPlain(UWorld* World, USoundBase* Sound, const FVector& Location, USoundAttenuation* Attenuation,
	               USoundConcurrency* Concurrency)
	{
		UGameplayStatics::PlaySoundAtLocation(World, Sound, Location, FRotator::ZeroRotator, 1.f, 1.f, 0.f,
		                                      Attenuation, Concurrency);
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
                                               USoundConcurrency* WeaponConcurrency)
{
	if (not IsValid(LaunchSound))
	{
		return;
	}
	UWorld* World = GetWorld();
	const FFarLaunchSizeClassAudio* ClassAudio = nullptr;
	const FFarLaunchSound* const FarLayer = FindFarLayer(LaunchSound, ClassAudio);
	if (FarLayer == nullptr)
	{
		FarLaunchAudio::PlayPlain(World, LaunchSound, Location, WeaponAttenuation, WeaponConcurrency);
		return;
	}
	FarLaunchAudio::PlayPlain(World, LaunchSound, Location, ClassAudio->NearAttenuation, WeaponConcurrency);
	FarLaunchAudio::PlayPlain(World, FarLayer->FarSound, Location, ClassAudio->FarAttenuation,
	                          ClassAudio->FarConcurrency);
}

bool UFarLaunchAudioSubsystem::HasFarLayer(USoundBase* LaunchSound) const
{
	const FFarLaunchSizeClassAudio* ClassAudio = nullptr;
	return FindFarLayer(LaunchSound, ClassAudio) != nullptr;
}

void UFarLaunchAudioSubsystem::PlayLaunchSoundAtLocation(const UObject* WorldContextObject, USoundBase* LaunchSound,
                                                         const FVector& Location,
                                                         USoundAttenuation* WeaponAttenuation,
                                                         USoundConcurrency* WeaponConcurrency)
{
	if (not IsValid(LaunchSound) || GEngine == nullptr)
	{
		return;
	}
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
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
	Subsystem->PlayLaunchSound(LaunchSound, Location, WeaponAttenuation, WeaponConcurrency);
}

void UFarLaunchAudioSubsystem::PlayImpactSound(USoundBase* ImpactSound, const FVector& Location,
                                               USoundAttenuation* WeaponAttenuation,
                                               USoundConcurrency* WeaponConcurrency)
{
	if (not IsValid(ImpactSound))
	{
		return;
	}
	USoundAttenuation* const NearAttenuation = PlayImpactFarLayer(ImpactSound, Location, WeaponAttenuation);
	FarLaunchAudio::PlayPlain(GetWorld(), ImpactSound, Location, NearAttenuation, WeaponConcurrency);
}

USoundAttenuation* UFarLaunchAudioSubsystem::PlayImpactFarLayer(USoundBase* ImpactSound, const FVector& Location,
                                                                USoundAttenuation* WeaponAttenuation)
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
	FarLaunchAudio::PlayPlain(GetWorld(), FarLayer->FarSound, Location, ClassAudio->FarAttenuation,
	                          ClassAudio->FarConcurrency);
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
                                                         USoundConcurrency* WeaponConcurrency)
{
	if (not IsValid(ImpactSound))
	{
		return;
	}
	UWorld* World = nullptr;
	UFarLaunchAudioSubsystem* const Subsystem = FarLaunchAudio::GetSubsystem(WorldContextObject, World);
	if (IsValid(Subsystem))
	{
		Subsystem->PlayImpactSound(ImpactSound, Location, WeaponAttenuation, WeaponConcurrency);
		return;
	}
	if (World != nullptr)
	{
		FarLaunchAudio::PlayPlain(World, ImpactSound, Location, WeaponAttenuation, WeaponConcurrency);
	}
}

USoundAttenuation* UFarLaunchAudioSubsystem::PlayImpactFarLayerAtLocation(const UObject* WorldContextObject,
                                                                          USoundBase* ImpactSound,
                                                                          const FVector& Location,
                                                                          USoundAttenuation* WeaponAttenuation)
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
	return Subsystem->PlayImpactFarLayer(ImpactSound, Location, WeaponAttenuation);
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
