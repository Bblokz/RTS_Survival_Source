#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"

class AActor;
class ASquadUnit;

namespace PDMergeApproach
{
	struct FProgress
	{
		float BestGap = 0.f;
		double Deadline = 0.0;
		bool bHasFront = false;
		bool bInReach = false;

		/** A settled body has one capsule radius of exit tolerance. Barriers always win. */
		float ReachLimit(float Gap, float Radius) const { return bInReach ? Gap + Radius : Gap; }

		/** @return True when the current front member has made no progress for the allotted time. */
		bool IsExpired(double Now, float Gap, bool bHasRange, float Timeout);
		/** Sample only at the existing repath interval. An accepted path can still be physically blocked. */
		bool IsStalledAtRepath(const FVector& Location, double Radius);
		void ForgetAttempt() { PreviousAttempt.Reset(); }
		void Reset();

	private:
		TOptional<FVector> PreviousAttempt;
	};

	int32 WaitingSlot(int32 OriginalIndex, int32 FirstWaitingIndex);
	double WaitingPackDepth(int32 Members, double Spacing);
	FVector WaitingPoint(const FVector& Centre, const FVector& Lane, double StartDistance,
		double Spacing, int32 MemberIndex);
	/** @brief Ground projection of the query chassis, independent of animated legs, head and turret. */
	struct FFootprint
	{
		FRTSVehicleFootprint Size;
		FVector Centre = FVector::ZeroVector;
		FVector Forward = FVector::ForwardVector;

		FVector Surface(const FVector& From) const;
		FVector Goal(const FVector& Lane, double Standoff) const;
	};

	bool GetFootprint(const AActor& Host, FFootprint& Out);
	bool GetContact(const ASquadUnit& Member, const AActor& Host, const FVector& Surface, float GapLimit,
		TConstArrayView<ASquadUnit*> Pack = {}, const TCHAR** Failure = nullptr);
	bool ProjectGoal(const ASquadUnit& Member, const FVector& Goal, FVector& OutGoal);
}
