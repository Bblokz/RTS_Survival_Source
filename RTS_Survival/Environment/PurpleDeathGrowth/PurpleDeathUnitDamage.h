// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

class FPurpleDeathField;
class UGameUnitManager;
class UHealthComponent;
class UWorld;
enum class ETargetTypeIcon : uint8;

/** @brief How the cover eats at units in one step. */
struct FPurpleDeathAppetite
{
	float SecondsToKillInfantry = 0.f;
	// It goes on for this long after a unit left the cover.
	float ExposureSeconds = 0.f;
	// Factor of the difficulty.
	float DamageMlt = 1.f;
	float VehicleMlt = 1.f;
	// The growth swallows vehicles, so its radiation leaves them the last bit of health.
	bool bTakesVehicles = false;
};

/**
 * @brief Eats at every unit that stands in the growth, on the host only. One player's units are looked at per step, so
 * the cost stays small and spread out. Aircraft fly over it and never burn.
 */
class FPurpleDeathUnitDamage
{
public:
	/**
	 * @brief Does the step that is due, if any.
	 * @param World World of the units.
	 * @param Field Where the growth is.
	 * @param Time Growth time.
	 * @param Appetite Numbers of the balance.
	 */
	void Update(const UWorld& World, const FPurpleDeathField& Field, float Time, const FPurpleDeathAppetite& Appetite);
	void Reset();

	int32 GetInfantryLost(int32 Player) const;
	// A soldier that a spine killed.
	void NoteInfantryLost(int32 Player);
	float GetVehicleDamageSeconds(int32 Player) const;
	/** @return Share of the radiation that gets through this armour; 0 for hazmat suits. */
	static float GetRadiationMlt(ETargetTypeIcon Armour);

private:
	struct FExposure
	{
		float LastThickness = 0.f;
		float StartTime = 0.f;
		float EndTime = 0.f;
	};

	struct FHit
	{
		TWeakObjectPtr<AActor> Unit;
		float Damage = 0.f;
	};

	TMap<TWeakObjectPtr<AActor>, FExposure> M_Exposures;
	int32 M_InfantryLost[RTSPlayers::PlayerArraySize] = {};
	float M_VehicleSeconds[RTSPlayers::PlayerArraySize] = {};
	float M_NextStepTime = 0.f;
	int32 M_NextPlayer = 1;
	float M_ExposureSeconds = 0.f;

	void DamageInfantry(const UGameUnitManager& Units, const FPurpleDeathField& Field, int32 Player, float Time,
	                    float FullDamage);
	void DamageVehicles(const UGameUnitManager& Units, const FPurpleDeathField& Field, int32 Player, float Time,
	                    float FullDamage, bool bTakesVehicles);
	/** @return How deep the unit is in it, 0 when it left longer ago than the growth sticks. */
	float UpdateExposure(AActor& Unit, const FPurpleDeathField& Field, float Time);
	static float GetSoftStart(const FExposure& Exposure, float Time);
	void ForgetOldExposures(float Time);
	static float GetArmourMlt(const AActor& Unit, const UHealthComponent* Health);
};
