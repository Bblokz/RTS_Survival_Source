// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief The formula of the cover's edge, once for the picture and once for the tests.
 * Source/Tools/VelbertMap/death/build_cover.py copies the struct into the material M_VEL_DTH_Cover, so it may only use what
 * C++ and HLSL both know. After a change here the material has to be built again.
 */
namespace VelbertDeathCoverShape
{
	inline float saturate(const float Value) { return FMath::Clamp(Value, 0.f, 1.f); }
	inline float max(const float A, const float B) { return FMath::Max(A, B); }
	inline float lerp(const float A, const float B, const float Share) { return A + (B - A) * Share; }
	inline float smoothstep(const float Low, const float High, const float Value)
	{
		const float Share = saturate((Value - Low) / (High - Low));
		return Share * Share * (3.f - 2.f * Share);
	}

	// SHADER BEGIN
	struct FVelbertCoverShape
	{
		// Growing, full or drying cover of one cell, 0 to 1. It is full when the cell starts to hurt, so it comes 2.5 s early.
		float CellCover(float Arrival, float Leave, float Now)
		{
			bool bComes = Arrival < 6553.0f && Arrival <= Now + 2.5f;
			bool bLeaves = Leave < 6553.0f;
			if (bComes)
			{
				float Grown = saturate((Now + 2.5f - Arrival) / 2.5f);
				return (bLeaves && Leave > Arrival) ? Grown * (1.0f - saturate((Now - Leave) / 1.8f)) : Grown;
			}
			return (bLeaves && Leave <= Now) ? 1.0f - saturate((Now - Leave) / 0.35f) : 0.0f;
		}
		float LengthCm;
		float IslandShare;
		/**
		 * The harmless edge at one point. The noise is baked: T_VEL_DTH_Fringe, red and green.
		 * All three from 0 to 1, so 0, 0, 0 is the narrowest edge there can be and 1, 1, 1 the widest.
		 * Reach: 1 in a hollow or a rut and downhill, 0 on a crest and uphill.
		 */
		void LookAt(float Fringe, float Islands, float Reach)
		{
			LengthCm = lerp(85.0f, 285.0f, smoothstep(0.24f, 0.66f, Fringe * (0.25f + 1.1f * Reach)));
			IslandShare = 0.62f * smoothstep(0.72f, 0.82f, Islands) * smoothstep(0.3f, 0.6f, Reach);
		}
		// 1 on everything that hurts, whatever LookAt was given; past it thinner and thinner. Skin is drawn from 0.33 on.
		float Shown(float Cover, float Distance, float Radius, float MostRadius)
		{
			if (Distance <= 0.0f || Cover <= 0.0f)
			{
				return saturate(Cover);
			}
			float Finger = 1.0f - 0.67f * Distance / LengthCm;
			float Island = IslandShare * (1.0f - smoothstep(200.0f, 280.0f, Distance));
			return Cover * saturate(max(Finger, Island)) * (1.0f - smoothstep(MostRadius - 60.0f, MostRadius, Radius));
		}
	};
	// SHADER END
}
