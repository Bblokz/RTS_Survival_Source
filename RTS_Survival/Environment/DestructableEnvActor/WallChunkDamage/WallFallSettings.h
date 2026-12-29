// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionSet.h"

#include "WallFallSettings.generated.h"

struct FWallGroundSmokePlan
{
	int32 Count = 0;
	float Scale = 0.f;
};

enum class EWallGroundSmokeImpact : uint8
{
	Landing,
	Slam,
	Collapse
};

USTRUCT(BlueprintType)
struct FWallGroundSmoke
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke")
	TObjectPtr<UNiagaraSystem> System;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0"))
	float MinPieceArea = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0"))
	float AreaPerCloud = 2.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0"))
	float MinScale = 1.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0"))
	float MaxScale = 2.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0"))
	float FullScaleArea = 14.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0"))
	int32 MaxPerHit = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0"))
	int32 MaxPerFall = 14;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0"))
	int32 MaxAlive = 28;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0"))
	float AliveSeconds = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0"))
	float MaxDelay = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0"))
	float Spread = 1.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0", ClampMax="1.0"))
	float SlamShare = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0", ClampMax="1.0"))
	float SlamPart = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0", ClampMax="1.0"))
	float SlowShare = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0"))
	float FullSpeed = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0"))
	float CollapseSeconds = 1.6f;

	// A ruin that sinks without falling pieces: its own share of the clouds and of their size, or they hide all of it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0", ClampMax="1.0"))
	float CollapseShare = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke", meta=(ClampMin="0.0", ClampMax="1.0"))
	float CollapseScale = 0.7f;

	/**
	 * @brief Shares a fall's smoke across its impacts, carrying fractional clouds between hits.
	 * @param Settings The smoke recipe.
	 * @param PieceArea Wall area of the piece, in square metres.
	 * @param SectionArea Wall area of the whole fall, in square metres.
	 * @param Speed Downward impact speed in cm/s.
	 * @param Impact How the wall meets the ground.
	 * @param CloudsAlive Clouds active or reserved in this world.
	 * @param CloudsOwed Running balance for the fall, reduced by requests even if the map has no room.
	 * @return Number and scale of clouds to request.
	 */
	static FWallGroundSmokePlan GetPlan(const FWallGroundSmoke& Settings, const float PieceArea, const float SectionArea,
	                                    const float Speed, const EWallGroundSmokeImpact Impact, const int32 CloudsAlive,
	                                    double& CloudsOwed)
	{
		const float MinPieceArea = FMath::Max(Settings.MinPieceArea, 0.f);
		const float AreaPerCloud = FMath::Max(Settings.AreaPerCloud, UE_SMALL_NUMBER);
		const float FullScaleArea = FMath::Max(Settings.FullScaleArea, UE_SMALL_NUMBER);
		const float MinScale = FMath::Max(Settings.MinScale, 0.f);
		const float MaxScale = FMath::Max(Settings.MaxScale, MinScale);
		const float FullSpeed = FMath::Max(Settings.FullSpeed, UE_SMALL_NUMBER);
		const float SlowShare = FMath::Clamp(Settings.SlowShare, 0.f, 1.f);
		const float SlamShare = FMath::Clamp(Settings.SlamShare, 0.f, 1.f);
		const float SlamPart = FMath::Clamp(Settings.SlamPart, 0.f, 1.f);
		const float CollapseShare = FMath::Clamp(Settings.CollapseShare, 0.f, 1.f);
		const float CollapseScale = FMath::Clamp(Settings.CollapseScale, 0.f, 1.f);
		const int32 MaxPerFall = FMath::Max(Settings.MaxPerFall, 0);
		const int32 MapSlots = FMath::Max(Settings.MaxAlive, 0) - FMath::Max(CloudsAlive, 0);
		const bool bCollapse = Impact == EWallGroundSmokeImpact::Collapse;
		const bool bSlam = Impact == EWallGroundSmokeImpact::Slam;
		const int32 HitLimit = bCollapse ? MaxPerFall : FMath::Clamp(Settings.MaxPerHit, 0, MaxPerFall);
		if (not IsValid(Settings.System) || HitLimit == 0
			|| not FMath::IsFinite(PieceArea) || not FMath::IsFinite(SectionArea)
			|| PieceArea <= 0.f || SectionArea <= 0.f || SectionArea < MinPieceArea
			|| not (Settings.AliveSeconds > 0.f && Settings.AliveSeconds <= TNumericLimits<float>::Max()))
		{
			return {};
		}

		const double Total = FMath::Clamp(static_cast<double>(SectionArea) / AreaPerCloud, 1., static_cast<double>(MaxPerFall));
		const double AreaShare = static_cast<double>(FMath::Min(PieceArea, SectionArea)) / SectionArea;
		const double ImpactShare = bSlam ? SlamPart : 1. - SlamPart;
		CloudsOwed += bCollapse ? FMath::Max(1., Total * CollapseShare) : Total * AreaShare * ImpactShare;
		const int32 Wanted = static_cast<int32>(FMath::RoundToDouble(FMath::Clamp(CloudsOwed, 0., static_cast<double>(HitLimit))));
		// Spend the request even when some of it cannot fit in the map budget.
		CloudsOwed -= Wanted;
		const int32 Count = FMath::Clamp(MapSlots, 0, Wanted);
		if (Count == 0)
		{
			return {};
		}

		const float Weight = PieceArea * 0.5f + SectionArea * 0.5f;
		const float WeightShare = FMath::Clamp(Weight / FullScaleArea, 0.f, 1.f);
		const float SpeedShare = bCollapse ? 1.f : FMath::Clamp(FMath::Max(Speed, 0.f) / FullSpeed, 0.f, 1.f);
		const float Scale = FMath::Lerp(MinScale, MaxScale, WeightShare) * FMath::Lerp(SlowShare, 1.f, SpeedShare)
			* (bSlam ? SlamShare : 1.f) * (bCollapse ? CollapseScale : 1.f);
		return Scale > 0.f && FMath::IsFinite(Scale) ? FWallGroundSmokePlan{Count, Scale} : FWallGroundSmokePlan{};
	}
};

/** @brief Assign as the wall's fall Look to add ground smoke to its ruin effects. */
UCLASS(BlueprintType)
class UWallFallSettings : public URuinFallSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ground Smoke")
	FWallGroundSmoke GroundSmoke;
};
