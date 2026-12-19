#include "RTSResumeSession.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/Net/RTSNetSoldierState.h"
#include "../Start/RTSMatchStart.h"
#include "../State/RTSNetStateChannel.h"
#include "../Events/RTSNetEventWire.h"
#include "../Events/RTSNetEventPlayers.h"
#include "Engine/World.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"

namespace RTSResumeFlights
{
	static FRTSResumeStreamState* Active(const UWorld* World)
	{
		auto* const Start = FRTSMatchStart::Find(World);
		return Start && Start->bHost && Start->Resume ? &Start->Resume->StreamState : nullptr;
	}

	void Track(const AActor& Shell, const FRTSNetShellLaunch& Data)
	{
		auto* const State = Active(Shell.GetWorld());
		if (not State || not Data.ShotId)
		{
			return;
		}
		constexpr double SecondsPerMs = 0.001;
		auto& Flight = State->Flights.Add(Data.ShotId);
		Flight.Launch = Data;
		Flight.Shell = &Shell;
		Flight.EndSeconds = Shell.GetWorld()->GetTimeSeconds() + Data.FlightMs * SecondsPerMs;
	}

	void Bind(const AActor& Shell, const uint16 Shot, const AActor* Source, const AActor* Target)
	{
		auto* const State = Active(Shell.GetWorld());
		auto* const Flight = State ? State->Flights.Find(Shot) : nullptr;
		if (Flight && Flight->Shell.Get() == &Shell)
		{
			Flight->Source = Source;
			Flight->Target = Target;
		}
	}

	void Impact(UWorld* World, const uint16 Shot, const ERTSNetShellResult Result)
	{
		if (auto* const State = Active(World); State && not RTSWeaponReplay::Continues(Result))
		{
			State->Flights.Remove(Shot);
		}
	}

	static bool Current(const FRTSResumeFlight& Flight, ARTSNetStateChannel& Stream, FRTSNetEvent& Event)
	{
		const auto* const Shell = Flight.Shell.Get();
		if (not Shell || Shell->IsHidden())
		{
			return true;
		}
		auto Data = Flight.Launch;
		const auto* const Motion = Shell->FindComponentByClass<UProjectileMovementComponent>();
		const FVector Velocity = Motion ? Motion->Velocity : Shell->GetVelocity();
		Data.Position = Shell->GetActorLocation();
		Data.Speed = Velocity.Size();
		Data.Direction = Velocity.Rotation();
		Data.Owner = FRTSNetAddress();
		Data.Target = FRTSNetAddress();
		if (const auto* const Source = Flight.Source.Get())
		{
			Data.Owner = Stream.EventAddress(*Source);
		}
		if (const auto* const Target = Flight.Target.Get())
		{
			Data.Target = Stream.EventAddress(*Target);
		}
		constexpr double Milliseconds = 1000.;
		const double Left = Flight.EndSeconds - Shell->GetWorld()->GetTimeSeconds();
		Data.FlightMs = uint16(FMath::Clamp(FMath::RoundToInt(Left * Milliseconds), 0, int32(MAX_uint16)));
		return FRTSNetEventWire::Launch(Data, Event);
	}

	static bool ObserveState(const AActor& Actor, FRTSNetEvent& Event)
	{
		const uint8 Field = Event.SubKey();
		// During pause the anim graph has not consumed its installed combat target yet.
		if (Event.Type == ERTSNetEventType::SoldierState)
		{
			const auto* const Soldier = Cast<ASquadUnit>(&Actor);
			return Soldier && Soldier->NetCopy_LastCombatState().bReceived && Soldier->NetCopy_LastCombatState().Pack(Event.Body) == Event.Size;
		}
		if (Event.Type != ERTSNetEventType::Look)
		{
			return FRTSResumeAim::Observe(Actor, Event);
		}
		constexpr uint8 Extended = 128;
		const int32 Prefix = Event.Body[0] == Extended ? 2 : 1;
		// A replica has no host GUID allocator. Its seat resolver stores the carrier address.
		if (ERTSNetLookField(Field) == ERTSNetLookField::Carrier)
		{
			const auto* const Squad = Cast<ASquadController>(&Actor);
			const uint64 Key = Squad ? Squad->NetCopy_CarrierKey() : 0;
			FRTSNetEvent Buffer;
			FRTSNetEventBytes Writer(Buffer);
			if (not Squad || not Writer.Address({Key >> 2, ERTSNetAddressKind(Key & 3)}) || Writer.Used() + Prefix != Event.Size)
			{
				return false;
			}
			FMemory::Memcpy(Event.Body + Prefix, Buffer.Body, Writer.Used());
			return true;
		}
		const auto Handlers = FRTSNetLookFields::Get(ERTSNetLookField(Field));
		const auto Output = MakeArrayView(Event.Body + Prefix, Event.Capacity - Prefix);
		for (const auto& Handler : Handlers)
		{
			FMemory::Memzero(Output.GetData(), Output.Num());
			const int32 Size = Handler.Read ? Handler.Read(Actor, Field, Output) : 0;
			if (Size > 0)
			{
				return Size + Prefix == Event.Size;
			}
		}
		return false;
	}

	static TArray<uint8> Encode(const FRTSNetEvent& Event)
	{
		FRTSStartWire Body;
		Body.Put(uint8(Event.Type), 1);
		Body.Put(Event.Address.Key(), 8);
		Body.Put(Event.Generation, 1);
		Body.Data.Append(Event.Body, Event.Size);
		return MoveTemp(Body.Data);
	}
}

ERTSApplyResult FRTSResumeStream::CaptureUnits(FRTSSnapshotWriter& Writer)
{
	using EResult = ERTSApplyResult;
	if (not State.Step)
	{
		auto* const Connection = Stream.GetNetConnection();
		if (not Connection)
		{
			return EResult::Invalid;
		}
		Stream.M_EventFrame.StampMs = Writer.Manifest.Cut.Movement;
		Stream.PollPresentation(*Connection);
		for (const auto& Pair : Stream.M_StateSender.M_Rows)
		{
			auto& Event = State.Presentation.Add_GetRef(Pair.Value.Value);
			Event.Generation = FRTSNetRosterGeneration::ToWire(Stream.M_HostSquads.GetRoster().GetGeneration());
		}
		State.Presentation.Sort([](const FRTSNetEvent& First, const FRTSNetEvent& Second)
		{
			if (First.Address.Key() != Second.Address.Key())
			{
				return First.Address.Key() < Second.Address.Key();
			}
			return First.Type == Second.Type ? First.SubKey() < Second.SubKey() : First.Type < Second.Type;
		});
		TArray<uint16> Shots;
		State.Flights.GetKeys(Shots);
		Shots.Sort();
		for (const uint16 Shot : Shots)
		{
			FRTSNetEvent Event;
			if (not RTSResumeFlights::Current(State.Flights.FindRef(Shot), Stream, Event))
			{
				return EResult::Invalid;
			}
			if (Event.Size)
			{
				State.Presentation.Add(Event);
			}
		}
		++State.Step;
	}
	for (int32 Index = 0; Index < RTSResumeWire::Slice && State.Presentation.IsValidIndex(State.Cursor); ++Index)
	{
		const auto& Event = State.Presentation[State.Cursor++];
		const uint8 Kind = Event.Type == ERTSNetEventType::ShellLaunch ? RTSResumeRows::Flight : RTSResumeRows::Unit;
		if (not Writer.Add(State.Section, Kind, State.Cursor, RTSResumeFlights::Encode(Event)))
		{
			return EResult::Invalid;
		}
	}
	return State.Cursor == State.Presentation.Num() ? EResult::Applied : EResult::Waiting;
}

bool FRTSResumeStream::ApplyUnit(const FRTSResumeRow& Row)
{
	using EType = ERTSNetEventType;
	FRTSStartWire Body;
	Body.Data = Row.Data;
	FRTSNetEvent Event;
	Event.Type = EType(Body.Read(1));
	const uint64 Address = Body.Read(8);
	Event.Address = {Address >> 2, ERTSNetAddressKind(Address & 3)};
	Event.Generation = uint8(Body.Read(1));
	const int32 Bytes = Body.Data.Num() - Body.Cursor;
	const bool bFlight = Row.Kind == RTSResumeRows::Flight;
	const bool bState = Event.Type == EType::Look || Event.Type == EType::SoldierState || Event.Type == EType::MountAim;
	if (not Body.bValid || Bytes <= 0 || Bytes > Event.Capacity || (bFlight ? Event.Type != EType::ShellLaunch : not bState))
	{
		return false;
	}
	Event.Size = uint8(Bytes);
	FMemory::Memcpy(Event.Body, Body.Data.GetData() + Body.Cursor, Bytes);
	if (not FRTSNetEventWire::Valid(Event))
	{
		return false;
	}
	if (bFlight)
	{
		FRTSNetShellLaunch Launch;
		if (not FRTSNetEventWire::ReadLaunch(Event, Launch))
		{
			return false;
		}
		auto* const Copy = RTSResumeFlights::Restore(Stream, Event, State.Stamp);
		if (not IsValid(Copy))
		{
			return false;
		}
		State.FlightCopies.Add(Launch.ShotId, Copy);
	}
	else
	{
		auto* const Actor = Stream.ResolveEvent(Event).Actor;
		if (not IsValid(Actor))
		{
			return false;
		}
		if (Event.Type == EType::Look && Event.SubKey() == uint8(ERTSNetLookField::Modules))
		{
			auto* const Tank = Cast<ATankMaster>(Actor);
			if (not Tank || not Tank->NetCopy_FinalizePausedModules())
			{
				return false;
			}
		}
		FRTSNetEventPlayers::Play({&World, Actor, Event.Body, Event.Size, State.Stamp, 0.f, true, &Event, &Stream});
		if (Event.Type == EType::MountAim && not FRTSResumeAim::Snap(*Actor, Event))
		{
			return false;
		}
	}
	State.AppliedUnits.Add(Row.Key, Event);
	return true;
}

bool FRTSResumeStream::ObserveUnit(const uint64 Key, TArray<uint8>& Data) const
{
	const auto* const Stored = State.AppliedUnits.Find(Key);
	if (not Stored)
	{
		return false;
	}
	auto Event = *Stored;
	if (Event.Type == ERTSNetEventType::ShellLaunch)
	{
		FRTSNetShellLaunch Flight;
		if (not FRTSNetEventWire::ReadLaunch(Event, Flight))
		{
			return false;
		}
		const auto* const Copy = State.FlightCopies.FindRef(Flight.ShotId).Get();
		if (not Copy)
		{
			return false;
		}
		Flight.Position = Copy->GetActorLocation();
		Event = FRTSNetEvent();
		if (not FRTSNetEventWire::Launch(Flight, Event))
		{
			return false;
		}
	}
	else if (const auto* const Actor = Stream.ResolveEvent(Event).Actor;
		not IsValid(Actor) || not RTSResumeFlights::ObserveState(*Actor, Event))
	{
#if RTS_WITH_MAP_TESTS
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE dependency row=%llu actor=%s type=%u field=%u size=%u"),
			Key, *GetNameSafe(Actor), uint32(Stored->Type), uint32(Stored->SubKey()), uint32(Stored->Size));
#endif
		return false;
	}
	Data = RTSResumeFlights::Encode(Event);
	return true;
}
