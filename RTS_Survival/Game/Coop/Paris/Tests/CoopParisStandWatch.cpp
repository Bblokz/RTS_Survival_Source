// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisStandWatch.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#if RTS_WITH_MAP_TESTS

#include "EngineUtils.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisStand, Log, All);

void FCoopParisStandWatch::Step(const UWorld& World, const double Seconds)
{
	constexpr double LookSeconds = 1.0;
	if (Seconds < M_NextLook)
	{
		return;
	}
	M_NextLook = Seconds + LookSeconds;
	ForgetTheDead(Seconds);
	for (TActorIterator<ASquadController> It(&World); It; ++It)
	{
		Look(**It, Seconds);
	}
	for (TActorIterator<ATankMaster> It(&World); It; ++It)
	{
		if (not It->IsA<ANomadicVehicle>())
		{
			Look(**It, Seconds);
			LookAtSoviet(**It, It->GetActiveCommandID(), Seconds);
		}
	}
	for (TActorIterator<ASquadUnit> It(&World); It; ++It)
	{
		LookAtSoviet(**It, It->GetActiveCommand(), Seconds);
	}
}

void FCoopParisStandWatch::LookAtSoviet(AActor& Unit, const EAbilityID Command, const double Seconds)
{
	constexpr double StandsStillCm = 100.0;
	constexpr double LongSeconds = 45.0;
	if (FRTSPlayers::GetOwningPlayerOfActor(&Unit) != FRTSMatchSlots::Soviet || not RTSFunctionLibrary::RTSIsValid(&Unit))
	{
		return;
	}
	const FVector Place = Unit.GetActorLocation();
	FStand& Stand = M_SovietStands.FindOrAdd(&Unit);
	if (Command == EAbilityID::IdIdle || Stand.Since <= 0.0 || FVector::Dist2D(Place, Stand.Place) > StandsStillCm)
	{
		Stand = {Unit.GetName(), Place, nullptr, 0.f, Seconds, false};
		return;
	}
	if (Stand.bIsLogged || Seconds - Stand.Since < LongSeconds)
	{
		return;
	}
	Stand.bIsLogged = true;
	const ASquadUnit* const Soldier = Cast<ASquadUnit>(&Unit);
	const AActor* const Squad = IsValid(Soldier) ? Soldier->GetSquadControllerChecked().Get() : nullptr;
	UE_LOG(LogCoopParisStand, Display, TEXT("RTS_PARIS_SOVIET_STILL t=%.0f %s of %s still=%.0f at=(%.0f,%.0f,%.0f) command=%s"), Seconds,
	       *Stand.Name, *GetNameSafe(Squad), Seconds - Stand.Since, Place.X, Place.Y, Place.Z,
	       *StaticEnum<EAbilityID>()->GetNameStringByValue(static_cast<int64>(Command)));
}

void FCoopParisStandWatch::Look(AActor& Unit, const double Seconds)
{
	constexpr double StandsStillCm = 300.0;
	constexpr double LongSeconds = 45.0;
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(&Unit);
	ICommands* const Commands = Cast<ICommands>(&Unit);
	if (Commands == nullptr || not RTSFunctionLibrary::RTSIsValid(&Unit) || (Player != FRTSMatchSlots::Host && Player != FRTSMatchSlots::Guest))
	{
		return;
	}
	const EAbilityID Command = Commands->GetActiveCommandID();
	AActor* const Target = Commands->GetActiveCommandTargetActor();
	const UHealthComponent* const Health = IsValid(Target) ? Target->FindComponentByClass<UHealthComponent>() : nullptr;
	const float TargetHealth = IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
	const FVector Place = SkirmishUnitOrders::GetUnitLocation(Unit);
	FStand& Stand = M_Stands.FindOrAdd(&Unit);
	const bool bIsSupposedToAct = Command == EAbilityID::IdMove || Command == EAbilityID::IdAttack;
	const bool bIsSameStand = bIsSupposedToAct && Stand.Since > 0.0 && Stand.Target.Get() == Target && TargetHealth >= Stand.TargetHealth
		&& FVector::Dist2D(Place, Stand.Place) < StandsStillCm;
	if (not bIsSameStand)
	{
		Stand = {Unit.GetName(), Place, Target, TargetHealth, Seconds, false};
		return;
	}
	if (Stand.bIsLogged || Seconds - Stand.Since < LongSeconds)
	{
		return;
	}
	Stand.bIsLogged = true;
	++M_Count;
	UE_LOG(LogCoopParisStand, Display, TEXT("RTS_PARIS_STILL t=%.0f %s player=%d still=%.0f at=(%.0f,%.0f,%.0f) command=%d target=%s target_health=%.0f"),
	       Seconds, *Stand.Name, Player, Seconds - Stand.Since, Place.X, Place.Y, Place.Z, static_cast<int32>(Command), *GetNameSafe(Target),
	       TargetHealth);
}

void FCoopParisStandWatch::ForgetTheDead(const double Seconds)
{
	for (auto It = M_Stands.CreateIterator(); It; ++It)
	{
		if (RTSFunctionLibrary::RTSIsValid(It.Key().Get()))
		{
			continue;
		}
		if (It.Value().bIsLogged)
		{
			UE_LOG(LogCoopParisStand, Display, TEXT("RTS_PARIS_STILL t=%.0f %s died after standing still for %.0f"), Seconds, *It.Value().Name,
			       Seconds - It.Value().Since);
		}
		It.RemoveCurrent();
	}
}

#endif
