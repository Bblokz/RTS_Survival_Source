#include "CoopMissionView.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
#include "../Host/CoopMissionContracts.h"
#include "Sound/SoundBase.h"

namespace CoopPicture
{
	bool Visible(const FCoopRow& Row, const uint32 Now, FCoopCanShow CanShow)
	{
		using R = FCoopRow;
		const TArray<uint32>& Fields = Row.Fields;
		if (Row.Kind == ECoopRow::Loop)
		{
			return Fields[R::At] <= Now && Now < Fields[R::Expires];
		}
		if (Row.Kind != ECoopRow::Marker)
		{
			return true;
		}
		if (Fields[R::Expiry] && Now >= Fields[R::Expiry])
		{
			return false;
		}
		const uint64 Address = Fields[R::AddressLow] | (uint64(Fields[R::AddressHigh]) << 32);
		return not Fields[R::Policy] || CanShow(Address, Fields[R::Incarnation], Fields[R::Policy]);
	}
}

bool UCoopCueCatalogue::Validate() const
{
	for (int32 Key = 1; Key <= int32(EBerlinCue::Supply); ++Key)
	{
		if (not Entries.Contains(Key))
		{
			return false;
		}
	}
	return true;
}

void UCoopMissionView::Bind(const uint64 Generation)
{
	if (M_Generation != Generation)
	{
		M_Generation = Generation;
		M_Reader = FCoopMissionReader();
	}
}

ECoopRead UCoopMissionView::Receive(const uint64 Generation, const TArray<uint8>& Body)
{
	RTS_COOP_COST(Replication);
	return Generation && Generation == M_Generation ? M_Reader.Receive(Body) : ECoopRead::Invalid;
}

ECoopRead UCoopMissionView::Gap()
{
	return M_Reader.Gap();
}

bool UCoopMissionView::Restore(const uint64 Generation, const CoopMissionWire::FParts& Parts, const uint32 ExpectedDigest)
{
	if (not Generation || Generation != M_Generation || Parts.IsEmpty() || Parts.Num() > CoopMissionWire::MaxParts)
	{
		return false;
	}
	FCoopMissionReader Candidate;
	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		FCoopMissionCodec Packet;
		uint8 Part = 0;
		uint8 Count = 0;
		if (not FCoopMissionCodec::Decode(Parts[Index], Packet, Part, Count) || Packet.Kind != ECoopPacket::Full
			|| Part != Index || Count != Parts.Num()
			|| Candidate.Receive(Parts[Index]) != (Index + 1 == Parts.Num() ? ECoopRead::Applied : ECoopRead::Waiting))
		{
			return false;
		}
	}
	if (not Candidate.SeedSnapshot() || FCoopMissionCodec::Digest(Candidate.Rows()) != ExpectedDigest)
	{
		return false;
	}
	M_Generation = Generation;
	M_Reader = MoveTemp(Candidate);
	return true;
}

bool UCoopMissionView::Sample(const uint32 Now, FCoopCanShow CanShow, FCoopMissionPicture& Out)
{
	RTS_COOP_COST(Replication);
	Out.Persistent.Reset();
	Out.Live.Reset();
	Out.Revision = 0;
	if (M_Reader.Fenced())
	{
		return false;
	}
	Out.Stamp = Now;
	Out.Revision = M_Reader.Revision();
	M_Reader.Rows().GenerateValueArray(Out.Persistent);
	Out.Persistent.RemoveAll([Now, &CanShow](const FCoopRow& Row)
	{
		return not CoopPicture::Visible(Row, Now, CanShow);
	});
	Out.Persistent.Sort([](const FCoopRow& First, const FCoopRow& Second)
	{
		return First.Key() < Second.Key();
	});
	Out.Live = M_Reader.TakeLive(Now);
	return true;
}

const FCoopMissionReader& UCoopMissionView::Reader() const
{
	return M_Reader;
}
