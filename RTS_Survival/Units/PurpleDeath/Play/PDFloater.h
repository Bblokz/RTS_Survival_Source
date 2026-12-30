// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDFloatGround.h"
#include "PDFloatMotion.h"
#include "PDVehicle.h"
#include "PDFloater.generated.h"

/**
 * @brief A creature that does not touch the ground. It takes the orders of a vehicle but moves by itself: straight over
 * soldiers, vehicles and walls, round what is higher than it can pass. Nothing pushes it and it blocks nothing; weapons
 * and explosions hit it like any vehicle.
 * @note Setup in Blueprint: as APDVehicle.
 */
UCLASS(Abstract)
class RTS_SURVIVAL_API APDFloater : public APDVehicle
{
	GENERATED_BODY()

public:
	APDFloater(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetVelocity() const override;

	/** @return Whether it has a place to go to, by an order or on its own. */
	bool GetIsUnderway() const { return M_Motion.GetHasWay(); }

protected:
	virtual void BeginPlay_SetupNativeVehicle() override;
	virtual void OnUnitIdleAndNoNewCommands() override;

	virtual void ExecuteMoveCommand(const FVector MoveToLocation) override;
	virtual void TerminateMoveCommand() override;
	virtual void TerminateMoveCommandForMovementReplacement() override;
	virtual void ExecuteReverseCommand(const FVector ReverseToLocation) override;
	virtual void TerminateReverseCommand() override;
	virtual void TerminateReverseCommandForMovementReplacement() override;
	virtual bool ApplyRotateTowardsStep(const float RemainingYawDegrees, const float DeltaSeconds) override;

	/** What is higher than this above its ground it goes round. */
	virtual float GetClearanceCm() const { return 0.f; }
	/** How far its feet are above what is under it. */
	virtual float GetHoverCm() const { return 0.f; }
	/** Half the width of what looks at the ground for it. */
	virtual float GetLookRadiusCm() const { return 100.f; }
	/** How fast it gets to its speed. */
	virtual float GetAccelerationCms() const { return 0.f; }
	virtual float GetRiseCms() const { return 0.f; }
	/** Whether it lifts itself over walls; otherwise it keeps to the ground and they stand in it. */
	virtual bool GetRisesOverWalls() const { return true; }

	/** @brief Host: goes there without an order, such as after its prey. @return False when it cannot come nearer. */
	bool GoOnItsOwn(const FVector& Place);
	/** @brief Host: ends what GoOnItsOwn started; never touches the way of an order. */
	void StopOnItsOwn();
	/** @return Whether an order moves it now. */
	bool GetIsMovedByOrder() const { return M_Order != EAbilityID::IdIdle; }

	const FPDFloatGround& GetGround() const { return M_Ground; }
	/** @return Height of the ground it counts from, without walls. */
	float GetFloorHeight() const { return M_Floor.GetHeight(); }

private:
	FPDFloatMotion M_Motion;
	FPDFloatGround M_Ground;
	FPDFloatFloor M_Floor = FPDFloatFloor(0.f, 0.f);
	FVector M_LastFloorPlace = FVector::ZeroVector;
	// What is highest under it, and the walls before it.
	float M_HeightUnder = 0.f;
	TArray<FPDFloatWall> M_Walls;
	float M_SecondsToLook = 0.f;
	float M_SecondsToNewWay = 0.f;
	float M_SpeedCms = 0.f;
	bool bM_IsFloating = false;

	// The order that moves it, idle without one, and whether that order ends at the next frame.
	EAbilityID M_Order = EAbilityID::IdIdle;
	bool bM_IsOrderOver = false;

	float M_SecondsFalling = 0.f;
	float M_FallFromHeight = 0.f;
	float M_FallToHeight = 0.f;

	/** @brief Takes it off its physics, when the game has switched that on. @return Whether it floats. */
	bool EnsureFloating();
	/** Starts anew from where the game has put it, such as beside the building that made it. */
	void AdoptPlace();
	/** @return The way from here; empty when it cannot come any nearer. */
	TArray<FVector> FindWayTo(const FVector& Place) const;
	void StartOrder(EAbilityID Order, const FVector& Place);
	/** Lets go of the way unless the next order moves it as well. */
	void EndOrder();
	void FinishOrder();
	void LookAtGround(float DeltaSeconds);
	/** Notes the walls on its way, and the ground of its next step. */
	void LookAhead();
	/**
	 * @brief Looks for another way when a house stands in this one.
	 * @note The vehicles' navigation learns of a new building a moment later than the building stands there.
	 */
	void GoRoundWhatIsNew();
	FPDFloatLimits GetLimits() const;
	/** On every machine: the dead body comes down to the ground. */
	void Fall(float DeltaSeconds);
};
