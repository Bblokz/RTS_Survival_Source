#include "SquadRetreatDeathTestScenario.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSSquadRetreatDeathTest, Log, All);

namespace SquadRetreatDeathTestScenarioPrivate
{
	constexpr int32 PlayerOwnedTeam = 1;
	constexpr int32 MinimumSoldiers = 3;
	constexpr float FindSquadTimeoutSeconds = 60.0f;
	constexpr float WaitForCoverSeconds = 25.0f;
	constexpr float RetreatDistance = 1500.0f;
	constexpr int32 DestinationAttempts = 8;
	// Long enough for the order to have taken everybody out of cover, short of anybody arriving.
	constexpr float KillDelaySeconds = 0.6f;
	constexpr float RetreatTimeoutSeconds = 120.0f;
	constexpr float RetreatInPlaceTimeoutSeconds = 10.0f;
	constexpr float SquadRemovalTimeoutSeconds = 3.0f;
	// Formation slots spread the squad around the destination.
	constexpr float ArrivalTolerance = 800.0f;
	constexpr float KillDamage = 100000000.0f;

	bool GetIsLivingSoldier(const ASquadUnit* Soldier)
	{
		return IsValid(Soldier) && const_cast<ASquadUnit*>(Soldier)->IsUnitAlive();
	}

	bool GetIsSelectable(const ASquadUnit& Soldier)
	{
		const USelectionComponent* SelectionComponent = Soldier.GetSelectionComponent();
		return IsValid(SelectionComponent) && SelectionComponent->GetCanBeSelected();
	}

	void KillSoldier(ASquadUnit& Soldier)
	{
		UGameplayStatics::ApplyDamage(&Soldier, KillDamage, nullptr, nullptr, UDamageType::StaticClass());
	}
}

void FSquadRetreatDeathTestScenario::Start()
{
	M_Phase = ESquadRetreatDeathTestPhase::WaitingForCoverScan;
	UE_LOG(LogRTSSquadRetreatDeathTest, Display, TEXT("RTS_RETREAT_DEATH_TEST scheduled"));
}

void FSquadRetreatDeathTestScenario::Check(const bool bCondition, const TCHAR* Description, const FString& Details)
{
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(
		LogRTSSquadRetreatDeathTest,
		Display,
		TEXT("RTS_RETREAT_DEATH_TEST check=%s %s %s"),
		bCondition ? TEXT("PASS") : TEXT("FAIL"),
		Description,
		*Details);
}

void FSquadRetreatDeathTestScenario::EnterPhase(
	const UWorld& World,
	const ESquadRetreatDeathTestPhase NewPhase,
	const float TimeoutSeconds)
{
	M_Phase = NewPhase;
	M_PhaseStartWorldSeconds = World.GetTimeSeconds();
	M_PhaseDeadlineWorldSeconds = M_PhaseStartWorldSeconds + TimeoutSeconds;
}

bool FSquadRetreatDeathTestScenario::GetHasPhaseTimedOut(const UWorld& World) const
{
	return World.GetTimeSeconds() >= M_PhaseDeadlineWorldSeconds;
}

float FSquadRetreatDeathTestScenario::GetPhaseSeconds(const UWorld& World) const
{
	return World.GetTimeSeconds() - M_PhaseStartWorldSeconds;
}

void FSquadRetreatDeathTestScenario::Finish(const UWorld& World)
{
	M_Phase = ESquadRetreatDeathTestPhase::Inactive;
	UE_LOG(
		LogRTSSquadRetreatDeathTest,
		Display,
		TEXT("RTS_RETREAT_DEATH_TEST RESULT %s failed_checks=%d map=%s"),
		M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"),
		M_FailedCheckCount,
		*World.GetName());
}

void FSquadRetreatDeathTestScenario::Tick(URTSCoverFinderWorldSubsystem& CoverSubsystem)
{
	UWorld* World = CoverSubsystem.GetWorld();
	if (M_Phase == ESquadRetreatDeathTestPhase::Inactive || not IsValid(World))
	{
		return;
	}
	if (M_Phase == ESquadRetreatDeathTestPhase::WaitingForCoverScan)
	{
		// The map boots paused behind the start-game widget.
		ACPPController* PlayerController = FRTS_Statics::GetRTSController(World);
		if (IsValid(PlayerController) && PlayerController->GetIsGameOnPause())
		{
			PlayerController->PauseGame(ERTSPauseGameOptions::ForceUnpause);
		}
		if (CoverSubsystem.GetHasCompletedFullScan())
		{
			EnterPhase(*World, ESquadRetreatDeathTestPhase::FindingSquad,
			           SquadRetreatDeathTestScenarioPrivate::FindSquadTimeoutSeconds);
		}
		return;
	}
	switch (M_Phase)
	{
	case ESquadRetreatDeathTestPhase::FindingSquad:
		TickFindingSquad(*World);
		return;
	case ESquadRetreatDeathTestPhase::WaitingForCover:
		TickWaitingForCover(*World);
		return;
	case ESquadRetreatDeathTestPhase::RetreatBeforeDeath:
		TickRetreatBeforeDeath(*World);
		return;
	case ESquadRetreatDeathTestPhase::RetreatAfterDeath:
		TickRetreatAfterDeath(*World);
		return;
	case ESquadRetreatDeathTestPhase::RetreatInPlace:
		TickRetreatInPlace(*World);
		return;
	case ESquadRetreatDeathTestPhase::RetreatBeforeSquadDies:
		TickRetreatBeforeSquadDies(*World);
		return;
	case ESquadRetreatDeathTestPhase::WaitingForSquadRemoval:
		TickWaitingForSquadRemoval(*World);
		return;
	default:
		return;
	}
}

TArray<ASquadUnit*> FSquadRetreatDeathTestScenario::GetLivingSoldiers() const
{
	TArray<ASquadUnit*> LivingSoldiers;
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Squad))
	{
		return LivingSoldiers;
	}
	for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		if (SquadRetreatDeathTestScenarioPrivate::GetIsLivingSoldier(Soldier))
		{
			LivingSoldiers.Add(Soldier);
		}
	}
	return LivingSoldiers;
}

FVector FSquadRetreatDeathTestScenario::GetSoldierCentre() const
{
	const TArray<ASquadUnit*> LivingSoldiers = GetLivingSoldiers();
	FVector Centre = FVector::ZeroVector;
	for (const ASquadUnit* Soldier : LivingSoldiers)
	{
		Centre += Soldier->GetActorLocation();
	}
	return LivingSoldiers.IsEmpty() ? Centre : Centre / LivingSoldiers.Num();
}

void FSquadRetreatDeathTestScenario::TickFindingSquad(UWorld& World)
{
	using namespace SquadRetreatDeathTestScenarioPrivate;
	ASquadController* BestSquad = nullptr;
	int32 BestSoldierCount = 0;
	for (TActorIterator<ASquadController> SquadIterator(&World); SquadIterator; ++SquadIterator)
	{
		ASquadController* Squad = *SquadIterator;
		const URTSComponent* SquadRTSComponent = IsValid(Squad) ? Squad->GetRTSComponent() : nullptr;
		if (not IsValid(SquadRTSComponent) || SquadRTSComponent->GetOwningPlayer() != PlayerOwnedTeam ||
			Squad->GetSquadAlreadyHasTeamWeapon())
		{
			continue;
		}
		int32 SoldierCount = 0;
		for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			SoldierCount += GetIsLivingSoldier(Soldier) ? 1 : 0;
		}
		if (SoldierCount >= MinimumSoldiers && SoldierCount > BestSoldierCount)
		{
			BestSquad = Squad;
			BestSoldierCount = SoldierCount;
		}
	}
	if (not IsValid(BestSquad))
	{
		if (GetHasPhaseTimedOut(World))
		{
			Check(false, TEXT("a player squad with at least three soldiers is on the map"));
			Finish(World);
		}
		return;
	}
	M_Squad = BestSquad;
	for (ASquadUnit* Soldier : GetLivingSoldiers())
	{
		Soldier->TryEnterNearbyCoverOnOrder();
	}
	UE_LOG(LogRTSSquadRetreatDeathTest, Display, TEXT("RTS_RETREAT_DEATH_TEST cast squad=%s soldiers=%d"),
	       *BestSquad->GetName(), BestSoldierCount);
	EnterPhase(World, ESquadRetreatDeathTestPhase::WaitingForCover, WaitForCoverSeconds);
}

void FSquadRetreatDeathTestScenario::TickWaitingForCover(UWorld& World)
{
	using namespace SquadRetreatDeathTestScenarioPrivate;
	if (not M_Squad.IsValid())
	{
		Check(false, TEXT("the test's squad lived until its retreat"));
		Finish(World);
		return;
	}
	ASquadUnit* SoldierInCover = nullptr;
	for (ASquadUnit* Soldier : GetLivingSoldiers())
	{
		if (Soldier->GetIsOccupyingCover())
		{
			SoldierInCover = Soldier;
			break;
		}
	}
	if (not IsValid(SoldierInCover) && not GetHasPhaseTimedOut(World))
	{
		return;
	}
	Check(IsValid(SoldierInCover), TEXT("a soldier of the squad holds cover before the retreat"));
	const TArray<ASquadUnit*> LivingSoldiers = GetLivingSoldiers();
	M_Victim = IsValid(SoldierInCover) ? SoldierInCover : (LivingSoldiers.IsEmpty() ? nullptr : LivingSoldiers[0]);
	if (not FindRetreatDestination(World) || not OrderRetreat(M_Destination, TEXT("first retreat")))
	{
		Finish(World);
		return;
	}
	bool bAllUnselectable = true;
	for (const ASquadUnit* Soldier : GetLivingSoldiers())
	{
		bAllUnselectable &= not GetIsSelectable(*Soldier);
	}
	Check(bAllUnselectable, TEXT("retreating soldiers cannot be selected"));
	EnterPhase(World, ESquadRetreatDeathTestPhase::RetreatBeforeDeath, KillDelaySeconds);
}

bool FSquadRetreatDeathTestScenario::FindRetreatDestination(UWorld& World)
{
	using namespace SquadRetreatDeathTestScenarioPrivate;
	constexpr float TurnPerAttemptDegrees = 360.0f / DestinationAttempts;
	const FVector Centre = GetSoldierCentre();
	for (int32 Attempt = 0; Attempt < DestinationAttempts; ++Attempt)
	{
		const FVector Direction = FVector::ForwardVector.RotateAngleAxis(
			TurnPerAttemptDegrees * Attempt, FVector::UpVector);
		bool bIsNavigable = false;
		const FVector Destination = RTSFunctionLibrary::GetLocationProjected(
			&World, Centre + Direction * RetreatDistance, true, bIsNavigable);
		if (bIsNavigable)
		{
			M_Destination = Destination;
			return true;
		}
	}
	Check(false, TEXT("there is walkable ground to fall back to"));
	return false;
}

bool FSquadRetreatDeathTestScenario::OrderRetreat(const FVector& Destination, const TCHAR* Description)
{
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Squad))
	{
		Check(false, TEXT("the squad exists for the retreat order"), Description);
		return false;
	}
	const ECommandQueueError RetreatError = Squad->RetreatToLocation(Destination, true);
	const bool bAccepted = RetreatError == ECommandQueueError::NoError &&
		Squad->GetActiveCommandID() == EAbilityID::IdRetreat;
	Check(bAccepted, TEXT("the retreat order is accepted and becomes the squad's command"),
	      FString::Printf(TEXT("%s error=%s command=%s"), Description,
	                      *UEnum::GetValueAsString(RetreatError),
	                      *UEnum::GetValueAsString(Squad->GetActiveCommandID())));
	return bAccepted;
}

void FSquadRetreatDeathTestScenario::TickRetreatBeforeDeath(UWorld& World)
{
	using namespace SquadRetreatDeathTestScenarioPrivate;
	if (not GetHasPhaseTimedOut(World))
	{
		return;
	}
	ASquadController* Squad = M_Squad.Get();
	ASquadUnit* Victim = M_Victim.Get();
	if (not IsValid(Squad) || not GetIsLivingSoldier(Victim))
	{
		Check(false, TEXT("the squad and its chosen soldier live until the kill"));
		Finish(World);
		return;
	}
	Check(not Victim->GetHasCoverAssignment(), TEXT("the retreat took the soldier out of his cover"));
	KillSoldier(*Victim);
	M_Bodies.Add(Victim);
	Check(not Victim->IsUnitAlive(), TEXT("the chosen soldier died"));
	Check(not GetIsSelectable(*Victim), TEXT("the body of a soldier that died while retreating cannot be selected"));
	Check(not Squad->GetSquadUnitsChecked().Contains(Victim), TEXT("the body left its squad"));
	Check(Squad->GetActiveCommandID() == EAbilityID::IdRetreat,
	      TEXT("the retreat goes on while living soldiers are still on their way"),
	      UEnum::GetValueAsString(Squad->GetActiveCommandID()));
	EnterPhase(World, ESquadRetreatDeathTestPhase::RetreatAfterDeath, RetreatTimeoutSeconds);
}

void FSquadRetreatDeathTestScenario::CheckBodiesStayUnselectable(const TCHAR* When)
{
	bool bAllUnselectable = true;
	for (const TWeakObjectPtr<ASquadUnit>& Body : M_Bodies)
	{
		if (const ASquadUnit* BodyUnit = Body.Get())
		{
			bAllUnselectable &= not SquadRetreatDeathTestScenarioPrivate::GetIsSelectable(*BodyUnit);
		}
	}
	Check(bAllUnselectable, TEXT("bodies stay unselectable"), When);
}

void FSquadRetreatDeathTestScenario::TickRetreatAfterDeath(UWorld& World)
{
	using namespace SquadRetreatDeathTestScenarioPrivate;
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Squad))
	{
		Check(false, TEXT("the squad lived through its first retreat"));
		Finish(World);
		return;
	}
	if (Squad->GetActiveCommandID() == EAbilityID::IdRetreat)
	{
		if (GetHasPhaseTimedOut(World))
		{
			Check(false, TEXT("the retreat ends once the living soldiers arrived"),
			      FString::Printf(TEXT("still retreating after %.0f s"), GetPhaseSeconds(World)));
			Finish(World);
		}
		return;
	}
	float FarthestFromDestination = 0.0f;
	bool bAllSelectable = true;
	for (const ASquadUnit* Soldier : GetLivingSoldiers())
	{
		FarthestFromDestination = FMath::Max(
			FarthestFromDestination, FVector::Dist2D(Soldier->GetActorLocation(), M_Destination));
		bAllSelectable &= GetIsSelectable(*Soldier);
	}
	Check(FarthestFromDestination <= ArrivalTolerance,
	      TEXT("the retreat ends only after every living soldier arrived"),
	      FString::Printf(TEXT("farthest_cm=%.0f after_s=%.1f"), FarthestFromDestination, GetPhaseSeconds(World)));
	Check(bAllSelectable, TEXT("the living soldiers can be selected again after the retreat"));
	CheckBodiesStayUnselectable(TEXT("after the first retreat"));

	if (not OrderRetreat(GetSoldierCentre(), TEXT("retreat to where the squad stands")))
	{
		Finish(World);
		return;
	}
	EnterPhase(World, ESquadRetreatDeathTestPhase::RetreatInPlace, RetreatInPlaceTimeoutSeconds);
}

void FSquadRetreatDeathTestScenario::TickRetreatInPlace(UWorld& World)
{
	using namespace SquadRetreatDeathTestScenarioPrivate;
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Squad))
	{
		Check(false, TEXT("the squad lived through its retreat in place"));
		Finish(World);
		return;
	}
	const bool bIsRetreating = Squad->GetActiveCommandID() == EAbilityID::IdRetreat;
	if (bIsRetreating && not GetHasPhaseTimedOut(World))
	{
		return;
	}
	Check(not bIsRetreating, TEXT("a retreat to where the squad already stands ends"),
	      FString::Printf(TEXT("after_s=%.1f"), GetPhaseSeconds(World)));
	if (not FindRetreatDestination(World) || not OrderRetreat(M_Destination, TEXT("last retreat")))
	{
		Finish(World);
		return;
	}
	EnterPhase(World, ESquadRetreatDeathTestPhase::RetreatBeforeSquadDies, KillDelaySeconds);
}

void FSquadRetreatDeathTestScenario::TickRetreatBeforeSquadDies(UWorld& World)
{
	using namespace SquadRetreatDeathTestScenarioPrivate;
	if (not GetHasPhaseTimedOut(World))
	{
		return;
	}
	const TArray<ASquadUnit*> LivingSoldiers = GetLivingSoldiers();
	Check(not LivingSoldiers.IsEmpty(), TEXT("soldiers are left to kill during the last retreat"));
	// All in one frame, as a shell landing among them would.
	for (ASquadUnit* Soldier : LivingSoldiers)
	{
		M_Bodies.Add(Soldier);
		KillSoldier(*Soldier);
	}
	CheckBodiesStayUnselectable(TEXT("right after the whole squad died"));
	EnterPhase(World, ESquadRetreatDeathTestPhase::WaitingForSquadRemoval, SquadRemovalTimeoutSeconds);
}

void FSquadRetreatDeathTestScenario::TickWaitingForSquadRemoval(UWorld& World)
{
	const ASquadController* Squad = M_Squad.Get();
	const bool bSquadIsGone = not IsValid(Squad);
	if (not bSquadIsGone && not GetHasPhaseTimedOut(World))
	{
		return;
	}
	Check(bSquadIsGone, TEXT("a squad that died out while retreating is removed"));
	CheckBodiesStayUnselectable(TEXT("after the squad was removed"));
	Finish(World);
}

#endif
