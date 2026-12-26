// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyTypes.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawPart.h"

#include "WarsawConvoysPart.generated.h"

class AConvoy;
class AEnemyConvoyRoute;
class AWarsawConvoyRoute;
class UConvoyDefinition;

/** @brief Sends the grain convoys. Each one gets its own route actor, so two may be on the road at once. */
UCLASS()
class RTS_SURVIVAL_API UWarsawConvoysPart : public UWarsawPart
{
	GENERATED_BODY()

public:
	virtual void Hear(const FWarsawEvent& Event) override;
	virtual void Step(float Seconds) override;
	/** @brief Puts the convoy that would be on the road at this minute back on its way. */
	virtual void ApplyCheckpoint(const FWarsawCheckpoint& Checkpoint) override;

	/** @return The convoys on the road (their trucks not all captured, destroyed or through). */
	TArray<AWarsawConvoyRoute*> GetRunning() const;
	/** @brief The next convoy gets a road in the air, to test what happens when a convoy cannot start (console). */
	void BreakNextRoad() { bM_BreaksNextRoad = true; }

protected:
	virtual void OnBegin() override;

private:
	/** @param SecondsOnRoad How long it has been driving already; only a checkpoint starts it further along. */
	void Send(EWarsawRoad Road, int32 Number, float SecondsOnRoad);
	/** @return The path without the part the convoy has behind it; empty when it would have left the map. */
	TArray<FVector> CutPath(const TArray<FVector>& Path, float SecondsOnRoad) const;
	int32 GetGuardTier(int32 Number) const;
	/** @return Road speed of the column in cm/s. */
	float GetSpeed() const;

	/** @brief A route reports a start although it finds no way later, so its convoy is looked for. */
	void ReportMissing(AWarsawConvoyRoute& Route);
	void LetGo(AWarsawConvoyRoute& Route);

	/** @brief The flanks of a column walk beside the road, where they slip down banks and into ditches they cannot leave. */
	void HelpEscortsUp();
	static void GroundEscort(const AConvoy& Convoy, AActor* Unit);

	UFUNCTION()
	void OnStarted(AEnemyConvoyRoute* Route, AConvoy* Convoy);

	UFUNCTION()
	void OnFinished(AEnemyConvoyRoute* Route, AConvoy* Convoy, EConvoyOutcome Outcome);

	UPROPERTY()
	TArray<TObjectPtr<AWarsawConvoyRoute>> M_Routes;

	UPROPERTY()
	TObjectPtr<UConvoyDefinition> M_Definition;

	TArray<TWeakObjectPtr<AConvoy>> M_Convoys;
	float M_SecondsToEscortCheck = 0.f;

	bool bM_BreaksNextRoad = false;
};
