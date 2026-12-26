// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderLight.h"

class AWorldBuilderFogSheets;
class AWorldBuilderLampLights;

/**
 * @brief The light, lamps, local fog and background sounds of a match as they are now, which triggers can change. Each PC
 * has its own; UWorldBuilderPlaySubsystem owns it.
 */
class FWorldBuilderMapLook
{
public:
	/**
	 * @brief Shows what the map has at the start; call once, before play begins.
	 * @param World The match.
	 * @param DefaultLight What the template level has, read before anything changed it.
	 * @param Document The map.
	 * @param FogSheets Null on a map without local fog.
	 * @param LampLights Null on a map without lamps.
	 */
	void Start(UWorld& World, const FWorldBuilderDefaultLight& DefaultLight, const FWorldBuilderDocument& Document,
	           AWorldBuilderFogSheets* FogSheets, AWorldBuilderLampLights* LampLights);
	/** Call when play begins: before that the sounds have no level to play in. */
	void StartAmbience();
	/** Call before the world goes away. */
	void Stop();

	/** @param Region Every lamp in it changes. */
	void TurnLamps(const FWorldBuilderPoint& Region, bool bIsOn);
	/** @param Region Every square of fog with its middle in it changes. */
	void ShowFog(const FWorldBuilderPoint& Region, bool bIsShown);
	/**
	 * @brief Goes from the light of this moment to another one; a change that still runs ends where it is.
	 * @param Wanted The new light.
	 * @param Seconds How long it takes; 0 changes it at once.
	 */
	void ChangeLight(const FWorldBuilderLighting& Wanted, float Seconds);
	/** @param Ambience None makes it silent. */
	void PlayAmbience(EWorldBuilderAmbience Ambience);

	/** @return The map light that would be visible without a film. */
	FWorldBuilderLighting GetLight() const;
	/** Layers the film over trigger lighting, at the same pace that a trigger redraws shadows. */
	void SetFilmLighting(const FWorldBuilderLighting& Lighting);
	/** Reveals the trigger lighting of this moment. */
	void ResetFilmLighting();
	/** @return Whether a film changes the light now. */
	bool GetHasFilmLighting() const { return M_FilmLighting.IsSet(); }

	const FWorldBuilderLighting& GetLighting() const { return M_Lighting; }
	bool GetIsLightChanging() const { return M_LightTimerHandle.IsValid(); }
	EWorldBuilderAmbience GetAmbience() const { return M_Ambience; }

	/** @return The light at a moment of a change. @param Share From 0 to 1. The sun takes the shorter way around. */
	static FWorldBuilderLighting Blend(const FWorldBuilderLighting& From, const FWorldBuilderLighting& To, float Share);

private:
	void StepLight();
	void StopLight();
	void SetLighting(const FWorldBuilderLighting& Lighting);
	void ApplyLighting(const FWorldBuilderLighting& Lighting) const;
	void SyncFog() const;
	void SyncLamps() const;

	TWeakObjectPtr<UWorld> M_World;
	FWorldBuilderDefaultLight M_DefaultLight;
	TWeakObjectPtr<AWorldBuilderFogSheets> M_FogSheets;
	TWeakObjectPtr<AWorldBuilderLampLights> M_LampLights;
	// As they are now: the marks for the start of the map say what is on.
	TArray<FWorldBuilderLamp> M_Lamps;
	TArray<FWorldBuilderFog> M_Fog;
	FWorldBuilderLighting M_Lighting;
	TOptional<FWorldBuilderLighting> M_FilmLighting;
	double M_NextFilmLightSeconds = 0.0;
	EWorldBuilderAmbience M_Ambience = EWorldBuilderAmbience::None;

	FTimerHandle M_LightTimerHandle;
	FWorldBuilderLighting M_LightFrom;
	FWorldBuilderLighting M_LightTo;
	double M_LightStartSeconds = 0.0;
	double M_LightSeconds = 0.0;
};
