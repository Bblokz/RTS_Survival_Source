#include "../Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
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
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyRetreatController/EnemyRetreatController.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"
#include "RTS_Survival/Missions/Berlin/Relay/BerlinRelayDefenceSubsystem.h"

namespace CoopHandoff
{
	bool Live(AActor* Unit)
	{
		return UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit)
			&& FRTSPlayers::GetOwningPlayerOfActor(Unit) == CoopEnemy::Soviet;
	}

	bool Engaged(AActor& Unit)
	{
		constexpr float ContactSeconds = 8.f;
		const auto* Component = Unit.FindComponentByClass<URTSComponent>();
		return IsValid(Component) && Component->GetSecondsSinceLastCombatEvent() < ContactSeconds;
	}
}

void FCoopEnemyPolicy::Handoff()
{
	RTS_COOP_COST(Patrol);
	if (not GetIsValidController())
	{
		return;
	}
	TArray<uint64> Keys;
	M_Claims.Rows.GetKeys(Keys);
	for (const uint64 Key : Keys)
	{
		Quarantine(Key);
	}
	auto* Fallback = UEnemyFallbackSubsystem::GetEnemyFallbackSubsystem(M_Controller.Get());
	if (IsValid(Fallback))
	{
		Fallback->StopFallbackWatch();
		Fallback->M_EscortedGroups.Reset();
		Fallback->M_FleeingUnits.Reset();
		Fallback->M_FleeStartSeconds.Reset();
		Fallback->M_SquadTracks.Reset();
	}
	const auto Sources = M_Map.Sources;
	for (const auto& Source : Sources)
	{
		if (Source.Kind != ECoopSource::Ground || M_Handoff.Released.Contains(Source.Id) || not Source.Ground.IsValid())
		{
			continue;
		}
		M_Handoff.Released.Add(Source.Id);
		Source.Ground->StopSpawner();
		Source.Ground->ReleaseLivingUnitsForExternalControl();
	}
	for (const uint64 Key : Keys)
	{
		Transfer(Key);
	}
}

void FCoopEnemyPolicy::Quarantine(const uint64 Ticket)
{
	if (not M_Claims.Quarantine(Ticket))
	{
		return;
	}
	auto& Claim = M_Claims.Rows.FindChecked(Ticket);
	AActor* Unit = Claim.Actor.Get();
	if (not CoopHandoff::Live(Unit))
	{
		M_Handoff.Retry.AddUnique(Ticket);
		return;
	}
	Claim.bEngaged = Claim.bAdvancing || CoopHandoff::Engaged(*Unit);
	if (Claim.bEngaged)
	{
		if (not Claim.Charge.Owner)
		{
			Claim.Charge.Owner = Sector(SkirmishUnitOrders::GetUnitLocation(*Unit));
		}
		M_Pressure.Absorb(Claim.Charge);
	}
}

void FCoopEnemyPolicy::Transfer(const uint64 Ticket)
{
	RTS_COOP_COST(Patrol);
	auto* Row = M_Claims.Rows.Find(Ticket);
	if (not Row || Row->Issuer != ECoopIssuer::Transferring || not GetIsValidController())
	{
		return;
	}
	AActor* Unit = Row->Actor.Get();
	auto* Squad = Cast<ASquadController>(Unit);
	if (IsValid(Squad) && not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		M_Handoff.Retry.AddUnique(Ticket);
		return;
	}
	if (not CoopHandoff::Live(Unit))
	{
		Retire(Ticket);
		return;
	}
	if (not Row->bDetached)
	{
		++M_Stats.Survivors;
		Row->bDetached = true;
		Detach(*Unit);
	}
	auto* Direct = M_Controller->GetEnemyDirectControlComponent();
	if (not IsValid(Direct) || not CoopHandoff::Live(Unit))
	{
		M_Handoff.Retry.AddUnique(Ticket);
		return;
	}
	TGuardValue<uint64> Scope(M_Handoff.Registering,Ticket);
	if (not Direct->RegisterDirectControlUnit(Unit))
	{
		M_Handoff.Retry.AddUnique(Ticket);
		return;
	}
	if (not M_Claims.Adopt(Ticket))
	{
		return;
	}
	++M_Stats.Adopted;
	if (not M_Pressure.Contains(Ticket) && CoopHandoff::Live(Unit))
	{
		Recall(*Unit);
	}
}

void FCoopEnemyPolicy::Detach(AActor& Actor) const
{
	if (not GetIsValidController())
	{
		return;
	}
	if (auto* Retreat = M_Controller->GetEnemyRetreatController())
	{
		const auto Matches = [&Actor](const FRetreatElement& Element)
		{
			return Element.Unit.IsValid() && Element.Unit->GetOwnerActor() == &Actor;
		};
		for (auto& Group : Retreat->M_ActiveRetreats)
		{
			Group.RetreatingSquadControllers.RemoveAll(Matches);
			Group.ReverseRetreatUnits.RemoveAll(Matches);
		}
	}
	TArray<ASquadController*> Squads;
	TArray<ATankMaster*> Tanks;
	if (auto* Squad = Cast<ASquadController>(&Actor))
	{
		Squads.Add(Squad);
	}
	if (auto* Tank = Cast<ATankMaster>(&Actor))
	{
		Tanks.Add(Tank);
	}
	if (auto* Formation = M_Controller->GetEnemyFormationController())
	{
		Formation->RemoveUnitsFromAnyFormation(Squads,Tanks);
	}
	if (auto* Direct = M_Controller->GetEnemyDirectControlComponent())
	{
		Direct->DeregisterDirectControlUnit(&Actor);
	}
	if (ICommands* Commands = Cast<ICommands>(&Actor))
	{
		Commands->SetUnitToIdle();
	}
}

void FCoopEnemyPolicy::Recall(AActor& Actor) const
{
	if (ICommands* Commands = Cast<ICommands>(&Actor))
	{
		Commands->MoveToLocation(M_Map.Home.GetLocation(),true,M_Map.Home.Rotator());
		Commands->RegisterAsBlackboardIdle(false);
	}
}

void FCoopEnemyPolicy::Review(const uint64 Ticket)
{
	RTS_COOP_COST(Patrol);
	auto* Claim = M_Claims.Rows.Find(Ticket);
	if (not Claim || not Claim->bBound)
	{
		return;
	}
	AActor* Unit = Claim->Actor.Get();
	auto* Squad = Cast<ASquadController>(Unit);
	if (IsValid(Squad) && not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		return;
	}
	if (not IsValid(Unit) || (not Claim->bAircraft && not CoopHandoff::Live(Unit)))
	{
		Retire(Ticket);
		return;
	}
	// A defender of the relay bunker gets its orders there, not to an HQ or home.
	if (Claim->bAircraft || UBerlinRelayDefenceSubsystem::GetIsDefending(Unit))
	{
		return;
	}
	if (Claim->Issuer != ECoopIssuer::Army)
	{
		Route(Ticket);
		return;
	}
	auto* Commands = Cast<ICommands>(Unit);
	const bool bHome = Local(SkirmishUnitOrders::GetUnitLocation(*Unit));
	constexpr int64 RetryMs = 2000;
	if (not bHome && Quiet() && M_Now - Claim->LastOrder >= RetryMs)
	{
		Claim->LastOrder = M_Now;
		Recall(*Unit);
		return;
	}
	if (bHome && Commands && Commands->GetIsUnitIdle() && not CoopHandoff::Engaged(*Unit)
		&& M_Now - Claim->LastOrder >= RetryMs)
	{
		M_Pressure.Release(Ticket);
	}
}

void FCoopEnemyPolicy::Retire(const uint64 Ticket)
{
	RTS_COOP_COST(Patrol);
	M_Standstill.Remove(Ticket);
	const auto* Claim = M_Claims.Rows.Find(Ticket);
	if (not Claim)
	{
		return;
	}
	const auto Job = M_Jobs.FindRef(Claim->Source);
	if (Job && Claim->bBound)
	{
		Job->Gathering.RemoveSingle(Ticket);
		Job->Batch.RemoveSingle(Ticket);
		if (Job->Pending.RemoveSingle(Ticket))
		{
			Job->LastLimit = -1;
		}
	}
	if (Job && Job->Spec.Kind == ECoopSource::Rail && Claim->bBound)
	{
		auto* Progress = Claim->Occurrence == M_Train.Facts.Occurrence
			? &M_Train.Facts : M_PriorTrains.Find(Claim->Occurrence);
		if (Progress && Progress->Alive > 0)
		{
			++Progress->Defeated;
			--Progress->Alive;
			M_Map.RailProgress(*Progress);
		}
	}
	M_Pressure.Release(Ticket);
	M_Claims.Remove(Ticket);
}

bool FCoopEnemyPolicy::Army(AActor* Unit, const bool bRegister) const
{
	const auto* Claim = M_Claims.Find(Unit);
	return Claim && CoopHandoff::Live(Unit) && (Claim->Issuer == ECoopIssuer::Army
		|| (bRegister && M_Handoff.Registering == Claim->Charge.Ticket));
}

bool FCoopEnemyPolicy::Promote(AActor* Unit) const
{
	RTS_COOP_COST(Patrol);
	const auto* Claim = M_Claims.Find(Unit);
	return Claim && Claim->bPurchased && Claim->Issuer == ECoopIssuer::Army;
}

bool FCoopEnemyPolicy::Local(const FVector Point) const
{
	// The home is a ground area: the volume's height must not turn a post on lower ground into "away".
	return M_Map.Bounds.IsInsideOrOnXY(Point);
}

uint8 FCoopEnemyPolicy::Sector(const FVector Point) const
{
	if (M_Pressure.Alive != CoopEnemy::Both)
	{
		return M_Pressure.Alive;
	}
	return FVector::DistSquared2D(Point,M_Map.HQ(1)) <= FVector::DistSquared2D(Point,M_Map.HQ(2)) ? 1 : 2;
}

bool FCoopEnemyPolicy::Order(AActor& Unit, const FVector Destination, const bool bAttack)
{
	if (not Army(&Unit) || bM_Frozen || not bM_Running)
	{
		return false;
	}
	if (not War())
	{
		return Quiet() && Local(Destination) && LocalPath(Unit,Destination);
	}
	if (Local(Destination) && not bAttack)
	{
		return true;
	}
	auto* Claim = M_Claims.Rows.Find(M_Claims.ByUnit.FindRef(&Unit));
	if (not Claim)
	{
		return false;
	}
	Claim->LastOrder = M_Now;
	if (M_Pressure.Contains(Claim->Charge.Ticket))
	{
		return true;
	}
	Claim->Charge.Owner = Sector(Destination);
	return not bM_ScriptsWaiting && M_Pressure.Admit(Claim->Charge);
}

uint64 FCoopEnemyPolicy::Strike(const FName Kind, const FVector Destination, UGlobalAbility* Ability)
{
	if (not War() || bM_ScriptsWaiting)
	{
		return 0;
	}
	const uint64 Ticket = ++M_Claims.Sequence;
	if (not M_Pressure.Admit({Ticket,M_Map.StrikeCV(Kind),Sector(Destination)}))
	{
		return 0;
	}
	TrackEffect(Ticket,Ability);
	return Ticket;
}

bool FCoopEnemyPolicy::BindPlaced(const FName Source, AActor* Unit, const FTrainingOption& Type,
                                  const ECoopIssuer Issuer)
{
	AActor* Group = UEnemyFallbackSubsystem::ResolveFallbackUnit(Unit);
	if (not bM_Running || bM_Frozen || Source.IsNone() || not IsValid(Group) || M_Claims.Find(Group)
		|| FRTSPlayers::GetOwningPlayerOfActor(Group) != CoopEnemy::Soviet
		|| (Issuer != ECoopIssuer::FixedPost && Issuer != ECoopIssuer::ScriptPatrol && Issuer != ECoopIssuer::Army))
	{
		return false;
	}
	FCoopClaim Claim;
	Claim.Source = Source;
	Claim.Type = Type;
	Claim.Charge.CV = M_Map.Value(Type);
	Claim.Issuer = Issuer;
	if (Claim.Charge.CV <= 0)
	{
		return false;
	}
	const uint64 Key = M_Claims.Allocate(Claim);
	if (not M_Claims.Bind(Key,Group))
	{
		Retire(Key);
		return false;
	}
	PreparePatrol(Group, false);
	if (not Quiet() && Issuer == ECoopIssuer::ScriptPatrol)
	{
		Quarantine(Key);
		Transfer(Key);
	}
	return true;
}

bool FCoopEnemyPolicy::BindExternal(const FName Id, AActor* Unit, const FTrainingOption& Type)
{
	const auto Job = M_Jobs.FindRef(Id);
	if (not Job || not IsValid(Unit) || M_Claims.Find(Unit) || UEnemyFallbackSubsystem::ResolveFallbackUnit(Unit) != Unit)
	{
		return false;
	}
	const auto* Match = Job->Reserved.FindByPredicate([this,Type](const uint64 Key)
	{
		const auto* Row = M_Claims.Rows.Find(Key);
		return Row && Row->Type.UnitType == Type.UnitType && Row->Type.SubtypeValue == Type.SubtypeValue;
	});
	if (not Match)
	{
		return false;
	}
	Delivered(Id,*Match,Unit);
	return M_Claims.Find(Unit) != nullptr;
}

bool FCoopEnemyPolicy::MayDefendRelay(AActor* Unit) const
{
	const auto* Claim = M_Claims.Find(Unit);
	return bM_Running && not bM_Frozen && Claim && CoopHandoff::Live(Unit) && not Claim->bAircraft
		&& Claim->Issuer != ECoopIssuer::FixedPost && Claim->Issuer != ECoopIssuer::Transferring;
}

void FCoopEnemyPolicy::ReleaseDefenders(const TArray<AActor*>& Units)
{
	auto* Direct = GetIsValidController() ? M_Controller->GetEnemyDirectControlComponent() : nullptr;
	for (AActor* Unit : Units)
	{
		const uint64 Ticket = M_Claims.ByUnit.FindRef(Unit);
		auto* Claim = M_Claims.Rows.Find(Ticket);
		if (not Claim || not CoopHandoff::Live(Unit))
		{
			continue;
		}
		if (Claim->Issuer == ECoopIssuer::Army && IsValid(Direct))
		{
			Direct->RegisterDirectControlUnit(Unit);
			continue;
		}
		if (Claim->Issuer == ECoopIssuer::ScriptPatrol && Quiet())
		{
			Dispatch({Ticket}, 0);
			continue;
		}
		// The next review sees another target than the HQ and plans the route from here.
		Claim->Target = FVector::ZeroVector;
		M_Standstill.Remove(Ticket);
	}
}

int32 FCoopEnemyPolicy::Living(const FName Id) const
{
	int32 Count = 0;
	for (const auto& Entry : M_Claims.Rows)
	{
		Count += Entry.Value.Source == Id && CoopHandoff::Live(Entry.Value.Actor.Get());
	}
	return Count;
}
