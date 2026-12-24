#include "CoopBerlinEffects.h"

#include "../../Contracts/CoopMatchContext.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

bool FCoopForecourt::Contains(const FVector& Location) const
{
	if (Extent.IsZero())
	{
		constexpr double Radius = 2000.;
		return FVector::DistSquared2D(Location, Transform.GetLocation()) <= FMath::Square(Radius);
	}
	const FVector Local = Transform.InverseTransformPosition(Location).GetAbs();
	return Local.X <= Extent.X && Local.Y <= Extent.Y && Local.Z <= Extent.Z;
}

void FCoopEffectState::PrepareForge(FBerlinMissionFrame& Frame, const ECoopStageState State)
{
	auto& Sight = Frame.Near[uint32(EBerlinStage::ForgeStation)];
	if (Frame.ForgeLost && not Sight)
	{
		// A loss has no spotter. Use the same tie-break as simultaneous team sight.
		Sight = FRTSMatchSlots::Host | FRTSMatchSlots::Guest;
	}
	Frame.bEngaged = Frame.bEngaged && State == ECoopStageState::Active;
}

uint8 FCoopEffectState::RailOwner(const int32 CommandOwner)
{
	// Destruction has no scavenger. The host records team progress only, with no economic grant.
	return CommandOwner > 0 && CommandOwner <= int32(CoopBerlin::Seats) ? uint8(CommandOwner) : FRTSMatchSlots::Host;
}

bool FCoopEffectState::Due(const uint32 Now)
{
	if (Now < M_NextSample)
	{
		return false;
	}
	constexpr uint64 IntervalMs = 250;
	M_NextSample = Now + IntervalMs;
	return true;
}

bool FCoopBerlinEffects::Bind(FCoopMatchContext& Context, const ACoopBerlinBindings& Root)
{
	auto* Manager = Context.Manager.Get();
	const auto* Forecourt = Root.Source(TEXT("Coop.Forecourt")).Get();
	const auto* Forge = Root.Source(TEXT("ForgeStation")).Get();
	const auto* Hospital = Root.Source(TEXT("BerlinFieldHospital")).Get();
	if (not Manager || not Manager->HasAuthority() || not Context.Enemy || not Forecourt || not Forge || not Hospital)
	{
		return false;
	}
	M_ForgeCentre = Forge->GetActorLocation();
	M_Hospital = Hospital->GetActorTransform();
	M_Forecourt.Transform = Forecourt->GetActorTransform();
	if (const auto* Box = Forecourt->FindComponentByClass<UBoxComponent>())
	{
		M_Forecourt.Transform = Box->GetComponentTransform();
		M_Forecourt.Extent = Box->GetUnscaledBoxExtent();
	}
	// The alarm rechecks runners, including those already inside when the watch starts.
	Context.Enemy->M_Map.AtForecourt = [Area = M_Forecourt](AActor& Unit)
	{
		// The fallback service resolves a soldier to its controller, whose pivot can be far from the squad.
		const auto* Squad = Cast<ASquadController>(&Unit);
		if (not Squad)
		{
			return Area.Contains(Unit.GetActorLocation());
		}
		return Squad->GetSquadUnitsForNetRoster().ContainsByPredicate([&Area](ASquadUnit* Soldier)
		{
			return IsValid(Soldier) && Soldier->IsUnitAlive() && Area.Contains(Soldier->GetActorLocation());
		});
	};
	for (const auto& Pair : Context.Targets)
	{
		auto* Target = Pair.Key.Get();
		if (not Target || not BindTarget(*Manager, *Target, Pair.Value))
		{
			Close();
			return false;
		}
	}
	CacheRoutes(Context, Root);
	return true;
}

bool FCoopBerlinEffects::BindTarget(ACoopMissionManager& Manager, AActor& Actor, const uint64 Identity)
{
	const TWeakObjectPtr<ACoopMissionManager> Host(&Manager);
	if (auto* Site = Cast<AScavengeableObject>(&Actor))
	{
		const TWeakObjectPtr<AScavengeableObject> Target(Site);
		M_Delegates.Add(Site, Site->OnScavengedOrDestroyed.AddWeakLambda(&Manager, [Host, Target, Identity]()
		{
			if (not Host.Get() || not Host->M_Effects)
			{
				return;
			}
			const auto* Salvaged = Target.Get();
			const int32 Owner = Salvaged ? FRTSPlayers::CommandOwner(Salvaged->GetScavengingPlayer()) : 0;
			Host->M_Effects->M_RailEvents.Add(Identity, FCoopEffectState::RailOwner(Owner));
		}));
		return true;
	}
	auto* Building = Cast<AHPActorObjectsMaster>(&Actor);
	if (not Building)
	{
		return false;
	}
	M_Delegates.Add(Building, Building->OnUnitDies.AddWeakLambda(&Manager, [Host, Identity]()
	{
		if (not Host.Get() || not Host->M_Effects)
		{
			return;
		}
		Host->M_Effects->M_DestroyedTargets.Add(Identity);
	}));
	return true;
}

void FCoopBerlinEffects::Close()
{
	for (const auto& Pair : M_Delegates)
	{
		if (auto* Site = Cast<AScavengeableObject>(Pair.Key.Get()))
		{
			Site->OnScavengedOrDestroyed.Remove(Pair.Value);
		}
		else if (auto* Building = Cast<AHPActorObjectsMaster>(Pair.Key.Get()))
		{
			Building->OnUnitDies.Remove(Pair.Value);
		}
	}
	M_Delegates.Reset();
	M_RailEvents.Reset();
	M_DestroyedTargets.Reset();
	M_Rallies.Reset();
	M_AttackMarkers.Reset();
}

void FCoopBerlinEffects::ObserveUnit(ACoopMissionManager& Manager, AActor* Unit, const uint8 Owner, const bool bInfantry)
{
	if (not IsValid(Unit) || not Unit->IsUnitAlive())
	{
		return;
	}
	const FVector Position = Unit->GetActorLocation();
	Manager.ObserveUnit({Unit->GetUniqueID(), Owner, bInfantry, true, FVector2D(Position)}, M_Occupancy);
	if (Owner == CoopEnemy::Soviet && M_Forecourt.Contains(Position))
	{
		M_Entrants.Add(Unit);
	}
}

void FCoopBerlinEffects::ObserveRoster(ACoopMissionManager& Manager, const uint8 Owner)
{
	auto* Units = FRTS_Statics::GetGameUnitManager(&Manager);
	if (not IsValid(Units))
	{
		return;
	}
	const auto Infantry = Units->GetSquadUnitsOfPlayerView(Owner);
	const auto Tanks = Units->GetTanksOfPlayerView(Owner);
	for (auto* Soldier : Infantry)
	{
		ObserveUnit(Manager, Soldier, Owner, true);
	}
	for (auto* Tank : Tanks)
	{
		ObserveUnit(Manager, Tank, Owner, false);
	}
}

bool FCoopBerlinEffects::CrewEngaged(const FCoopMatchContext& Context)
{
	if (bM_Engaged)
	{
		return true;
	}
	static const FName Station(TEXT("ForgeStation"));
	int32 Defenders = 0;
	for (const auto& Pair : Context.Enemy->M_Claims.Rows)
	{
		const auto& Claim = Pair.Value;
		auto* Unit = Claim.Actor.Get();
		if (Claim.Source != Station || not Unit || not Unit->IsUnitAlive())
		{
			continue;
		}
		++Defenders;
		const auto* Commands = Cast<ICommands>(Unit);
		bM_Engaged |= Commands && Commands->GetIsUnitInCombat();
	}
	bM_Engaged |= Defenders < M_PreviousDefenders;
	M_PreviousDefenders = Defenders;
	return bM_Engaged;
}

static TArray<TWeakObjectPtr<AActor>> CoopPatrolUnits(const FCoopUnitClaims& Claims, const FName Source)
{
	TArray<TWeakObjectPtr<AActor>> Units;
	for (const auto& Pair : Claims.Rows)
	{
		const auto& Claim = Pair.Value;
		if (Claim.Source == Source && Claim.bBound && Claim.Issuer == ECoopIssuer::ScriptPatrol)
		{
			Units.Add(Claim.Actor);
		}
	}
	return Units;
}

void FCoopBerlinEffects::SamplePatrolMarkers(FCoopMatchContext& Context)
{
	static const FName AirSource(TEXT("AirPatrol_South"));
	for (uint32 Index = 0; Index < FCoopPatrolMarker::Count; ++Index)
	{
		const FName Source = Index == FCoopPatrolMarker::AirIndex ? AirSource : Context.Patrol[Index];
		auto Units = CoopPatrolUnits(Context.Enemy->M_Claims, Source);
		auto& Marker = M_PatrolMarkers[Index];
		const bool bHadMarker = Marker.bPresent;
		Marker.Sample(Units);
		if (Marker.bPresent && not bHadMarker)
		{
			const auto Job = Context.Enemy->M_Jobs.FindRef(Source);
			Marker.FaceRoute(Job ? &Job->Spec.Movement : nullptr);
		}
		if (bHadMarker || Marker.bPresent)
		{
			Context.Next.Presentation.Add(Marker.Row(Index));
		}
	}
}

void FCoopBerlinEffects::SampleAttackMarkers(FCoopMatchContext& Context)
{
	auto& Enemy = *Context.Enemy;
	for (const auto& Departure : Enemy.M_Departures)
	{
		M_AttackMarkers.Add(Departure);
	}
	Enemy.M_Departures.Reset();
	M_AttackMarkers.Sample([&Enemy](FCoopAttackGroup& Group)
	{
		TArray<TWeakObjectPtr<AActor>> Units;
		for (const uint64 Ticket : Group.Tickets)
		{
			if (const auto* Claim = Enemy.M_Claims.Rows.Find(Ticket))
			{
				Units.Add(Claim->Actor);
			}
		}
		const bool bNew = not Group.Track.bPresent;
		Group.Track.Sample(Units);
		if (bNew && Group.Track.bPresent)
		{
			const auto Route = Enemy.M_Map.Route(Group.Source, Group.Track.Location, Group.Seat);
			Group.Track.Face(Route.IsEmpty() ? Enemy.M_Map.HQ(Group.Seat) : Route[0]);
		}
		return Group.Track.bPresent;
	}, Context.Next.Presentation);
}

void FCoopBerlinEffects::SampleRunnerMarker(FCoopMatchContext& Context)
{
	const bool bHadMarker = M_RunnerMarker.bPresent;
	auto Units = Context.Fleeing;
	M_RunnerMarker.Sample(Units);
	if (M_RunnerMarker.bPresent && not bHadMarker)
	{
		M_RunnerMarker.Face(M_Forecourt.Transform.GetLocation());
	}
	if (bHadMarker || M_RunnerMarker.bPresent)
	{
		Context.Next.Presentation.Add(FCoopAttackMarkers::Row(FCoopAttackMarkers::RunnerId, ECoopGroupIcon::Runners,
			EBerlinStage::StopRunners, M_RunnerMarker));
	}
}

void FCoopBerlinEffects::Observe(FCoopMatchContext& Context)
{
	auto* Manager = Context.Manager.Get();
	if (not Manager || not Context.Enemy)
	{
		return;
	}
	SamplePatrolMarkers(Context);
	SampleAttackMarkers(Context);
	SampleRunnerMarker(Context);
	M_Occupancy = FBerlinMissionFrame();
	M_Entrants.Reset();
	for (const FName Source : Context.Patrol)
	{
		M_Occupancy.PatrolsAlive += Context.Enemy->Living(Source);
	}
	for (uint8 Owner = 1; Owner <= CoopEnemy::Soviet; ++Owner)
	{
		ObserveRoster(*Manager, Owner);
	}
	// Alarm callbacks can change the roster. Wait until all views are out of scope.
	for (const auto& Entrant : M_Entrants)
	{
		Manager->ForecourtEntered(Entrant.Get());
	}
	const auto* Grid = URTSHostVisibilitySubsystem::GetIfReadByGameplay(Manager);
	uint8 Sight = 0;
	if (Grid)
	{
		Grid->TryGetMaskAtLocation(M_ForgeCentre, Sight);
	}
	Manager->ForgeObserved(FRTSPlayers::IsPlayerInMask(FRTSMatchSlots::Host, Sight),
		FRTSPlayers::IsPlayerInMask(FRTSMatchSlots::Guest, Sight),
		Manager->Host().State(EBerlinStage::ForgeStation) == ECoopStageState::Active && CrewEngaged(Context));
	if (auto* World = Manager->GetWorld(); World && World->GetNetMode() == NM_ListenServer && Manager->HasAuthority())
	{
		SubmitRewards(*World);
	}
	Rally();
}

void FCoopBerlinEffects::Sample(FCoopMatchContext& Context)
{
	if (M_State.Due(Context.Now))
	{
		Observe(Context);
	}
	for (const uint64 Identity : M_DestroyedTargets)
	{
		Context.Missions.Facts.Destroyed(Identity);
	}
	M_DestroyedTargets.Reset();
	for (const auto& Event : M_RailEvents)
	{
		Context.Missions.Facts.Salvaged(Event.Key, Event.Value);
	}
	M_RailEvents.Reset();
	auto& Frame = Context.Next;
	for (uint32 Index = 1; Index <= FBerlinRules::StageCount; ++Index)
	{
		Frame.Near[Index] |= M_Occupancy.Near[Index];
	}
	Frame.PatrolsAlive = M_Occupancy.PatrolsAlive;
	Frame.Infantry |= M_Occupancy.Infantry;
	Frame.bEnemyInfantry |= M_Occupancy.bEnemyInfantry;
	if (bM_Reveal)
	{
		// Runner markers grow from ID 1. Never overwrite an addressed runner with a public point.
		const uint32 RunnerCount = uint32(Context.Runners.Num());
		M_RouteMarkers.RemoveAll([RunnerCount](const FCoopRow& Row)
		{
			return Row.Id <= RunnerCount || not Row.Valid();
		});
		Frame.Presentation.Append(MoveTemp(M_RouteMarkers));
		bM_Reveal = false;
	}
}
