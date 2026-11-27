// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/WorldCampaign/WorldCountryOccupation/WorldCountryLiberationRules.h"

namespace WorldCountryLiberationRulesConstants
{
	// Twice the triangle area below which a triangle counts as degenerate (square world units).
	constexpr double MinimumDoubledTriangleArea = 1.e-3;
}

namespace WorldCountryLiberationRulesHelpers
{
	double GetSignedDoubledArea(const FVector2D& Origin, const FVector2D& EdgeEnd, const FVector2D& Point)
	{
		return (EdgeEnd.X - Origin.X) * (Point.Y - Origin.Y) - (EdgeEnd.Y - Origin.Y) * (Point.X - Origin.X);
	}
}

bool WorldCountryLiberationRules::TryMakeCountryTriangle2D(const FVector2D& A, const FVector2D& B, const FVector2D& C,
                                                           FWorldCountryTriangle2D& OutTriangle)
{
	const double DoubledArea = WorldCountryLiberationRulesHelpers::GetSignedDoubledArea(A, B, C);
	if (FMath::Abs(DoubledArea) < WorldCountryLiberationRulesConstants::MinimumDoubledTriangleArea)
	{
		return false;
	}

	OutTriangle.A = A;
	OutTriangle.B = B;
	OutTriangle.C = C;
	OutTriangle.Bounds = FBox2D(ForceInit);
	OutTriangle.Bounds += A;
	OutTriangle.Bounds += B;
	OutTriangle.Bounds += C;
	return true;
}

bool WorldCountryLiberationRules::GetIsPointInTriangle2D(const FVector2D& Point,
                                                         const FWorldCountryTriangle2D& Triangle)
{
	if (not Triangle.Bounds.bIsValid || not Triangle.Bounds.IsInsideOrOn(Point))
	{
		return false;
	}

	using WorldCountryLiberationRulesHelpers::GetSignedDoubledArea;
	const double SideAB = GetSignedDoubledArea(Triangle.A, Triangle.B, Point);
	const double SideBC = GetSignedDoubledArea(Triangle.B, Triangle.C, Point);
	const double SideCA = GetSignedDoubledArea(Triangle.C, Triangle.A, Point);
	const bool bHasNegativeSide = SideAB < 0.0 || SideBC < 0.0 || SideCA < 0.0;
	const bool bHasPositiveSide = SideAB > 0.0 || SideBC > 0.0 || SideCA > 0.0;
	return not (bHasNegativeSide && bHasPositiveSide);
}

bool WorldCountryLiberationRules::GetIsPointInCountryTriangles(const FVector2D& Point,
                                                               const TArray<FWorldCountryTriangle2D>& CountryTriangles)
{
	for (const FWorldCountryTriangle2D& CountryTriangle : CountryTriangles)
	{
		if (GetIsPointInTriangle2D(Point, CountryTriangle))
		{
			return true;
		}
	}
	return false;
}

FWorldCountryTargetTally WorldCountryLiberationRules::TallyCountryTargets(
	const TArray<FWorldCountryAnchorTargetInput>& AnchorInputs)
{
	FWorldCountryTargetTally TargetTally;
	for (const FWorldCountryAnchorTargetInput& AnchorInput : AnchorInputs)
	{
		if (not AnchorInput.bIsTarget)
		{
			continue;
		}

		if (AnchorInput.bIsStoryMission)
		{
			TargetTally.StoryMissionsTotal++;
			TargetTally.StoryMissionsCleared += AnchorInput.bIsCleared ? 1 : 0;
			continue;
		}

		TargetTally.OtherTargetsTotal++;
		TargetTally.OtherTargetsCleared += AnchorInput.bIsCleared ? 1 : 0;
	}
	return TargetTally;
}

FWorldCountryMaterialParameterSet WorldCountryLiberationRules::BlendParameterSets(
	const FWorldCountryMaterialParameterSet& OccupiedSet,
	const FWorldCountryMaterialParameterSet& LiberatedSet,
	const float Liberation)
{
	const float BlendAlpha = FMath::Clamp(Liberation, 0.f, 1.f);
	FWorldCountryMaterialParameterSet BlendedSet;

	for (const TPair<FName, FLinearColor>& OccupiedVector : OccupiedSet.VectorValues)
	{
		const FLinearColor* LiberatedVector = LiberatedSet.VectorValues.Find(OccupiedVector.Key);
		if (LiberatedVector == nullptr)
		{
			continue;
		}

		BlendedSet.VectorValues.Add(OccupiedVector.Key,
		                            FMath::Lerp(OccupiedVector.Value, *LiberatedVector, BlendAlpha));
	}

	for (const TPair<FName, float>& OccupiedScalar : OccupiedSet.ScalarValues)
	{
		const float* LiberatedScalar = LiberatedSet.ScalarValues.Find(OccupiedScalar.Key);
		if (LiberatedScalar == nullptr)
		{
			continue;
		}

		BlendedSet.ScalarValues.Add(OccupiedScalar.Key,
		                            FMath::Lerp(OccupiedScalar.Value, *LiberatedScalar, BlendAlpha));
	}

	return BlendedSet;
}

bool WorldCountryLiberationRules::GetIsCountryFullyLiberated(const float Liberation, const int32 TotalTargets)
{
	constexpr float FullLiberation = 1.f - KINDA_SMALL_NUMBER;
	return TotalTargets > 0 && Liberation >= FullLiberation;
}

namespace WorldCountryMaskRaster
{
	constexpr float HalfUVOffset = 0.5f;

	// Same mapping as AWorldFowManager::WorldToPixel, without the rounding.
	float GetPixelCoordinate(const float WorldValue, const float MapCenterValue, const float MapSizeValue,
	                         const int32 MaskResolution)
	{
		return ((WorldValue - MapCenterValue) / FMath::Max(1.f, MapSizeValue) + HalfUVOffset) * (MaskResolution - 1);
	}

	float GetWorldCoordinate(const int32 Pixel, const float MapCenterValue, const float MapSizeValue,
	                         const int32 MaskResolution)
	{
		const float MaskUV = static_cast<float>(Pixel) / static_cast<float>(MaskResolution - 1);
		return MapCenterValue + (MaskUV - HalfUVOffset) * MapSizeValue;
	}

	void GatherPixelsInTriangle(const FWorldCountryTriangle2D& Triangle, const FVector2D& MapCenter,
	                            const FVector2D& MapSize, const int32 MaskResolution, TArray<int32>& OutPixelIndices)
	{
		const int32 LastPixel = MaskResolution - 1;
		const int32 MinimumPixelX = FMath::Clamp(FMath::FloorToInt(
			GetPixelCoordinate(Triangle.Bounds.Min.X, MapCenter.X, MapSize.X, MaskResolution)), 0, LastPixel);
		const int32 MaximumPixelX = FMath::Clamp(FMath::CeilToInt(
			GetPixelCoordinate(Triangle.Bounds.Max.X, MapCenter.X, MapSize.X, MaskResolution)), 0, LastPixel);
		const int32 MinimumPixelY = FMath::Clamp(FMath::FloorToInt(
			GetPixelCoordinate(Triangle.Bounds.Min.Y, MapCenter.Y, MapSize.Y, MaskResolution)), 0, LastPixel);
		const int32 MaximumPixelY = FMath::Clamp(FMath::CeilToInt(
			GetPixelCoordinate(Triangle.Bounds.Max.Y, MapCenter.Y, MapSize.Y, MaskResolution)), 0, LastPixel);

		for (int32 PixelY = MinimumPixelY; PixelY <= MaximumPixelY; ++PixelY)
		{
			for (int32 PixelX = MinimumPixelX; PixelX <= MaximumPixelX; ++PixelX)
			{
				const FVector2D PixelWorld(GetWorldCoordinate(PixelX, MapCenter.X, MapSize.X, MaskResolution),
				                           GetWorldCoordinate(PixelY, MapCenter.Y, MapSize.Y, MaskResolution));
				if (WorldCountryLiberationRules::GetIsPointInTriangle2D(PixelWorld, Triangle))
				{
					OutPixelIndices.Add(PixelY * MaskResolution + PixelX);
				}
			}
		}
	}
}

void WorldCountryLiberationRules::GatherMaskPixelsInCountryTriangles(
	const TArray<FWorldCountryTriangle2D>& CountryTriangles, const FVector2D& MapCenter, const FVector2D& MapSize,
	const int32 MaskResolution, TArray<int32>& OutPixelIndices)
{
	constexpr int32 MinimumMaskResolution = 2;
	if (MaskResolution < MinimumMaskResolution)
	{
		return;
	}

	for (const FWorldCountryTriangle2D& Triangle : CountryTriangles)
	{
		WorldCountryMaskRaster::GatherPixelsInTriangle(Triangle, MapCenter, MapSize, MaskResolution, OutPixelIndices);
	}
}

bool WorldCountryLiberationRules::TryGetPointInsideCountry(const TArray<FWorldCountryTriangle2D>& CountryTriangles,
                                                           FVector2D& OutPoint)
{
	constexpr float HalfValue = 0.5f;
	constexpr float CornerCount = 3.f;
	float LargestArea = 0.f;
	bool bHasPoint = false;
	for (const FWorldCountryTriangle2D& Triangle : CountryTriangles)
	{
		const float Area = FMath::Abs(FVector2D::CrossProduct(Triangle.B - Triangle.A, Triangle.C - Triangle.A))
			* HalfValue;
		if (Area <= LargestArea)
		{
			continue;
		}

		LargestArea = Area;
		OutPoint = (Triangle.A + Triangle.B + Triangle.C) / CornerCount;
		bHasPoint = true;
	}
	return bHasPoint;
}
