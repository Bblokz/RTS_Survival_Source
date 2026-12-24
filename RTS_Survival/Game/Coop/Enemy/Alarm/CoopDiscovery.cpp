#include "../Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GA_ReconFlight.h"
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Enemy/Skirmish/Perception/SkirmishPerceptionComponent.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace CoopDiscovery
{
	FVector Nearest(AActor& Runner)
	{
		const FVector From = SkirmishUnitOrders::GetUnitLocation(Runner);
		const auto* Manager = FRTS_Statics::GetGameUnitManager(&Runner);
		if (not IsValid(Manager))
		{
			return From;
		}
		FVector Result = From;
		double Best = TNumericLimits<double>::Max();
		const auto Test = [&](AActor* Human)
		{
			if (not IsValid(Human) || not Human->IsUnitAlive())
			{
				return;
			}
			const double Distance = FVector::DistSquared2D(From,Human->GetActorLocation());
			if (Distance < Best)
			{
				Best = Distance;
				Result = Human->GetActorLocation();
			}
		};
		const auto Soldiers = Manager->GetSquadUnitsOfPlayers(CoopEnemy::Both);
		const auto Tanks = Manager->GetTanksOfPlayers(CoopEnemy::Both);
		for (auto* Soldier : Soldiers)
		{
			Test(Soldier);
		}
		for (auto* Tank : Tanks)
		{
			Test(Tank);
		}
		return Result;
	}
}

void FCoopEnemyPolicy::ArmWatch()
{
	if (not bM_Running || bM_Frozen || not Quiet() || Alarm().Watch >= 0 || not GetIsValidController())
	{
		return;
	}
	auto* Watch = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(M_Controller.Get());
	if (not IsValid(Watch))
	{
		M_Map.Fault(TEXT("Watch"),TEXT("Missing fallback subsystem"));
		return;
	}
	M_Map.Fallback.OwningPlayerToWatch = CoopEnemy::Soviet;
	Watch->StartFallbackWatch(M_Map.Fallback);
	M_Map.Alarm.Watch = M_Now;
	M_Map.Alarm.NextPoll = M_Now;
}

void FCoopEnemyPolicy::Aimed(const uint8 Seat, const uint64 Sequence, UGlobalAbility* Ability,
                            const FVector& Start, const FVector& End)
{
	if (not bM_Running || bM_Frozen || (Seat != 1 && Seat != 2) || not IsValid(Ability)
		|| (M_Aimed.Contains(Seat) && M_Aimed.FindRef(Seat) >= Sequence))
	{
		return;
	}
	M_Aimed.Add(Seat,Sequence);
	FVector Hit;
	if (Quiet() && Alarm().Aircraft(Ability) && Alarm().Strip(Start,End,Hit))
	{
		const auto Cause = Ability->IsA<UGA_ReconFlight>() ? ECoopDiscovery::Aircraft : ECoopDiscovery::Strike;
		Raise({Cause,Hit,M_Now,M_Tick,Seat});
	}
	if (War())
	{
		Perceive(Seat,Ability,Start,End);
	}
}

void FCoopEnemyPolicy::Perceive(const uint8 Seat, UGlobalAbility* Ability, const FVector& Start, const FVector& End)
{
	RTS_COOP_COST(Policy);
	if (not GetIsValidController())
	{
		return;
	}
	auto* Perception = M_Controller->FindComponentByClass<USkirmishPerceptionComponent>();
	if (not IsValid(Perception))
	{
		return;
	}
	TGuardValue<int32> Owner(M_EvidenceOwner,Seat);
	Perception->OnHumanAbilityAimed(Ability,Start,End);
}

bool FCoopEnemyPolicy::Watched(AActor* Unit) const
{
	const auto* Claim = M_Claims.Find(Unit);
	return Quiet() && Claim && UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit) && (Claim->Issuer == ECoopIssuer::ScriptPatrol || Claim->Issuer == ECoopIssuer::FixedPost)
		&& FRTSPlayers::GetOwningPlayerOfActor(Unit) == CoopEnemy::Soviet;
}

void FCoopEnemyPolicy::Forecourt(AActor* Unit)
{
	if (not bM_Running || bM_Frozen || not IsValid(Unit) || not Quiet())
	{
		return;
	}
	AActor* Runner = UEnemyFallbackSubsystem::ResolveFallbackUnit(Unit);
	const auto* Fallback = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(Unit);
	if (IsValid(Fallback) && Watched(Runner) && Fallback->GetIsFleeing(Runner) && M_Map.AtForecourt(*Runner))
	{
		Raise({ECoopDiscovery::Forecourt,CoopDiscovery::Nearest(*Runner),M_Now,M_Tick});
	}
}

bool FCoopEnemyPolicy::RunningSurvivor(AActor& Unit, const int64 First)
{
	const auto Running = [this, First](AActor* Member)
	{
		if (not IsValid(Member) || not Member->IsUnitAlive())
		{
			return false;
		}
		auto* Progress = M_Progress.Find(Member);
		return Progress && Progress->Sample(Member->GetActorLocation(), M_Now)
			&& Alarm().Survived(M_Now, FMath::Max(First, Progress->RunningSince));
	};
	if (const auto* Squad = Cast<ASquadController>(&Unit))
	{
		return Squad->GetSquadUnitsForNetRoster().ContainsByPredicate(Running);
	}
	return Running(&Unit);
}

void FCoopEnemyPolicy::PollRunners()
{
	if (not Quiet() || Alarm().Watch < 0 || Alarm().NextPoll > M_Now || not GetIsValidController())
	{
		return;
	}
	constexpr int64 Second = 1000;
	M_Map.Alarm.NextPoll += Second;
	const auto* Fallback = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(M_Controller.Get());
	if (not IsValid(Fallback))
	{
		return;
	}
	const auto Units = Fallback->GetFleeingUnits();
	TArray<TWeakObjectPtr<AActor>> Runners;
	for (AActor* Unit : Units)
	{
		if (not Watched(Unit))
		{
			continue;
		}
		Runners.Add(Unit);
		const double Start = Fallback->GetFleeStartSeconds(Unit);
		const double Age = Fallback->GetWorld()->GetTimeSeconds() - Start;
		const int64 First = FMath::Max<int64>(0,M_Now - FMath::FloorToInt64(Age * Second));
		if (Start >= 0 && RunningSurvivor(*Unit, First))
		{
			Raise({ECoopDiscovery::Survivor,CoopDiscovery::Nearest(*Unit),M_Now,M_Tick});
			return;
		}
	}
	if (Runners != M_Runners)
	{
		M_Runners = Runners;
		M_Map.RunnerSet(Runners);
	}
}

void FCoopEnemyPolicy::Raise(const FCoopDiscoveryFact Evidence)
{
	if (not M_Map.Alarm.Raise(Evidence))
	{
		return;
	}
	++M_Stats.Transitions;
	M_Pressure.Limit = M_Limits.Pressure(0);
	Handoff();
	M_Runners.Reset();
	M_Progress.Reset();
	M_Map.RunnerSet({});
	for (const auto& Source : M_Map.Sources)
	{
		if (Source.Kind == ECoopSource::Sortie || Source.Kind == ECoopSource::Repeat || Source.Kind == ECoopSource::Muster)
		{
			StartSource(Source.Id,1,Evidence.Ms + Source.Delay);
		}
	}
	M_Map.Phase(Alarm().Phase,Evidence);
	M_Map.AlarmRaised(Evidence);
}

void FCoopEnemyPolicy::CheckPatrols()
{
	if (not GetIsValidController())
	{
		return;
	}
	const auto* Watch = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(M_Controller.Get());
	TArray<FCoopPatrolChoice> Groups;
	for (const auto& Entry : M_Claims.Rows)
	{
		const auto& Claim = Entry.Value;
		auto* Unit = Claim.Actor.Get();
		const auto Job = M_Jobs.FindRef(Claim.Source);
		if (not Job || Job->Spec.Kind != ECoopSource::Ground || Claim.Issuer != ECoopIssuer::ScriptPatrol
			|| not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit) || Claim.bAdvancing
			|| not Watched(Unit) || (Watch && Watch->GetIsFleeing(Unit)))
		{
			continue;
		}
		auto* Group = Groups.FindByPredicate([&Claim](const FCoopPatrolChoice& Item)
		{
			return Item.Id == Claim.Source;
		});
		if (not Group)
		{
			Group = &Groups.AddDefaulted_GetRef();
			Group->Id = Claim.Source;
		}
		Group->CV += Claim.Charge.CV;
		Group->Values.Add(Claim.Charge.CV);
		Group->Tickets.Add(Entry.Key);
	}
	const auto Distance = [this](const FCoopPatrolChoice& Group, const uint8 Seat)
	{
		FVector From = SkirmishUnitOrders::GetUnitLocation(*M_Claims.Rows.FindChecked(Group.Tickets[0]).Actor.Get());
		const auto Points = M_Map.Route(Group.Id, From, Seat);
		double Length = 0;
		for (const FVector& Point : Points)
		{
			Length += FVector::Dist2D(From,Point);
			From = Point;
		}
		return Length + FVector::Dist2D(From,M_Map.HQ(Seat));
	};
	for (auto& Group : Groups)
	{
		Group.First = (M_Pressure.Alive & 1) ? Distance(Group,1) : 0;
		Group.Second = (M_Pressure.Alive & 2) ? Distance(Group,2) : 0;
	}
	const auto Orders = FCoopQuietOrders::Choose(Groups,M_Pressure.Alive,M_Map.LessThreatened());
	M_Stats.CheckMs = M_Now;
	M_Stats.ChecksFirst += not Orders.First.IsEmpty();
	M_Stats.ChecksSecond += not Orders.Second.IsEmpty();
	Dispatch(Orders.First,1);
	Dispatch(Orders.Second,2);
}
