// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "TimerManager.h"
#include "RTS_Survival/Weapons/Net/WeaponReplayMath.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/WeaponStateAircraftStrafeGun.h"
#include "RTS_Survival/Weapons/ICBM/ICBMLaunchComponent/ICBMLaunchComponent.h"

namespace RTSWeaponReplay
{
	struct FPendingBurst
	{
		TWeakObjectPtr<AActor> Owner;
		FVector Offset;
		double Started;
		double HostSeconds;
		float Late;
		float Interval;
		int32 Count;
		uint16 Revision;
		uint8 Packed;

		void TryPlay() const
		{
			auto* const Actor = Owner.Get();
			if (not Actor || not FRTSNetRole::GetIsConnectedClient(*Actor))
			{
				return;
			}
			auto* const World = Actor->GetWorld();
			const double Wait = World->GetTimeSeconds() - Started;
			auto* const Soldier = Cast<ASquadUnit>(Actor);
			if (Wait > HoldSeconds || (Soldier && not Soldier->IsUnitAlive()))
			{
				return;
			}
			const bool bMatches = not Soldier || Soldier->NetCopy_WeaponRevision() == Revision;
			auto* const State = bMatches ? Weapon(Actor, Packed) : nullptr;
			if (IsValid(State))
			{
				// This trigger already passed its render-age gate. The revision wait is a separate
				// presentation delay. Do not erase the first round while the replacement mesh loads.
				State->NetCopy_PlayBurst(Count, Interval, Actor->GetActorLocation() + Offset, Late, HostSeconds, *Actor);
				return;
			}
			if (Soldier)
			{
				World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Actor, [Pending = *this]()
				{
					Pending.TryPlay();
				}));
			}
		}
	};

	void Burst(const FRTSNetEventPlayArgs& Args)
	{
		if (not IsValid(Args.Target) || not Args.World || Args.bEndStateOnly)
		{
			return;
		}
		FRTSNetEventBytes Reader(Args.Body, Args.NumBytes);
		uint8 Packed = uint8(Reader.Take());
		if (Args.Event && RTSNetBurst::HasOrigin(Args.Event->Address.Kind, Packed))
		{
			Reader.Skip(RTSNetBurst::OriginBytes);
			Packed &= uint8(~RTSNetBurst::HiddenMount);
		}
		const uint16 Revision = (Packed & RTSNetBurst::HasRevision) ? uint16(Reader.Take(sizeof(uint16))) : 0;
		const int32 Count = int32(Reader.Take());
		constexpr float Step = 0.005f;
		const float Interval = Count > 1 ? Step * Reader.Take() : 0.f;
		const FVector Offset = FRTSNetEventWire::AimOffset(uint32(Reader.Take(4)));
		if (not Reader.Good() || (Count == 0 && not (Packed & RTSNetBurst::Stop)))
		{
			return;
		}
		const FPendingBurst Pending
		{
			Args.Target, Offset, Args.World->GetTimeSeconds(), Args.HostSeconds, Args.LateSeconds, Interval, Count,
			Revision, uint8(Packed & ~(RTSNetBurst::HasRevision | RTSNetBurst::Stop))
		};
		Pending.TryPlay();
	}

	void Strafe(const FRTSNetEventPlayArgs& Args)
	{
		FRTSNetEventBytes Reader(Args.Body, Args.NumBytes);
		auto* Gun = Cast<UWeaponStateAircraftStrafeGun>(Weapon(Args.Target, uint8(Reader.Take())));
		const FVector Aim = Reader.ReadPoint();
		const int16 Height = int16(Reader.Take(2));
		const uint16 Seed = uint16(Reader.Take(2));
		if (IsValid(Gun) && Reader.Good() && not Args.bEndStateOnly)
		{
			Gun->NetCopy_Volley(Aim, Height, Seed, Args.LateSeconds);
		}
	}

	int32 ReadSilo(const AActor& Owner, const uint8, const TArrayView<uint8> Out)
	{
		const auto* Silo = Owner.FindComponentByClass<UICBMLaunchComponent>();
		if (not Silo || Out.Num() < 2)
		{
			return 0;
		}
		const uint16 Mask = Silo->NetCopy_ReadSockets();
		Out[0] = 128 | (Mask & 127);
		Out[1] = Mask >> 7;
		return 2;
	}

	void ApplySilo(AActor& Owner, const TConstArrayView<uint8> Bytes, const float Late)
	{
		auto* Silo = Owner.FindComponentByClass<UICBMLaunchComponent>();
		if (Silo && Bytes.Num() == 2 && (Bytes[0] & 128))
		{
			Silo->NetCopy_ApplySockets((Bytes[0] & 127) | (uint16(Bytes[1]) << 7));
		}
	}

	bool RegisterWeapons()
	{
		using Type = ERTSNetEventType;
		using Kind = ERTSNetAddressKind;
		FRTSNetEventNotes::SetWeaponReader(Source);
		for (const auto Address : {Kind::Pawn, Kind::Soldier, Kind::Runtime, Kind::Map})
		{
			FRTSNetEventPlayers::Register(Type::TraceBurst, Address, Burst);
			FRTSNetEventPlayers::Register(Type::ShellLaunch, Address, Launch);
			FRTSNetEventPlayers::Register(Type::StrafeVolley, Address, Strafe);
		}
		FRTSNetEventPlayers::Register(Type::ShellImpact, Kind::Pawn, Impact);
		FRTSNetEventPlayers::Register(Type::AbilityCast, Kind::Pawn, PlayAbility);
		FRTSNetEventPlayers::Register(Type::OneShot, Kind::Runtime, OneShot);
		FRTSNetLookFields::Register(ERTSNetLookField::Mode, ReadSilo, ApplySilo);
		RegisterMounts();
		return true;
	}

	const bool WeaponsRegistered = RegisterWeapons();
}
