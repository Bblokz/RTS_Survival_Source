#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"

namespace PDMerge::Net
{
	namespace
	{
		constexpr uint8 HostSchema = 3;
		constexpr uint8 ClearSchema = 1;
		constexpr uint8 SourceSchema = 2;
		constexpr uint8 TrialSpentBit = 1 << 0;
		constexpr uint8 PermanentHostBit = 1 << 1;
		constexpr uint8 RoomBit = 1 << 2;
		static_assert(HostBytes <= 128);
		static_assert(PaidClearBytes != SourceBytes && PaidClearBytes <= 128);

		bool IsNewer(const FStateHeader& Candidate, const FStateHeader& Current)
		{
			return Candidate.Epoch == Current.Epoch && Candidate.Revision > Current.Revision
				&& Candidate.StampMs >= Current.StampMs;
		}

		bool CommandAddress(const FRTSNetAddress& Address)
		{
			return Address.Id && Address.IsWellFormed() && Address.Kind != ERTSNetAddressKind::Soldier;
		}

		bool ValidOffer(const FRTSPDMergeOrderOffer& Offer)
		{
			const FRTSNetSquadSlotId Squad{Offer.SquadId, 0};
			if (not Squad.GetIsValid() || Offer.Limit == 0 || Offer.Limit > Offer.Members.Num()
				|| Offer.Members.Num() > FRTSNetSquadSlotId::MaxSlots)
			{
				return false;
			}
			uint32 Slots = 0;
			for (const FRTSPDMergeOrderMember& Member : Offer.Members)
			{
				if (Member.Slot >= FRTSNetSquadSlotId::MaxSlots || Member.Generation == 0)
				{
					return false;
				}
				const uint32 Bit = 1u << Member.Slot;
				if (Slots & Bit)
				{
					return false;
				}
				Slots |= Bit;
			}
			return true;
		}

		bool ValidPoint(const FVector& Point)
		{
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				if (not FMath::IsFinite(Point[Axis]) || Point[Axis] < MIN_int32 || Point[Axis] > MAX_int32)
				{
					return false;
				}
			}
			return true;
		}

		void WritePoint(FRTSStartWire& Wire, const FVector& Point)
		{
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				Wire.Put(uint32(FMath::RoundToInt64(Point[Axis])));
			}
		}

		FVector ReadPoint(FRTSStartWire& Wire)
		{
			const int32 East = int32(Wire.Number());
			const int32 North = int32(Wire.Number());
			const int32 Height = int32(Wire.Number());
			return FVector(East, North, Height);
		}

		bool ValidCast(const FHostState& State, const FPDMergeSettings& Settings)
		{
			if (State.Shape == EPDGiftShape::None)
			{
				return State.CastSerial == 0 && State.CastStartMs == 0 && State.CastEndMs == 0
					&& State.Origin == FVector::ZeroVector && State.Aim == FVector::ZeroVector;
			}
			return State.Paid > 0 && (State.bTrialSpent || State.RipeMilliPoints == uint32(Settings.Capacity * RipeUnitsPerPoint))
				&& State.Shape == Settings.Shape
				&& (State.Shape == EPDGiftShape::Fan || State.Shape == EPDGiftShape::Wire)
				&& State.CastSerial != 0 && State.CastStartMs <= State.Header.StampMs
				&& State.CastEndMs > State.Header.StampMs && State.ReadyMs >= State.CastStartMs
				&& ValidPoint(State.Origin) && ValidPoint(State.Aim)
				&& (State.Aim.X != State.Origin.X || State.Aim.Y != State.Origin.Y);
		}

		bool ValidHost(const FHostState& State, const FPDMergeSettings& Settings)
		{
			if (not State.Header.Epoch || not State.ConnectionGeneration || Settings.Capacity <= 0 || Settings.Capacity > MAX_uint8 || State.Paid < 0
				|| not FMath::IsFinite(Settings.TrialFraction) || Settings.TrialFraction <= 0.f || Settings.TrialFraction > 1.f
				|| State.Paid > Settings.Capacity || State.Paid > MAX_uint8
				|| State.Pick != (State.Paid == 0 ? 0 : Crawler)
				|| State.RipeMilliPoints > uint32(State.Paid * RipeUnitsPerPoint)
				|| (State.Paid == 0 && (State.bTrialSpent || State.ReadyMs != 0))
				|| (not State.bPermanentHost && (State.Paid != 0 || State.FeedDueMs != 0 || State.bRoom || State.SpringSerial))
				|| (not State.bRoom && State.Reserved != 0) || State.Reserved > Settings.Capacity - State.Paid
				|| (State.SpringSerial ? Settings.Shape != EPDGiftShape::Wire || State.SpringMs > State.Header.StampMs
					|| not ValidPoint(State.SpringPoint) : State.SpringMs || State.SpringPoint != FVector::ZeroVector))
			{
				return false;
			}
			const int32 TrialPoints = FMath::CeilToInt32(Settings.Capacity * double(Settings.TrialFraction));
			if (State.bTrialSpent && State.RipeMilliPoints < uint32(TrialPoints * RipeUnitsPerPoint))
			{
				return false;
			}
			const bool bFeedValid = State.FeedDueMs == 0 ? State.FeedStartMs == 0
				: State.FeedStartMs <= State.Header.StampMs && State.FeedDueMs > State.FeedStartMs;
			return bFeedValid && ValidCast(State, Settings);
		}

		bool InSlotRange(const uint32 SquadId)
		{
			return FRTSNetSquadSlotId{SquadId, 0}.GetIsValid();
		}

		bool IsTimed(const EPDMergePhase Phase)
		{
			return Phase == EPDMergePhase::Settling || Phase == EPDMergePhase::Feeding;
		}

		bool ValidSource(const FSourceState& State)
		{
			if (not State.Header.Epoch || not State.ConnectionGeneration || State.Phase > EPDMergePhase::Feeding
				|| State.ClosedMembers > FRTSNetSquadSlotId::MaxSlots)
			{
				return false;
			}
			const bool bEligibilityValid = State.EligibilityFence != 0 ? InSlotRange(State.EligibilitySquadId)
				: State.EligibilitySquadId == 0 && State.EligibleMask == 0;
			const bool bTimesValid = IsTimed(State.Phase)
				? State.PhaseStartMs <= State.Header.StampMs && State.PhaseDueMs > State.PhaseStartMs
				: State.PhaseStartMs == 0 && State.PhaseDueMs == 0;
			const bool bMemberValid = State.Phase == EPDMergePhase::Feeding
				? State.MemberGeneration != 0 && State.FeedingMember.GetIsValid()
					&& (State.EligibilityFence == 0 || (State.EligibilitySquadId == State.FeedingMember.SquadId
						&& State.MemberGeneration <= State.EligibilityFence))
				: State.MemberGeneration == 0 && State.FeedingMember.SquadId == 0 && State.FeedingMember.Slot == 0;
			const bool bLinkValid = State.Phase == EPDMergePhase::None
				? State.Host.Id == 0 && State.Host.Key() == 0 && State.HostEpoch == 0
				: CommandAddress(State.Host) && State.HostEpoch != 0;
			return bEligibilityValid && bTimesValid && bMemberValid && bLinkValid;
		}

		bool Milliseconds(const double Seconds, uint32& Out)
		{
			constexpr double MillisecondsPerSecond = 1000.0;
			const double Value = Seconds * MillisecondsPerSecond;
			if (not FMath::IsFinite(Value) || Value < 0.0 || Value > double(MAX_uint32))
			{
				return false;
			}
			Out = uint32(FMath::RoundToInt64(Value));
			return true;
		}

		uint32 ShownAt(const FRosterGate& Roster, const FRTSNetSquadSlotId Slot, const uint32 Fence)
		{
			if (not Roster.Generation || not Fence || Fence > Roster.Generation || Fence < Roster.LastResetGeneration
				|| not Slot.GetIsValid() || Slot.SquadId != Roster.SquadId)
			{
				return 0;
			}
			const uint32 Generation = Roster.GenerationBySlot[Slot.Slot];
			return Generation <= Fence && Generation >= Roster.LastResetGeneration ? Generation : 0;
		}

		uint32 FilterShown(uint32 Mask, const FRosterGate& Roster, const uint32 Fence)
		{
			uint32 Result = 0;
			while (Mask != 0)
			{
				const uint8 Slot = uint8(FMath::CountTrailingZeros(Mask));
				Mask &= Mask - 1;
				if (ShownAt(Roster, {Roster.SquadId, Slot}, Fence))
				{
					Result |= 1u << Slot;
				}
			}
			return Result;
		}

		void WriteHeader(FRTSStartWire& Wire, const FStateHeader& Header, const uint8 Schema)
		{
			Wire.Put(Schema, 1);
			Wire.Put(Header.Epoch);
			Wire.Put(Header.Revision);
			Wire.Put(Header.StampMs);
		}

		FStateHeader ReadHeader(FRTSStartWire& Wire, const uint8 Schema)
		{
			if (Wire.Read(1) != Schema)
			{
				Wire.bValid = false;
				return {};
			}
			const uint32 Epoch = Wire.Number();
			const uint32 Revision = Wire.Number();
			return {Epoch, Revision, Wire.Number()};
		}
	}

	bool WriteOffer(const FRTSPDMergeOrderOffer& Offer, TArray<uint8>& OutBytes)
	{
		if (not ValidOffer(Offer))
		{
			return false;
		}
		FRTSStartWire Wire;
		Wire.Put(Offer.SquadId);
		Wire.Put(Offer.Limit, 1);
		Wire.Put(Offer.Members.Num(), 1);
		for (const FRTSPDMergeOrderMember& Member : Offer.Members)
		{
			Wire.Put(Member.Slot, 1);
			Wire.Put(Member.Generation);
		}
		OutBytes = MoveTemp(Wire.Data);
		return true;
	}

	bool ReadOffer(const TArray<uint8>& Bytes, FRTSPDMergeOrderOffer& OutOffer)
	{
		if (Bytes.Num() < OfferHeaderBytes + MemberBytes || Bytes.Num() > MaxOfferBytes)
		{
			return false;
		}
		FRTSStartWire Wire;
		Wire.Data = Bytes;
		FRTSPDMergeOrderOffer Offer;
		Offer.SquadId = Wire.Number();
		Offer.Limit = uint8(Wire.Read(1));
		const int32 Count = int32(Wire.Read(1));
		if (Count == 0 || Count > FRTSNetSquadSlotId::MaxSlots
			|| Bytes.Num() != OfferHeaderBytes + Count * MemberBytes)
		{
			return false;
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const uint8 Slot = uint8(Wire.Read(1));
			Offer.Members.Add({Slot, Wire.Number()});
		}
		if (not Wire.Complete() || not ValidOffer(Offer))
		{
			return false;
		}
		OutOffer = MoveTemp(Offer);
		return true;
	}

	bool ValidateIntent(const FRTSOrderIntent& Intent)
	{
		using K = ERTSUnitOrderKind;
		if (Intent.Type != ERTSPlayerCommandType::UnitOrder || Intent.Sources.Num() != 1
			|| not Intent.Sources[0].Valid() || not CommandAddress(Intent.Sources[0].Address)
			|| Intent.Component || Intent.Option || Intent.Revision || Intent.Yaw != 0.0 || not Intent.Anchors.IsEmpty())
		{
			return false;
		}
		if (Intent.Kind == K::PDGift)
		{
			const FRTSOrderAddress& Target = Intent.Target;
			return Intent.Flags == 0 && Intent.Subtype == Crawler && not Intent.PDMergeOffer && ValidPoint(Intent.Point)
				&& Target.Address.Id == 0 && Target.Address.Key() == 0 && not Target.Incarnation
				&& not Target.Ownership && not Target.Capability;
		}
		return Intent.Kind == K::PDMerge && (Intent.Flags & ~RTSPlayerCommandFlags::ResetQueue) == 0
			&& Intent.Subtype == 0 && Intent.Point == FVector::ZeroVector
			&& Intent.Target.Valid() && CommandAddress(Intent.Target.Address)
			&& Intent.Target.Address.Key() != Intent.Sources[0].Address.Key()
			&& Intent.PDMergeOffer && ValidOffer(*Intent.PDMergeOffer);
	}

	FRTSPDMergeOrderOffer RestrictOffer(const FRTSPDMergeOrderOffer& Original, const FRTSPDMergeOrderOffer& Eligible)
	{
		if (Original.SquadId != Eligible.SquadId || not ValidOffer(Original) || not ValidOffer(Eligible))
		{
			return {};
		}
		uint32 EligibleGeneration[FRTSNetSquadSlotId::MaxSlots] = {};
		for (const FRTSPDMergeOrderMember& Member : Eligible.Members)
		{
			EligibleGeneration[Member.Slot] = Member.Generation;
		}
		FRTSPDMergeOrderOffer Restricted;
		Restricted.SquadId = Original.SquadId;
		for (const FRTSPDMergeOrderMember& Member : Original.Members)
		{
			if (EligibleGeneration[Member.Slot] == Member.Generation)
			{
				Restricted.Members.Add(Member);
			}
		}
		Restricted.Limit = uint8(FMath::Min3(int32(Original.Limit), int32(Eligible.Limit), Restricted.Members.Num()));
		return Restricted.Limit ? Restricted : FRTSPDMergeOrderOffer{};
	}

	ERTSOrderReason CheckAdmission(const FRTSOrderIntent& Intent, const FActorGate& Source,
	                              const FActorGate& Target, const FRosterGate& Roster)
	{
		if (not ValidateIntent(Intent))
		{
			return ERTSOrderReason::Invalid;
		}
		const bool bMerge = Intent.Kind == ERTSUnitOrderKind::PDMerge;
		if (not Source.bVisible || (bMerge && not Target.bVisible))
		{
			return ERTSOrderReason::Unavailable;
		}
		if (not Source.bLive || not Source.Current.Valid() || not Intent.Sources[0].Matches(Source.Current)
			|| (bMerge && (not Target.bLive || not Target.Current.Valid() || not Intent.Target.Matches(Target.Current))))
		{
			return ERTSOrderReason::Stale;
		}
		if (Source.Owner == 0 || not Source.bControlled
			|| (bMerge && (not Target.bControlled || Target.Owner != Source.Owner)))
		{
			return ERTSOrderReason::Foreign;
		}
		if (not bMerge)
		{
			return ERTSOrderReason::None;
		}
		if (not Roster.ConnectionGeneration || Intent.PDMergeOffer->SquadId != Roster.SquadId)
		{
			return ERTSOrderReason::Stale;
		}
		for (const FRTSPDMergeOrderMember& Member : Intent.PDMergeOffer->Members)
		{
			const FRTSNetSquadSlotId Slot{Roster.SquadId, Member.Slot};
			if (ShownAt(Roster, Slot, Roster.Generation) != Member.Generation || (Roster.OriginalMask & (1u << Member.Slot)) == 0)
			{
				return ERTSOrderReason::Stale;
			}
		}
		return ERTSOrderReason::None;
	}

	bool ReadProjectionFence(const TArray<uint8>& Bytes, const bool bHost, FClearState& OutState)
	{
		if (not bHost && Bytes.Num() == PaidClearBytes)
		{
			FPaidRetirement Ignored;
			return ReadPaidClear(Bytes, OutState, Ignored);
		}
		const bool bClear = Bytes.Num() == ClearBytes;
		const bool bFull = bHost ? Bytes.Num() == HostBytes || Bytes.Num() == HostBytes + SpringBytes
			: Bytes.Num() == SourceBytes;
		const uint8 Schema = bClear ? ClearSchema : (bHost ? HostSchema : SourceSchema);
		if ((not bClear && not bFull) || Bytes[0] != Schema)
		{
			return false;
		}
		const auto Number = [&Bytes](const int32 Offset)
		{
			return uint32(Bytes[Offset]) | uint32(Bytes[Offset + 1]) << 8
				| uint32(Bytes[Offset + 2]) << 16 | uint32(Bytes[Offset + 3]) << 24;
		};
		// The full projections have the same header. The host appends its connection after the public state.
		const int32 ConnectionOffset = bClear ? 1 : (bHost ? HostBytes - 5 : 13);
		const FClearState State{Number(ConnectionOffset), Number(bClear ? 5 : 1), Number(bClear ? 9 : 5)};
		if (not State.ConnectionGeneration || not State.Epoch || not State.Revision)
		{
			return false;
		}
		OutState = State;
		return true;
	}

	bool WriteClear(const FClearState& State, TArray<uint8>& OutBytes)
	{
		if (not State.ConnectionGeneration || not State.Epoch || not State.Revision)
		{
			return false;
		}
		FRTSStartWire Wire;
		Wire.Put(ClearSchema, 1);
		Wire.Put(State.ConnectionGeneration);
		Wire.Put(State.Epoch);
		Wire.Put(State.Revision);
		OutBytes = MoveTemp(Wire.Data);
		return true;
	}

	namespace
	{
		bool ReadClearPrefix(FRTSStartWire& Wire, FClearState& OutState)
		{
			if (Wire.Read(1) != ClearSchema)
			{
				return false;
			}
			const FClearState State{Wire.Number(), Wire.Number(), Wire.Number()};
			if (not State.ConnectionGeneration || not State.Epoch || not State.Revision)
			{
				return false;
			}
			OutState = State;
			return true;
		}

		bool ValidPaidProof(const FPaidRetirement& Proof)
		{
			return Proof.Request && Proof.Source.Valid() && Proof.Host.Valid()
				&& CommandAddress(Proof.Source.Address) && CommandAddress(Proof.Host.Address)
				&& Proof.Source.Address.Key() != Proof.Host.Address.Key();
		}
	}

	bool ReadClear(const TArray<uint8>& Bytes, FClearState& OutState)
	{
		if (Bytes.Num() != ClearBytes)
		{
			return false;
		}
		FRTSStartWire Wire;
		Wire.Data = Bytes;
		FClearState State;
		if (not ReadClearPrefix(Wire, State) || not Wire.Complete())
		{
			return false;
		}
		OutState = State;
		return true;
	}

	bool WritePaidClear(const FClearState& State, const FPaidRetirement& Proof, TArray<uint8>& OutBytes)
	{
		FRTSStartWire Wire;
		if (not ValidPaidProof(Proof) || not WriteClear(State, Wire.Data))
		{
			return false;
		}
		Wire.Put(Proof.Request);
		Proof.Source.Write(Wire);
		Proof.Host.Write(Wire);
		OutBytes = MoveTemp(Wire.Data);
		return true;
	}

	bool ReadPaidClear(const TArray<uint8>& Bytes, FClearState& OutState, FPaidRetirement& OutProof)
	{
		if (Bytes.Num() != PaidClearBytes)
		{
			return false;
		}
		FRTSStartWire Wire;
		Wire.Data = Bytes;
		FClearState State;
		if (not ReadClearPrefix(Wire, State))
		{
			return false;
		}
		const FPaidRetirement Proof{Wire.Number(), FRTSOrderAddress::Read(Wire), FRTSOrderAddress::Read(Wire)};
		if (not Wire.Complete() || not ValidPaidProof(Proof))
		{
			return false;
		}
		OutState = State;
		OutProof = Proof;
		return true;
	}

	bool SameRetirementSource(const FRTSOrderAddress& First, const FRTSOrderAddress& Second)
	{
		return First.Valid() && Second.Valid() && First.Address.Key() == Second.Address.Key()
			&& First.Incarnation == Second.Incarnation;
	}

	bool SourceNotReplaced(const FPaidSourceBinding& Known, const FPaidSourceBinding* Current)
	{
		return Known.Address.Valid() && Known.Identity != FObjectKey() && Known.Owner != INDEX_NONE
			&& (not Current || (SameRetirementSource(Known.Address, Current->Address) && Current->Owner == Known.Owner
				&& Current->Address.Ownership >= Known.Address.Ownership && Current->Address.Capability >= Known.Address.Capability
				&& (Current->Identity == FObjectKey() || Current->Identity == Known.Identity)));
	}

	bool CanKeepRetirementEntitlement(const bool bControlled, const bool bSourceLive, const bool bSourceVisible)
	{
		return bControlled && (not bSourceLive || bSourceVisible);
	}

	bool CanNotifyPaidRetirement(const FClearState& State, const FPaidRetirement& Proof, const uint32 CurrentConnection,
	                            const FPaidSourceBinding& KnownSource, const FPaidSourceBinding* CurrentSource,
	                            const FRTSOrderAddress& CurrentHost, const uint32 PreviousRevision, const bool bEntitled,
	                            const bool bBaseline)
	{
		const auto& Latest = CurrentSource ? CurrentSource->Address : KnownSource.Address;
		return bEntitled && not bBaseline && PreviousRevision && ValidPaidProof(Proof)
			&& SourceNotReplaced(KnownSource, CurrentSource) && SameRetirementSource(KnownSource.Address, Proof.Source)
			&& Latest.Ownership >= Proof.Source.Ownership && Latest.Capability >= Proof.Source.Capability
			&& CurrentHost.Matches(Proof.Host)
			&& AcceptProjection(State.ConnectionGeneration, State.Epoch, State.Revision, CurrentConnection,
				Latest.Ownership, PreviousRevision);
	}

	bool AcceptProjection(const uint32 Connection, const uint32 Epoch, const uint32 Revision,
	                      const uint32 CurrentConnection, const uint32 BoundEpoch, const uint32 PreviousRevision)
	{
		return Connection && Connection == CurrentConnection && Epoch && Epoch == BoundEpoch
			&& Revision && (not PreviousRevision || int32(Revision - PreviousRevision) > 0);
	}

	bool CanPlayTransient(const bool bContinuouslyVisible, const bool bBaseline, const uint32 EventMs, const uint32 NowMs)
	{
		constexpr uint32 MaxCueAgeMs = 250;
		return bContinuouslyVisible && not bBaseline && EventMs <= NowMs && NowMs - EventMs <= MaxCueAgeMs;
	}

	double ProjectSeconds(const uint32 TimeMs, const uint32 HostNowMs, const double LocalNow)
	{
		return TimeMs ? LocalNow + (double(TimeMs) - HostNowMs) / 1000.0 : 0.0;
	}

	bool WriteHost(const FHostState& State, const FPDMergeSettings& Settings, TArray<uint8>& OutBytes)
	{
		if (not ValidHost(State, Settings))
		{
			return false;
		}
		FRTSStartWire Wire;
		WriteHeader(Wire, State.Header, HostSchema);
		Wire.Put(State.Pick, 1);
		Wire.Put(State.Paid, 1);
		Wire.Put(State.RipeMilliPoints);
		Wire.Put((State.bTrialSpent ? TrialSpentBit : 0) | (State.bPermanentHost ? PermanentHostBit : 0)
			| (State.bRoom ? RoomBit : 0), 1);
		Wire.Put(State.ReadyMs);
		Wire.Put(State.FeedStartMs);
		Wire.Put(State.FeedDueMs);
		Wire.Put(uint8(State.Shape), 1);
		Wire.Put(State.CastSerial);
		Wire.Put(State.CastStartMs);
		Wire.Put(State.CastEndMs);
		WritePoint(Wire, State.Origin);
		WritePoint(Wire, State.Aim);
		Wire.Put(State.ConnectionGeneration);
		Wire.Put(State.Reserved, 1);
		if (State.SpringSerial)
		{
			Wire.Put(State.SpringSerial);
			Wire.Put(State.SpringMs);
			WritePoint(Wire, State.SpringPoint);
		}
		OutBytes = MoveTemp(Wire.Data);
		return true;
	}

	bool ReadHost(const TArray<uint8>& Bytes, const FPDMergeSettings& Settings, FHostState& OutState)
	{
		if (Bytes.Num() != HostBytes && Bytes.Num() != HostBytes + SpringBytes)
		{
			return false;
		}
		FRTSStartWire Wire;
		Wire.Data = Bytes;
		FHostState State;
		State.Header = ReadHeader(Wire, HostSchema);
		State.Pick = uint8(Wire.Read(1));
		State.Paid = int32(Wire.Read(1));
		State.RipeMilliPoints = Wire.Number();
		const uint8 Flags = uint8(Wire.Read(1));
		State.bTrialSpent = (Flags & TrialSpentBit) != 0;
		State.bPermanentHost = (Flags & PermanentHostBit) != 0;
		State.bRoom = (Flags & RoomBit) != 0;
		State.ReadyMs = Wire.Number();
		State.FeedStartMs = Wire.Number();
		State.FeedDueMs = Wire.Number();
		State.Shape = EPDGiftShape(Wire.Read(1));
		State.CastSerial = Wire.Number();
		State.CastStartMs = Wire.Number();
		State.CastEndMs = Wire.Number();
		State.Origin = ReadPoint(Wire);
		State.Aim = ReadPoint(Wire);
		State.ConnectionGeneration = Wire.Number();
		State.Reserved = uint8(Wire.Read(1));
		if (Bytes.Num() == HostBytes + SpringBytes)
		{
			State.SpringSerial = Wire.Number();
			State.SpringMs = Wire.Number();
			State.SpringPoint = ReadPoint(Wire);
			if (not State.SpringSerial)
			{
				return false;
			}
		}
		if (not Wire.Complete() || (Flags & ~(TrialSpentBit | PermanentHostBit | RoomBit)) != 0 || not ValidHost(State, Settings))
		{
			return false;
		}
		OutState = State;
		return true;
	}

	FHostState HostForViewer(const FHostState& State, const bool bCanSeeIntake)
	{
		FHostState Visible = State;
		if (not bCanSeeIntake)
		{
			Visible.FeedStartMs = 0;
			Visible.FeedDueMs = 0;
			Visible.bRoom = false;
			Visible.Reserved = 0;
		}
		return Visible;
	}

	bool ProjectSource(const FPDMergeSourceSnapshot& Snapshot, const FSourceView& View,
	                   const FRosterGate& Roster, FSourceState& OutState)
	{
		if (not View.bSourceVisible || Snapshot.Phase > EPDMergePhase::Feeding
			|| (Snapshot.Phase != EPDMergePhase::None) != (Snapshot.ExecutionSerial != 0))
		{
			return false;
		}
		FSourceState State;
		State.Header = View.Header;
		State.ConnectionGeneration = View.ConnectionGeneration;
		const bool bCurrentRoster = View.ConnectionGeneration != 0 && View.ConnectionGeneration == Roster.ConnectionGeneration;
		if (View.bCanControlSource)
		{
			State.ClosedMembers = Snapshot.ClosedMembers;
			if (bCurrentRoster && Roster.Generation && Roster.Generation >= Roster.LastResetGeneration && InSlotRange(Roster.SquadId))
			{
				State.EligibilitySquadId = Roster.SquadId;
				State.EligibilityFence = Roster.Generation;
				State.EligibleMask = FilterShown(Roster.OriginalMask, Roster, State.EligibilityFence);
			}
		}
		const uint32 MemberGeneration = Snapshot.Phase == EPDMergePhase::Feeding && bCurrentRoster && View.bMemberVisible
			? ShownAt(Roster, View.Member, Roster.Generation) : 0;
		const bool bMayShowPhase = View.bCanControlSource || Snapshot.Phase == EPDMergePhase::Feeding;
		if (bMayShowPhase && Snapshot.Phase != EPDMergePhase::None && View.bHostVisible && CommandAddress(View.Host)
			&& View.HostEpoch != 0 && (Snapshot.Phase != EPDMergePhase::Feeding || MemberGeneration != 0))
		{
			State.Phase = Snapshot.Phase;
			State.Host = View.Host;
			State.HostEpoch = View.HostEpoch;
			if (MemberGeneration != 0)
			{
				State.FeedingMember = View.Member;
				State.MemberGeneration = MemberGeneration;
			}
			if (IsTimed(State.Phase) && (not Milliseconds(Snapshot.PhaseStartSeconds, State.PhaseStartMs)
				|| not Milliseconds(Snapshot.PhaseDueSeconds, State.PhaseDueMs)))
			{
				return false;
			}
		}
		if (not ValidSource(State))
		{
			return false;
		}
		OutState = State;
		return true;
	}

	bool WriteSource(const FSourceState& State, TArray<uint8>& OutBytes)
	{
		if (not ValidSource(State))
		{
			return false;
		}
		FRTSStartWire Wire;
		WriteHeader(Wire, State.Header, SourceSchema);
		Wire.Put(State.ConnectionGeneration);
		Wire.Put(State.ClosedMembers, 1);
		Wire.Put(uint8(State.Phase), 1);
		Wire.Put(State.PhaseStartMs);
		Wire.Put(State.PhaseDueMs);
		Wire.Put(State.Host.Key(), 8);
		Wire.Put(State.HostEpoch);
		Wire.Put(State.FeedingMember.ToUnitId().Value);
		Wire.Put(State.MemberGeneration);
		Wire.Put(State.EligibilitySquadId);
		Wire.Put(State.EligibilityFence);
		Wire.Put(State.EligibleMask);
		OutBytes = MoveTemp(Wire.Data);
		return true;
	}

	bool ReadSource(const TArray<uint8>& Bytes, FSourceState& OutState)
	{
		if (Bytes.Num() != SourceBytes)
		{
			return false;
		}
		FRTSStartWire Wire;
		Wire.Data = Bytes;
		FSourceState State;
		State.Header = ReadHeader(Wire, SourceSchema);
		State.ConnectionGeneration = Wire.Number();
		State.ClosedMembers = uint8(Wire.Read(1));
		State.Phase = EPDMergePhase(Wire.Read(1));
		State.PhaseStartMs = Wire.Number();
		State.PhaseDueMs = Wire.Number();
		const uint64 HostKey = Wire.Read(8);
		State.Host = {HostKey >> 2, ERTSNetAddressKind(HostKey & 3)};
		State.HostEpoch = Wire.Number();
		const FRTSNetUnitId MemberId{Wire.Number()};
		State.MemberGeneration = Wire.Number();
		State.EligibilitySquadId = Wire.Number();
		State.EligibilityFence = Wire.Number();
		State.EligibleMask = Wire.Number();
		if (MemberId.Value && not FRTSNetSquadSlotId::TryFromUnitId(MemberId, State.FeedingMember))
		{
			return false;
		}
		if (not Wire.Complete() || not ValidSource(State))
		{
			return false;
		}
		OutState = State;
		return true;
	}

	bool ReplaceSource(const FSourceState& State, const uint32 ExpectedEpoch, const uint32 ConnectionGeneration,
	                   TOptional<FSourceState>& InOutCurrent)
	{
		if (State.Header.Epoch != ExpectedEpoch || State.ConnectionGeneration != ConnectionGeneration || not ValidSource(State))
		{
			return false;
		}
		if (InOutCurrent.IsSet())
		{
			const FSourceState& Previous = InOutCurrent.GetValue();
			if (Previous.ConnectionGeneration == ConnectionGeneration && Previous.Header.Epoch == ExpectedEpoch
				&& not IsNewer(State.Header, Previous.Header))
			{
				return false;
			}
		}
		InOutCurrent = State;
		return true;
	}

	bool CanResolveMember(const FSourceState& State, const FRTSNetAddress& Host, const uint32 HostEpoch,
	                      const uint32 BoundSourceEpoch, const FRosterGate& Roster)
	{
		return ValidSource(State) && State.Header.Epoch == BoundSourceEpoch && State.Phase == EPDMergePhase::Feeding
			&& CommandAddress(Host)
			&& State.Host.Key() == Host.Key() && State.HostEpoch == HostEpoch
			&& State.ConnectionGeneration == Roster.ConnectionGeneration && Roster.LastResetGeneration != 0
			&& State.MemberGeneration == ShownAt(Roster, State.FeedingMember, Roster.Generation);
	}

	TOptional<uint32> ResolveOriginals(const FSourceState& State, const uint32 BoundSourceEpoch,
	                                  const FRosterGate& Roster, const bool bCanControlSource)
	{
		if (not bCanControlSource || not ValidSource(State) || State.Header.Epoch != BoundSourceEpoch
			|| State.ConnectionGeneration != Roster.ConnectionGeneration || State.EligibilitySquadId != Roster.SquadId
			|| not Roster.LastResetGeneration || State.EligibilityFence < Roster.LastResetGeneration
			|| State.EligibilityFence > Roster.Generation)
		{
			return {};
		}
		return FilterShown(State.EligibleMask, Roster, State.EligibilityFence);
	}

	bool FHostReplacement::Stage(const FHostState& State, const FPDMergeSettings& Settings, const uint32 ExpectedEpoch)
	{
		if (bM_Removed || State.Header.Epoch != ExpectedEpoch || not ValidHost(State, Settings)
			|| (M_Latest.IsSet() && not IsNewer(State.Header, M_Latest.GetValue().Header)))
		{
			return false;
		}
		M_Latest = State;
		bM_Pending = true;
		return true;
	}

	bool FHostReplacement::Consume(const uint32 BoundEpoch, FHostState& OutState)
	{
		if (not bM_Pending || not M_Latest.IsSet() || M_Latest.GetValue().Header.Epoch != BoundEpoch)
		{
			return false;
		}
		OutState = M_Latest.GetValue();
		bM_Pending = false;
		return true;
	}

	void FHostReplacement::Tombstone()
	{
		M_Latest.Reset();
		bM_Pending = false;
		bM_Removed = true;
	}
}
