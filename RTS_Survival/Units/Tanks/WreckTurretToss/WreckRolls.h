#pragma once

#include "CoreMinimal.h"

// Game thread only. A nested wreck spawn restores its caller's stream on return.
// The scope ends before external hooks and never crosses a timer or async load.
namespace WreckRolls
{
	inline thread_local FRandomStream* Active = nullptr;

	// Outside a network dressing scope, consume exactly the original gameplay RNG calls.
	inline float FRand()
	{
		return Active ? Active->FRand() : FMath::FRand();
	}

	template<typename TMin, typename TMax>
	auto FRandRange(const TMin Minimum, const TMax Maximum) -> decltype(FMath::FRandRange(Minimum, Maximum))
	{
		if (Active)
		{
			return static_cast<decltype(FMath::FRandRange(Minimum, Maximum))>(Active->FRandRange(Minimum, Maximum));
		}
		return FMath::FRandRange(Minimum, Maximum);
	}

	inline int32 RandRange(const int32 Minimum, const int32 Maximum)
	{
		return Active ? Active->RandRange(Minimum, Maximum) : FMath::RandRange(Minimum, Maximum);
	}

	inline FVector VRand()
	{
		return Active ? Active->VRand() : FMath::VRand();
	}

	inline bool Coin()
	{
		return Active ? Active->RandRange(0, 1) != 0 : FMath::RandBool();
	}

	inline FVector2D Disc(const double Radius)
	{
		if (not Active)
		{
			return FMath::RandPointInCircle(float(Radius));
		}
		const double Angle = Active->FRandRange(0., UE_TWO_PI);
		const double Distance = Radius * FMath::Sqrt(Active->FRand());
		return FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Distance;
	}
}
