// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/TeamWeapons/CrewPositions/CrewPositionType.h"
#include "TeamWeaponCrewMontages.generated.h"

class UAnimMontage;

/**
 * @brief One playable crew configuration; used as the base of a crew role and as the payload of an override.
 * Assign montages to the FullBody slot so they override the weapon aim offset while the crew operates the weapon.
 */
USTRUCT(BlueprintType)
struct FTeamWeaponCrewMontageEntry
{
	GENERATED_BODY()

	bool GetHasMontage() const { return Montage != nullptr; }
	bool GetHasIdleLoopMontage() const { return IdleLoopMontage != nullptr; }

	/**
	 * @param bIsOnWeaponRightSide True when the operator's crew position is on the weapon's right (local +Y).
	 * @return Copy of this entry; for a left side operator Montage is LeftSideMontage when one is assigned.
	 */
	FTeamWeaponCrewMontageEntry GetEntryForSide(const bool bIsOnWeaponRightSide) const;

	// Full body montage. Null means: play nothing for this role (no error is reported).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	TObjectPtr<UAnimMontage> Montage = nullptr;

	// Operator whose crew position is on the weapon's left (local -Y), usually the mirrored clip.
	// Null reuses Montage. Lets two loaders of the same role work on opposite sides of the breech.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	TObjectPtr<UAnimMontage> LeftSideMontage = nullptr;

	// Looping roles: straight play-rate multiplier.
	// Reacting roles: multiplied with the reload-synced play rate.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew", meta = (ClampMin = "0.01"))
	float PlayRate = 1.0f;

	// False: Montage loops while the operator is in position on the deployed weapon.
	// True: Montage plays once per reload start of the first weapon and is stretched to the reload time.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	bool bReactToWeaponFire = false;

	// Only used when bReactToWeaponFire. Loops between reactions; null means normal idle between reactions.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew",
		meta = (EditCondition = "bReactToWeaponFire"))
	TObjectPtr<UAnimMontage> IdleLoopMontage = nullptr;

	// Left operator's waiting pose when two crew members carry different props.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew",
		meta = (EditCondition = "bReactToWeaponFire"))
	TObjectPtr<UAnimMontage> LeftSideIdleLoopMontage = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew",
		meta = (EditCondition = "bReactToWeaponFire", ClampMin = "0.01"))
	float IdleLoopPlayRate = 1.0f;
};

/**
 * @brief One override serves every squad subtype listed in SquadSubtypes.
 * Lets a single crouched spotter montage cover all mortar squads without duplicating the entry.
 */
USTRUCT(BlueprintType)
struct FTeamWeaponCrewMontageOverride
{
	GENERATED_BODY()

	bool GetAppliesToSubtype(const ESquadSubtype TeamWeaponSquadSubtype) const
	{
		return SquadSubtypes.Contains(TeamWeaponSquadSubtype);
	}

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	TArray<ESquadSubtype> SquadSubtypes;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	FTeamWeaponCrewMontageEntry Entry;
};

/**
 * @brief Base entry for one crew role plus the subtype overrides that replace it.
 * The first override whose subtype list contains the team weapon squad subtype wins.
 */
USTRUCT(BlueprintType)
struct FTeamWeaponCrewMontage
{
	GENERATED_BODY()

	/**
	 * @brief Resolves the entry for the provided subtype so overrides stay a pure data lookup.
	 * @param TeamWeaponSquadSubtype Subtype of the team weapon squad used as override key.
	 * @return The first matching override entry, otherwise the base entry.
	 */
	const FTeamWeaponCrewMontageEntry& ResolveEntry(const ESquadSubtype TeamWeaponSquadSubtype) const;

	// Used by every team weapon squad that has no matching override.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	FTeamWeaponCrewMontageEntry Base;

	// First override whose SquadSubtypes contains the team weapon squad subtype wins.
	// An override with a null montage deliberately disables this role for the listed subtypes.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	TArray<FTeamWeaponCrewMontageOverride> Overrides;
};

/**
 * @brief Designer container with one crew montage per crew position type of a team weapon.
 * Set on the squad unit animation instance defaults; resolved per operator by the team weapon controller.
 */
USTRUCT(BlueprintType)
struct FTeamWeaponCrewMontages
{
	GENERATED_BODY()

	FTeamWeaponCrewMontages();

	/**
	 * @brief Picks the entry a crew member must play for its role and team weapon squad subtype.
	 * @param CrewRole Crew position type the operator was assigned to.
	 * @param TeamWeaponSquadSubtype Subtype of the team weapon squad used as override key.
	 * @return Matching override entry, else the base entry; nullptr for ECrewPositionType::None.
	 */
	const FTeamWeaponCrewMontageEntry* ResolveEntry(const ECrewPositionType CrewRole,
	                                                const ESquadSubtype TeamWeaponSquadSubtype) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	FTeamWeaponCrewMontage Gunner;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	FTeamWeaponCrewMontage Loader;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	FTeamWeaponCrewMontage Spotter;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	FTeamWeaponCrewMontage AdditionalLoader;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	FTeamWeaponCrewMontage Commander;

private:
	const FTeamWeaponCrewMontage* GetMontageForRole(const ECrewPositionType CrewRole) const;
};

/** The team weapon transitions a crew member plays a one-shot full body montage for. */
UENUM(BlueprintType)
enum class ETeamWeaponCrewTransition : uint8
{
	Deploy,
	Pack
};

/**
 * @brief Montage an operator plays once while the team weapon deploys or packs, per side of the weapon.
 * Authored in place, starting and ending standing and facing downrange like the operator on its crew position.
 */
USTRUCT(BlueprintType)
struct FTeamWeaponCrewTransitionSideMontages
{
	GENERATED_BODY()

	/**
	 * @param bIsOnWeaponRightSide True when the operator's crew position is on the weapon's right (local +Y).
	 * @return The montage for that side; the left side falls back to the right side montage. Null plays nothing.
	 */
	UAnimMontage* GetMontageForSide(const bool bIsOnWeaponRightSide) const;

	// Operator whose crew position is on the weapon's right (local +Y). Null means: play nothing.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	TObjectPtr<UAnimMontage> RightSideMontage = nullptr;

	// Operator on the weapon's left (local -Y), usually the mirrored clip. Null reuses RightSideMontage.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	TObjectPtr<UAnimMontage> LeftSideMontage = nullptr;
};

/** Deploy and pack montage of one crew role that does not work a trail of its own side; null plays nothing. */
USTRUCT(BlueprintType)
struct FTeamWeaponCrewTransitionRoleMontages
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	TObjectPtr<UAnimMontage> Deploy = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	TObjectPtr<UAnimMontage> Pack = nullptr;
};

/**
 * @brief Deploy and pack montages shared by one family of team weapons (all howitzers, all anti-tank guns, ...).
 * Each montage is stretched so it ends when the weapon finishes deploying or packing.
 */
USTRUCT(BlueprintType)
struct FTeamWeaponCrewTransitionMontageSet
{
	GENERATED_BODY()

	const FTeamWeaponCrewTransitionSideMontages& GetSideMontages(const ETeamWeaponCrewTransition Transition) const;

	/**
	 * @param Transition Whether the team weapon deploys or packs.
	 * @param CrewRole Role of the operator's crew position; an entry in RoleMontages wins over the side montages.
	 * @param bIsOnWeaponRightSide True when the operator's crew position is on the weapon's right (local +Y).
	 * @return The montage the operator plays; null plays nothing.
	 */
	UAnimMontage* GetMontage(const ETeamWeaponCrewTransition Transition, const ECrewPositionType CrewRole,
	                         const bool bIsOnWeaponRightSide) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	FTeamWeaponCrewTransitionSideMontages Deploy;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	FTeamWeaponCrewTransitionSideMontages Pack;

	// Roles that do something else than the man at the trail on their side, e.g. a loader up on the gun platform.
	// An entry without montages keeps the regular animation of that role.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	TMap<ECrewPositionType, FTeamWeaponCrewTransitionRoleMontages> RoleMontages;

	// Multiplied with the play rate that stretches the montage over the deployment time.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew", meta = (ClampMin = "0.01"))
	float PlayRate = 1.0f;
};

/** One override serves every team weapon squad subtype listed, e.g. one entry for all howitzers. */
USTRUCT(BlueprintType)
struct FTeamWeaponCrewTransitionMontageOverride
{
	GENERATED_BODY()

	bool GetAppliesToSubtype(const ESquadSubtype TeamWeaponSquadSubtype) const
	{
		return SquadSubtypes.Contains(TeamWeaponSquadSubtype);
	}

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	TArray<ESquadSubtype> SquadSubtypes;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	FTeamWeaponCrewTransitionMontageSet MontageSet;
};

/**
 * @brief Designer container for the montages operators play while their team weapon deploys or packs.
 * Purely additive: a weapon without montages deploys and packs exactly as before.
 */
USTRUCT(BlueprintType)
struct FTeamWeaponCrewTransitionMontages
{
	GENERATED_BODY()

	/**
	 * @param TeamWeaponSquadSubtype Subtype of the team weapon squad used as override key.
	 * @return The first override whose subtype list contains the subtype, otherwise the base set.
	 */
	const FTeamWeaponCrewTransitionMontageSet& ResolveSet(const ESquadSubtype TeamWeaponSquadSubtype) const;

	// Used by every team weapon squad that has no matching override; empty means those crews play nothing.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	FTeamWeaponCrewTransitionMontageSet Base;

	// First override whose SquadSubtypes contains the team weapon squad subtype wins.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Team Weapon Crew")
	TArray<FTeamWeaponCrewTransitionMontageOverride> Overrides;
};
