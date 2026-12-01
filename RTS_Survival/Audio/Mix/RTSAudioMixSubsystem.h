// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "RTSAudioMixSubsystem.generated.h"

class APlayerController;
class USoundEffectSubmixPreset;
class USoundSubmix;

/**
 * @brief Battle mix: hears distances from near the ground under the camera and keeps the mix-bus switches.
 * Ground ear: the camera flies 1-52 m up, so every sound was heard from far above; while the player's camera pawn is the
 * view target, attenuation is measured from a point EarHeight above the ground point the camera looks at (panning stays
 * with the camera). Mix bus: the submixes/compressors/limiter are assets routed by sound class; RTS.Audio.MixGlue and
 * RTS.Audio.Ducking swap their effect chains at runtime for A/B listening without touching the assets.
 * Settings: Project Settings > Game > RTS Audio Settings > Ground Ear / Mix Bus.
 */
UCLASS()
class RTS_SURVIVAL_API URTSAudioMixSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	struct FMixAssets
	{
		TObjectPtr<USoundSubmix> Bus = nullptr;
		TObjectPtr<USoundSubmix> HeavyWeapons = nullptr;
		TObjectPtr<USoundSubmix> Sfx = nullptr;
		TObjectPtr<USoundSubmix> Music = nullptr;
		TObjectPtr<USoundEffectSubmixPreset> HeavyWeaponsGlue = nullptr;
		TObjectPtr<USoundEffectSubmixPreset> SfxGlue = nullptr;
		TObjectPtr<USoundEffectSubmixPreset> BusLimiter = nullptr;
		TObjectPtr<USoundEffectSubmixPreset> SfxDuck = nullptr;
		TObjectPtr<USoundEffectSubmixPreset> MusicDuck = nullptr;
	};

	// Loaded once on world begin play; held strongly so the presets stay alive while overridden chains reference them.
	UPROPERTY()
	TArray<TObjectPtr<UObject>> M_KeepAlive;

	FMixAssets M_Mix;
	bool bM_HasMixAssets = false;

	// Switch state last applied to the audio device (-1 = never applied).
	int32 M_AppliedGlue = -1;
	int32 M_AppliedDucking = -1;

	bool bM_EarOverrideActive = false;
	float M_AppliedEarHeight = -1.f;

	void LoadMixAssets();
	void UpdateMixSwitches();
	void ApplyChain(USoundSubmix* Submix, const TArray<USoundEffectSubmixPreset*>& Chain, const bool bUseAssetChain) const;

	void UpdateGroundEar();

	/** @return Ear height (cm) above the camera pawn for the current camera arm length. */
	float GetEarHeight(const APawn& CameraPawn) const;

	void ClearGroundEar(APlayerController* PlayerController);
};
