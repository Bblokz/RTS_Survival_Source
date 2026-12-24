// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetEventTypes.h"

ERTSNetPriority FRTSNetEvent::Priority() const
{
	using enum ERTSNetEventType;
	switch (Type)
	{
	case TraceBurst:
	case ProbeU:
	case StrafeVolley:
		return ERTSNetPriority::Burst;
	case Knockdown:
	case BehaviourFeedback:
	case SoftCue:
		return ERTSNetPriority::Cosmetic;
	case SoldierState:
	case MountAim:
	case Look:
		return ERTSNetPriority::State;
	default:
		return ERTSNetPriority::Assured;
	}
}

static uint32 OneShotLifetime(const ERTSNetOneShot Kind)
{
	if (Kind == ERTSNetOneShot::CrashImpact)
	{
		return 0;
	}
	return Kind == ERTSNetOneShot::MineTrigger ? 1500 : 3000;
}

uint32 FRTSNetEvent::LifetimeMs() const
{
	using enum ERTSNetEventType;
	switch (Type)
	{
	case TraceBurst:
	case ProbeU:
		return 250;
	case Knockdown:
		return 150;
	case StrafeVolley:
		return 400;
	case BehaviourFeedback:
	case SoftCue:
		// The text floats for seconds, so one hitch on the guest must not drop it.
		return 1500;
	case ShellLaunch:
		return Size >= 2 && Size <= Capacity ? Body[Size - 2] | (uint32(Body[Size - 1]) << 8) : 0;
	case Break:
		return Body[0] == uint8(ERTSNetFacet::IceHoles) ? 0 : 2000;
	case OneShot:
		return OneShotLifetime(ERTSNetOneShot(Body[0]));
	case AbilityCast:
		return (Body[0] & 4) != 0 ? 0 : 5000;
	case PlayerNotice:
	case GrenadeThrow:
	case ProbeTimed:
		return 4000;
	case CrewEscape:
	case UnitCue:
		return 3000;
	default:
		return 0;
	}
}

ERTSNetBatchEntryKind FRTSNetEvent::BatchKind() const
{
	switch (Type)
	{
	case ERTSNetEventType::SoldierState:
		return ERTSNetBatchEntryKind::SoldierState;
	case ERTSNetEventType::MountAim:
		return ERTSNetBatchEntryKind::MountAim;
	case ERTSNetEventType::Look:
		return ERTSNetBatchEntryKind::Look;
	default:
		return ERTSNetBatchEntryKind::Events;
	}
}

uint8 FRTSNetEvent::SubKey() const
{
	if (Type == ERTSNetEventType::MountAim)
	{
		return Body[0] & 7;
	}
	if (Type != ERTSNetEventType::Look)
	{
		return 0;
	}
	constexpr uint8 ExtensionBit = 7;
	return Body[0] == 1 << ExtensionBit ? uint8(ExtensionBit + FMath::CountTrailingZeros(uint32(Body[1])))
		: uint8(FMath::CountTrailingZeros(uint32(Body[0])));
}
