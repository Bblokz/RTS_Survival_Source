// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HealthBarCursorPickTestSubsystem.generated.h"

class AActor;
class ASquadController;
class UHealthComponent;

UENUM()
enum class EHealthBarCursorPickTestPhase : uint8
{
	WaitingForStart,
	// Own tank, enemy tank and own squad are out with forced-visible bars; waits until Slate has painted them.
	WaitingForBars,
	Finished
};

/**
 * @brief Map test for clicking health bars (-HealthBarCursorPickValidate; needs rendering, so run it with
 * -RenderOffscreen, not -nullrhi). Spawns an own tank, an enemy tank and an own squad in the middle of the view,
 * waits until their bars are painted, then hands the centre of each bar's painted geometry to
 * FHealthBarCursorPick, the picker every click and the hover use: each bar must give its unit (the squad's bar one
 * of its soldiers), a spot away from every bar must give nothing. The real cursor is never moved.
 * Logs RTS_HPBARPICK_TEST; not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UHealthBarCursorPickTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EHealthBarCursorPickTestPhase M_Phase = EHealthBarCursorPickTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	int32 M_FailedCheckCount = 0;
	int32 M_PassedCheckCount = 0;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_OwnTank;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_EnemyTank;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_OwnSquad;

	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	void Finish();
	void StartGameAndUnpause() const;

	void TickWaitingForStart();
	void TickWaitingForBars();

	bool GetViewCentreOnGround(FVector& OutLocation, FVector& OutViewRight) const;
	AActor* SpawnTank(const FVector& Location, uint8 Player) const;
	void RequestSquad(const FVector& Location);
	static UHealthComponent* GetBarHealthComponent(const AActor* Unit);
	static bool GetIsBarPainted(const UHealthComponent* HealthComponent);
	void CheckBarPicksUnit(const UHealthComponent* HealthComponent, const FString& Label, const AActor* ExpectedUnit,
	                       const ASquadController* ExpectedSquad);
	void CheckSpotAwayFromBarsPicksNothing();
	void CheckSquadBarAboveSoldier(const UHealthComponent* SquadBar);
};
