#include "RTS_Survival/Units/Tanks/CrewEscape/CrewNet.h"

#include "RTS_Survival/Units/Tanks/CrewEscape/VehicleCrewEscapeSubsystem.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/CrewEscapeProxy.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSquads.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

void UVehicleCrewEscapeSubsystem::TryNoteEscape(FCrewEscapeRun& Run) const
{
	const auto* const Squad = Run.Squad.Get();
	const AActor* const Wreck = Run.bNoWreck ? static_cast<const AActor*>(Squad) : Run.Wreck.Get();
	if (not Squad || not Wreck || not Run.bSquadReady
		|| not FRTSNetEventNotes::AddressOf(*Wreck).Id || not FRTSNetEventNotes::AddressOf(*Squad).Id)
	{
		return;
	}
	Run.bPendingNote = false;
	FRTSNetEventNotes::NoteCrewEscape(*Wreck, *Squad, uint16(Run.AssignmentRolls.GetInitialSeed()),
		uint8(Run.Escapees.Num()));
}

void UVehicleCrewEscapeSubsystem::NetCopy_PlayEscape(const FRTSNetEventPlayArgs& Args)
{
	using namespace CrewNet;
	if (not IsValid(Args.Target) || not Args.World || Args.bEndStateOnly || Args.LateSeconds >= MaximumSeconds)
	{
		return;
	}
	FRTSNetEventBytes Reader(Args.Body, Args.NumBytes);
	FRTSNetAddress Address;
	if (not Reader.ReadAddress(Address))
	{
		return;
	}
	const uint16 Seed = uint16(Reader.Take(2));
	const int32 Survivors = int32(Reader.Take());
	auto* const Squad = Cast<ASquadController>(Args.Resolve(Address));
	auto* const System = Args.World->GetSubsystem<UVehicleCrewEscapeSubsystem>();
	if (not Reader.Good() || not IsValid(Squad) || not System || not Survivors)
	{
		return;
	}
	if (Args.Target == Squad)
	{
		// No hatch or emerge clip. The host reveals the crew at the authoritative scattered rest points.
		constexpr double WrecklessRevealSeconds = 0.3;
		FRTSNetClientSquads::HoldShowUntil(*Squad, Args.HostSeconds + WrecklessRevealSeconds);
		return;
	}
	FCrewEscapeRun Run;
	Run.bCopy = true;
	Run.Squad = Squad;
	Run.Wreck = Args.Target;
	Run.ElapsedSeconds = Args.LateSeconds;
	Run.AssignmentRolls.Initialize(Seed);
	Run.Request.SizeClass = ECrewEscapeSizeClass((Seed >> SizeShift) & 7);
	Run.Request.DeathKind = ECrewEscapeDeathKind((Seed >> DeathShift) & 3);
	Run.Request.bTurretThrown = (Seed & Thrown) != 0;
	Run.Request.VehicleTransform = Args.Target->GetActorTransform();
	Run.Request.bIsSeen = not Args.Target->IsHidden();
	System->GatherHatches(*Args.Target, Run.Hatches);
	System->FilterHatchesForDeath(Run);
	System->ComputeFootprint(Run, *Args.Target);
	const int32 TurretCount = (Seed & TurretSurvivor) ? 1 : 0;
	if (System->AssignEscapees(Run, TurretCount, Survivors - TurretCount))
	{
		FRTSNetClientSquads::HoldShowUntil(*Squad, Args.HostSeconds + MaximumSeconds);
		System->M_Runs.Add(MoveTemp(Run));
	}
}

void UVehicleCrewEscapeSubsystem::TickCopy(FCrewEscapeRun& Run, const float DeltaTime)
{
	auto* const Squad = Run.Squad.Get();
	if (not Squad || Run.ElapsedSeconds >= CrewNet::MaximumSeconds)
	{
		Run.bFinished = true;
		for (const FCrewEscapee& Escapee : Run.Escapees)
		{
			if (auto* const Proxy = Escapee.Proxy.Get())
			{
				Proxy->Destroy();
			}
		}
		return;
	}
	if (not Run.bSquadReady)
	{
		const auto& Soldiers = Squad->GetSquadUnitsForNetRoster();
		if (Soldiers.Num() < Run.Escapees.Num())
		{
			return;
		}
		for (int32 Index = 0; Index < Run.Escapees.Num(); ++Index)
		{
			Run.Escapees[Index].Unit = Soldiers[Index];
		}
		Run.bSquadReady = true;
	}
	bool bFinished = true;
	for (FCrewEscapee& Escapee : Run.Escapees)
	{
		TickEscapee(Run, Escapee, DeltaTime);
		bFinished &= Escapee.bRevealed;
	}
	if (bFinished)
	{
		Run.bFinished = true;
		FRTSNetClientSquads::HoldShowUntil(*Squad, 0.);
	}
}
