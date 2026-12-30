#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftHit.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDPoisonSubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace
{
	void IgnoreBody(FCollisionQueryParams& Params, const AActor& Actor)
	{
		Params.AddIgnoredActor(&Actor);
		TArray<AActor*> Children;
		Actor.GetAllChildActors(Children);
		Params.AddIgnoredActors(Children);
	}

	bool HitBody(const FHitResult& Hit, const ASquadUnit& Soldier)
	{
		const AActor* HitActor = Hit.GetActor();
		return IsValid(HitActor) && (HitActor == &Soldier || HitActor->GetParentActor() == &Soldier ||
			HitActor->GetAttachParentActor() == &Soldier);
	}

	ASquadUnit* FindHitSoldier(const FHitResult& Hit)
	{
		AActor* const HitActor = Hit.GetActor();
		if (not IsValid(HitActor))
		{
			return nullptr;
		}
		if (ASquadUnit* const Body = Cast<ASquadUnit>(HitActor))
		{
			return Body;
		}
		if (ASquadUnit* const Parent = Cast<ASquadUnit>(HitActor->GetParentActor()))
		{
			return Parent;
		}
		return Cast<ASquadUnit>(HitActor->GetAttachParentActor());
	}

	// The Walker pivot can sit below the street. The Ram bow is already raised. Project just
	// the cover ray to knee height under either origin, leaving the actual weapon origin intact.
	FVector AimCoverStart(const AActor& Source, const FPDGiftCast& Cast)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PDMergeAimFloor), false);
		IgnoreBody(Params, Source);
		FHitResult Floor;
		if (Source.GetWorld()->LineTraceSingleByChannel(Floor, Cast.Origin + PDMergeGifts::GroundClearance,
			Cast.Origin - FVector::UpVector * 200., COLLISION_TRACE_LANDSCAPE, Params) && Floor.ImpactNormal.Z > 0.)
		{
			return Floor.ImpactPoint + PDMergeGifts::GroundClearance;
		}
		return Cast.Shape == EPDGiftShape::Fan ? Cast.Origin : Cast.Origin + PDMergeGifts::GroundClearance;
	}

	bool PassAimBody(ASquadUnit& Soldier, const int32 Owner, const EPDGiftShape Shape, const bool bCapture)
	{
		const bool bFan = Shape == EPDGiftShape::Fan;
		const bool bVisible = (not bFan || bCapture)
			&& RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(&Soldier, Soldier.GetOwningPlayer(), Owner);
#if RTS_WITH_MAP_TESTS
		if (bCapture)
		{
			const bool bEligible = PDMergeGifts::CanHit(Soldier, Owner);
			UE_LOG(LogTemp, Display,
				TEXT("PD_GIFT_PLACEMENT body=%s owner=%d viewer=%d fan=%d age_s=%.3f visible=%d canHit=%d oldReason=%s pass=%d"),
				*Soldier.GetName(), Soldier.GetOwningPlayer(), Owner, bFan, Soldier.GetGameTimeSinceCreation(),
				bVisible, bEligible, not bFan ? TEXT("wire_body") : not bEligible ? TEXT("can_hit_false")
				: not bVisible ? TEXT("not_visible") : TEXT("passed"), bFan || not bVisible);
		}
#endif
		return bFan || not bVisible;
	}

	bool TraceSting(const AActor& Source, const int32 Owner, const FVector& From, const FVector& To,
	                FHitResult& OutHit, const ASquadUnit* IgnoredCrosser = nullptr, const AActor* IgnoredHitPart = nullptr)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PDMergeSting), false);
		IgnoreBody(Params, Source);
		Params.AddIgnoredActor(IgnoredHitPart);
		if (IsValid(IgnoredCrosser))
		{
			IgnoreBody(Params, *IgnoredCrosser);
		}
		FRTSPlayerCollision::ApplyWeaponIgnoreMask(Params, Owner);
		return Source.GetWorld()->LineTraceSingleByChannel(
			OutHit, From, To, FRTSPlayerCollision::GetWeaponTraceChannel(Owner), Params);
	}

	UPrimitiveComponent* FindTargetBody(const ASquadUnit& Soldier, const int32 Owner)
	{
		const ECollisionChannel Channel = FRTSPlayerCollision::GetWeaponTraceChannel(Owner);
		for (UPrimitiveComponent* const Body :
		     {static_cast<UPrimitiveComponent*>(Soldier.GetCapsuleComponent()),
		      static_cast<UPrimitiveComponent*>(Soldier.GetMesh())})
		{
			if (IsValid(Body) && Body->IsQueryCollisionEnabled() && Body->GetCollisionResponseToChannel(Channel) == ECR_Block)
			{
				return Body;
			}
		}
		return nullptr;
	}

	bool FindArmedContact(const FPDGiftCast& Cast, const FPDMergeSettings& Settings, const FVector& From,
	                      const FVector& To, const double Start, const double End, FVector& Contact, double& Seconds)
	{
		const double WindowStart = FMath::Max(Start, PDMergeGifts::Arms(Cast, Settings));
		const double Expires = PDMergeGifts::Expiry(Cast, Settings);
		const double WindowEnd = FMath::Min(End, Expires);
		if (WindowStart > WindowEnd || WindowStart >= Expires)
		{
			return false;
		}
		const FVector AtStart = PDMergeGifts::PositionAt(From, To, Start, End, WindowStart);
		const FVector AtEnd = PDMergeGifts::PositionAt(From, To, Start, End, WindowEnd);
		double Fraction = 0.0;
		if (not PDMergeGifts::FirstWireContact(Cast, Settings, AtStart, AtEnd, Fraction) ||
			(WindowEnd == Expires && Fraction >= 1.0))
		{
			return false;
		}
		Seconds = FMath::Lerp(WindowStart, WindowEnd, Fraction);
		Contact = PDMergeGifts::PositionAt(From, To, Start, End, Seconds);
		return PDMergeGifts::IsArmedAt(Cast, Settings, Seconds);
	}
}

bool PDMergeGifts::CanHit(ASquadUnit& Soldier, const int32 Owner)
{
	if (not Soldier.CanBeDamaged() || not Soldier.GetActorEnableCollision() || Soldier.GetAttachParentActor() ||
		not FRTSPlayers::AreHostile(Owner, Soldier.GetOwningPlayer()) ||
		FRTSNetRole::GetIsLingeringDeadPawn(&Soldier) || Soldier.GetIsSquadInsideCargo() ||
		not Soldier.IsUnitAlive())
	{
		return false;
	}
	const UCharacterMovementComponent* Movement = Soldier.GetCharacterMovement();
	return IsValid(Movement) && Movement->IsMovingOnGround() && FindTargetBody(Soldier, Owner) != nullptr;
}

bool PDMergeGifts::HasClearLine(const AActor& Source, const int32 Owner, const FVector& From, const FVector& To,
                              const ASquadUnit* ContactSoldier)
{
	FHitResult Hit;
	return not TraceSting(Source, Owner, From, To, Hit, ContactSoldier);
}

bool PDMergeGifts::HasClearAimLine(const AActor& Source, const int32 Owner, const FPDGiftCast& Cast,
                                    FHitResult* OutBlocker, int32* OutPassed)
{
	const FVector From = AimCoverStart(Source, Cast);
	const FVector To = Cast.Aim + GroundClearance;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PDMergeAim), false);
	IgnoreBody(Params, Source);
	FRTSPlayerCollision::ApplyWeaponIgnoreMask(Params, Owner);
	FHitResult Hit;
	int32 Passed = 0;
	// Ignore each passed body for this click only. Restart the entire segment so a wall
	// inside a capsule still blocks. A body-count cutoff would disclose a hidden crowd.
	while (Source.GetWorld()->LineTraceSingleByChannel(Hit, From, To, FRTSPlayerCollision::GetWeaponTraceChannel(Owner), Params))
	{
		ASquadUnit* const Soldier = FindHitSoldier(Hit);
		if (not IsValid(Soldier) || not PassAimBody(*Soldier, Owner, Cast.Shape, OutBlocker != nullptr))
		{
			if (OutBlocker)
			{
				*OutBlocker = Hit;
			}
			if (OutPassed)
			{
				*OutPassed = Passed;
			}
			return false;
		}
		IgnoreBody(Params, *Soldier);
		Params.AddIgnoredActor(Hit.GetActor());
		Params.AddIgnoredComponent(Hit.GetComponent());
		++Passed;
	}
	if (OutPassed)
	{
		*OutPassed = Passed;
	}
	return true;
}

PDMergeGifts::FGiftCandidate PDMergeGifts::MakeCandidate(ASquadUnit& Soldier, const FVector& Position, const double Metric)
{
	const ASquadController* const Squad = Soldier.GetHasSquadController() ? Soldier.GetSquadControllerChecked().Get() : nullptr;
	return {&Soldier, Position, {Metric, IsValid(Squad) ? Squad->GetUniqueID() : Soldier.GetUniqueID(), Soldier.GetUniqueID()}};
}

TOptional<PDMergeGifts::FGiftCandidate> PDMergeGifts::FirstCrossing(
	const AActor& Source, const int32 Owner, const FPDGiftCast& Cast, const FPDMergeSettings& Settings,
	const FWireSample& Previous, const FWireSample& Current)
{
	if (Current.Seconds < Arms(Cast, Settings) || Previous.Seconds >= Expiry(Cast, Settings))
	{
		return {};
	}
	TOptional<FGiftCandidate> First;
	for (const auto& Entry : Current.Feet)
	{
		const FVector* const Start = Previous.Feet.Find(Entry.Key);
		const FVector From = Start ? *Start : Entry.Value;
		ASquadUnit* const Soldier = Entry.Key.Get();
		FVector Contact;
		double Seconds = 0.0;
		if (not IsValid(Soldier) ||
			not FindArmedContact(Cast, Settings, From, Entry.Value, Start ? Previous.Seconds : Current.Seconds,
			                     Current.Seconds, Contact, Seconds) ||
			not CanHit(*Soldier, Owner))
		{
			continue;
		}
		const FGiftCandidate Candidate = MakeCandidate(*Soldier, Contact, Seconds);
		if ((not First.IsSet() || Candidate.Priority < First.GetValue().Priority) &&
			HasClearLine(Source, Owner, Cast.Aim + GroundClearance, Contact + GroundClearance, Soldier))
		{
			First = Candidate;
		}
	}
	return First;
}

TOptional<PDMergeGifts::FGiftCandidate> PDMergeGifts::FWireState::Advance(
	const AActor& Source, const int32 Owner, const FPDGiftCast& Cast, const FPDMergeSettings& Settings,
	FWireSample& Current)
{
	if (bM_Finished)
	{
		return {};
	}
	const TOptional<FGiftCandidate> Crossing = FirstCrossing(Source, Owner, Cast, Settings, M_Previous, Current);
	bM_Finished = Crossing.IsSet() || Current.Seconds >= Expiry(Cast, Settings);
	if (not bM_Finished)
	{
		for (const TWeakObjectPtr<ASquadUnit>& Soldier : Current.Departed)
		{
			Current.Feet.Remove(Soldier);
		}
		Current.Departed.Reset();
		M_Previous = MoveTemp(Current);
	}
	return Crossing;
}

void UPDMergeGiftHit::Init(const FWeaponData& Payload, const int32 Owner, const float DamageMultiplier)
{
	OwningPlayer = Owner;
	WeaponData = Payload;
	WeaponData.BaseDamage *= DamageMultiplier;
}

EPDMergeGiftHit UPDMergeGiftHit::Sting(AActor& Source, ASquadUnit& Soldier, const FVector& From,
                                    const FVector& SampledCentre, const ASquadUnit* ContactSoldier)
{
	UWorld* const HitWorld = Source.GetWorld();
	if (not IsValid(HitWorld) || not Source.HasAuthority() || not Soldier.HasAuthority() ||
		FRTSNetRole::GetIsConnectedClient(HitWorld) || not PDMergeGifts::CanHit(Soldier, OwningPlayer))
	{
		return EPDMergeGiftHit::Miss;
	}
	FHitResult Hit;
	if (TraceSting(Source, OwningPlayer, From, SampledCentre, Hit, ContactSoldier == &Soldier ? nullptr : ContactSoldier))
	{
		if (not HitBody(Hit, Soldier))
		{
			return EPDMergeGiftHit::Miss;
		}
	}
	else
	{
		// A swept sample may place the soldier off its current collision body. Only an unobstructed ray can use it.
		UPrimitiveComponent* const Body = FindTargetBody(Soldier, OwningPlayer);
		Hit = FHitResult(&Soldier, Body, SampledCentre, (From - SampledCentre).GetSafeNormal());
		Hit.TraceStart = From;
		Hit.TraceEnd = SampledCentre;
	}

	// Like native Sting, give the contact normal of a square puncture to the ordinary penetration resolver.
	Hit.ImpactNormal = (From - SampledCentre).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	AActor* HitActor = nullptr;
	const bool bPenetrated = DidTracePen(Hit, HitActor);
	const TWeakObjectPtr<ASquadUnit> Survivor(&Soldier);
	if (bPenetrated)
	{
		const float Damage = FRTSWeaponHelpers::GetDamageWithFlux(WeaponData.BaseDamage, WeaponData.DamageFlux);
		const FDamageEvent Event = FRTSWeaponHelpers::MakeBasicDamageEvent(WeaponData.DamageType);
		const APawn* const HostPawn = Cast<APawn>(&Source);
		AController* const Controller = IsValid(HostPawn) ? HostPawn->GetController() : Source.GetInstigatorController();
#if RTS_WITH_MAP_TESTS
		const FDamageMapTestHooks::FAttackerScope Attacker(OwningPlayer, &Source);
#endif
		(void)Soldier.TakeDamage(Damage, Event, Controller, &Source);
	}
	ASquadUnit* const Living = Survivor.Get();
	UPDPoisonSubsystem* const Poison = HitWorld->GetSubsystem<UPDPoisonSubsystem>();
	if (IsValid(Living) && IsValid(Poison))
	{
		// Native Sting checks poison eligibility on contact even if its direct hit did not penetrate.
		Poison->PoisonSoldier(*Living, PDUnitNumbers::Crawler::PoisonDamagePerSecond, PDUnitNumbers::Crawler::PoisonSeconds);
	}
	return bPenetrated ? EPDMergeGiftHit::Sting : EPDMergeGiftHit::Armour;
}

int32 UPDMergeGiftHit::StingPulse(const FVector& From, TArray<PDMergeGifts::FGiftCandidate>& Candidates,
                                const int32 MaxVictims, TFunctionRef<AActor*()> GetSource,
                                const TWeakObjectPtr<ASquadUnit> Crosser)
{
	Candidates.Sort([](const PDMergeGifts::FGiftCandidate& Left, const PDMergeGifts::FGiftCandidate& Right)
	{
		return Left.Priority < Right.Priority;
	});
	int32 Victims = 0;
	for (const PDMergeGifts::FGiftCandidate& Candidate : Candidates)
	{
		if (Victims >= MaxVictims)
		{
			break;
		}
		AActor* const Source = GetSource();
		if (not IsValid(Source))
		{
			break;
		}
		ASquadUnit* const Soldier = Candidate.Soldier.Get();
		if (not IsValid(Soldier))
		{
			continue;
		}
		// Do not let a rising ray to the chest bypass cover at the far end of a ground burst.
		// Keep the native body trace after this test for armour and actual contact.
		FHitResult Cover;
		if (not Crosser.IsExplicitlyNull() && Crosser.Get() != Soldier &&
			TraceSting(*Source, OwningPlayer, From, Candidate.Feet + PDMergeGifts::GroundClearance, Cover, Crosser.Get(), Soldier)
			&& not HitBody(Cover, *Soldier))
		{
			continue;
		}
		const double BodyHeight = FMath::Max<double>(PDMergeGifts::GroundClearance.Z,
			Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		const FVector Centre = Candidate.Feet + FVector::UpVector * BodyHeight;
		if (Sting(*Source, *Soldier, From, Centre, Crosser.Get()) != EPDMergeGiftHit::Miss)
		{
			++Victims;
		}
	}
	return Victims;
}
