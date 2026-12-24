#pragma once

#include "CoreMinimal.h"

/** @brief Retain the formation and leg search across host frames without retaining any actor pointers. */
struct FCoopRouteWork
{
	TArray<uint64> Tickets;
	uint8 Seat = 0;
	FVector Target = FVector::ZeroVector;
	TArray<FVector> Route;
	int32 StartCount = 0;
	bool bRouteReady = false;
	int32 NextDetach = 0;

	bool Advance(const UObject* Context);
	/**
	 * @brief A unit that is sent on again must not walk back to points it has already passed.
	 * @param Points Authored route; loses every point behind the unit.
	 * @param From Where the unit stands.
	 * @param Goal End of the route, not one of its points.
	 */
	static void SkipPassed(TArray<FVector>& Points, const FVector& From, const FVector& Goal);
private:
	FVector M_Start = FVector::ZeroVector;
	FVector M_Previous = FVector::ZeroVector;
	FVector M_Forward = FVector::ZeroVector;
	FVector M_Onward = FVector::ZeroVector;
	FVector M_Desired = FVector::ZeroVector;
	int32 M_Projection = INDEX_NONE;
	void ProjectNext(const UObject* Context);
	TArray<FVector> M_Projected;
	int32 M_Leg = 0;
	int32 M_LegCount = 0;
	int32 M_Candidate = 0;
	int32 M_NavIndex = 0;
	bool bM_Staging = false;
	bool bM_Onward = false;
	bool bM_CheckOnward = false;
	bool bM_CheckedPath = false;
	bool bM_Checking = false;
	bool bM_Done = false;
	void BeginLeg(const UObject* Context);
	void FinishLeg(const FVector* Choice);
	void Reject();
	void CheckPath(const UObject* Context);
};
