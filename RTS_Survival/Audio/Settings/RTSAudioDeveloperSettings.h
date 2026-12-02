// RTSAudioSettings.h
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTS_Survival/Audio/Ambience/RTSAmbienceType.h"
#include "RTS_Survival/Audio/Settings/RTSAudioType.h"
#include "RTS_Survival/Audio/Settings/RTSExplosionTypeAudio.h"
#include "RTS_Survival/Game/GameState/GameExplosionManager/ExplosionTypeSystems.h/ExplosionTypeSystems.h"

#include "RTSAudioDeveloperSettings.generated.h"

class UAircraftGunAudioDataAsset;
class UBulletFlyByDataAsset;
class UFarLaunchAudioDataAsset;
class URTSAmbienceDataAsset;
class USoundClass;
class USoundEffectSubmixPreset;
class USoundSubmix;
class USoundMix;

/**
 * @brief Central developer settings asset that drives runtime audio mix routing for the settings menu.
 *
 * @details Designers must assign the settings sound mix and every sound class entry in the map
 * before play so the runtime menu can safely apply volume overrides without null references.
 * User volume choices are saved through URTSGameUserSettings, then URTSSettingsMenuSubsystem
 * reloads them and applies overrides per ERTSAudioType using the sound mix and mapped classes.
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="RTS Audio Settings"))
class RTS_SURVIVAL_API URTSAudioDeveloperSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	URTSAudioDeveloperSettings();

	/** Sound mix that receives class overrides for all menu-driven volume changes. */
	UPROPERTY(Config, EditAnywhere, Category="Audio")
	TSoftObjectPtr<USoundMix> UserSettingsSoundMix;

	/** Sound classes mapped by channel type so the settings menu can target each class. */
	UPROPERTY(Config, EditAnywhere, Category="Audio")
	TMap<ERTSAudioType, TSoftObjectPtr<USoundClass>> SoundClassesByType;

	/** Bullet fly-by sounds (picked at random) and their tuning, played by UBulletFlyByAudioSubsystem when a
	 * small-arms tracer passes close to the point the camera looks at. Keep the asset in an always-cooked folder. */
	UPROPERTY(Config, EditAnywhere, Category="Bullet Fly By")
	TSoftObjectPtr<UBulletFlyByDataAsset> BulletFlyByData;

	/** Aircraft strafe MG and 20 mm cannon sounds (fire loops, impact churn, tails), played by UAircraftGunAudioPlayer.
	 * Unset: aircraft guns keep their Blueprint launch and impact sounds. Keep the asset in an always-cooked folder. */
	UPROPERTY(Config, EditAnywhere, Category="Aircraft Guns")
	TSoftObjectPtr<UAircraftGunAudioDataAsset> AircraftGunAudioData;

	/** Far layers of weapon launch sounds (distant versions heard when zoomed out), played by UFarLaunchAudioSubsystem.
	 * Unset: launch sounds play as before. Keep the asset in an always-cooked folder. */
	UPROPERTY(Config, EditAnywhere, Category="Far Launch Audio")
	TSoftObjectPtr<UFarLaunchAudioDataAsset> FarLaunchAudioData;

	/** The ambience (looping bed + loose sounds) per level type, played by URTSAmbienceSubsystem; a map picks its type
	 * on its mission manager. A type without an entry is reported when a map uses it. The sounds play in the Ambience
	 * class of Sound Classes By Type. Keep the assets in /Game/RTS_Survival/Sounds/Ambience (always cooked). */
	UPROPERTY(Config, EditAnywhere, Category="Ambience")
	TMap<ERTSAmbienceType, TSoftObjectPtr<URTSAmbienceDataAsset>> AmbienceByType;

	// ------------------------------- Ground ear (URTSAudioMixSubsystem) ------------------------------- //

	/** Height (cm) of the point distances are heard from, above the ground point the camera looks at, when zoomed in.
	 * The camera itself flies 1-52 m up; hearing from near the ground keeps the fight under the cursor full-bodied. */
	UPROPERTY(Config, EditAnywhere, Category="Ground Ear", meta=(ClampMin="0.0"))
	float EarHeightZoomedIn = 600.f;

	/** Same as EarHeightZoomedIn, at full zoom-out; the height blends with the camera arm length in between. */
	UPROPERTY(Config, EditAnywhere, Category="Ground Ear", meta=(ClampMin="0.0"))
	float EarHeightZoomedOut = 1500.f;

	/** Camera arm length (cm) treated as fully zoomed in / fully zoomed out for the ear height blend. */
	UPROPERTY(Config, EditAnywhere, Category="Ground Ear", meta=(ClampMin="0.0"))
	float EarZoomedInArmLength = 500.f;

	UPROPERTY(Config, EditAnywhere, Category="Ground Ear", meta=(ClampMin="0.0"))
	float EarZoomedOutArmLength = 5200.f;

	// ------------------------------- Mix bus (URTSAudioMixSubsystem console switches) ------------------------------- //

	/** Submixes and the effects on them, so RTS.Audio.MixGlue / RTS.Audio.Ducking can switch effects off at runtime
	 * (the routing itself lives in the sound classes: Weapons -> SFX, Weapons_Heavy -> WeaponsHeavy, Music -> Music). */
	UPROPERTY(Config, EditAnywhere, Category="Mix Bus")
	TSoftObjectPtr<USoundSubmix> BusSubmix;

	UPROPERTY(Config, EditAnywhere, Category="Mix Bus")
	TSoftObjectPtr<USoundSubmix> HeavyWeaponsSubmix;

	UPROPERTY(Config, EditAnywhere, Category="Mix Bus")
	TSoftObjectPtr<USoundSubmix> SfxSubmix;

	UPROPERTY(Config, EditAnywhere, Category="Mix Bus")
	TSoftObjectPtr<USoundSubmix> MusicSubmix;

	/** Glue compressors + bus limiter (RTS.Audio.MixGlue). */
	UPROPERTY(Config, EditAnywhere, Category="Mix Bus")
	TSoftObjectPtr<USoundEffectSubmixPreset> HeavyWeaponsGlue;

	UPROPERTY(Config, EditAnywhere, Category="Mix Bus")
	TSoftObjectPtr<USoundEffectSubmixPreset> SfxGlue;

	UPROPERTY(Config, EditAnywhere, Category="Mix Bus")
	TSoftObjectPtr<USoundEffectSubmixPreset> BusLimiter;

	/** Compressors keyed by the heavy weapons submix: big guns and explosions push the rest down (RTS.Audio.Ducking). */
	UPROPERTY(Config, EditAnywhere, Category="Mix Bus")
	TSoftObjectPtr<USoundEffectSubmixPreset> SfxDuck;

	UPROPERTY(Config, EditAnywhere, Category="Mix Bus")
	TSoftObjectPtr<USoundEffectSubmixPreset> MusicDuck;

	// ---- Calibre Loudness: cannon launch sounds evened out, then louder the bigger the gun (RTS.Audio.CalibreLoudness).
	// Each launch cue in Far Launch Audio Data has its measured shot level; when it fires it is set to
	// ReferenceShotLevelDb + calibre boost (+ autocannon offset, + the cue's own LevelOffsetDb). Read on every shot, so
	// changes apply in PIE right away. The engine caps one voice at about +15 dB over its asset volume (x4 after the
	// Windows -3 dB platform headroom).

	/** Level (dB, measured like MeasuredShotLevelDb) every cannon shot is evened out to before the calibre boost; the
	 * smallest calibre plays at this level. Non-cannons (lasers, rail guns, rockets) also land here. */
	UPROPERTY(Config, EditAnywhere, Category="Calibre Loudness")
	float ReferenceShotLevelDb = -5.f;

	/** Calibre that gets no boost (mm). */
	UPROPERTY(Config, EditAnywhere, Category="Calibre Loudness", meta=(ClampMin="1.0"))
	float MinBoostCalibreMm = 20.f;

	/** Calibre that gets the full TopCalibreBoostDb; bigger guns are capped here (mm). */
	UPROPERTY(Config, EditAnywhere, Category="Calibre Loudness", meta=(ClampMin="1.0"))
	float MaxBoostCalibreMm = 152.f;

	/** Boost at MaxBoostCalibreMm and above (dB). */
	UPROPERTY(Config, EditAnywhere, Category="Calibre Loudness")
	float TopCalibreBoostDb = 13.5f;

	/** Shape of the curve: boost = Top * ((calibre - Min) / (Max - Min)) ^ Exponent. Above 1 the big guns gain the most;
	 * 1 is a straight line. */
	UPROPERTY(Config, EditAnywhere, Category="Calibre Loudness", meta=(ClampMin="0.1"))
	float CalibreBoostExponent = 1.3f;

	/** Cannons (and autocannons) of this calibre and up also get LargeCalibreExtraDb (mm). */
	UPROPERTY(Config, EditAnywhere, Category="Calibre Loudness", meta=(ClampMin="0.0"))
	float LargeCalibreThresholdMm = 50.f;

	/** Extra boost on top of the curve for cannons from LargeCalibreThresholdMm up (dB). */
	UPROPERTY(Config, EditAnywhere, Category="Calibre Loudness")
	float LargeCalibreExtraDb = 3.f;

	/** Added to cannons that fire bursts, so they do not dominate a long fight (dB). */
	UPROPERTY(Config, EditAnywhere, Category="Calibre Loudness")
	float AutocannonOffsetDb = 2.f;

	/** Added to non-cannons (lasers, rail guns, rockets, Panzerfaust) on top of the reference level (dB). */
	UPROPERTY(Config, EditAnywhere, Category="Calibre Loudness")
	float NonCannonOffsetDb = 0.f;

	// ---- Bounce Loudness: armour bounces get louder with the firing gun's calibre, following the launch calibre curve
	// (without LargeCalibreExtraDb: the bounce cue itself already steps up per calibre class). No evening out: bounce
	// cues have no measured level, so only the difference to the reference calibre is added, on the close-up bounce and
	// its far layer alike. Also switched by RTS.Audio.CalibreLoudness. The engine caps one voice at about x5.6 of the
	// asset volume, so the loudest super heavy bounce cue only gains ~3 dB before it clamps.

	/** Bounces at or below this calibre play at their cue volume; above it they gain the curve difference (mm). */
	UPROPERTY(Config, EditAnywhere, Category="Bounce Loudness", meta=(ClampMin="1.0"))
	float BounceReferenceCalibreMm = 50.f;

	/** Part of the launch calibre curve difference that bounces get (1 = as much as the launch, 0 = off). */
	UPROPERTY(Config, EditAnywhere, Category="Bounce Loudness", meta=(ClampMin="0.0"))
	float BounceCalibreBoostScale = 0.5f;

	/** Cap on the bounce boost (dB). */
	UPROPERTY(Config, EditAnywhere, Category="Bounce Loudness", meta=(ClampMin="0.0"))
	float BounceMaxBoostDb = 6.f;

	// ---- Explosion Audio: explosions from UGameExplosionsManager (tank deaths, chain reactions, turret toss, fuel
	// explosions) and the ammo cook-off loop get their own distance, voice cap and priority instead of the shared
	// building-collapse settings wired into InitExplosionManager. Read when the explosion manager initialises / a
	// cook-off starts.

	/** Sound class for explosions with bUnducked (not ducked, ducks nothing; the bus limiter still applies). */
	UPROPERTY(Config, EditAnywhere, Category="Explosion Audio")
	TSoftObjectPtr<USoundClass> UnduckedSoundClass;

	/** Per explosion type; a type without an entry keeps InitExplosionManager's attenuation and concurrency. */
	UPROPERTY(Config, EditAnywhere, Category="Explosion Audio")
	TMap<ERTS_ExplosionType, FRTSExplosionTypeAudio> ExplosionAudioByType;

	/** The ammo cook-off loop; a cook-off Blueprint's own attenuation / concurrency win when set. */
	UPROPERTY(Config, EditAnywhere, Category="Explosion Audio")
	FRTSExplosionTypeAudio AmmoCookOffAudio;
};
