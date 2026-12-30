#pragma once

#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"

class UPrimitiveComponent;

namespace PDMergeView
{
	inline constexpr double DeathSeconds = 1.0;
	inline constexpr double PulseSeconds = 0.42;
	inline constexpr double SpringSeconds = 0.36;
	inline constexpr double LungeShare = 0.60;
	inline constexpr double LateSeconds = 0.22;

	bool IsNewerRevision(uint32 Revision, uint32 Previous);

	struct FChanges
	{
		bool bAccepted = false;
		bool bMeal = false;
		bool bAbort = false;
		bool bCast = false;
	};

	/** @brief Keeps a local presentation clock and suppresses duplicate or historical events. */
	struct FTimeline
	{
		FPDMergeSnapshot State;
		double SampleTime = 0.0;
		double MealTime = -1.0;
		double SpringTime = -1.0;
		FVector SpringPoint = FVector::ZeroVector;

		/** @brief Replaces a projection while reporting events that can still be presented.
		 * @param InState Latest host projection.
		 * @param Now Simulation time used by the local view.
		 * @param bBaseline Whether the projection came from a rebind or reconnect.
		 * @return Which transient presentations are new.
		 */
		FChanges Accept(const FPDMergeSnapshot& InState, double Now, bool bBaseline);
		double RipeFraction(const FPDMergeSettings& Settings, double Now) const;
		double HornPoints(double Now) const;
		double ContactFraction(double Now) const;
		bool CanStartLunge(double Now) const;
		bool TakeLunge(double Now);
		bool Spring(const FVector& Point, uint32 Serial, const FPDMergeSettings& Settings, double Now);
		bool HasWire(double Now, const FPDMergeSettings& Settings) const;
		bool HasFan(double Now, const FPDMergeSettings& Settings) const;

	private:
		double M_HornStartTime = -1.0;
		double M_HornStartPoints = 0.0;
		uint32 M_LastCast = 0;
		uint32 M_LastSpring = 0;
		double M_LastLunge = -1.0;
		bool bM_HasState = false;
	};

	FVector SeamPoint(EPDGiftShape Shape);
	void ConfigurePrimitive(UPrimitiveComponent& Primitive);
}
