#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrder.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeApproach.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrderNet.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergeScenario.h"
#endif
#include "TimerManager.h"
#include "UObject/ObjectKey.h"

namespace
{
	struct FApproach
	{
		TWeakObjectPtr<ASquadController> Source;
		TWeakObjectPtr<AActor> Host;
		TWeakObjectPtr<ASquadUnit> PreviousFront;
		TArray<TWeakObjectPtr<ASquadUnit>, TInlineAllocator<8>> WaitingOrder;
		TSharedPtr<const FPDMergeOrderGrant> Grant;
		FPDMergeSettings Settings;
		PDMergeApproach::FProgress Progress;
		FTimerHandle Timer;
		FVector Lane = FVector::ForwardVector;
		uint64 Serial = 0;
		double NextRepath = 0.0;
		double WaitingSpacing = 0.0;
		double WaitingDepth = 0.0;
		int32 Owner = INDEX_NONE;
		int32 OfferId = INDEX_NONE;
		int32 WaitingPlace = 0;
		int32 FlankIndex = 0;
	};

	// Only Merge entries own a payload. Their existing CustomType stores its key.
	using FOffersById = TMap<int32, FPDMergeOffer>;
	TMap<FObjectKey, FOffersById> QueuedOffers;
	uint32 LastOfferId = 0;
	TMap<TWeakObjectPtr<const ASquadController>, TSharedRef<FApproach>> Approaches;

	bool Matches(ASquadController* Source, const uint64 Serial)
	{
		if (not IsValid(Source) || Source->IsActorBeingDestroyed())
		{
			return false;
		}
		const UCommandData* Data = Source->GetIsValidCommandData();
		return IsValid(Data) && not Data->GetIsActiveCommandWaitingForHoldRelease()
			&& Source->GetDoesCurrentCommandExecutionMatch(EAbilityID::IdPDMerge, Serial);
	}

	void NoteEnd(ASquadController& Source, const TCHAR* Reason)
	{
#if RTS_WITH_MAP_TESTS
		if (UWorld* World = Source.GetWorld())
		{
			if (UPDMergeScenario* Scenario = World->GetSubsystem<UPDMergeScenario>())
			{
				Scenario->RecordOrderEnd(Source, Reason);
			}
		}
#endif
	}

	void Finish(const FApproach& Approach, const TCHAR* Reason)
	{
		ASquadController* Source = Approach.Source.Get();
		if (Matches(Source, Approach.Serial))
		{
			NoteEnd(*Source, Reason);
			Source->TryDoneExecutingCommand(EAbilityID::IdPDMerge, Approach.Serial);
		}
	}

	void ClearTimer(const ASquadController& Source, FApproach& Approach)
	{
		if (UWorld* World = Source.GetWorld())
		{
			World->GetTimerManager().ClearTimer(Approach.Timer);
		}
	}

	void RemoveApproach(ASquadController& Source, const TCHAR* Reason)
	{
		if (const TSharedRef<FApproach>* Found = Approaches.Find(&Source))
		{
			const TSharedRef<FApproach> Live = *Found;
			NoteEnd(Source, Reason);
			Approaches.Remove(&Source);
			ClearTimer(Source, Live.Get());
		}
	}

	const FPDMergeOffer* FindOffer(const UCommandData& Queue, const int32 OfferId)
	{
		const FOffersById* Offers = QueuedOffers.Find(FObjectKey(&Queue));
		return Offers ? Offers->Find(OfferId) : nullptr;
	}

	int32 FindWaitingPlace(const AActor& Host)
	{
		TBitArray<> Taken;
		for (const auto& Entry : Approaches)
		{
			const FApproach& Approach = Entry.Value.Get();
			if (Approach.Host.Get() != &Host)
			{
				continue;
			}
			if (Approach.WaitingPlace >= Taken.Num())
			{
				Taken.Add(false, Approach.WaitingPlace + 1 - Taken.Num());
			}
			Taken[Approach.WaitingPlace] = true;
		}
		const int32 FreePlace = Taken.Find(false);
		return FreePlace == INDEX_NONE ? Taken.Num() : FreePlace;
	}

	double GetPrecedingWaitingDepth(const FApproach& Approach, const AActor& Host)
	{
		double Depth = 0.0;
		for (const auto& Entry : Approaches)
		{
			const FApproach& Other = Entry.Value.Get();
			if (Other.Host.Get() == &Host && Other.WaitingPlace < Approach.WaitingPlace)
			{
				Depth += Other.WaitingDepth;
			}
		}
		return Depth;
	}

	bool CanWalk(ASquadUnit& Member)
	{
		const UCharacterMovementComponent* Movement = Member.GetCharacterMovement();
		return Member.IsUnitAlive() && not Member.IsActorBeingDestroyed() && not Member.GetIsInParachuteDrop()
			&& Member.GetAttachParentActor() == nullptr && not Member.GetIsSquadInsideCargo()
			&& IsValid(Member.GetCapsuleComponent()) && IsValid(Movement) && Movement->IsMovingOnGround();
	}

	bool RequestMove(ASquadUnit& Member, const FVector& Goal, const double MinDistance = 0.0)
	{
		FVector Projected;
		const bool bProjected = PDMergeApproach::ProjectGoal(Member, Goal, Projected);
		const bool bFarEnough = bProjected && (MinDistance == 0.0
			|| FVector::DistSquared2D(Member.GetActorLocation(), Projected) > FMath::Square(MinDistance));
		const bool bMoving = bFarEnough && Member.MoveForPDMerge(Projected);
#if RTS_WITH_MAP_TESTS
		if (IsValid(&Member))
		{
			if (UPDMergeScenario* Scenario = Member.GetWorld()->GetSubsystem<UPDMergeScenario>())
			{
				Scenario->RecordGoal(Member, bProjected ? Projected : Goal, bProjected, bMoving);
			}
		}
#endif
		return bMoving;
	}

	TArray<TWeakObjectPtr<ASquadUnit>, TInlineAllocator<8>> CopyMembers(const ASquadController& Source)
	{
		TArray<TWeakObjectPtr<ASquadUnit>, TInlineAllocator<8>> Members;
		for (ASquadUnit* Member : Source.GetSquadUnitsForNetRoster())
		{
			Members.Emplace(Member);
		}
		return Members;
	}

	void MoveFront(FApproach& Approach, ASquadUnit& Member, const PDMergeApproach::FFootprint& Footprint)
	{
		static constexpr double FlankAngles[] = {0.0, 60.0, -60.0, 120.0, -120.0, 180.0};
		const double Radius = Member.GetCapsuleComponent()->GetScaledCapsuleRadius();
		if (Approach.Progress.IsStalledAtRepath(Member.GetActorLocation(), Radius))
		{
			Approach.FlankIndex = (Approach.FlankIndex + 1) % UE_ARRAY_COUNT(FlankAngles);
		}
		const FVector Lane = Approach.Lane.RotateAngleAxis(FlankAngles[Approach.FlankIndex], FVector::UpVector);
		const double Standoff = Radius + Approach.Settings.GapCm * 0.5;
		if (RequestMove(Member, Footprint.Goal(Lane, Standoff), Radius))
		{
			return;
		}
		Approach.Progress.ForgetAttempt();
		Approach.FlankIndex = (Approach.FlankIndex + 1) % UE_ARRAY_COUNT(FlankAngles);
	}

	void MoveWaitingPack(const FApproach& Approach, ASquadController& Source, const AActor& Host,
		const ASquadUnit* Front)
	{
		PDMergeApproach::FFootprint Footprint;
		if (Approach.WaitingSpacing <= 0.0 || not PDMergeApproach::GetFootprint(Host, Footprint))
		{
			return;
		}
		const double StartDistance = Footprint.Size.GetCornerRadius() + Approach.Settings.GapCm
			+ GetPrecedingWaitingDepth(Approach, Host);
		int32 FirstWaiting = INDEX_NONE;
		for (int32 Index = 0; Index < Approach.WaitingOrder.Num(); ++Index)
		{
			if (not Matches(Approach.Source.Get(), Approach.Serial) || not Approach.Host.IsValid())
			{
				return;
			}
			ASquadUnit* Member = Approach.WaitingOrder[Index].Get();
			if (not IsValid(Member) || Member == Front || not Source.GetSquadUnitsForNetRoster().Contains(Member))
			{
				continue;
			}
			if (FirstWaiting == INDEX_NONE)
			{
				FirstWaiting = Index;
			}
			if (not CanWalk(*Member))
			{
				continue;
			}
			const FVector Goal = PDMergeApproach::WaitingPoint(Footprint.Centre, Approach.Lane, StartDistance,
				Approach.WaitingSpacing, PDMergeApproach::WaitingSlot(Index, FirstWaiting));
			RequestMove(*Member, Goal);
		}
	}

	void StepFront(FApproach& Approach, ASquadController& Source, AActor& Host, ASquadUnit& Front,
		const double Now, const bool bCanRepath)
	{
		const TWeakObjectPtr<ASquadUnit> WeakMember(&Front);
		PDMergeApproach::FFootprint Footprint;
		const bool bCanWalk = CanWalk(Front);
		const bool bHasSurface = PDMergeApproach::GetFootprint(Host, Footprint);
		const FVector Surface = bHasSurface ? Footprint.Surface(Front.GetActorLocation()) : Host.GetActorLocation();
		const float Radius = bCanWalk ? Front.GetCapsuleComponent()->GetScaledCapsuleRadius() : 0.f;
		const float Limit = Approach.Progress.ReachLimit(Approach.Settings.GapCm, Radius);
		const TCHAR* Reason = bCanWalk ? TEXT("host footprint") : TEXT("donor movement");
		const bool bInReach = bCanWalk && bHasSurface && PDMergeApproach::GetContact(Front, Host, Surface,
			Limit, Source.GetSquadUnitsForNetRoster(), &Reason);
		const float Gap = static_cast<float>(FVector::Dist2D(Front.GetActorLocation(), Surface));
#if RTS_WITH_MAP_TESTS
		if (Approach.Progress.bInReach && not bInReach && Source.GetWorld()->GetSubsystem<UPDMergeScenario>())
		{
			UE_LOG(LogTemp, Display, TEXT("RTS.PDMerge.Scenario retry donor=%s gapCm=%.1f limitCm=%.1f reason=%s"),
				*Front.GetName(), Gap - Radius, Limit, Reason);
		}
#endif
		const bool bExpired = Approach.Progress.IsExpired(Now, Gap, bInReach, Approach.Settings.TimeoutSeconds);
		if (bInReach)
		{
			Front.HoldPDMergePosition();
		}
		else if (bCanRepath && bCanWalk && bHasSurface)
		{
			MoveFront(Approach, Front, Footprint);
		}
		ASquadController* LiveSource = Approach.Source.Get();
		ASquadUnit* LiveMember = WeakMember.Get();
		if (LiveSource != &Source || not Matches(LiveSource, Approach.Serial) || not IsValid(LiveMember))
		{
			return;
		}
		PDMerge::Contact(*LiveSource, Approach.Serial, *LiveMember, bInReach);
		LiveSource = Approach.Source.Get();
		if (Matches(LiveSource, Approach.Serial) && (bExpired || not PDMerge::HasReservation(*LiveSource, Approach.Serial)))
		{
			Finish(Approach, bExpired ? TEXT("front progress timeout") : TEXT("reservation ended at contact"));
		}
	}

	void Step(const TSharedRef<FApproach> Live)
	{
		FApproach& Approach = Live.Get();
		ASquadController* Source = Approach.Source.Get();
		if (not Matches(Source, Approach.Serial))
		{
			if (IsValid(Source) && not Source->IsActorBeingDestroyed())
			{
				const TSharedRef<FApproach>* Current = Approaches.Find(Source);
				if (Current && Current->Get().Serial == Approach.Serial)
				{
					RemoveApproach(*Source, TEXT("execution changed"));
					PDMerge::Release(*Source, Approach.Serial);
				}
			}
			return;
		}
		AActor* Host = Approach.Host.Get();
		if (not IsValid(Host) || Host->IsActorBeingDestroyed())
		{
			Finish(Approach, TEXT("host gone"));
			return;
		}
		if (FRTSPlayers::GetOwningPlayerOfActor(Source) != Approach.Owner
			|| FRTSPlayers::GetOwningPlayerOfActor(Host) != Approach.Owner)
		{
			Finish(Approach, TEXT("owner changed"));
			return;
		}
		const auto* const Match = Approach.Grant ? FRTSMatchStart::Find(Source->GetWorld()) : nullptr;
		if (Match && (Source->GetWorld()->IsPaused() || (Match->Resume && Match->Resume->Blocked())))
		{
			return;
		}
		const FPDMergeOrderDriver Driving = Approach.Grant ? Approach.Grant->AcceptedDriver(*Source, *Host)
			: FPDMergeOrderDriver{};
		if (Approach.Grant && not Driving.Seat)
		{
			Finish(Approach, TEXT("order permission lost"));
			return;
		}
		if (not PDMerge::HasReservation(*Source, Approach.Serial))
		{
			Finish(Approach, TEXT("reservation lost before step"));
			return;
		}
		if (not PDMerge::CanFitGift(*Host))
		{
			Finish(Approach, TEXT("gift slot lost"));
			return;
		}
		const double Now = Source->GetWorld()->GetTimeSeconds();
		ASquadUnit* Front = PDMerge::FrontMember(*Source, Approach.Serial);
		Source = Approach.Source.Get();
		Host = Approach.Host.Get();
		if (not Matches(Source, Approach.Serial))
		{
			return;
		}
		if (not IsValid(Host) || Host->IsActorBeingDestroyed() || not PDMerge::HasReservation(*Source, Approach.Serial))
		{
			Finish(Approach, TEXT("pruned at front lookup"));
			return;
		}
		if (Approach.PreviousFront.Get() != Front)
		{
			Approach.Progress.Reset();
			Approach.FlankIndex = 0;
			Approach.PreviousFront = Front;
		}
		const bool bCanRepath = Now >= Approach.NextRepath;
		const TWeakObjectPtr<ASquadUnit> WeakFront(IsValid(Front) ? Front : nullptr);
		if (bCanRepath)
		{
			Approach.NextRepath = Now + Approach.Settings.RepathSeconds;
			MoveWaitingPack(Approach, *Source, *Host, Front);
		}
		Source = Approach.Source.Get();
		Host = Approach.Host.Get();
		Front = WeakFront.Get();
		if (not Matches(Source, Approach.Serial) || not IsValid(Host) || Host->IsActorBeingDestroyed())
		{
			return;
		}
		if (not IsValid(Front))
		{
			Approach.Progress.Reset();
			return;
		}
		if (Approach.Grant && not Approach.Grant->CanSeeMember(*Front, Driving.Seat))
		{
			Finish(Approach, TEXT("donor no longer visible"));
			return;
		}
		StepFront(Approach, *Source, *Host, *Front, Now, bCanRepath);
	}
}

bool PDMerge::Net::CanContinueMerge(const ASquadController& Source, const AActor& Host, const uint64 ExecutionSerial,
	TSharedPtr<const FPDMergeOrderGrant>& OutGuestGrant)
{
	OutGuestGrant.Reset();
	const TSharedRef<FApproach>* const Current = Approaches.Find(&Source);
	if (not Current || Current->Get().Serial != ExecutionSerial || Current->Get().Host.Get() != &Host
		|| not Matches(Current->Get().Source.Get(), ExecutionSerial))
	{
		return false;
	}
	const TSharedRef<FApproach> Live = *Current;
	const FApproach& Approach = Live.Get();
	const auto& Grant = Approach.Grant;
	if (not Grant)
	{
		return true;
	}
	const FPDMergeOrderDriver Driving = Grant->AcceptedDriver(Source, Host);
	if (not Driving.Seat)
	{
		return false;
	}
	FPDMergeSourceSnapshot State;
	if (not PDMerge::ReadSource(Source, State) || State.ExecutionSerial != ExecutionSerial || State.Host.Get() != &Host)
	{
		return false;
	}
	if (State.Phase != EPDMergePhase::Feeding)
	{
		return true;
	}
	const ASquadUnit* const Member = State.FeedingMember.Get();
	if (not Member || not Grant->CanSeeMember(*Member, Driving.Seat))
	{
		return false;
	}
	if (Grant->Driver != FRTSMatchSlots::Guest)
	{
		return true;
	}
	ASquadController* const LiveSource = Approach.Source.Get();
	const UCommandData* const Queue = LiveSource ? LiveSource->GetIsValidCommandData() : nullptr;
	const FPDMergeOffer* const Offer = IsValid(Queue) ? FindOffer(*Queue, Approach.OfferId) : nullptr;
	if (not Offer || Offer->Grant != Grant)
	{
		return false;
	}
	const auto Proof = PDMergeOrders::GuestGrantForPayment(*Offer, State, Host, ExecutionSerial);
	if (not Proof)
	{
		return false;
	}
	if (Proof->CanPublishGuestProof(Driving))
	{
		OutGuestGrant = Proof;
	}
	return true;
}

int32 PDMergeOrders::StoreOffer(UCommandData& Queue, const FPDMergeOffer& Offer)
{
	FOffersById& Offers = QueuedOffers.FindOrAdd(FObjectKey(&Queue));
	int32 OfferId;
	do
	{
		LastOfferId = (LastOfferId % MAX_int32) + 1;
		OfferId = static_cast<int32>(LastOfferId);
	}
	while (Offers.Contains(OfferId));
	Offers.Add(OfferId, Offer);
	return OfferId;
}

bool PDMergeOrders::HasOffer(const UCommandData& Queue, const int32 OfferId)
{
	return FindOffer(Queue, OfferId) != nullptr;
}

bool PDMergeOrders::CanStartAcceptedMerge(AActor* SourceActor, const FQueueCommand& Entry)
{
	auto* const Source = Cast<ASquadController>(SourceActor);
	auto* const Host = Entry.TargetActor.Get();
	if (Entry.CommandType != EAbilityID::IdPDMerge || not IsValid(Source) || Source->IsActorBeingDestroyed() || not IsValid(Host))
	{
		return false;
	}
	const UCommandData* const Queue = Source->GetIsValidCommandData();
	const FPDMergeOffer* const Offer = IsValid(Queue) ? FindOffer(*Queue, Entry.CustomType) : nullptr;
	return Offer && Offer->Grant && Offer->Grant->Owner == Entry.OrderSeat && Offer->Grant->Driver == Entry.OrderViewer
		&& Offer->Grant->AcceptedDriver(*Source, *Host).Seat != 0;
}

void PDMergeOrders::DropOffer(const UCommandData& Queue, const int32 OfferId)
{
	const FObjectKey QueueKey(&Queue);
	if (FOffersById* Offers = QueuedOffers.Find(QueueKey))
	{
		Offers->Remove(OfferId);
		if (Offers->IsEmpty())
		{
			QueuedOffers.Remove(QueueKey);
		}
	}
}

void PDMergeOrders::Start(AActor* Owner, AActor* Host, const UCommandData& Queue, const int32 OfferId, const uint64 Serial)
{
	ASquadController* Source = Cast<ASquadController>(Owner);
	if (not Matches(Source, Serial))
	{
		return;
	}
	const TSharedRef<FApproach> Live = MakeShared<FApproach>();
	FApproach& Approach = Live.Get();
	Approach.Source = Source;
	Approach.Host = Host;
	Approach.Serial = Serial;
	const FPDMergeOffer* Stored = FindOffer(Queue, OfferId);
	if (not IsValid(Host) || Stored == nullptr
		|| not PDMerge::GetSettings(*Host, Approach.Settings) || not PDMerge::CanFitGift(*Host))
	{
		Finish(Approach, TEXT("invalid target, offer, settings or slot"));
		return;
	}
	const FPDMergeOffer Offer = *Stored;
	Approach.Grant = Offer.Grant;
	Approach.OfferId = OfferId;
	if (Approach.Grant && not Approach.Grant->AcceptedDriver(*Source, *Host).Seat)
	{
		Finish(Approach, TEXT("order permission lost before start"));
		return;
	}
	Approach.Owner = FRTSPlayers::GetOwningPlayerOfActor(Source);
	Approach.WaitingPlace = FindWaitingPlace(*Host);
	for (const ASquadUnit* Member : Source->GetSquadUnitsForNetRoster())
	{
		const UCapsuleComponent* Capsule = IsValid(Member) ? Member->GetCapsuleComponent() : nullptr;
		if (IsValid(Capsule))
		{
			// Leave room for both goals to shift when they project to nearby navmesh.
			Approach.WaitingSpacing = FMath::Max(Approach.WaitingSpacing, Capsule->GetScaledCapsuleRadius() * 3.0);
		}
	}
	constexpr int32 FullCrawlerPack = 6;
	Approach.WaitingDepth = PDMergeApproach::WaitingPackDepth(
		FMath::Max(FullCrawlerPack, Source->GetSquadUnitsCount()), Approach.WaitingSpacing);
	Approaches.Add(Approach.Source, Live);
	const bool bReserved = PDMerge::Reserve(*Source, *Host, Offer, Serial) == EPDMergeResult::Allowed;
	Source = Approach.Source.Get();
	Host = Approach.Host.Get();
	if (not Matches(Source, Serial))
	{
		if (bReserved && IsValid(Source) && not Source->IsActorBeingDestroyed())
		{
			PDMerge::Release(*Source, Serial);
		}
		return;
	}
	if (not bReserved || not IsValid(Host) || not PDMerge::HasReservation(*Source, Serial))
	{
		Finish(Approach, TEXT("reservation refused or lost"));
		return;
	}
	Approach.Lane = (Source->GetActorLocation() - Host->GetActorLocation()).GetSafeNormal2D();
	if (Approach.Lane.IsNearlyZero())
	{
		Approach.Lane = FVector::ForwardVector;
	}
	// Preserve consent order so the next donor starts in the first waiting row, even if the roster differs.
	const auto Members = CopyMembers(*Source);
	for (const TWeakObjectPtr<ASquadUnit>& Candidate : Offer.Members)
	{
		if (Candidate.IsValid() && Members.Contains(Candidate))
		{
			Approach.WaitingOrder.AddUnique(Candidate);
		}
	}
	for (const TWeakObjectPtr<ASquadUnit>& WeakMember : Members)
	{
		Approach.WaitingOrder.AddUnique(WeakMember);
	}
	for (const TWeakObjectPtr<ASquadUnit>& WeakMember : Members)
	{
		if (not Matches(Approach.Source.Get(), Serial))
		{
			return;
		}
		if (ASquadUnit* Member = WeakMember.Get(); IsValid(Member) && CanWalk(*Member))
		{
			Member->HoldPDMergePosition();
		}
	}
	Source = Approach.Source.Get();
	if (not Matches(Source, Serial))
	{
		return;
	}
	Source->GetWorld()->GetTimerManager().SetTimer(Approach.Timer,
		FTimerDelegate::CreateWeakLambda(Source, [Live]() { Step(Live); }), Approach.Settings.StepSeconds, true);
}

void PDMergeOrders::Terminate(ASquadController& Source, const uint64 Serial)
{
	const TSharedRef<FApproach>* Found = Approaches.Find(&Source);
	if (Found == nullptr || Found->Get().Serial != Serial)
	{
		return;
	}
	RemoveApproach(Source, TEXT("stopped or replaced"));
	const TWeakObjectPtr<ASquadController> WeakSource(&Source);
	const auto Members = CopyMembers(Source);
	for (const TWeakObjectPtr<ASquadUnit>& WeakMember : Members)
	{
		const ASquadController* LiveSource = WeakSource.Get();
		if (not IsValid(LiveSource) || LiveSource->IsActorBeingDestroyed())
		{
			return;
		}
		if (ASquadUnit* Member = WeakMember.Get(); IsValid(Member))
		{
			Member->EndPDMergeMovement();
		}
	}
	if (ASquadController* LiveSource = WeakSource.Get(); IsValid(LiveSource) && not LiveSource->IsActorBeingDestroyed())
	{
		PDMerge::Release(*LiveSource, Serial);
	}
}

void PDMergeOrders::Abandon(ASquadController& Source, const UCommandData* Queue)
{
	if (not Source.IsA<APDCrawlerSquad>())
	{
		return;
	}
	RemoveApproach(Source, TEXT("pack teardown"));
	if (Queue)
	{
		QueuedOffers.Remove(FObjectKey(Queue));
	}
}
