// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSMiniMapPulseSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"

bool URTSMiniMapPulseSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

const TArray<FRTSMiniMapPulse>& URTSMiniMapPulseSubsystem::GetActivePulses(const double NowSeconds)
{
	M_Pulses.RemoveAllSwap([NowSeconds](const FRTSMiniMapPulse& Pulse)
	{
		return NowSeconds - Pulse.StartSeconds >= FRTSMiniMapPulse::LifetimeSeconds;
	}, EAllowShrinking::No);
	return M_Pulses;
}

void URTSMiniMapPulseSubsystem::ReportPulse(AActor& Source, const FSlateBrush& Icon, const FLinearColor& RingColor)
{
	const double NowSeconds = GetWorld()->GetRealTimeSeconds();
	const TArray<FRTSMiniMapPulse>& ActivePulses = GetActivePulses(NowSeconds);
	if (ActivePulses.ContainsByPredicate([&Source](const FRTSMiniMapPulse& Pulse)
	{
		return Pulse.Source.Get() == &Source;
	}))
	{
		return;
	}

	FRTSMiniMapPulse& Pulse = M_Pulses.AddDefaulted_GetRef();
	Pulse.Source = &Source;
	Pulse.Icon = Icon;
	Pulse.RingColor = RingColor;
	Pulse.WorldLocation = Source.GetActorLocation();
	Pulse.StartSeconds = NowSeconds;
}
