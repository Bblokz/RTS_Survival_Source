#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeSubsystem.h"
#include "Engine/World.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Net/PDMergeIntegration.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowedActor/TowedActor.h"
#include "RTS_Survival/RTSComponents/TowMechanic/VehicleTow/VehicleTow.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawler.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawlerSquad.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackPhysicsMovementComp/TrackPhysicsMovement.h"

namespace PDMerge::Core
{
	void MarkPermanentSpawn(AActor& Unit)
	{
		if (not IsValid(&Unit) || Unit.IsActorBeingDestroyed() || not IsSupportedClass(Unit) || not HasAuthority(Unit))
		{
			return;
		}
		if (UPDMergeSubsystem* WorldState = Subsystem(Unit); IsValid(WorldState))
		{
			WorldState->MarkPermanent(Unit);
		}
	}

	void FInitialCrawlerRoster::Capture(const bool bRosterReady, TArray<FObjectKey> Members)
	{
		if (bRosterReady && not bM_Captured)
		{
			bM_Captured = true;
			M_Members = MoveTemp(Members);
		}
	}

	TArray<FObjectKey> FInitialCrawlerRoster::TakeMembers(const TConstArrayView<FObjectKey> PresentMembers)
	{
		TArray<FObjectKey> Eligible = MoveTemp(M_Members);
		Eligible.RemoveAll([PresentMembers](const FObjectKey Key) { return not PresentMembers.Contains(Key); });
		return Eligible;
	}

	bool HasGiftGrant(const UCommandData& Data)
	{
		return Data.GetHasAbilityGrant(EAbilityID::IdPDGift, Crawler);
	}

	bool CanSettle(const AActor& Host, const ASquadUnit& Member, const float SpeedLimit)
	{
		const APDVehicle* Vehicle = Cast<APDVehicle>(&Host);
		const UTrackPhysicsMovement* Tracks = IsValid(Vehicle) ? Vehicle->GetTrackPhysicsMovement() : nullptr;
		const UCharacterMovementComponent* Movement = Member.GetCharacterMovement();
		return IsValid(Tracks) && Tracks->GetIsWithoutOrder() && IsValid(Movement)
			&& not Movement->HasAnimRootMotion() && not Movement->HasRootMotionSources()
			&& IsSettled(Host.GetVelocity(), Member.GetVelocity(), SpeedLimit);
	}

	bool HasPermanentOrigin(const AActor& Actor)
	{
		if (not IsValid(&Actor) || Actor.IsActorBeingDestroyed())
		{
			return false;
		}
		if (IsGuest(Actor))
		{
			return (IsSupportedClass(Actor) || Actor.IsA<APDCrawler>()) && Net::IsGuestOriginal(Actor);
		}
		const UPDMergeSubsystem* WorldState = Subsystem(Actor);
		return HasAuthority(Actor) && IsValid(WorldState) && WorldState->HasPermanentOrigin(Actor);
	}

	bool IsSupportedClass(const AActor& Actor)
	{
		return Actor.IsA<APDCrawlerSquad>() || Actor.IsA<APDRam>() || Actor.IsA<APDQuillWalker>();
	}

	uint8 Pick(const AActor& Actor)
	{
		const URTSComponent* RTS = Actor.FindComponentByClass<URTSComponent>();
		if (not IsValid(RTS))
		{
			return 0;
		}
		if (RTS->GetUnitType() == EAllUnitType::UNType_Squad && Actor.IsA<APDCrawlerSquad>()
			&& RTS->GetSubtypeAsSquadSubtype() == ESquadSubtype::Squad_PD_Crawlers)
		{
			return Crawler;
		}
		if (RTS->GetUnitType() != EAllUnitType::UNType_Tank)
		{
			return 0;
		}
		const ETankSubtype Subtype = RTS->GetSubtypeAsTankSubtype();
		if (Subtype == ETankSubtype::Tank_PD_Ram && Actor.IsA<APDRam>())
		{
			return Ram;
		}
		return Subtype == ETankSubtype::Tank_PD_QuillWalker && Actor.IsA<APDQuillWalker>() ? QuillWalker : 0;
	}

	uint8 Owner(const AActor& Actor)
	{
		const URTSComponent* RTS = Actor.FindComponentByClass<URTSComponent>();
		return IsValid(RTS) ? RTS->GetOwningPlayer() : 0;
	}

	bool HasAuthority(const AActor& Actor)
	{
		return Actor.HasAuthority() && not IsGuest(Actor);
	}

	bool IsGuest(const AActor& Actor)
	{
		return FRTSNetRole::GetIsConnectedClient(Actor);
	}

	bool IsHostAlive(const AActor& Actor)
	{
		const UHealthComponent* Health = Actor.FindComponentByClass<UHealthComponent>();
		return IsValid(&Actor) && not Actor.IsActorBeingDestroyed() && IsValid(Health)
			&& IsEligibleHealth(Health->GetCurrentHealth(), Health->GetMaxHealth(), 0.f);
	}

	bool CanUseHost(const AActor& Actor)
	{
		const APDVehicle* Vehicle = Cast<APDVehicle>(&Actor);
		if (not IsValid(Vehicle) || not HasPermanentOrigin(Actor) || not IsHostAlive(Actor)
			|| not FRTSPlayers::IsValidPlayer(Owner(Actor))
			|| Vehicle->GetIsLyingDead() || Vehicle->GetIsSwallowed() || IsValid(Actor.GetAttachParentActor()))
		{
			return false;
		}
		// Match ATankMaster::GetIsInTow on both ends of a tow using the public components.
		const UVehicleTowComponent* Tractor = Actor.FindComponentByClass<UVehicleTowComponent>();
		const UTowedActorComponent* Load = Actor.FindComponentByClass<UTowedActorComponent>();
		if ((IsValid(Tractor) && not Tractor->IsTowFree()) || (IsValid(Load) && not Load->IsTowFree()))
		{
			return false;
		}
		const UCargo* Cargo = Actor.FindComponentByClass<UCargo>();
		return not IsValid(Cargo) || Cargo->GetIsEmpty();
	}

	bool CanUseSource(const ASquadController& Source)
	{
		if (not IsValid(&Source) || Source.IsActorBeingDestroyed() || Pick(Source) != Crawler
			|| not HasPermanentOrigin(Source) || (not IsGuest(Source) && not Source.GetIsSquadFullyLoadedAndInitialized())
			|| Source.GetIsInParachuteDrop() || not FRTSPlayers::IsValidPlayer(Owner(Source))
			|| IsValid(Source.GetAttachParentActor()))
		{
			return false;
		}
		const UCargoSquad* Cargo = Source.FindComponentByClass<UCargoSquad>();
		if (IsGuest(Source))
		{
			return not IsValid(Cargo) || not Cargo->GetIsInsideCargo();
		}
		const EAbilityID Active = const_cast<ASquadController&>(Source).GetActiveCommandID();
		return (not IsValid(Cargo) || not Cargo->GetIsInsideCargo())
			&& Active != EAbilityID::IdReinforceSquad;
	}

	bool CanUseMember(const ASquadUnit& Member, const FPDMergeSettings& Settings)
	{
		if (not CanKeepMember(Member, Settings))
		{
			return false;
		}
		return IsGuest(Member) || Member.GetCharacterMovement()->IsMovingOnGround();
	}

	// A temporary fall during knockback must not discard an already reserved survivor.
	bool CanKeepMember(const ASquadUnit& Member, const FPDMergeSettings& Settings)
	{
		if (not IsValid(&Member) || Member.IsActorBeingDestroyed() || not HasPermanentOrigin(Member)
			|| not Member.IsA<APDCrawler>() || Member.GetIsHostDrivenPuppet() != IsGuest(Member)
			|| Member.GetIsInParachuteDrop() || Member.GetIsSquadInsideCargo() || IsValid(Member.GetAttachParentActor()))
		{
			return false;
		}
		const UCharacterMovementComponent* Movement = Member.GetCharacterMovement();
		const UHealthComponent* Health = Member.FindComponentByClass<UHealthComponent>();
		return (IsGuest(Member) || (IsValid(Movement) && (Movement->IsMovingOnGround() || Movement->IsFalling()))) && IsValid(Health)
			&& IsEligibleHealth(Health->GetCurrentHealth(), Health->GetMaxHealth(), Settings.MinHealthFraction);
	}

	bool MatchesExecution(ASquadController& Source, const AActor& Host, const uint64 Serial)
	{
		return Serial != 0 && Source.GetDoesCurrentCommandExecutionMatch(EAbilityID::IdPDMerge, Serial)
			&& Source.GetActiveCommandTargetActor() == &Host;
	}

	void SortOffer(FPDMergeOffer& Offer, const AActor& Host)
	{
		const FVector Location = Host.GetActorLocation();
		Offer.Members.Sort([Location](const TWeakObjectPtr<ASquadUnit>& Left, const TWeakObjectPtr<ASquadUnit>& Right)
		{
			const ASquadUnit* LeftMember = Left.Get();
			const ASquadUnit* RightMember = Right.Get();
			const double LeftDistance = FVector::DistSquared(LeftMember->GetActorLocation(), Location);
			const double RightDistance = FVector::DistSquared(RightMember->GetActorLocation(), Location);
			return LeftDistance != RightDistance ? LeftDistance < RightDistance
				: LeftMember->GetUniqueID() < RightMember->GetUniqueID();
		});
	}

	UPDMergeSubsystem* Subsystem(const AActor& Actor)
	{
		const UWorld* World = Actor.GetWorld();
		return IsValid(World) ? World->GetSubsystem<UPDMergeSubsystem>() : nullptr;
	}

	UPDMergeComponent* Component(const AActor& Actor)
	{
		return Actor.FindComponentByClass<UPDMergeComponent>();
	}
}

