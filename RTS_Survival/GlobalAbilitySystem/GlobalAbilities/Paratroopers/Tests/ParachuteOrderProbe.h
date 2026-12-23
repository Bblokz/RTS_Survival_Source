// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class ASquadController;
class ASquadUnit;

enum class EParachuteOrderCase : uint8
{
	// A plain move, as the AI and the minimap give it.
	Move,
	// The move the squads-only preview plans for the player.
	PlannedMove,
	// The last soldier in the air dies: the squad must still finish its move.
	LastGliderDies,
	// A patrol cannot be split per soldier: accepted, and started when all are down.
	PatrolWaits,
	// The move is cancelled while soldiers glide: nobody may walk off after landing.
	MoveCancelled,
	// An attack move runs as a move, so it starts per soldier as well.
	AttackMove
};

/**
 * @brief Gives one squad an order when its first soldier has landed and watches what every soldier does with it.
 * Used by UParachutePayloadTestSubsystem: Tick each frame during the drop until GetIsDone, then Report.
 */
class FParachuteOrderProbe
{
public:
	FParachuteOrderProbe(ASquadController& Squad, EParachuteOrderCase Case, const FVector& Destination);

	void Tick(float Now);
	bool GetIsDone() const { return bM_IsDone; }
	bool GetHasArrowOnScreen() const { return M_MaxArrowLines > 0; }
	EParachuteOrderCase GetCase() const { return M_Case; }

	/** @param Check Receives the result, name and details of every check. */
	void Report(TFunctionRef<void(bool, const FString&, const FString&)> Check) const;

private:
	struct FSoldierTrack
	{
		TWeakObjectPtr<ASquadUnit> Soldier;
		FVector LandedAt = FVector::ZeroVector;
		float LandedSeconds = -1.f;
		float StartedWalkingSeconds = -1.f;
		bool bHadLandedAtOrder = false;
	};

	TWeakObjectPtr<ASquadController> M_Squad;
	EParachuteOrderCase M_Case;
	FVector M_Destination;
	TArray<FSoldierTrack> M_Soldiers;
	float M_OrderSeconds = -1.f;
	float M_LastLandingSeconds = -1.f;
	float M_DoneSeconds = -1.f;
	float M_CancelSeconds = -1.f;
	int32 M_MaxArrowLines = 0;
	int32 M_ArrowsMissing = 0;
	int32 M_ArrowsAfterCancel = 0;
	bool bM_IsOrderAccepted = false;
	bool bM_HasCancelled = false;
	bool bM_HasKilledGlider = false;
	bool bM_PatrolRanTooEarly = false;
	bool bM_IsDone = false;

	void GiveOrder(ASquadController& Squad, float Now);
	void TrackSoldiers(float Now);
	void TickGliding(ASquadController& Squad, float Now);
	void TrackArrows(const TArray<ASquadUnit*>& Gliders, float Now);
	void TickLanded(ASquadController& Squad, float Now);
	TArray<ASquadUnit*> GetGliders() const;
};

#endif
