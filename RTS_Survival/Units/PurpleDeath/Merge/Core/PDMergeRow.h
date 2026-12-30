#pragma once

#include "Engine/DataTable.h"
#include "PDMergeRow.generated.h"

UENUM()
enum class EPDMergeRowKind : uint8
{
	Invalid, Unit, Delivery, Policy
};

UENUM()
enum class EPDMergeDelivery : uint8
{
	None, Fan, Wire
};

UENUM()
enum class EPDMergeEffect : uint8
{
	None, Sting
};

UENUM()
enum class EPDMergeTarget : uint8
{
	None, HostileGroundInfantry
};

/** @brief The single authoring schema for the M1 roster, payload, deliveries and timing policy. */
USTRUCT(BlueprintType)
struct FPDMergeRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Identity")
	EPDMergeRowKind Kind = EPDMergeRowKind::Invalid;

	UPROPERTY(EditAnywhere, Category = "Identity")
	int32 Tier = 0;

	UPROPERTY(EditAnywhere, Category = "Identity")
	int32 Seats = 0;

	UPROPERTY(EditAnywhere, Category = "Payload")
	EPDMergeEffect Effect = EPDMergeEffect::None;

	UPROPERTY(EditAnywhere, Category = "Payload")
	EPDMergeTarget Target = EPDMergeTarget::None;

	UPROPERTY(EditAnywhere, Category = "Policy")
	EPDMergeDelivery Shape = EPDMergeDelivery::None;

	UPROPERTY(EditAnywhere, Category = "Unit")
	int32 Capacity = 0;

	UPROPERTY(EditAnywhere, Category = "Unit")
	int32 Weight = 0;

	UPROPERTY(EditAnywhere, Category = "Policy")
	int32 MaxSources = 0;

	UPROPERTY(EditAnywhere, Category = "Policy")
	float MinHealthFraction = 0.f;

	UPROPERTY(EditAnywhere, Category = "Policy")
	float TrialFraction = 0.f;

	UPROPERTY(EditAnywhere, Category = "Policy")
	float GapCm = 0.f;

	UPROPERTY(EditAnywhere, Category = "Policy")
	float SettleSpeedCms = 0.f;

	UPROPERTY(EditAnywhere, Category = "Policy")
	float SettleSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "Policy")
	float StepSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "Policy")
	float RepathSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "Policy")
	float TimeoutSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "Policy")
	float FeedSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "Policy")
	float GrowthFeedSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "Policy")
	float QuietSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "Policy")
	float InterruptSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "Policy")
	float RipenSecondsPerPoint = 0.f;

	UPROPERTY(EditAnywhere, Category = "Payload")
	float CooldownSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "Delivery")
	float MinRangeCm = 0.f;

	UPROPERTY(EditAnywhere, Category = "Delivery")
	float RangeCm = 0.f;

	UPROPERTY(EditAnywhere, Category = "Delivery")
	float AimHalfAngleDegrees = 0.f;

	UPROPERTY(EditAnywhere, Category = "Delivery")
	float FanHalfAngleDegrees = 0.f;

	UPROPERTY(EditAnywhere, Category = "Delivery")
	float DelaySeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "Delivery")
	float WireLengthCm = 0.f;

	UPROPERTY(EditAnywhere, Category = "Delivery")
	float WireWidthCm = 0.f;

	UPROPERTY(EditAnywhere, Category = "Delivery")
	float WireLifeSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "Delivery")
	float BurstRadiusCm = 0.f;

	UPROPERTY(EditAnywhere, Category = "Payload")
	float DamageMultiplier = 0.f;

	UPROPERTY(EditAnywhere, Category = "Delivery")
	int32 MaxVictims = 0;

	UPROPERTY(EditAnywhere, Category = "AI")
	float AIStartSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "AI")
	float AIPlanSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "AI")
	float AIQuietSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "AI")
	float AIRadiusCm = 0.f;

	UPROPERTY(EditAnywhere, Category = "AI")
	float AIHostHealthFraction = 0.f;

	UPROPERTY(EditAnywhere, Category = "AI")
	float AIBackoffSeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "AI")
	float AIThreatRangeCm = 0.f;

	UPROPERTY(EditAnywhere, Category = "AI")
	float AIMemorySeconds = 0.f;

	UPROPERTY(EditAnywhere, Category = "AI")
	int32 AIKeepPacks = 0;

	UPROPERTY(EditAnywhere, Category = "AI")
	int32 AIMinFanTargets = 0;
};

