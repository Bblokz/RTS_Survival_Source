// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WarsawDeathTuning.h"
#include "WarsawDeathSite.generated.h"

/**
 * @brief A placed spot where grain has been rotting since before the mission: the first truck in Praga, the barge in the
 * dry river. It opens by itself in its stage and lives until it is shot. Props are components of the Blueprint.
 */
UCLASS()
class RTS_SURVIVAL_API AWarsawDeathSite : public AActor
{
	GENERATED_BODY()

public:
	AWarsawDeathSite();

	bool GetOpensInPhase(const EWarsawDeathPhase Phase) const { return not bM_HasOpened && Phase >= OpensIn; }
	// The mission skipped the stage in which this site would have crept out.
	bool GetIsLateIn(const EWarsawDeathPhase Phase) const { return Phase > OpensIn; }
	void MarkOpened() { bM_HasOpened = true; }
	FVector GetGrowthLocation() const;
	float GetReachCm() const { return ReachCm; }
	float GetFrontCmPerSecond() const { return FrontCmPerSecond; }

	/** @brief For tests that spawn a site without a Blueprint. */
	void Setup(const UWarsawDeathTuning* NewTuning, EWarsawDeathPhase NewOpensIn, float NewReachCm, float NewFront);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<USceneComponent> M_Root;

	UPROPERTY(EditAnywhere, Category = "Purple Death")
	TObjectPtr<const UWarsawDeathTuning> Tuning;

	UPROPERTY(EditAnywhere, Category = "Purple Death")
	EWarsawDeathPhase OpensIn = EWarsawDeathPhase::Praga;

	UPROPERTY(EditAnywhere, Category = "Purple Death", meta = (ClampMin = "600"))
	float ReachCm = 900.f;

	UPROPERTY(EditAnywhere, Category = "Purple Death", meta = (ClampMin = "0.1"))
	float FrontCmPerSecond = 90.f;

	// Where the grain lies, from the actor's origin.
	UPROPERTY(EditAnywhere, Category = "Purple Death", meta = (MakeEditWidget = "true"))
	FVector GrainOffset = FVector::ZeroVector;

	bool bM_HasOpened = false;
	FTimerHandle M_RegisterTimer;

	void Register();
};
