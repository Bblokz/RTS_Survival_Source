#include "BerlinInspection.h"

#if RTS_WITH_MAP_TESTS
#include "BerlinPatrol.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace BerlinCheck
{
	static bool Kill(AActor* Unit)
	{
		auto* Health = IsValid(Unit) ? Unit->FindComponentByClass<UHealthComponent>() : nullptr;
		if (not IsValid(Health) || Health->GetCurrentHealth() <= 0)
		{
			return false;
		}
		constexpr float Lethal = 10.f;
		// Through the actor, as a weapon hits: a tank dies inside its own TakeDamage, while the component alone
		// only zeroes the health and leaves a "dead" tank that still holds supply points.
		Unit->TakeDamage(Health->GetMaxHealth() * Lethal,
			FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, nullptr);
		return not IsValid(Unit) || not IsValid(Health) || Health->GetCurrentHealth() <= 0;
	}

	static void AddTargets(AActor* Unit, TArray<TWeakObjectPtr<AActor>>& Targets)
	{
		auto* Squad = Cast<ASquadController>(Unit);
		if (not Squad)
		{
			Targets.Add(Unit);
			return;
		}
		for (auto* Soldier : Squad->GetSquadUnitsForNetRoster())
		{
			Targets.Add(Soldier);
		}
	}

	static int32 ClearWave(const FCoopUnitClaims& Claims)
	{
		TArray<TWeakObjectPtr<AActor>> Targets;
		for (const auto& Entry : Claims.Rows)
		{
			auto* Unit = Entry.Value.Actor.Get();
			if (Unit && Entry.Value.Issuer == ECoopIssuer::ScriptAttack
				&& FRTSPlayers::GetOwningPlayerOfActor(Unit) == CoopEnemy::Soviet)
			{
				AddTargets(Unit, Targets);
			}
		}
		int32 Defeated = 0;
		for (const auto& Target : Targets)
		{
			Defeated += Kill(Target.Get());
		}
		return Defeated;
	}

	static bool Forecourt(const FBerlinFrame& Frame, const FCoopUnitClaims& Claims)
	{
		auto* Root = FCoopMapValidator::Bindings(Frame.World);
		auto* Area = Root ? Root->Source(TEXT("Coop.Forecourt")).Get() : nullptr;
		auto* Fallback = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(&Frame.World);
		if (not Area || not Fallback || Frame.Context.Enemy->Alarm().Watch < 0)
		{
			return false;
		}
		const auto* Box = Area->FindComponentByClass<UBoxComponent>();
		const FVector Goal = Box ? Box->GetComponentLocation() : Area->GetActorLocation();
		TArray<TWeakObjectPtr<AActor>> Candidates;
		for (const auto& Entry : Claims.Rows)
		{
			auto* Unit = Entry.Value.Actor.Get();
			if (Unit && Unit->IsA<ATankMaster>() && Frame.Context.Enemy->Watched(Unit))
			{
				Candidates.Add(Unit);
			}
		}
		for (const auto& Candidate : Candidates)
		{
			auto* Unit = Candidate.Get();
			if (not Unit || not Fallback->ForceUnitToFallBack(Unit) || not Candidate.Get())
			{
				continue;
			}
			// Let the authored trigger or mission roster poll report the real fleeing unit.
			return Unit->SetActorLocation(Goal, false, nullptr, ETeleportType::TeleportPhysics);
		}
		return false;
	}

	static bool QuietArmy(FBerlinRun& Run, const FCoopEnemyPolicy& Enemy, const FCoopUnitClaims& Claims,
		const uint32 Now)
	{
		constexpr double PatrolTravelCm = 300;
		// A squad walking round a building at the edge of home crosses the line for a moment; leaving stays out.
		constexpr uint32 AwayGraceMs = 10 * Second;
		// Placed guards stand outside the Soviet base on purpose; a fight may shift them a little.
		constexpr double GuardRoomCm = 1500;
		for (const auto& Entry : Claims.Rows)
		{
			auto* Unit = Entry.Value.Actor.Get();
			if (not Unit || Entry.Value.bAircraft || not Entry.Value.bBound)
			{
				continue;
			}
			const FVector Position = SkirmishUnitOrders::GetUnitLocation(*Unit);
			const FVector Placed = Run.ArmyOrigins.FindOrAdd(Entry.Key, Position);
			const bool bHoldsPost = FVector::Dist2D(Position, Placed) < GuardRoomCm;
			if (Entry.Value.Issuer == ECoopIssuer::ScriptPatrol)
			{
				const FVector Origin = Run.PatrolOrigins.FindOrAdd(Entry.Key, Position);
				Run.bPatrolMoved |= FVector::Dist2D(Position, Origin) >= PatrolTravelCm;
			}
			const bool bOutside = Entry.Value.Issuer == ECoopIssuer::Army && not Enemy.Local(Position) && not bHoldsPost;
			if (not bOutside)
			{
				Run.ArmyAwaySince.Remove(Entry.Key);
			}
			const uint32 AwaySince = bOutside ? Run.ArmyAwaySince.FindOrAdd(Entry.Key, Now) : Now;
			if (Entry.Value.Issuer == ECoopIssuer::ScriptAttack || (bOutside && Now - AwaySince >= AwayGraceMs))
			{
				UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_AWAY unit=%s source=%s at=%s from=%s"),
					*Unit->GetName(), *Entry.Value.Source.ToString(), *Position.ToCompactString(),
					*Placed.ToCompactString());
				return false;
			}
		}
		return FBerlinInspection::BuildingsAtHome(Enemy);
	}
}

void FBerlinRun::War(const FBerlinFrame& Frame)
{
	using namespace BerlinCheck;
	const auto& Enemy = *Frame.Context.Enemy;
	const auto* Stats = FBerlinInspection::Stats(Enemy);
	const auto* Claims = FBerlinInspection::Claims(Enemy);
	if (not Stats || not Claims)
	{
		Check(TEXT("policy_access"), false, TEXT("reason=missing_FBerlinInspection_friend"));
		return;
	}
	BerlinPatrolTrace::Host(*this, Frame, *Claims);
	const FString& Step = Steps[Index];
	if (Enemy.Quiet())
	{
		// The timed patrol check ends the quiet phase's first part: reaching it before the base settled means the
		// base was too slow. Once quiet has passed, a long case (Full's supply trips) may reach the checks.
		const int32 Checks = Stats->ChecksFirst + Stats->ChecksSecond;
		const bool bChecked = Checks > 0 && not Passed.Contains(TEXT("quiet"));
		// A timed check sends its groups out as formations towards the players' HQs (FCoopEnemyPolicy::IssueFormation,
		// one per group); before any check a formation is an attack during the quiet phase. Waves count as Ground.
		const int32 Formations = Stats->FirstFormations + Stats->SecondFormations;
		if (Stats->Ground || Stats->Planes || (Formations > 0 && Checks == 0)
			|| bChecked || not QuietArmy(*this, Enemy, *Claims, Frame.Context.Now))
		{
			Check(bChecked ? TEXT("quiet") : TEXT("home_only"), false, FString::Printf(
				TEXT("built=%d trained=%d patrol_moved=%d ground=%d planes=%d formations=%d checks=%d army=%d"),
				Stats->Built, Stats->Trained, bPatrolMoved, Stats->Ground, Stats->Planes,
				Stats->FirstFormations + Stats->SecondFormations, Stats->ChecksFirst + Stats->ChecksSecond, Claims->ArmyCV));
			return;
		}
		if (Stats->Built > 0 && Stats->Trained > 0 && bPatrolMoved)
		{
			Check(TEXT("quiet"), true, FString::Printf(TEXT("built=%d trained=%d"), Stats->Built, Stats->Trained));
		}
		if (Step == TEXT("alarm") && not bRunner)
		{
			bRunner = Forecourt(Frame, *Claims);
		}
		return;
	}
	// A Soviet unit that fled home on its own (Full: after the check groups met the players) raises the same
	// forecourt alarm as the driver's runner; any other cause is a fault of the quiet phase.
	if (Enemy.Alarm().Fact.Cause == ECoopDiscovery::Forecourt && not bRunner)
	{
		bRunner = true;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_ALARM side=host runner=natural at=%s"),
			*Enemy.Alarm().Fact.Location.ToCompactString());
	}
	if (Enemy.Alarm().Fact.Cause != ECoopDiscovery::Forecourt)
	{
		const FCoopDiscoveryFact& Fact = Enemy.Alarm().Fact;
		Check(TEXT("unexpected_alarm"), false, FString::Printf(TEXT("cause=%d at=%s runner=%d"),
			static_cast<int32>(Fact.Cause), *Fact.Location.ToCompactString(), bRunner));
		return;
	}
	if (Stats->Adopted && Stats->Adopted == Stats->Survivors)
	{
		Check(TEXT("handoff"), Stats->Transitions == 1, FString::Printf(TEXT("adopted=%d survivors=%d"),
			Stats->Adopted, Stats->Survivors));
	}
	if (Stats->Ground > 0 && Enemy.War() && Stats->FirstFormations + Stats->SecondFormations > 0)
	{
		Check(TEXT("waves"), true, FString::Printf(TEXT("ground=%d"), Stats->Ground));
	}
	if (Step == TEXT("win") && Frame.Context.Now >= LastAction + Second)
	{
		LastAction = Frame.Context.Now;
		Kills += ClearWave(*Claims);
	}
}

void FBerlinRun::ClearCraneGuards(const FBerlinFrame& Frame)
{
	using namespace BerlinCheck;
	if (not bHost)
	{
		return;
	}
	const auto* Root = FCoopMapValidator::Bindings(Frame.World);
	if (not Root)
	{
		return;
	}
	// Only the three PTRS posts and two T-26s guarding the crane and its truck approach.
	const FName Guards[] =
	{
		TEXT("Rus_Squad_PTRS_Soviet"), TEXT("Rus_Squad_PTRS_Soviet3"), TEXT("Rus_Squad_LargePTRSSquad"),
		TEXT("Rus_Vehicle_T26_Soviet"), TEXT("Rus_Vehicle_T26_Soviet2")
	};
	TArray<TWeakObjectPtr<AActor>> Targets;
	for (const FName Guard : Guards)
	{
		auto* Unit = Root->Source(Guard).Get();
		if (Unit && FRTSPlayers::GetOwningPlayerOfActor(Unit) == CoopEnemy::Soviet)
		{
			AddTargets(Unit, Targets);
		}
	}
	int32 Defeated = 0;
	for (const auto& Target : Targets)
	{
		auto* Unit = Target.Get();
		if (Unit && FRTSPlayers::GetOwningPlayerOfActor(Unit) == CoopEnemy::Soviet)
		{
			Defeated += Kill(Unit);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_SUPPLY side=host guards=%d defeated=%d"),
		Targets.Num(), Defeated);
}

void FBerlinRun::ClearCraneCircle(const FBerlinFrame& Frame, const FVector& Centre, const float CaptureRadius)
{
	using namespace BerlinCheck;
	// Shooters just outside the circle kill the visitor before the flag turns.
	constexpr float FireMarginCm = 2500.f;
	const float Reach = CaptureRadius + FireMarginCm;
	TArray<TWeakObjectPtr<AActor>> Targets;
	TSet<const ASquadController*> Squads;
	for (TActorIterator<APawn> Pawn(&Frame.World); Pawn; ++Pawn)
	{
		// Ground units only: aircraft overhead do not hold the point, and a squad dies through its soldiers.
		if (Pawn->IsA<AAircraftMaster>() || Pawn->IsA<ASquadController>()
			|| FRTSPlayers::GetOwningPlayerOfActor(*Pawn) != CoopEnemy::Soviet
			|| FVector::Dist2D(Pawn->GetActorLocation(), Centre) > Reach)
		{
			continue;
		}
		// The whole squad: a mate left alive outside the reach flees and, surviving, raises the alarm.
		const auto* Soldier = Cast<ASquadUnit>(*Pawn);
		ASquadController* Squad = Soldier ? Soldier->GetSquadControllerChecked().Get() : nullptr;
		if (not IsValid(Squad))
		{
			Targets.Add(*Pawn);
			continue;
		}
		if (not Squads.Contains(Squad))
		{
			Squads.Add(Squad);
			AddTargets(Squad, Targets);
		}
	}
	int32 Defeated = 0;
	for (const auto& Target : Targets)
	{
		Defeated += Kill(Target.Get());
	}
	if (Defeated)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_SUPPLY side=host circle_defeated=%d"), Defeated);
	}
}

void FBerlinRun::Loss(const FBerlinFrame& Frame)
{
	using namespace BerlinCheck;
	const bool bFirst = Steps[Index] == TEXT("one_hq");
	const uint8 Owner = bFirst ? Host : Guest;
	const auto* Seat = Frame.Context.Players.Arrival.Seat(Owner);
	constexpr uint32 SurvivalWindow = 3 * Second;
	if (not Seat || Passed.Contains(Steps[Index]) || (not bFirst && Frame.Context.Now < LastAction + SurvivalWindow))
	{
		return;
	}
	if (Seat->Phase == ECoopHQPhase::Ready && Kill(Seat->Base.Get()))
	{
		LastAction = Frame.Context.Now;
	}
}
#endif
