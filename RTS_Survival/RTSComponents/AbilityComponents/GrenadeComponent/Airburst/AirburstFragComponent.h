#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "AirburstFragComponent.generated.h"

class UNiagaraSystem;
class UNiagaraComponent;
class UInstancedStaticMeshComponent;
struct FUnitAbilityEntry;

/** @brief Per-cast snapshot. In-flight grenades survive loss of the casting unit. */
USTRUCT(BlueprintType)
struct FAirburstFragSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Airburst", meta=(ClampMin="1", ClampMax="32"))
	int32 GrenadeCount = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Airburst", meta=(ClampMin="1"))
	float CastRange = 3000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Airburst", meta=(ClampMin="0"))
	float DamagePerGrenade = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Airburst", meta=(ClampMin="0"))
	float ArmorPenMm = 15.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Airburst", meta=(ClampMin="1"))
	float AoeRadius = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Airburst", meta=(ClampMin="0"))
	float MinDispersion = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Airburst", meta=(ClampMin="0"))
	float MaxDispersion = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Airburst", meta=(ClampMin="1"))
	float BurstHeight = 240.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Airburst", meta=(ClampMin="0"))
	int32 CooldownSeconds = 30;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Airburst")
	FName TurretSocket = TEXT("AirburstRoofLaunch");
};

/** @brief Adds the location-targeted airburst command to vehicles or squads. */
UCLASS(ClassGroup=(RTS), meta=(BlueprintSpawnableComponent))
class UAirburstFragComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Airburst", meta=(ClampMin="-1"))
	int32 PreferredAbilityIndex = INDEX_NONE;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Airburst")
	FAirburstFragSettings Settings;

	FUnitAbilityEntry MakeAbilityEntry() const;
	bool CanCast(const FVector& Target) const;
	void Launch(const FVector& Target) const;
	static TArray<FVector> MakeOffsets(const FAirburstFragSettings& Config, FRandomStream& Random);

protected:
	virtual void BeginPlay() override;

private:
	void AddCard();
	bool ResolveOrigin(FVector& OutOrigin) const;
};

/** @brief A collision-free flight followed by a single overhead burst and a short shower of ground impacts. */
UCLASS()
class AAirburstFragFlight : public AActor
{
	GENERATED_BODY()

public:
	AAirburstFragFlight();
	static void NetCopy_Launch(const struct FRTSNetCuePlayArgs& Args);
	void Start(const FAirburstFragSettings& Settings, const FVector& Target, int32 Player, float Delay, bool bRedTrail);
	virtual void Tick(float DeltaSeconds) override;
	FVector GetBurstPoint() const { return M_Burst; }
	FVector GetFootprint() const { return M_Footprint; }
	bool HasBurst() const { return bM_Burst; }

private:
	FVector FlightPoint(double Alpha) const;
	void DrawTrail(float Alpha);
	void Detonate();
	void UpdateStreaks(float Time);
	void StartVisuals();
	void ApplySovietTrailColor();

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_Grenade;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> M_Streaks;

	UPROPERTY()
	TObjectPtr<UNiagaraComponent> M_Trail;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> M_Flash;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> M_GroundHit;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> M_TrailSystem;

	FAirburstFragSettings M_Config;
	FVector M_Start = FVector::ZeroVector;
	FVector M_Footprint = FVector::ZeroVector;
	FVector M_Burst = FVector::ZeroVector;
	TArray<FVector> M_Impacts;
	int32 M_Player = INDEX_NONE;
	float M_Time = 0.f;
	// The replay must remain cosmetic if the connection closes mid-flight.
	TOptional<int32> M_ReplaySeed;
	bool bM_Burst = false;
	bool bM_Launched = false;
};
