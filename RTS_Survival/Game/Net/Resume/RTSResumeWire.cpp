#include "RTSResumeWire.h"

namespace RTSResumeHashes
{
	static bool Valid(const FString& Digest)
	{
		if (Digest.Len() != RTSResumeWire::HashChars)
		{
			return false;
		}
		for (const TCHAR Character : Digest)
		{
			if (not FChar::IsHexDigit(Character) || FChar::IsLower(Character))
			{
				return false;
			}
		}
		return true;
	}
}

FRTSStartWire FRTSSnapshotManifest::Encode() const
{
	FRTSStartWire Body;
	Body.Put(Id);
	Body.Put(Round);
	Body.Put(Epoch);
	Cut.Write(Body);
	Body.PutText(Setup);
	for (const auto& Section : Sections)
	{
		Body.Put(Section.Rows);
		Body.Put(Section.Bytes);
		Body.PutText(Section.Digest);
	}
	return Body;
}

bool FRTSSnapshotManifest::Decode(FRTSStartWire& Body)
{
	using namespace RTSResumeWire;
	Id = Body.Number();
	Round = Body.Number();
	Epoch = Body.Number();
	Cut.Read(Body);
	Setup = Body.Text();
	uint32 Remaining = MaxBytes;
	for (auto& Section : Sections)
	{
		Section.Rows = Body.Number();
		Section.Bytes = Body.Number();
		Section.Digest = Body.Text();
		if (Section.Bytes > Remaining || Section.Rows > Section.Bytes / RowHeader
			|| (Section.Rows == 0) != (Section.Bytes == 0) || not RTSResumeHashes::Valid(Section.Digest))
		{
			return false;
		}
		Remaining -= Section.Bytes;
	}
	return Body.Complete() && Id && Round && Epoch && Epoch <= MAX_uint8 && RTSResumeHashes::Valid(Setup)
		&& Sections[0].Rows && Sections[uint8(ERTSSnapshotSection::Private)].Rows;
}

FRTSStartWire FRTSSnapshotManifest::Proof() const
{
	FRTSStartWire Body;
	Body.Put(Id);
	Body.Put(Cut.Tick);
	Body.Put(Epoch);
	Body.PutText(Encode().Digest());
	return Body;
}

FRTSStartWire FRTSSectionCursor::Prefix() const
{
	FRTSStartWire Body;
	Body.Put(Manifest.Id);
	Body.Put(Section, 1);
	Body.Put(Pass, 1);
	return Body;
}

bool FRTSSectionCursor::AcceptPrefix(FRTSStartWire& Body) const
{
	return Body.Number() == Manifest.Id && Body.Read(1) == Section && Body.Read(1) == Pass && Body.bValid;
}

void FRTSSectionCursor::Advance()
{
	++Section;
	Next = 0;
	Pass = 0;
}
