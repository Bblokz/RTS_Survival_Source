#include "RTS_Survival/Units/PurpleDeath/Merge/AI/PDMergePlanner.h"

#include "Algo/AnyOf.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyRetreatController/EnemyRetreatController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/StrategicAIHelpers.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallGate/WallGate.h"
#include "RTS_Survival/FowSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftHit.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeApproach.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace PDMerge::AI
{
	namespace
	{
		constexpr int32 MaxContacts = 32;
		constexpr int32 MaxLocalBodies = 96;

		bool OnHold(const AActor& Actor)
		{
			if (const auto* Squad = Cast<ASquadController>(&Actor))
			{
				return Squad->GetEngagementStance() == ERTSAggroBehaviour::Stance_HoldPosition;
			}
			const auto* Tank = Cast<ATankMaster>(&Actor);
			return not Tank || Tank->GetEngagementStance() == ERTSAggroBehaviour::Stance_HoldPosition;
		}

		double QuietSeconds(const AActor& Actor)
		{
			const auto* RTS = Actor.FindComponentByClass<URTSComponent>();
			return IsValid(RTS) ? double(RTS->GetSecondsSinceLastCombatEvent()) : 0.0;
		}

		float HealthFraction(const AActor& Actor)
		{
			const auto* Health = Actor.FindComponentByClass<UHealthComponent>();
			return IsValid(Health) && Health->GetMaxHealth() > 0.f ? Health->GetHealthPercentage() : 0.f;
		}

		bool CanSee(const AActor& Observer, AActor& Target, const int32 Owner)
		{
			if (not RTSFunctionLibrary::RTSIsVisibleTarget(&Target, Owner))
			{
				return false;
			}
			if (const auto* Grid = URTSHostVisibilitySubsystem::GetIfActive(&Observer); Grid && Grid->GetHasPicture())
			{
				return Grid->GetIsLocationVisibleToPlayer(Target.GetActorLocation(), Owner);
			}
			const auto* Vision = Observer.FindComponentByClass<UFowComp>();
			return IsValid(Vision) && Vision->IsActive() && not Vision->Retired() && Vision->GetIsVisionSource()
				&& Vision->GetVisionOwner() == Owner && FVector::DistSquared2D(Observer.GetActorLocation(), Target.GetActorLocation()) <= FMath::Square(Vision->GetVisionRadius());
		}

		bool HasDefendedGap(const AActor& Host, const FVector& Defender, const int32 Owner)
		{
			const FVector Approach = Defender - Host.GetActorLocation();
			if (FVector::DotProduct(Host.GetActorForwardVector(), Approach.GetSafeNormal2D()) <= 0.0)
			{
				return false;
			}
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(PDMergeAIGap), false, &Host);
			FRTSPlayerCollision::ApplyWeaponIgnoreMask(Params, Owner);
			if (not Host.GetWorld()->LineTraceSingleByChannel(Hit, Host.GetActorLocation(), Defender,
			                                                FRTSPlayerCollision::GetWeaponTraceChannel(Owner), Params))
			{
				return false;
			}
			AWallGate* Gate = Cast<AWallGate>(Hit.GetActor());
			return IsValid(Gate) && FRTSPlayers::IsActorHostileToPlayer(Gate, Owner) && CanSee(Host, *Gate, Owner);
		}

		int32 BodiesFor(const int32 Points, const int32 Weight)
		{
			return Points > 0 && Weight > 0 ? 1 + (Points - 1) / Weight : 0;
		}
	}

	struct FPlanner::FEvaluation
	{
		const FStrategicAIBlackboard* Blackboard = nullptr;
		const UEnemyFormationController* Formations = nullptr;
		const UEnemyRetreatController* Retreats = nullptr;
		TConstArrayView<TWeakObjectPtr<AActor>> RetreatUnits;
		int32 Owner = 0;
		double Now = 0.0;
		bool bStrategyAllows = false;
		bool bAllowInvestment = false;

		bool Allows(AActor& Actor, const EAbilityID AllowedCommand, const bool bAllowAttack = false) const
		{
			if (not bStrategyAllows || not Actor.HasAuthority() || not RTSFunctionLibrary::RTSIsValid(&Actor)
				|| FRTSPlayers::GetOwningPlayerOfActor(&Actor) != Owner || not Blackboard->IdleDirectControlUnits.Contains(&Actor)
				|| FStrategicAIHelpers::GetIsExcludedFromEnemyUnitPools(&Actor)
				|| Formations->GetIsUnitInActiveFormation(&Actor) || Formations->GetIsUnitMovingToFormationWaypoint(&Actor)
				|| Algo::AnyOf(RetreatUnits, [&Actor](const TWeakObjectPtr<AActor>& Unit) { return Unit.Get() == &Actor; }) || Retreats->GetIsUnitRetreating(&Actor) || OnHold(Actor))
			{
				return false;
			}
			ICommands* Commands = Cast<ICommands>(&Actor);
			const UCommandData* Data = Commands ? Commands->GetIsValidCommandData() : nullptr;
			if (not IsValid(Data) || Data->GetIsCommandExecutionHeld() || (AllowedCommand != EAbilityID::IdPDMerge && (Data->GetHasQueuedMovementCommandAfterActive()
					|| Commands->GetMustFinishActiveCommandBeforeNewOrder())))
			{
				return false;
			}
			const EAbilityID Active = Commands->GetActiveCommandID();
			return Active == AllowedCommand || (bAllowAttack && Active == EAbilityID::IdAttack);
		}
	};

	bool IsCandidate(const URTSComponent& Unit, const bool bSquad)
	{
		if (bSquad)
		{
			return Unit.GetUnitType() == EAllUnitType::UNType_Squad
				&& Unit.GetSubtypeAsSquadSubtype() == ESquadSubtype::Squad_PD_Crawlers;
		}
		return Unit.GetUnitType() == EAllUnitType::UNType_Tank
			&& (Unit.GetSubtypeAsTankSubtype() == ETankSubtype::Tank_PD_Ram
				|| Unit.GetSubtypeAsTankSubtype() == ETankSubtype::Tank_PD_QuillWalker);
	}

	void FPlanner::SetCandidates(TArray<TWeakObjectPtr<AActor>>&& Candidates)
	{
		TArray<TWeakObjectPtr<AActor>> Hosts;
		TArray<TWeakObjectPtr<ASquadController>> Packs;
		for (const TWeakObjectPtr<AActor>& Candidate : Candidates)
		{
			AActor* Actor = Candidate.Get();
			if (ASquadController* Pack = Cast<ASquadController>(Actor))
			{
				Packs.Add(Pack);
			}
			else if (IsValid(Actor))
			{
				Hosts.Add(Candidate);
			}
		}
		if (Packs != M_Packs || Hosts != M_Hosts)
		{
			M_Search = {};
			M_Best = {};
		}
		M_Hosts = MoveTemp(Hosts);
		M_Packs = MoveTemp(Packs);
	}

	void FPlanner::Tick(AEnemyController& Controller, TConstArrayView<TWeakObjectPtr<AActor>> RetreatUnits,
	                    const double Now, const int32 Budget, const bool bSquadsAllowed, const bool bTanksAllowed)
	{
		if ((M_Hosts.IsEmpty() && M_Claims.IsEmpty()) || not Controller.HasAuthority()
			|| FRTSNetRole::GetIsConnectedClient(Controller) || Controller.GetWorld()->IsPaused())
		{
			return;
		}
		const auto* Strategy = Controller.GetEnemyStrategicAIComponent();
		const auto* Formations = Controller.GetEnemyFormationController();
		const auto* Retreats = Controller.GetEnemyRetreatController();
		if (not IsValid(Strategy) || not IsValid(Formations) || not IsValid(Retreats))
		{
			EndClaim(Now, M_ClaimBackoffSeconds);
			return;
		}
		bM_HasStrategicResult |= not Strategy->GetLatestStrategicAIResults().PlayerUnitCountsResults.IsEmpty();
		const auto& Blackboard = Strategy->GetStrategicAIBlackboard();
		const int32 Owner = Controller.GetControlledPlayer();
		const bool bAllowed = bTanksAllowed && FRTSPlayers::IsValidAIPlayer(Owner)
			&& FRTS_Statics::GetEnemyControllerForPlayer(&Controller, Owner) == &Controller && bM_HasStrategicResult
			&& Blackboard.StrategicAIMissionSettings.bAllowDirectControlStochasticDecisionTree;
		const FEvaluation Evaluation{&Blackboard, Formations, Retreats, RetreatUnits, Owner, Now, bAllowed,
		                             bAllowed && bSquadsAllowed};
		ReviewClaim(Evaluation);
		if (not bAllowed || Budget < 1 || M_Hosts.IsEmpty())
		{
			M_Search = {};
			M_Best = {};
			return;
		}
		M_NextHostIndex %= M_Hosts.Num();
		AActor* Host = M_Hosts[M_NextHostIndex++].Get();
		FPDMergeSettings Settings;
		if (not IsValid(Host) || not GetSettings(*Host, Settings) || Now < Settings.AIStartSeconds)
		{
			return;
		}
		const TWeakObjectPtr<AActor> WeakHost(Host);
		if (Evaluation.Allows(*Host, EAbilityID::IdIdle, true))
		{
			const auto Visible = Observe(*Host, Owner, Now, FMath::Max(Settings.RangeCm, Settings.AIThreatRangeCm));
			ReviewGift(*Host, Visible, Settings, Evaluation);
		}
		Host = WeakHost.Get();
		if (IsValid(Host) && Evaluation.bAllowInvestment && M_Claims.IsEmpty() && Budget > 1)
		{
			ReviewInvestment(Settings, Evaluation, Budget - 1);
		}
	}

	TArray<ASquadUnit*> FPlanner::Observe(AActor& Observer, const int32 Owner, const double Now, const double Radius,
	                                     bool* OutComplete)
	{
		const auto* Grid = URTSHostVisibilitySubsystem::GetIfActive(&Observer);
		const auto* Vision = Observer.FindComponentByClass<UFowComp>();
		const bool bCanSurvey = (Grid && Grid->GetHasPicture()) || (IsValid(Vision) && Vision->IsActive() && not Vision->Retired()
			&& Vision->GetIsVisionSource() && Vision->GetVisionOwner() == Owner);
		if (OutComplete)
		{
			*OutComplete = false;
		}
		if (not bCanSurvey)
		{
			return {};
		}
		FCollisionObjectQueryParams Objects;
		FRTSPlayerCollision::AddObjectTypesForOverlapLogic(Objects, FRTSPlayerCollision::GetOverlapLogicForHostilesOf(Owner));
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(PDMergeAIInfantry), false, &Observer);
		TArray<FOverlapResult> Overlaps;
		Observer.GetWorld()->OverlapMultiByObjectType(Overlaps, Observer.GetActorLocation(), FQuat::Identity, Objects,
		                                             FCollisionShape::MakeSphere(Radius), Params);
		TArray<ASquadUnit*> Visible;
		if (Overlaps.Num() > MaxLocalBodies)
		{
			return Visible;
		}
		if (OutComplete)
		{
			*OutComplete = true;
		}
		for (const FOverlapResult& Overlap : Overlaps)
		{
			ASquadUnit* Soldier = Cast<ASquadUnit>(Overlap.GetActor());
			if (IsValid(Soldier) && not Visible.Contains(Soldier) && CanSee(Observer, *Soldier, Owner)
				&& PDMergeGifts::CanHit(*Soldier, Owner))
			{
				Visible.Add(Soldier);
			}
		}
		Visible.Sort([](const ASquadUnit& Left, const ASquadUnit& Right) { return Left.GetUniqueID() < Right.GetUniqueID(); });
		for (ASquadUnit* Soldier : Visible)
		{
			FContact* Contact = M_Contacts.FindByPredicate([Soldier](const FContact& Entry) { return Entry.Soldier.Get() == Soldier; });
			if (not Contact)
			{
				if (M_Contacts.Num() == MaxContacts)
				{
					M_Contacts.Sort([](const FContact& Left, const FContact& Right) { return Left.Seen > Right.Seen; });
					M_Contacts.Pop(EAllowShrinking::No);
				}
				Contact = &M_Contacts.AddDefaulted_GetRef();
				Contact->Soldier = Soldier;
			}
			if (Contact->Seen != Now)
			{
				Contact->Previous = Contact->Position;
				Contact->PreviousSeen = Contact->Seen;
				Contact->Position = Soldier->GetActorLocation();
				Contact->Seen = Now;
			}
		}
		return Visible;
	}

	bool FPlanner::BuildGiftPoint(const AActor& Host, const ASquadUnit& Soldier, const FPDMergeSettings& Settings,
	                              const double Now, FVector& OutPoint, FVector& OutVelocity) const
	{
		OutPoint = Soldier.GetActorLocation();
		OutVelocity = FVector::ZeroVector;
		if (Settings.Shape != EPDGiftShape::Wire)
		{
			return true;
		}
		const FContact* Contact = M_Contacts.FindByPredicate([&Soldier](const FContact& Entry)
		{
			return Entry.Soldier.Get() == &Soldier;
		});
		if (not Contact || not IsFreshEvidence(Contact->PreviousSeen, Now, Settings.AIMemorySeconds)
			|| Contact->Seen <= Contact->PreviousSeen)
		{
			return false;
		}
		OutVelocity = (Contact->Position - Contact->Previous) / (Contact->Seen - Contact->PreviousSeen);
		const FVector Offset = OutPoint - Host.GetActorLocation();
		const double Speed = -FVector::DotProduct(OutVelocity, Offset.GetSafeNormal2D());
		if (Speed <= 0.0)
		{
			return false;
		}
		const double Projected = Offset.Size2D() - Speed * (Settings.DelaySeconds + Settings.WireLifeSeconds * 0.5);
		const double Range = FMath::Clamp(Projected, double(Settings.MinRangeCm), double(Settings.RangeCm));
		OutPoint = Host.GetActorLocation() + Offset.GetSafeNormal2D() * Range;
		return true;
	}

	bool FPlanner::ReviewGift(AActor& Host, TConstArrayView<ASquadUnit*> Visible, const FPDMergeSettings& Settings,
	                          const FEvaluation& Evaluation)
	{
		if (not CanReviewGift(Evaluation.Now, M_NextGiftPlanSeconds) || Visible.IsEmpty()
			|| not Host.GetVelocity().IsNearlyZero() || CanSpend(Host) != EPDMergeResult::Allowed)
		{
			return false;
		}
		const int32 Tries = FMath::Min(Visible.Num(), FMath::Max(Settings.MaxVictims, Settings.AIMinFanTargets));
		for (int32 Index = 0; Index < Tries; ++Index)
		{
			const ASquadUnit* Soldier = Visible[Index];
			FVector Point;
			FVector Velocity;
			if (not BuildGiftPoint(Host, *Soldier, Settings, Evaluation.Now, Point, Velocity))
			{
				continue;
			}
			FVector Ground;
			FPDGiftCast Cast;
			const EPDMergeResult AimResult = GlobalAbilityHelpers::TryFindGroundLocation(&Host, Point, Ground)
				? Aim(Host, Ground, Cast) : EPDMergeResult::OutOfRange;
			if (AimResult != EPDMergeResult::Allowed)
			{
				continue;
			}
			int32 Targets = 0;
			bool bClosing = false;
			if (Settings.Shape == EPDGiftShape::Fan)
			{
				for (const ASquadUnit* Target : Visible)
				{
					const FVector Position = Target->GetActorLocation();
					Targets += PDMergeGifts::InFan(Cast, Settings, Position)
						&& PDMergeGifts::HasClearLine(Host, Evaluation.Owner, Cast.Origin, Position, Target);
				}
			}
			else
			{
				const FVector AtArm = Soldier->GetActorLocation() + Velocity * Settings.DelaySeconds;
				double Fraction = 0.0;
				bClosing = PDMergeGifts::FirstWireContact(Cast, Settings, AtArm, AtArm + Velocity * Settings.WireLifeSeconds, Fraction);
				Targets = bClosing ? 1 : 0;
			}
			if (CheckGift(Settings.Shape, true, bClosing, Targets, AimResult, Settings) == ERefusal::Allowed
				&& IssueGift(Host, Ground) == ECommandQueueError::NoError)
			{
				M_NextGiftPlanSeconds = GiftReviewDeadline(M_NextGiftPlanSeconds, Evaluation.Now, Settings.AIPlanSeconds, true);
				return true;
			}
		}
		UE_LOG(LogTemp, VeryVerbose, TEXT("RTS_PD_MERGE_AI no valid gift host=%u visible=%d"), Host.GetUniqueID(), Visible.Num());
		return false;
	}

	bool FPlanner::HasRecentDanger(const FVector& Start, const FVector& End, const double Now,
	                              const FPDMergeSettings& Settings) const
	{
		return M_Contacts.ContainsByPredicate([&](const FContact& Contact)
		{
			return IsRecentDanger(Contact.Seen, Now, Settings)
				&& FMath::PointDistToSegmentSquared(Contact.Position, Start, End) <= FMath::Square(Settings.AIThreatRangeCm);
		});
	}

	bool FPlanner::IsHostSafe(AActor& Host, const FPDMergeSettings& Settings, const FEvaluation& Evaluation) const
	{
		const FVector Position = Host.GetActorLocation();
		const auto* Commands = Cast<ICommands>(&Host);
		return Evaluation.Allows(Host, EAbilityID::IdIdle) && Core::CanUseHost(Host)
			&& Commands && not Commands->GetIsUnitInCombat() && QuietSeconds(Host) >= Settings.AIQuietSeconds
			&& HealthFraction(Host) >= Settings.AIHostHealthFraction
			&& not HasRecentDanger(Position, Position, Evaluation.Now, Settings);
	}

	bool FPlanner::IsPackSafe(ASquadController& Pack, const AActor& Host, const EAbilityID Command,
	                          const FPDMergeSettings& Settings, const FEvaluation& Evaluation) const
	{
		// Moving a leased pack does not remove its direct-control registration. A strategy pick does.
		return Evaluation.Allows(Pack, Command) && not Pack.GetIsUnitInCombat()
			&& QuietSeconds(Pack) >= Settings.AIQuietSeconds
			&& not HasRecentDanger(Pack.GetActorLocation(), Host.GetActorLocation(), Evaluation.Now, Settings);
	}

	void FPlanner::CheckPack(ASquadController& Pack, AActor& Host, const FPDMergeSettings& Settings,
	                         const FEvaluation& Evaluation)
	{
		if (not IsPackSafe(Pack, Host, EAbilityID::IdIdle, Settings, Evaluation)
			|| FVector::DistSquared2D(Pack.GetActorLocation(), Host.GetActorLocation()) > FMath::Square(Settings.AIRadiusCm))
		{
			return;
		}
		FPDMergeQuote Quote = PDMerge::Quote(Pack, Host);
		if (Quote.Result != EPDMergeResult::Allowed || Quote.Reserved > 0 || Quote.Offer.Members.IsEmpty())
		{
			return;
		}
		ASquadUnit* Member = Quote.Offer.Members[0].Get();
		const auto* Movement = IsValid(Member) ? Member->GetCharacterMovement() : nullptr;
		auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Host.GetWorld());
		const auto* Capsule = IsValid(Member) ? Member->GetCapsuleComponent() : nullptr;
		if (not IsValid(Movement) || not IsValid(Nav) || not IsValid(Capsule))
		{
			return;
		}
		const FVector Feet = Movement->GetActorFeetLocation();
		PDMergeApproach::FFootprint Footprint;
		FVector Goal;
		if (not PDMergeApproach::GetFootprint(Host, Footprint))
		{
			return;
		}
		const FVector Lane = (Feet - Host.GetActorLocation()).GetSafeNormal2D();
		const double Standoff = Capsule->GetScaledCapsuleRadius() + Settings.GapCm * 0.5;
		if (Lane.IsNearlyZero() || not PDMergeApproach::ProjectGoal(*Member, Footprint.Goal(Lane, Standoff), Goal))
		{
			return;
		}
		bool bComplete = false;
		Observe(*Member, Evaluation.Owner, Evaluation.Now, Settings.AIThreatRangeCm, &bComplete);
		if (not bComplete || HasRecentDanger(Feet, Goal, Evaluation.Now, Settings))
		{
			return;
		}
		const auto* Data = Nav->GetNavDataForProps(Movement->GetNavAgentPropertiesRef(), Feet);
		if (not IsValid(Data))
		{
			return;
		}
		const auto Path = Nav->FindPathSync(FPathFindingQuery(Member, *Data, Feet, Goal));
		if (not Path.IsSuccessful() || Path.IsPartial() || not Path.Path.IsValid())
		{
			return;
		}
		const auto& Points = Path.Path->GetPathPoints();
		double Length = 0.0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const FVector& From = Points[Index - 1].Location;
			const FVector& To = Points[Index].Location;
			Length += FVector::Distance(From, To);
			if (Length > Settings.AIRadiusCm || HasRecentDanger(From, To, Evaluation.Now, Settings))
			{
				return;
			}
		}
		M_Search.Donors.Add({&Pack, MoveTemp(Quote.Offer), Length, Pack.GetActorLocation(), Host.GetActorLocation()});
	}

	void FPlanner::ReviewInvestment(const FPDMergeSettings& Settings, const FEvaluation& Evaluation,
	                                const int32 PackBudget)
	{
		if (M_Packs.Num() <= Settings.AIKeepPacks)
		{
			return;
		}
		if (M_NextInvestmentSeconds == 0.0)
		{
			M_NextInvestmentSeconds = Evaluation.Now + Settings.AIPlanSeconds;
		}
		if (M_Best.Rank.Result == ERefusal::Allowed
			&& not IsFreshEvidence(M_Best.RankedSeconds, Evaluation.Now, Settings.AIPlanSeconds))
		{
			M_Best = {};
		}
		if (M_Best.Rank.Result == ERefusal::Allowed && Evaluation.Now >= M_NextInvestmentSeconds)
		{
			const bool bIssued = IssueGroup(Evaluation);
			M_NextInvestmentSeconds = Evaluation.Now + (bIssued ? Settings.AIPlanSeconds : Settings.AIBackoffSeconds);
			M_Best = {};
			M_Search = {};
			return;
		}
		FPDMergeSettings SearchSettings;
		AActor* SearchHost = M_Search.Host.Get();
		if (not IsValid(SearchHost) || not GetSettings(*SearchHost, SearchSettings))
		{
			M_Search = {};
			M_NextInvestmentHostIndex %= M_Hosts.Num();
			SearchHost = M_Hosts[M_NextInvestmentHostIndex++].Get();
			if (not IsValid(SearchHost) || not GetSettings(*SearchHost, SearchSettings))
			{
				return;
			}
			M_Search.Host = SearchHost;
			M_Search.FirstPack = M_NextPackIndex % M_Packs.Num();
		}
		if (not IsHostSafe(*SearchHost, SearchSettings, Evaluation)
			|| not M_Contacts.ContainsByPredicate([&](const FContact& Contact)
			{
				return IsQuietEvidence(Contact.Seen, Evaluation.Now, SearchSettings)
					&& FVector::DistSquared2D(Contact.Position, SearchHost->GetActorLocation()) <= FMath::Square(SearchSettings.AIThreatRangeCm);
			}))
		{
			M_Search = {};
			return;
		}
		for (int32 Reviewed = 0; Reviewed < PackBudget && M_Search.PacksVisited < M_Packs.Num(); ++Reviewed)
		{
			const int32 Index = (M_Search.FirstPack + M_Search.PacksVisited++) % M_Packs.Num();
			if (ASquadController* Pack = M_Packs[Index].Get(); IsValid(Pack))
			{
				CheckPack(*Pack, *SearchHost, SearchSettings, Evaluation);
			}
			if (M_Search.Donors.Num() - SearchSettings.MaxSources >= SearchSettings.AIKeepPacks)
			{
				break;
			}
		}
		if (M_Search.PacksVisited == M_Packs.Num() || M_Search.Donors.Num() - SearchSettings.MaxSources >= SearchSettings.AIKeepPacks)
		{
			RankSearch(*SearchHost, SearchSettings, Evaluation);
			M_NextPackIndex = (M_Search.FirstPack + M_Search.PacksVisited) % M_Packs.Num();
			M_Search = {};
		}
	}

	FMergeFacts FPlanner::ReadHostEvidence(AActor& Host, const FPDMergeSettings& Settings, const FEvaluation& Evaluation) const
	{
		const FVector Position = Host.GetActorLocation();
		FMergeFacts Facts;
		Facts.bAuthority = Host.HasAuthority();
		Facts.bStrategyAllows = Evaluation.bAllowInvestment;
		Facts.bOrdersFree = Evaluation.Allows(Host, EAbilityID::IdIdle);
		Facts.bSafeRoute = true;
		Facts.bDanger = not IsHostSafe(Host, Settings, Evaluation);
		Facts.QuietSeconds = QuietSeconds(Host);
		Facts.NowSeconds = Evaluation.Now;
		Facts.HostHealthFraction = HealthFraction(Host);
		Facts.InfantryDistanceCm = Settings.AIThreatRangeCm;
		for (const FContact& Contact : M_Contacts)
		{
			const double Distance = FVector::Dist2D(Contact.Position, Position);
			if (not IsQuietEvidence(Contact.Seen, Evaluation.Now, Settings)
				|| Distance > Settings.AIThreatRangeCm)
			{
				continue;
			}
			const double Age = Evaluation.Now - Contact.Seen;
			Facts.InfantryAgeSeconds = Facts.InfantryAgeSeconds < 0.0 ? Age : FMath::Min(Facts.InfantryAgeSeconds, Age);
			Facts.bClosingInfantry |= IsFreshEvidence(Contact.PreviousSeen, Contact.Seen, Settings.AIMemorySeconds)
				&& Contact.Seen > Contact.PreviousSeen && Distance < FVector::Dist2D(Contact.Previous, Position);
			if (Settings.Shape == EPDGiftShape::Fan && not Facts.bDefendedGap)
			{
				Facts.bDefendedGap = HasDefendedGap(Host, Contact.Position, Evaluation.Owner);
			}
		}
		return Facts;
	}

	void FPlanner::RankSearch(AActor& Host, const FPDMergeSettings& Settings, const FEvaluation& Evaluation)
	{
		FPDMergeSnapshot State;
		if (not PDMerge::Read(Host, State) || State.Paid >= Settings.Capacity || Settings.Weight <= 0)
		{
			return;
		}
		FMergeFacts Facts = ReadHostEvidence(Host, Settings, Evaluation);
		TArray<FDonation> Packs;
		for (int32 Index = 0; Index < M_Search.Donors.Num(); ++Index)
		{
			const FDonor& Donor = M_Search.Donors[Index];
			if (ASquadController* Pack = Donor.Squad.Get(); IsValid(Pack) && Evaluation.Allows(*Pack, EAbilityID::IdIdle))
			{
				Packs.Add({Index, Donor.Offer.Limit, Donor.TripCm, Pack->GetUniqueID(), true});
			}
		}
		const int32 Trial = FMath::CeilToInt32(Settings.Capacity * double(Settings.TrialFraction));
		const int32 Threshold = State.Paid < Trial ? Trial : Settings.Capacity;
		const auto Selected = SelectDonors(Packs, Settings.AIKeepPacks, Settings.MaxSources,
		                                  BodiesFor(Threshold - State.Paid, Settings.Weight),
		                                  BodiesFor(Settings.Capacity - State.Paid, Settings.Weight));
		Facts.OtherFreePacks = Packs.Num() - Selected.Num();
		FPDMergeQuote Quote;
		Quote.Result = EPDMergeResult::Allowed;
		Quote.Paid = State.Paid;
		Quote.Capacity = Settings.Capacity;
		FGroup Group;
		for (const FDonation& Selection : Selected)
		{
			FDonor& Donor = Group.Donors.Add_GetRef(M_Search.Donors[Selection.Index]);
			Donor.Offer.Limit = Selection.Bodies;
			Donor.Offer.Members.SetNum(Selection.Bodies, EAllowShrinking::No);
			Quote.Offer.Limit += Selection.Bodies;
			Facts.TripCm = FMath::Max(Facts.TripCm, Selection.TripCm);
		}
		for (const FDonation& Pack : Packs)
		{
			if (Settings.AIKeepPacks > 0 && not Selected.ContainsByPredicate([&Pack](const FDonation& Donor) { return Donor.Index == Pack.Index; }))
			{
				Group.SparePacks.Add(M_Search.Donors[Pack.Index]);
				if (Group.SparePacks.Num() == Settings.AIKeepPacks)
				{
					break;
				}
			}
		}
		Group.Rank = PlanMerge(Facts, Settings, Quote, Host.GetUniqueID());
		UE_LOG(LogTemp, VeryVerbose, TEXT("RTS_PD_MERGE_AI plan=%d shape=%d packs=%d spare=%d age=%.1f trip=%.1f"),
		       int32(Group.Rank.Result), int32(Settings.Shape), Selected.Num(), Facts.OtherFreePacks,
		       Facts.InfantryAgeSeconds, Facts.TripCm);
		const bool bRefresh = Group.Rank.Result == ERefusal::Allowed && M_Best.Host.Get() == &Host
			&& not Prefer(M_Best.Rank, Group.Rank);
		if (bRefresh || Prefer(Group.Rank, M_Best.Rank))
		{
			Group.Host = &Host;
			Group.Goal = Group.Rank.bFinishes ? Settings.Capacity : Threshold;
			Group.InitialPaid = State.Paid;
			Group.RankedSeconds = Evaluation.Now;
			M_Best = MoveTemp(Group);
		}
	}

	ECommandQueueError FPlanner::TryIssueMerge(AActor& Host, const FDonor& Donor, const FEvaluation& Evaluation)
	{
		ASquadController* Pack = Donor.Squad.Get();
		FPDMergeSettings Settings;
		if (not IsValid(Pack) || not GetSettings(Host, Settings) || not IsHostSafe(Host, Settings, Evaluation)
			|| not IsPackSafe(*Pack, Host, EAbilityID::IdIdle, Settings, Evaluation)
			|| FVector::DistSquared2D(Pack->GetActorLocation(), Donor.PackPosition) > FMath::Square(Settings.GapCm)
			|| FVector::DistSquared2D(Host.GetActorLocation(), Donor.HostPosition) > FMath::Square(Settings.GapCm))
		{
			return ECommandQueueError::AbilityNotAllowed;
		}
		const FPDMergeQuote Quote = PDMerge::Quote(*Pack, Host);
		if (Quote.Result != EPDMergeResult::Allowed || Quote.Offer.Limit < Donor.Offer.Limit)
		{
			return ECommandQueueError::AbilityNotAllowed;
		}
		for (const TWeakObjectPtr<ASquadUnit>& Member : Donor.Offer.Members)
		{
			if (not Quote.Offer.Members.Contains(Member))
			{
				return ECommandQueueError::AbilityNotAllowed;
			}
		}
		return PDMerge::IssueMerge(*Pack, Host, Donor.Offer, false);
	}

	bool FPlanner::IssueGroup(const FEvaluation& Evaluation)
	{
		const FGroup Group = MoveTemp(M_Best);
		M_Best = {};
		AActor* Host = Group.Host.Get();
		FPDMergeSettings Settings;
		if (not IsValid(Host) || not GetSettings(*Host, Settings) || Group.Donors.IsEmpty()
			|| not IsFreshEvidence(Group.RankedSeconds, Evaluation.Now, Settings.AIPlanSeconds))
		{
			return false;
		}
		const FMergeFacts Evidence = ReadHostEvidence(*Host, Settings, Evaluation);
		if (Evidence.bDanger || not HasUsefulInfantryEvidence(Evidence, Settings))
		{
			return false;
		}
		const ASquadController* First = Group.Donors[0].Squad.Get();
		if (not IsValid(First))
		{
			return false;
		}
		const FPDMergeQuote Quote = PDMerge::Quote(*First, *Host);
		if (Quote.Paid != Group.InitialPaid || Quote.Reserved != 0)
		{
			return false;
		}
		int32 Spare = 0;
		for (const FDonor& Candidate : Group.SparePacks)
		{
			ASquadController* Pack = Candidate.Squad.Get();
			if (IsValid(Pack) && Evaluation.Allows(*Pack, EAbilityID::IdIdle)
				&& PDMerge::Quote(*Pack, *Host).Result == EPDMergeResult::Allowed)
			{
				++Spare;
			}
		}
		if (Spare < Settings.AIKeepPacks)
		{
			return false;
		}
		M_ClaimHost = Group.Host;
		M_ClaimGoal = Group.Goal;
		M_ClaimBackoffSeconds = Settings.AIBackoffSeconds;
		for (const FDonor& Donor : Group.Donors)
		{
			if (not IsValid(M_ClaimHost.Get()) || TryIssueMerge(*M_ClaimHost.Get(), Donor, Evaluation) != ECommandQueueError::NoError)
			{
				EndClaim(Evaluation.Now, Settings.AIBackoffSeconds);
				return false;
			}
			ASquadController* Pack = Donor.Squad.Get();
			const UCommandData* Data = IsValid(Pack) ? Pack->GetIsValidCommandData() : nullptr;
			const uint64 Serial = IsValid(Data) ? Data->GetCurrentCommandExecutionSerial() : 0;
			const AActor* LiveHost = M_ClaimHost.Get();
			const bool bMatches = IsValid(LiveHost) && Serial != 0 && Core::MatchesExecution(*Pack, *LiveHost, Serial);
			if (bMatches)
			{
				M_Claims.Add({Donor.Squad, Donor.Offer, Serial});
			}
			if (not bMatches || not PDMerge::HasReservation(*Pack, Serial))
			{
				EndClaim(Evaluation.Now, Settings.AIBackoffSeconds);
				return false;
			}
		}
		UE_LOG(LogTemp, VeryVerbose, TEXT("RTS_PD_MERGE_AI planned group=%d goal=%d"), M_Claims.Num(), M_ClaimGoal);
		return not M_Claims.IsEmpty();
	}

	void FPlanner::ReviewClaim(const FEvaluation& Evaluation)
	{
		if (M_Claims.IsEmpty())
		{
			return;
		}
		AActor* Host = M_ClaimHost.Get();
		FPDMergeSnapshot State;
		FPDMergeSettings Settings;
		if (not IsValid(Host) || not Evaluation.bAllowInvestment
			|| not Read(*Host, State) || not GetSettings(*Host, Settings) || not IsHostSafe(*Host, Settings, Evaluation))
		{
			EndClaim(Evaluation.Now, M_ClaimBackoffSeconds);
			return;
		}
		int32 LiveCredit = 0;
		bool bAllowed = true;
		for (const FClaim& Claim : M_Claims)
		{
			ASquadController* Pack = Claim.Squad.Get();
			if (not IsValid(Pack) || not Core::MatchesExecution(*Pack, *Host, Claim.Serial)
				|| not HasReservation(*Pack, Claim.Serial))
			{
				continue;
			}
			bAllowed &= IsPackSafe(*Pack, *Host, EAbilityID::IdPDMerge, Settings, Evaluation);
			for (const TWeakObjectPtr<ASquadUnit>& Member : Claim.Offer.Members)
			{
				ASquadUnit* Soldier = Member.Get();
				if (IsValid(Soldier) && Soldier->GetHasSquadController() && Soldier->GetSquadControllerChecked().Get() == Pack
					&& Core::CanUseMember(*Soldier, Settings))
				{
					LiveCredit += Settings.Weight;
				}
			}
		}
		if (not CanKeepClaim(State.Paid, M_ClaimGoal, LiveCredit, bAllowed))
		{
			const bool bReachedGoal = State.Paid >= M_ClaimGoal;
			EndClaim(Evaluation.Now, bAllowed && bReachedGoal ? 0.0 : M_ClaimBackoffSeconds);
		}
	}

	void FPlanner::EndClaim(const double Now, const double Backoff)
	{
		const auto Claims = MoveTemp(M_Claims);
		M_Claims.Reset();
		M_ClaimHost.Reset();
		M_ClaimGoal = 0;
		if (Backoff > 0.0 && not Claims.IsEmpty())
		{
			M_NextInvestmentSeconds = FMath::Max(M_NextInvestmentSeconds, Now + Backoff);
		}
		for (const FClaim& Claim : Claims)
		{
			if (ASquadController* Pack = Claim.Squad.Get(); IsValid(Pack))
			{
				Pack->TryDoneExecutingCommand(EAbilityID::IdPDMerge, Claim.Serial);
			}
		}
	}
}
