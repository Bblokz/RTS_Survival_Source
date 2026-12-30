#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeReplication.h"

#include "Algo/AnyOf.h"
#include "Engine/World.h"
#include "RTS_Survival/Interfaces/Commands.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#if RTS_WITH_MAP_TESTS
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergePair.h"
#endif
#include "RTS_Survival/Game/Net/Events/RTSNetObjectStates.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeSession.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionOrders.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRules.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftGeometry.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeNet.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrderNet.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PDMerge::Net::Private
{
	int32 VerifiedSourceOwner(const bool bMap, const bool bExactMapping, const int32 ActorOwner, const int32 BindingOwner,
	                         const FRTSNetRosterSquadState* Row)
	{
		if (not bExactMapping || not FRTSMatchSlots::ValidOwner(ActorOwner))
		{
			return INDEX_NONE;
		}
		if (bMap)
		{
			return Row && Row->Key.bIsMapName && Row->OwningPlayer == ActorOwner
				&& (BindingOwner == INDEX_NONE || BindingOwner == Row->OwningPlayer) ? Row->OwningPlayer : INDEX_NONE;
		}
		return BindingOwner == ActorOwner ? ActorOwner : INDEX_NONE;
	}

	bool FMergeWait::Miss(const bool bPlaying, const uint64 Frame, const double Delta)
	{
		if (not bPlaying || Frame == LastFrame || Sleeping())
		{
			return false;
		}
		LastFrame = Frame;
		Elapsed += FMath::Clamp(Delta, 0., 0.1);
		return Sleeping();
	}

	bool MatchesCanonicalFence(const FClearState& Expected, const uint32 Connection, const uint32 Epoch, const uint32 Revision)
	{
		return Expected.ConnectionGeneration == Connection && Expected.Epoch == Epoch && Expected.Revision == Revision;
	}

	bool HasPresentedHost(const bool bShown, const uint32 AppliedRevision, const uint32 Revision)
	{
		return bShown && Revision && AppliedRevision == Revision;
	}

	bool CanPresentFacet(const bool bWithdrawn, const bool bBound, const bool bVisible,
	                     const bool bOccluded, const bool bVerifiedReveal)
	{
		return not bWithdrawn && bBound && bVisible && (not bOccluded || bVerifiedReveal);
	}

	bool FGuestCardState::Update(const FObjectKey Card, const TOptional<uint32> Originals, const uint32 Fence, const bool bRoom)
	{
		const bool bChanged = M_Card != Card || M_Originals.IsSet() != Originals.IsSet()
			|| M_Originals.Get(0u) != Originals.Get(0u) || M_Fence != Fence || bM_Room != bRoom;
		M_Card = Card;
		M_Originals = Originals;
		M_Fence = Fence;
		bM_Room = bRoom;
		return bChanged;
	}

	void FGuestWindow::Bind(const uint32 WireStart, const uint32 WireDue, const uint32 Now, const double Local, const bool bRebase)
	{
		if (not WireDue)
		{
			*this = {};
			return;
		}
		const double Duration = (double(WireDue) - WireStart) / 1000.0;
		if (bRebase || not DueMs || (WireStart != StartMs && WireDue != DueMs))
		{
			Due = ProjectSeconds(WireDue, Now, Local);
			Start = Due - Duration;
		}
		else if (WireStart != StartMs)
		{
			Start = Due - Duration;
		}
		else if (WireDue != DueMs)
		{
			Due = Start + Duration;
		}
		StartMs = WireStart;
		DueMs = WireDue;
	}

	FGuestCues FGuestCueHistory::Observe(const FHostState& State, const uint32 Now, const bool bContinuous,
	                                    const bool bSilent, const bool bHasFeed)
	{
		const auto Fresh = [&](const uint32 Stamp) { return CanPlayTransient(bContinuous, bSilent, Stamp, Now); };
		const bool bNewFeed = State.FeedDueMs && (not M_FeedDue || State.FeedStartMs != M_FeedStart);
		const bool bCast = State.CastSerial && State.CastEndMs > Now && State.CastSerial != M_LastCast && Fresh(State.CastStartMs);
		const bool bRelease = M_FanDue && State.Header.StampMs >= M_FanDue && not State.CastSerial && Fresh(State.Header.StampMs);
		const bool bSpring = State.SpringSerial && (not M_Spring || int32(State.SpringSerial - M_Spring) > 0);
		const FGuestCues Cues{bCast || bRelease || (bHasFeed && bNewFeed && Fresh(State.FeedStartMs)),
			bSpring && State.SpringSerial == M_Cast && Fresh(State.SpringMs)};
		M_Cast = State.CastSerial;
		M_FanDue = State.Shape == EPDGiftShape::Fan ? State.CastEndMs : 0;
		if (State.CastSerial)
		{
			M_LastCast = State.CastSerial;
		}
		if (State.FeedDueMs)
		{
			M_FeedStart = State.FeedStartMs;
			M_FeedDue = State.FeedDueMs;
		}
		if (bSpring)
		{
			M_Spring = State.SpringSerial;
		}
		return Cues;
	}

	uint32 LiveSlotGeneration(const FRTSNetClientSquads& Squads, const FRTSNetSquadSlotId Slot)
	{
		const uint32 Generation = Squads.GetMergeSlotGeneration(Slot);
		if (not Generation)
		{
			return 0;
		}
		const auto& Table = Squads.GetTable();
		const auto& Member = Table.GetSoldier(Table.FindIndex(Slot));
		return Member.bDeathExpected || Member.bDeathPlayed ? 0 : Generation;
	}

	bool TryAdvanceHost(const FHostState& State, const uint32 Now, const bool bHasDonor, uint32& Applied)
	{
		if ((Applied && int32(State.Header.Revision - Applied) <= 0) || (not bHasDonor && State.FeedDueMs > Now))
		{
			return false;
		}
		Applied = State.Header.Revision;
		return true;
	}

	// Re-evaluate the ground on every offer, including concealment after an earlier visible cast.
	void FilterGiftForViewer(FHostState& State, const bool bSharedSide, const bool bGroundVisible)
	{
		if (bSharedSide || bGroundVisible)
		{
			return;
		}
		State.Shape = EPDGiftShape::None;
		State.CastSerial = State.CastStartMs = State.CastEndMs = 0;
		State.Origin = State.Aim = FVector::ZeroVector;
		State.ReadyMs = 0;
	}

	bool MatchesFeedWindow(const FSourceState& Source, const FHostState& Host)
	{
		return Source.Phase == EPDMergePhase::Feeding && Source.HostEpoch == Host.Header.Epoch
			&& Source.ConnectionGeneration == Host.ConnectionGeneration && Host.FeedDueMs
			&& Host.FeedStartMs == Source.PhaseStartMs && Host.FeedDueMs == Source.PhaseDueMs;
	}

	bool NeedsExpirySample(const uint32 Sample, const uint32 End, const uint32 Now)
	{
		return Sample < End && End <= Now;
	}

	uint32 PresentationRevision(const uint32 WireRevision, const uint32 Previous, const bool bNewWire)
	{
		if (Previous && int32(WireRevision - Previous) <= 0)
		{
			return bNewWire ? Previous + 1 : Previous;
		}
		return WireRevision;
	}
}

namespace PDMerge::Net
{
	namespace
	{
		constexpr uint8 HostFacet = uint8(ERTSNetFacet::PDMerge);
		constexpr uint8 SourceFacet = uint8(ERTSNetFacet::PDMergeSource);
		constexpr uint8 Viewer = FRTSMatchSlots::Guest;

		struct FSpring
		{
			FVector Point = FVector::ZeroVector;
			uint32 Serial = 0;
			uint32 Stamp = 0;
		};

		struct FHostInput
		{
			FPDMergeSnapshot State;
			uint32 Stamp = 0;
			FSpring Spring;
		};

		struct FSourceInput
		{
			FPDMergeSourceSnapshot State;
			int32 Owner = INDEX_NONE;
			bool bDirty = true;
		};

		struct FSent
		{
			FRTSNetFacetKey Key{};
			uint32 Epoch = 0;
			uint32 VisibleSince = 0;
			uint32 SpringSerial = 0;
			TArray<uint8> Comparison;
			FPaidSourceBinding SourceBinding;
			TOptional<FPaidRetirement> Paid;
			bool bEntitled = false;
		};

		struct FServerView
		{
			TMap<FObjectKey, FSent> Hosts;
			TMap<FObjectKey, FSent> Sources;
			uint32 Connection = 0;
			uint32 Revision = 0;
		};

		struct FAuthority
		{
			TMap<TWeakObjectPtr<AActor>, FHostInput> Hosts;
			TMap<TWeakObjectPtr<ASquadController>, FSourceInput> Sources;
			TMap<TWeakObjectPtr<const ARTSNetStateChannel>, FServerView> Views;
		};

		struct FSourcePanelView
		{
			FObjectKey Host;
			FObjectKey Member;
			uint32 StartMs = 0;
			uint32 DueMs = 0;
			EPDMergePhase Phase = EPDMergePhase::None;
			uint8 Closed = 0;
			bool bReadable = false;

			bool operator==(const FSourcePanelView& Other) const
			{
				return Host == Other.Host && Member == Other.Member && StartMs == Other.StartMs && DueMs == Other.DueMs
					&& Phase == Other.Phase && Closed == Other.Closed && bReadable == Other.bReadable;
			}
		};

		struct FInstalled
		{
			FHostState Host;
			FSourceState Source;
			FClearState Clear;
			TOptional<FPaidRetirement> Paid;
			FRTSOrderAddress Binding;
			FObjectKey Identity;
			FName MapRosterName;
			Private::FMergeWait ContactWait;
			int32 Owner = INDEX_NONE;
			TWeakObjectPtr<AActor> Actor;
			TWeakObjectPtr<ASquadUnit> ShownMember;
			Private::FGuestFeedKey FeedKey;
			Private::FGuestWindow FeedWindow;
			Private::FGuestWindow CastWindow;
			Private::FGuestCueHistory Cues;
			Private::FGuestCardState Card;
			FSourcePanelView Panel;
			uint32 Revision = 0;
			uint32 Epoch = 0;
			uint32 AppliedRevision = 0;
			uint32 CoreRevision = 0;
			uint32 PresentedCast = 0;
			bool bClear = false;
			bool bShown = false;
			bool bOccluded = false;
			bool bWithdrawn = false;
			bool bRetirementDenied = false;
		};

		struct FBindingWait
		{
			Private::FMergeWait Clock;
			uint32 Revision = 0;
			uint32 Epoch = 0;
			uint32 Roster = 0;
			uint32 Anchor = 0;
			FObjectKey Squad;
			int32 Owner = INDEX_NONE;
			int32 ActorOwner = INDEX_NONE;
			FObjectKey Target;
			FObjectKey OrderActor;
			bool bGone = false;
		};

		struct FReplica
		{
			FObjectKey World;
			TMap<FRTSNetFacetKey, FInstalled> Facets;
			TMap<FRTSNetFacetKey, FBindingWait> Waiting;
			TMap<FObjectKey, FRTSNetFacetKey> Actors;
			TMap<TWeakObjectPtr<AActor>, uint32> Withdrawals;
			uint32 Connection = 0;
			uint32 CutMs = 0;
			bool bWasBaseline = false;
		};

		TMap<TWeakObjectPtr<UWorld>, FAuthority> Authorities;
		TMap<TWeakObjectPtr<const ARTSNetStateChannel>, FReplica> Replicas;

		template <typename KeyType, typename ValueType>
		void Prune(TMap<TWeakObjectPtr<KeyType>, ValueType>& Map)
		{
			for (auto It = Map.CreateIterator(); It; ++It)
			{
				if (not It.Key().IsValid())
				{
					It.RemoveCurrent();
				}
			}
		}

		uint32 Millis(const double Seconds)
		{
			return uint32(FMath::Clamp(Seconds * 1000.0 + 0.5, 0.0, double(MAX_uint32)));
		}

		bool IsCurrent(const FRTSMatchStart* Match, const ARTSNetStateChannel& Channel)
		{
			return Match && Match->Channel.Get() == &Channel && Match->Orders && Match->Slots.Generation;
		}

		uint32 HostNow(const FRTSMatchStart& Match, const ARTSNetStateChannel& Channel, const bool bBaseline)
		{
			if (bBaseline && Match.Resume)
			{
				return uint32(FMath::Min<uint64>(Match.Resume->Reader.Manifest.Cut.Simulation, MAX_uint32));
			}
			const double HostTime = Channel.PeekHostTime(FPlatformTime::Seconds());
			const uint64 Stamp = HostTime > 0.0 && Match.SimulationMs
				? FRTSVisionBindings::DrawTime(Match.SimulationMs, Match.MovementMs, Match.RateMilli, HostTime)
				: Match.SimulationMs;
			return uint32(FMath::Min<uint64>(Stamp, MAX_uint32));
		}

		bool IsLive(AActor* Actor)
		{
			return IsValid(Actor) && not Actor->IsActorBeingDestroyed() && Actor->IsUnitAlive();
		}

		const FRTSOrderResolver::FBinding* HostBinding(const FRTSMatchStart& Match,
		                                            const ARTSNetStateChannel& Channel, AActor* Actor)
		{
			if (not IsLive(Actor))
			{
				return nullptr;
			}
			const FRTSNetAddress Address = Channel.OrderAddress(*Actor);
			const auto* Binding = Match.Orders->Resolver.Bindings.Find(Address.Key());
			return Binding && Binding->Actor.Get() == Actor && Binding->Key.Ownership
				&& Binding->Owner == Core::Owner(*Actor) ? Binding : nullptr;
		}

		bool HostVisible(AActor* Actor)
		{
			return IsLive(Actor) && FRTSVisionBindings::CanTarget(*Actor, Viewer);
		}

		bool GroundVisible(const AActor& Actor, const FVector& Point)
		{
			const auto* Grid = URTSHostVisibilitySubsystem::GetIfReadByGameplay(&Actor);
			uint8 Seen = 0;
			return Grid && Grid->TryGetMaskAtLocation(Point, Seen) && (Seen & FRTSPlayers::GetFriendlyMask(Viewer));
		}

		bool GuestVisible(AActor* Actor)
		{
			return IsLive(Actor) && not Actor->IsHidden() && FRTSVisionBindings::Eligible(Actor);
		}

		bool Controls(const FRTSMatchStart& Match, const AActor& Actor, const bool bReturnBaseline)
		{
			const int32 Owner = Core::Owner(Actor);
			const auto* Slots = URTSPlayerStatesSubsystem::Match(Actor.GetWorld());
			if (Slots && Slots->Controls(Viewer, Owner))
			{
				return true;
			}
			// Results precede the private picture and the committed restoration of the authenticated seat.
			return bReturnBaseline && Match.bHost && Match.Resume && Match.Resume->bReturning
				&& Match.Resume->Host.Generation == Match.Slots.Generation && Owner == Viewer;
		}

		bool LiveRetirementChannel(const FRTSMatchStart& Match)
		{
			return Match.bReleased && (not Match.Resume || not Match.Resume->Blocked());
		}

		TOptional<FPaidSourceBinding> RetirementSourceBinding(const FRTSMatchStart& Match, const FRTSOrderAddress& Source)
		{
			const auto* Binding = Match.Orders->Resolver.Bindings.Find(Source.Address.Key());
			if (not Binding)
			{
				return {};
			}
			return FPaidSourceBinding{Binding->Key, FObjectKey(Binding->Actor.Get()), Binding->Owner};
		}

		AActor* PaidHost(const FRTSMatchStart& Match, const ARTSNetStateChannel& Channel, const FRTSOrderAddress& Key)
		{
			const auto* Binding = Match.Orders->Resolver.Bindings.Find(Key.Address.Key());
			auto* Actor = Binding && Binding->Key.Matches(Key) ? Binding->Actor.Get() : nullptr;
			return Actor && HostBinding(Match, Channel, Actor) == Binding && HostVisible(Actor)
				&& Core::HasPermanentOrigin(*Actor) && Controls(Match, *Actor, false) ? Actor : nullptr;
		}

		uint32 SourceSquadId(const FSourceState& Source)
		{
			return Source.EligibilitySquadId ? Source.EligibilitySquadId : Source.FeedingMember.SquadId;
		}

		bool Bound(const FRTSMatchStart& Match, const ARTSNetStateChannel& Channel, const FRTSNetFacetKey Key,
		           const uint32 Epoch, AActor* Actor, const bool bBaseline, const uint32 SquadId = 0, int32* OutOwner = nullptr)
		{
			const auto* Binding = Match.Orders->Resolver.Bindings.Find(Key.Address);
			if (not IsLive(Actor) || not Binding || Binding->Key.Ownership != Epoch
				|| Channel.OrderActor(Binding->Key.Address) != Actor)
			{
				return false;
			}
			const int32 Owner = Key.Facet == SourceFacet
				? GuestSourceOwner(Channel, Binding->Key.Address, Actor, Binding->Owner, SquadId) : Binding->Owner;
			if (OutOwner)
			{
				*OutOwner = Owner;
			}
			return Key.Facet == SourceFacet ? Owner != INDEX_NONE : (bBaseline || Owner == Core::Owner(*Actor));
		}

		FRosterGate HostRoster(const ARTSNetStateChannel& Channel, const ASquadController& Source,
		                       const uint32 Connection, const bool bCanControl)
		{
			const auto& Squads = Channel.GetHostSquads();
			const auto& Roster = Squads.GetRoster();
			FRosterGate Gate;
			Gate.SquadId = Squads.FindSquadId(&Source);
			Gate.ConnectionGeneration = Connection;
			Gate.LastResetGeneration = Roster.GetLastMergeResetGeneration();
			Gate.Generation = Roster.GetMergeSquadGeneration(Gate.SquadId);
			if (not Gate.LastResetGeneration || Gate.Generation < Gate.LastResetGeneration)
			{
				Gate.Generation = 0;
				return Gate;
			}
			for (uint8 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots; ++Slot)
			{
				Gate.GenerationBySlot[Slot] = Roster.GetMergeSlotGeneration({Gate.SquadId, Slot});
			}
			if (not bCanControl)
			{
				return Gate;
			}
			for (ASquadUnit* Member : Source.GetSquadUnitsForNetRoster())
			{
				if (not HostVisible(Member) || not Core::HasPermanentOrigin(*Member))
				{
					continue;
				}
				const auto* Slot = Squads.FindEventSlot(*Member);
				if (Slot && Slot->SquadId == Gate.SquadId && Gate.GenerationBySlot[Slot->Slot])
				{
					Gate.OriginalMask |= 1u << Slot->Slot;
				}
			}
			return Gate;
		}

		FRosterGate GuestRoster(const ARTSNetStateChannel& Channel, const uint32 SquadId, const uint32 Connection)
		{
			const auto& Squads = Channel.GetClientSquads();
			FRosterGate Gate;
			Gate.SquadId = SquadId;
			Gate.ConnectionGeneration = Connection;
			Gate.LastResetGeneration = Squads.GetMergeAnchorGeneration();
			Gate.Generation = Squads.GetRosterGeneration();
			for (uint8 Slot = 0; Slot < FRTSNetSquadSlotId::MaxSlots; ++Slot)
			{
				Gate.GenerationBySlot[Slot] = Private::LiveSlotGeneration(Squads, {SquadId, Slot});
			}
			return Gate;
		}

		ASquadUnit* Puppet(const ARTSNetStateChannel& Channel, const FRTSNetSquadSlotId Slot)
		{
			const auto& Table = Channel.GetClientSquads().GetTable();
			const int32 Index = Table.FindIndex(Slot);
			if (Index == INDEX_NONE)
			{
				return nullptr;
			}
			const auto& Member = Table.GetSoldier(Index);
			return Member.bIsPuppetHidden ? nullptr : Cast<ASquadUnit>(Member.Puppet.Get());
		}

#if RTS_WITH_MAP_TESTS
		void TraceProjection(const bool bSent, const FRTSNetFacetKey Key, const uint32 Revision, const TArray<uint8>& Body)
		{
			static const bool bTrace = []
			{
				FString Pass;
				return FParse::Value(FCommandLine::Get(), TEXT("PDMergePass="), Pass) && not Pass.IsEmpty();
			}();
			if (bTrace)
			{
				UE_LOG(LogTemp, Display, TEXT("PD_MERGE_WIRE side=%s address=%llu facet=%s revision=%u bytes=%s"),
					bSent ? TEXT("sent") : TEXT("installed"), static_cast<unsigned long long>(Key.Address),
					Key.Facet == HostFacet ? TEXT("host") : TEXT("source"), Revision,
					*BytesToHex(Body.GetData(), Body.Num()));
			}
		}
#endif

		void Enqueue(FRTSNetHostWorldRecords& Records, const FRTSNetFacetKey Key, const uint32 Revision, TArray<uint8> Body)
		{
			FRTSNetWorldRecord Record;
			Record.Address = Key.Address;
			Record.Facet = Key.Facet;
			Record.Version = uint16(Revision);
			Record.Body = MoveTemp(Body);
#if RTS_WITH_MAP_TESTS
			TraceProjection(true, Key, Revision, Record.Body);
#endif
			Records.AddObjectState(MoveTemp(Record));
		}

		uint32 NextRevision(FServerView& View)
		{
			++View.Revision;
			if (not uint16(View.Revision))
			{
				++View.Revision;
			}
			return View.Revision;
		}

		void Clear(FRTSNetHostWorldRecords& Records, FServerView& View, const FSent& Previous,
		           const FPaidRetirement* Proof = nullptr, const uint32 PaidEpoch = 0)
		{
			TArray<uint8> Bytes;
			const uint32 Revision = NextRevision(View);
			if ((Proof && WritePaidClear({View.Connection, PaidEpoch, Revision}, *Proof, Bytes))
				|| WriteClear({View.Connection, Previous.Epoch, Revision}, Bytes))
			{
				Enqueue(Records, Previous.Key, Revision, MoveTemp(Bytes));
			}
		}

		template <typename StateType, typename Encode>
		void Send(FRTSNetHostWorldRecords& Records, FServerView& View, TMap<FObjectKey, FSent>& Sent,
		          AActor& Actor, const FRTSNetFacetKey Key, StateType State, const uint32 Now, Encode Write,
		          const uint32 SpringSerial = 0)
		{
			const FObjectKey Identity(&Actor);
			const FSent* Previous = Sent.Find(Identity);
			TArray<uint8> Bytes;
			if (not Write(State, Bytes))
			{
				if (Previous)
				{
					Clear(Records, View, *Previous);
					Sent.Remove(Identity);
				}
				return;
			}
			if (Previous && (not (Previous->Key == Key) || Previous->Epoch != State.Header.Epoch))
			{
				Clear(Records, View, *Previous);
				Sent.Remove(Identity);
				Previous = nullptr;
			}
			// Clock samples and connection-local versions are not semantic deltas.
			TArray<uint8> Comparison = Bytes;
			FMemory::Memzero(Comparison.GetData() + 5, 8);
			if (SpringSerial)
			{
				Comparison.SetNum(HostBytes, EAllowShrinking::No);
			}
			if (Previous && Comparison == Previous->Comparison && (not SpringSerial || SpringSerial == Previous->SpringSerial))
			{
				return;
			}
			const uint32 VisibleSince = Previous ? Previous->VisibleSince : Now;
			State.Header.Revision = NextRevision(View);
			if (Write(State, Bytes))
			{
				Enqueue(Records, Key, State.Header.Revision, MoveTemp(Bytes));
				const uint32 LastSpring = SpringSerial ? SpringSerial : (Previous ? Previous->SpringSerial : 0);
				auto& Saved = Sent.FindOrAdd(Identity);
				Saved.Key = Key;
				Saved.Epoch = State.Header.Epoch;
				Saved.VisibleSince = VisibleSince;
				Saved.SpringSerial = LastSpring;
				Saved.Comparison = MoveTemp(Comparison);
			}
		}

		void ClearMissing(FRTSNetHostWorldRecords& Records, FServerView& View, TMap<FObjectKey, FSent>& Sent,
		                  const TSet<FObjectKey>& Visible, const FRTSMatchStart& Match,
		                  const ARTSNetStateChannel& Channel, const bool bBaseline)
		{
			for (auto It = Sent.CreateIterator(); It; ++It)
			{
				if (Visible.Contains(It.Key()))
				{
					continue;
				}
				const auto& Known = It.Value();
				const auto* Proof = Known.Paid.IsSet() && not bBaseline && Known.bEntitled && LiveRetirementChannel(Match)
					? &Known.Paid.GetValue() : nullptr;
				uint32 PaidEpoch = 0;
				if (Proof)
				{
					const auto Current = RetirementSourceBinding(Match, Proof->Source);
					const auto* Binding = Current.IsSet() ? &Current.GetValue() : nullptr;
					const bool bStillEntitled = SourceNotReplaced(Known.SourceBinding, Binding) && PaidHost(Match, Channel, Proof->Host);
					const auto& Latest = Binding ? Binding->Address : Known.SourceBinding.Address;
					PaidEpoch = bStillEntitled ? Latest.Ownership : 0;
				}
				Clear(Records, View, Known, PaidEpoch ? Proof : nullptr, PaidEpoch);
				It.RemoveCurrent();
			}
		}

		uint32 CastDeadline(const FPDGiftCast& Cast, const FPDMergeSettings& Settings)
		{
			if (Cast.Shape == EPDGiftShape::None)
			{
				return 0;
			}
			return Millis(Cast.Shape == EPDGiftShape::Wire
				? PDMergeGifts::Expiry(Cast, Settings) : PDMergeGifts::Arms(Cast, Settings));
		}

		FHostState ProjectHost(const FHostInput& Input, const uint32 End, const uint32 Connection,
		                       const uint32 Epoch, const uint32 Now, const bool bContact)
		{
			const auto& Source = Input.State;
			FHostState State;
			State.Header = {Epoch, 0, Input.Stamp};
			State.ConnectionGeneration = Connection;
			State.bPermanentHost = true;
			State.Paid = Source.Paid;
			State.Pick = Source.Paid ? Crawler : 0;
			State.RipeMilliPoints = uint32(FMath::Clamp(FMath::RoundToInt(Source.Ripe * RipeUnitsPerPoint),
				0, Source.Paid * RipeUnitsPerPoint));
			State.bTrialSpent = Source.bTrialSpent;
			State.ReadyMs = Millis(Source.ReadySeconds);
			if (bContact)
			{
				State.FeedStartMs = Millis(Source.FeedStartSeconds);
				State.FeedDueMs = Millis(Source.FeedEndSeconds);
			}
			if (End > Now)
			{
				State.Shape = Source.Cast.Shape;
				State.CastSerial = Source.Cast.Serial;
				State.CastStartMs = Millis(Source.Cast.StartSeconds);
				State.CastEndMs = End;
				State.Origin = Source.Cast.Origin;
				State.Aim = Source.Cast.Aim;
			}
			return State;
		}
	}

	int32 GuestSourceOwner(const ARTSNetStateChannel& Channel, const FRTSNetAddress& Address, const AActor* Source,
	                       const int32 BindingOwner, const uint32 SquadId)
	{
		if (Channel.GetIsHostSide() || not IsLive(const_cast<AActor*>(Source)) || not Source->IsA<ASquadController>()
			|| not Address.Id || not Address.IsWellFormed() || Channel.OrderActor(Address) != Source)
		{
			return INDEX_NONE;
		}
		const auto& Squads = Channel.GetClientSquads();
		const bool bMap = Address.Kind == ERTSNetAddressKind::Map;
		const FRTSNetRosterSquadState* Row = nullptr;
		if (bMap || SquadId)
		{
			if (not Squads.HasMergeRosterAnchor())
			{
				return INDEX_NONE;
			}
			const auto& Roster = Squads.GetRoster();
			if (SquadId && Squads.FindSquadActor(SquadId) == Source)
			{
				Row = Roster.FindSquad(SquadId);
			}
			else if (not SquadId)
			{
				for (const auto& Pair : Roster.GetSquads())
				{
					if (not Pair.Value.Key.bIsMapName || Squads.FindSquadActor(Pair.Key) != Source)
					{
						continue;
					}
					if (Row)
					{
						return INDEX_NONE;
					}
					Row = &Pair.Value;
				}
			}
			if (not Row || (bMap ? not Row->Key.bIsMapName || Row->Key.MapName != Source->GetName()
				: Row->Key.bIsMapName || (Address.Kind == ERTSNetAddressKind::Pawn && Row->Key.NetId != Address.Id)))
			{
				return INDEX_NONE;
			}
		}
		return Private::VerifiedSourceOwner(bMap, true, Core::Owner(*Source), BindingOwner, Row);
	}

	void CleanupReplication(const UWorld& World)
	{
		Authorities.Remove(const_cast<UWorld*>(&World));
		const FObjectKey Identity(&World);
		for (auto It = Replicas.CreateIterator(); It; ++It)
		{
			if (It.Value().World == Identity)
			{
				It.RemoveCurrent();
			}
		}
	}

#if WITH_DEV_AUTOMATION_TESTS
	void Private::SeedReplicationForTest(const ARTSNetStateChannel& Channel)
	{
		Authorities.FindOrAdd(Channel.GetWorld()).Views.FindOrAdd(&Channel);
		Replicas.FindOrAdd(&Channel).World = FObjectKey(Channel.GetWorld());
	}

	FIntVector Private::CountReplicationForTest(const UWorld& World)
	{
		const auto* Authority = Authorities.Find(const_cast<UWorld*>(&World));
		FIntVector Counts(Authority ? 1 : 0, Authority ? Authority->Views.Num() : 0, 0);
		for (const auto& Pair : Replicas)
		{
			Counts.Z += Pair.Value.World == FObjectKey(&World);
		}
		return Counts;
	}
#endif

	bool IsMergeFacet(const uint8 Facet)
	{
		return Facet == HostFacet || Facet == SourceFacet;
	}

	bool ValidMergeFacet(const FRTSNetWorldRecord& Record)
	{
		const auto Kind = ERTSNetAddressKind(Record.Address & 3);
		FClearState Fence;
		if (not IsMergeFacet(Record.Facet) || not Record.Version || Kind == ERTSNetAddressKind::Soldier)
		{
			return false;
		}
		if (Record.Facet == SourceFacet && Record.Body.Num() == PaidClearBytes)
		{
			FPaidRetirement Proof;
			return ReadPaidClear(Record.Body, Fence, Proof) && uint16(Fence.Revision) == Record.Version
				&& Record.Address == Proof.Source.Address.Key();
		}
		return ReadProjectionFence(Record.Body, Record.Facet == HostFacet, Fence) && uint16(Fence.Revision) == Record.Version;
	}

	bool NewerMergeFacet(const FRTSNetWorldRecord& Incoming, const FRTSNetWorldRecord& Pending)
	{
		FClearState Next, Previous;
		if (not ReadProjectionFence(Incoming.Body, Incoming.Facet == HostFacet, Next))
		{
			return false;
		}
		if (not ReadProjectionFence(Pending.Body, Pending.Facet == HostFacet, Previous))
		{
			return true;
		}
		// A repeated plain withdrawal of the same incarnation cannot discard its pending paid proof.
		if (Incoming.Facet == SourceFacet && Incoming.Body.Num() == ClearBytes && Pending.Body.Num() == PaidClearBytes
			&& Next.ConnectionGeneration == Previous.ConnectionGeneration && Next.Epoch == Previous.Epoch)
		{
			return false;
		}
		return Next.ConnectionGeneration == Previous.ConnectionGeneration ? int32(Next.Revision - Previous.Revision) > 0
			: int32(Next.ConnectionGeneration - Previous.ConnectionGeneration) > 0;
	}

	void PaidRetirement(AActor& Host, const FObjectKey SourceKey, const FPDMergeOrderGrant& Grant)
	{
		auto* Match = FRTSMatchStart::Find(Host.GetWorld());
		const auto* Channel = Match ? Match->Channel.Get() : nullptr;
		if (not Core::HasAuthority(Host) || not Channel || not IsCurrent(Match, *Channel)
			|| not Channel->GetIsHostSide() || not LiveRetirementChannel(*Match)
			|| not Grant.Connection || Grant.Connection != Match->Slots.Generation || not Grant.Request
			|| Grant.Driver != Viewer || Grant.Host.Get() != &Host || Grant.Owner != Core::Owner(Host)
			|| PaidHost(*Match, *Channel, Grant.HostAddress) != &Host)
		{
			return;
		}
		auto* Authority = Authorities.Find(Host.GetWorld());
		auto* View = Authority ? Authority->Views.Find(Channel) : nullptr;
		auto* Known = View && View->Connection == Grant.Connection ? View->Sources.Find(SourceKey) : nullptr;
		if (not Known || not Known->bEntitled || Known->Paid.IsSet() || Known->SourceBinding.Owner != Grant.Owner
			|| not SameRetirementSource(Known->SourceBinding.Address, Grant.SourceAddress))
		{
			return;
		}
		const auto Current = RetirementSourceBinding(*Match, Grant.SourceAddress);
		const auto* Binding = Current.IsSet() ? &Current.GetValue() : nullptr;
		if (not SourceNotReplaced(Known->SourceBinding, Binding))
		{
			return;
		}
		const auto& Latest = Binding ? Binding->Address : Known->SourceBinding.Address;
		if (Latest.Ownership < Grant.SourceAddress.Ownership || Latest.Capability < Grant.SourceAddress.Capability)
		{
			return;
		}
		if (Binding)
		{
			// Retain the checked resolver fence through removal. The sent projection keeps its own epoch.
			Known->SourceBinding.Address = Latest;
		}
		Known->Paid = FPaidRetirement{Grant.Request, Grant.SourceAddress, Grant.HostAddress};
	}

	void SourceChanged(ASquadController& Source)
	{
		auto* World = Source.GetWorld();
		if (World && Core::HasAuthority(Source) && Core::Pick(Source) == Crawler)
		{
			Prune(Authorities);
			Authorities.FindOrAdd(World).Sources.FindOrAdd(&Source).bDirty = true;
		}
	}

	void NoteSpring(AActor& Host, const FVector& Point, const uint32 Serial)
	{
		if (Core::HasAuthority(Host) && Serial && not Point.ContainsNaN())
		{
			if (auto* Authority = Authorities.Find(Host.GetWorld()))
			{
				if (auto* Input = Authority->Hosts.Find(&Host))
				{
					Input->Spring = {Point, Serial, Millis(Host.GetWorld()->GetTimeSeconds())};
				}
			}
		}
	}

	bool PrepareReplicationCut(ARTSNetStateChannel& Channel, const uint64 SimulationMs)
	{
		const auto* Authority = Authorities.Find(Channel.GetWorld());
		if (not Authority)
		{
			return true;
		}
		const auto HasLive = [](const auto& Pair) { return IsLive(Pair.Key.Get()); };
		if (not Algo::AnyOf(Authority->Hosts, HasLive) && not Algo::AnyOf(Authority->Sources, HasLive))
		{
			return true;
		}
		auto* Match = FRTSMatchStart::Find(Channel.GetWorld());
		if (not IsCurrent(Match, Channel) || not Match->Vision
			|| not FRTSVisionOrders::Sync(*Match->Vision, Match->Orders->Resolver, Channel))
		{
			return false;
		}
		Match->Vision->Refresh(*Channel.GetWorld(), SimulationMs, true);
		return true;
	}

	void FeedReplication(const ARTSNetStateChannel& Channel, FRTSNetHostWorldRecords& Records, const bool bBaseline)
	{
		auto* Authority = Authorities.Find(Channel.GetWorld());
		if (not Authority)
		{
			return;
		}
		const auto* Match = FRTSMatchStart::Find(Channel.GetWorld());
		if (not IsCurrent(Match, Channel) || not Channel.GetIsHostSide())
		{
			return;
		}
		Prune(Authority->Views);
		auto& View = Authority->Views.FindOrAdd(&Channel);
		if (View.Connection != Match->Slots.Generation)
		{
			View = FServerView();
			View.Connection = Match->Slots.Generation;
		}
		const uint32 Now = Millis(Channel.GetWorld()->GetTimeSeconds());
		TSet<FObjectKey> VisibleSources;
		TSet<FObjectKey> VisibleHosts;
		TSet<FObjectKey> ContactHosts;
		for (auto It = Authority->Sources.CreateIterator(); It; ++It)
		{
			auto* Source = It.Key().Get();
			if (not IsValid(Source) || Source->IsActorBeingDestroyed())
			{
				It.RemoveCurrent();
				continue;
			}
			const auto* Binding = HostBinding(*Match, Channel, Source);
			if (not Binding || not HostVisible(Source) || not Core::HasPermanentOrigin(*Source))
			{
				continue;
			}
			auto& Input = It.Value();
			if (Input.bDirty || Input.Owner != Binding->Owner)
			{
				if (not PDMerge::ReadSource(*Source, Input.State))
				{
					continue;
				}
				Input.Owner = Binding->Owner;
				Input.bDirty = false;
			}
			const auto& Snapshot = Input.State;
			FSourceView Filter;
			Filter.Header = {Binding->Key.Ownership, 0, Now};
			Filter.ConnectionGeneration = View.Connection;
			Filter.bSourceVisible = true;
			Filter.bCanControlSource = Controls(*Match, *Source, bBaseline);
			const auto Roster = HostRoster(Channel, *Source, View.Connection, Filter.bCanControlSource);
			auto* Host = Snapshot.Host.Get();
			if (const auto* HostKey = HostBinding(*Match, Channel, Host);
				HostKey && HostKey->Owner == Binding->Owner && HostVisible(Host)
				&& Authority->Hosts.Contains(Host) && Core::HasPermanentOrigin(*Host))
			{
				Filter.Host = HostKey->Key.Address;
				Filter.HostEpoch = HostKey->Key.Ownership;
				Filter.bHostVisible = true;
			}
			auto* Member = Snapshot.FeedingMember.Get();
			const auto* Slot = HostVisible(Member) ? Channel.GetHostSquads().FindEventSlot(*Member) : nullptr;
			if (Slot && Slot->SquadId == Roster.SquadId)
			{
				Filter.Member = *Slot;
				Filter.bMemberVisible = true;
			}
			FSourceState State;
			if (not ProjectSource(Snapshot, Filter, Roster, State))
			{
				continue;
			}
			const FObjectKey Identity(Source);
			// An enemy has only a visible live tell. Never advertise an idle or approaching enemy pack.
			if (not State.EligibilityFence && State.Phase == EPDMergePhase::None)
			{
				continue;
			}
			if (State.Phase == EPDMergePhase::Feeding)
			{
				ContactHosts.Add(FObjectKey(Host));
			}
			VisibleSources.Add(Identity);
			Send(Records, View, View.Sources, *Source, {Binding->Key.Address.Key(), SourceFacet}, State, Now, WriteSource);
			if (auto* Known = View.Sources.Find(Identity))
			{
				Known->SourceBinding = {Binding->Key, Identity, Binding->Owner};
				Known->bEntitled = State.EligibilityFence != 0;
				Known->Paid.Reset();
			}
		}
		ClearMissing(Records, View, View.Sources, VisibleSources, *Match, Channel, bBaseline);
		for (auto It = Authority->Hosts.CreateIterator(); It; ++It)
		{
			auto* Host = It.Key().Get();
			if (not IsValid(Host) || Host->IsActorBeingDestroyed())
			{
				It.RemoveCurrent();
				continue;
			}
			const auto* Binding = HostBinding(*Match, Channel, Host);
			FPDMergeSettings Settings;
			if (not Binding || not HostVisible(Host) || not Core::HasPermanentOrigin(*Host) || not GetSettings(*Host, Settings))
			{
				continue;
			}
			const FObjectKey Identity(Host);
			auto& Input = It.Value();
			const auto* Previous = View.Hosts.Find(Identity);
			if (not Previous || Previous->Epoch != Binding->Key.Ownership)
			{
				if (not PDMerge::Read(*Host, Input.State))
				{
					continue;
				}
				Input.Stamp = Now;
			}
			const bool bSharedSide = FRTSPlayers::AreAllied(Viewer, Binding->Owner);
			const auto& Spring = Input.Spring;
			const bool bSpring = Spring.Serial && Previous && Previous->Epoch == Binding->Key.Ownership
				&& Previous->VisibleSince < Spring.Stamp && (bSharedSide || GroundVisible(*Host, Spring.Point))
				&& CanPlayTransient(true, bBaseline, Spring.Stamp, Now);
			// Refresh growth and its clock together on the first natural clear. A later
			// timestamp-only update is deduplicated and cannot restore a missed Fan impact.
			uint32 End = CastDeadline(Input.State.Cast, Settings);
			if ((bSpring && Input.Stamp < Spring.Stamp) || Private::NeedsExpirySample(Input.Stamp, End, Now))
			{
				if (not PDMerge::Read(*Host, Input.State))
				{
					continue;
				}
				Input.Stamp = Now;
				End = CastDeadline(Input.State.Cast, Settings);
			}
			auto State = ProjectHost(Input, End, View.Connection, Binding->Key.Ownership, Now, ContactHosts.Contains(Identity));
			const bool bGroundVisible = not bSharedSide && State.CastSerial
				&& GroundVisible(*Host, State.Aim) && GroundVisible(*Host, State.Origin);
			Private::FilterGiftForViewer(State, bSharedSide, bGroundVisible);
			if (bSpring && State.Header.StampMs >= Spring.Stamp)
			{
				State.SpringSerial = Spring.Serial;
				State.SpringMs = Spring.Stamp;
				State.SpringPoint = Spring.Point;
			}
			State.bRoom = Controls(*Match, *Host, bBaseline);
			if (State.bRoom)
			{
				const auto* Intake = Core::Component(*Host);
				State.Reserved = IsValid(Intake) ? uint8(FMath::Clamp(Intake->ReservedPoints(), 0, Settings.Capacity - State.Paid)) : 0;
			}
			VisibleHosts.Add(Identity);
			Send(Records, View, View.Hosts, *Host, {Binding->Key.Address.Key(), HostFacet}, State, Now,
				[&Settings](const FHostState& Sample, TArray<uint8>& Bytes) { return WriteHost(Sample, Settings, Bytes); },
				State.SpringSerial);
		}
		ClearMissing(Records, View, View.Hosts, VisibleHosts, *Match, Channel, bBaseline);
	}
}

void PDMerge::Publish(AActor& Host, const FPDMergeSnapshot& State)
{
	using namespace PDMerge::Net;
	auto* World = Host.GetWorld();
	if (World && Core::HasAuthority(Host) && Core::HasPermanentOrigin(Host)
		&& (Core::Pick(Host) == Ram || Core::Pick(Host) == QuillWalker))
	{
		Prune(Authorities);
		auto& Input = Authorities.FindOrAdd(World).Hosts.FindOrAdd(&Host);
		Input.State = State;
		Input.Stamp = Millis(World->GetTimeSeconds());
	}
}

namespace PDMerge::Net
{
	namespace
	{
		const FReplica* Guest(const AActor& Actor, const FRTSMatchStart*& Match, const ARTSNetStateChannel*& Channel)
		{
			if (not FRTSNetRole::GetIsConnectedClient(Actor))
			{
				return nullptr;
			}
			Match = FRTSMatchStart::Find(Actor.GetWorld());
			Channel = Match ? Match->Channel.Get() : nullptr;
			if (not Channel || not IsCurrent(Match, *Channel) || (Match->Resume && Match->Resume->Blocked()))
			{
				return nullptr;
			}
			const auto* Replica = Replicas.Find(Channel);
			return Replica && not Replica->bWasBaseline && Replica->Connection == Match->Slots.Generation ? Replica : nullptr;
		}

		const FInstalled* FindActor(const FReplica& Replica, const AActor& Actor, FRTSNetFacetKey& OutKey)
		{
			const auto* Key = Replica.Actors.Find(FObjectKey(&Actor));
			const auto* Entry = Key ? Replica.Facets.Find(*Key) : nullptr;
			if (not Entry || Entry->Actor.Get() != &Actor)
			{
				return nullptr;
			}
			OutKey = *Key;
			return Entry;
		}

		bool VerifiedFacetVisibility(const FRTSMatchStart& Match, const FRTSNetFacetKey Key, AActor* Actor)
		{
			return GuestVisible(Actor) && (Key.Facet != HostFacet || (Match.Vision && Match.Vision->IsTrackedAndShown(*Actor)));
		}

		bool Usable(const FRTSMatchStart& Match, const ARTSNetStateChannel& Channel, const FRTSNetFacetKey Key,
		            const FInstalled& Entry, const bool bBaseline)
		{
			auto* Actor = Entry.Actor.Get();
			int32 Owner = INDEX_NONE;
			return not Entry.bClear && not Entry.bWithdrawn && (bBaseline || not Entry.bOccluded)
				&& Bound(Match, Channel, Key, Entry.Epoch, Actor, bBaseline, SourceSquadId(Entry.Source), &Owner)
				&& (Key.Facet != SourceFacet || Owner == Entry.Owner)
				&& (bBaseline || VerifiedFacetVisibility(Match, Key, Actor));
		}

		const FInstalled* MatchingHost(const FReplica& Replica, const FRTSMatchStart& Match,
		                              const ARTSNetStateChannel& Channel, const FSourceState& Source, const bool bBaseline)
		{
			const FRTSNetFacetKey Key{Source.Host.Key(), HostFacet};
			const auto* Entry = Replica.Facets.Find(Key);
			return Entry && Entry->Epoch == Source.HostEpoch && Entry->Host.bPermanentHost
				&& Usable(Match, Channel, Key, *Entry, bBaseline) ? Entry : nullptr;
		}

		struct FContact
		{
			ASquadUnit* Member = nullptr;
			Private::FGuestFeedKey Key;
		};

		FContact Contact(const FReplica& Replica, const FRTSMatchStart& Match, const ARTSNetStateChannel& Channel,
		                 const FRTSNetFacetKey Key, const FInstalled& Entry, const bool bBaseline)
		{
			const auto& Source = Entry.Source;
			if (Source.Phase != EPDMergePhase::Feeding || not Usable(Match, Channel, Key, Entry, bBaseline)
				|| not Channel.GetClientSquads().HasMergeRosterAnchor())
			{
				return {};
			}
			const auto* Host = MatchingHost(Replica, Match, Channel, Source, bBaseline);
			const uint32 SquadId = Source.FeedingMember.SquadId;
			if (not Host || Host->Owner != Entry.Owner || not Private::MatchesFeedWindow(Source, Host->Host)
				|| Channel.GetClientSquads().FindSquadActor(SquadId) != Entry.Actor.Get()
				|| (not bBaseline && Core::Owner(*Host->Actor.Get()) != Core::Owner(*Entry.Actor.Get()))
				|| not CanResolveMember(Source, Source.Host, Host->Epoch, Entry.Epoch, GuestRoster(Channel, SquadId, Replica.Connection)))
			{
				return {};
			}
			auto* Soldier = Puppet(Channel, Source.FeedingMember);
			if (not IsLive(Soldier) || (not bBaseline && not GuestVisible(Soldier)))
			{
				return {};
			}
			return {Soldier, {Key.Address, Entry.Epoch, uint32(Source.FeedingMember.ToUnitId().Value), Source.MemberGeneration}};
		}

		TOptional<uint32> Originals(const FReplica& Replica, const FRTSMatchStart& Match,
		                            const ARTSNetStateChannel& Channel, const FRTSNetFacetKey Key, const FInstalled& Entry)
		{
			const uint32 SquadId = Entry.Source.EligibilitySquadId;
			auto* Actor = Entry.Actor.Get();
			if (not SquadId || not Usable(Match, Channel, Key, Entry, false)
				|| not Channel.GetClientSquads().HasMergeRosterAnchor()
				|| Channel.GetClientSquads().FindSquadActor(SquadId) != Actor || not Controls(Match, *Actor, false))
			{
				return {};
			}
			return ResolveOriginals(Entry.Source, Entry.Epoch, GuestRoster(Channel, SquadId, Replica.Connection), true);
		}

		TOptional<uint32> VisibleOriginals(const FReplica& Replica, const FRTSMatchStart& Match,
		                                   const ARTSNetStateChannel& Channel, const FRTSNetFacetKey Key, const FInstalled& Entry)
		{
			const auto OriginalsAtFence = Originals(Replica, Match, Channel, Key, Entry);
			if (not OriginalsAtFence.IsSet())
			{
				return {};
			}
			uint32 Mask = 0;
			uint32 Remaining = OriginalsAtFence.GetValue();
			while (Remaining)
			{
				const uint8 Slot = uint8(FMath::CountTrailingZeros(Remaining));
				auto* Member = Puppet(Channel, {Entry.Source.EligibilitySquadId, Slot});
				if (GuestVisible(Member) && Member->GetIsHostDrivenPuppet()
					&& Member->GetSquadControllerChecked().Get() == Entry.Actor.Get()
					&& Core::Owner(*Member) == Core::Owner(*Entry.Actor.Get()))
				{
					Mask |= 1u << Slot;
				}
				Remaining &= Remaining - 1;
			}
			return Mask;
		}

		bool PermittedHostBinding(const FRTSMatchStart& Match, const ARTSNetStateChannel& Channel,
		                   const FRTSNetFacetKey Key, const FInstalled& Entry)
		{
			return Entry.Host.bRoom && Entry.Host.bPermanentHost && Usable(Match, Channel, Key, Entry, false)
				&& Controls(Match, *Entry.Actor.Get(), false);
		}

		bool PermittedRoom(const FRTSMatchStart& Match, const ARTSNetStateChannel& Channel,
		                   const FRTSNetFacetKey Key, const FInstalled& Entry)
		{
			if (not Private::HasPresentedHost(Entry.bShown, Entry.AppliedRevision, Entry.Revision)
				|| not PermittedHostBinding(Match, Channel, Key, Entry))
			{
				return false;
			}
			const auto* Component = Core::Component(*Entry.Actor.Get());
			return IsValid(Component) && Component->HasRemoteSnapshot() && Component->Read().Revision == Entry.CoreRevision;
		}

		bool RetirementRosterMatches(const ARTSNetStateChannel& Channel, const FInstalled& Known)
		{
			if (Known.Binding.Address.Kind != ERTSNetAddressKind::Map)
			{
				return true;
			}
			const auto& Squads = Channel.GetClientSquads();
			const uint32 SquadId = SourceSquadId(Known.Source);
			const auto* Row = Squads.GetRoster().FindSquad(SquadId);
			const auto* Actor = Squads.FindSquadActor(SquadId);
			return Squads.HasMergeRosterAnchor() && not Known.MapRosterName.IsNone()
				&& (not Actor || FObjectKey(Actor) == Known.Identity)
				&& (not Row || (Row->Key.bIsMapName && FName(*Row->Key.MapName) == Known.MapRosterName
					&& Row->OwningPlayer == Known.Owner));
		}

		TOptional<FPaidSourceBinding> GuestRetirementBinding(const FRTSMatchStart& Match, const ARTSNetStateChannel& Channel,
		                                                    const FInstalled& Known)
		{
			auto Current = RetirementSourceBinding(Match, Known.Binding);
			if (not Current.IsSet() || Known.Binding.Address.Kind != ERTSNetAddressKind::Map
				|| Current.GetValue().Owner != INDEX_NONE)
			{
				return Current;
			}
			const auto& Squads = Channel.GetClientSquads();
			const uint32 SquadId = SourceSquadId(Known.Source);
			const auto* Row = Squads.GetRoster().FindSquad(SquadId);
			if (not RetirementRosterMatches(Channel, Known))
			{
				return Current;
			}
			auto* Actor = Known.Actor.Get();
			if (Row && IsLive(Actor))
			{
				Current.GetValue().Owner = GuestSourceOwner(Channel, Known.Binding.Address, Actor, INDEX_NONE, SquadId);
			}
			else
			{
				// Retirement can remove the roster row first. This is only continuity of the last verified owner.
				Current.GetValue().Owner = Known.Owner;
			}
			return Current;
		}

		bool GuestPaidProof(const FRTSMatchStart& Match, const ARTSNetStateChannel& Channel, const FReplica& Replica,
		                    const FInstalled& Known, const FClearState& Fence, const FPaidRetirement& Proof, const bool bBaseline)
		{
			const auto* Slots = URTSPlayerStatesSubsystem::Match(Channel.GetWorld());
			auto* OldSource = Known.Actor.Get();
			const bool bLive = IsLive(OldSource);
			const bool bEntitled = not Known.bClear && not Known.bWithdrawn && not Known.bRetirementDenied
				&& Known.Source.EligibilityFence && RetirementRosterMatches(Channel, Known)
				&& CanKeepRetirementEntitlement(Slots && Slots->Controls(Viewer, Known.Owner), bLive, GuestVisible(OldSource));
			if (not bEntitled || not LiveRetirementChannel(Match))
			{
				return false;
			}
			const auto& Squads = Channel.GetClientSquads();
			const auto* Source = Channel.OrderActor(Proof.Source.Address);
			const auto Current = GuestRetirementBinding(Match, Channel, Known);
			const auto* RosterSource = Squads.FindSquadActor(Known.Source.EligibilitySquadId);
			if (not Squads.HasMergeRosterAnchor() || Known.Source.EligibilityFence < Squads.GetMergeAnchorGeneration()
				|| (Source && FObjectKey(Source) != Known.Identity) || (RosterSource && FObjectKey(RosterSource) != Known.Identity)
				|| (bLive && Core::Owner(*OldSource) != Known.Owner))
			{
				return false;
			}
			const FRTSNetFacetKey HostKey{Proof.Host.Address.Key(), HostFacet};
			const auto* Host = Replica.Facets.Find(HostKey);
			const auto* Binding = Match.Orders->Resolver.Bindings.Find(HostKey.Address);
			return Host && Binding && Binding->Owner == Known.Owner && PermittedHostBinding(Match, Channel, HostKey, *Host)
				&& CanNotifyPaidRetirement(Fence, Proof, Replica.Connection, {Known.Binding, Known.Identity, Known.Owner},
					Current.IsSet() ? &Current.GetValue() : nullptr, Binding->Key, Known.Revision,
					bEntitled, bBaseline || Replica.bWasBaseline);
		}

		FPDMergeSnapshot Present(const FInstalled& Entry, const FPDMergeSettings& Settings, const uint32 Now, const double Local)
		{
			const auto& State = Entry.Host;
			FPDMergeSnapshot Out;
			Out.Revision = Entry.CoreRevision;
			Out.Paid = State.Paid;
			const double Ripe = double(State.RipeMilliPoints) / RipeUnitsPerPoint;
			const double Elapsed = FMath::Max(0.0, (double(Now) - State.Header.StampMs) / 1000.0);
			Out.Ripe = float(FMath::Min(double(Out.Paid), Ripe + Elapsed / Core::GameSeconds(Settings.RipenSecondsPerPoint)));
			Out.bTrialSpent = State.bTrialSpent;
			Out.ReadySeconds = ProjectSeconds(State.ReadyMs, Now, Local);
			Out.FeedingMember = Entry.ShownMember;
			Out.FeedStartSeconds = Entry.FeedWindow.Start;
			Out.FeedEndSeconds = Entry.FeedWindow.Due;
			if (Entry.PresentedCast)
			{
				Out.Cast = {State.Shape, State.Origin, State.Aim, Entry.CastWindow.Start, Entry.PresentedCast};
			}
			return Out;
		}

		void Withdraw(FReplica& Replica, FInstalled& Entry)
		{
			if (auto* Actor = Entry.Actor.Get())
			{
				auto& Revision = Replica.Withdrawals.FindOrAdd(Actor);
				if (Entry.CoreRevision)
				{
					Revision = Entry.CoreRevision;
				}
			}
			Entry.bShown = false;
			Entry.ShownMember.Reset();
			Entry.FeedWindow = {};
			Entry.CastWindow = {};
			Entry.PresentedCast = 0;
		}

		void SetPresentationVisibility(FReplica& Replica, const FRTSMatchStart& Match, const ARTSNetStateChannel& Channel,
		                               const FRTSNetFacetKey Key, FInstalled& Entry, const bool bBaseline)
		{
			auto* Actor = Entry.Actor.Get();
			int32 Owner = INDEX_NONE;
			const bool bBound = Bound(Match, Channel, Key, Entry.Epoch, Actor, bBaseline, SourceSquadId(Entry.Source), &Owner)
				&& (Key.Facet != SourceFacet || Owner == Entry.Owner);
			const bool bVisible = bBaseline || VerifiedFacetVisibility(Match, Key, Actor);
			if (not bBaseline && bBound && not bVisible)
			{
				Entry.bOccluded = true;
			}
			const bool bVerifiedReveal = not bBaseline && bBound && bVisible;
			if (Private::CanPresentFacet(Entry.bWithdrawn, bBound, bVisible, not bBaseline && Entry.bOccluded, bVerifiedReveal))
			{
				if (bVerifiedReveal)
				{
					Entry.bOccluded = false;
				}
				return;
			}
			if (Entry.bShown)
			{
				Withdraw(Replica, Entry);
			}
		}

		void FlushWithdrawals(FReplica& Replica, const FRTSMatchStart* Match, const ARTSNetStateChannel& Channel,
		                      const bool bBaseline)
		{
			auto Withdrawals = MoveTemp(Replica.Withdrawals);
			for (const auto& Pair : Withdrawals)
			{
				auto* Actor = Pair.Key.Get();
				if (not IsValid(Actor) || Actor->IsActorBeingDestroyed())
				{
					continue;
				}
				FRTSNetFacetKey Key{};
				const auto* Replacement = FindActor(Replica, *Actor, Key);
				if (Match && Replacement && Usable(*Match, Channel, Key, *Replacement, bBaseline))
				{
					continue;
				}
				// Neither the old permission nor its contact can be observed by callbacks.
				if (Pair.Value)
				{
					FPDMergeSnapshot Empty;
					Empty.Revision = Pair.Value;
					PDMerge::ApplyRemote(*Actor, Empty, true);
				}
				if (auto* Live = Pair.Key.Get(); IsValid(Live) && not Live->IsActorBeingDestroyed())
				{
					PDMerge::SyncCard(*Live);
				}
				if (auto* Live = Pair.Key.Get(); not Pair.Value && IsValid(Live) && not Live->IsActorBeingDestroyed())
				{
					PDMerge::RefreshPanel(*Live);
				}
			}
		}

		bool RefreshCardState(FInstalled& Entry, const TOptional<uint32> Originals, const bool bRoom)
		{
			auto* Actor = Entry.Actor.Get();
			auto* Commands = IsValid(Actor) && not Actor->IsActorBeingDestroyed() ? Cast<ICommands>(Actor) : nullptr;
			const auto* Card = Commands ? Commands->GetIsValidCommandData() : nullptr;
			const auto Identity = IsValid(Card) ? FObjectKey(Card) : FObjectKey();
			const uint32 Fence = Originals.IsSet() ? Entry.Source.EligibilityFence : 0;
			return Entry.Card.Update(Identity, Originals, Fence, bRoom) && IsValid(Card);
		}

		void LogUnresolved(const FRTSNetFacetKey Key, const FClearState& Fence, const TCHAR* Reason, const bool bBaseline)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("PDMerge unresolved waiting for change address=%llu facet=%u connection=%u epoch=%u revision=%u baseline=%d reason=%s"),
				static_cast<unsigned long long>(Key.Address), uint32(Key.Facet), Fence.ConnectionGeneration,
				Fence.Epoch, Fence.Revision, int32(bBaseline), Reason);
		}

		void RefreshSourcePanel(FInstalled& Entry, ASquadController& Source)
		{
			FSourcePanelView Panel;
			FPDMergeSourceSnapshot State;
			if (PDMerge::ReadSource(Source, State))
			{
				Panel = {FObjectKey(State.Host.Get()), FObjectKey(State.FeedingMember.Get()),
					Entry.Source.PhaseStartMs, Entry.Source.PhaseDueMs, State.Phase, State.ClosedMembers, true};
			}
			if (not (Entry.Panel == Panel))
			{
				Entry.Panel = Panel;
				PDMerge::RefreshPanel(Source);
			}
		}
	}

	static bool TryInstallReplication(const ARTSNetStateChannel& Channel, const FRTSNetWorldRecord& Record, AActor* Actor,
	                                  const bool bGone, const bool bBaseline,
	                                  const TCHAR*& WaitReason)
	{
		const auto* Match = FRTSMatchStart::Find(Channel.GetWorld());
		if (Channel.GetIsHostSide())
		{
			return true;
		}
		if (not IsCurrent(Match, Channel))
		{
			WaitReason = TEXT("channel");
			return false;
		}
		const FRTSNetFacetKey Key{Record.Address, Record.Facet};
		auto* Replica = Replicas.Find(&Channel);
		auto* Previous = Replica && Replica->Connection == Match->Slots.Generation ? Replica->Facets.Find(Key) : nullptr;
		FClearState Fence;
		if (not ReadProjectionFence(Record.Body, Key.Facet == HostFacet, Fence) || Fence.ConnectionGeneration != Match->Slots.Generation)
		{
			return true;
		}
		const uint32 Connection = Fence.ConnectionGeneration;
		FInstalled Next;
		Next.Revision = Fence.Revision;
		Next.Epoch = Fence.Epoch;
		const bool bPaid = Key.Facet == SourceFacet && Record.Body.Num() == PaidClearBytes;
		Next.bClear = bPaid || Record.Body.Num() == ClearBytes;
		if (Next.bClear)
		{
			Next.Clear = Fence;
			if (bPaid)
			{
				FPaidRetirement Proof;
				if (not ReadPaidClear(Record.Body, Next.Clear, Proof))
				{
					return true;
				}
				Next.Paid = Proof;
			}
		}
		else if (Key.Facet == SourceFacet)
		{
			if (not ReadSource(Record.Body, Next.Source))
			{
				return true;
			}
		}
		else
		{
			if (not IsLive(Actor))
			{
				WaitReason = TEXT("actor");
				return false;
			}
			FPDMergeSettings Settings;
			if (not GetSettings(*Actor, Settings))
			{
				WaitReason = TEXT("catalogue");
				return false;
			}
			if (not ReadHost(Record.Body, Settings, Next.Host))
			{
				return true;
			}
		}
		const auto* Binding = Match->Orders->Resolver.Bindings.Find(Key.Address);
		const uint32 BoundEpoch = Binding ? Binding->Key.Ownership : 0;
		const bool bKnownPaidSource = Next.Paid.IsSet() && Previous && not Previous->bClear
			&& SameRetirementSource(Previous->Binding, Next.Paid.GetValue().Source);
		// A coalesced source projection can disappear before its newer fence was observed. Withdraw the old view
		// if the terminal clear still names that source. Selection below independently requires a verified fence.
		const bool bClearsKnown = Next.bClear && Previous && (Next.Epoch == Previous->Epoch
			|| (not Binding && bKnownPaidSource && Next.Epoch >= Previous->Binding.Ownership));
		if (not bClearsKnown && not BoundEpoch)
		{
			WaitReason = TEXT("order_binding");
			return Next.bClear;
		}
		const uint32 PreviousRevision = Previous && (Previous->Epoch == Next.Epoch || bKnownPaidSource) ? Previous->Revision : 0;
		if (not AcceptProjection(Connection, Next.Epoch, Next.Revision, Match->Slots.Generation,
			bClearsKnown ? Next.Epoch : BoundEpoch, PreviousRevision))
		{
			// Ownership publication is the binding fence. A later ownership row may still be in flight.
			WaitReason = TEXT("order_epoch");
			return bClearsKnown || BoundEpoch == Next.Epoch || int32(Next.Epoch - BoundEpoch) < 0;
		}
		if (not Next.bClear)
		{
			if (bGone)
			{
				WaitReason = TEXT("actor_gone");
				return false;
			}
			if (not IsValid(Actor) && Key.Facet == SourceFacet && Binding->Key.Address.Kind == ERTSNetAddressKind::Map)
			{
				Actor = Channel.OrderActor(Binding->Key.Address);
			}
			if (not IsLive(Actor))
			{
				WaitReason = TEXT("actor");
				return false;
			}
			if (Key.Facet == SourceFacet && (not Actor->IsA<ASquadController>() || Core::Pick(*Actor) != Crawler))
			{
				return true;
			}
			if (not Bound(*Match, Channel, Key, Next.Epoch, Actor, bBaseline, SourceSquadId(Next.Source), &Next.Owner))
			{
				WaitReason = Key.Facet == SourceFacet ? TEXT("source_roster_owner") : TEXT("host_binding");
				return false;
			}
			Next.Actor = Actor;
			Next.Binding = Binding->Key;
			Next.Identity = FObjectKey(Actor);
			if (Key.Facet == SourceFacet && Binding->Key.Address.Kind == ERTSNetAddressKind::Map)
			{
				Next.MapRosterName = Actor->GetFName();
			}
		}
		const bool bNotifyRetirement = Next.Paid.IsSet() && Previous
			&& GuestPaidProof(*Match, Channel, *Replica, *Previous, Fence, Next.Paid.GetValue(), bBaseline);
		const FPaidRetirement Notice = bNotifyRetirement ? Next.Paid.GetValue() : FPaidRetirement();
		if (Previous)
		{
			if (Previous->Epoch == Next.Epoch && (Previous->bClear || Next.bClear || Previous->Actor == Next.Actor))
			{
				Next.Cues = Previous->Cues;
			}
			if (Next.bClear || Previous->Epoch != Next.Epoch || Previous->Actor != Next.Actor || Previous->bWithdrawn)
			{
				if (auto* OldActor = Previous->Actor.Get())
				{
					const FObjectKey Identity(OldActor);
					const auto* Indexed = Replica->Actors.Find(Identity);
					if (Indexed && *Indexed == Key)
					{
						Replica->Actors.Remove(Identity);
					}
				}
				Previous->bWithdrawn = true;
				Withdraw(*Replica, *Previous);
			}
			else
			{
				Next.AppliedRevision = Previous->AppliedRevision;
				Next.CoreRevision = Previous->CoreRevision;
				Next.Card = Previous->Card;
				Next.Panel = Previous->Panel;
				Next.FeedKey = Previous->FeedKey;
				Next.FeedWindow = Previous->FeedWindow;
				Next.CastWindow = Previous->CastWindow;
				Next.PresentedCast = Previous->PresentedCast;
				Next.ShownMember = Previous->ShownMember;
				Next.bShown = Previous->bShown;
				Next.bOccluded = Previous->bOccluded;
			}
		}
		if (not Replica || Replica->Connection != Connection)
		{
			Prune(Replicas);
			Replica = &Replicas.FindOrAdd(&Channel);
			Replica->Actors.Reset();
			for (auto& Pair : Replica->Facets)
			{
				Withdraw(*Replica, Pair.Value);
			}
			Replica->Facets.Reset();
			Replica->Waiting.Reset();
			Replica->World = FObjectKey(Channel.GetWorld());
			Replica->CutMs = 0;
			Replica->bWasBaseline = false;
			Replica->Connection = Connection;
		}
		if (auto* Live = Next.Actor.Get())
		{
			const FObjectKey Identity(Live);
			if (const auto* OldKey = Replica->Actors.Find(Identity); OldKey && not (*OldKey == Key))
			{
				if (auto* Old = Replica->Facets.Find(*OldKey))
				{
					Old->bWithdrawn = true;
					Withdraw(*Replica, *Old);
				}
			}
			Replica->Actors.Add(Identity, Key);
			if (const auto* OldRevision = Replica->Withdrawals.Find(Live); OldRevision && *OldRevision)
			{
				Next.CoreRevision = *OldRevision;
			}
		}
		Replica->Facets.Add(Key, MoveTemp(Next));
#if RTS_WITH_MAP_TESTS
		TraceProjection(false, Key, Fence.Revision, Record.Body);
#endif
		if (bNotifyRetirement)
		{
			PDMergeUI::NoteGuestRetirement(*Channel.GetWorld(), Connection, Notice.Request, Notice.Source, Notice.Host);
		}
		return true;
	}

	static bool Playing(const FRTSMatchStart& Match, const UWorld& World, const bool bBaseline)
	{
		return not bBaseline && Match.bReleased && World.HasBegunPlay() && not World.IsPaused()
			&& (not Match.Resume || (not Match.Resume->Blocked() && not Match.Resume->bAwaitingRights));
	}

	bool InstallReplication(const ARTSNetStateChannel& Channel, const FRTSNetWorldRecord& Record, AActor* Actor,
	                        const bool bGone, const bool bBaseline)
	{
		const FRTSNetFacetKey Key{Record.Address, Record.Facet};
		FClearState Fence;
		if (not ValidMergeFacet(Record) || not ReadProjectionFence(Record.Body, Key.Facet == HostFacet, Fence))
		{
			return true;
		}
		const auto* Match = FRTSMatchStart::Find(Channel.GetWorld());
		if (not IsCurrent(Match, Channel))
		{
			return false;
		}
		if (Match->Slots.Generation != Fence.ConnectionGeneration)
		{
			return true;
		}
		auto* Replica = Replicas.Find(&Channel);
		auto* Wait = Replica && Replica->Connection == Fence.ConnectionGeneration ? Replica->Waiting.Find(Key) : nullptr;
		const auto* Binding = Match->Orders->Resolver.Bindings.Find(Key.Address);
		const auto Stamp = [&]()
		{
			FBindingWait Out;
			Out.Revision = Fence.Revision;
			Out.Epoch = Binding ? Binding->Key.Ownership : 0;
			Out.Owner = Binding ? Binding->Owner : INDEX_NONE;
			if (Key.Facet == SourceFacet)
			{
				const auto& Squads = Channel.GetClientSquads();
				Out.Roster = Squads.GetRosterGeneration();
				Out.Anchor = Squads.GetMergeAnchorGeneration();
				FSourceState Source;
				if (ReadSource(Record.Body, Source) && SourceSquadId(Source))
				{
					Out.Squad = FObjectKey(Squads.FindSquadActor(SourceSquadId(Source)));
				}
			}
			auto* BoundActor = Binding ? Channel.OrderActor(Binding->Key.Address) : nullptr;
			Out.OrderActor = FObjectKey(BoundActor);
			Out.Target = FObjectKey(Actor);
			const auto* Candidate = IsValid(Actor) ? Actor : BoundActor;
			Out.ActorOwner = IsValid(Candidate) ? Core::Owner(*Candidate) : INDEX_NONE;
			Out.bGone = bGone;
			return Out;
		};
		// The reliable queue still owns the body and coalesces later revisions. Do not retry
		// decoding or applying a dormant record until a dependency changes or ReadyWorld runs.
		if (Wait && Wait->Clock.Sleeping())
		{
			const auto Now = Stamp();
			const bool bChanged = Wait->Revision != Now.Revision || Wait->Epoch != Now.Epoch || Wait->Roster != Now.Roster
				|| Wait->Anchor != Now.Anchor || Wait->Squad != Now.Squad
				|| Wait->Owner != Now.Owner || Wait->ActorOwner != Now.ActorOwner || Wait->Target != Now.Target
				|| Wait->OrderActor != Now.OrderActor || Wait->bGone != Now.bGone;
			if (not Wait->Clock.Retry(bBaseline, bChanged))
			{
				return false;
			}
			if (bChanged)
			{
				// Changes in the roster wake one attempt. Only a newer row starts a fresh warning budget.
				const auto Clock = Wait->Clock;
				const bool bSame = Wait->Revision == Now.Revision;
				*Wait = Now;
				if (bSame)
				{
					Wait->Clock = Clock;
				}
			}
		}
		const TCHAR* WaitReason = TEXT("binding");
		if (TryInstallReplication(Channel, Record, Actor, bGone, bBaseline, WaitReason))
		{
			if (auto* Current = Replicas.Find(&Channel))
			{
				Current->Waiting.Remove(Key);
			}
			return true;
		}
		if (not Playing(*Match, *Channel.GetWorld(), bBaseline))
		{
			return false;
		}
		if (not Replica)
		{
			Replica = &Replicas.FindOrAdd(&Channel);
			Replica->World = FObjectKey(Channel.GetWorld());
			Replica->Connection = Fence.ConnectionGeneration;
		}
		if (Replica->Connection == Fence.ConnectionGeneration)
		{
			auto& Pending = Replica->Waiting.FindOrAdd(Key);
			if (Pending.Revision != Fence.Revision)
			{
				Pending = Stamp();
			}
			if (Pending.Clock.Miss(true, GFrameCounter, Channel.GetWorld()->GetDeltaSeconds()))
			{
				const auto Clock = Pending.Clock;
				Pending = Stamp();
				Pending.Clock = Clock;
				LogUnresolved(Key, Fence, WaitReason, false);
			}
		}
		return false;
	}

	void ReconcileReplication(const ARTSNetStateChannel& Channel, const bool bBaseline)
	{
		auto* Replica = Replicas.Find(&Channel);
		if (not Replica)
		{
			return;
		}
		const auto* Match = FRTSMatchStart::Find(Channel.GetWorld());
		if (not IsCurrent(Match, Channel) || Replica->Connection != Match->Slots.Generation)
		{
			Replica->Actors.Reset();
			for (auto& Pair : Replica->Facets)
			{
				if (Pair.Value.bShown)
				{
					Withdraw(*Replica, Pair.Value);
				}
			}
			FlushWithdrawals(*Replica, nullptr, Channel, bBaseline);
			if (not IsCurrent(Match, Channel))
			{
				Replicas.Remove(&Channel);
			}
			return;
		}
		const uint32 Sample = HostNow(*Match, Channel, bBaseline);
		if (bBaseline)
		{
			Replica->CutMs = Sample;
		}
		const uint32 Now = FMath::Max(Sample, Replica->CutMs);
		const double Local = Channel.GetWorld()->GetTimeSeconds();
		const bool bRebase = Replica->bWasBaseline != bBaseline;
		Replica->bWasBaseline = bBaseline;
		const bool bSuppressCues = bBaseline || bRebase || Channel.GetWorld()->IsPaused();
		const bool bCardsBlocked = bBaseline || (Match->Resume && Match->Resume->Blocked());
		const auto* Slots = URTSPlayerStatesSubsystem::Match(Channel.GetWorld());
		// Invalidate every obscured binding before checking either end of a contact or calling into Core.
		for (auto It = Replica->Facets.CreateIterator(); It; ++It)
		{
			auto& Entry = It.Value();
			if (Entry.bClear)
			{
				if (not bBaseline && not Match->Orders->Resolver.Bindings.Contains(It.Key().Address))
				{
					It.RemoveCurrent();
				}
				continue;
			}
			SetPresentationVisibility(*Replica, *Match, Channel, It.Key(), Entry, bBaseline);
			if (not bBaseline && not Entry.bWithdrawn && It.Key().Facet == SourceFacet)
			{
				// Watch the same identity across ordinary roster stamps. Missing rows do not create a new entitlement.
				const auto Current = GuestRetirementBinding(*Match, Channel, Entry);
				const auto* Binding = Current.IsSet() ? &Current.GetValue() : nullptr;
				auto* Source = Entry.Actor.Get();
				const auto* Resolved = Binding ? Channel.OrderActor(Binding->Address.Address) : nullptr;
				const bool bLive = IsLive(Source);
				const bool bControlled = Slots && Slots->Controls(Viewer, Entry.Owner);
				Entry.bRetirementDenied |= not CanKeepRetirementEntitlement(bControlled, bLive, GuestVisible(Source))
					|| (Channel.GetClientSquads().HasMergeRosterAnchor() && not RetirementRosterMatches(Channel, Entry))
					|| not SourceNotReplaced({Entry.Binding, Entry.Identity, Entry.Owner}, Binding)
					|| (Resolved && FObjectKey(Resolved) != Entry.Identity)
					|| (bLive && Core::Owner(*Source) != Entry.Owner);
				if (Binding && not Entry.bRetirementDenied)
				{
					Entry.Binding = Binding->Address;
				}
			}
		}

		TMap<uint64, FContact> Donors;
		for (auto& Pair : Replica->Facets)
		{
			auto& Entry = Pair.Value;
			if (Pair.Key.Facet != SourceFacet || not Usable(*Match, Channel, Pair.Key, Entry, bBaseline))
			{
				continue;
			}
			Entry.bShown = true;
			if (Entry.Source.PhaseDueMs > Now)
			{
				const auto Link = Contact(*Replica, *Match, Channel, Pair.Key, Entry, bBaseline);
				if (Link.Member)
				{
					auto& Current = Donors.FindOrAdd(Entry.Source.Host.Key());
					// Ambiguous halves cannot supply a donor. A later matching replacement resolves the link.
					if (not Current.Key.Source)
					{
						Current = Link;
					}
					else
					{
						Current.Member = nullptr;
					}
				}
			}
		}

		for (auto& Pair : Replica->Facets)
		{
			auto& Entry = Pair.Value;
			if (Pair.Key.Facet != HostFacet || not Usable(*Match, Channel, Pair.Key, Entry, bBaseline))
			{
				continue;
			}
			auto* Actor = Entry.Actor.Get();
			const auto Link = Donors.FindRef(Pair.Key.Address);
			const bool bHasFeed = Link.Member != nullptr;
			const bool bLinkChanged = Entry.ShownMember.Get() != Link.Member || not (Entry.FeedKey == Link.Key);
			const bool bNewWire = Entry.AppliedRevision != Entry.Revision;
			const bool bPresent = not Entry.bShown || bNewWire || bLinkChanged || bRebase;
			const bool bRoom = not bCardsBlocked && PermittedRoom(*Match, Channel, Pair.Key, Entry);
			if (not bPresent)
			{
				if (RefreshCardState(Entry, {}, bRoom))
				{
					PDMerge::SyncCard(*Actor);
				}
				continue;
			}
			// Keep the decoded revision while the source and its live slot catch up. A newer clear or
			// replacement wins. Expired contact can never block durable growth or replay a lunge.
			if (not Entry.ContactWait.Retry(bBaseline, bHasFeed || Now >= Entry.Host.FeedDueMs))
			{
				continue;
			}
			FPDMergeSettings Settings;
			const bool bSettings = GetSettings(*Actor, Settings);
			if (not bSettings || (bNewWire && not Private::TryAdvanceHost(Entry.Host, Now, bHasFeed, Entry.AppliedRevision)))
			{
				if (Entry.ContactWait.Miss(Playing(*Match, *Channel.GetWorld(), bBaseline), GFrameCounter, Channel.GetWorld()->GetDeltaSeconds()))
				{
					LogUnresolved(Pair.Key, {Replica->Connection, Entry.Epoch, Entry.Revision},
						bSettings ? TEXT("contact") : TEXT("catalogue"), bBaseline);
				}
				else if (RefreshCardState(Entry, {}, bRoom))
				{
					PDMerge::SyncCard(*Actor);
				}
				continue;
			}
			const auto& State = Entry.Host;
			const bool bRebinding = bLinkChanged && (Entry.FeedKey.Source || not bNewWire);
			const auto Cues = Entry.Cues.Observe(State, Now, Entry.bShown, bSuppressCues || bRebinding || not bNewWire, bHasFeed);
			Entry.FeedWindow.Bind(State.FeedStartMs, bHasFeed ? State.FeedDueMs : 0, Now, Local, bRebase || bLinkChanged);
			const uint32 Cast = State.CastEndMs > Now ? State.CastSerial : 0;
			Entry.CastWindow.Bind(State.CastStartMs, Cast ? State.CastEndMs : 0, Now, Local, bRebase || Cast != Entry.PresentedCast);
			Entry.PresentedCast = Cast;
			Entry.ShownMember = Link.Member;
			Entry.FeedKey = Link.Key;
			if (not Entry.CoreRevision)
			{
				const auto* Component = Core::Component(*Actor);
				if (IsValid(Component) && Component->HasRemoteSnapshot())
				{
					Entry.CoreRevision = Component->Read().Revision;
				}
			}
			Entry.CoreRevision = Private::PresentationRevision(Entry.Revision, Entry.CoreRevision, bNewWire);
			Entry.bShown = true;
			if (Cues.bSpring)
			{
				PDMerge::ShowTrigger(*Actor, State.SpringPoint, State.SpringSerial);
			}
			if (auto* Live = Entry.Actor.Get(); IsValid(Live) && not Live->IsActorBeingDestroyed())
			{
				const FPDMergeSnapshot Presented = Present(Entry, Settings, Now, Local);
#if RTS_WITH_MAP_TESTS
				const TWeakObjectPtr<AActor> PresentedHost(Live);
#endif
				PDMerge::ApplyRemote(*Live, Presented, not Cues.bAnimate);
#if RTS_WITH_MAP_TESTS
				if (const AActor* ValidHost = PresentedHost.Get(); not bBaseline && IsValid(ValidHost) && not ValidHost->IsActorBeingDestroyed())
				{
					UPDMergePair::ObserveGuestPresentation(Channel, *ValidHost, Presented);
				}
#endif
				RefreshCardState(Entry, {}, not bCardsBlocked && PermittedRoom(*Match, Channel, Pair.Key, Entry));
			}
		}

		FlushWithdrawals(*Replica, Match, Channel, bBaseline);
		// A source card has no Core ApplyRemote call. Refresh only when the permitted originals or card change.
		for (auto& Pair : Replica->Facets)
		{
			auto& Entry = Pair.Value;
			if (Pair.Key.Facet != SourceFacet || not Usable(*Match, Channel, Pair.Key, Entry, bBaseline))
			{
				continue;
			}
			const auto Shown = bCardsBlocked ? TOptional<uint32>() : VisibleOriginals(*Replica, *Match, Channel, Pair.Key, Entry);
			if (RefreshCardState(Entry, Shown, false))
			{
				PDMerge::SyncCard(*Entry.Actor.Get());
			}
			if (auto* Source = Cast<ASquadController>(Entry.Actor.Get()))
			{
				RefreshSourcePanel(Entry, *Source);
			}
		}
	}

	bool ReadInstalledMergeFacet(const ARTSNetStateChannel& Channel, FRTSNetWorldRecord& Record)
	{
		const auto* Match = FRTSMatchStart::Find(Channel.GetWorld());
		const auto* Replica = Replicas.Find(&Channel);
		const FRTSNetFacetKey Key{Record.Address, Record.Facet};
		const auto* Entry = Replica ? Replica->Facets.Find(Key) : nullptr;
		// A paused row carries its full fence. A live pair observer may query by the local presentation revision.
		FClearState Expected;
		const bool bCanonical = not Record.Body.IsEmpty();
		if (bCanonical && not ReadProjectionFence(Record.Body, Key.Facet == HostFacet, Expected))
		{
			return false;
		}
		if (not IsCurrent(Match, Channel) || not Entry || Replica->Connection != Match->Slots.Generation
			|| (bCanonical ? not Private::MatchesCanonicalFence(Expected, Replica->Connection, Entry->Epoch, Entry->Revision)
				|| uint16(Entry->Revision) != Record.Version
				: uint16(Entry->Revision) != Record.Version && (Key.Facet != HostFacet || uint16(Entry->CoreRevision) != Record.Version)))
		{
			if (bCanonical)
			{
				LogUnresolved(Key, Expected, TEXT("readback_fence"), true);
			}
			return false;
		}
		if (Entry->bClear)
		{
			return Entry->Paid.IsSet() ? WritePaidClear(Entry->Clear, Entry->Paid.GetValue(), Record.Body)
				: WriteClear(Entry->Clear, Record.Body);
		}
		if (not Usable(*Match, Channel, Key, *Entry, true) || (Key.Facet == HostFacet && Entry->AppliedRevision != Entry->Revision))
		{
			if (bCanonical)
			{
				LogUnresolved(Key, Expected, TEXT("readback_presentation"), true);
			}
			return false;
		}
		if (Key.Facet == SourceFacet)
		{
			const auto& Source = Entry->Source;
			if (Source.EligibilityFence)
			{
				const auto& Squads = Channel.GetClientSquads();
				const auto Gate = GuestRoster(Channel, Source.EligibilitySquadId, Replica->Connection);
				const auto BoundMask = ResolveOriginals(Source, Entry->Epoch, Gate, true);
				if (not Squads.HasMergeRosterAnchor() || Squads.FindSquadActor(Source.EligibilitySquadId) != Entry->Actor.Get()
					|| not BoundMask.IsSet() || BoundMask.GetValue() != Source.EligibleMask)
				{
					if (bCanonical)
					{
						LogUnresolved(Key, Expected, TEXT("readback_roster"), true);
					}
					return false;
				}
			}
			if ((Source.Phase != EPDMergePhase::None && not MatchingHost(*Replica, *Match, Channel, Source, true))
				|| (Source.Phase == EPDMergePhase::Feeding && not Contact(*Replica, *Match, Channel, Key, *Entry, true).Member))
			{
				if (bCanonical)
				{
					LogUnresolved(Key, Expected, TEXT("readback_contact"), true);
				}
				return false;
			}
			return WriteSource(Source, Record.Body);
		}
		auto* Actor = Entry->Actor.Get();
		const auto* Component = Actor ? Core::Component(*Actor) : nullptr;
		FPDMergeSettings Settings;
		const bool bWritten = IsValid(Component) && Component->HasRemoteSnapshot() && Component->Read().Revision == Entry->CoreRevision
			&& GetSettings(*Actor, Settings) && WriteHost(Entry->Host, Settings, Record.Body);
		if (bCanonical && not bWritten)
		{
			LogUnresolved(Key, Expected, TEXT("readback_component"), true);
		}
		return bWritten;
	}

	bool ReadGuestSource(const ASquadController& Source, FPDMergeSourceSnapshot& Out)
	{
		Out = {};
		const FRTSMatchStart* Match = nullptr;
		const ARTSNetStateChannel* Channel = nullptr;
		const auto* Replica = Guest(Source, Match, Channel);
		FRTSNetFacetKey Key{};
		const auto* Entry = Replica ? FindActor(*Replica, Source, Key) : nullptr;
		if (not Entry || Key.Facet != SourceFacet || not Usable(*Match, *Channel, Key, *Entry, false))
		{
			return false;
		}
		const bool bOriginal = Originals(*Replica, *Match, *Channel, Key, *Entry).IsSet();
		const auto& State = Entry->Source;
		if (State.Phase == EPDMergePhase::None)
		{
			Out.ClosedMembers = bOriginal ? State.ClosedMembers : 0;
			return bOriginal;
		}
		const auto* Host = MatchingHost(*Replica, *Match, *Channel, State, false);
		if (not Host || Core::Owner(*Host->Actor.Get()) != Core::Owner(Source) || (not bOriginal && State.Phase != EPDMergePhase::Feeding))
		{
			return false;
		}
		const uint32 Now = FMath::Max(HostNow(*Match, *Channel, false), Replica->CutMs);
		if (State.PhaseDueMs && State.PhaseDueMs <= Now)
		{
			return false;
		}
		if (State.Phase == EPDMergePhase::Feeding)
		{
			const auto Link = Contact(*Replica, *Match, *Channel, Key, *Entry, false);
			if (not Link.Member || Host->ShownMember.Get() != Link.Member || not (Host->FeedKey == Link.Key)
				|| Host->FeedWindow.StartMs != State.PhaseStartMs || Host->FeedWindow.DueMs != State.PhaseDueMs)
			{
				return false;
			}
			Out.FeedingMember = Link.Member;
			Out.PhaseStartSeconds = Host->FeedWindow.Start;
			Out.PhaseDueSeconds = Host->FeedWindow.Due;
		}
		else
		{
			const double Local = Source.GetWorld()->GetTimeSeconds();
			Out.PhaseStartSeconds = ProjectSeconds(State.PhaseStartMs, Now, Local);
			Out.PhaseDueSeconds = ProjectSeconds(State.PhaseDueMs, Now, Local);
		}
		Out.ClosedMembers = bOriginal ? State.ClosedMembers : 0;
		Out.Host = Host->Actor;
		Out.Phase = State.Phase;
		return true;
	}

	bool IsGuestOriginal(const AActor& Actor)
	{
		const FRTSMatchStart* Match = nullptr;
		const ARTSNetStateChannel* Channel = nullptr;
		const auto* Replica = Guest(Actor, Match, Channel);
		if (not Replica || not GuestVisible(const_cast<AActor*>(&Actor)))
		{
			return false;
		}
		FRTSNetFacetKey Key{};
		if (const auto* Entry = FindActor(*Replica, Actor, Key))
		{
			return Key.Facet == HostFacet ? PermittedHostBinding(*Match, *Channel, Key, *Entry)
				: Originals(*Replica, *Match, *Channel, Key, *Entry).IsSet();
		}
		const auto* Member = Cast<ASquadUnit>(&Actor);
		const auto* Source = Member && Member->GetIsHostDrivenPuppet() ? Member->GetSquadControllerChecked().Get() : nullptr;
		const auto* Entry = Source ? FindActor(*Replica, *Source, Key) : nullptr;
		if (not Entry || Key.Facet != SourceFacet || Core::Owner(Actor) != Core::Owner(*Source))
		{
			return false;
		}
		uint32 Slots = Originals(*Replica, *Match, *Channel, Key, *Entry).Get(0u);
		while (Slots)
		{
			const uint8 Slot = uint8(FMath::CountTrailingZeros(Slots));
			if (Puppet(*Channel, {Entry->Source.EligibilitySquadId, Slot}) == Member)
			{
				return true;
			}
			Slots &= Slots - 1;
		}
		return false;
	}

	bool ReadGuestRoom(const AActor& Host, int32& OutReserved)
	{
		OutReserved = 0;
		const FRTSMatchStart* Match = nullptr;
		const ARTSNetStateChannel* Channel = nullptr;
		const auto* Replica = Guest(Host, Match, Channel);
		FRTSNetFacetKey Key{};
		const auto* Entry = Replica ? FindActor(*Replica, Host, Key) : nullptr;
		if (not Entry || Key.Facet != HostFacet || not PermittedRoom(*Match, *Channel, Key, *Entry))
		{
			return false;
		}
		OutReserved = Entry->Host.Reserved;
		return true;
	}
}
