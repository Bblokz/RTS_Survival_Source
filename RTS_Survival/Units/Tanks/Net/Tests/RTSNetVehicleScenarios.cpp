#include "RTS_Survival/Units/Tanks/Net/Tests/RTSNetVehicleScenarios.h"

#if WITH_DEV_AUTOMATION_TESTS && RTS_WITH_MAP_TESTS
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Environment/DestructableEnvActor/GarrisonableBuilding/GarrisonableBuilding.h"
#include "RTS_Survival/CaptureMechanic/CaptureActor/CaptureActor.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"

#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace RTSNetVehicleScenarios
{
	void DriveState(ATrackedTankMaster& Tank)
	{
		auto* const Health = Tank.GetHealthComponent();
		auto* const Armor = Tank.FindComponentByClass<UArmorCalculation>();
		auto* const Experience = Tank.FindComponentByClass<URTSExperienceComp>();
		if (not IsValid(Health) || not Armor || not Experience)
		{
			UE_LOG(LogTemp, Error, TEXT("ev_states fixture needs health, armor and experience"));
			return;
		}
		constexpr float RemainingShare = 0.30f;
		constexpr int32 Promotion = 1;
		Experience->GrantLevelsUpTo(Experience->GetCurrentLevel() + Promotion);
		Health->SetCurrentHealth(Health->GetMaxHealth() * RemainingShare);
		Armor->DamageModuleOfType(EVehicleModuleTypes::Engine, Health->GetMaxHealth());
		Tank.DigIn(true);
	}

	void DriveTank(ATrackedTankMaster& Tank, const int32 Index)
	{
		constexpr int32 CookOff = 0;
		constexpr int32 EngineFire = 1;
		constexpr int32 Plain = 2;
		switch (Index)
		{
		case CookOff:
			Tank.Debug_DieDuringAmmoCookOff();
			break;
		case EngineFire:
			Tank.Debug_DieDuringEngineFire();
			break;
		case Plain:
			Tank.TriggerDestroyActor(ERTSDeathType::Kinetic);
			break;
		default:
			DriveState(Tank);
			break;
		}
	}

	// Select real actors whose addresses are already known to the joined connection.
	struct FFixtures
	{
		TArray<FVector> Locations;

		template<class TActor>
		TActor* Select(UWorld& World, const TCHAR* Label, TFunctionRef<bool(TActor&)> Eligible)
		{
			for (TActorIterator<TActor> It(&World); It; ++It)
			{
				if (It->IsUnitAlive() && Eligible(**It) && Reserve(**It, Label))
				{
					return *It;
				}
			}
			UE_LOG(LogTemp, Error, TEXT("RTS_NET_SMOKE EV_MISSING name=%s"), Label);
			return nullptr;
		}

		bool Reserve(AActor& Actor, const TCHAR* Label)
		{
			const auto Address = FRTSNetEventNotes::AddressOf(Actor);
			if (not Address.Id)
			{
				return false;
			}
			const FVector Position = Actor.GetActorLocation();
			constexpr double SeparationCm = 3000.;
			for (const FVector& Existing : Locations)
			{
				if (FVector::DistSquared2D(Existing, Position) < FMath::Square(SeparationCm))
				{
					return false;
				}
			}
			Locations.Add(Position);
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE EV_FIXTURE name=%s key=%llu"), Label, Address.Key());
			return true;
		}
	};

	template<class TActor>
	bool Available(TActor&)
	{
		return true;
	}

	template<class TActor>
	void Kill(TActor* Actor)
	{
		if (IsValid(Actor) && Actor->IsUnitAlive())
		{
			Actor->TriggerDestroyActor(ERTSDeathType::Kinetic);
		}
	}

	void DriveDeaths(UWorld& World, FFixtures& Fixtures)
	{
		const TCHAR* Names[] = {TEXT("cookoff"), TEXT("engine"), TEXT("plain"), TEXT("damage")};
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Names); ++Index)
		{
			auto* const Tank = Fixtures.Select<ATrackedTankMaster>(World, Names[Index], [](ATrackedTankMaster& Unit)
			{
				return Unit.GetIsReplicated() && not Unit.IsA<ANomadicVehicle>();
			});
			if (Tank)
			{
				DriveTank(*Tank, Index);
			}
		}
		Kill(Fixtures.Select<AAircraftMaster>(World, TEXT("aircraft"), [](AAircraftMaster& Plane)
		{
			return Plane.GetIsReplicated() && Plane.GetIsAircraftAirborne();
		}));
		Kill(Fixtures.Select<ABuildingExpansion>(World, TEXT("expansion"), Available<ABuildingExpansion>));
		Kill(Fixtures.Select<AFieldMine>(World, TEXT("mine"), Available<AFieldMine>));
		Kill(Fixtures.Select<ASquadUnit>(World, TEXT("infantry"), [](ASquadUnit& Soldier)
		{
			return not Soldier.GetAttachParentActor();
		}));
	}

	ASquadController* NearestSquad(UWorld& World, const AActor& Target, const ASquadController* Excluded)
	{
		double BestDistance = MAX_dbl;
		ASquadController* Best = nullptr;
		for (TActorIterator<ASquadController> It(&World); It; ++It)
		{
			if (*It == Excluded || It->IsA<ATeamWeaponController>() || not It->GetSquadUnitsCount() || not It->IsUnitAlive())
			{
				continue;
			}
			const double Distance = FVector::DistSquared2D(It->GetActorLocation(), Target.GetActorLocation());
			if (Distance < BestDistance && FRTSNetEventNotes::AddressOf(**It).Id)
			{
				BestDistance = Distance;
				Best = *It;
			}
		}
		return Best;
	}

	void DriveOrders(UWorld& World, FFixtures& Fixtures)
	{
		auto* const Flag = Fixtures.Select<ACaptureActor>(World, TEXT("capture"), Available<ACaptureActor>);
		auto* const Building = Fixtures.Select<AGarrisonableBuilding>(World, TEXT("building"), Available<AGarrisonableBuilding>);
		auto* const Capturers = Flag ? NearestSquad(World, *Flag, nullptr) : nullptr;
		auto* const Riders = Building ? NearestSquad(World, *Building, Capturers) : nullptr;
		if (Capturers)
		{
			Capturers->CaptureActor(Flag, true);
		}
		if (IsValid(Riders) && IsValid(Building))
		{
			const auto Key = FRTSNetEventNotes::AddressOf(*Riders).Key();
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE EV_FIXTURE name=garrison key=%llu"), Key);
			Riders->EnterCargo(Building, true);
		}
		auto* const Team = Fixtures.Select<ATeamWeaponController>(World, TEXT("team"), Available<ATeamWeaponController>);
		if (Team)
		{
			constexpr double TravelCm = 1200.;
			const FVector Goal = Team->GetActorLocation() + Team->GetActorForwardVector() * TravelCm;
			Team->MoveToLocation(Goal, true, Team->GetActorRotation());
			Team->AttackGround(Goal + Team->GetActorForwardVector() * TravelCm, false);
		}
		auto* const Truck = Fixtures.Select<ANomadicVehicle>(World, TEXT("truck"), [](ANomadicVehicle& Candidate)
		{
			return Candidate.GetIsInTruckMode();
		});
		if (Truck)
		{
			Truck->CreateBuildingAtLocation(Truck->GetActorLocation(), Truck->GetActorRotation(), true);
		}
	}

	void TickHost(UWorld& World, const double NowSeconds)
	{
		static const bool bRequested = FParse::Param(FCommandLine::Get(), TEXT("NetSmokeDriveEvDeathsStates"));
		if (not bRequested || FRTSNetRole::GetIsConnectedClient(&World) || not FRTSNetHostEvents::Find(&World))
		{
			return;
		}
		static TWeakObjectPtr<UWorld> SmokeWorld;
		static double StartSeconds = 0.;
		static bool bRan = false;
		if (SmokeWorld.Get() != &World)
		{
			SmokeWorld = &World;
			StartSeconds = NowSeconds;
			bRan = false;
		}
		constexpr double WarmupSeconds = 12.;
		if (bRan || NowSeconds - StartSeconds < WarmupSeconds)
		{
			return;
		}
		bRan = true;
		FFixtures Fixtures;
		DriveDeaths(World, Fixtures);
		DriveOrders(World, Fixtures);
	}
}
#endif
