// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SoA_SmallArmsProjectiles/SoA_SmallArmsProjectilesPool.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SoA_TankProjectilesPool/SoA_TankProjectilesPool.h"
#include "SmallArmsProjectileManager.generated.h"

struct FRTSWeaponFlights;
struct FSoA_TankProjectilesPool;
class AProjectile;
class UNiagaraSystem;
class UNiagaraComponent;
class UTraceImpactVfxBatcher;
class USmallArmsMuzzleVfxBatcher;
class UAircraftStrafeImpactBatcher;
class UTankShellTrailBatcher;
class UBulletFlyByAudioSubsystem;
class UBulletStreamComponent;
enum class EWeaponName : uint32;
struct FSoA_SmallArmsProjectilesPool;

/** @brief Reuses tracer and shell effects and advances remote flights on the render clock. */
UCLASS()
class ASmallArmsProjectileManager : public AActor
{
	GENERATED_BODY()
public:
	FRTSWeaponFlights& NetCopy_Flights();
private:
	TSharedPtr<FRTSWeaponFlights> M_NetFlights;
	void NetCopy_AdvanceFlights();

	friend class AProjectile;

public:
	// Sets default values for this actor's properties
	ASmallArmsProjectileManager();

	/**
	 * @brief Updates the projetile pool with new data will render the projectile with niagara in the next tick.
	 * @param Position Start position of the projectile.
	 * @param EndPosition Final destination of the projectile.
	 * @param Type Type of projectile
	 * @param StartTime When the projectile was fired.
	 */
	void FireProjectile(
		const FVector& Position,
		const FVector& EndPosition,
		const int32 Type,
		const float StartTime);

	AProjectile* GetDormantTankProjectile();

	// Draws the impacts of all trace weapons with one Niagara system.
	UTraceImpactVfxBatcher* GetTraceImpactVfxBatcher() const { return M_TraceImpactVfxBatcher; }

	// Draws the muzzle flashes and powder smoke of all infantry small arms with one Niagara system.
	USmallArmsMuzzleVfxBatcher* GetSmallArmsMuzzleVfxBatcher() const { return M_SmallArmsMuzzleVfxBatcher; }

	// Draws the dirt spurts, debris, dust and sparks of every aircraft strafe gun with one Niagara system.
	UAircraftStrafeImpactBatcher* GetAircraftStrafeImpactBatcher() const { return M_AircraftStrafeImpactBatcher; }

	// Draws the tracer and smoke trail of every tank shell in flight with one Niagara system.
	UTankShellTrailBatcher* GetTankShellTrailBatcher() const { return M_TankShellTrailBatcher; }

	/** @return True for the trace weapons whose hits also get the MG 42 stream's flash and mist. */
	static bool GetHasStreamImpactFlash(EWeaponName WeaponName);

	/** @brief Draw the MG 42 stream's flash and mist on top of a trace weapon's own impact.
	 * @param LaunchLocation Muzzle of the round.
	 * @param HitLocation Where it landed.
	 */
	void DrawStreamImpactFlash(const FVector& LaunchLocation, const FVector& HitLocation);
	const FSoA_TankProjectilesPool& GetTankProjectilesPool() const { return M_TankProjectilesPool; }

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void InitProjectileManager(UNiagaraSystem* ProjectileSystem, TSubclassOf<AProjectile> TankProjectileClass);

	UPROPERTY(BlueprintReadWrite, Category = "Settings")
	FString NiagaraPositionArrayName;

	UPROPERTY(BlueprintReadWrite, Category = "Settings")
	FString NiagaraEndPositionArrayName;

	UPROPERTY(BlueprintReadWrite, Category = "Settings")
	FString NiagaraTypeArrayName;

	UPROPERTY(BlueprintReadWrite, Category = "Settings")
	FString NiagaraProjectileSpeedVarName;

public:
	// Called every frame
	virtual void Tick(float DeltaTime) override;

private:
	// Contains all the projectile data in a DOP style.
	FSoA_SmallArmsProjectilesPool M_SmallArmsProjectilePool;

	// The index of the last activated projectile.
	int32 M_LastActivatedProjectileIndex;

	bool bM_HasReportedPoolSaturation = false;

	// The tracer system draws every pool slot each frame, also with nothing in flight; it is hidden while idle.
	bool bM_AreTracersHidden = false;

	// Ticks in a row without a projectile in flight; tracers hide after a few so a fading tail is never cut.
	int32 M_TicksWithoutActiveProjectiles = 0;

	// Cached World pointer.
	TWeakObjectPtr<UWorld> M_World;

	// Hears every tracer to play bullet fly-bys near the camera focus; null when the world has none.
	TWeakObjectPtr<UBulletFlyByAudioSubsystem> M_FlyByAudio;

	UPROPERTY()
	TObjectPtr<UNiagaraComponent> M_NiagaraComponent;

	UPROPERTY()
	TObjectPtr<UTraceImpactVfxBatcher> M_TraceImpactVfxBatcher;

	UPROPERTY()
	TObjectPtr<USmallArmsMuzzleVfxBatcher> M_SmallArmsMuzzleVfxBatcher;

	UPROPERTY()
	TObjectPtr<UAircraftStrafeImpactBatcher> M_AircraftStrafeImpactBatcher;

	UPROPERTY()
	TObjectPtr<UTankShellTrailBatcher> M_TankShellTrailBatcher;

	// Made on the first flash, so matches without these weapons do not carry it.
	UPROPERTY(Transient)
	TObjectPtr<UBulletStreamComponent> M_StreamImpactFlash;

	bool EnsureSystemIsValid(TObjectPtr<UNiagaraSystem> System) const;
	bool EnsureWorldIsValid();
	bool GetIsValidNiagaraComponent();
	void OnPoolSaturated();

	/** @return The first available projectile index.
	 * @param bOutIsPoolSaturated if true then no projectiles are left!*/
	int32 FindDormantProjectileIndex(bool& bOutIsPoolSaturated) const;

	/** @return A free projectile index, after releasing the expired projectiles when none was free,
	 * or INDEX_NONE when every projectile is still in flight. */
	int32 FindDormantProjectileIndexReleasingExpired();

	/** @return How many projectiles were past their lifetime and are free to use again. */
	int32 ReleaseExpiredProjectiles(const double CurrentTime);

	void SetProjectileValues(const FVector& Position,
	                         const FVector& EndPosition,
	                         const int32 Type,
	                         const float StartTime,
	                         const double LifeTime,
	                         const int32 ProjectileIndex);

	/** @brief Update the LifeTime calculations of projectiles and updates niagara with the data
	 * @see UpdateNiagaraWithData */
	void UpdateProjectiles();

	/**
	 * @brief Propagates the data needed for bullet simulation to the Niagara system.
	 * @post Set the Position and EndPosition arrays to keep track between where the bullets travel.
	 * @post Set the combined array of {Type, StartTime, LifeTime} to keep track of the type of bullet,
	 * when it was fired and how long it will live.
	 * @note Ideally would use only one aggregated array to keep track of all data,
	 * but currently unreal engine only supports certain arrays of their derived data interfaces.
	 */
	inline void UpdateNiagaraWithData();

	/** @brief Hides the tracer system once no projectile has been in flight for a while (saves its idle draws). */
	void UpdateTracerVisibility();

	bool GetHasActiveProjectile() const;

	void SetTracersHidden(const bool bShouldHideTracers);

	void Debug_ProjectilePooling(const FString& Message) const;
	void Debug_AmountProjectilesActive() const;


	// --------------------- Tank Projectile --------------------- //

	// Determines the type of projectile to spawn.
	UPROPERTY()
	TSubclassOf<AProjectile> M_TankProjectileClass;

	// Visible to the garbage collector: a projectile the engine destroyed becomes null here instead of a dangling pointer.
	UPROPERTY()
	FSoA_TankProjectilesPool M_TankProjectilesPool;

	void OnTankProjectileDormant(const int32 Index);
};
