// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"

#include "FreezeStrikeSettings.generated.h"

class UMaterialInterface;
class UNiagaraSystem;
class USoundBase;
class UStaticMesh;

/**
 * @brief Every tunable number and asset of the Soviet freeze strike ("Cold Mortar") the enemy fires in missions fought
 * on frozen ground. Read by UFreezeStrikeSubsystem; edit under Project Settings > Game > RTS Freeze Strike.
 * Every asset reference is safe when empty: that part of the strike is then simply not shown or heard.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Freeze Strike"))
class RTS_SURVIVAL_API UFreezeStrikeSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UFreezeStrikeSettings();

	// ---------------- Schedule ----------------

	// Mission seconds before the first strike may fire; the player gets this long to leave the start area.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Schedule", meta = (ClampMin = "0.0"))
	float FirstStrikeDelaySeconds = 300.f;

	// Minimum mission seconds between two strikes.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Schedule", meta = (ClampMin = "0.0"))
	float MinSecondsBetweenStrikes = 240.f;

	// Each strike waits a random 0..this extra (seeded by the operation), so strikes do not land on a fixed beat.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Schedule", meta = (ClampMin = "0.0"))
	float StrikeTimeJitterSeconds = 60.f;

	// Wait after an attempt that found no cluster worth a strike; the strike is kept, not spent.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Schedule", meta = (ClampMin = "1.0"))
	float NoTargetRetrySeconds = 20.f;

	// ---------------- Cold Mortar on the map (relay attack) ----------------

	// Mission seconds before a Cold Mortar that stands on the map fires its first strike.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Mortar On Map", meta = (ClampMin = "0.0"))
	float MortarFirstStrikeDelaySeconds = 120.f;

	// Mission seconds between two strikes of a Cold Mortar on the map; it fires until it is destroyed.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Mortar On Map", meta = (ClampMin = "10.0"))
	float MortarSecondsBetweenStrikes = 90.f;

	// Random 0..this extra wait per strike of a Cold Mortar on the map.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Mortar On Map", meta = (ClampMin = "0.0"))
	float MortarStrikeTimeJitterSeconds = 15.f;

	// Health of the Cold Mortar the player must destroy when attacking a relay.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Mortar On Map", meta = (ClampMin = "1.0"))
	float ColdMortarMaxHealth = 4000.f;

	// Height in cm the relay's map piece is scaled up to in a mission.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Mortar On Map", meta = (ClampMin = "100.0"))
	float ColdMortarHeight = 900.f;

	// The mortar stands this far behind the enemy start (against its facing), clear of the garrison around it.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Mortar On Map", meta = (ClampMin = "0.0"))
	float ColdMortarDistanceBehindStart = 1500.f;

	// Upper limit on the strikes of one mission, whatever the world map hands over.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Schedule", meta = (ClampMin = "0"))
	int32 MaxStrikesPerMission = 6;

	// ---------------- Cold Mortar of a skirmish base ----------------

	// Seconds a Cold Mortar the skirmish AI built stands before its first strike.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar", meta = (ClampMin = "0.0"))
	float SkirmishMortarFirstStrikeDelaySeconds = 60.f;

	// Seconds between two strikes of a skirmish Cold Mortar; it fires until it is destroyed.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar", meta = (ClampMin = "1.0"))
	float SkirmishMortarSecondsBetweenStrikes = 90.f;

	// Random 0..this extra wait per strike of a skirmish Cold Mortar.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar", meta = (ClampMin = "0.0"))
	float SkirmishMortarStrikeTimeJitterSeconds = 15.f;

	// How much a defense (a structure with a gun, or a field defense) counts when the skirmish mortar picks a target.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar", meta = (ClampMin = "0.0"))
	float DefenseTargetWeight = 3.f;

	// How much any other structure counts, deployed trucks included.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar", meta = (ClampMin = "0.0"))
	float StructureTargetWeight = 2.f;

	// Share of its weight a group of structures keeps when one of the last strikes landed on it; 1 = no memory.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RecentTargetWeightFactor = 0.35f;

	// How many of its last strikes a skirmish mortar remembers when it picks the next target.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar", meta = (ClampMin = "0"))
	int32 RecentTargetsRemembered = 2;

	// Seconds the guns of a defense in the strike stay silent. 0 = defenses keep firing.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar", meta = (ClampMin = "0.0"))
	float DefenseFreezeSeconds = 12.f;

	// Share of its full health a structure in the strike loses. 0 = structures are not damaged.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float StructureDamageHealthFraction = 0.2f;

	// Burst at the muzzle when a skirmish mortar fires.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar")
	TSoftObjectPtr<UNiagaraSystem> MortarLaunchEffect;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar", meta = (ClampMin = "0.01"))
	float MortarLaunchEffectScale = 1.5f;

	// Heard at the mortar when it fires.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar")
	TSoftObjectPtr<USoundBase> MortarLaunchSound;

	// Seconds the shell is seen climbing out of the barrel before it is gone above the camera.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar", meta = (ClampMin = "0.1"))
	float MortarShellClimbSeconds = 1.8f;

	// What is left where a skirmish mortar was destroyed. Empty: nothing is left.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar")
	TSoftObjectPtr<UStaticMesh> MortarWreckMesh;

	// Seconds the wreck stays; it also goes when the AI raises its next mortar on the same ground.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Skirmish Mortar", meta = (ClampMin = "1.0"))
	float MortarWreckSeconds = 180.f;

	// ---------------- Strike ----------------

	// Seconds from the warning ring appearing to the shell landing: the time the player has to drive out.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Strike", meta = (ClampMin = "1.0"))
	float WarningSeconds = 8.f;

	// Radius of the strike in cm; the warning ring shows exactly this.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Strike", meta = (ClampMin = "100.0"))
	float StrikeRadius = 1600.f;

	// Seconds a vehicle at ground zero cannot move, turn or fire.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Strike", meta = (ClampMin = "0.0"))
	float VehicleFreezeSeconds = 10.f;

	// Share of the freeze a vehicle at the very rim of the strike still gets; 1 = the same everywhere.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Strike",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float EdgeFreezeFraction = 0.5f;

	// Damage to every soldier in the strike; basic infantry has about 200 health. Vehicles take no damage.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Strike", meta = (ClampMin = "0.0"))
	float InfantryDamage = 120.f;

	// Seconds the iced ground stays as a mark after the shell landed.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Strike", meta = (ClampMin = "0.0"))
	float IcedGroundSeconds = 45.f;

	// ---------------- Targeting ----------------

	// How much one vehicle counts toward a target cluster.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Targeting", meta = (ClampMin = "0.0"))
	float VehicleTargetWeight = 3.f;

	// How much one soldier counts toward a target cluster.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Targeting", meta = (ClampMin = "0.0"))
	float SoldierTargetWeight = 1.f;

	// Summed weight a cluster needs before the enemy spends a strike on it (default: two vehicles, or six soldiers).
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Targeting", meta = (ClampMin = "0.0"))
	float MinClusterWeight = 6.f;

	// Units this close (cm) to the player's HQ are never aimed at; 0 = no safe zone.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Targeting", meta = (ClampMin = "0.0"))
	float HqSafeRadius = 0.f;

	// ---------------- Shell ----------------

	// Last part of the warning during which the falling shell is visible.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Shell", meta = (ClampMin = "0.1"))
	float ShellFallSeconds = 2.5f;

	// Height above the target at which the shell appears; above the RTS camera.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Shell", meta = (ClampMin = "100.0"))
	float ShellFallStartHeight = 9000.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Shell")
	TSoftObjectPtr<UStaticMesh> ShellMesh;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Shell", meta = (ClampMin = "0.01"))
	float ShellScale = 1.5f;

	// Rotation of the shell mesh relative to its flight, so the nose leads.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Shell")
	FRotator ShellRotation = FRotator::ZeroRotator;

	// Vapour left behind along the fall.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Shell")
	TSoftObjectPtr<UNiagaraSystem> ShellTrailEffect;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Shell", meta = (ClampMin = "0.01"))
	float ShellTrailScale = 3.f;

	// ---------------- Warning ----------------

	// Frost-blue warning ring (made by Source/Tools/FreezeStrike/setup_freeze_strike.py). Used when the asset exists.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Warning")
	TSoftObjectPtr<UMaterialInterface> WarningAreaMaterial;

	// Warning ring used while the frost one does not exist yet: the V2 rocket's target area.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Warning")
	TSoftObjectPtr<UMaterialInterface> WarningAreaMaterialFallback;

	// Inner marker of the warning ring, as part of the strike radius; visual only.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Warning",
		meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WarningInnerMarkerFraction = 0.25f;

	// Played for everyone (2D) when the warning ring appears. Empty by default: the siren was too much.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Warning")
	TSoftObjectPtr<USoundBase> WarningSound;

	// Portrait that speaks the warning line.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Warning")
	ERTSPortraitTypes WarningPortraitType = ERTSPortraitTypes::GermanAnnouncer;

	// Sound waves (not cues), one picked at random per strike. Empty: no portrait line, only the ring and the sound.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Warning")
	TArray<TSoftObjectPtr<USoundBase>> WarningVoiceLines;

	// ---------------- Impact ----------------

	// The burst at ground zero.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Impact")
	TSoftObjectPtr<UNiagaraSystem> ImpactEffect;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Impact", meta = (ClampMin = "0.01"))
	float ImpactEffectScale = 4.f;

	// Smaller bursts spread around ground zero, so the whole strike area visibly gets hit.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Impact")
	TSoftObjectPtr<UNiagaraSystem> ImpactRingEffect;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Impact", meta = (ClampMin = "0", ClampMax = "32"))
	int32 ImpactRingEffectCount = 8;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Impact", meta = (ClampMin = "0.01"))
	float ImpactRingEffectScale = 2.f;

	// No frost impact sound exists yet; empty = silent impact apart from the effects' own sounds.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Impact")
	TSoftObjectPtr<USoundBase> ImpactSound;

	// Frost-blue ground ring running out from the impact (made by the setup script). Used when the asset exists.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Impact")
	TSoftObjectPtr<UMaterialInterface> ShockwaveMaterial;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Impact")
	TSoftObjectPtr<UMaterialInterface> ShockwaveMaterialFallback;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Impact")
	FLinearColor FlashColor = FLinearColor(0.55f, 0.8f, 1.f);

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Impact", meta = (ClampMin = "0.0"))
	float FlashIntensity = 8000000.f;

	// ---------------- Iced ground ----------------

	// Deferred decal of the iced ground (made by the setup script); reads the scalar Glow, 1 down to 0 over
	// IcedGroundSeconds, to melt away. Used when the asset exists.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Iced Ground")
	TSoftObjectPtr<UMaterialInterface> IcedGroundDecalMaterial;

	// Decal used while the iced-ground one does not exist yet.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Iced Ground")
	TSoftObjectPtr<UMaterialInterface> IcedGroundDecalMaterialFallback;

	// ---------------- Debug ----------------

	// Seconds after the map started at which the -FreezeStrikeDebug switch fires its one strike.
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Debug", meta = (ClampMin = "0.5"))
	float DebugStrikeDelaySeconds = 20.f;
};
