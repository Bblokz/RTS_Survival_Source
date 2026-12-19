#include "CoopMissionSession.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"

bool FCoopMissionSession::Release(ACoopMissionManager& Manager, FBerlinRules Rules) const
{
	Rules.Factories = Facts.FactoryCount();
	return WorldGeneration && Facts.Ready() && Manager.Release(WorldGeneration, Rules);
}

void FCoopMissionSession::Bind(UCoopMissionView& View, const uint64 Generation)
{
	if (LinkGeneration != Generation)
	{
		M_Backlog.Reset();
		M_LastRepair = 0;
		LinkGeneration = Generation;
	}
	View.Bind(Generation);
}

bool FCoopMissionSession::Step(ACoopMissionManager& Manager, FBerlinMissionFrame Frame,
                               ICoopMissionServices& Services, CoopMissionWire::FParts& Out)
{
	if (bM_Stepping || not WorldGeneration || Frame.Generation != WorldGeneration)
	{
		return false;
	}
	TGuardValue<bool> Guard(bM_Stepping, true);
	Facts.Capture(Frame);
	TArray<FBerlinEffect> External;
	if (not Manager.Advance(Frame, External, Out))
	{
		return false;
	}
	for (const FBerlinEffect& Effect : External)
	{
		if (not IsValid(&Manager) || not Dispatch(Effect, Services))
		{
			return false;
		}
	}
	return true;
}

bool FCoopMissionSession::Dispatch(const FBerlinEffect& Effect, ICoopMissionServices& Services)
{
	constexpr uint32 FirstOccurrence = 1;
	switch (Effect.Action)
	{
	case EBerlinAction::Deploy:
		Services.Deploy(Effect.Owner, Effect.Stamp);
		break;
	case EBerlinAction::RequestFilm:
		Services.RequestFilm(Effect.Occurrence, Effect.Stage, Effect.Stamp);
		break;
	case EBerlinAction::ArmWatch:
		Services.ArmWatch(Effect.Stamp);
		break;
	case EBerlinAction::StartSource:
		Services.StartSource(Effect.Occurrence, FirstOccurrence, Effect.Stamp);
		break;
	case EBerlinAction::StopSource:
		Services.StopSource(Effect.Occurrence, FirstOccurrence, Effect.Stamp);
		break;
	case EBerlinAction::StartRail:
		Services.StartRail(Effect.Occurrence, Effect.Stamp);
		break;
	case EBerlinAction::StopMatch:
		Services.StopMatch(ECoopResult(Effect.Occurrence), Effect.Stamp);
		break;
	default:
		return false;
	}
	return true;
}

bool FCoopMissionSession::Repair(const FCoopMissionJournal& Journal, const uint32 Seen, CoopMissionWire::FParts& Out)
{
	RTS_COOP_COST(Replication);
	if (not LinkGeneration || Seen > Journal.Revision() || M_LastRepair == Journal.Revision() || not Journal.Full(Out))
	{
		return false;
	}
	M_LastRepair = Journal.Revision();
	return true;
}

ECoopRead FCoopMissionSession::Apply(UCoopMissionView& View, const TArray<uint8>& Body)
{
	RTS_COOP_COST(Replication);
	const ECoopRead Status = M_Backlog.IsEmpty() ? View.Receive(LinkGeneration, Body) : ECoopRead::Busy;
	if (Status != ECoopRead::Busy)
	{
		return Status;
	}
	if (M_Backlog.Num() >= CoopMissionWire::MaxParts || Body.Num() > CoopMissionWire::MaxPayload + 8)
	{
		return ECoopRead::Invalid;
	}
	M_Backlog.Add(Body);
	return ECoopRead::Busy;
}

ECoopRead FCoopMissionSession::Retry(UCoopMissionView& View)
{
	RTS_COOP_COST(Replication);
	ECoopRead Status = ECoopRead::Waiting;
	while (not M_Backlog.IsEmpty())
	{
		Status = View.Receive(LinkGeneration, M_Backlog[0]);
		if (Status == ECoopRead::Busy)
		{
			return Status;
		}
		M_Backlog.RemoveAt(0, 1, EAllowShrinking::No);
		if (Status != ECoopRead::Waiting)
		{
			return Status;
		}
	}
	return Status;
}
