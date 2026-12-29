// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "RuinSwapProbe.generated.h"

class ASquadController;
class ASquadUnit;

/**
 * @brief Host, -RTSRuinFallSwap together with -RTSRuinFallLeaves=<n> and -RTSRuinFallNoShots: in the last seconds before the
 * guest leaves, soldiers die whose better weapon goes to a comrade. Their bodies lie there with a noted weapon while the world
 * is saved for the guest's return, which once refused that save for ever. RTS_RUINSWAP lines.
 */
UCLASS()
class URuinSwapProbe : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	// The host's world stands still while the guest is away; that is when the bodies are counted.
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	struct FBody
	{
		TWeakObjectPtr<ASquadUnit> Soldier;
		double DiedAt = 0.;
		bool bNoted = false;
	};

	/** @brief One soldier with a better weapon than the worst of its squad dies. */
	void KillOne();
	/** @return The soldier with the best weapon, nullptr when all weapons of this squad are worth the same. */
	static ASquadUnit* FindBestArmed(ASquadController& Squad);
	/** @brief The world has just stopped for the guest: which of the bodies still lie there. */
	void LogBodies();
	/** @brief Host and guest: how many living soldiers of each kind carry which weapon; a comrade with a swapped one stands out. */
	void LogWeapons() const;

	TArray<FBody> M_Bodies;
	// The clock of the match.
	double M_Seconds = 0.;
	double M_TogetherSince = -1.;
	double M_NextDeath = 0.;
	int32 M_WeaponStep = INDEX_NONE;
};
