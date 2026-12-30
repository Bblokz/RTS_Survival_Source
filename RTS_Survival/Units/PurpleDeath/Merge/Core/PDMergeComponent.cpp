#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"

#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeSubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "Engine/World.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergeScenario.h"
#endif

namespace
{
	const UCommandData* FindCommandCard(AActor& Host)
	{
		ICommands* Commands = Cast<ICommands>(&Host);
		return Commands ? Commands->GetIsValidCommandData() : nullptr;
	}

	bool HasHostGiftGrant(AActor& Host)
	{
		const UCommandData* Data = FindCommandCard(Host);
		return IsValid(Data) && PDMerge::Core::HasGiftGrant(*Data);
	}
}

void UPDMergeComponent::Install(const uint8 Pick, const FPDMergeSettings& Settings)
{
	M_Pick = Pick;
	M_Settings = Settings;
	AActor* Actor = GetOwner();
	if (not IsValid(Actor))
	{
		return;
	}
	bM_RemoteOnly = PDMerge::Core::IsGuest(*Actor);
	if (URTSComponent* RTS = Actor->FindComponentByClass<URTSComponent>())
	{
		M_OwnerHandle = RTS->OnOwningPlayerChanged.AddUObject(this, &UPDMergeComponent::OnOwnerChanged);
		M_PresentationHandle = RTS->OnMatchPresentationReady.AddUObject(this, &UPDMergeComponent::OnRosterChanged);
	}
	if (ASquadController* Squad = Cast<ASquadController>(Actor))
	{
		M_RosterHandle = Squad->OnSquadReinforcementDataApplied.AddUObject(this, &UPDMergeComponent::OnRosterChanged);
		OnRosterChanged();
		return;
	}
	Notify(true);
}

void UPDMergeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bM_Ended = true;
	ClearHealthWatch();
	StopTrackedIntake();
	FlushSourceChanges();
	if (AActor* Actor = GetOwner())
	{
		if (URTSComponent* RTS = Actor->FindComponentByClass<URTSComponent>())
		{
			RTS->OnOwningPlayerChanged.Remove(M_OwnerHandle);
			RTS->OnMatchPresentationReady.Remove(M_PresentationHandle);
		}
		if (UPDMergeSubsystem* WorldState = PDMerge::Core::Subsystem(*Actor))
		{
			WorldState->Remove(*this);
			if (ASquadController* Squad = Cast<ASquadController>(Actor))
			{
				if (UPDMergeComponent* Intake = WorldState->FindIntake(*Squad, 0))
				{
					Intake->Release(*Squad, 0);
				}
			}
		}
		if (ASquadController* Squad = Cast<ASquadController>(Actor))
		{
			Squad->OnSquadReinforcementDataApplied.Remove(M_RosterHandle);
		}
	}
	Super::EndPlay(EndPlayReason);
}

bool UPDMergeComponent::PruneLease(const PDMerge::Core::FLease& Lease)
{
	ASquadController* Source = Cast<ASquadController>(Lease.Source.ResolveObjectPtr());
	const AActor* Host = GetOwner();
	if (not IsValid(Host) || not IsValid(Source) || not PDMerge::Core::CanUseSource(*Source) || not PDMerge::Core::MatchesExecution(*Source, *Host, Lease.Serial)
		|| not PDMerge::Core::IsCurrentOwner(Lease.Owner, PDMerge::Core::Owner(*Source), PDMerge::Core::Owner(*Host)))
	{
		return ReleaseTrackedLease(Lease.Source, Lease.Serial);
	}
	bool bChanged = false;
	for (const FObjectKey Key : Lease.Members)
	{
		const ASquadUnit* Member = Cast<ASquadUnit>(Key.ResolveObjectPtr());
		if (not IsValid(Member) || not Source->GetSquadUnitsForNetRoster().Contains(Member)
			|| not PDMerge::Core::CanKeepMember(*Member, M_Settings))
		{
			bChanged |= DropTrackedMember(Lease.Source, Lease.Serial, Key);
		}
	}
	return bChanged;
}

bool UPDMergeComponent::Prune()
{
	const TArray<PDMerge::Core::FLease> Leases = M_Intake.CopyLeases();
	if (Leases.IsEmpty())
	{
		return false;
	}
	AActor* Host = GetOwner();
	if (not IsValid(Host) || not PDMerge::Core::CanUseHost(*Host) || not PDMerge::CanFitGift(*Host)
		|| (M_Intake.Read(Now(), M_Settings).FeedEndSeconds > 0.0 && not HasHostGiftGrant(*Host)))
	{
		return StopTrackedIntake();
	}
	bool bChanged = false;
	for (const PDMerge::Core::FLease& Lease : Leases)
	{
		bChanged |= PruneLease(Lease);
	}
	return bChanged;
}

bool UPDMergeComponent::HasLease(const ASquadController& Source, const uint64 Serial) const
{
	return not bM_Ended && not bM_RemoteOnly && M_Intake.HasLease(FObjectKey(&Source), Serial);
}

ASquadUnit* UPDMergeComponent::FrontMember(const ASquadController& Source, const uint64 Serial)
{
	if (bM_RemoteOnly)
	{
		return nullptr;
	}
	const FObjectKey SourceKey(&Source);
	if (not bM_Committing && Prune())
	{
		Changed();
	}
	return bM_Ended || bM_Committing ? nullptr
		: Cast<ASquadUnit>(M_Intake.FrontMember(SourceKey, Serial).ResolveObjectPtr());
}

bool UPDMergeComponent::CanReserve(const ASquadController& Source) const
{
	return not bM_Ended && not bM_RemoteOnly && not bM_Committing && M_Intake.CanReserve(FObjectKey(&Source), M_Settings);
}

int32 UPDMergeComponent::Room() const
{
	return M_Intake.Room(M_Settings);
}

int32 UPDMergeComponent::ReservedPoints() const
{
	return M_Intake.ReservedPoints(M_Settings);
}

bool UPDMergeComponent::Reserve(ASquadController& Source, const FPDMergeOffer& Offer, const uint64 Serial)
{
	if (not CanReserve(Source))
	{
		return false;
	}
	UPDMergeSubsystem* WorldState = PDMerge::Core::Subsystem(*GetOwner());
	if (not IsValid(WorldState))
	{
		return false;
	}
	const bool bPruned = Prune();
	PDMerge::Core::FLease Lease;
	Lease.Source = FObjectKey(&Source);
	Lease.Serial = Serial;
	Lease.Owner = PDMerge::Core::Owner(Source);
	const int32 OfferedCount = FMath::Clamp(Offer.Limit, 0, Offer.Members.Num());
	for (int32 Index = 0; Index < OfferedCount; ++Index)
	{
		ASquadUnit* Member = Offer.Members[Index].Get();
		if (IsValid(Member) && Source.GetSquadUnitsForNetRoster().Contains(Member)
			&& PDMerge::Core::CanUseMember(*Member, M_Settings) && not WorldState->IsRetiring(*Member))
		{
			Lease.Members.Emplace(Member);
		}
	}
	const bool bReserved = M_Intake.Reserve(MoveTemp(Lease), M_Settings);
	if (bReserved)
	{
		QueueSourceChange(FObjectKey(&Source));
	}
	if (bReserved || bPruned)
	{
		WorldState->Activate(*this);
		Changed();
	}
	return bReserved;
}

void UPDMergeComponent::Release(const ASquadController& Source, const uint64 Serial)
{
	if (bM_RemoteOnly)
	{
		return;
	}
	const FObjectKey Key(&Source);
	for (const PDMerge::Core::FLease& Lease : M_Intake.CopyLeases())
	{
		if (Lease.Source == Key && (Serial == 0 || Lease.Serial == Serial) && ReleaseTrackedLease(Key, Lease.Serial))
		{
			Changed();
			return;
		}
	}
}

void UPDMergeComponent::Stop()
{
	if (not bM_RemoteOnly && StopTrackedIntake())
	{
		ClearHealthWatch();
		Changed();
	}
}

bool UPDMergeComponent::ReleaseTrackedLease(const FObjectKey Source, const uint64 Serial)
{
	const FObjectKey PreviousFront = M_Intake.FrontSource();
	if (not M_Intake.Release(Source, Serial))
	{
		return false;
	}
	QueueSourceChange(Source);
	NoteFrontChange(PreviousFront);
	return true;
}

bool UPDMergeComponent::DropTrackedMember(const FObjectKey Source, const uint64 Serial, const FObjectKey Member)
{
	const FObjectKey PreviousFront = M_Intake.FrontSource();
	const bool bWasInContact = M_Intake.InReachMember() == Member;
	if (not M_Intake.DropMember(Source, Serial, Member))
	{
		return false;
	}
	if (bWasInContact || not M_Intake.HasLease(Source, Serial))
	{
		QueueSourceChange(Source);
	}
	NoteFrontChange(PreviousFront);
	return true;
}

bool UPDMergeComponent::StopTrackedIntake()
{
	if (not M_Intake.HasIntake())
	{
		return false;
	}
	for (const PDMerge::Core::FLease& Lease : M_Intake.CopyLeases())
	{
		QueueSourceChange(Lease.Source);
	}
	return M_Intake.Stop();
}

void UPDMergeComponent::NoteFrontChange(const FObjectKey PreviousFront)
{
	const FObjectKey CurrentFront = M_Intake.FrontSource();
	if (CurrentFront != PreviousFront)
	{
		QueueSourceChange(PreviousFront);
		QueueSourceChange(CurrentFront);
	}
}

void UPDMergeComponent::QueueSourceChange(const FObjectKey Source)
{
	if (not bM_RemoteOnly && Source != FObjectKey{})
	{
		M_DirtySources.Add(Source);
	}
}

void UPDMergeComponent::FlushSourceChanges()
{
	if (M_DirtySources.IsEmpty() || bM_FlushingSources)
	{
		return;
	}
	if (bM_RemoteOnly || not FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		M_DirtySources.Reset();
		return;
	}

	TGuardValue<bool> Flushing(bM_FlushingSources, true);
	while (not M_DirtySources.IsEmpty())
	{
		const TSet<FObjectKey> Dirty = MoveTemp(M_DirtySources);
		M_DirtySources.Reset();
		for (const FObjectKey Key : Dirty)
		{
			if (ASquadController* Source = Cast<ASquadController>(Key.ResolveObjectPtr());
				IsValid(Source) && PDMerge::Core::HasAuthority(*Source))
			{
				PDMerge::Net::SourceChanged(*Source);
			}
		}
	}
}

void UPDMergeComponent::Contact(ASquadController& Source, const uint64 Serial, ASquadUnit& Member, const bool bInReach)
{
	if (bM_Ended || bM_RemoteOnly || bM_Committing)
	{
		return;
	}
	bM_IntakeDirty |= Prune();
	if (M_Intake.FrontMember(FObjectKey(&Source), Serial) == FObjectKey(&Member))
	{
		ResolveContact(Source, Serial, Member, bInReach);
	}
	else if (bM_IntakeDirty)
	{
		Changed();
	}
}

void UPDMergeComponent::ResolveContact(ASquadController& Source, const uint64 Serial, ASquadUnit& Member, const bool bInReach)
{
	const double Current = Now();
	const FPDMergeSnapshot Before = M_Intake.Read(Current, M_Settings);
	const double PreviousSettleStart = M_Intake.SettleStartSeconds();
	const AActor* Host = GetOwner();
	const FObjectKey MemberKey(&Member);
	const bool bStill = bInReach && PDMerge::Core::CanSettle(*Host, Member, M_Settings.SettleSpeedCms);
	const bool bOnGrowth = Before.FeedEndSeconds == 0.0 && bInReach && bStill && PDUnits::GetStandsOnGrowth(*Host);
	const PDMerge::Core::EContact Verdict = M_Intake.Contact(MemberKey, bInReach, bStill, bOnGrowth, Current, M_Settings);
#if RTS_WITH_MAP_TESTS
	if (UPDMergeScenario* Scenario = GetWorld()->GetSubsystem<UPDMergeScenario>())
	{
		Scenario->RecordContact(Source, Member, Verdict, bStill, bInReach);
	}
#endif
	if (Verdict == PDMerge::Core::EContact::CancelSource)
	{
		Release(Source, Serial);
		return;
	}
	if (Verdict == PDMerge::Core::EContact::Due)
	{
		Commit(Source, Serial, Member, Current);
		return;
	}
	if (not bInReach && M_ObservedMember == MemberKey)
	{
		ClearHealthWatch();
	}
	if (bInReach)
	{
		WatchHealth(MemberKey, Host->FindComponentByClass<UHealthComponent>(), Member.FindComponentByClass<UHealthComponent>());
	}
	const FPDMergeSnapshot After = M_Intake.Read(Current, M_Settings);
	const bool bFeedChanged = Before.FeedEndSeconds != After.FeedEndSeconds;
	if (bFeedChanged || PreviousSettleStart != M_Intake.SettleStartSeconds())
	{
		QueueSourceChange(FObjectKey(&Source));
	}
	if (bM_IntakeDirty || bFeedChanged)
	{
		Changed();
		return;
	}
	FlushSourceChanges();
}

void UPDMergeComponent::Commit(ASquadController& Source, const uint64 Serial, ASquadUnit& Member, const double Current)
{
	AActor* Host = GetOwner();
	const FObjectKey SourceKey(&Source);
	const FObjectKey MemberKey(&Member);
	UPDMergeComponent* SourceState = PDMerge::Core::Component(Source);
	if (not IsValid(SourceState) || SourceState->bM_Ended || not IsValid(Host)
		|| not PDMerge::Core::HasAuthority(*Host) || not PDMerge::Core::CanUseHost(*Host) || not HasHostGiftGrant(*Host))
	{
		Stop();
		return;
	}
	const bool bPreflight = PDMerge::Core::HasAuthority(Source) && PDMerge::Core::CanUseSource(Source)
		&& PDMerge::Core::MatchesExecution(Source, *Host, Serial) && PDMerge::Core::Owner(Source) == PDMerge::Core::Owner(*Host)
		&& PDMerge::Core::CanUseMember(Member, M_Settings) && PDMerge::CanRetire(Source, Member);
	TSharedPtr<const FPDMergeOrderGrant> GuestGrant;
	if (FRTSNetRole::GetIsNetworkedMatch(GetWorld())
		&& not PDMerge::Net::CanContinueMerge(Source, *Host, Serial, GuestGrant))
	{
		Release(Source, Serial);
		return;
	}
	if (bPreflight && not PDMerge::Core::CanSettle(*Host, Member, M_Settings.SettleSpeedCms))
	{
		M_Intake.Contact(MemberKey, true, false, false, Current, M_Settings);
		QueueSourceChange(SourceKey);
		Changed();
		return;
	}
	if (not CreditReadyMember(*SourceState, SourceKey, Serial, MemberKey, bPreflight, FindCommandCard(*Host), Current))
	{
		DropTrackedMember(SourceKey, Serial, MemberKey);
		Changed();
		return;
	}

	const TWeakObjectPtr<AActor> WeakHost(Host);
	const TWeakObjectPtr<ASquadController> WeakSource(&Source);
	const TWeakObjectPtr<ASquadUnit> WeakMember(&Member);
	const TWeakObjectPtr<UPDMergeSubsystem> WeakWorld(PDMerge::Core::Subsystem(*Host));
	{
		TGuardValue<bool> Committing(bM_Committing, true);
		FlushSourceChanges();
		if (UPDMergeSubsystem* WorldState = WeakWorld.Get())
		{
			WorldState->MarkRetiring(Member);
		}
		ClearHealthWatch();
		PDMerge::BeforeRetire(Source, *Host, Member);
		ASquadController* RetiringSource = WeakSource.Get();
		ASquadUnit* RetiringMember = WeakMember.Get();
		if (IsValid(RetiringSource) && not RetiringSource->IsActorBeingDestroyed()
			&& IsValid(RetiringMember) && not RetiringMember->IsActorBeingDestroyed())
		{
			const bool bFinalGuest = GuestGrant && RetiringSource->GetSquadUnitsForNetRoster().Num() == 1;
			PDMerge::Retire(*RetiringSource, *RetiringMember);
			if (bFinalGuest && not WeakSource.IsValid() && not WeakMember.IsValid() && WeakHost.IsValid() && not bM_Ended)
			{
				PDMerge::Net::PaidRetirement(*WeakHost.Get(), SourceKey, *GuestGrant);
			}
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("PDMerge: retirement preflight invalidated during BeforeRetire"));
		}
		if (ASquadController* Survivor = WeakSource.Get(); IsValid(Survivor) && not Survivor->IsActorBeingDestroyed())
		{
			PDMerge::SyncCard(*Survivor);
		}
		if (UPDMergeSubsystem* WorldState = WeakWorld.Get())
		{
			WorldState->ClearRetiring(MemberKey);
		}
	}
	if (WeakHost.IsValid() && not bM_Ended)
	{
		Changed();
	}
}

bool UPDMergeComponent::CreditReadyMember(UPDMergeComponent& SourceState, const FObjectKey Source, const uint64 Serial,
	const FObjectKey Member, const bool bCanRetire, const UCommandData* Card, const double Current)
{
	const FObjectKey PreviousFront = M_Intake.FrontSource();
	if (bM_RemoteOnly || not IsValid(Card) || not PDMerge::Core::HasGiftGrant(*Card)
		|| not M_Intake.Commit(Source, Serial, Member, bCanRetire, Current, M_Settings))
	{
		return false;
	}
	// The pack owns this count. Record it while both actors still exist, before BeforeRetire or Retire.
	if (SourceState.M_ClosedMembers < MAX_uint8)
	{
		++SourceState.M_ClosedMembers;
	}
	QueueSourceChange(Source);
	NoteFrontChange(PreviousFront);
	return true;
}

void UPDMergeComponent::WatchHealth(const FObjectKey Member, UHealthComponent* HostHealth, UHealthComponent* MemberHealth)
{
	if (M_ObservedMember == Member && M_ObservedMemberHealth.Get() == MemberHealth && M_ObservedHostHealth.Get() == HostHealth)
	{
		return;
	}
	ClearHealthWatch();
	if (IsValid(HostHealth) && IsValid(MemberHealth))
	{
		M_ObservedMember = Member;
		M_ObservedHostHealth = HostHealth;
		M_ObservedMemberHealth = MemberHealth;
		M_HostLossHandle = HostHealth->GetOnHealthLost().AddUObject(this, &UPDMergeComponent::OnHealthLost, Member, M_HealthWatchEpoch);
		M_MemberLossHandle = MemberHealth->GetOnHealthLost().AddUObject(this, &UPDMergeComponent::OnHealthLost, Member, M_HealthWatchEpoch);
	}
}

void UPDMergeComponent::ClearHealthWatch()
{
	if (UHealthComponent* Health = M_ObservedHostHealth.Get())
	{
		Health->GetOnHealthLost().Remove(M_HostLossHandle);
	}
	if (UHealthComponent* Health = M_ObservedMemberHealth.Get())
	{
		Health->GetOnHealthLost().Remove(M_MemberLossHandle);
	}
	++M_HealthWatchEpoch;
	M_ObservedMember = {};
	M_ObservedHostHealth.Reset();
	M_ObservedMemberHealth.Reset();
	M_HostLossHandle.Reset();
	M_MemberLossHandle.Reset();
}

void UPDMergeComponent::OnHealthLost(const FObjectKey Member, const uint32 Epoch)
{
	if (not bM_Ended && Epoch == M_HealthWatchEpoch)
	{
		const double PreviousSettleStart = M_Intake.SettleStartSeconds();
		bM_IntakeDirty |= M_Intake.Hit(Member, Now(), M_Settings);
		if (PreviousSettleStart != M_Intake.SettleStartSeconds())
		{
			QueueSourceChange(M_Intake.FrontSource());
			FlushSourceChanges();
		}
	}
}

void UPDMergeComponent::OnOwnerChanged(uint8, uint8)
{
	AActor* OwnerActor = GetOwner();
	if (bM_RemoteOnly)
	{
		bM_RemoteCurrent = false;
		Changed(true);
		return;
	}
	if (ASquadController* Squad = Cast<ASquadController>(OwnerActor))
	{
		bool bHadIntake = false;
		if (UPDMergeSubsystem* WorldState = PDMerge::Core::Subsystem(*OwnerActor))
		{
			if (UPDMergeComponent* Intake = WorldState->FindIntake(*Squad, 0))
			{
				bHadIntake = true;
				const TWeakObjectPtr<UPDMergeComponent> WeakThis(this);
				Intake->Release(*Squad, 0);
				if (not WeakThis.IsValid() || bM_Ended)
				{
					return;
				}
			}
		}
		if (not bHadIntake)
		{
			QueueSourceChange(FObjectKey(Squad));
			FlushSourceChanges();
		}
		OnRosterChanged();
		return;
	}
	StopTrackedIntake();
	ClearHealthWatch();
	M_Intake.EndCast(Read().Cast.Serial);
	Changed();
}

void UPDMergeComponent::OnRosterChanged()
{
	if (M_Pick == PDMerge::Crawler)
	{
		const AActor* Actor = GetOwner();
		if (IsValid(Actor) && (bM_RemoteOnly || PDMerge::Core::HasPermanentOrigin(*Actor)))
		{
			RefreshCardAndPanel();
		}
		return;
	}
	Notify(true);
}

double UPDMergeComponent::Now() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? PDMerge::Core::GameSeconds(World->GetTimeSeconds()) : 0.0;
}

FPDMergeSnapshot UPDMergeComponent::Read() const
{
	const double Current = Now();
	if (bM_RemoteOnly)
	{
		if (not HasRemoteSnapshot())
		{
			return {};
		}
		FPDMergeSnapshot Snapshot = M_Remote;
		const double Elapsed = FMath::Max(0.0, Current - M_RemoteReceived);
		Snapshot.Ripe = FMath::Min(static_cast<float>(Snapshot.Paid),
			Snapshot.Ripe + static_cast<float>(Elapsed / PDMerge::Core::GameSeconds(M_Settings.RipenSecondsPerPoint)));
		return Snapshot;
	}
	FPDMergeSnapshot Snapshot = M_Intake.Read(Current, M_Settings);
	Snapshot.Revision = M_Revision;
	return Snapshot;
}

bool UPDMergeComponent::HasRemoteSnapshot() const
{
	const AActor* Host = GetOwner();
	return bM_RemoteOnly && bM_RemoteCurrent && not bM_Ended && IsValid(Host)
		&& not Host->IsActorBeingDestroyed() && PDMerge::Core::IsGuest(*Host)
		&& PDMerge::Core::Owner(*Host) == M_RemoteOwner;
}

bool UPDMergeComponent::ReadSourceLease(const ASquadController& Source, FPDMergeSourceSnapshot& OutSnapshot) const
{
	OutSnapshot = {};
	AActor* Host = GetOwner();
	if (bM_Ended || not IsValid(Host) || not PDMerge::Core::HasAuthority(*Host)
		|| not PDMerge::Core::CanUseHost(*Host) || not PDMerge::Core::CanUseSource(Source))
	{
		return false;
	}

	ASquadController& SourceCommands = const_cast<ASquadController&>(Source);
	const UCommandData* Card = FindCommandCard(SourceCommands);
	const uint64 Serial = IsValid(Card) ? Card->GetCurrentCommandExecutionSerial() : 0;
	const FObjectKey SourceKey(&Source);
	if (not PDMerge::Core::MatchesExecution(SourceCommands, *Host, Serial)
		|| not M_Intake.ReadSource(SourceKey, Serial, PDMerge::Core::Owner(Source), PDMerge::Core::Owner(*Host), M_Settings, OutSnapshot))
	{
		return false;
	}
	if (OutSnapshot.Phase == EPDMergePhase::Settling || OutSnapshot.Phase == EPDMergePhase::Feeding)
	{
		const ASquadUnit* Member = Cast<ASquadUnit>(M_Intake.FrontMember(SourceKey, Serial).ResolveObjectPtr());
		if (not IsValid(Member) || not Source.GetSquadUnitsForNetRoster().Contains(Member) || not PDMerge::Core::CanUseMember(*Member, M_Settings))
		{
			OutSnapshot = {};
			OutSnapshot.ExecutionSerial = Serial;
			OutSnapshot.Phase = EPDMergePhase::Approaching;
		}
	}
	OutSnapshot.Host = Host;
	return true;
}

EPDMergeResult UPDMergeComponent::CanSpend() const
{
	const AActor* Host = GetOwner();
	if (bM_Ended || not IsValid(Host) || not PDMerge::Core::CanUseHost(*Host))
	{
		return EPDMergeResult::Unavailable;
	}
	if (not bM_RemoteOnly)
	{
		return M_Intake.CanSpend(Now(), M_Settings);
	}
	int32 ReservedPoints = 0;
	return HasRemoteSnapshot() && PDMerge::Net::ReadGuestRoom(*Host, ReservedPoints)
		? PDMerge::Core::GiftAvailability(Read(), Now(), M_Settings) : EPDMergeResult::Unavailable;
}

bool UPDMergeComponent::TrySpend(FPDGiftCast& Cast)
{
	if (bM_RemoteOnly || bM_Committing || CanSpend() != EPDMergeResult::Allowed || Cast.Origin.ContainsNaN() || Cast.Aim.ContainsNaN()
		|| not M_Intake.TrySpend(Cast, Now(), M_Settings))
	{
		return false;
	}
	if (UPDMergeSubsystem* WorldState = PDMerge::Core::Subsystem(*GetOwner()))
	{
		WorldState->Activate(*this);
	}
	Changed();
	return true;
}

void UPDMergeComponent::EndCast(const uint32 Serial)
{
	if (not bM_RemoteOnly && M_Intake.EndCast(Serial))
	{
		Changed();
	}
}

bool UPDMergeComponent::StoreRemote(const FPDMergeSnapshot& Snapshot, const bool bBaseline,
	const uint8 Owner, const double Current)
{
	if (not bM_RemoteOnly || bM_Ended)
	{
		return false;
	}
	if (bM_RemoteReceived)
	{
		const int32 Advance = static_cast<int32>(Snapshot.Revision - M_Remote.Revision);
		if (Advance < 0 || (Advance == 0 && (not bBaseline || not bM_RemoteCurrent || M_RemoteOwner != Owner)))
		{
			return false;
		}
	}
	const bool bSameFeed = Snapshot.FeedStartSeconds == M_Remote.FeedStartSeconds
		&& Snapshot.FeedEndSeconds == M_Remote.FeedEndSeconds;
	bM_RemoteSilentFeed = Snapshot.FeedEndSeconds > 0.0 && (bBaseline || (bSameFeed && bM_RemoteSilentFeed));
	bM_RemoteReceived = true;
	bM_RemoteCurrent = true;
	M_RemoteOwner = Owner;
	M_RemoteReceived = Current;
	M_Remote = Snapshot;
	if (M_Remote.FeedEndSeconds == 0.0)
	{
		M_Remote.FeedingMember.Reset();
	}
	return true;
}

void UPDMergeComponent::ApplyRemote(const FPDMergeSnapshot& Snapshot, const bool bBaseline)
{
	AActor* Host = GetOwner();
	if (not IsValid(Host) || not PDMerge::Core::IsGuest(*Host))
	{
		return;
	}
	const uint8 Owner = PDMerge::Core::Owner(*Host);
	const bool bSilent = bBaseline || not bM_RemoteCurrent || Owner != M_RemoteOwner;
	if (not StoreRemote(Snapshot, bSilent, Owner, Now()))
	{
		return;
	}
	if (UPDMergeSubsystem* WorldState = PDMerge::Core::Subsystem(*Host))
	{
		WorldState->Activate(*this);
	}
	Changed(bSilent);
}

void UPDMergeComponent::Changed(const bool bBaseline)
{
	bM_IntakeDirty = false;
	if (M_MemberLossHandle.IsValid() && M_ObservedMember != M_Intake.InReachMember())
	{
		ClearHealthWatch();
	}
	++M_Revision;
	FlushSourceChanges();
	if (bM_Publishing)
	{
		bM_NotifyBaseline |= bBaseline;
	}
	if (not bM_Committing && not bM_Publishing)
	{
		Notify(bBaseline);
	}
}

void UPDMergeComponent::RefreshCardAndPanel()
{
	const TWeakObjectPtr<AActor> WeakOwner(GetOwner());
	if (AActor* Actor = WeakOwner.Get(); IsValid(Actor) && not bM_Ended)
	{
		PDMerge::SyncCard(*Actor);
	}
	if (AActor* Actor = WeakOwner.Get(); IsValid(Actor) && not bM_Ended)
	{
		PDMerge::RefreshPanel(*Actor);
	}
}

void UPDMergeComponent::Notify(bool bBaseline)
{
	TGuardValue<bool> Publishing(bM_Publishing, true);
	const TWeakObjectPtr<AActor> WeakOwner(GetOwner());
	while (AActor* Actor = WeakOwner.Get())
	{
		if (bM_Ended || Actor->IsActorBeingDestroyed())
		{
			return;
		}
		const FPDMergeSnapshot State = Read();
		const uint32 Revision = M_Revision;
		PDMerge::SyncCard(*Actor);
		if (not WeakOwner.IsValid() || bM_Ended)
		{
			return;
		}
		if (Revision != M_Revision)
		{
			bBaseline |= bM_NotifyBaseline;
			bM_NotifyBaseline = false;
			continue;
		}
		FPDMergeSnapshot Presentation = State;
		if (bM_RemoteOnly)
		{
			// A silent baseline reconstructs the host contact without starting a second donor lunge.
			Presentation.Revision = Revision;
			bM_RemoteSilentFeed |= bBaseline && State.FeedEndSeconds > 0.0;
			if (bM_RemoteSilentFeed)
			{
				Presentation.FeedingMember.Reset();
			}
		}
		PDMerge::Show(*WeakOwner.Get(), Presentation, bBaseline);
		if (not WeakOwner.IsValid() || bM_Ended)
		{
			return;
		}
		PDMerge::RefreshPanel(*WeakOwner.Get());
		if (AActor* CurrentOwner = WeakOwner.Get(); IsValid(CurrentOwner) && not bM_Ended
			&& PDMerge::Core::HasAuthority(*CurrentOwner) && not bM_RemoteOnly && Revision == M_Revision)
		{
			PDMerge::Publish(*CurrentOwner, State);
		}
		if (Revision == M_Revision)
		{
			return;
		}
		bBaseline = bM_NotifyBaseline;
		bM_NotifyBaseline = false;
	}
}

bool UPDMergeComponent::Update()
{
	if (bM_Ended || not IsValid(GetOwner()))
	{
		return false;
	}
	if (bM_RemoteOnly && not HasRemoteSnapshot())
	{
		return false;
	}
	if (not bM_RemoteOnly && not PDMerge::Core::IsHostAlive(*GetOwner()))
	{
		const bool bReleased = StopTrackedIntake();
		const bool bCastEnded = M_Intake.EndCast(Read().Cast.Serial);
		if (bReleased || bCastEnded)
		{
			Changed();
		}
		return false;
	}
	if (not bM_RemoteOnly && PDMerge::Core::HasAuthority(*GetOwner()) && (Prune() || bM_IntakeDirty))
	{
		Changed();
	}
	if (bM_Ended)
	{
		return false;
	}
	const FPDMergeSnapshot Snapshot = Read();
	const EPDMergeResult GiftResult = CanSpend();
	constexpr float PercentScale = 100.f;
	const int32 RipePercent = FMath::FloorToInt(Snapshot.Ripe * PercentScale / M_Settings.Capacity);
	if (GiftResult != M_LastGiftResult || RipePercent != M_LastRipePercent)
	{
		M_LastGiftResult = GiftResult;
		M_LastRipePercent = RipePercent;
		RefreshCardAndPanel();
	}
	return not bM_Ended && (M_Intake.HasIntake() || Snapshot.Ripe < Snapshot.Paid
		|| Snapshot.Cast.Shape != EPDGiftShape::None || Now() < Snapshot.ReadySeconds);
}

