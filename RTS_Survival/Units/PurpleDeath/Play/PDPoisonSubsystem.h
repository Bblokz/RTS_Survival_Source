// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "Subsystems/WorldSubsystem.h"
#include "PDPoisonSubsystem.generated.h"

class ASquadUnit;

/**
 * @brief Shows on a squad that at least one of its soldiers is poisoned. The damage itself comes from the subsystem,
 * because every soldier is poisoned on his own.
 */
UCLASS()
class UPDPoisonBehaviour : public UBehaviour
{
	GENERATED_BODY()

public:
	UPDPoisonBehaviour();
};

/**
 * @brief Host only: hurts stung soldiers a little longer. A new sting starts the time again; poison does not add up.
 * Clients see the health the host sends, like that of any other damage. Its timer only runs while somebody is poisoned.
 */
UCLASS()
class RTS_SURVIVAL_API UPDPoisonSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * @brief Poisons a soldier or starts the time of his poison again.
	 * @param Soldier A living soldier; creatures of the growth are immune.
	 * @param DamagePerSecond Damage per second.
	 * @param Seconds How long it lasts from now.
	 */
	void PoisonSoldier(ASquadUnit& Soldier, float DamagePerSecond, float Seconds);

	int32 GetPoisonedCount() const { return M_Poisoned.Num(); }

private:
	struct FPoison
	{
		float DamagePerSecond = 0.f;
		float SecondsLeft = 0.f;
	};

	TMap<TWeakObjectPtr<ASquadUnit>, FPoison> M_Poisoned;
	FTimerHandle M_RoundTimer;

	void StartRounds();
	void OnRound();
	static void ShowOnSquad(const ASquadUnit& Soldier);
};
