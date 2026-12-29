// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishRailBayPatients.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBay.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBays.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBaysComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkirmishRailBays, Log, All);

namespace SkirmishRailBayPatientsPrivate
{
	// Unreviewed. Centimetres from the HQ, and the share of its health below which a unit goes.
	constexpr double Reach = 8000.0;
	constexpr float WorstShare = 0.6f;

	float GetHealthShare(ATankMaster& Tank)
	{
		const UHealthComponent* Health = Tank.FindComponentByClass<UHealthComponent>();
		return IsValid(Health) ? Health->GetHealthPercentage() : 1.f;
	}

	/** @return The mean of its living soldiers. */
	float GetHealthShare(ASquadController& Squad)
	{
		float Sum = 0.f;
		int32 Count = 0;
		for (const ASquadUnit* Soldier : Squad.GetSquadUnitsChecked())
		{
			const UHealthComponent* Health = Soldier->FindComponentByClass<UHealthComponent>();
			if (IsValid(Health))
			{
				Sum += Health->GetHealthPercentage();
				++Count;
			}
		}
		return Count > 0 ? Sum / Count : 1.f;
	}

	bool GetMayLeave(const ATankMaster& Tank)
	{
		return true;
	}

	/** Guns stay where they were put, and so do squads that hold a post of the defence. */
	bool GetMayLeave(ASquadController& Squad)
	{
		return not Squad.GetSquadAlreadyHasTeamWeapon() && not Squad.GetIsAutomaticCoverBlocked();
	}

	template <typename TUnit>
	TUnit* FindWorst(UWorld& World, const int32 Player, const FVector& Middle, const IShieldRailHQBay& Bay)
	{
		TUnit* Worst = nullptr;
		float WorstHealth = WorstShare;
		for (TActorIterator<TUnit> Unit(&World); Unit; ++Unit)
		{
			const bool bIsNear = FVector::Dist2D(Unit->GetOwnerLocation(), Middle) < Reach;
			if (not bIsNear || not RTSFunctionLibrary::RTSIsValid(*Unit) ||
				FRTSPlayers::GetOwningPlayerOfActor(*Unit) != Player)
			{
				continue;
			}
			const float Health = GetHealthShare(**Unit);
			const bool bIsFree = Unit->GetIsUnitIdle() && not Unit->GetIsUnitInCombat() && GetMayLeave(**Unit);
			if (Health < WorstHealth && bIsFree && Bay.GetCanServe(**Unit))
			{
				Worst = *Unit;
				WorstHealth = Health;
			}
		}
		return Worst;
	}
}

void SkirmishRailBayPatients::SendIn(const AShieldRailBase& Base, const UShieldRailHQBaysComponent& Bays)
{
	using namespace SkirmishRailBayPatientsPrivate;
	for (const FShieldRailHQBayPlace& Place : ShieldRailHQBays::GetPlaces())
	{
		const ABuildingExpansion* Building = Bays.FindBay(Place.Type);
		IShieldRailHQBay* Bay = IsValid(Building) && Building->GetIsStanding() ? ShieldRailHQBays::FindWorks(*Building) : nullptr;
		if (Bay == nullptr || Bay->GetIsWorking())
		{
			continue;
		}
		UWorld& World = *Base.GetWorld();
		const FVector Middle = Building->GetActorLocation();
		const int32 Player = Base.GetOwningPlayer();
		AActor* Unit = Place.bTakesVehicles
			               ? static_cast<AActor*>(FindWorst<ATankMaster>(World, Player, Middle, *Bay))
			               : static_cast<AActor*>(FindWorst<ASquadController>(World, Player, Middle, *Bay));
		if (Unit != nullptr && Bay->OrderInto(*Unit))
		{
			UE_LOG(LogSkirmishRailBays, Log, TEXT("SKIRMISH_RAIL_PATIENT player=%d type=%d unit=%s"), Player,
			       static_cast<int32>(Place.Type), *Unit->GetName());
		}
	}
}
