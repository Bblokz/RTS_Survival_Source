// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ActionCursorIndicatorTestSubsystem.generated.h"

class ACPPController;
class UW_ActionCursorIndicator;
enum class EAbilityID : uint8;

/**
 * @brief -ActionCursorIndicatorValidate on a unit test map: spawns a player tank, arms Rotate Towards through the
 * command card (ActivateActionButton), checks the cursor badge shows that button's icon, swaps to a second armed
 * ability, cancels with Esc, and checks the mouse cursor stays the plain arrow throughout.
 * Writes Saved/ActionCursorIndicatorTest/results.txt plus a screenshot and quits. Only built with RTS_WITH_MAP_TESTS.
 */
UCLASS()
class RTS_SURVIVAL_API UActionCursorIndicatorTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual TStatId GetStatId() const override;
	virtual void Tick(const float DeltaTime) override;
	// The controller pauses the map at start; the test unpauses it.
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	enum class EPhase : uint8
	{
		WaitingForStart,
		WaitingForTank,
		ArmedFirst,
		ArmedSecond,
		Cancelled,
		Finished
	};

	EPhase M_Phase = EPhase::WaitingForStart;
	double M_PhaseStartSeconds = -1.0;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Tank;

	int32 M_FirstButtonIndex = INDEX_NONE;
	int32 M_SecondButtonIndex = INDEX_NONE;
	bool bM_ScreenshotRequested = false;
	TArray<FString> M_Lines;
	int32 M_Failed = 0;

	void SetPhase(const EPhase NewPhase);
	double GetPhaseSeconds() const;
	void TickWaitingForStart(ACPPController& Controller);
	void TickWaitingForTank(ACPPController& Controller);
	void TickArmedFirst(ACPPController& Controller);
	void TickArmedSecond(ACPPController& Controller);
	void TickCancelled(const ACPPController& Controller);
	void SpawnTank();
	int32 FindButtonIndex(const EAbilityID AbilityId) const;
	/** @brief Checks the badge is shown with the icon of the given card button and the cursor is the plain arrow. */
	void CheckBadgeShowsButton(const ACPPController& Controller, const int32 ButtonIndex, const FString& Name);
	UW_ActionCursorIndicator* FindIndicatorWidget() const;
	UObject* GetBadgeIconResource(const UW_ActionCursorIndicator& Indicator) const;
	void Evaluate();
	void Check(const bool bCondition, const FString& Name, const FString& Detail = FString());
	bool FindGround(const FVector2D& XY, FVector& OutGround) const;
};
