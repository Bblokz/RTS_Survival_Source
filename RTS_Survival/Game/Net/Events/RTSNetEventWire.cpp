// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Units/Squads/Net/RTSNetSoldierState.h"

namespace RTSNetEventWirePrivate
{
	constexpr uint8 SoldierFlag = 0x80;
	constexpr uint8 Escape = 255;
	constexpr uint32 StepMs = 2;
	constexpr int32 PointBytes = 7;

	const FRTSWirePositionGrid& Grid()
	{
		static const FRTSWirePositionGrid Default = []
		{
			FRTSWirePositionGrid Result;
			FRTSNetWireSetup().MakeGrid(Result);
			return Result;
		}();
		return Default;
	}
}

FRTSNetEventBytes::FRTSNetEventBytes(FRTSNetEvent& Event) : M_Output(&Event)
{
	Event.Size = 0;
}

FRTSNetEventBytes::FRTSNetEventBytes(const uint8* Data, const int32 Length)
	: M_Data(Data), M_Length(Length), bM_Ok(Data != nullptr && Length >= 0)
{
}

bool FRTSNetEventBytes::Put(uint64 Value, const int32 Width)
{
	if (not bM_Ok || M_Output == nullptr || Width < 1 || Width > 8 || Width > FRTSNetEvent::Capacity - M_Used)
	{
		bM_Ok = false;
		return false;
	}
	for (int32 Index = 0; Index < Width; ++Index)
	{
		M_Output->Body[M_Used++] = uint8(Value);
		Value >>= 8;
	}
	M_Output->Size = uint8(M_Used);
	bM_Ok = Value == 0;
	return bM_Ok;
}

bool FRTSNetEventBytes::Address(const FRTSNetAddress Value)
{
	uint8 Bytes[FRTSNetUnitIdWire::MaxBytes];
	const int32 Count = FRTSNetUnitIdWire::Write(FRTSNetUnitId{Value.Key()}, Bytes);
	bM_Ok &= Value.IsWellFormed();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Put(Bytes[Index]);
	}
	return bM_Ok;
}

bool FRTSNetEventBytes::Point(const FVector& Position)
{
	FRTSPackedPosition Packed;
	bM_Ok &= RTSNetEventWirePrivate::Grid().Pack(Position, Packed);
	return Put(Packed.X | (uint64(Packed.Y) << 20) | (uint64(Packed.Z) << 40), RTSNetEventWirePrivate::PointBytes);
}

bool FRTSNetEventBytes::Skip(const int32 Width)
{
	bM_Ok &= M_Data != nullptr && Width >= 0 && Width <= M_Length - M_Used;
	M_Used += bM_Ok ? Width : 0;
	return bM_Ok;
}

uint64 FRTSNetEventBytes::Take(const int32 Width)
{
	bM_Ok &= Width <= 8 && Width > 0;
	if (not Skip(Width))
	{
		return 0;
	}
	uint64 Value = 0;
	for (int32 Index = 0; Index < Width; ++Index)
	{
		Value |= uint64(M_Data[M_Used - Width + Index]) << (8 * Index);
	}
	return Value;
}

bool FRTSNetEventBytes::ReadAddress(FRTSNetAddress& Out)
{
	FRTSNetUnitId Packed;
	int32 Count = 0;
	if (not bM_Ok || M_Data == nullptr
		|| not FRTSNetUnitIdWire::TryRead(M_Data + M_Used, M_Length - M_Used, Packed, Count))
	{
		bM_Ok = false;
		return false;
	}
	Out.Id = Packed.Value >> 2;
	Out.Kind = ERTSNetAddressKind(Packed.Value & 3);
	M_Used += Count;
	bM_Ok = Out.IsWellFormed() && FRTSNetUnitIdWire::GetNumBytes(Packed) == Count;
	return bM_Ok;
}

FVector FRTSNetEventBytes::ReadPoint()
{
	const uint64 Value = Take(RTSNetEventWirePrivate::PointBytes);
	return RTSNetEventWirePrivate::Grid().Unpack(FRTSPackedPosition{
		uint32(Value & 0xfffff), uint32((Value >> 20) & 0xfffff), uint32(Value >> 40)});
}

int32 FRTSNetEventBytes::Used() const
{
	return M_Used;
}

bool FRTSNetEventBytes::Good() const
{
	return bM_Ok;
}

namespace RTSNetEventWirePrivate
{
	bool Soldier(FRTSNetEventBytes& Reader)
	{
		const uint8 Flags = uint8(Reader.Take());
		Reader.Skip(((Flags >> 2) & 1) + ((Flags >> 3) & 1));
		// The state itself says which activities carry an extra byte, so a new one cannot be forgotten here.
		FRTSNetSoldierState State;
		State.Activity = ERTSNetInfantryActivity((Flags & FRTSNetSoldierState::Extended) ? Reader.Take() >> 4 : 0);
		return State.Activity <= ERTSNetInfantryActivity::OnGun && Reader.Skip(State.HasExtra() ? 1 : 0);
	}

	bool Mount(FRTSNetEventBytes& Reader)
	{
		const uint8 Flags = uint8(Reader.Take());
		const int32 Goal = (Flags >> 3) & 3;
		FRTSNetAddress Target;
		if (Goal == 1 && (not Reader.ReadAddress(Target) || Target.Id == 0))
		{
			return false;
		}
		return Reader.Skip((Goal == 2 ? PointBytes : 0) + (Flags >> 7));
	}

	bool LookField(FRTSNetEventBytes& Reader, const int32 Bit)
	{
		FRTSNetAddress Carrier;
		switch (ERTSNetLookField(Bit))
		{
		case ERTSNetLookField::Health:
		case ERTSNetLookField::MaxHealth:
			return Reader.Skip(int32(Reader.Take(2) >> 15));
		case ERTSNetLookField::Modules:
		case ERTSNetLookField::Fittings:
		case ERTSNetLookField::Racks:
		case ERTSNetLookField::Stock:
			return Reader.Skip(int32(Reader.Take()));
		case ERTSNetLookField::Mode:
			return Reader.Skip(int32(Reader.Take() >> 7));
		case ERTSNetLookField::Carrier:
			return Reader.ReadAddress(Carrier);
		case ERTSNetLookField::Timer:
			return Reader.Skip(5);
		case ERTSNetLookField::Magazine:
			return Reader.Skip(2);
		default:
			return Reader.Skip(1);
		}
	}

	bool Look(FRTSNetEventBytes& Reader, const uint8* Data, FRTSNetEvent Event, TArray<FRTSNetEvent>* Out)
	{
		// Seven fields fit the first byte. Its last bit announces a second byte with the others.
		constexpr int32 FirstByteFields = 7;
		constexpr int32 ExtensionEnd = 1 << (int32(ERTSNetLookField::Count) - FirstByteFields);
		const int32 Mask = int32(Reader.Take());
		const int32 Extension = (Mask & 128) ? int32(Reader.Take()) : 0;
		if (Mask == 0 || Extension >= ExtensionEnd || ((Mask & 128) && Extension == 0))
		{
			return false;
		}
		const int32 Fields = (Mask & 127) | (Extension << FirstByteFields);
		for (int32 Bit = 0; Bit < int32(ERTSNetLookField::Count); ++Bit)
		{
			if ((Fields & (1 << Bit)) == 0)
			{
				continue;
			}
			const int32 Start = Reader.Used();
			if (not LookField(Reader, Bit) || Reader.Used() > FRTSNetEvent::Capacity)
			{
				return false;
			}
			if (Out == nullptr)
			{
				continue;
			}
			const int32 Prefix = Bit < FirstByteFields ? 1 : 2;
			Event.Body[0] = uint8(1 << FMath::Min(Bit, FirstByteFields));
			Event.Body[1] = uint8(1 << FMath::Max(Bit - FirstByteFields, 0));
			Event.Size = uint8(Prefix + Reader.Used() - Start);
			FMemory::Memcpy(Event.Body + Prefix, Data + Start, Reader.Used() - Start);
			Out->Add(Event);
		}
		return Reader.Good();
	}

	bool BreakDelta(FRTSNetEventBytes& Reader)
	{
		const auto Facet = ERTSNetFacet(Reader.Take());
		Reader.Skip(2);
		switch (Facet)
		{
		case ERTSNetFacet::Holes:
		case ERTSNetFacet::MoreHoles:
			return Reader.Skip(7);
		case ERTSNetFacet::ChunkMask:
			return Reader.Skip(int32(Reader.Take()));
		case ERTSNetFacet::Breaches:
			return Reader.Skip(18);
		case ERTSNetFacet::Slots:
			return Reader.Skip(11);
		case ERTSNetFacet::Instances:
			return Reader.Skip(4);
		case ERTSNetFacet::Segments:
			return Reader.Skip(3);
		case ERTSNetFacet::Stage:
			return Reader.Skip(1);
		case ERTSNetFacet::IceHoles:
			return Reader.Skip(5);
		default:
			return false;
		}
	}

	bool Death(FRTSNetEventBytes& Reader, const ERTSNetAddressKind Kind)
	{
		const uint8 Flags = uint8(Reader.Take());
		switch (Kind)
		{
		case ERTSNetAddressKind::Pawn:
			return Reader.Skip((Flags & 128) ? 8 : 3);
		case ERTSNetAddressKind::Soldier:
		case ERTSNetAddressKind::Runtime:
			return Reader.Skip(3);
		default:
			return Reader.Skip(5);
		}
	}

	bool ShellBody(FRTSNetEventBytes& Reader, ERTSNetEventType Type);

	bool CueBody(FRTSNetEventBytes& Reader)
	{
		const auto Kind = ERTSNetCue(Reader.Take());
		const uint8 Flags = uint8(Reader.Take());
		return Kind != ERTSNetCue::None && Kind < ERTSNetCue::Count && Flags < RTSNetCueWire::FlagsEnd
			&& Reader.Skip(1 + ((Flags & RTSNetCueWire::HasAmount) ? RTSNetCueWire::AmountBytes : 0)
				+ ((Flags & RTSNetCueWire::HasPoint) ? PointBytes : 0) + ((Flags & RTSNetCueWire::HasEnd) ? PointBytes : 0));
	}

	bool ReadBurstBody(FRTSNetEventBytes& Reader, const ERTSNetAddressKind Kind)
	{
		const uint8 Packed = uint8(Reader.Take());
		if (RTSNetBurst::HasOrigin(Kind, Packed))
		{
			Reader.Skip(RTSNetBurst::OriginBytes);
		}
		if (Packed & RTSNetBurst::HasRevision)
		{
			Reader.Skip(sizeof(uint16));
		}
		const uint8 Rounds = uint8(Reader.Take());
		return ((Packed & RTSNetBurst::Stop) ? Rounds == 0 : Rounds > 0) && Reader.Skip(Rounds > 1 ? 5 : 4);
	}

	bool Body(FRTSNetEventBytes& Reader, const FRTSNetEvent& Event)
	{
		FRTSNetAddress Squad;
		uint8 Flags = 0;
		switch (Event.Type)
		{
		case ERTSNetEventType::TraceBurst:
			return ReadBurstBody(Reader, Event.Address.Kind);
		case ERTSNetEventType::Death:
			return Death(Reader, Event.Address.Kind);
		case ERTSNetEventType::Break:
			return BreakDelta(Reader);
		case ERTSNetEventType::ShellLaunch:
		case ERTSNetEventType::ShellImpact:
			return ShellBody(Reader, Event.Type);
		case ERTSNetEventType::AbilityCast:
			Flags = uint8(Reader.Take());
			return Flags < 8 && Reader.Skip(10 + ((Flags & 1) ? PointBytes : 0) + ((Flags >> 1) & 1));
		case ERTSNetEventType::OneShot:
		{
			const auto Kind = ERTSNetOneShot(Reader.Take());
			return Kind <= ERTSNetOneShot::EngineStart && Reader.Skip(Kind == ERTSNetOneShot::Drop ? 15 : 8);
		}
		case ERTSNetEventType::PlayerNotice:
			return Reader.Take() <= uint8(ERTSNetNoticeKind::BridgeRefusal) && Reader.Skip(1);
		case ERTSNetEventType::CrewEscape:
			return Reader.ReadAddress(Squad) && Squad.Id != 0 && Reader.Skip(3);
		case ERTSNetEventType::GrenadeThrow:
		case ERTSNetEventType::StrafeVolley:
			return Reader.Skip(12);
		case ERTSNetEventType::GrenadeExplode:
			return Reader.Skip(9);
		case ERTSNetEventType::BehaviourFeedback:
			// Class path identity and optional component template identity.
			return Reader.Take(sizeof(uint64)) != 0 && Reader.Skip(sizeof(uint64));
		case ERTSNetEventType::Knockdown:
			return Reader.Skip(1);
		case ERTSNetEventType::UnitCue:
		case ERTSNetEventType::SoftCue:
			return CueBody(Reader);
		case ERTSNetEventType::SoldierState:
			return Event.Address.Kind == ERTSNetAddressKind::Soldier && Soldier(Reader);
		case ERTSNetEventType::MountAim:
			return Mount(Reader);
		case ERTSNetEventType::ProbeA:
		case ERTSNetEventType::ProbeTimed:
		case ERTSNetEventType::ProbeU:
			return Reader.Skip(4);
		default:
			return false;
		}
	}

	bool ReadBody(FRTSNetEvent& Event, const uint8* Data, const int32 Num, TArray<FRTSNetEvent>* Out)
	{
		FRTSNetEventBytes Reader(Data, FMath::Min(Num, FRTSNetEvent::Capacity));
		if (Event.Type == ERTSNetEventType::Look)
		{
			if (not Look(Reader, Data, Event, Out))
			{
				return false;
			}
		}
		else if (not Body(Reader, Event) || not Reader.Good())
		{
			return false;
		}
		Event.Size = uint8(Reader.Used());
		if (Out != nullptr && Event.Type != ERTSNetEventType::Look)
		{
			FMemory::Memcpy(Event.Body, Data, Event.Size);
			Out->Add(Event);
		}
		return true;
	}

	bool NeedsGeneration(const FRTSNetEvent& Event)
	{
		if (not Event.IsAssured())
		{
			return false;
		}
		if (Event.Address.Kind == ERTSNetAddressKind::Soldier)
		{
			return true;
		}
		// The first two bits of the target varint also identify a soldier without resolving the target.
		constexpr int32 ImpactTargetOffset = 13;
		constexpr int32 HomingTargetOffset = 17;
		constexpr uint8 KindMask = 3;
		if (Event.Type == ERTSNetEventType::ShellImpact && (Event.Body[ImpactTargetOffset - 1] & 128))
		{
			return (Event.Body[ImpactTargetOffset] & KindMask) == uint8(ERTSNetAddressKind::Soldier);
		}
		return Event.Type == ERTSNetEventType::ShellLaunch && (Event.Body[3] & 15) == uint8(ERTSNetShellKind::Homing)
			&& (Event.Body[HomingTargetOffset] & KindMask) == uint8(ERTSNetAddressKind::Soldier);
	}

	bool NeedsAddress(const ERTSNetEventType Type)
	{
		return Type != ERTSNetEventType::AbilityCast && Type != ERTSNetEventType::GrenadeExplode
			&& Type != ERTSNetEventType::ShellImpact;
	}

	bool AddressAllowed(const FRTSNetEvent& Event)
	{
		return Event.Address.IsWellFormed() && (not NeedsAddress(Event.Type) ? Event.Address.Id == 0
			: Event.Address.Id != 0 || Event.Type == ERTSNetEventType::PlayerNotice
			|| Event.Type == ERTSNetEventType::OneShot || Event.Type == ERTSNetEventType::ShellLaunch
			|| Event.Type == ERTSNetEventType::UnitCue || Event.Type == ERTSNetEventType::SoftCue);
	}
}

bool FRTSNetEventWire::Valid(const FRTSNetEvent& Event)
{
	FRTSNetEvent Copy = Event;
	return Event.Size <= Event.Capacity && RTSNetEventWirePrivate::AddressAllowed(Event)
		&& RTSNetEventWirePrivate::ReadBody(Copy, Event.Body, Event.Size, nullptr) && Copy.Size == Event.Size;
}

bool FRTSNetEventWire::HasGeneration(const ERTSNetBatchEntryKind Kind)
{
	return Kind == ERTSNetBatchEntryKind::Events || Kind == ERTSNetBatchEntryKind::SoldierState
		|| Kind == ERTSNetBatchEntryKind::Look;
}

int32 FRTSNetEventWire::Write(const FRTSNetEvent& Event, const uint32 StampMs, uint8* Out)
{
	return Out && Valid(Event) ? WriteValidated(Event, StampMs, Out) : 0;
}

int32 FRTSNetEventWire::WriteValidated(const FRTSNetEvent& Event, const uint32 StampMs, uint8* Out)
{
	using namespace RTSNetEventWirePrivate;
	int32 Count = 0;
	if (Event.BatchKind() == ERTSNetBatchEntryKind::Events)
	{
		const bool bSoldier = NeedsGeneration(Event);
		Out[Count++] = uint8(Event.Type) | (bSoldier ? SoldierFlag : 0);
		if (Event.IsAssured())
		{
			Out[Count++] = uint8(Event.Sequence);
			Out[Count++] = uint8(Event.Sequence >> 8);
		}
		if (bSoldier)
		{
			Out[Count++] = Event.Generation;
		}
		const uint32 Age = FMath::Min<uint32>(StampMs - Event.StampMs, MAX_uint16);
		Out[Count++] = uint8(FMath::Min<uint32>(Age / StepMs, Escape));
		if (Age >= Escape * StepMs)
		{
			Out[Count++] = uint8(Age);
			Out[Count++] = uint8(Age >> 8);
		}
	}
	const int32 ShotBytes = Event.Type == ERTSNetEventType::ShellLaunch ? 2 : 0;
	FMemory::Memcpy(Out + Count, Event.Body, ShotBytes);
	Count += ShotBytes;
	if (NeedsAddress(Event.Type))
	{
		Count += FRTSNetUnitIdWire::Write(FRTSNetUnitId{Event.Address.Key()}, Out + Count);
	}
	FMemory::Memcpy(Out + Count, Event.Body + ShotBytes, Event.Size - ShotBytes);
	return Count + Event.Size - ShotBytes;
}

namespace RTSNetEventWirePrivate
{
	bool TakeBody(FRTSNetEventBytes& Reader, FRTSNetEvent& Event, const TConstArrayView<uint8> Bytes,
	              TArray<FRTSNetEvent>& Out)
	{
		const auto Tail = Bytes.RightChop(Reader.Used());
		if (Event.Type != ERTSNetEventType::ShellLaunch)
		{
			return ReadBody(Event, Tail.GetData(), Tail.Num(), &Out) && Reader.Skip(Event.Size);
		}
		// The launch address follows the shot id. Reunite the id with the body for the package player.
		const int32 Length = FMath::Min(Tail.Num(), Event.Capacity - 2);
		FMemory::Memcpy(Event.Body + 2, Tail.GetData(), Length);
		if (not ReadBody(Event, Event.Body, Length + 2, nullptr) || not Reader.Skip(Event.Size - 2))
		{
			return false;
		}
		Out.Add(Event);
		return true;
	}

	ERTSNetEventRead Prefix(FRTSNetEventBytes& Reader, FRTSNetEvent& Event, bool& bHasGeneration)
	{
		const uint8 Tag = uint8(Reader.Take());
		Event.Type = ERTSNetEventType(Tag & ~SoldierFlag);
		if (not Reader.Good())
		{
			return ERTSNetEventRead::Malformed;
		}
		// The three states travel in batches of their own kind, never among the events.
		const bool bStateType = Event.Type >= ERTSNetEventType::SoldierState && Event.Type <= ERTSNetEventType::Look;
		if (uint8(Event.Type) == 0 || bStateType || Event.Type >= ERTSNetEventType::Count)
		{
			return ERTSNetEventRead::UnknownType;
		}
		if (Event.IsAssured())
		{
			Event.Sequence = uint16(Reader.Take(2));
		}
		if (Tag & SoldierFlag)
		{
			Event.Generation = uint8(Reader.Take());
		}
		const uint32 Age = uint32(Reader.Take());
		const uint32 Elapsed = Age == Escape ? uint32(Reader.Take(2)) : Age * StepMs;
		if (Elapsed > Event.StampMs)
		{
			return ERTSNetEventRead::Malformed;
		}
		Event.bSaturatedAge = Elapsed == MAX_uint16;
		Event.StampMs -= Elapsed;
		if (Event.Type == ERTSNetEventType::ShellLaunch)
		{
			Event.Body[0] = uint8(Reader.Take());
			Event.Body[1] = uint8(Reader.Take());
		}
		if (NeedsAddress(Event.Type))
		{
			Reader.ReadAddress(Event.Address);
		}
		bHasGeneration = (Tag & SoldierFlag) != 0;
		return Reader.Good() ? ERTSNetEventRead::Ok : ERTSNetEventRead::Malformed;
	}
}

ERTSNetEventRead FRTSNetEventWire::Read(const FRTSNetBatchHeader& Header, const TConstArrayView<uint8> Bytes,
                                        TArray<FRTSNetEvent>& Out)
{
	using namespace RTSNetEventWirePrivate;
	Out.Reset();
	const auto Kind = ERTSNetBatchEntryKind(Header.EntryKind);
	if (Kind < ERTSNetBatchEntryKind::Events || Kind > ERTSNetBatchEntryKind::Look || Header.EntryCount == 0)
	{
		return ERTSNetEventRead::Malformed;
	}
	FRTSNetEventBytes Reader(Bytes.GetData(), Bytes.Num());
	const uint8 Generation = HasGeneration(Kind) ? uint8(Reader.Take()) : 0;
	int32 NumAssured = 0;
	for (int32 Index = 0; Index < Header.EntryCount; ++Index)
	{
		FRTSNetEvent Event;
		Event.StampMs = Header.HostStampMs;
		Event.Generation = Generation;
		bool bHasGeneration = false;
		if (Kind == ERTSNetBatchEntryKind::Events)
		{
			const auto Result = Prefix(Reader, Event, bHasGeneration);
			if (Result != ERTSNetEventRead::Ok)
			{
				return Result;
			}
		}
		else
		{
			Event.Type = ERTSNetEventType(uint8(ERTSNetEventType::SoldierState) + Header.EntryKind
				- uint8(ERTSNetBatchEntryKind::SoldierState));
			Reader.ReadAddress(Event.Address);
		}
		NumAssured += Event.IsAssured() ? 1 : 0;
		if (not Reader.Good() || not AddressAllowed(Event) || NumAssured > 24
			|| not TakeBody(Reader, Event, Bytes, Out) || bHasGeneration != NeedsGeneration(Out.Last()))
		{
			return ERTSNetEventRead::Malformed;
		}
	}
	return Reader.Used() == Bytes.Num() ? ERTSNetEventRead::Ok : ERTSNetEventRead::Malformed;
}
