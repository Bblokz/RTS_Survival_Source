// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetLaunchTrace.h"
#include "../Resume/RTSResumeFlights.h"

#include "Misc/CommandLine.h"


namespace RTSNetNotesPrivate
{
	FRTSNetEventNotes::FWeaponReader WeaponReader = nullptr;

	void PackDeath(FRTSNetEventBytes& Writer, const ERTSNetAddressKind Kind, const FRTSNetDeathLook& Look)
	{
		Writer.Put(Look.Flags);
		if (Kind == ERTSNetAddressKind::Pawn && (Look.Flags & 128))
		{
			Writer.Put(Look.Seed, 2);
			for (const int16 Speed : Look.Velocity)
			{
				Writer.Put(uint16(Speed), 2);
			}
			return;
		}
		Writer.Put(Look.Yaw);
		if (Kind == ERTSNetAddressKind::Soldier)
		{
			Writer.Put(Look.PitchSpeed);
			Writer.Put(Look.Damage);
			return;
		}
		Writer.Put(Look.Seed, 2);
		if (Kind == ERTSNetAddressKind::Map)
		{
			Writer.Put(Look.CrusherSpeed, 2);
		}
	}
}

void FRTSNetEventNotes::SetWeaponReader(const FWeaponReader Reader)
{
	RTSNetNotesPrivate::WeaponReader = Reader;
}

FRTSNetAddress FRTSNetEventNotes::AddressOf(const AActor& Actor)
{
	const auto* const Host = FRTSNetHostEvents::Find(Actor.GetWorld());
	return Host ? Host->AddressOf(Actor) : FRTSNetAddress();
}

void FRTSNetEventNotes::CollectTraceBurst(FRTSNetHostEvents& Host, const UWeaponState& Weapon, const int32 NumRounds,
                                      const float RoundIntervalSeconds, const FVector& AimPoint)
{
	if (not RTSNetNotesPrivate::WeaponReader)
	{
		return;
	}
	const FRTSNetWeaponSource Source = RTSNetNotesPrivate::WeaponReader(Weapon);
	if (not IsValid(Source.Owner) || not Host.HasReader(Source.Owner->GetWorld()))
	{
		return;
	}
	const FVector Origin = Source.Owner->GetActorLocation();
	FRTSNetEvent Event;
	FRTSNetEventBytes Writer(Event);
	const bool bAnchor = NumRounds > 0 && Source.bHiddenSoldier;
	Writer.Put(Source.Weapon | (bAnchor ? RTSNetBurst::HiddenMount : 0)
		| (NumRounds == 0 ? RTSNetBurst::Stop : 0) | (Source.Revision ? RTSNetBurst::HasRevision : 0));
	if (bAnchor && not Writer.Point(Origin))
	{
		return;
	}
	if (Source.Revision)
	{
		Writer.Put(Source.Revision, sizeof(Source.Revision));
	}
	Writer.Put(NumRounds);
	if (NumRounds > 1)
	{
		constexpr float StepSeconds = 0.005f;
		Writer.Put(FMath::RoundToInt(RoundIntervalSeconds / StepSeconds));
	}
	const FVector Endpoint = NumRounds == 0 ? Origin : AimPoint;
	if (Writer.Put(FRTSNetEventWire::Aim(Endpoint - Origin), 4))
	{
		Host.Collect(Event, Source.Owner, FRTSNetAudibility{Origin, Endpoint, Source.RadiusCm});
	}
}

uint16 FRTSNetEventNotes::NoteShellLaunched(const AActor& Shell, const FRTSNetShellLaunch& Launch)
{
	auto* const Host = FRTSNetHostEvents::Find(Shell.GetWorld());
	if (not Host)
	{
		return 0;
	}
	FRTSNetShellLaunch Data = Launch;
	Data.ShotId = Host->NextShot();
	RTSResumeFlights::Track(Shell, Data);
	if (not Host->HasReader(Shell.GetWorld()))
	{
		return Data.ShotId;
	}
	FRTSNetEvent Event;
	if (not FRTSNetEventWire::Launch(Data, Event))
	{
		return 0;
	}
	Host->Collect(Event);
#if RTS_WITH_MAP_TESTS
	if (Launch.Kind == ERTSNetShellKind::Bomb)
	{
		FRTSNetLaunchTrace::Host(nullptr, Data.ShotId);
	}
#endif
	return Data.ShotId;
}

void FRTSNetEventNotes::NoteShellImpact(const uint16 ShotId, const FRTSNetShellImpact& Impact)
{
	auto* const Host = FRTSNetHostEvents::Find(Impact.World);
	if (not Host || ShotId == 0)
	{
		return;
	}
	FRTSNetShellImpact Data = Impact;
	RTSResumeFlights::Impact(Impact.World, ShotId, Impact.Result);
	if (not Host->HasReader(Impact.World))
	{
		return;
	}
	Data.ShotId = ShotId;
	FRTSNetEvent Event;
	if (FRTSNetEventWire::Impact(Data, Event))
	{
		Host->Collect(Event);
	}
}

void FRTSNetEventNotes::NoteDeath(const AActor& Dying, const FRTSNetDeathLook& Look)
{
	auto* const Host = FRTSNetHostEvents::Find(Dying.GetWorld());
	if (not Host || not Host->HasReader(Dying.GetWorld()))
	{
		return;
	}
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::Death;
	Event.Address = Host->AddressOf(Dying);
	FRTSNetEventBytes Writer(Event);
	RTSNetNotesPrivate::PackDeath(Writer, Event.Address.Kind, Look);
	Host->Collect(Event, &Dying);
}

void FRTSNetEventNotes::NoteBreak(const AActor& MapActor, const uint8 Facet, const uint16 NewVersion,
                                 const TConstArrayView<uint8> Delta)
{
	auto* const Host = FRTSNetHostEvents::Find(MapActor.GetWorld());
	if (not Host || not Host->HasReader(MapActor.GetWorld()) || FParse::Param(FCommandLine::Get(), TEXT("RTSNetEventsDropBreaks")))
	{
		return;
	}
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::Break;
	FRTSNetEventBytes Writer(Event);
	Writer.Put(Facet);
	Writer.Put(NewVersion, 2);
	for (const uint8 Value : Delta)
	{
		if (not Writer.Put(Value))
		{
			return;
		}
	}
	Host->Collect(Event, &MapActor);
}

void FRTSNetEventNotes::NoteObjectState(const AActor& Actor, const uint8 Facet, const TConstArrayView<uint8> WholeState)
{
	if (FRTSNetHostEvents::Find(Actor.GetWorld()))
	{
		FRTSNetObjectStates::Note(Actor, Facet, WholeState);
	}
}

void FRTSNetEventNotes::NoteOneShot(const ERTSNetOneShot Kind, const AActor* Target, const FVector& Point, const uint8 Param)
{
	NoteOneShot(IsValid(Target) ? Target->GetWorld() : nullptr, Kind, Target, Point, Param);
}

void FRTSNetEventNotes::NoteOneShot(UWorld* World, const ERTSNetOneShot Kind, const AActor* Target,
                                   const FVector& Point, const uint8 Param)
{
	auto* const Host = FRTSNetHostEvents::Find(World);
	if (not Host || not Host->HasReader(World))
	{
		return;
	}
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::OneShot;
	FRTSNetEventBytes Writer(Event);
	Writer.Put(uint8(Kind));
	Writer.Put(Param);
	if (Writer.Point(Point))
	{
		Host->Collect(Event, Target);
	}
}

void FRTSNetEventNotes::NoteAbilityCast(const FRTSNetAbilityCast& Cast)
{
	auto* const Host = FRTSNetHostEvents::Find(Cast.World);
	if (not Host || not Host->HasReader(Cast.World))
	{
		return;
	}
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::AbilityCast;
	FRTSNetEventBytes Writer(Event);
	Writer.Put((Cast.LineEnd.IsSet() ? 1 : 0) | (Cast.Direction.IsSet() ? 2 : 0) | (Cast.bMustArrive ? 4 : 0));
	Writer.Put(Cast.Ability);
	Writer.Put(Cast.Player);
	Writer.Put(Cast.CastId);
	Writer.Point(Cast.Point);
	if (Cast.LineEnd.IsSet())
	{
		Writer.Point(Cast.LineEnd.GetValue());
	}
	if (Cast.Direction.IsSet())
	{
		Writer.Put(Cast.Direction.GetValue());
	}
	if (Writer.Good())
	{
		Host->Collect(Event);
	}
}

void FRTSNetEventNotes::NotePlayerNotice(const uint8 Player, const ERTSNetNoticeKind Kind, const uint8 Line,
                                        const AActor* Source)
{
	NotePlayerNotice(IsValid(Source) ? Source->GetWorld() : nullptr, Player, Kind, Line, Source);
}

void FRTSNetEventNotes::NotePlayerNotice(UWorld* World, const uint8 Player, const ERTSNetNoticeKind Kind,
                                        const uint8 Line, const AActor* Source)
{
	auto* const Host = FRTSNetHostEvents::Find(World);
	if (not Host || Player == 0 || not Host->HasReader(World))
	{
		return;
	}
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::PlayerNotice;
	FRTSNetEventBytes Writer(Event);
	Writer.Put(uint8(Kind));
	Writer.Put(Line);
	Host->Collect(Event, Source, FRTSNetAudibility(), Player);
}

void FRTSNetEventNotes::NoteGrenadeThrow(const AActor& Thrower, const uint16 ThrowId, const uint8 Settings,
                                        const FVector& Target, const float Duration)
{
	auto* const Host = FRTSNetHostEvents::Find(Thrower.GetWorld());
	if (not Host || not Host->HasReader(Thrower.GetWorld()))
	{
		return;
	}
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::GrenadeThrow;
	FRTSNetEventBytes Writer(Event);
	Writer.Put(ThrowId, 2);
	Writer.Put(Settings);
	Writer.Point(Target);
	if (Writer.Put(FMath::RoundToInt(Duration * 1000), 2))
	{
		Host->Collect(Event, &Thrower);
	}
}

void FRTSNetEventNotes::NoteGrenadeExplode(const AActor& Grenade, const uint16 ThrowId, const FVector& Point)
{
	auto* const Host = FRTSNetHostEvents::Find(Grenade.GetWorld());
	if (not Host || not Host->HasReader(Grenade.GetWorld()))
	{
		return;
	}
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::GrenadeExplode;
	FRTSNetEventBytes Writer(Event);
	Writer.Put(ThrowId, 2);
	if (Writer.Point(Point))
	{
		Host->Collect(Event);
	}
}

void FRTSNetEventNotes::NoteStrafeVolley(const AActor& Aircraft, const uint8 Weapon, const FVector& Aim,
                                        const int16 Ground, const uint16 Seed)
{
	auto* const Host = FRTSNetHostEvents::Find(Aircraft.GetWorld());
	if (not Host || not Host->HasReader(Aircraft.GetWorld()))
	{
		return;
	}
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::StrafeVolley;
	FRTSNetEventBytes Writer(Event);
	Writer.Put(Weapon);
	Writer.Point(Aim);
	Writer.Put(uint16(Ground), 2);
	if (Writer.Put(Seed, 2))
	{
		Host->Collect(Event, &Aircraft, FRTSNetAudibility{Aircraft.GetActorLocation(), Aim});
	}
}

void FRTSNetEventNotes::NoteKnockdown(const AActor& Soldier, const uint8 Yaw)
{
	auto* const Host = FRTSNetHostEvents::Find(Soldier.GetWorld());
	if (not Host || not Host->HasReader(Soldier.GetWorld()))
	{
		return;
	}
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::Knockdown;
	FRTSNetEventBytes Writer(Event);
	Writer.Put(Yaw);
	const FVector Origin = Soldier.GetActorLocation();
	Host->Collect(Event, &Soldier, FRTSNetAudibility{Origin, Origin});
}

void FRTSNetEventNotes::NoteCrewEscape(const AActor& Source, const AActor& Squad, const uint16 Seed, const uint8 Survivors)
{
	auto* const Host = FRTSNetHostEvents::Find(Source.GetWorld());
	if (not Host || not Host->HasReader(Source.GetWorld()))
	{
		return;
	}
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::CrewEscape;
	FRTSNetEventBytes Writer(Event);
	Writer.Address(Host->AddressOf(Squad));
	Writer.Put(Seed, 2);
	Writer.Put(Survivors);
	Host->Collect(Event, &Source);
}

void FRTSNetEventNotes::NoteDrop(UWorld* World, const FVector& Start, const FVector& Ground, const uint8 Ability)
{
	auto* const Host = FRTSNetHostEvents::Find(World);
	if (not Host || not Host->HasReader(World))
	{
		return;
	}
	FRTSNetEvent Event;
	Event.Type = ERTSNetEventType::OneShot;
	FRTSNetEventBytes Writer(Event);
	Writer.Put(uint8(ERTSNetOneShot::Drop));
	Writer.Put(Ability);
	if (Writer.Point(Start) && Writer.Point(Ground))
	{
		Host->Collect(Event);
	}
}
