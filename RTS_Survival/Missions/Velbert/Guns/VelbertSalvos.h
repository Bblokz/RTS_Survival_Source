// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"
#include "UObject/Object.h"

#include "VelbertSalvos.generated.h"

class ASmallArmsProjectileManager;
class AProjectile;
class AVelbertDirector;
struct FVelbertFighterNumbers;
class AVelbertShellMark;
class UMaterialInterface;
class UWeaponState;
struct FWeaponData;

/** One shell on its way. */
struct FVelbertShell
{
	// Null when the pool had none left; the shell then counts as down after its flight time.
	TWeakObjectPtr<AProjectile> Projectile;
	// The pool uses projectiles again; this number tells whether it is still our flight.
	uint32 Launch = 0;
	float FlownSeconds = 0.f;
};

/** Some shells fired at one place. */
struct FVelbertSalvo
{
	FVector Centre = FVector::ZeroVector;
	TWeakObjectPtr<AVelbertShellMark> Ring;
	TArray<FVelbertShell> InAir;
	int32 Fired = 0;
	int32 Left = 0;
	float UntilShell = 0.f;
	bool bHasLanded = false;
	// Of a film: the effect without damage, and nobody counts it.
	bool bIsHarmless = false;
	float ShellSeconds = 0.f;
	// What its ring counts down in all, until the first shell lands.
	float ClockSeconds = 0.f;
};

/**
 * @brief Salvos from the first shot to the last shell on the ground, and the rings they fall in. Launches real shells of
 * the game from the muzzle, on an arc of its own, so the range of the gun that is seen does not matter.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertSalvos : public UObject
{
	GENERATED_BODY()

public:
	void Begin(AVelbertDirector& Director);
	/** @brief Takes everything out of the world without an explosion or a report. */
	void Clear();

	/** @brief Shows the ring of the place the guns aim at; None takes it away. Does nothing when it is so already. */
	void Aim(EVelbertPlace Place);
	void Fire(EVelbertPlace Place, int32 Shells);
	/** @param WithinSeconds Time from the first to the last shell. */
	void FireForFilm(const FVector& Centre, int32 Shells, float WithinSeconds);
	/** @param Guns The living howitzers that can shoot; without any the rest of a salvo is not fired. */
	void Step(float Seconds, const TArray<AActor*>& Guns);

	bool GetIsInAir() const { return not M_Salvos.IsEmpty(); }
	/** @return Seconds until the first shell of a fired salvo lands, or FVelbertState::NotYet. */
	float GetSecondsToLanding() const;
	/**
	 * @brief The mills and the halls of a lie stand further apart than the shells scatter, so a salvo is laid on one of them.
	 * @return On the ground: the standing mill or hall next to the guns, else the middle of the place.
	 */
	FVector FindTarget(EVelbertPlace Place) const;

private:
	const FVelbertFighterNumbers& GetNumbers() const;
	/** @return Seconds until its first shell lands; 0 once it has. */
	float GetSecondsToLanding(const FVelbertSalvo& Salvo) const;
	/** @return Seconds from taking aim to the first shell on the ground. */
	float GetAimClockSeconds() const;
	/** @brief Every ring shows how near its shells are; a checkpoint in the middle of an aim starts in the middle of the clock. */
	void StepClocks() const;
	AVelbertShellMark* LayRing(const FVector& Centre) const;
	void StepShots(FVelbertSalvo& Salvo, float Seconds, const TArray<AActor*>& Guns);
	void StepShells(FVelbertSalvo& Salvo, float Seconds) const;
	void Launch(FVelbertSalvo& Salvo, const TArray<AActor*>& Guns);
	/** @return The data of a howitzer shell as it is fired; the weapon of the gun when the table has none. */
	FWeaponData MakeShellData(const UWeaponState* Weapon);
	/** @brief Asks for the pool of shells; the answer may come at once or later. */
	void FindPool();

	TWeakObjectPtr<AVelbertDirector> M_Director;
	TWeakObjectPtr<ASmallArmsProjectileManager> M_Pool;
	TWeakObjectPtr<AVelbertShellMark> M_AimRing;
	EVelbertPlace M_AimPlace = EVelbertPlace::None;
	// The salvo falls where its ring lies, also when the building there is gone by then.
	FVector M_AimCentre = FVector::ZeroVector;
	TArray<FVelbertSalvo> M_Salvos;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_RingMaterial = nullptr;
	// Never fires: only works out what the change to a high-explosive shell does to the data.
	UPROPERTY()
	TObjectPtr<UWeaponState> M_Calculator = nullptr;
};
