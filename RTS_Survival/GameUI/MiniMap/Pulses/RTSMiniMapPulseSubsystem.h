// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTSMiniMapPulseSubsystem.generated.h"

USTRUCT()
struct FRTSMiniMapPulse
{
	GENERATED_BODY()

	static constexpr float LifetimeSeconds = 2.5f;

	UPROPERTY()
	TWeakObjectPtr<AActor> Source;

	UPROPERTY()
	FSlateBrush Icon;

	FVector WorldLocation = FVector::ZeroVector;
	FLinearColor RingColor = FLinearColor::Yellow;
	double StartSeconds = 0.0;
};

/** @brief Shares short, audible event markers between both maps, timed from the event even with the HUD hidden. */
UCLASS()
class URTSMiniMapPulseSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	/**
	 * @brief Groups simultaneous reports from one source without restarting the animation.
	 * @param Source Actor whose position to snapshot.
	 * @param Icon Upright marker at the centre.
	 * @param RingColor Tint for the outgoing rings.
	 */
	void ReportPulse(AActor& Source, const FSlateBrush& Icon, const FLinearColor& RingColor);
	const TArray<FRTSMiniMapPulse>& GetActivePulses(double NowSeconds);

private:
	UPROPERTY(Transient)
	TArray<FRTSMiniMapPulse> M_Pulses;
};
