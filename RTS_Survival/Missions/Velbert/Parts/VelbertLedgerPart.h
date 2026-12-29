// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPart.h"

#include "VelbertLedgerPart.generated.h"

/**
 * @brief Writes into the log which fighting units the player gains and loses, so that a test run can tell what an attack
 * costs and what kills the men. Changes nothing in the game and does nothing in a shipping build.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertLedgerPart : public UVelbertPart
{
	GENERATED_BODY()

public:
	virtual void Hear(const FVelbertEvent& Event) override;
	virtual void Step(float Seconds) override;

private:
	struct FEntry
	{
		FString Name;
		FVector Place = FVector::ZeroVector;
	};

	void NoteLosses(const TArray<AActor*>& Living);
	void NoteGains(const TArray<AActor*>& Living);
	/** @brief One line per loss: what, where, how long after the last salvo, and the nearest enemy. */
	void LogLoss(const FEntry& Lost) const;

	TMap<TWeakObjectPtr<AActor>, FEntry> M_Units;
	float M_UntilNext = 0.f;
	// Since the howitzers fired; negative before the first salvo.
	float M_SinceSalvo = -1.f;
};
