#include "CoopMissionJournal.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"

namespace CoopJournal
{
	constexpr uint32 StageCount = 16;

	uint64 Key(const ECoopRow Kind, const uint32 Id = 1)
	{
		return (uint64(Kind) << 32) | Id;
	}

	bool Consistent(const FCoopRows& State, const uint32 Revision)
	{
		const FCoopRow* Match = State.Find(Key(ECoopRow::Match));
		if (not Match)
		{
			return false;
		}
		uint32 Active = 0;
		for (uint32 Id = 1; Id <= StageCount; ++Id)
		{
			const FCoopRow* Stage = State.Find(Key(ECoopRow::Stage, Id));
			if (not Stage)
			{
				return false;
			}
			if (Stage->Fields[FCoopRow::State] == uint32(ECoopStageState::Active))
			{
				Active |= 1u << (Id - 1);
			}
		}
		int32 Films = 0;
		for (const auto& Entry : State)
		{
			Films += Entry.Value.Kind == ECoopRow::Film;
		}
		const auto& Fields = Match->Fields;
		const uint32 Reason = Fields[FCoopRow::Reason];
		const bool bLost = Fields[FCoopRow::HostHQ] == uint32(ECoopHome::Destroyed)
			&& Fields[FCoopRow::GuestHQ] == uint32(ECoopHome::Destroyed);
		if (bLost != (Reason == uint32(ECoopResult::BothDestroyed)) || (Reason && Active))
		{
			return false;
		}
		const uint32 Result = Reason == uint32(ECoopResult::BothDestroyed) ? 2 : uint32(Reason != 0);
		return Films <= 1 && Fields[FCoopRow::Active] == Active && Fields[FCoopRow::Result] == Result
			&& Fields[FCoopRow::FinalRevision] == (Reason ? Revision : 0);
	}

	void Sort(FCoopMissionCodec& Packet)
	{
		Packet.Rows.Sort([](const FCoopRow& First, const FCoopRow& Second)
		{
			return First.Key() < Second.Key();
		});
	}

	bool ValidOrder(const FCoopMissionCodec& Packet)
	{
		uint64 Last = 0;
		for (const FCoopRow& Row : Packet.Rows)
		{
			if (Row.Key() <= Last || (Packet.Kind == ECoopPacket::Cue) != (Row.Kind == ECoopRow::Cue)
				|| (Packet.Kind == ECoopPacket::Full && Row.Kind == ECoopRow::Remove))
			{
				return false;
			}
			Last = Row.Key();
		}
		return true;
	}
}

bool FCoopMissionJournal::Put(const FCoopRow& Row)
{
	if (not Row.Valid() || Row.Kind >= ECoopRow::Cue)
	{
		return false;
	}
	const uint64 Key = Row.Key();
	const FCoopRow* Existing = M_State.Find(Key);
	if (not Existing || not (*Existing == Row))
	{
		M_State.Add(Key, Row);
		M_Dirty.Add(Key);
	}
	return true;
}

void FCoopMissionJournal::Remove(const ECoopRow Kind, const uint32 Id)
{
	const uint64 Key = CoopJournal::Key(Kind, Id);
	if (Kind > ECoopRow::Stage && M_State.Remove(Key))
	{
		M_Dirty.Add(Key);
	}
}

void FCoopMissionJournal::Exit(const uint32 StageId)
{
	for (auto Iterator = M_State.CreateIterator(); Iterator; ++Iterator)
	{
		const FCoopRow& Row = Iterator.Value();
		if ((Row.Kind == ECoopRow::Timer || Row.Kind == ECoopRow::Marker || Row.Kind == ECoopRow::Objective)
			&& Row.Fields[0] == StageId)
		{
			M_Dirty.Add(Iterator.Key());
			Iterator.RemoveCurrent();
		}
	}
}

bool FCoopMissionJournal::Cue(FCoopRow Row)
{
	Row.Id = M_Sequence + 1;
	if (Row.Kind != ECoopRow::Cue || not Row.Valid() || M_Live.Num() >= CoopMissionWire::MaxCues)
	{
		return false;
	}
	++M_Sequence;
	M_Live.Add(MoveTemp(Row));
	return true;
}

bool FCoopMissionJournal::Flush(const uint32 Stamp, CoopMissionWire::FParts& Out)
{
	RTS_COOP_COST(Replication);
	const uint64 MatchKey = CoopJournal::Key(ECoopRow::Match);
	FCoopRow* Match = M_State.Find(MatchKey);
	if (not Match || Stamp < M_Stamp)
	{
		return false;
	}
	if (Match->Fields[FCoopRow::Watermark] != M_Sequence)
	{
		Match->Fields[FCoopRow::Watermark] = M_Sequence;
		M_Dirty.Add(MatchKey);
	}
	if (M_Dirty.IsEmpty())
	{
		return true;
	}
	const uint32 Next = M_Revision + 1;
	FCoopMissionCodec Packet{M_Revision ? ECoopPacket::Delta : ECoopPacket::Full, Next, M_Revision, Next, Stamp, {}};
	for (const uint64 Key : M_Dirty)
	{
		if (const FCoopRow* Row = M_State.Find(Key))
		{
			Packet.Rows.Add(*Row);
		}
		else if (M_Revision)
		{
			Packet.Rows.Add(FCoopRow{ECoopRow::Remove, uint32(Key), {uint32(Key >> 32)}});
		}
	}
	CoopJournal::Sort(Packet);
	CoopMissionWire::FParts Batch;
	if (not CoopJournal::Consistent(M_State, Next) || not Packet.Encode(Batch))
	{
		return false;
	}
	if (not M_Live.IsEmpty())
	{
		const FCoopMissionCodec Live{ECoopPacket::Cue, Next, Next, M_Live[0].Id, Stamp, M_Live};
		if (not Live.Encode(Batch))
		{
			return false;
		}
	}
	M_Revision = Next;
	M_Stamp = Stamp;
#if RTS_WITH_MAP_TESTS
	// Test-only: the Berlin play comparison accepts a guest one revision apart only at a revision the host committed.
	static const bool bTraceRevisions = FParse::Param(FCommandLine::Get(), TEXT("CoopBerlinPlay"));
	if (bTraceRevisions)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_REVISION revision=%u digest=%u rows=%d"),
			M_Revision, FCoopMissionCodec::Digest(M_State), M_State.Num());
	}
#endif
	M_Live.Reset();
	M_Dirty.Reset();
	Out.Append(MoveTemp(Batch));
	return true;
}

bool FCoopMissionJournal::Full(CoopMissionWire::FParts& Out) const
{
	RTS_COOP_COST(Replication);
	FCoopMissionCodec Packet{ECoopPacket::Full, M_Revision, 0, M_Revision, M_Stamp, {}};
	M_State.GenerateValueArray(Packet.Rows);
	CoopJournal::Sort(Packet);
	return M_Dirty.IsEmpty() && M_Live.IsEmpty() && Packet.Encode(Out);
}

uint32 FCoopMissionJournal::Revision() const
{
	return M_Revision;
}

const FCoopRows& FCoopMissionJournal::Rows() const
{
	return M_State;
}

ECoopRead FCoopMissionReader::Gap()
{
	M_Parts.Reset();
	M_Bytes = 0;
	M_Pending.Rows.Reset();
	if (bM_Repair || bM_Failed)
	{
		bM_Failed = true;
		return ECoopRead::Invalid;
	}
	bM_Repair = true;
	return ECoopRead::NeedFull;
}

ECoopRead FCoopMissionReader::Reject()
{
	return Gap();
}

ECoopRead FCoopMissionReader::CueCapacity(const int32 Incoming) const
{
	const int32 Live = M_Pending.Rows.Num() + Incoming;
	if (Live > CoopMissionWire::MaxCues)
	{
		return ECoopRead::Invalid;
	}
	return M_Queue.Num() + Live > CoopMissionWire::MaxCues ? ECoopRead::Busy : ECoopRead::Waiting;
}

ECoopRead FCoopMissionReader::Receive(const TArray<uint8>& Body)
{
	RTS_COOP_COST(Replication);
	FCoopMissionCodec Incoming;
	uint8 Index = 0;
	uint8 Count = 0;
	if (bM_Failed || not FCoopMissionCodec::Decode(Body, Incoming, Index, Count))
	{
		return Reject();
	}
	if (Incoming.Kind == ECoopPacket::Delta && (bM_Repair || Incoming.Revision <= M_Revision))
	{
		return ECoopRead::Waiting;
	}
	if (Incoming.Kind == ECoopPacket::Full && Incoming.Revision < M_Revision)
	{
		return bM_Repair ? Reject() : ECoopRead::Waiting;
	}
	if (M_Parts.IsEmpty())
	{
		M_Parts.SetNum(Count);
		M_Pending = Incoming;
		M_Pending.Rows.Reset();
	}
	if (M_Pending.Kind != Incoming.Kind || M_Pending.Transaction != Incoming.Transaction
		|| M_Pending.Revision != Incoming.Revision || M_Pending.Stamp != Incoming.Stamp || M_Parts.Num() != Count)
	{
		return Reject();
	}
	if (not M_Parts[Index].IsEmpty())
	{
		return M_Parts[Index] == Body ? ECoopRead::Waiting : Reject();
	}
	if (Index && M_Parts[Index - 1].IsEmpty())
	{
		return Reject();
	}
	if (Incoming.Kind == ECoopPacket::Cue)
	{
		const ECoopRead Capacity = CueCapacity(Incoming.Rows.Num());
		if (Capacity != ECoopRead::Waiting)
		{
			return Capacity == ECoopRead::Busy ? Capacity : Reject();
		}
	}
	M_Bytes += Body.Num() - 8;
	if (M_Bytes > CoopMissionWire::MaxAssembly)
	{
		return Reject();
	}
	M_Parts[Index] = Body;
	M_Pending.Rows.Append(MoveTemp(Incoming.Rows));
	if (Index + 1 < Count)
	{
		return ECoopRead::Waiting;
	}
	M_Bytes = 0;
	M_Parts.Reset();
	return Commit();
}

ECoopRead FCoopMissionReader::Commit()
{
	using namespace CoopJournal;
	if (not ValidOrder(M_Pending))
	{
		return Reject();
	}
	if (M_Pending.Kind == ECoopPacket::Cue)
	{
		if (M_Pending.Rows[0].Id != M_Pending.Transaction || M_Pending.Rows.Last().Id - M_Pending.Transaction + 1 != uint32(M_Pending.Rows.Num()))
		{
			return Reject();
		}
		for (const FCoopRow& Row : M_Pending.Rows)
		{
			if (Row.Id <= M_Sequence)
			{
				continue;
			}
			M_Sequence = Row.Id;
			M_Queue.Emplace(M_Pending.Revision, Row);
		}
		return ECoopRead::Applied;
	}
	const bool bFull = M_Pending.Kind == ECoopPacket::Full;
	if ((not bFull && M_Pending.Base != M_Revision) || M_Pending.Stamp < M_Stamp)
	{
		return Reject();
	}
	FCoopRows Candidate;
	if (not bFull)
	{
		Candidate = M_State;
	}
	for (const FCoopRow& Row : M_Pending.Rows)
	{
		if (Row.Kind == ECoopRow::Remove)
		{
			Candidate.Remove(Row.Key());
			continue;
		}
		Candidate.Add(Row.Key(), Row);
	}
	if (not Consistent(Candidate, M_Pending.Revision)
		|| (M_Revision == M_Pending.Revision && not Candidate.OrderIndependentCompareEqual(M_State)))
	{
		return Reject();
	}
	M_State = MoveTemp(Candidate);
	M_Revision = M_Pending.Revision;
	M_Stamp = M_Pending.Stamp;
	bM_Repair = false;
	return ECoopRead::Applied;
}

bool FCoopMissionReader::Full(CoopMissionWire::FParts& Out) const
{
	RTS_COOP_COST(Replication);
	if (Fenced() || not M_Parts.IsEmpty())
	{
		return false;
	}
	FCoopMissionCodec Packet{ECoopPacket::Full, M_Revision, 0, M_Revision, M_Stamp, {}};
	M_State.GenerateValueArray(Packet.Rows);
	CoopJournal::Sort(Packet);
	return Packet.Encode(Out);
}

bool FCoopMissionReader::SeedSnapshot()
{
	if (Fenced() || not M_Parts.IsEmpty())
	{
		return false;
	}
	M_Sequence = M_State.FindChecked(CoopJournal::Key(ECoopRow::Match)).Fields[FCoopRow::Watermark];
	M_Queue.Reset();
	return true;
}

bool FCoopMissionReader::Fenced() const
{
	return bM_Failed || bM_Repair || not M_Revision;
}

uint32 FCoopMissionReader::Revision() const
{
	return M_Revision;
}

const FCoopRows& FCoopMissionReader::Rows() const
{
	return M_State;
}

TArray<FCoopRow> FCoopMissionReader::TakeLive(const uint32 Now)
{
	TArray<FCoopRow> Result;
	if (Fenced())
	{
		return Result;
	}
	int32 Consumed = 0;
	for (const auto& Entry : M_Queue)
	{
		if (Entry.Key > M_Revision || Entry.Value.Fields[FCoopRow::At] > Now)
		{
			break;
		}
		if (Entry.Value.Fields[FCoopRow::Expires] > Now)
		{
			Result.Add(Entry.Value);
		}
		++Consumed;
	}
	M_Queue.RemoveAt(0, Consumed, EAllowShrinking::No);
	return Result;
}
