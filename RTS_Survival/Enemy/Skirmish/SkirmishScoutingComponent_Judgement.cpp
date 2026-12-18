// The attack judgement of USkirmishScoutingComponent: strength checks before a wave, retreats, harvester raids.
// The rules themselves are world-free in SkirmishAttackJudgement.

#include "SkirmishScoutingComponent.h"

#include "SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "SkirmishBaseDefenseComponent.h"
#include "SkirmishUnitOrders.h"
#include "Difficulty/SkirmishDifficultyBonusComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/StrategicAIHelpers.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "Algo/Count.h"

namespace SkirmishJudgementConstants
{
	// The base anchor stands in a navmesh hole: project the way home with a wide box.
	constexpr double HomeProjectionExtent = 4000.0;
	// A called-home wave stops this far short of the base anchor, on the side it came from, not in the middle of the base.
	constexpr double HomeStopShort = 3000.0;
	// A wave this close to home is the base defence's business, not a wave to call back.
	constexpr double HomeRadius = 9000.0;
	constexpr double RaidProjectionExtent = 1800.0;
	constexpr double HoldLogIntervalSeconds = 30.0;
	constexpr double RaidSkipLogIntervalSeconds = 60.0;
	// A remembered unit seen this recently is in sight now (it was seen during this update).
	constexpr double InSightSeconds = 1.0;
	// A target is beaten by a wave when it lost at least this share of its units without coming home.
	constexpr float WipedOutShare = 0.6f;
	// Remembered beaten waves weaker than this are forgotten.
	constexpr float ForgetRepelledBelow = 0.5f;
}

namespace
{
	/** @return The unit's strength (SkirmishAttackJudgement values), scaled by its health. */
	float GetUnitStrength(const AActor& Unit)
	{
		const URTSComponent* const RTSComponent = Unit.FindComponentByClass<URTSComponent>();
		float Value = 1.f;
		if (IsValid(RTSComponent) && RTSComponent->GetUnitType() == EAllUnitType::UNType_Tank)
		{
			Value = SkirmishAttackJudgement::GetTankValue(RTSComponent->GetSubtypeAsTankSubtype());
		}
		else if (IsValid(RTSComponent) && RTSComponent->GetUnitType() == EAllUnitType::UNType_Squad)
		{
			Value = SkirmishAttackJudgement::GetSquadValue(RTSComponent->GetSubtypeAsSquadSubtype());
		}
		const UHealthComponent* const Health = Unit.FindComponentByClass<UHealthComponent>();
		return IsValid(Health) ? SkirmishAttackJudgement::ScaleByHealth(Value, Health->GetHealthPercentage()) : Value;
	}

	float SumStrength(const TArray<AActor*>& Units)
	{
		float Total = 0.f;
		for (const AActor* Unit : Units)
		{
			Total += IsValid(Unit) ? GetUnitStrength(*Unit) : 0.f;
		}
		return Total;
	}

	float GetHealthRatioOf(const AActor& Unit)
	{
		const UHealthComponent* const Health = Unit.FindComponentByClass<UHealthComponent>();
		return IsValid(Health) ? Health->GetHealthPercentage() : 1.f;
	}

	bool GetIsRaidVehicleActor(const AActor& Unit)
	{
		return SkirmishUnitOrders::GetIsRaidVehicle(Unit);
	}

	bool GetIsHarvesterActor(const AActor& Unit)
	{
		if (IsValid(Unit.FindComponentByClass<UHarvester>()))
		{
			return true;
		}
		const URTSComponent* const RTSComponent = Unit.FindComponentByClass<URTSComponent>();
		return IsValid(RTSComponent)
			&& FStrategicAIHelpers::GetIsHarvesterUnit(RTSComponent->GetUnitType(),
			                                           static_cast<int32>(RTSComponent->GetUnitSubType()));
	}
}

FSkirmishJudgementRule USkirmishScoutingComponent::GetJudgementRule(const ASkirmishEnemyController& Controller)
{
	const USkirmishDifficultyBonusComponent* const Difficulty =
		Controller.FindComponentByClass<USkirmishDifficultyBonusComponent>();
	// Until the match difficulty is known the side attacks as before: New To RTS must never judge.
	if (not bM_IsLobbyMatch || not IsValid(Difficulty) || not Difficulty->GetIsBonusApplied())
	{
		return FSkirmishJudgementRule();
	}
	FSkirmishJudgementRule Rule = SkirmishAttackJudgement::ResolveRule(
		Controller.GetPersonality(), Controller.GetBuildFocus() == ESkirmishBuildFocus::Turtle,
		Controller.GetAttackStyleOverride(), Difficulty->GetAppliedDifficulty(), bM_IsLobbyMatch);
	if (bM_ForceRaids && Rule.bEnabled)
	{
		Rule.RaidChance = 1.f;
	}
	const bool bIsSameAsLogged = Rule.bEnabled == M_LoggedJudgementRule.bEnabled
		&& FMath::IsNearlyEqual(Rule.RequiredStrengthRatio, M_LoggedJudgementRule.RequiredStrengthRatio)
		&& FMath::IsNearlyEqual(Rule.RaidChance, M_LoggedJudgementRule.RaidChance);
	if (not bIsSameAsLogged)
	{
		M_LoggedJudgementRule = Rule;
		UE_LOG(LogTemp, Display,
		       TEXT("RTS_SKIRMISH_JUDGEMENT player=%d rule enabled=%d ratio=%.2f keep=%.2f outmatch=%.2f max_hold=%.0fs raid=%.2f difficulty=%d forced_raids=%d"),
		       Controller.GetControlledPlayer(), Rule.bEnabled ? 1 : 0, Rule.RequiredStrengthRatio,
		       Rule.RetreatKeepFraction, Rule.OutmatchRatio, Rule.MaxHoldSeconds, Rule.RaidChance,
		       static_cast<int32>(Difficulty->GetAppliedDifficulty()), bM_ForceRaids ? 1 : 0);
	}
	return Rule;
}

void USkirmishScoutingComponent::ObserveHostileUnits(const UGameUnitManager& UnitManager, const int32 Opponent,
	const TFunctionRef<bool(const FVector&)> IsSeen)
{
	const double Now = GetWorld()->GetTimeSeconds();
	TSet<const AActor*> SeenNow;
	const auto Remember = [this, Now, &SeenNow](AActor& Unit, const FVector& Location)
	{
		const bool bIsHarvester = GetIsHarvesterActor(Unit);
		const float Value = bIsHarvester ? 0.f : GetUnitStrength(Unit);
		M_KnownHostileUnits.Add(&Unit, {Location, Value, Now, bIsHarvester});
		SeenNow.Add(&Unit);
	};
	for (ATankMaster* Tank : UnitManager.GetTanksOfPlayerView(static_cast<uint8>(Opponent)))
	{
		// Trucks are structures (deployed) or no threat (packed): the structure memory has them.
		if (IsValid(Tank) && not Tank->IsA<ANomadicVehicle>() && IsSeen(Tank->GetActorLocation()))
		{
			Remember(*Tank, Tank->GetActorLocation());
		}
	}
	for (const ASquadUnit* Soldier : UnitManager.GetSquadUnitsOfPlayerView(static_cast<uint8>(Opponent)))
	{
		if (not IsValid(Soldier) || not Soldier->GetHasSquadController() || not IsSeen(Soldier->GetActorLocation()))
		{
			continue;
		}
		ASquadController* const Squad = Soldier->GetSquadControllerChecked().Get();
		if (IsValid(Squad) && not SeenNow.Contains(Squad))
		{
			Remember(*Squad, Squad->GetSquadLocation());
		}
	}
	// A unit not where it was last seen, while the side looks there, has moved on: it no longer counts there.
	for (auto It = M_KnownHostileUnits.CreateIterator(); It; ++It)
	{
		const AActor* const Unit = It.Key().Get();
		const bool bOfOpponent = IsValid(Unit) && FRTSPlayers::GetOwningPlayerOfActor(Unit) == Opponent;
		if (bOfOpponent && not SeenNow.Contains(Unit) && IsSeen(It.Value().Location))
		{
			It.RemoveCurrent();
		}
	}
}

void USkirmishScoutingComponent::ForgetStaleHostileUnits()
{
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(GetOwner());
	const double Now = GetWorld()->GetTimeSeconds();
	for (auto It = M_KnownHostileUnits.CreateIterator(); It; ++It)
	{
		AActor* const Unit = It.Key().Get();
		const FSkirmishKnownHostileUnit& Known = It.Value();
		const double MemorySeconds = Known.bIsHarvester
			                             ? SkirmishAttackJudgement::HarvesterMemorySeconds
			                             : SkirmishAttackJudgement::UnitMemorySeconds;
		if (not RTSFunctionLibrary::RTSIsValid(Unit)
			|| not FRTSPlayers::IsActorHostileToPlayer(Unit, Player) || Now - Known.SeenAt > MemorySeconds)
		{
			It.RemoveCurrent();
		}
	}
}

float USkirmishScoutingComponent::GetKnownEnemyValueNear(const FVector& Location, const double Radius) const
{
	const double RadiusSquared = FMath::Square(Radius);
	float Total = 0.f;
	for (const auto& Entry : M_KnownHostileUnits)
	{
		if (Entry.Key.IsValid() && FVector::DistSquared2D(Entry.Value.Location, Location) <= RadiusSquared)
		{
			Total += Entry.Value.Value;
		}
	}
	for (const auto& Entry : M_KnownStructures)
	{
		if (Entry.Key.IsValid() && FVector::DistSquared2D(Entry.Value.LastSeenLocation, Location) <= RadiusSquared)
		{
			Total += Entry.Value.DefenseValue;
		}
	}
	return Total;
}

float USkirmishScoutingComponent::GetRepelledValueNear(const FVector& Location) const
{
	const double Now = GetWorld()->GetTimeSeconds();
	const double RadiusSquared = FMath::Square(SkirmishAttackJudgement::RepelledRadius);
	float Strongest = 0.f;
	for (const FSkirmishRepelledTarget& Repelled : M_RepelledTargets)
	{
		if (FVector::DistSquared2D(Repelled.Location, Location) <= RadiusSquared)
		{
			Strongest = FMath::Max(Strongest,
			                       SkirmishAttackJudgement::GetDecayedRepelledValue(Repelled.Value, Now - Repelled.At));
		}
	}
	return Strongest;
}

bool USkirmishScoutingComponent::TryJudgeWave(const ASkirmishEnemyController& Controller, AActor*& InOutTarget,
	const FKnownStructure*& InOutObservation, int32& OutUnitsNeeded, float& OutRequiredValue)
{
	OutUnitsNeeded = 0;
	OutRequiredValue = 0.f;
	const FSkirmishJudgementRule Rule = GetJudgementRule(Controller);
	const UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	if (not Rule.bEnabled || not IsValid(DirectControl) || not IsValid(InOutTarget) || not InOutObservation)
	{
		return true;
	}
	const TArray<AActor*> FreeUnits = SkirmishUnitOrders::GetFreePoolUnits(*DirectControl, Controller.GetControlledPlayer());
	const float FreeValue = SumStrength(FreeUnits);
	// The nearest structure the free units can beat; a weaker outpost beats a fortress next door.
	const TArray<FJudgedCandidate> Candidates = GatherJudgedCandidates(Controller.GetActorLocation(), Rule);
	for (const FJudgedCandidate& Candidate : Candidates)
	{
		const FSkirmishWaveJudgement Judgement = SkirmishAttackJudgement::JudgeWave(
			FreeValue, FreeUnits.Num(), Candidate.RequiredValue, 0.0, Rule);
		if (Judgement.Verdict != ESkirmishWaveVerdict::Go)
		{
			continue;
		}
		if (Candidate.RequiredValue > 0.f || Candidate.Target != InOutTarget)
		{
			UE_LOG(LogTemp, Display,
			       TEXT("RTS_SKIRMISH_ATTACK player=%d kind=judged verdict=go target=%s nearest=%s enemy=%.1f repelled=%.1f need=%.1f free=%.1f units=%d"),
			       Controller.GetControlledPlayer(), *Candidate.Target->GetName(), *InOutTarget->GetName(),
			       Candidate.KnownEnemy, Candidate.Repelled, Candidate.RequiredValue, FreeValue, Judgement.UnitsNeeded);
		}
		InOutTarget = Candidate.Target;
		InOutObservation = Candidate.Observation;
		OutUnitsNeeded = Judgement.UnitsNeeded;
		OutRequiredValue = Judgement.RequiredValue;
		return true;
	}
	// Nothing the free units can beat: the nearest structure, held until the longest wait is over. A wave that goes
	// after its hold takes every free unit, so a raid must not take any of them (required value stays unmet).
	OutRequiredValue = TNumericLimits<float>::Max();
	return TryJudgeHeldWave(Controller, *InOutTarget, *InOutObservation, FreeValue, FreeUnits.Num(), Rule,
	                        OutUnitsNeeded);
}

TArray<USkirmishScoutingComponent::FJudgedCandidate> USkirmishScoutingComponent::GatherJudgedCandidates(
	const FVector& Home, const FSkirmishJudgementRule& Rule) const
{
	TArray<FJudgedCandidate> Candidates;
	for (const auto& Entry : M_KnownStructures)
	{
		AActor* const Structure = Entry.Key.Get();
		if (not IsValid(Structure))
		{
			continue;
		}
		const FVector& Location = Entry.Value.LastSeenLocation;
		FJudgedCandidate Candidate{Structure, &Entry.Value, FVector::DistSquared2D(Home, Location)};
		Candidate.KnownEnemy = GetKnownEnemyValueNear(Location, SkirmishAttackJudgement::EngageRadius);
		Candidate.Repelled = GetRepelledValueNear(Location);
		Candidate.RequiredValue = SkirmishAttackJudgement::GetRequiredValue(Candidate.KnownEnemy, Candidate.Repelled, Rule);
		Candidates.Add(Candidate);
	}
	Candidates.Sort([](const FJudgedCandidate& First, const FJudgedCandidate& Second)
	{
		return First.DistanceSquared < Second.DistanceSquared;
	});
	return Candidates;
}

bool USkirmishScoutingComponent::TryJudgeHeldWave(const ASkirmishEnemyController& Controller, const AActor& Target,
	const FKnownStructure& Observation, const float FreeValue, const int32 FreeUnits, const FSkirmishJudgementRule& Rule,
	int32& OutUnitsNeeded)
{
	const float KnownEnemy = GetKnownEnemyValueNear(Observation.LastSeenLocation, SkirmishAttackJudgement::EngageRadius);
	const float Repelled = GetRepelledValueNear(Observation.LastSeenLocation);
	const float RequiredValue = SkirmishAttackJudgement::GetRequiredValue(KnownEnemy, Repelled, Rule);
	const double SecondsHeld = M_StrengthHold.bActive ? GetWorld()->GetTimeSeconds() - M_StrengthHold.HeldSince : 0.0;
	const FSkirmishWaveJudgement Judgement = SkirmishAttackJudgement::JudgeWave(
		FreeValue, FreeUnits, RequiredValue, SecondsHeld, Rule);
	if (Judgement.Verdict == ESkirmishWaveVerdict::Hold)
	{
		NoteStrengthHold(Controller, Target, KnownEnemy, Repelled, RequiredValue, FreeValue, FreeUnits);
		return false;
	}
	++M_HoldTimeoutCount;
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_ATTACK player=%d kind=judged verdict=%s target=%s enemy=%.1f repelled=%.1f need=%.1f free=%.1f units=%d held_for=%.0fs"),
	       Controller.GetControlledPlayer(), SkirmishAttackJudgement::ToString(Judgement.Verdict), *Target.GetName(),
	       KnownEnemy, Repelled, RequiredValue, FreeValue, Judgement.UnitsNeeded, SecondsHeld);
	OutUnitsNeeded = Judgement.UnitsNeeded;
	return true;
}

void USkirmishScoutingComponent::NoteStrengthHold(const ASkirmishEnemyController& Controller, const AActor& Target,
	const float KnownEnemy, const float Repelled, const float RequiredValue, const float FreeValue, const int32 FreeUnits)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (not M_StrengthHold.bActive)
	{
		M_StrengthHold.bActive = true;
		M_StrengthHold.HeldSince = Now;
		M_StrengthHold.NextLogTime = 0.0;
		++M_StrengthHoldCount;
	}
	if (Now < M_StrengthHold.NextLogTime)
	{
		return;
	}
	M_StrengthHold.NextLogTime = Now + SkirmishJudgementConstants::HoldLogIntervalSeconds;
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_ATTACK player=%d kind=hold target=%s enemy=%.1f repelled=%.1f need=%.1f free=%.1f units=%d held_for=%.0fs"),
	       Controller.GetControlledPlayer(), *Target.GetName(), KnownEnemy, Repelled, RequiredValue, FreeValue, FreeUnits,
	       Now - M_StrengthHold.HeldSince);
}

void USkirmishScoutingComponent::OnJudgedWaveSent()
{
	if (M_StrengthHold.bActive)
	{
		++M_HeldWavesSentCount;
	}
	M_StrengthHold = FSkirmishStrengthHold();
}

void USkirmishScoutingComponent::TrackWave(const TArray<AActor*>& Units, const FString& TargetName,
	const FVector& TargetLocation, const ESkirmishWaveJob Job)
{
	const ASkirmishEnemyController* const Controller = Cast<ASkirmishEnemyController>(GetOwner());
	const UEnemyDirectControlComponent* const DirectControl =
		IsValid(Controller) ? Controller->GetEnemyDirectControlComponent() : nullptr;
	if (not IsValid(DirectControl) || not GetJudgementRule(*Controller).bEnabled)
	{
		return;
	}
	// Units that refused their order are back in the pool already: they were never part of the wave.
	const TArray<AActor*> PoolUnits = DirectControl->GetRegisteredDirectControlUnits();
	FSkirmishTrackedWave Wave;
	Wave.TargetName = TargetName;
	Wave.TargetLocation = TargetLocation;
	Wave.SentAt = GetWorld()->GetTimeSeconds();
	Wave.Job = Job;
	for (AActor* Unit : Units)
	{
		if (IsValid(Unit) && not PoolUnits.Contains(Unit))
		{
			Wave.Units.Add(Unit);
			Wave.StartValue += GetUnitStrength(*Unit);
		}
	}
	Wave.StartUnits = Wave.Units.Num();
	if (Wave.StartUnits > 0)
	{
		M_TrackedWaves.Add(MoveTemp(Wave));
	}
}

void USkirmishScoutingComponent::UpdateTrackedWaves(const ASkirmishEnemyController& Controller)
{
	UpdateRetreatingUnits(Controller);
	const FSkirmishJudgementRule Rule = GetJudgementRule(Controller);
	if (not Rule.bEnabled)
	{
		M_TrackedWaves.Reset();
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 WaveIndex = M_TrackedWaves.Num() - 1; WaveIndex >= 0; --WaveIndex)
	{
		PruneTrackedWave(Controller, M_TrackedWaves[WaveIndex]);
		// Copied: the retreat orders below can run game callbacks.
		const FSkirmishTrackedWave Wave = M_TrackedWaves[WaveIndex];
		const bool bIsOver = Wave.Units.IsEmpty() || Now - Wave.SentAt > SkirmishAttackJudgement::TrackedWaveLifeSeconds;
		if (bIsOver)
		{
			// Most of it died where it went without coming home: that target beat it.
			const bool bWipedOut = Wave.UnitsLost >= FMath::CeilToInt(Wave.StartUnits * SkirmishJudgementConstants::WipedOutShare);
			if (bWipedOut && Wave.Job == ESkirmishWaveJob::Assault)
			{
				RememberRepelled(Wave.TargetLocation, Wave.StartValue);
			}
			M_TrackedWaves.RemoveAt(WaveIndex);
			continue;
		}
		if (TryRetreatWave(Controller, Wave, Rule) && M_TrackedWaves.IsValidIndex(WaveIndex))
		{
			M_TrackedWaves.RemoveAt(WaveIndex);
		}
	}
}

void USkirmishScoutingComponent::PruneTrackedWave(const ASkirmishEnemyController& Controller,
	FSkirmishTrackedWave& InOutWave) const
{
	const UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	const USkirmishBaseDefenseComponent* const Defense = Controller.FindComponentByClass<USkirmishBaseDefenseComponent>();
	if (not IsValid(DirectControl))
	{
		InOutWave.Units.Reset();
		return;
	}
	const TArray<AActor*> PoolUnits = DirectControl->GetRegisteredDirectControlUnits();
	const TArray<TWeakObjectPtr<AActor>> RepairRetreats = DirectControl->GetRetreatGroupUnitsToExclude();
	int32 UnitsDied = 0;
	InOutWave.Units.RemoveAll([&](const TWeakObjectPtr<AActor>& WeakUnit)
	{
		AActor* const Unit = WeakUnit.Get();
		if (not RTSFunctionLibrary::RTSIsValid(Unit))
		{
			++UnitsDied;
			return true;
		}
		// Back in the pool (its order is done), on a repair retreat, or called home by the base defence.
		return PoolUnits.Contains(Unit) || RepairRetreats.Contains(WeakUnit)
			|| (IsValid(Defense) && Defense->GetWasOrderedToDefendSince(Unit, InOutWave.SentAt));
	});
	InOutWave.UnitsLost += UnitsDied;
}

bool USkirmishScoutingComponent::TryRetreatWave(const ASkirmishEnemyController& Controller,
	const FSkirmishTrackedWave& Wave, const FSkirmishJudgementRule& Rule)
{
	using namespace SkirmishAttackJudgement;
	if (GetWorld()->GetTimeSeconds() - Wave.SentAt < RetreatFirstCheckSeconds)
	{
		return false;
	}
	float CurrentValue = 0.f;
	FVector Centre = FVector::ZeroVector;
	for (const TWeakObjectPtr<AActor>& WeakUnit : Wave.Units)
	{
		AActor* const Unit = WeakUnit.Get();
		CurrentValue += GetUnitStrength(*Unit);
		Centre += SkirmishUnitOrders::GetUnitLocation(*Unit);
	}
	Centre /= Wave.Units.Num();
	if (FVector::Dist2D(Centre, Controller.GetActorLocation()) <= SkirmishJudgementConstants::HomeRadius)
	{
		return false;
	}
	const bool bIsRaid = Wave.Job == ESkirmishWaveJob::Raid;
	const float EnemyValue = GetKnownEnemyValueNear(Centre, EngageRadius);
	const ESkirmishRetreatReason Reason = GetRetreatReason(Wave.StartValue, CurrentValue, EnemyValue,
		bIsRaid ? RaidKeepFraction : Rule.RetreatKeepFraction, bIsRaid ? RaidOutmatchRatio : Rule.OutmatchRatio);
	if (Reason == ESkirmishRetreatReason::None)
	{
		return false;
	}
	const int32 UnitsOrdered = OrderWaveHome(Controller, Wave);
	++M_RetreatCount;
	if (not bIsRaid)
	{
		RememberRepelled(Wave.TargetLocation, Wave.StartValue);
	}
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_ATTACK player=%d kind=retreat job=%s reason=%s target=%s units=%d value=%.1f/%.1f enemy=%.1f at=(%.0f,%.0f) after=%.0fs"),
	       Controller.GetControlledPlayer(), bIsRaid ? TEXT("raid") : TEXT("assault"), ToString(Reason), *Wave.TargetName,
	       UnitsOrdered, CurrentValue, Wave.StartValue, EnemyValue, Centre.X, Centre.Y,
	       GetWorld()->GetTimeSeconds() - Wave.SentAt);
	return true;
}

int32 USkirmishScoutingComponent::OrderWaveHome(const ASkirmishEnemyController& Controller,
	const FSkirmishTrackedWave& Wave)
{
	using namespace SkirmishJudgementConstants;
	UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	if (not IsValid(DirectControl))
	{
		return 0;
	}
	const FVector BaseAnchor = Controller.GetActorLocation();
	const AActor* const RepairPost = FindRepairPost(Controller);
	int32 UnitsOrdered = 0;
	for (const TWeakObjectPtr<AActor>& WeakUnit : Wave.Units)
	{
		AActor* const Unit = WeakUnit.Get();
		if (not IsValid(Unit))
		{
			continue;
		}
		// The HQ deploys on the base anchor: stop just short of it, on the side the unit comes from. A damaged
		// vehicle drives to the repair post instead; back in the pool there, its repair stop starts.
		const FVector TowardUnit = (SkirmishUnitOrders::GetUnitLocation(*Unit) - BaseAnchor).GetSafeNormal2D();
		const bool bToRepairPost = IsValid(RepairPost) && Unit->IsA<ATankMaster>()
			&& SkirmishAttackJudgement::GetShouldStopForRepair(GetHealthRatioOf(*Unit));
		const FVector Destination = bToRepairPost
			                            ? RepairPost->GetActorLocation()
			                            : BaseAnchor + TowardUnit * HomeStopShort;
		M_WaveVehiclesSentToRepairPost += bToRepairPost ? 1 : 0;
		bool bUsedSquadRetreat = false;
		const ESkirmishOrderResult Result = SkirmishUnitOrders::IssueRetreatHome(
			*Unit, Destination, HomeProjectionExtent, bUsedSquadRetreat);
		if (Result != ESkirmishOrderResult::Issued)
		{
			// The order cleared nothing: hand it back now rather than lose it from the pool.
			DirectControl->RegisterDirectControlUnit(Unit);
			continue;
		}
		M_SquadRetreatOrders += bUsedSquadRetreat ? 1 : 0;
		// The order replaced the queued return of the wave order: queue it again behind the way home.
		SkirmishUnitOrders::ReturnToPoolWhenDone(*Unit);
		M_RetreatingUnits.AddUnique(Unit);
		++UnitsOrdered;
	}
	return UnitsOrdered;
}

void USkirmishScoutingComponent::UpdateRetreatingUnits(const ASkirmishEnemyController& Controller)
{
	const UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	if (M_RetreatingUnits.IsEmpty() || not IsValid(DirectControl))
	{
		return;
	}
	const TArray<AActor*> PoolUnits = DirectControl->GetRegisteredDirectControlUnits();
	for (int32 UnitIndex = M_RetreatingUnits.Num() - 1; UnitIndex >= 0; --UnitIndex)
	{
		AActor* const Unit = M_RetreatingUnits[UnitIndex].Get();
		if (not RTSFunctionLibrary::RTSIsValid(Unit))
		{
			M_RetreatingUnits.RemoveAt(UnitIndex);
			continue;
		}
		if (PoolUnits.Contains(Unit))
		{
			++M_RetreatedUnitsBackInPool;
			M_RetreatingUnits.RemoveAt(UnitIndex);
		}
	}
}

void USkirmishScoutingComponent::RememberRepelled(const FVector& Location, const float Value)
{
	const double Now = GetWorld()->GetTimeSeconds();
	M_RepelledTargets.RemoveAll([Now](const FSkirmishRepelledTarget& Repelled)
	{
		return SkirmishAttackJudgement::GetDecayedRepelledValue(Repelled.Value, Now - Repelled.At)
			< SkirmishJudgementConstants::ForgetRepelledBelow;
	});
	M_RepelledTargets.Add({Location, Value, Now});
	const ASkirmishEnemyController* const Controller = Cast<ASkirmishEnemyController>(GetOwner());
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ATTACK player=%d kind=repelled at=(%.0f,%.0f) value=%.1f remembered_targets=%d"),
	       IsValid(Controller) ? Controller->GetControlledPlayer() : INDEX_NONE, Location.X, Location.Y, Value,
	       M_RepelledTargets.Num());
}

float USkirmishScoutingComponent::GetRaidTrainingShare(const ASkirmishEnemyController& Controller)
{
	const FSkirmishJudgementRule Rule = GetJudgementRule(Controller);
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(&Controller);
	if (not Rule.bEnabled || Rule.RaidChance <= 0.f || not IsValid(UnitManager))
	{
		return 0.f;
	}
	const uint8 Player = static_cast<uint8>(Controller.GetControlledPlayer());
	int32 OwnRaidVehicles = 0;
	for (const ATankMaster* Tank : UnitManager->GetTanksOfPlayerView(Player))
	{
		// Harvesters are light vehicles too, but never raid; neither do fuel trucks, escorts and other units the
		// pools leave out (the ZIL fuel trucks count as armoured cars).
		OwnRaidVehicles += IsValid(Tank) && GetIsRaidVehicleActor(*Tank) && not GetIsHarvesterActor(*Tank)
			&& not FStrategicAIHelpers::GetIsExcludedFromEnemyUnitPools(Tank) ? 1 : 0;
	}
	M_LastOwnRaidVehicleCount = OwnRaidVehicles;
	return SkirmishAttackJudgement::GetRaidTrainingShare(Rule.RaidChance, OwnRaidVehicles);
}

bool USkirmishScoutingComponent::GetShouldKeepRaidersBack(const ASkirmishEnemyController& Controller)
{
	const FSkirmishJudgementRule Rule = GetJudgementRule(Controller);
	if (not Rule.bEnabled || Rule.RaidChance <= 0.f)
	{
		return false;
	}
	for (const TPair<TWeakObjectPtr<AActor>, FSkirmishKnownHostileUnit>& Known : M_KnownHostileUnits)
	{
		if (Known.Value.bIsHarvester)
		{
			return true;
		}
	}
	return false;
}

void USkirmishScoutingComponent::TryRaidBetweenWaves(const ASkirmishEnemyController& Controller,
	const int32 MainMinimumUnits)
{
	// A split waiting for its groups needs every unit it can get.
	if (not bM_IsLobbyMatch || M_SplitHold.bActive || GetWorld()->GetTimeSeconds() < M_NextRaidRollTime)
	{
		return;
	}
	constexpr float NoMainWaveStrengthNeeded = 0.f;
	TrySendRaid(Controller, MainMinimumUnits, NoMainWaveStrengthNeeded);
}

bool USkirmishScoutingComponent::TrySendRaid(const ASkirmishEnemyController& Controller, const int32 MainMinimumUnits,
	const float MainRequiredValue)
{
	using namespace SkirmishAttackJudgement;
	const FSkirmishJudgementRule Rule = GetJudgementRule(Controller);
	UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	const double Now = GetWorld()->GetTimeSeconds();
	if (not Rule.bEnabled || Rule.RaidChance <= 0.f || Now < M_NextRaidTime || not IsValid(DirectControl))
	{
		return false;
	}
	M_NextRaidRollTime = Now + RaidRollIntervalSeconds;
	// A ready reserve goes whenever a harvester is known (the cooldown still applies); only a raid from the pool rolls
	// the personality's chance. The reserve is out of the main waves already; a pool raid must leave the main wave
	// its group.
	TArray<AActor*> Raiders = GetReserveRaiders();
	const bool bFromReserve = Raiders.Num() >= RaidMinUnits;
	if (not bFromReserve && FMath::FRand() >= Rule.RaidChance)
	{
		return false;
	}
	const int32 Player = Controller.GetControlledPlayer();
	const TArray<AActor*> FreeUnits = SkirmishUnitOrders::GetFreePoolUnits(*DirectControl, Player);
	if (not bFromReserve)
	{
		Raiders = FreeUnits;
		Raiders.RemoveAll([](const AActor* Unit) { return not IsValid(Unit) || not GetIsRaidVehicleActor(*Unit); });
	}
	if (Raiders.Num() < RaidMinUnits)
	{
		LogRaidSkipped(Controller, TEXT("no_light_vehicles"));
		return false;
	}
	const int32 RaidUnits = FMath::Min(RaidMaxUnits, Raiders.Num());
	const float RaidValue = SumStrength(Raiders) * RaidUnits / Raiders.Num();
	if (not bFromReserve && not GetCanSpareRaid(FreeUnits.Num(), SumStrength(FreeUnits), RaidUnits, RaidValue,
	                                            MainMinimumUnits, MainRequiredValue))
	{
		LogRaidSkipped(Controller, TEXT("main_wave_short"));
		return false;
	}
	FSkirmishKnownHostileUnit Known;
	AActor* const Target = FindRaidTarget(Controller.GetActorLocation(), RaidValue, Rule, Known);
	TArray<AActor*> Group;
	if (not IsValid(Target))
	{
		LogRaidSkipped(Controller, TEXT("no_harvester_known"));
		return false;
	}
	if (bFromReserve)
	{
		Raiders.SetNum(RaidUnits);
		Group = Raiders;
		RemoveFromRaidReserve(Group);
	}
	else if (not SkirmishUnitOrders::TryTakeMatchingGroupFromPool(*DirectControl, Player, RaidMinUnits, RaidMaxUnits,
	                                                              [](AActor& Unit) { return GetIsRaidVehicleActor(Unit); },
	                                                              Group))
	{
		LogRaidSkipped(Controller, TEXT("take_failed"));
		return false;
	}
	// Copied before the orders: a command can run game callbacks.
	const bool bInSight = Now - Known.SeenAt < SkirmishJudgementConstants::InSightSeconds;
	const FVector TargetLocation = Known.Location;
	const FString TargetName = Target->GetName();
	M_RaidTargets.Add(Target);
	FString Refusals;
	const int32 UnitsOrdered = OrderRaidGroup(Group, *DirectControl, bInSight ? Target : nullptr, TargetLocation,
	                                          Refusals);
	if (UnitsOrdered == 0)
	{
		LogRaidSkipped(Controller, TEXT("orders_refused"));
		return false;
	}
	++M_RaidCount;
	M_RaidsFromReserve += bFromReserve ? 1 : 0;
	bM_LastRaidFromReserve = bFromReserve;
	M_NextRaidTime = Now + RaidCooldownSeconds;
	M_FreeUnitsLeftByLastRaid = FreeUnits.Num() - (bFromReserve ? 0 : Group.Num());
	M_MainMinimumAtLastRaid = MainMinimumUnits;
	TrackWave(Group, TargetName, TargetLocation, ESkirmishWaveJob::Raid);
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_ATTACK player=%d kind=raid source=%s target=%s visible=%d units=%d value=%.1f at=(%.0f,%.0f) free_left=%d main_min=%d refused=%s"),
	       Player, bFromReserve ? TEXT("reserve") : TEXT("pool"), *TargetName, bInSight ? 1 : 0, UnitsOrdered, RaidValue,
	       TargetLocation.X, TargetLocation.Y, M_FreeUnitsLeftByLastRaid, MainMinimumUnits, *Refusals);
	return true;
}

int32 USkirmishScoutingComponent::OrderRaidGroup(const TArray<AActor*>& Group, UEnemyDirectControlComponent& DirectControl,
	const TWeakObjectPtr<AActor> VisibleTarget, const FVector& TargetLocation, FString& OutRefusals)
{
	int32 UnitsOrdered = 0;
	for (AActor* Unit : Group)
	{
		if (not IsValid(Unit))
		{
			continue;
		}
		const ESkirmishOrderResult Result = SkirmishUnitOrders::IssueAttackOnTarget(
			*Unit, VisibleTarget.Get(), TargetLocation, SkirmishJudgementConstants::RaidProjectionExtent);
		if (Result != ESkirmishOrderResult::Issued)
		{
			DirectControl.RegisterDirectControlUnit(Unit);
			OutRefusals += FString::Printf(TEXT(" %s:%s"), *Unit->GetName(), SkirmishUnitOrders::ToString(Result));
			continue;
		}
		SkirmishUnitOrders::ReturnToPoolWhenDone(*Unit);
		M_RaidUnitsNotLight += GetIsRaidVehicleActor(*Unit) ? 0 : 1;
		++UnitsOrdered;
	}
	return UnitsOrdered;
}

AActor* USkirmishScoutingComponent::FindRaidTarget(const FVector& From, const float RaidValue,
	const FSkirmishJudgementRule& Rule, FSkirmishKnownHostileUnit& OutKnown) const
{
	AActor* BestTarget = nullptr;
	double BestDistanceSquared = TNumericLimits<double>::Max();
	for (const auto& Entry : M_KnownHostileUnits)
	{
		AActor* const Harvester = Entry.Key.Get();
		const FSkirmishKnownHostileUnit& Known = Entry.Value;
		const double DistanceSquared = FVector::DistSquared2D(From, Known.Location);
		if (not IsValid(Harvester) || not Known.bIsHarvester || DistanceSquared >= BestDistanceSquared)
		{
			continue;
		}
		// Escorts and guns along its lane decide whether two or three light vehicles can take it.
		const float Guards = GetKnownEnemyValueNear(Known.Location, SkirmishAttackJudgement::EngageRadius);
		if (RaidValue < Guards * Rule.RequiredStrengthRatio)
		{
			continue;
		}
		BestTarget = Harvester;
		BestDistanceSquared = DistanceSquared;
		OutKnown = Known;
	}
	return BestTarget;
}

void USkirmishScoutingComponent::LogRaidSkipped(const ASkirmishEnemyController& Controller, const TCHAR* Reason)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < M_NextRaidSkipLogTime)
	{
		return;
	}
	M_NextRaidSkipLogTime = Now + SkirmishJudgementConstants::RaidSkipLogIntervalSeconds;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_ATTACK player=%d kind=raid skipped reason=%s known_harvesters=%d"),
	       Controller.GetControlledPlayer(), Reason,
	       static_cast<int32>(Algo::CountIf(M_KnownHostileUnits, [](const auto& Entry) { return Entry.Value.bIsHarvester; })));
}
