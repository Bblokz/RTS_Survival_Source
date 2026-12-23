// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"

#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEventLines.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

namespace RTSNetCuesPrivate
{
	FRTSNetCues::FPlayer Players[uint8(ERTSNetCue::Count)] = {};

	uint64 AddressKey(const AActor* Actor)
	{
		if (not IsValid(Actor))
		{
			return 0;
		}
#if RTS_WITH_MAP_TESTS
		if (FRTSNetSmokeEventLines::PlaybackActor == Actor)
		{
			return FRTSNetSmokeEventLines::PlaybackAddress.Key();
		}
#endif
		if (const auto* const Host = FRTSNetHostEvents::Find(Actor->GetWorld()))
		{
			return Host->AddressOf(*Actor).Key();
		}
		// A guest only knows the network number of replicated units by heart.
		const UWorld* const World = Actor->GetWorld();
		const UNetDriver* const Driver = World ? World->GetNetDriver() : nullptr;
		if (not Driver || not Driver->GuidCache.IsValid())
		{
			return 0;
		}
		FRTSNetAddress Address;
		Address.Id = Driver->GuidCache->GetNetGUID(Actor).ObjectId;
		return Address.Key();
	}

	void ReportCue(const FRTSNetCue& Cue, const TCHAR* Side, const uint64 Key, const int32 Result)
	{
		if (not FRTSNetCues::GetIsProofOn())
		{
			return;
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE CUE side=%s kind=%d key=%llu param=%d amount=%d result=%d"),
			Side, int32(Cue.Kind), Key, int32(Cue.Param), Cue.Amount, Result);
	}

	/** @brief Right for an enemy in the fog and wrong for an ally, so a test needs the owner as well. */
	void ReportWithheld(const AActor& Subject, const FRTSNetCue& Cue)
	{
		if (not FRTSNetCues::GetIsProofOn())
		{
			return;
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE WITHHELD side=host kind=%d key=%llu owner=%d hidden=%d at=%s"),
			int32(Cue.Kind), AddressKey(&Subject), FRTSPlayers::GetOwningPlayerOfActor(&Subject),
			int32(Subject.IsHidden()), *Subject.GetActorLocation().ToCompactString());
	}

	bool GetIsGuestTold(const AActor& Subject, const ERTSNetCueAudience Audience)
	{
		switch (Audience)
		{
		case ERTSNetCueAudience::Owner:
			return FRTSPlayers::GetOwningPlayerOfActor(&Subject) == FRTSMatchSlots::Guest;
		case ERTSNetCueAudience::Seers:
			return FRTSNetFeedback::Allowed(&Subject);
		default:
			return true;
		}
	}

	void Collect(FRTSNetHostEvents& Host, const AActor* Subject, const FRTSNetCue& Cue, const bool bMayGetLost,
		const bool bSeersOnly)
	{
		FRTSNetEvent Event;
		if (not FRTSNetCues::Pack(Cue, Event))
		{
			ReportCue(Cue, TEXT("host"), AddressKey(Subject), 0);
			return;
		}
		Event.Type = bMayGetLost ? ERTSNetEventType::SoftCue : ERTSNetEventType::UnitCue;
		if (bMayGetLost && bSeersOnly && Subject)
		{
			// Checked again when it leaves: a queued shout must not betray an enemy that has reached the fog since.
			Event.FeedbackSubject = const_cast<AActor*>(Subject);
		}
		const FVector Origin = Subject ? Subject->GetActorLocation() : Cue.Point.Get(FVector::ZeroVector);
		Host.Collect(Event, Subject, FRTSNetAudibility{Origin, Origin});
		ReportCue(Cue, TEXT("host"), AddressKey(Subject), 1);
	}
}

bool FRTSNetCues::GetIsProofOn()
{
#if RTS_WITH_MAP_TESTS
	static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("RTSNetCueLines"));
	return bOn;
#else
	return false;
#endif
}

void FRTSNetCues::Proof(const AActor* Actor, const TCHAR* What, const FString& Value)
{
	if (not GetIsProofOn() || not IsValid(Actor))
	{
		return;
	}
	const bool bGuest = FRTSNetRole::GetIsConnectedClient(*Actor);
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE SHOWN side=%s what=%s key=%llu value=%s"),
		bGuest ? TEXT("guest") : TEXT("host"), What, RTSNetCuesPrivate::AddressKey(Actor), *Value);
}

void FRTSNetCues::ProofSome(const AActor* Actor, const TCHAR* What)
{
	if (not GetIsProofOn())
	{
		return;
	}
	constexpr int32 AlwaysLogged = 5;
	constexpr int32 LoggedOneIn = 100;
	static TMap<FName, int32> Counts;
	const int32 Count = ++Counts.FindOrAdd(What);
	if (Count <= AlwaysLogged || Count % LoggedOneIn == 0)
	{
		Proof(Actor, What, FString::FromInt(Count));
	}
}

bool FRTSNetCues::Pack(const FRTSNetCue& Cue, FRTSNetEvent& OutEvent)
{
	if (Cue.Kind == ERTSNetCue::None || Cue.Kind >= ERTSNetCue::Count)
	{
		return false;
	}
	FRTSNetEventBytes Writer(OutEvent);
	Writer.Put(uint8(Cue.Kind));
	Writer.Put((Cue.Amount ? RTSNetCueWire::HasAmount : 0) | (Cue.Point.IsSet() ? RTSNetCueWire::HasPoint : 0)
		| (Cue.End.IsSet() ? RTSNetCueWire::HasEnd : 0));
	Writer.Put(Cue.Param);
	if (Cue.Amount)
	{
		Writer.Put(uint32(Cue.Amount), RTSNetCueWire::AmountBytes);
	}
	if (Cue.Point.IsSet())
	{
		Writer.Point(Cue.Point.GetValue());
	}
	if (Cue.End.IsSet())
	{
		Writer.Point(Cue.End.GetValue());
	}
	return Writer.Good();
}

bool FRTSNetCues::Unpack(const FRTSNetEvent& Event, FRTSNetCue& OutCue)
{
	FRTSNetEventBytes Reader(Event.Body, Event.Size);
	OutCue = FRTSNetCue();
	OutCue.Kind = ERTSNetCue(Reader.Take());
	const uint8 Flags = uint8(Reader.Take());
	OutCue.Param = uint8(Reader.Take());
	if (Flags & RTSNetCueWire::HasAmount)
	{
		OutCue.Amount = int32(uint32(Reader.Take(RTSNetCueWire::AmountBytes)));
	}
	if (Flags & RTSNetCueWire::HasPoint)
	{
		OutCue.Point = Reader.ReadPoint();
	}
	if (Flags & RTSNetCueWire::HasEnd)
	{
		OutCue.End = Reader.ReadPoint();
	}
	return Reader.Good() && OutCue.Kind != ERTSNetCue::None && OutCue.Kind < ERTSNetCue::Count;
}

void FRTSNetCues::Note(const AActor& Subject, const FRTSNetCue& Cue, const ERTSNetCueAudience Audience,
                       const bool bMayGetLost)
{
	auto* const Host = FRTSNetHostEvents::Find(Subject.GetWorld());
	if (not Host || not Host->HasReader(Subject.GetWorld()))
	{
		return;
	}
	if (not RTSNetCuesPrivate::GetIsGuestTold(Subject, Audience))
	{
		RTSNetCuesPrivate::ReportWithheld(Subject, Cue);
		return;
	}
	RTSNetCuesPrivate::Collect(*Host, &Subject, Cue, bMayGetLost, Audience == ERTSNetCueAudience::Seers);
}

void FRTSNetCues::NoteAt(UWorld* World, const FRTSNetCue& Cue)
{
	auto* const Host = FRTSNetHostEvents::Find(World);
	if (not Host || not Host->HasReader(World))
	{
		return;
	}
	RTSNetCuesPrivate::Collect(*Host, nullptr, Cue, false, false);
}

void FRTSNetCues::Register(const ERTSNetCue Kind, const FPlayer Player)
{
	if (Kind != ERTSNetCue::None && Kind < ERTSNetCue::Count)
	{
		RTSNetCuesPrivate::Players[uint8(Kind)] = Player;
	}
}

void FRTSNetCues::Play(const FRTSNetEventPlayArgs& Args)
{
	FRTSNetCue Cue;
	if (not Args.World || not Args.Event || not FRTSNetRole::GetIsConnectedClient(Args.World)
		|| not Unpack(*Args.Event, Cue))
	{
		return;
	}
	const FPlayer Player = RTSNetCuesPrivate::Players[uint8(Cue.Kind)];
	const int32 Result = not Player ? 0 : (Args.bEndStateOnly ? 2 : 1);
	RTSNetCuesPrivate::ReportCue(Cue, TEXT("guest"), Args.Event->Address.Key(), Result);
	if (Player)
	{
		Player(FRTSNetCuePlayArgs{*Args.World, Args.Target, Cue, Args.LateSeconds, Args.bEndStateOnly});
	}
}
