#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrderNet.h"

#include "RTS_Survival/Game/Net/Orders/RTSOrderExecutor.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeBindings.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeSession.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrder.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace
{
	using K = ERTSUnitOrderKind;
	using R = ERTSOrderReason;
	using PDMerge::Net::FActorGate;
	using PDMerge::Net::FRosterGate;

	// Host-local inbox packets are never sent. These slots index the matching request's weak actor list.
	constexpr uint32 LocalSquadId = FRTSNetSquadSlotId::FirstSquadId;
	constexpr uint32 LocalGeneration = 1;

	bool MatchesAdmittedActor(const FRTSOrderResolver& Resolver, const FRTSOrderAddress& Admitted,
		const AActor* Actor, const uint8 Owner)
	{
		const auto* const Binding = Resolver.Bindings.Find(Admitted.Address.Key());
		// The resolver refreshes ownership and capability revisions even after a normal roster change.
		return IsValid(Actor) && Binding && Binding->Actor.Get() == Actor && Binding->Owner == Owner
			&& Binding->Key.Address.Key() == Admitted.Address.Key()
			&& Binding->Key.Incarnation == Admitted.Incarnation;
	}

	bool HasReturnedActorBinding(const FRTSOrderResolver& Resolver, AActor* Actor, const uint8 Owner)
	{
		if (not IsValid(Actor))
		{
			return false;
		}
		const uint64 Address = Resolver.Reverse.FindRef(Actor);
		const auto* const Binding = Resolver.Bindings.Find(Address);
		return Address && Binding && Binding->Key.Valid() && Binding->Key.Address.Key() == Address
			&& Binding->Actor.Get() == Actor && Binding->Owner == Owner;
	}

	bool Live(const AActor* Actor)
	{
		return IsValid(Actor) && not Actor->IsActorBeingDestroyed()
			&& not FRTSNetRole::GetIsLingeringDeadPawn(Actor);
	}

	bool Visible(const AActor& Actor, const uint8 Viewer)
	{
		return not Actor.IsHidden() && FRTSVisionBindings::CanOrder(Actor, Viewer);
	}

	ASquadUnit* ResolveOriginal(const TWeakObjectPtr<ASquadUnit>& Weak, const ASquadController& Source)
	{
		ASquadUnit* const Member = Weak.Get();
		return Live(Member) && Source.GetSquadUnitsForNetRoster().Contains(Member)
			&& PDMerge::Core::HasPermanentOrigin(*Member) ? Member : nullptr;
	}

	bool Lookup(FRTSOrderResolver& Resolver, ARTSNetStateChannel* Stream, AActor* Actor, FRTSOrderAddress& OutKey)
	{
		return Live(Actor) && (Stream ? Resolver.Lookup(*Stream, Actor, OutKey)
			: FRTSResumeBindings::LocalLookup(Resolver, Actor, OutKey));
	}

	TOptional<FRTSPDMergeOrderMember> FindGuestMember(const FRTSNetClientSquads& Squads,
		const FRTSNetClientSoldierTable& Table, const uint32 SquadId, const ASquadUnit& Member)
	{
		for (uint8 Index = 0; Index < FRTSNetSquadSlotId::MaxSlots; ++Index)
		{
			const FRTSNetSquadSlotId Slot{SquadId, Index};
			const int32 SoldierIndex = Table.FindIndex(Slot);
			if (SoldierIndex == INDEX_NONE || Table.GetSoldier(SoldierIndex).Puppet.Get() != &Member)
			{
				continue;
			}
			const auto& Soldier = Table.GetSoldier(SoldierIndex);
			const uint32 Generation = Squads.GetMergeSlotGeneration(Slot);
			if (Generation && not Soldier.bIsHidden && not Soldier.bIsPuppetHidden)
			{
				return FRTSPDMergeOrderMember{Index, Generation};
			}
			break;
		}
		return {};
	}

	bool BindGuestConsent(const ARTSNetStateChannel& Stream, const ASquadController& Source,
		const FPDMergeOffer& Offer, FRTSPDMergeOrderOffer& Out)
	{
		const auto& Squads = Stream.GetClientSquads();
		const auto& Table = Squads.GetTable();
		for (const auto& Entry : Squads.GetRoster().GetSquads())
		{
			if (Squads.FindSquadActor(Entry.Key) == &Source)
			{
				Out.SquadId = Entry.Key;
				break;
			}
		}
		if (not Out.SquadId)
		{
			return false;
		}
		for (int32 Index = 0; Index < Offer.Limit; ++Index)
		{
			const ASquadUnit* const Member = Offer.Members[Index].Get();
			if (not Live(Member) || not PDMerge::Net::IsGuestOriginal(*Member))
			{
				return false;
			}
			const auto Binding = FindGuestMember(Squads, Table, Out.SquadId, *Member);
			if (not Binding.IsSet())
			{
				return false;
			}
			Out.Members.Add(Binding.GetValue());
		}
		return true;
	}

	bool BindLocalConsent(const ASquadController& Source, const FPDMergeOffer& Offer, FRTSPDMergeOrderOffer& Out)
	{
		FPDMergeOffer Originals;
		Out.SquadId = LocalSquadId;
		for (int32 Index = 0; Index < Offer.Limit; ++Index)
		{
			ASquadUnit* const Member = ResolveOriginal(Offer.Members[Index], Source);
			if (not Member || Originals.Members.Contains(Member))
			{
				return false;
			}
			Originals.Members.Add(Member);
			Out.Members.Add({uint8(Index), LocalGeneration});
		}
		Originals.Limit = Originals.Members.Num();
		Out.HostOriginals = MakeShared<FPDMergeOffer>(MoveTemp(Originals));
		return true;
	}

	bool BuildConsent(ARTSNetStateChannel* Stream, const AActor& Source, const AActor& Host,
		const FPDMergeOffer& Offer, FRTSOrderIntent& Out)
	{
		const auto* const Squad = Cast<ASquadController>(&Source);
		if (not Squad || not PDMergeOrders::IsGiftHost(&Host) || Offer.Limit <= 0
			|| Offer.Limit > Offer.Members.Num() || Offer.Limit > FRTSNetSquadSlotId::MaxSlots)
		{
			return false;
		}
		auto Consent = MakeShared<FRTSPDMergeOrderOffer>();
		Consent->Limit = uint8(Offer.Limit);
		const bool bGuest = Stream && not Stream->HasAuthority();
		const bool bBound = bGuest ? PDMerge::Net::IsGuestOriginal(Source) && PDMerge::Net::IsGuestOriginal(Host)
			&& BindGuestConsent(*Stream, *Squad, Offer, *Consent) : BindLocalConsent(*Squad, Offer, *Consent);
		Out.PDMergeOffer = MoveTemp(Consent);
		return bBound && PDMerge::Net::ValidateIntent(Out);
	}

	FActorGate ActorGate(const FRTSOrderExecutor& Executor, const AActor& Actor, const FRTSOrderAddress& Key)
	{
		FActorGate Gate;
		const auto* const Binding = Executor.Resolver.Bindings.Find(Key.Address.Key());
		if (Binding && Binding->Actor.Get() == &Actor)
		{
			Gate.Current = Binding->Key;
		}
		Gate.Owner = uint8(FRTSOrderResolver::Owner(Actor));
		Gate.bLive = Live(&Actor) && Actor.HasAuthority();
		Gate.bVisible = Visible(Actor, Executor.Viewer);
		Gate.bControlled = PDMergeOrders::HasOrderControl(URTSPlayerStatesSubsystem::Match(&Executor.World),
			Executor.Viewer, Gate.Owner);
		return Gate;
	}

	struct FConsentRoster
	{
		FRosterGate Gate;
		ASquadUnit* BySlot[FRTSNetSquadSlotId::MaxSlots] = {};
	};

	FConsentRoster RemoteRoster(const ARTSNetStateChannel& Stream, const ASquadController& Source,
		const uint32 ConnectionGeneration, const uint8 Viewer)
	{
		FConsentRoster Result;
		const auto& Squads = Stream.GetHostSquads();
		const auto& Roster = Squads.GetRoster();
		Result.Gate.SquadId = Squads.FindSquadId(&Source);
		Result.Gate.ConnectionGeneration = ConnectionGeneration;
		Result.Gate.Generation = Roster.GetGeneration();
		for (ASquadUnit* const Member : Source.GetSquadUnitsForNetRoster())
		{
			FRTSNetSquadSlotId Slot;
			bool bSent = false;
			if (not Live(Member) || not PDMerge::Core::HasPermanentOrigin(*Member) || not Visible(*Member, Viewer)
				|| not Squads.FindSlotOfSoldier(Member, Slot, bSent) || not bSent || not Slot.GetIsValid()
				|| Slot.SquadId != Result.Gate.SquadId)
			{
				continue;
			}
			const uint32 Generation = Roster.GetMergeSlotGeneration(Slot);
			if (Generation)
			{
				Result.BySlot[Slot.Slot] = Member;
				Result.Gate.OriginalMask |= 1u << Slot.Slot;
				Result.Gate.GenerationBySlot[Slot.Slot] = Generation;
			}
		}
		return Result;
	}

	FPDMergeOffer RestrictRemote(const FRTSPDMergeOrderOffer& WireOffer, const FConsentRoster& Roster,
		const FPDMergeSettings& Settings)
	{
		FRTSPDMergeOrderOffer Prefix = WireOffer;
		Prefix.Members.SetNum(Prefix.Limit, EAllowShrinking::No);
		FRTSPDMergeOrderOffer Eligible;
		Eligible.SquadId = Roster.Gate.SquadId;
		for (const FRTSPDMergeOrderMember& Member : Prefix.Members)
		{
			const ASquadUnit* const Original = Roster.BySlot[Member.Slot];
			if (Original && PDMerge::Core::CanUseMember(*Original, Settings))
			{
				Eligible.Members.Add(Member);
			}
		}
		Eligible.Limit = uint8(Eligible.Members.Num());
		const auto Retained = PDMerge::Net::RestrictOffer(Prefix, Eligible);
		FPDMergeOffer Result;
		Result.Limit = Retained.Limit;
		for (const auto& Member : Retained.Members)
		{
			Result.Members.Add(Roster.BySlot[Member.Slot]);
		}
		return Result;
	}

	FPDMergeOffer RestrictLocal(const FPDMergeOffer& Originals, const ASquadController& Source, const uint8 Viewer)
	{
		FPDMergeOffer Result;
		for (const auto& Weak : Originals.Members)
		{
			if (ASquadUnit* const Member = ResolveOriginal(Weak, Source); Member && Visible(*Member, Viewer))
			{
				Result.Members.Add(Member);
			}
		}
		Result.Limit = Result.Members.Num();
		return Result;
	}

	R PrepareConsent(FRTSOrderExecutor& Executor, ASquadController& Source, AActor& Host, const FActorGate& SourceGate)
	{
		if (not PDMerge::Core::CanUseSource(Source) || not PDMerge::Core::CanUseHost(Host))
		{
			return R::Unavailable;
		}
		const auto& Order = Executor.Order;
		const auto TargetGate = ActorGate(Executor, Host, Order.Target);
		FPDMergeOffer Accepted;
		if (Executor.Viewer == FRTSMatchSlots::Host)
		{
			const auto& Originals = Order.PDMergeOffer->HostOriginals;
			if (not Originals || not TargetGate.bVisible || not SourceGate.bVisible)
			{
				return R::Unavailable;
			}
			if (not TargetGate.bLive || not SourceGate.bLive
				|| not Order.Sources[0].Matches(SourceGate.Current) || not Order.Target.Matches(TargetGate.Current))
			{
				return R::Stale;
			}
			if (not SourceGate.bControlled || not TargetGate.bControlled || SourceGate.Owner != TargetGate.Owner)
			{
				return R::Foreign;
			}
			Accepted = RestrictLocal(*Originals, Source, Executor.Viewer);
		}
		else
		{
			const auto* const Start = FRTSMatchStart::Find(&Executor.World);
			const auto* const Stream = Start ? Start->Channel.Get() : nullptr;
			if (not Stream || not Stream->HasAuthority() || Order.PDMergeOffer->HostOriginals)
			{
				return R::Stale;
			}
			const auto Roster = RemoteRoster(*Stream, Source, Start->Slots.Generation, Executor.Viewer);
			const R Reason = PDMerge::Net::CheckAdmission(Order, SourceGate, TargetGate, Roster.Gate);
			if (Reason != R::None)
			{
				return Reason;
			}
			FPDMergeSettings Settings;
			if (not PDMerge::GetSettings(Host, Settings))
			{
				return R::Unavailable;
			}
			Accepted = RestrictRemote(*Order.PDMergeOffer, Roster, Settings);
		}
		if (not Accepted.Limit)
		{
			return R::Unavailable;
		}
		auto Grant = MakeShared<FPDMergeOrderGrant>();
		Grant->Source = &Source;
		Grant->Host = &Host;
		Grant->Owner = SourceGate.Owner;
		Grant->Driver = Executor.Viewer;
		Accepted.Grant = MoveTemp(Grant);
		Executor.Command.MergeOffer = MakeShared<FPDMergeOffer>(MoveTemp(Accepted));
		return R::None;
	}
}

bool PDMergeOrders::HasOrderControl(const FRTSMatchSlots* Slots, const uint8 Driver, const int32 Owner)
{
	return Slots && FRTSMatchSlots::ValidOwner(Driver) && FRTSMatchSlots::ValidOwner(Owner)
		&& Slots->Controls(Driver, Owner);
}

bool FPDMergeOrderGrant::MatchesActors(const ASquadController& CurrentSource, const AActor& CurrentHost) const
{
	const UWorld* const World = CurrentSource.GetWorld();
	return Source.Get() == &CurrentSource && Host.Get() == &CurrentHost
		&& Live(&CurrentSource) && Live(&CurrentHost) && World && CurrentHost.GetWorld() == World
		&& CurrentSource.HasAuthority() && CurrentHost.HasAuthority() && not FRTSNetRole::GetIsConnectedClient(World)
		&& FRTSOrderResolver::Owner(CurrentSource) == Owner && FRTSOrderResolver::Owner(CurrentHost) == Owner;
}

bool FPDMergeOrderGrant::Allows(const ASquadController& CurrentSource, const AActor& CurrentHost) const
{
	if (not MatchesActors(CurrentSource, CurrentHost))
	{
		return false;
	}
	const UWorld* const World = CurrentSource.GetWorld();
	FRTSMatchSlots* const Slots = URTSPlayerStatesSubsystem::Match(World);
	const auto* const Match = Driver == FRTSMatchSlots::Guest ? FRTSMatchStart::Find(World) : nullptr;
	const bool bAllowed = Driver == FRTSMatchSlots::Guest
		? Slots && Match && Match->bHost && Match->Orders
			&& AllowsCurrentGuest(*Slots, Match->Orders->Resolver, Match->Slots.Generation)
		: PDMergeOrders::HasOrderControl(Slots, Driver, Owner);
	return bAllowed && Visible(CurrentSource, Driver) && Visible(CurrentHost, Driver);
}

FPDMergeOrderDriver FPDMergeOrderGrant::AcceptedDriver(const ASquadController& CurrentSource, const AActor& CurrentHost) const
{
	if (not MatchesActors(CurrentSource, CurrentHost))
	{
		return {};
	}
	const UWorld* const World = CurrentSource.GetWorld();
	FRTSMatchSlots* const Slots = URTSPlayerStatesSubsystem::Match(World);
	const auto* const Match = FRTSMatchStart::Find(World);
	if (not Slots || not Match || not Match->bHost || not Match->Orders)
	{
		return {};
	}
	const auto* const Channel = Match->Channel.Get();
	const bool bHasGuestEndpoint = Channel && Channel->GetIsHostSide() && Match->Link.IsValid();
	const FPDMergeOrderDriver Current = AcceptedDriver(*Slots, Match->Orders->Resolver, Match->Slots.Generation,
		Match->Resume.Get(), bHasGuestEndpoint);
	return Current.Seat && Visible(CurrentSource, Current.Seat) && Visible(CurrentHost, Current.Seat)
		? Current : FPDMergeOrderDriver{};
}

FPDMergeOrderDriver FPDMergeOrderGrant::AcceptedDriver(FRTSMatchSlots& Slots, const FRTSOrderResolver& Resolver,
	const uint32 CurrentConnection, const FRTSResumeSession* Resume, const bool bHasGuestEndpoint) const
{
	if (Resume && (Resume->Blocked() || Resume->bAwaitingRights))
	{
		return {};
	}
	if (Driver != FRTSMatchSlots::Guest)
	{
		return PDMergeOrders::HasOrderControl(&Slots, Driver, Owner) ? FPDMergeOrderDriver{Driver, CurrentConnection}
			: FPDMergeOrderDriver{};
	}
	if (bHasGuestEndpoint && (not Resume || Resume->Host.Phase == ERTSReturnPhase::Running)
		&& AllowsCurrentGuest(Slots, Resolver, CurrentConnection))
	{
		return {Driver, CurrentConnection};
	}
	if (not IsAuthenticatedGuest() || Owner != FRTSMatchSlots::Guest || not Resume || not Resume->Seat
		|| not ReturnReservation.IsValid() || Resume->Seat->Reservation != ReturnReservation)
	{
		return {};
	}
	const auto& Return = Resume->Host;
	if (Return.Phase == ERTSReturnPhase::Delegated)
	{
		// Delegation has a local resolver namespace. MatchActors still requires the retained weak actors.
		return not bHasGuestEndpoint && CurrentConnection >= Connection
			&& Return.Grant.Controls(FRTSMatchSlots::Host, Owner)
			&& PDMergeOrders::HasOrderControl(&Slots, FRTSMatchSlots::Host, Owner)
			? FPDMergeOrderDriver{FRTSMatchSlots::Host, CurrentConnection} : FPDMergeOrderDriver{};
	}
	const auto* const Seat = Slots.Binding(FRTSMatchSlots::Guest);
	// The match advances its connection in Login only after consuming this reservation's proof.
	// Running with the replacement seat active also requires the committed release barrier.
	if (not bHasGuestEndpoint || Return.Phase != ERTSReturnPhase::Running || CurrentConnection <= Connection
		|| Return.Generation != CurrentConnection || not Seat || Seat->Generation != CurrentConnection
		|| not Return.Grant.Controls(Driver, Owner) || not PDMergeOrders::HasOrderControl(&Slots, Driver, Owner)
		|| not HasReturnedActorBinding(Resolver, Source.Get(), Owner) || not HasReturnedActorBinding(Resolver, Host.Get(), Owner))
	{
		return {};
	}
	return {Driver, CurrentConnection};
}

bool FPDMergeOrderGrant::CanPublishGuestProof(const FPDMergeOrderDriver CurrentDriver) const
{
	return IsAuthenticatedGuest() && CurrentDriver.Seat == Driver && CurrentDriver.Connection == Connection;
}

bool FPDMergeOrderGrant::IsAuthenticatedGuest() const
{
	return Driver == FRTSMatchSlots::Guest && Connection && Request && Request <= RTSOrders::LastId
		&& SourceAddress.Valid() && HostAddress.Valid() && SourceAddress.Address.Key() != HostAddress.Address.Key();
}

bool FPDMergeOrderGrant::AllowsCurrentGuest(FRTSMatchSlots& Slots, const FRTSOrderResolver& Resolver,
	const uint32 CurrentConnection) const
{
	if (not IsAuthenticatedGuest() || Connection != CurrentConnection || not PDMergeOrders::HasOrderControl(&Slots, Driver, Owner))
	{
		return false;
	}
	const FRTSSeatBinding* const Seat = Slots.Binding(Driver);
	return Seat && Seat->Generation == Connection
		&& MatchesAdmittedActor(Resolver, SourceAddress, Source.Get(), Owner)
		&& MatchesAdmittedActor(Resolver, HostAddress, Host.Get(), Owner);
}

bool FPDMergeOrderGrant::CanSeeMember(const ASquadUnit& Member, const uint8 CurrentDriver) const
{
	return Live(&Member) && Visible(Member, CurrentDriver);
}

bool PDMergeOrders::BuildWireIntent(FRTSOrderResolver& Resolver, ARTSNetStateChannel* Stream,
	const FRTSPlayerCommand& Input, FRTSOrderIntent& OutOrder)
{
	if (Input.Type != ERTSPlayerCommandType::UnitOrder || Input.Units.Num() != 1
		|| Input.AbilityId != FRTSOrderCodec::Ability(Input.UnitOrderKind)
		|| Input.CustomType < 0 || Input.CustomType > MAX_uint8 || Input.Rotation != FRotator::ZeroRotator
		|| not Input.OrderPath.IsEmpty())
	{
		return false;
	}
	FRTSOrderIntent Order;
	Order.Type = Input.Type;
	Order.Kind = Input.UnitOrderKind;
	Order.Flags = Input.Flags;
	Order.Subtype = uint16(Input.CustomType);
	Order.Point = Input.Location;
	AActor* const Source = Input.Units[0].Unit.Resolve();
	if (not Lookup(Resolver, Stream, Source, Order.Sources.AddDefaulted_GetRef()))
	{
		return false;
	}
	if (Order.Kind == K::PDGift)
	{
		if (not Input.Target.Actor.IsExplicitlyNull() || Input.MergeOffer || not IsGiftHost(Source)
			|| (Stream && not Stream->HasAuthority() && not PDMerge::Net::IsGuestOriginal(*Source))
			|| not PDMerge::Net::ValidateIntent(Order))
		{
			return false;
		}
	}
	else
	{
		AActor* const Host = Input.Target.Resolve();
		if (not Input.MergeOffer || not Lookup(Resolver, Stream, Host, Order.Target)
			|| not BuildConsent(Stream, *Source, *Host, *Input.MergeOffer, Order))
		{
			return false;
		}
	}
	OutOrder = MoveTemp(Order);
	return true;
}

bool PDMergeOrders::BuildResolvedOrder(FRTSOrderExecutor& Executor)
{
	const auto& Order = Executor.Order;
	if (not PDMerge::Net::ValidateIntent(Order))
	{
		Executor.Refusal = R::Invalid;
		return false;
	}
	AActor* const Source = Executor.Resolver.Resolve(Order.Sources[0]);
	if (not Live(Source) || Source->GetWorld() != &Executor.World)
	{
		Executor.Refusal = R::Stale;
		return false;
	}
	const auto SourceGate = ActorGate(Executor, *Source, Order.Sources[0]);
	if (Order.Kind == K::PDGift)
	{
		Executor.Refusal = IsGiftHost(Source) && PDMerge::Core::CanUseHost(*Source)
			? PDMerge::Net::CheckAdmission(Order, SourceGate, {}, {}) : R::Unavailable;
	}
	else
	{
		AActor* const Host = Executor.Resolver.Resolve(Order.Target);
		auto* const Squad = Cast<ASquadController>(Source);
		Executor.Refusal = Live(Host) && Host->GetWorld() == &Executor.World && IsGiftHost(Host) && Squad
			? PrepareConsent(Executor, *Squad, *Host, SourceGate) : R::Stale;
		Executor.Command.Target.Actor = Host;
	}
	if (Executor.Refusal != R::None)
	{
		return false;
	}
	Executor.Command.Units.AddDefaulted_GetRef().Unit.Actor = Source;
	return true;
}

bool PDMergeOrders::BindGuestMergeRequest(FRTSOrderExecutor& Executor, const uint32 Connection, const uint32 Request,
	const FRTSResumeSession* Resume)
{
	const auto& Order = Executor.Order;
	const auto& Offer = Executor.Command.MergeOffer;
	if (Executor.Viewer != FRTSMatchSlots::Guest || Order.Kind != K::PDMerge || Order.Sources.Num() != 1
		|| not Offer || not Offer->Grant || Offer->Grant->Driver != Executor.Viewer || Offer->Grant->Request
		|| (Resume && (Resume->Blocked() || Resume->Host.Phase != ERTSReturnPhase::Running || Resume->Host.Generation != Connection)))
	{
		return false;
	}
	auto Grant = MakeShared<FPDMergeOrderGrant>(*Offer->Grant);
	Grant->Connection = Connection;
	Grant->Request = Request;
	Grant->SourceAddress = Order.Sources[0];
	Grant->HostAddress = Order.Target;
	Grant->ReturnReservation = Resume && Resume->Seat ? Resume->Seat->Reservation : FGuid{};
	if (not Grant->IsAuthenticatedGuest())
	{
		return false;
	}
	auto BoundOffer = MakeShared<FPDMergeOffer>(*Offer);
	BoundOffer->Grant = MoveTemp(Grant);
	Executor.Command.MergeOffer = MoveTemp(BoundOffer);
	return true;
}

TSharedPtr<const FPDMergeOrderGrant> PDMergeOrders::GuestGrantForPayment(const FPDMergeOffer& Offer,
	const FPDMergeSourceSnapshot& State, const AActor& Host, const uint64 ExecutionSerial)
{
	if (not Offer.Grant || not Offer.Grant->IsAuthenticatedGuest() || Offer.Grant->Host.Get() != &Host
		|| not ExecutionSerial || State.ExecutionSerial != ExecutionSerial || State.Host.Get() != &Host
		|| State.Phase != EPDMergePhase::Feeding || not State.FeedingMember.IsValid())
	{
		return {};
	}
	const int32 OriginalIndex = Offer.Members.IndexOfByKey(State.FeedingMember);
	return OriginalIndex >= 0 && OriginalIndex < Offer.Limit ? Offer.Grant : TSharedPtr<const FPDMergeOrderGrant>{};
}

void PDMergeOrders::CopyResolvedPayload(const FRTSPlayerCommand& Command, FRTSPlayerCommand& OutSingle)
{
	OutSingle.AbilityId = Command.AbilityId;
	OutSingle.OwningPlayer = Command.OwningPlayer;
	OutSingle.Location = Command.Location;
	OutSingle.MergeOffer = Command.MergeOffer;
}
