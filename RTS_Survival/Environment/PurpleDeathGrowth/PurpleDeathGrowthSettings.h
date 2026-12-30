// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "PurpleDeathGrowthSettings.generated.h"

enum class ERTSGameDifficulty : uint8;
class UNiagaraSystem;
class UPurpleDeathSoundSet;

/** @brief Toughness of the growth on one difficulty. Hits are direct hits of the Panzer IV (KwK 40, 221 damage). */
USTRUCT()
struct FPurpleDeathDifficulty
{
	GENERATED_BODY()

	// Health of a nest in direct hits of a Panzer IV; one hit is 221 health. Higher = harder. Where the growth is dangerous, as in Coop_Paris,
	// Dangerous Nest Mlt comes on top.
	UPROPERTY(EditAnywhere, Config, Category = "Hits", meta = (ClampMin = "1"))
	float NestHits = 10.f;

	// Multiplies the health of a nest where the growth is dangerous. 10 hits x 3 = 30 hits, before the roots help it. Higher = harder. An army
	// of two players comes with six to ten units.
	UPROPERTY(EditAnywhere, Config, Category = "Hits", meta = (ClampMin = "0.1"))
	float DangerousNestMlt = 3.f;

	// Health of the mother nest in direct hits of a Panzer IV; one hit is 221 health. Higher = harder. A real army lands 30 hits in 11 seconds.
	UPROPERTY(EditAnywhere, Config, Category = "Hits", meta = (DisplayName = "Mother Nest Hits", ClampMin = "1"))
	float HeartHits = 30.f;

	// Multiplies the damage of every spine. 1 = the numbers under Spines, 1.15 = 15 % more. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Spines", meta = (ClampMin = "0"))
	float SpineDamageMlt = 1.f;

	// Multiplies how many free standing spines there are and how often lancets and tusks come. Higher = harder. Roots do not change with it.
	UPROPERTY(EditAnywhere, Config, Category = "Spines", meta = (ClampMin = "0", ClampMax = "3"))
	float SpineNumberMlt = 1.f;

	// Root spines round each nest. Each living root adds health to the nest and takes part of every hit away. More = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0", ClampMax = "5"))
	int32 RootSpines = 4;

	// How many cut roots a nest replaces in its whole life, on top of those it starts with. More = longer fight. 0 = a cut root is gone.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0"))
	int32 RootReturns = 4;

	// Health of one root. One hit of a Panzer IV takes 221, rifles help. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "1"))
	float RootHealth = 450.f;

	// Health of a free standing spine (scythe or quill) in direct hits of a Panzer IV. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Hits", meta = (ClampMin = "1"))
	float SpineHits = 2.f;

	// Multiplies the damage that the cover itself does to soldiers and vehicles in it. Higher = harder. It does not change how fast a vehicle is
	// swallowed.
	UPROPERTY(EditAnywhere, Config, Category = "Units", meta = (DisplayName = "Cover Damage Mlt", ClampMin = "0"))
	float UnitDamageMlt = 1.f;

	// A nest that is hit sends free scythes up beside its attackers. Off = easier.
	UPROPERTY(EditAnywhere, Config, Category = "Ambush")
	bool bAmbushes = true;

	// The fewest vehicles and squads near the nest against which ambushes come. Lower = harder for small groups. Three Panzer IV are at their
	// limit without them.
	UPROPERTY(EditAnywhere, Config, Category = "Ambush", meta = (ClampMin = "1"))
	int32 AmbushFromUnits = 4;

	// Most ambush spines that stand near the attackers at once, against the number of units above. Every further unit allows one more.
	// Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Ambush", meta = (ClampMin = "0", ClampMax = "8"))
	int32 MostAmbushers = 3;

	// Most ambush spines that stand near the attackers at once, however many units come. Higher = harder for large armies.
	UPROPERTY(EditAnywhere, Config, Category = "Ambush", meta = (ClampMin = "0", ClampMax = "8"))
	int32 MostAmbushersOfAll = 6;

	// Seconds between two ambush spines against the smallest group. The time shrinks as the group grows. Lower = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Ambush", meta = (ClampMin = "0.5"))
	float AmbushSeconds = 6.f;

	// Shortest time between two ambush spines in seconds, however many units come. Lower = harder for large armies.
	UPROPERTY(EditAnywhere, Config, Category = "Ambush", meta = (ClampMin = "0.5"))
	float LeastAmbushSeconds = 3.f;

	// Emergency roots: when a nest falls below half and below a quarter of its health, it raises one for every attacker above this number.
	// Lower = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0"))
	int32 EmergencyRootsAbove = 4;

	// Most emergency roots that come at once. 0 = none. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0", ClampMax = "5"))
	int32 MostEmergencyRoots = 3;

	// 1 = emergency roots only below half health, 2 = also below a quarter, 0 = never.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0", ClampMax = "2"))
	int32 EmergencyWaves = 2;

	// On = emergency roots use up Root Returns, so the nest runs out of roots sooner (easier).
	UPROPERTY(EditAnywhere, Config, Category = "Roots")
	bool bEmergencyRootsCount = false;

	// Up to this many attackers are a small group: against them a cut root comes back after the time below.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0"))
	int32 SmallGroupUnits = 3;

	// Seconds until a cut root may come back against a small group. Higher = easier for few units. Larger groups: Root Return Seconds under Spines.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0"))
	float SmallGroupReturnSeconds = 45.f;

	// Seconds that a shell hole in the cover stays open before it closes from its edges. Higher = easier.
	UPROPERTY(EditAnywhere, Config, Category = "Holes", meta = (ClampMin = "0", ClampMax = "25"))
	float HoleSeconds = 12.f;

	// Health of a boil in direct hits of a Panzer IV. A dead boil tears a hole in the cover. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Hits", meta = (ClampMin = "1"))
	float BoilHits = 2.f;

	// Health of the weak spot on an artery in direct hits of a Panzer IV. An artery also dies with its nest. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Hits", meta = (ClampMin = "1"))
	float WeakSpotHits = 5.f;

	/** @return What a map has without any change by the project settings or a tuning asset; Ironman has the numbers of Brutal. */
	static FPurpleDeathDifficulty GetBuiltIn(ERTSGameDifficulty Level);

	/** @return Emergency roots of one clench against this many attackers. */
	int32 GetNumEmergencyRoots(const int32 NumUnits) const
	{
		return FMath::Clamp(NumUnits - EmergencyRootsAbove, 0, MostEmergencyRoots);
	}

	/** @param LargeGroupSeconds What it is for every larger group. @return Seconds from the cut until a root may come back. */
	float GetRootReturnSeconds(const int32 NumUnits, const float LargeGroupSeconds) const
	{
		return NumUnits <= SmallGroupUnits ? SmallGroupReturnSeconds : LargeGroupSeconds;
	}

	/** @return How many may stand near this many attackers, 0 for a small group. */
	int32 GetMostAmbushers(const int32 NumUnits) const
	{
		return NumUnits < AmbushFromUnits ? 0 : FMath::Min(MostAmbushers + NumUnits - AmbushFromUnits, MostAmbushersOfAll);
	}

	/** @return Seconds between two of them for this many attackers. */
	float GetAmbushSeconds(const int32 NumUnits) const
	{
		return FMath::Max(AmbushSeconds * AmbushFromUnits / FMath::Max(NumUnits, AmbushFromUnits), LeastAmbushSeconds);
	}
};

/** @brief Numbers of the spines on normal difficulty. Only a map that switches the danger on has them. */
USTRUCT()
struct FPurpleDeathSpineNumbers
{
	GENERATED_BODY()

	// Damage of one lancet to a soldier; vehicles are not hit by it. A basic soldier has 160 health. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Damage", meta = (ClampMin = "0"))
	float LancetDamage = 85.f;

	// Damage of one tusk to a vehicle; soldiers are not hit by it. A Panzer IV has 540 health. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Damage", meta = (ClampMin = "0"))
	float TuskDamage = 65.f;

	// Damage of one blow of a scythe to each soldier it hits. A basic soldier has 160 health. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Damage", meta = (ClampMin = "0"))
	float ScytheInfantryDamage = 100.f;

	// Damage of one blow of a scythe to each vehicle it hits. A Panzer IV has 540 health. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Damage", meta = (ClampMin = "0"))
	float ScytheVehicleDamage = 40.f;

	// Damage of one needle of a quill to a soldier; it throws nine. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Damage", meta = (ClampMin = "0"))
	float NeedleInfantryDamage = 45.f;

	// Damage of one needle of a quill to a vehicle; it throws nine. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Damage", meta = (ClampMin = "0"))
	float NeedleVehicleDamage = 10.f;

	// Part of the nest's own health that each living root adds. 0.2 = 20 % more for each root. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0", ClampMax = "1"))
	float RootHealthShare = 0.2f;

	// Part of every hit on the nest that each living root takes away. 0.2 with four roots = the nest takes only 20 % of the damage, so the roots
	// have to go first. Lower = nests die faster.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0", ClampMax = "1"))
	float RootShield = 0.2f;

	// The most that all roots together take away from a hit. 0.8 = at least 20 % always gets through. Lower = nests die faster.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0", ClampMax = "0.95"))
	float MostRootShield = 0.8f;

	// Seconds from the cut of a root until it may come back. Higher = easier. Small groups have their own time under the difficulty.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0"))
	float RootReturnSeconds = 30.f;

	// Shortest time in seconds between two roots that come back to the same nest. Higher = easier.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0"))
	float RootPauseSeconds = 25.f;

	// No root comes back once the nest has less than this part of its health. 0.4 = 40 %. Higher = easier: the end of the fight starts sooner.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0", ClampMax = "1"))
	float RootsReturnAbove = 0.4f;

	// How far a root that is a scythe reaches, in cm. 700 = 7 m, shorter than a portable flamethrower (790 cm), so fire is the weapon against
	// roots. Higher = harder. The picture does not grow with it.
	UPROPERTY(EditAnywhere, Config, Category = "Roots", meta = (ClampMin = "0"))
	float RootScytheReachCm = 700.f;

	// How far a free scythe reaches, in cm. 1100 = 11 m. Higher = harder. The picture does not grow with it.
	UPROPERTY(EditAnywhere, Config, Category = "Number", meta = (ClampMin = "0"))
	float ScytheReachCm = 1100.f;

	// Most standing spines of one nest at once, roots included. Higher = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Number", meta = (ClampMin = "0", ClampMax = "24"))
	int32 MaxStandingPerNest = 14;

	// Most standing spines on the whole map at once, roots included. More than 24 cannot be drawn.
	UPROPERTY(EditAnywhere, Config, Category = "Number", meta = (ClampMin = "0", ClampMax = "24"))
	int32 MaxStanding = 24;

	// Square metres of cover of one nest for each free standing spine. 900 = a nest with 9000 square metres has ten. Lower = more spines.
	UPROPERTY(EditAnywhere, Config, Category = "Number", meta = (ClampMin = "1"))
	float AreaPerStandingSpine = 900.f;

	// Seconds between two groups of lancets of one nest while soldiers are in its cover. X = small nest, Y = fully grown nest. Lower = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Number")
	FVector2f LancetSeconds = FVector2f(5.f, 1.2f);

	// Seconds between two tusks of one nest while vehicles are in its cover. X = small nest, Y = fully grown nest. Lower = harder.
	UPROPERTY(EditAnywhere, Config, Category = "Number")
	FVector2f TuskSeconds = FVector2f(8.f, 2.5f);

	// One vehicle is not hit by two tusks within this many seconds. Higher = easier.
	UPROPERTY(EditAnywhere, Config, Category = "Number", meta = (ClampMin = "0"))
	float TuskPauseSeconds = 8.f;

	// Seconds between two blows of the same scythe. Higher = easier.
	UPROPERTY(EditAnywhere, Config, Category = "Number", meta = (ClampMin = "0"))
	float ScytheCooldown = 4.5f;

	// Seconds between two volleys of the same quill. Higher = easier.
	UPROPERTY(EditAnywhere, Config, Category = "Number", meta = (ClampMin = "0"))
	float QuillCooldown = 7.f;

	// Seconds until a free standing spine that was shot may come back. Higher = easier.
	UPROPERTY(EditAnywhere, Config, Category = "Number", meta = (ClampMin = "0"))
	float RegrowSeconds = 60.f;

	// Seconds after a nest opens in which no spine strikes, so its burst is seen first. Only the roots come up by then. Higher = easier.
	UPROPERTY(EditAnywhere, Config, Category = "Number", meta = (ClampMin = "0"))
	float GraceSeconds = 20.f;

	// Multiplies fire damage to roots and free standing spines, not to the nest. 3 = two men with flamethrowers burn a root in 5 seconds.
	// Higher = easier.
	UPROPERTY(EditAnywhere, Config, Category = "Number", meta = (ClampMin = "0"))
	float SpineFlameMlt = 3.f;

	// Seconds in which a standing spine that was hit by fire begins no attack. Higher = easier.
	UPROPERTY(EditAnywhere, Config, Category = "Number", meta = (ClampMin = "0"))
	float SpineBurnSeconds = 3.f;

	// Off = a scythe or quill looks at the street under a vehicle, so every bump counts as a wall and it often does not attack.
	// On = it looks at the middle of the hull and attacks whenever no real wall stands between. On = harder.
	// -PurpleDeathAimAtHull=0|1 tries it in a run.
	UPROPERTY(EditAnywhere, Config, Category = "Number")
	bool bAimsAtHull = false;

	// Off = soldiers who survive the blow of a scythe stay on their feet. On = it throws them flat, as a large HE shell does: 3.2 s on the
	// ground, then 2 s in which their squad is not thrown again. On = harder, as they cannot run from the next blow.
	// -PurpleDeathScytheThrows=0|1 tries it in a run.
	UPROPERTY(EditAnywhere, Config, Category = "Number")
	bool bScytheThrowsDown = false;

	// Multiplies what the cover itself does to vehicles. 0.5 = half. Higher = harder. It does not change how fast a vehicle is swallowed.
	UPROPERTY(EditAnywhere, Config, Category = "Number", meta = (ClampMin = "0"))
	float CoverVehicleMlt = 0.5f;

	// Vehicles and squads within this distance of a nest count as its attackers, in cm. 4500 = 45 m. They decide ambushes and emergency roots.
	UPROPERTY(EditAnywhere, Config, Category = "Number", meta = (ClampMin = "0"))
	float AttackersWithinCm = 4500.f;

	// Square metres of cover on the whole map from which tusks come. Lancets come at once. Higher = they come later.
	UPROPERTY(EditAnywhere, Config, Category = "Area", meta = (ClampMin = "0"))
	float TuskArea = 1500.f;

	// Square metres of cover on the whole map from which free scythes come. Higher = they come later.
	UPROPERTY(EditAnywhere, Config, Category = "Area", meta = (ClampMin = "0"))
	float ScytheArea = 5000.f;

	// Square metres of cover on the whole map from which quills come. Higher = they come later.
	UPROPERTY(EditAnywhere, Config, Category = "Area", meta = (ClampMin = "0"))
	float QuillArea = 6500.f;

	// Square metres of cover at which a nest counts as fully grown: its lancets and tusks then come as often as they ever do. Higher = easier.
	UPROPERTY(EditAnywhere, Config, Category = "Area", meta = (ClampMin = "1"))
	float FullArea = 12000.f;

	// On = units that choose their own target shoot the roots first: the nest is hidden from their search while most of them reach a root.
	UPROPERTY(EditAnywhere, Config, Category = "Targets of units")
	bool bNestHidesBehindRoots = true;

	// On = units on an attack move that shoot a hidden nest or a hidden free spine search again and take what is offered in reach.
	UPROPERTY(EditAnywhere, Config, Category = "Targets of units")
	bool bAttackMovesLeaveNest = true;

	// On = free spines within Attackers Within Cm of their nest are hidden from that search too, while units fight the nest.
	UPROPERTY(EditAnywhere, Config, Category = "Targets of units")
	bool bFreeSpinesHideInFight = true;

	// On = for the three lines above a unit reaches only what no wall stands in front of. Off = its range alone counts.
	UPROPERTY(EditAnywhere, Config, Category = "Targets of units")
	bool bReachNeedsFreeLine = true;

	// On = emergency roots stand where at least half of the attackers can hit them, past walls and the nest. Without such a place anywhere.
	// -PurpleDeathRootLine=0|1 tries it in a run.
	UPROPERTY(EditAnywhere, Config, Category = "Targets of units")
	bool bEmergencyRootsInSight = false;
};

/**
 * @brief Balance of the Purple Death on every map without a tuning asset (Project Settings, Game, RTS Purple Death).
 * A map with a UPurpleDeathTuning, as Coop_Paris, takes only Look and Sound from here.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Purple Death"))
class RTS_SURVIVAL_API UPurpleDeathGrowthSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPurpleDeathGrowthSettings();

	static const UPurpleDeathGrowthSettings& Get() { return *GetDefault<UPurpleDeathGrowthSettings>(); }
	/** @brief Health that falls to exactly this many reference hits, whatever the rounding. */
	static float HitsToHealth(float Hits);

	// The wet materials on the bodies of a dangerous growth. Off until the owner of the map has said yes to their look.
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	bool bWearsWetBodies = false;

	// The coat on rubble is drawn up to this distance; from further away the stones are smaller than its grooves. 0 = always.
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0"))
	float RubbleCoatDistanceCm = 14000.f;

	// The same for the flat skirts under the houses (SM_ParisFoot_*), the largest part of the rubble.
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0"))
	float SkirtCoatDistanceCm = 14000.f;

	UPROPERTY(EditAnywhere, Config, Category = "Difficulty")
	FPurpleDeathDifficulty NewToRTS;

	UPROPERTY(EditAnywhere, Config, Category = "Difficulty")
	FPurpleDeathDifficulty Normal;

	UPROPERTY(EditAnywhere, Config, Category = "Difficulty")
	FPurpleDeathDifficulty Hard;

	UPROPERTY(EditAnywhere, Config, Category = "Difficulty")
	FPurpleDeathDifficulty Brutal;

	UPROPERTY(EditAnywhere, Config, Category = "Spines")
	FPurpleDeathSpineNumbers Spines;

	// Stone dust when a nest or the heart breaks through, smaller when the heart surges.
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	TSoftObjectPtr<UNiagaraSystem> BurstDust = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke_Large.NS_DestructionSmoke_Large")));

	// Empty: the growth is silent.
	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	TSoftObjectPtr<UPurpleDeathSoundSet> Sounds;

	// A basic soldier in full growth lives this long, not counting the softer first two seconds.
	UPROPERTY(EditAnywhere, Config, Category = "Units", meta = (ClampMin = "0.5"))
	float SecondsToKillInfantry = 5.f;

	// The growth keeps eating for this long after a unit left it.
	UPROPERTY(EditAnywhere, Config, Category = "Units", meta = (ClampMin = "0"))
	float ExposureSeconds = 2.5f;

	UPROPERTY(EditAnywhere, Config, Category = "Heart", meta = (ClampMin = "1"))
	float HeartFrontCmPerSecond = 100.f;

	UPROPERTY(EditAnywhere, Config, Category = "Boils", meta = (ClampMin = "0", ClampMax = "8"))
	int32 MaxBoilsPerNest = 2;

	UPROPERTY(EditAnywhere, Config, Category = "Boils", meta = (ClampMin = "0", ClampMax = "8"))
	int32 MaxBoilsOfHeart = 4;

	UPROPERTY(EditAnywhere, Config, Category = "Boils", meta = (ClampMin = "1"))
	float BoilRegrowSeconds = 45.f;

	UPROPERTY(EditAnywhere, Config, Category = "Boils", meta = (ClampMin = "0", ClampMax = "2500"))
	float BoilHoleRadiusCm = 900.f;
};
