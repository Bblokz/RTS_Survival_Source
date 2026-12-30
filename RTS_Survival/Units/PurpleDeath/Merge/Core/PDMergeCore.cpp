#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"

#include "Engine/World.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeSubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PDMerge
{
	namespace
	{
		bool ReadPermittedSource(const ASquadController& Source, FPDMergeSourceSnapshot& OutSnapshot)
		{
			FPDMergeSourceSnapshot Projected;
			if (Core::Pick(Source) != Crawler || Source.IsActorBeingDestroyed() || not Net::ReadGuestSource(Source, Projected))
			{
				return false;
			}
			const AActor* Host = Projected.Host.Get();
			const uint8 HostPick = IsValid(Host) ? Core::Pick(*Host) : 0;
			const bool bHostPermitted = (HostPick == Ram || HostPick == QuillWalker) && not Host->IsActorBeingDestroyed()
				&& Host->GetWorld() == Source.GetWorld() && Core::Owner(*Host) == Core::Owner(Source);
			const ASquadUnit* Member = Projected.FeedingMember.Get();
			const bool bMemberPermitted = IsValid(Member) && not Member->IsActorBeingDestroyed()
				&& Member->GetIsHostDrivenPuppet() && Source.GetSquadUnitsForNetRoster().Contains(Member);
			Core::FilterGuestSource(Projected, bHostPermitted, bMemberPermitted);
			OutSnapshot = Projected;
			return true;
		}
	}

	bool GetSettings(const AActor& Host, FPDMergeSettings& OutSettings)
	{
		OutSettings = {};
		const uint8 Pick = Core::Pick(Host);
		UPDMergeSubsystem* WorldState = Core::Subsystem(Host);
		return (Pick == Ram || Pick == QuillWalker) && IsValid(WorldState) && WorldState->GetSettings(Pick, OutSettings);
	}

	uint32 CatalogDigest(UWorld& World)
	{
		UPDMergeSubsystem* WorldState = World.GetSubsystem<UPDMergeSubsystem>();
		return IsValid(WorldState) ? WorldState->GetCatalogDigest() : 0;
	}

	bool Read(const AActor& Host, FPDMergeSnapshot& OutSnapshot)
	{
		OutSnapshot = {};
		FPDMergeSettings Settings;
		if (not GetSettings(Host, Settings))
		{
			return false;
		}
		if (const UPDMergeComponent* State = Core::Component(Host))
		{
			if (Core::IsGuest(Host) && not State->HasRemoteSnapshot())
			{
				return false;
			}
			OutSnapshot = State->Read();
			return true;
		}
		return not Core::IsGuest(Host);
	}

	bool ReadSource(const ASquadController& Source, FPDMergeSourceSnapshot& OutSnapshot)
	{
		OutSnapshot = {};
		if (IsValid(&Source) && Core::IsGuest(Source))
		{
			return ReadPermittedSource(Source, OutSnapshot);
		}
		if (not IsValid(&Source) || Source.IsActorBeingDestroyed() || not Core::HasAuthority(Source)
			|| not Core::HasPermanentOrigin(Source) || Core::Pick(Source) != Crawler
			|| not Source.GetIsSquadFullyLoadedAndInitialized() || not FRTSPlayers::IsValidPlayer(Core::Owner(Source)))
		{
			return false;
		}

		const UPDMergeSubsystem* WorldState = Core::Subsystem(Source);
		const UPDMergeComponent* Intake = IsValid(WorldState) ? WorldState->FindIntake(Source, 0) : nullptr;
		if (IsValid(Intake) && not Intake->ReadSourceLease(Source, OutSnapshot))
		{
			return false;
		}
		const UPDMergeComponent* SourceState = Core::Component(Source);
		OutSnapshot.ClosedMembers = IsValid(SourceState) ? SourceState->GetClosedMembers() : 0;
		return true;
	}

	FPDMergeQuote Quote(const ASquadController& Source, const AActor& Host)
	{
		FPDMergeQuote Quote;
		if (Core::Pick(Source) != Crawler || (Core::Pick(Host) != Ram && Core::Pick(Host) != QuillWalker))
		{
			Quote.Result = EPDMergeResult::WrongPair;
			return Quote;
		}
		FPDMergeSettings Settings;
		UPDMergeSubsystem* WorldState = Core::Subsystem(Host);
		const UPDMergeComponent* Intake = Core::Component(Host);
		const bool bGuest = Core::IsGuest(Source);
		if (not IsValid(WorldState) || Source.GetWorld() != Host.GetWorld() || not IsValid(Intake)
			|| (not bGuest && not IsValid(Core::Component(Source))) || not GetSettings(Host, Settings)
			|| not Core::CanUseSource(Source) || not Core::CanUseHost(Host))
		{
			return Quote;
		}
		FPDMergeSourceSnapshot GuestSource;
		int32 ReservedPoints = 0;
		if (bGuest && (not ReadSource(Source, GuestSource) || not Intake->HasRemoteSnapshot()
			|| not Net::ReadGuestRoom(Host, ReservedPoints)))
		{
			return Quote;
		}
		Quote.Paid = Intake->Read().Paid;
		Quote.Capacity = Settings.Capacity;
		Quote.Reserved = bGuest ? FMath::Clamp(ReservedPoints, 0, Quote.Capacity - Quote.Paid) : Intake->ReservedPoints();
		if (Core::Owner(Source) != Core::Owner(Host))
		{
			Quote.Result = EPDMergeResult::WrongOwner;
			return Quote;
		}
		if (Quote.Paid >= Quote.Capacity)
		{
			Quote.Result = EPDMergeResult::Full;
			return Quote;
		}
		if (bGuest ? GuestSource.Phase != EPDMergePhase::None
			: IsValid(WorldState->FindIntake(Source, 0)) || not Intake->CanReserve(Source))
		{
			Quote.Result = EPDMergeResult::Busy;
			return Quote;
		}
		const int32 RemainingBodies = Core::BodiesFor(Quote.Capacity - Quote.Paid - Quote.Reserved, Settings.Weight);
		if (RemainingBodies <= 0 || not CanFitGift(Host))
		{
			Quote.Result = EPDMergeResult::NoRoom;
			return Quote;
		}
		for (ASquadUnit* Member : Source.GetSquadUnitsForNetRoster())
		{
			if (IsValid(Member) && Core::CanUseMember(*Member, Settings) && (bGuest || not WorldState->IsRetiring(*Member)))
			{
				Quote.Offer.Members.AddUnique(Member);
			}
		}
		if (Quote.Offer.Members.IsEmpty())
		{
			Quote.Result = EPDMergeResult::Wounded;
			return Quote;
		}
		Core::SortOffer(Quote.Offer, Host);
		Quote.Offer.Limit = FMath::Min(Quote.Offer.Members.Num(), RemainingBodies);
		Quote.Offer.Members.SetNum(Quote.Offer.Limit, EAllowShrinking::No);
		Quote.Result = EPDMergeResult::Allowed;
		return Quote;
	}

	EPDMergeResult Reserve(ASquadController& Source, AActor& Host, const FPDMergeOffer& Offer, const uint64 Serial)
	{
		UPDMergeComponent* Intake = Core::Component(Host);
		if (not Core::HasAuthority(Source) || not Core::HasAuthority(Host) || not IsValid(Intake)
			|| not Core::MatchesExecution(Source, Host, Serial))
		{
			return EPDMergeResult::Unavailable;
		}
		if (Intake->HasLease(Source, Serial))
		{
			return EPDMergeResult::Allowed;
		}
		const FPDMergeQuote Check = Quote(Source, Host);
		if (Check.Result != EPDMergeResult::Allowed)
		{
			return Check.Result;
		}
		return Intake->Reserve(Source, Offer, Serial) ? EPDMergeResult::Allowed : EPDMergeResult::Unavailable;
	}

	ASquadUnit* FrontMember(const ASquadController& Source, const uint64 Serial)
	{
		UPDMergeSubsystem* WorldState = Core::Subsystem(Source);
		UPDMergeComponent* Intake = IsValid(WorldState) && Serial != 0 ? WorldState->FindIntake(Source, Serial) : nullptr;
		return IsValid(Intake) ? Intake->FrontMember(Source, Serial) : nullptr;
	}

	bool HasReservation(const ASquadController& Source, const uint64 Serial)
	{
		UPDMergeSubsystem* WorldState = Core::Subsystem(Source);
		return Serial != 0 && IsValid(WorldState) && IsValid(WorldState->FindIntake(Source, Serial));
	}

	void Contact(ASquadController& Source, const uint64 Serial, ASquadUnit& Member, const bool bInReach)
	{
		UPDMergeSubsystem* WorldState = Core::Subsystem(Source);
		UPDMergeComponent* Intake = IsValid(WorldState) && Serial != 0 ? WorldState->FindIntake(Source, Serial) : nullptr;
		if (IsValid(Intake) && Core::HasAuthority(Source))
		{
			Intake->Contact(Source, Serial, Member, bInReach);
		}
	}

	void Release(ASquadController& Source, const uint64 Serial)
	{
		UPDMergeSubsystem* WorldState = Core::Subsystem(Source);
		UPDMergeComponent* Intake = IsValid(WorldState) && Serial != 0 ? WorldState->FindIntake(Source, Serial) : nullptr;
		if (IsValid(Intake) && Core::HasAuthority(Source))
		{
			Intake->Release(Source, Serial);
		}
	}

	void StopIntake(AActor& Host)
	{
		UPDMergeComponent* Intake = Core::Component(Host);
		if (IsValid(Intake) && Core::HasAuthority(Host))
		{
			Intake->Stop();
		}
	}

	EPDMergeResult CanSpend(const AActor& Host)
	{
		FPDMergeSettings Settings;
		const UPDMergeComponent* State = Core::Component(Host);
		return GetSettings(Host, Settings) && IsValid(State) ? State->CanSpend() : EPDMergeResult::Unavailable;
	}

	bool TrySpend(AActor& Host, FPDGiftCast& Cast)
	{
		FPDMergeSettings Settings;
		UPDMergeComponent* State = Core::Component(Host);
		return Core::HasAuthority(Host) && GetSettings(Host, Settings) && IsValid(State) && State->TrySpend(Cast);
	}

	void EndCast(AActor& Host, const uint32 Serial)
	{
		FPDMergeSettings Settings;
		UPDMergeComponent* State = Core::Component(Host);
		if (Core::HasAuthority(Host) && GetSettings(Host, Settings) && IsValid(State))
		{
			State->EndCast(Serial);
		}
	}

	void ApplyRemote(AActor& Host, const FPDMergeSnapshot& Snapshot, const bool bBaseline)
	{
		FPDMergeSettings Settings;
		if (not Core::IsGuest(Host) || Host.IsActorBeingDestroyed() || not GetSettings(Host, Settings) || Snapshot.Paid < 0
			|| Snapshot.Paid > Settings.Capacity || not FMath::IsFinite(Snapshot.Ripe)
			|| Snapshot.Ripe < 0.f || Snapshot.Ripe > Snapshot.Paid || not FMath::IsFinite(Snapshot.ReadySeconds)
			|| not FMath::IsFinite(Snapshot.FeedStartSeconds) || not FMath::IsFinite(Snapshot.FeedEndSeconds)
			|| (Snapshot.FeedEndSeconds != 0.0 && Snapshot.FeedEndSeconds <= Snapshot.FeedStartSeconds)
			|| (Snapshot.Cast.Shape != EPDGiftShape::None && (Snapshot.Cast.Shape != Settings.Shape || Snapshot.Cast.Serial == 0
				|| not FMath::IsFinite(Snapshot.Cast.StartSeconds) || Snapshot.Cast.Origin.ContainsNaN() || Snapshot.Cast.Aim.ContainsNaN())))
		{
			return;
		}
		UPDMergeComponent* State = Core::Component(Host);
		if (not IsValid(State))
		{
			State = NewObject<UPDMergeComponent>(&Host);
			Host.AddInstanceComponent(State);
			State->RegisterComponent();
			const TWeakObjectPtr<UPDMergeComponent> WeakState(State);
			const TWeakObjectPtr<AActor> WeakHost(&Host);
			State->Install(Core::Pick(Host), Settings);
			State = WeakState.Get();
			if (not IsValid(State) || not WeakHost.IsValid())
			{
				return;
			}
		}
		State->ApplyRemote(Snapshot, bBaseline);
	}
}

