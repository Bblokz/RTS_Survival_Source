// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMapLook.h"

#include "Engine/World.h"
#include "RTS_Survival/Audio/Ambience/RTSAmbienceSubsystem.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderLook, Log, All);

namespace WorldBuilderMapLookPrivate
{
	// Smooth for a slow sun; the shadows are only drawn again this often while it moves.
	constexpr float LightStepSeconds = 0.05f;

	bool GetIsSameLight(const FWorldBuilderLighting& Left, const FWorldBuilderLighting& Right)
	{
		return Left.SunYaw == Right.SunYaw && Left.SunHeight == Right.SunHeight
			&& Left.SunBrightness == Right.SunBrightness && Left.FogDensity == Right.FogDensity;
	}

	/** Only these have sounds in the project settings. */
	ERTSAmbienceType GetGameAmbience(const EWorldBuilderAmbience Ambience)
	{
		switch (Ambience)
		{
		case EWorldBuilderAmbience::Desert: return ERTSAmbienceType::Desert;
		case EWorldBuilderAmbience::RuinedCity: return ERTSAmbienceType::RuinedCity;
		case EWorldBuilderAmbience::Horror: return ERTSAmbienceType::Horror;
		case EWorldBuilderAmbience::Greenhouse: return ERTSAmbienceType::Greenhouse;
		default: return ERTSAmbienceType::None;
		}
	}
}

void FWorldBuilderMapLook::Start(UWorld& World, const FWorldBuilderDefaultLight& DefaultLight,
                                 const FWorldBuilderDocument& Document, AWorldBuilderFogSheets* const FogSheets,
                                 AWorldBuilderLampLights* const LampLights)
{
	M_World = &World;
	M_DefaultLight = DefaultLight;
	M_FogSheets = FogSheets;
	M_LampLights = LampLights;
	M_Lamps = Document.Lamps;
	M_Fog = Document.Fog;
	if (Document.Header.Type == EWorldBuilderMapType::Skirmish)
	{
		// It was another type before, and has no triggers now that could show them.
		for (FWorldBuilderLamp& Lamp : M_Lamps) { Lamp.bIsOffAtStart = false; }
		for (FWorldBuilderFog& Square : M_Fog) { Square.bIsHiddenAtStart = false; }
	}
	M_Lighting = Document.Lighting;
	M_Ambience = Document.Ambience;
	WorldBuilderLight::Apply(M_DefaultLight, M_Lighting);
	SyncFog();
	SyncLamps();
}

void FWorldBuilderMapLook::StartAmbience()
{
	if (M_Ambience != EWorldBuilderAmbience::None)
	{
		PlayAmbience(M_Ambience);
	}
}

void FWorldBuilderMapLook::Stop()
{
	StopLight();
	ResetFilmLighting();
	M_World.Reset();
}

void FWorldBuilderMapLook::TurnLamps(const FWorldBuilderPoint& Region, const bool bIsOn)
{
	int32 Count = 0;
	for (FWorldBuilderLamp& Lamp : M_Lamps)
	{
		if (Region.GetContains(Lamp.Position))
		{
			Lamp.bIsOffAtStart = not bIsOn;
			++Count;
		}
	}
	SyncLamps();
	UE_LOG(LogWorldBuilderLook, Display, TEXT("RTS_CUSTOM_LOOK lamps=%d on=%d"), Count, bIsOn);
}

void FWorldBuilderMapLook::ShowFog(const FWorldBuilderPoint& Region, const bool bIsShown)
{
	int32 Count = 0;
	for (FWorldBuilderFog& Square : M_Fog)
	{
		if (Region.GetContains(Square.Position))
		{
			Square.bIsHiddenAtStart = not bIsShown;
			++Count;
		}
	}
	SyncFog();
	UE_LOG(LogWorldBuilderLook, Display, TEXT("RTS_CUSTOM_LOOK fog=%d shown=%d"), Count, bIsShown);
}

void FWorldBuilderMapLook::ChangeLight(const FWorldBuilderLighting& Wanted, const float Seconds)
{
	using namespace WorldBuilderMapLookPrivate;
	StopLight();
	UWorld* const World = M_World.Get();
	if (not IsValid(World))
	{
		return;
	}
	UE_LOG(LogWorldBuilderLook, Display, TEXT("RTS_CUSTOM_LOOK light in %.0f s: height=%.0f yaw=%.0f brightness=%.2f fog=%.2f"),
	       Seconds, Wanted.SunHeight, Wanted.SunYaw, Wanted.SunBrightness, Wanted.FogDensity);
	M_LightTo = Wanted;
	M_LightTo.bIsCustom = true;
	if (Seconds < LightStepSeconds)
	{
		SetLighting(M_LightTo);
		return;
	}
	// A map without its own light starts from that of the landscape.
	M_LightFrom = GetLight();
	M_LightFrom.bIsCustom = true;
	M_LightStartSeconds = World->GetTimeSeconds();
	M_LightSeconds = Seconds;
	constexpr bool bLoops = true;
	World->GetTimerManager().SetTimer(M_LightTimerHandle, FTimerDelegate::CreateWeakLambda(World, [this] { StepLight(); }),
	                                  LightStepSeconds, bLoops);
}

void FWorldBuilderMapLook::StepLight()
{
	if (not M_World.IsValid())
	{
		return;
	}
	const double Passed = M_World->GetTimeSeconds() - M_LightStartSeconds;
	if (Passed >= M_LightSeconds)
	{
		StopLight();
		SetLighting(M_LightTo);
		return;
	}
	SetLighting(Blend(M_LightFrom, M_LightTo, static_cast<float>(Passed / M_LightSeconds)));
}

void FWorldBuilderMapLook::StopLight()
{
	if (M_World.IsValid())
	{
		M_World->GetTimerManager().ClearTimer(M_LightTimerHandle);
	}
	M_LightTimerHandle.Invalidate();
}

void FWorldBuilderMapLook::SetLighting(const FWorldBuilderLighting& Lighting)
{
	if (M_Lighting == Lighting)
	{
		return;
	}
	M_Lighting = Lighting;
	if (not M_FilmLighting.IsSet())
	{
		ApplyLighting(M_Lighting);
	}
}

FWorldBuilderLighting FWorldBuilderMapLook::GetLight() const
{
	return WorldBuilderLight::GetShown(M_DefaultLight, M_Lighting);
}

void FWorldBuilderMapLook::SetFilmLighting(const FWorldBuilderLighting& Lighting)
{
	const UWorld* const World = M_World.Get();
	if (not IsValid(World))
	{
		return;
	}
	const double Now = World->GetRealTimeSeconds();
	if (M_FilmLighting.IsSet() && (Now < M_NextFilmLightSeconds || M_FilmLighting.GetValue() == Lighting))
	{
		return;
	}
	const FWorldBuilderLighting Before = M_FilmLighting.Get(GetLight());
	M_FilmLighting = Lighting;
	if (not WorldBuilderMapLookPrivate::GetIsSameLight(Before, Lighting))
	{
		M_NextFilmLightSeconds = Now + WorldBuilderMapLookPrivate::LightStepSeconds;
		ApplyLighting(Lighting);
	}
}

void FWorldBuilderMapLook::ResetFilmLighting()
{
	if (not M_FilmLighting.IsSet())
	{
		return;
	}
	const FWorldBuilderLighting Before = M_FilmLighting.GetValue();
	M_FilmLighting.Reset();
	M_NextFilmLightSeconds = 0.0;
	if (not WorldBuilderMapLookPrivate::GetIsSameLight(Before, GetLight()))
	{
		ApplyLighting(M_Lighting);
	}
}

void FWorldBuilderMapLook::ApplyLighting(const FWorldBuilderLighting& Lighting) const
{
	WorldBuilderLight::Apply(M_DefaultLight, Lighting);
	// The haze is brighter under a brighter sun.
	SyncFog();
}

FWorldBuilderLighting FWorldBuilderMapLook::Blend(const FWorldBuilderLighting& From, const FWorldBuilderLighting& To, const float Share)
{
	FWorldBuilderLighting Between = To;
	Between.SunYaw = FRotator3f::ClampAxis(From.SunYaw + FRotator3f::NormalizeAxis(To.SunYaw - From.SunYaw) * Share);
	Between.SunHeight = FMath::Lerp(From.SunHeight, To.SunHeight, Share);
	Between.SunBrightness = FMath::Lerp(From.SunBrightness, To.SunBrightness, Share);
	Between.FogDensity = FMath::Lerp(From.FogDensity, To.FogDensity, Share);
	return Between;
}

void FWorldBuilderMapLook::SyncFog() const
{
	if (M_FogSheets.IsValid())
	{
		M_FogSheets->Sync(M_Fog.FilterByPredicate([](const FWorldBuilderFog& Square) { return not Square.bIsHiddenAtStart; }),
		                  M_FilmLighting.Get(M_Lighting));
	}
}

void FWorldBuilderMapLook::SyncLamps() const
{
	if (M_LampLights.IsValid())
	{
		M_LampLights->Sync(M_Lamps.FilterByPredicate([](const FWorldBuilderLamp& Lamp) { return not Lamp.bIsOffAtStart; }));
	}
}

void FWorldBuilderMapLook::PlayAmbience(const EWorldBuilderAmbience Ambience)
{
	M_Ambience = Ambience;
	URTSAmbienceSubsystem* const Sounds = URTSAmbienceSubsystem::Get(M_World.Get());
	if (not IsValid(Sounds))
	{
		return;
	}
	const ERTSAmbienceType Type = WorldBuilderMapLookPrivate::GetGameAmbience(Ambience);
	if (Type == ERTSAmbienceType::None)
	{
		Sounds->StopAmbience();
		return;
	}
	if (Sounds->GetCurrentAmbienceType() != Type)
	{
		Sounds->StartAmbience(Type);
	}
}
