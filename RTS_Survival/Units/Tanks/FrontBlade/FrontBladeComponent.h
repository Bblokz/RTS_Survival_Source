// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FrontArmMotion.h"

#include "FrontBladeComponent.generated.h"

class ADestructableEnvActor;
class ATankMaster;
class UBehaviour;
class UMineRollerComponent;

/** @brief What the blade does and how far it reaches. Vehicle space, cm. */
USTRUCT(BlueprintType)
struct FFrontBladeSettings
{
	GENERATED_BODY()

	// Empty: the blade comes down by itself in front of something it can clear. Set: it is down while the vehicle has
	// this behaviour. The behaviour needs an icon, or a co-op guest is not told of it and sees the blade stay up.
	UPROPERTY(EditDefaultsOnly, Category = "Blade")
	TSubclassOf<UBehaviour> LoweringBehaviour;

	// Off for a plough: it only moves and lets the mine roller work; props, fences and paths keep the vehicle's own class.
	UPROPERTY(EditDefaultsOnly, Category = "Blade")
	bool bClearsProps = true;

	// At least the half width of the hull, or the tracks reach what the blade missed.
	UPROPERTY(EditDefaultsOnly, Category = "Blade", meta = (ClampMin = "1", Units = "Centimeters"))
	float HalfWidth = 118.f;

	// Ahead of the edge; must exceed top speed times SweepIntervalSeconds.
	UPROPERTY(EditDefaultsOnly, Category = "Blade", meta = (ClampMin = "0", Units = "Centimeters"))
	float ContactLeadCm = 60.f;

	// How early the blade comes down.
	UPROPERTY(EditDefaultsOnly, Category = "Blade", meta = (ClampMin = "0", Units = "Centimeters"))
	float LookAheadCm = 500.f;

	// The blade goes up this long after the last thing it could clear.
	UPROPERTY(EditDefaultsOnly, Category = "Blade", meta = (ClampMin = "0", Units = "Seconds"))
	float RaiseDelaySeconds = 1.5f;

	// TUNABLE: share of travel speed while it pushes something away.
	UPROPERTY(EditDefaultsOnly, Category = "Blade", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float PushSpeedShare = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Blade", meta = (ClampMin = "0.02", Units = "Seconds"))
	float SweepIntervalSeconds = 0.1f;
};

/**
 * @brief Clearing blade or plough in front of a tank: add it to the tank Blueprint and tag the blade mesh. The vehicle
 * then clears props (rubble, wrecks, hedgehogs) and plans through them as if it were one class heavier; see
 * FRTSCrushGate::GetCrushAgent. Walls, ruins and houses keep the vehicle's real class.
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UFrontBladeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFrontBladeComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	/**
	 * @return Whether this unit has a blade that clears props now; crush rules and path filters ask for it. With a
	 * LoweringBehaviour only while that is active: the path finder must not count on a raised blade.
	 */
	static bool GetHasBlade(const AActor* Actor);

	/** @return Props cleared so far; tests read it. */
	int32 GetClearedCount() const { return M_ClearedCount; }

	/** @return Whether the blade is on the ground now; tests read it. */
	bool GetIsDown() const { return M_Motion.GetIsOnGround(M_Arms); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Blade")
	FFrontArmSettings M_Arms;

	UPROPERTY(EditDefaultsOnly, Category = "Blade")
	FFrontBladeSettings M_Blade;

	UPROPERTY()
	FFrontArmMotion M_Motion;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Tank;
	bool GetIsValidTank() const;

	// Only on a plough: mines are the roller's job, it clears while the plough is on the ground.
	UPROPERTY()
	TWeakObjectPtr<UMineRollerComponent> M_MineRoller;

	FTimerHandle M_SweepTimer;
	double M_DownUntilSeconds = 0.0;
	double M_PushingUntilSeconds = 0.0;
	int32 M_ClearedCount = 0;
	// False while the Blueprint lacks the arms: the vehicle is then an ordinary one of its class.
	bool bM_IsSetUp = false;
	bool bM_IsSlowed = false;
	bool bM_IsLoweringBehaviourActive = false;

	bool GetCanClearProps() const;
	bool GetWantsDown() const;

	void Update();
	void UpdateMineRoller() const;
	void UpdateLoweringBehaviour();
	void UpdateSlowing(bool bIsPushing);
	void LookAhead();
	void ClearInFront();
	/**
	 * @brief Finds the props in a box ahead of the hull that the blade may clear.
	 * @param Reach How far the box goes beyond the lower edge, cm.
	 * @param OutFound Held weakly: one cleared prop can end another.
	 */
	void FindInFront(float Reach, TArray<TWeakObjectPtr<ADestructableEnvActor>>& OutFound) const;
	bool GetIsForBlade(ADestructableEnvActor& Prop) const;
};
