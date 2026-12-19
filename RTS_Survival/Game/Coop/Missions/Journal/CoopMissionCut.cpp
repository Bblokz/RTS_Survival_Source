#include "CoopMissionCut.h"
#include "../View/CoopMissionView.h"

bool FCoopMissionCut::Capture(const FCoopMissionJournal& Journal)
{
	Bodies.Reset();
	Revision = Journal.Revision();
	RowCount = Journal.Rows().Num();
	Digest = FCoopMissionCodec::Digest(Journal.Rows());
	return Journal.Full(Bodies);
}

bool FCoopMissionCut::Append(const TArray<uint8>& Body)
{
	FCoopMissionCodec Packet;
	uint8 Index = 0;
	uint8 Count = 0;
	if (not FCoopMissionCodec::Decode(Body, Packet, Index, Count) || Packet.Kind != ECoopPacket::Full
		|| Packet.Revision != Revision || Index != Bodies.Num())
	{
		return false;
	}
	Bodies.Add(Body);
	return true;
}

bool FCoopMissionCut::Apply(UCoopMissionView& View, const uint64 Generation) const
{
	uint32 Total = 0;
	for (const TArray<uint8>& Body : Bodies)
	{
		FCoopMissionCodec Packet;
		uint8 Index = 0;
		uint8 Count = 0;
		if (not FCoopMissionCodec::Decode(Body, Packet, Index, Count) || Packet.Revision != Revision)
		{
			return false;
		}
		Total += Packet.Rows.Num();
	}
	return Total == RowCount && View.Restore(Generation, Bodies, Digest);
}
