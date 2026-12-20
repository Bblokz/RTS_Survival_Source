#include "CoopMatchContext.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
#include "CoopFixture.h"
#include "../../Net/Start/RTSMatchStart.h"
#include "../../Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

bool FCoopMatchContext::Handles(const ERTSControl Kind)
{
	return Kind == ERTSControl::CoopFilmVote || Kind == ERTSControl::NeedMissionFull;
}

void FCoopMatchContext::Vote(const FCoopFilmVote Ballot)
{
	RTS_COOP_COST(Film);
	if (not Ballot.bCompleted || Start.Resume->Blocked() || Ballot.Generation != Start.M_Header.Generation
		|| Ballot.Round != Start.M_Header.Round)
	{
		return;
	}
	if (Start.bHost)
	{
		Players.Films.Vote(1, Ballot);
		return;
	}
	Start.Send(ERTSControl::CoopFilmVote, CoopPlayerWire::Vote(Ballot.Instance));
}

bool FCoopMatchContext::Receive(const ERTSControl Kind, FRTSStartWire& Body)
{
	RTS_COOP_COST(Film);
	if (Start.Resume->Blocked() || bFrozen)
	{
		return true;
	}
	if (Kind == ERTSControl::CoopFilmVote)
	{
		return CoopPlayerWire::Receive(Players.Films, Start.M_Header, Body);
	}
	const uint32 Seen = Body.Number();
	const auto* Source = Journal();
	auto* Stream = Start.Channel.Get();
	CoopMissionWire::FParts Parts;
	if (not Body.Complete() || not Source || not Stream || not Missions.Repair(*Source, Seen, Parts))
	{
		return false;
	}
	for (const auto& Part : Parts)
	{
		if (not Stream->QueueCoop(Part))
		{
			return false;
		}
	}
	return true;
}

bool FCoopMatchContext::Read(const ECoopRead Status)
{
	RTS_COOP_COST(Replication);
	if (Status == ECoopRead::NeedFull && not bRepair && not Start.bHost)
	{
		FRTSStartWire Request;
		Request.Put(View->Reader().Revision());
		Start.Send(ERTSControl::NeedMissionFull, Request);
		bRepair = true;
	}
	if (Status == ECoopRead::Applied)
	{
		bRepair = false;
	}
	return Status != ECoopRead::Invalid && (not Start.bHost || Status != ECoopRead::NeedFull);
}

bool FCoopMatchContext::Apply(const FRTSNetWorldRecord& Record)
{
	RTS_COOP_COST(Replication);
	if (Start.bHost || not View.Get() || Start.M_Header.Generation != Missions.LinkGeneration)
	{
		return false;
	}
	if (Record.Kind == ERTSNetWorldRecordKind::CoopSupplyBay)
	{
		FRTSStartWire Body;
		Body.Data = Record.Body;
		FCoopBayLook Row;
		if (not Berlin || not CoopPlayerWire::ReadBay(Body, Row))
		{
			return false;
		}
		PendingBay = Record.Body;
		return true;
	}
	return Read(Missions.Apply(*View.Get(), Record.Body));
}

bool FCoopMatchContext::ApplyBay()
{
	RTS_COOP_COST(Supply);
	auto* Stream = Start.Channel.Get();
	FRTSNetWorldRecord Record;
	Record.Body = PendingBay;
	if (not Stream || not Players.Restore(*Stream, Record))
	{
		return false;
	}
	FRTSStartWire Body;
	Body.Data = MoveTemp(PendingBay);
	return CoopPlayerWire::ReadBay(Body, Players.Previous);
}

const FCoopMissionJournal* FCoopMatchContext::Journal() const
{
#if RTS_WITH_MAP_TESTS
	if (Fixture)
	{
		return &Fixture->Journal;
	}
#endif
	const auto* Live = Manager.Get();
	return Live ? &Live->Host().Journal() : nullptr;
}

TArray<uint8> FCoopMatchContext::Snapshot()
{
	FCoopMissionCut Cut;
	auto* Stream = Start.Channel.Get();
	if (Start.bHost)
	{
		const auto* Source = Journal();
		if (not Source || not Cut.Capture(*Source) || not Stream)
		{
			return {};
		}
		if (Players.Bay)
		{
			Players.Previous = Players.Bay->Capture([Stream](ATankMaster* Truck)
			{
				return Stream->OrderAddress(*Truck).Key();
			});
		}
	}
	else
	{
		// Prove the reader that will drive the HUD, including the applied clock and row order.
		if (not View.Get() || not View->Reader().Full(Cut.Bodies))
		{
			return {};
		}
		const auto& Reader = View->Reader();
		Cut.Revision = Reader.Revision();
		Cut.RowCount = Reader.Rows().Num();
		Cut.Digest = FCoopMissionCodec::Digest(Reader.Rows());
		if (Berlin && (not Stream || not Players.Bay || not Players.Bay->Readback(Players.Previous, *Stream)))
		{
			return {};
		}
	}
	FRTSStartWire Wire;
	Wire.Put(Cut.Revision);
	Wire.Put(Cut.Digest);
	Wire.Put(Cut.RowCount);
	Wire.Put(Cut.Bodies.Num(), 1);
	for (const auto& Part : Cut.Bodies)
	{
		Wire.Put(Part.Num(), 2);
		Wire.Data.Append(Part);
	}
	Wire.Data.Append(CoopPlayerWire::Bay(Players.Previous).Data);
#if RTS_WITH_MAP_TESTS
	if (Fixture)
	{
		Fixture->LogCut(*this, Cut);
	}
#endif
	return MoveTemp(Wire.Data);
}

bool FCoopMatchContext::Restore(const TArray<uint8>& Bytes)
{
	RTS_COOP_COST(Replication);
	FRTSStartWire Wire;
	Wire.Data = Bytes;
	FCoopMissionCut Cut;
	Cut.Revision = Wire.Number();
	Cut.Digest = Wire.Number();
	Cut.RowCount = Wire.Number();
	const int32 Count = int32(Wire.Read(1));
	if (Count <= 0 || Count > CoopMissionWire::MaxParts || Start.bHost || not View.Get())
	{
		return false;
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const int32 Size = int32(Wire.Read(2));
		if (not Wire.bValid || Size <= 0 || Size > Bytes.Num() - Wire.Cursor
			|| not Cut.Append(TArray<uint8>(Bytes.GetData() + Wire.Cursor, Size)))
		{
			return false;
		}
		Wire.Cursor += Size;
	}
	FCoopBayLook Bay;
	PendingBay.Reset();
	PendingBay.Append(Bytes.GetData() + Wire.Cursor, Bytes.Num() - Wire.Cursor);
	if (not CoopPlayerWire::ReadBay(Wire, Bay) || not Cut.Apply(*View.Get(), Missions.LinkGeneration))
	{
#if RTS_WITH_MAP_TESTS
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE coop refused step=cut bay=%d"), int32(Wire.bValid));
#endif
		PendingBay.Reset();
		return false;
	}
	Players.Previous = Bay;
	LastSample = 0;
	Now = uint32(Start.Resume->Host.Fence.Cut.Simulation);
	Players.Clock.Generation = Start.M_Header.Generation;
	Players.Clock.Round = Start.M_Header.Round;
	Players.Clock.Now = Now;
	Players.Clock.bFrozen = true;
	if (Fixture)
	{
		PendingBay.Reset();
	}
	const bool bBay = PendingBay.IsEmpty() || ApplyBay();
	const bool bSampled = bBay && Sample();
#if RTS_WITH_MAP_TESTS
	if (not bSampled)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE coop refused step=%s bay=%d crane=%d finished=%d"),
			bBay ? TEXT("sample") : TEXT("bay"), int32(Players.Bay.IsValid()), int32(Players.Crane.IsValid()),
			int32(bFinished));
	}
#endif
	return bSampled;
}
