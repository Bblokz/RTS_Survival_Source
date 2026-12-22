// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTSNetFeedback.h"
#include "RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

namespace RTSNetEventPlayersPrivate
{
	struct FRegistry
	{
		FRTSNetEventPlayer Players[uint8(ERTSNetEventType::Count)][4] = {};
		FRTSNetApplyFacet Facets[256] = {};
		TArray<FRTSNetStateFns> Fields[uint8(ERTSNetLookField::Count)];
		FRTSNetStateFns Soldier;
		FRTSNetStateFns Mount;
		FRTSNetRemnantDressing::FHandler Set = nullptr;
		FRTSNetRemnantDressing::FHandler Apply = nullptr;
	};

	FRegistry& Registry()
	{
		static FRegistry Instance;
		return Instance;
	}

	void ApplyState(const FRTSNetEventPlayArgs& Args)
	{
		if (not IsValid(Args.Target))
		{
			return;
		}
		const FRTSNetEvent& Event = *Args.Event;
		const TConstArrayView<uint8> Bytes(Args.Body, Args.NumBytes);
		if (Event.Type != ERTSNetEventType::Look)
		{
			const auto Callback = Event.Type == ERTSNetEventType::SoldierState ? Registry().Soldier : Registry().Mount;
			if (Callback.Apply)
			{
				TGuardValue<const FRTSNetEvent*> Scope(FRTSNetSoldierStateFns::Applying, Args.Event);
				Callback.Apply(*Args.Target, Bytes, Args.LateSeconds);
			}
			return;
		}
		const auto Field = ERTSNetLookField(Event.SubKey());
		const auto Functions = FRTSNetLookFields::Get(Field);
		for (const auto& Handler : Functions)
		{
			if (Handler.Apply && IsValid(Args.Target))
			{
				Handler.Apply(*Args.Target, Bytes.RightChop(Event.Body[0] == 128 ? 2 : 1), Args.LateSeconds);
			}
		}
	}

	void DefaultDeath(const FRTSNetEventPlayArgs& Args)
	{
		auto* const Player = Cast<IRTSNetDeathLook>(Args.Target);
		if (not Player)
		{
			if (IsValid(Args.Target))
			{
				FRTSNetClientDeaths::EndActor(*Args.Target);
			}
			return;
		}
		FRTSNetDeathLook Look;
		FRTSNetEventBytes Reader(Args.Body, Args.NumBytes);
		Look.Flags = uint8(Reader.Take());
		const auto Kind = Args.Event->Address.Kind;
		if (Kind == ERTSNetAddressKind::Pawn && (Look.Flags & 128))
		{
			Look.Seed = uint16(Reader.Take(2));
			for (int16& Speed : Look.Velocity)
			{
				Speed = int16(Reader.Take(2));
			}
		}
		else
		{
			Look.Yaw = uint8(Reader.Take());
			if (Kind == ERTSNetAddressKind::Soldier)
			{
				Look.PitchSpeed = uint8(Reader.Take());
				Look.Damage = uint8(Reader.Take());
			}
			else
			{
				Look.Seed = uint16(Reader.Take(2));
			}
			if (Kind == ERTSNetAddressKind::Map)
			{
				Look.CrusherSpeed = uint16(Reader.Take(2));
			}
		}
		if (Reader.Good())
		{
			Player->NetCopy_PlayDeath(Look, Args.LateSeconds);
		}
	}

	void Dispatch(const ERTSNetEventType Type, const FRTSNetEventPlayArgs& Args)
	{
		if (not FRTSNetRole::GetIsConnectedClient(Args.World) || Args.Event == nullptr
			|| Args.Event->Address.Kind > ERTSNetAddressKind::Map)
		{
			return;
		}
		const auto Player = Registry().Players[uint8(Type)][uint8(Args.Event->Address.Kind)];
		if (Player)
		{
			Player(Args);
		}
		else if (Type == ERTSNetEventType::Death)
		{
			DefaultDeath(Args);
		}
	}
}

void FRTSNetEventPlayers::Register(const ERTSNetEventType Type, const ERTSNetAddressKind Kind,
                                    const FRTSNetEventPlayer Player)
{
	if (Type < ERTSNetEventType::Count && Kind <= ERTSNetAddressKind::Map)
	{
		RTSNetEventPlayersPrivate::Registry().Players[uint8(Type)][uint8(Kind)] = Player;
	}
}

void FRTSNetEventPlayers::Play(const FRTSNetEventPlayArgs& Args)
{
	if (Args.Event == nullptr || not FRTSNetRole::GetIsConnectedClient(Args.World))
	{
		return;
	}
	switch (Args.Event->Type)
	{
	case ERTSNetEventType::TraceBurst:
		return PlayTraceBurst(Args);
	case ERTSNetEventType::ShellLaunch:
		return PlayShellLaunch(Args);
	case ERTSNetEventType::ShellImpact:
		return PlayShellImpact(Args);
	case ERTSNetEventType::Death:
		return PlayDeath(Args);
	case ERTSNetEventType::Break:
		return PlayBreak(Args);
	case ERTSNetEventType::OneShot:
		return PlayOneShot(Args);
	case ERTSNetEventType::AbilityCast:
		return PlayAbilityCast(Args);
	case ERTSNetEventType::PlayerNotice:
		return PlayPlayerNotice(Args);
	case ERTSNetEventType::GrenadeThrow:
		return PlayGrenadeThrow(Args);
	case ERTSNetEventType::GrenadeExplode:
		return PlayGrenadeExplode(Args);
	case ERTSNetEventType::StrafeVolley:
		return PlayStrafeVolley(Args);
	case ERTSNetEventType::BehaviourFeedback:
		return FRTSNetFeedback::Play(Args);
	case ERTSNetEventType::UnitCue:
	case ERTSNetEventType::SoftCue:
		return FRTSNetCues::Play(Args);
	case ERTSNetEventType::Knockdown:
		return PlayKnockdown(Args);
	case ERTSNetEventType::CrewEscape:
		return PlayCrewEscape(Args);
	case ERTSNetEventType::SoldierState:
	case ERTSNetEventType::MountAim:
	case ERTSNetEventType::Look:
		return RTSNetEventPlayersPrivate::ApplyState(Args);
	default:
		return;
	}
}

void FRTSNetEventPlayers::PlayTraceBurst(const FRTSNetEventPlayArgs& Args)
{
	RTSNetEventPlayersPrivate::Dispatch(ERTSNetEventType::TraceBurst, Args);
}

void FRTSNetEventPlayers::PlayShellLaunch(const FRTSNetEventPlayArgs& Args)
{
	RTSNetEventPlayersPrivate::Dispatch(ERTSNetEventType::ShellLaunch, Args);
}

void FRTSNetEventPlayers::PlayShellImpact(const FRTSNetEventPlayArgs& Args)
{
	RTSNetEventPlayersPrivate::Dispatch(ERTSNetEventType::ShellImpact, Args);
}

void FRTSNetEventPlayers::PlayDeath(const FRTSNetEventPlayArgs& Args)
{
	RTSNetEventPlayersPrivate::Dispatch(ERTSNetEventType::Death, Args);
}

void FRTSNetEventPlayers::PlayBreak(const FRTSNetEventPlayArgs& Args)
{
	RTSNetEventPlayersPrivate::Dispatch(ERTSNetEventType::Break, Args);
}

void FRTSNetEventPlayers::PlayOneShot(const FRTSNetEventPlayArgs& Args)
{
	RTSNetEventPlayersPrivate::Dispatch(ERTSNetEventType::OneShot, Args);
}

void FRTSNetEventPlayers::PlayAbilityCast(const FRTSNetEventPlayArgs& Args)
{
	RTSNetEventPlayersPrivate::Dispatch(ERTSNetEventType::AbilityCast, Args);
}

void FRTSNetEventPlayers::PlayPlayerNotice(const FRTSNetEventPlayArgs& Args)
{
	RTSNetEventPlayersPrivate::Dispatch(ERTSNetEventType::PlayerNotice, Args);
}

void FRTSNetEventPlayers::PlayGrenadeThrow(const FRTSNetEventPlayArgs& Args)
{
	RTSNetEventPlayersPrivate::Dispatch(ERTSNetEventType::GrenadeThrow, Args);
}

void FRTSNetEventPlayers::PlayGrenadeExplode(const FRTSNetEventPlayArgs& Args)
{
	RTSNetEventPlayersPrivate::Dispatch(ERTSNetEventType::GrenadeExplode, Args);
}

void FRTSNetEventPlayers::PlayStrafeVolley(const FRTSNetEventPlayArgs& Args)
{
	RTSNetEventPlayersPrivate::Dispatch(ERTSNetEventType::StrafeVolley, Args);
}

void FRTSNetEventPlayers::PlayKnockdown(const FRTSNetEventPlayArgs& Args)
{
	RTSNetEventPlayersPrivate::Dispatch(ERTSNetEventType::Knockdown, Args);
}

void FRTSNetEventPlayers::PlayCrewEscape(const FRTSNetEventPlayArgs& Args)
{
	RTSNetEventPlayersPrivate::Dispatch(ERTSNetEventType::CrewEscape, Args);
}

void FRTSNetFacetHandlers::Register(const ERTSNetFacet Facet, const FRTSNetApplyFacet ApplyFn)
{
	RTSNetEventPlayersPrivate::Registry().Facets[uint8(Facet)] = ApplyFn;
}

void FRTSNetFacetHandlers::Apply(const ERTSNetFacet Facet, AActor& Actor, const uint16 Version,
                                 const TConstArrayView<uint8> Bytes)
{
	const auto Handler = RTSNetEventPlayersPrivate::Registry().Facets[uint8(Facet)];
	if (Handler && FRTSNetRole::GetIsConnectedClient(Actor))
	{
		Handler(Actor, Version, Bytes);
	}
}

void FRTSNetLookFields::Register(const ERTSNetLookField Field, const FRTSNetReadState Read, const FRTSNetApplyState Apply)
{
	if (Field < ERTSNetLookField::Count)
	{
		RTSNetEventPlayersPrivate::Registry().Fields[uint8(Field)].Add(FRTSNetStateFns{Read, Apply});
	}
}

TConstArrayView<FRTSNetStateFns> FRTSNetLookFields::Get(const ERTSNetLookField Field)
{
	if (Field >= ERTSNetLookField::Count)
	{
		return TConstArrayView<FRTSNetStateFns>();
	}
	return RTSNetEventPlayersPrivate::Registry().Fields[uint8(Field)];
}

void FRTSNetSoldierStateFns::Set(const FRTSNetReadState Read, const FRTSNetApplyState Apply)
{
	RTSNetEventPlayersPrivate::Registry().Soldier = FRTSNetStateFns{Read, Apply};
}

FRTSNetStateFns FRTSNetSoldierStateFns::Get()
{
	return RTSNetEventPlayersPrivate::Registry().Soldier;
}

void FRTSNetMountAimFns::Set(const FRTSNetReadState Read, const FRTSNetApplyState Apply)
{
	RTSNetEventPlayersPrivate::Registry().Mount = FRTSNetStateFns{Read, Apply};
}

FRTSNetStateFns FRTSNetMountAimFns::Get()
{
	return RTSNetEventPlayersPrivate::Registry().Mount;
}

void FRTSNetRemnantDressing::Register(const FHandler OnSet, const FHandler OnApply)
{
	RTSNetEventPlayersPrivate::Registry().Set = OnSet;
	RTSNetEventPlayersPrivate::Registry().Apply = OnApply;
}

void FRTSNetRemnantDressing::Set(AActor& Wreck, const FRTSNetDressingBlock& Block)
{
	if (auto* const Ledger = FRTSNetDeathLedger::Get(Wreck.GetWorld()); Ledger && not FRTSNetRole::GetIsConnectedClient(Wreck))
	{
		Ledger->Dressing.Add(FObjectKey(&Wreck), Block);
	}
	const auto Handler = RTSNetEventPlayersPrivate::Registry().Set;
	if (Handler && FRTSNetRole::GetIsNetworkedMatch(Wreck.GetWorld()) && not FRTSNetRole::GetIsConnectedClient(Wreck))
	{
		Handler(Wreck, Block);
	}
}

void FRTSNetRemnantDressing::Apply(AActor& Copy, const FRTSNetDressingBlock& Block)
{
	const auto Handler = RTSNetEventPlayersPrivate::Registry().Apply;
	if (Handler && FRTSNetRole::GetIsConnectedClient(Copy))
	{
		Handler(Copy, Block);
	}
}
