#include "BerlinInspection.h"

#if RTS_WITH_MAP_TESTS
#include "BerlinPatrol.h"
#include "Components/BoxComponent.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"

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
		float Damage = Health->GetMaxHealth() * Lethal;
		Health->TakeDamage(Damage, ERTSDamageType::Kinetic);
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

	static bool QuietArmy(FBerlinRun& Run, const FCoopEnemyPolicy& Enemy, const FCoopUnitClaims& Claims)
	{
		constexpr double PatrolTravelCm = 300;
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
			if (Entry.Value.Issuer == ECoopIssuer::ScriptAttack
				|| (Entry.Value.Issuer == ECoopIssuer::Army && not Enemy.Local(Position) && not bHoldsPost))
			{
				UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN away=%s source=%s at=%s from=%s"),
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
		const bool bChecked = Stats->ChecksFirst || Stats->ChecksSecond;
		if (Stats->Ground || Stats->Planes || Stats->FirstFormations || Stats->SecondFormations
			|| bChecked || not QuietArmy(*this, Enemy, *Claims))
		{
			// The timed patrol check ends the quiet phase's first part: reaching it means the base was too slow.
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
	if (not bRunner || Enemy.Alarm().Fact.Cause != ECoopDiscovery::Forecourt)
	{
		Check(TEXT("unexpected_alarm"), false);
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
