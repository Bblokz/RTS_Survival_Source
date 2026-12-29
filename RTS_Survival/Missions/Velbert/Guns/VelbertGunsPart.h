// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertDrivers.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPart.h"

#include "VelbertGunsPart.generated.h"

class UVelbertAmmoTrucks;
class UVelbertSalvos;
struct FVelbertGunPost;
struct FVelbertUnits;

/**
 * @brief The howitzers: they stand at a gun place, fire real shells at what the rules chose, hook up and drive to the next
 * place, and get ammunition by truck. Draws the ring on the ground where a salvo will fall.
 * @note The guns never shoot by themselves. UVelbertSalvos launches the shells from their muzzles.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertGunsPart : public UVelbertPart
{
	GENERATED_BODY()

public:
	virtual void Match(const FVelbertState& State, bool bInstant) override;
	virtual void Hear(const FVelbertEvent& Event) override;
	virtual void Step(float Seconds) override;

	/** @return True from the first shot of a salvo until its last shell is down. */
	bool GetIsSalvoInAir() const;
	/** @return Where the living howitzers are, or their gun place while none is on the map. */
	FVector GetGunsPlace() const;
	int32 CountGuns() const;
	/** @return Howitzers that were asked for and still load. */
	int32 CountComingGuns() const;
	/** @return Seconds until the first shell lands: aiming, then flight; negative without a target. */
	float GetSecondsToImpact() const;
	/** @return The ammunition trucks on the road. */
	TArray<FVector> GetTruckPlaces() const;

	/** @brief The effect of a salvo without damage; nothing of the mission counts it. */
	void FireForFilm(const FVector& Centre, int32 Shells, float WithinSeconds);

	/** @brief Kills all howitzers (console). */
	void KillGunsNow();
	/** @brief Kills the ammunition truck that is on the road (console). @return False when there is none. */
	bool KillTruckNow();
	/** @return The howitzers that shoot: those in place, or all that live while none is. */
	TArray<AActor*> FindShooters() const;
	/** @return One line for the console and for scripts. */
	FString Describe() const;

protected:
	virtual void OnBegin() override;

private:
	/** @brief Takes all units away and starts again from the state; only for a jump. */
	void Rebuild(const FVelbertState& State);
	void AddDrivers(const FVelbertUnits& Units, bool bAreGuns);
	/** @brief Everybody appears at the gun place, or on the road to it while the guns move. */
	void PlaceDrivers(const FVelbertState& State);
	/** @brief The rules sent the guns on; two moves in one batch become one road. */
	void SendTo(int32 GunPlace);
	/** @brief A howitzer takes the lanes of its pads, the escort the plain road. */
	void SendDriver(FVelbertDriver& Driver, const TArray<FVector>& Road, const FVelbertGunPost& Post, int32 Index) const;

	void StepSpawns();
	void StepDrivers(float Seconds);
	/** @brief Aim ring and facing follow the target of the rules. */
	void StepAim();
	/** @brief Reports arrival, and puts late vehicles in place once the rules count the guns as ready. */
	void StepMove(float Seconds);
	void OnUnitArrived(int32 Id, AActor* Unit);
	void NoticeDeaths();

	UPROPERTY()
	TObjectPtr<UVelbertSalvos> M_Salvos = nullptr;
	UPROPERTY()
	TObjectPtr<UVelbertAmmoTrucks> M_Trucks = nullptr;

	TArray<FVelbertDriver> M_Drivers;
	int32 M_NextId = 0;
	// Where the drivers were sent last, 0-2.
	int32 M_GunPlace = 0;
	float M_UntilHelp = 0.f;
	// A howitzer was shot; guns that could never be made are no loss.
	bool bM_LostGun = false;
};
