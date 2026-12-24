// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Units/Aircraft/AirBase/AircraftOwnerComp/AircraftOwnerComp.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Aircraft/AircraftState/AircraftState.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace RTSCrashSuite::AirAbility::Aircraft
{
	const TCHAR* const BayAircraftClass = TEXT(
		"/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/BF109/Ger_Aircraft_BF109.Ger_Aircraft_BF109_C");
	const TCHAR* const AirborneAircraftClass = TEXT(
		"/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/BF109/Ger_Aircraft_BF110Airborne.Ger_Aircraft_BF110Airborne_C");
	const TCHAR* const AirbaseClass = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerT2/AircraftBuilding/"
		"Ger_Airbase_Truck.Ger_Airbase_Truck_C");
	const TCHAR* const TargetTankClass = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/"
		"Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const AntiAirClass = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIII/"
		"Ger_Vehicle_PanzerIII_AA.Ger_Vehicle_PanzerIII_AA_C");

	constexpr int32 Human = 1;
	constexpr int32 Enemy = 2;
	constexpr float ForceUnpackAfterSeconds = 5.f;
	constexpr float UnpackTimeoutSeconds = 30.f;
	constexpr float ParkSettleSeconds = 2.f;
	constexpr float LiftTimeoutSeconds = 60.f;
	constexpr float FlightTimeoutSeconds = 90.f;
	constexpr float SecondBaseOffset = 3500.f;
	constexpr float MoveOutDistance = 3000.f;
	constexpr float FlightHeight = 2500.f;
	constexpr float TargetDistance = 5000.f;
	constexpr float SecondTargetSpacing = 700.f;

	struct FAirState
	{
		TWeakObjectPtr<ANomadicVehicle> Base;
		TWeakObjectPtr<ANomadicVehicle> OtherBase;
		TWeakObjectPtr<AAircraftMaster> Aircraft;
		TWeakObjectPtr<AActor> Target;
		TWeakObjectPtr<AActor> SecondTarget;
		float UnpackStartSeconds = 0.f;
	};

	using FAirStateRef = TSharedRef<FAirState>;

	TArray<AActor*> One(AActor* Actor)
	{
		TArray<AActor*> Found;
		if (IsValid(Actor))
		{
			Found.Add(Actor);
		}
		return Found;
	}

	bool GetIsFlying(const FAirState& State)
	{
		return State.Aircraft.IsValid() && State.Aircraft->IsUnitAlive();
	}

	/** True when there is nothing left to wait for, or the aircraft is in the asked state. */
	bool GetIsDoneOrInState(const FAirState& State, const EAircraftLandingState Wanted)
	{
		return not GetIsFlying(State) || State.Aircraft->GetLandedState() == Wanted;
	}

	UAircraftOwnerComp* GetBays(const TWeakObjectPtr<ANomadicVehicle>& Base)
	{
		return Base.IsValid() ? Base->GetAircraftOwnerComp() : nullptr;
	}

	ANomadicVehicle* SpawnUnpackingBase(FScenario& Scenario, const FVector& Offset)
	{
		ANomadicVehicle* Base = Scenario.SpawnUnitAs<ANomadicVehicle>(AirbaseClass, Human, Scenario.GetGround(Offset));
		if (not IsValid(Base))
		{
			return nullptr;
		}
		const ECommandQueueError Error = Base->CreateBuildingAtLocation(Base->GetActorLocation(),
		                                                                Base->GetActorRotation(), true);
		(void)Scenario.Check(Error == ECommandQueueError::NoError, TEXT("airbase_unpack_ordered"));
		return Base;
	}

	/** Headless runs never draw the truck, so its unpack montage is fast-forwarded. */
	bool TickUnpack(const TWeakObjectPtr<ANomadicVehicle>& WeakBase, const bool bForce)
	{
		ANomadicVehicle* Base = WeakBase.Get();
		if (not IsValid(Base))
		{
			return true;
		}
		if (bForce && Base->GetNomadicStatus() != ENomadStatus::Building)
		{
			(void)Base->ShippingTest_ForceFinishConversionToBuilding();
		}
		const UAircraftOwnerComp* Bays = Base->GetAircraftOwnerComp();
		return Base->GetNomadicStatus() == ENomadStatus::Building && IsValid(Bays) && Bays->IsAirbaseUnPackedAsBuilding();
	}

	void TrainIntoBase(FScenario& Scenario, const FAirStateRef& State)
	{
		UAircraftOwnerComp* Bays = GetBays(State->Base);
		if (not IsValid(Bays))
		{
			return;
		}
		const ANomadicVehicle* Base = State->Base.Get();
		AAircraftMaster* Aircraft = Scenario.SpawnUnitAs<AAircraftMaster>(BayAircraftClass, Human,
		                                                                  Base->GetActorLocation());
		if (not IsValid(Aircraft))
		{
			return;
		}
		State->Aircraft = Aircraft;
		(void)Scenario.Check(Bays->OnAircraftTrained(Aircraft, EAircraftSubtype::Aircraft_Bf109),
		                     TEXT("aircraft_parked_in_bay"));
	}

	void BuildParkedAircraft(FScenario& Scenario, const FAirStateRef& State)
	{
		Scenario.Do(TEXT("unpack airbase"), [&Scenario, State]
		{
			State->Base = SpawnUnpackingBase(Scenario, FVector::ZeroVector);
			State->UnpackStartSeconds = Scenario.GetWorld().GetTimeSeconds();
		});
		Scenario.WaitUntil(TEXT("airbase unpacked"), [&Scenario, State]
		{
			const float Waited = Scenario.GetWorld().GetTimeSeconds() - State->UnpackStartSeconds;
			return TickUnpack(State->Base, Waited >= ForceUnpackAfterSeconds);
		}, UnpackTimeoutSeconds);
		Scenario.Do(TEXT("train aircraft"), [&Scenario, State] { TrainIntoBase(Scenario, State); });
		Scenario.Wait(ParkSettleSeconds);
	}

	void OrderMoveOut(const FScenario& Scenario, const FAirStateRef& State)
	{
		if (not GetIsFlying(*State))
		{
			return;
		}
		(void)State->Aircraft->MoveToLocation(Scenario.GetGround(FVector(MoveOutDistance, 0.f, 0.f)), true,
		                                      FRotator::ZeroRotator);
	}

	void OrderReturn(const FAirStateRef& State)
	{
		if (GetIsFlying(*State))
		{
			(void)State->Aircraft->ReturnToBase(true);
		}
	}

	void OrderAttack(const FAirStateRef& State, const TWeakObjectPtr<AActor>& Target)
	{
		if (GetIsFlying(*State) && Target.IsValid())
		{
			(void)State->Aircraft->AttackActor(Target.Get(), true);
		}
	}

	void WaitAirborne(FScenario& Scenario, const FAirStateRef& State)
	{
		Scenario.WaitUntil(TEXT("airborne"), [State]
		{
			return GetIsDoneOrInState(*State, EAircraftLandingState::Airborne);
		}, LiftTimeoutSeconds);
	}
}

using namespace RTSCrashSuite;

// Base or aircraft die parked, while the bay door opens for the take-off and during the vertical lift.
RTS_CRASH_SCENARIO(FAirAbilityAirbaseTakeOff, "Air.Airbase.TakeOff", EGroup::Field, TEXT("parked_base"),
                   TEXT("door"), TEXT("door_base"), TEXT("lifting"), TEXT("lifting_base"))
{
	using namespace AirAbility::Aircraft;
	const FAirStateRef State = MakeShared<FAirState>();
	BuildParkedAircraft(Scenario, State);
	Scenario.KillPoint(TEXT("parked_base"), [State] { return One(State->Base.Get()); });
	Scenario.Do(TEXT("order move"), [&Scenario, State] { OrderMoveOut(Scenario, State); });
	Scenario.Wait(0.2f);
	Scenario.KillPoint(TEXT("door"), [State] { return One(State->Aircraft.Get()); });
	Scenario.KillPoint(TEXT("door_base"), [State] { return One(State->Base.Get()); });
	Scenario.WaitUntil(TEXT("lifting"), [State]
	{
		return not GetIsFlying(*State) || State->Aircraft->GetLandedState() == EAircraftLandingState::VerticalTakeOff
			|| State->Aircraft->GetLandedState() == EAircraftLandingState::Airborne;
	}, LiftTimeoutSeconds);
	Scenario.KillPoint(TEXT("lifting"), [State] { return One(State->Aircraft.Get()); });
	Scenario.KillPoint(TEXT("lifting_base"), [State] { return One(State->Base.Get()); });
	Scenario.Wait(3.f);
	// Whoever survived gets the next order: a freed bay takes a new aircraft, a homeless aircraft flies on.
	Scenario.Do(TEXT("use what is left"), [&Scenario, State]
	{
		if (not GetIsFlying(*State))
		{
			TrainIntoBase(Scenario, State);
		}
		OrderMoveOut(Scenario, State);
	});
	Scenario.Wait(3.f);
}

// Base or aircraft die on the way home, waiting over the closed bay and during the vertical landing.
// More than 20 simulated seconds per run: take-off, flight out and back.
RTS_CRASH_SCENARIO(FAirAbilityAirbaseReturn, "Air.Airbase.ReturnAndLand", EGroup::Field, TEXT("returning"),
                   TEXT("returning_base"), TEXT("landing"), TEXT("landing_base"), TEXT("landed_base"))
{
	using namespace AirAbility::Aircraft;
	const FAirStateRef State = MakeShared<FAirState>();
	BuildParkedAircraft(Scenario, State);
	Scenario.Do(TEXT("order move"), [&Scenario, State] { OrderMoveOut(Scenario, State); });
	WaitAirborne(Scenario, State);
	Scenario.Wait(3.f);
	Scenario.Do(TEXT("return"), [State] { OrderReturn(State); });
	Scenario.Wait(0.5f);
	Scenario.KillPoint(TEXT("returning"), [State] { return One(State->Aircraft.Get()); });
	Scenario.KillPoint(TEXT("returning_base"), [State] { return One(State->Base.Get()); });
	Scenario.WaitUntil(TEXT("vertical landing"), [State]
	{
		return GetIsDoneOrInState(*State, EAircraftLandingState::VerticalLanding) || not State->Base.IsValid();
	}, FlightTimeoutSeconds);
	Scenario.KillPoint(TEXT("landing"), [State] { return One(State->Aircraft.Get()); });
	Scenario.KillPoint(TEXT("landing_base"), [State] { return One(State->Base.Get()); });
	Scenario.WaitUntil(TEXT("landed"), [State]
	{
		return GetIsDoneOrInState(*State, EAircraftLandingState::Landed) || not State->Base.IsValid();
	}, LiftTimeoutSeconds);
	// The repair tick and the closing bay door run now.
	Scenario.Wait(2.f);
	Scenario.KillPoint(TEXT("landed_base"), [State] { return One(State->Base.Get()); });
	Scenario.Wait(1.f);
	Scenario.Do(TEXT("order again"), [&Scenario, State] { OrderMoveOut(Scenario, State); });
	Scenario.Wait(3.f);
}

// The airbase packs up with a parked aircraft, which has to leave on its own.
RTS_CRASH_SCENARIO(FAirAbilityAirbasePackUp, "Air.Airbase.PackUp", EGroup::Field, TEXT("packing_base"),
                   TEXT("packing_aircraft"), TEXT("lifted_base"))
{
	using namespace AirAbility::Aircraft;
	const FAirStateRef State = MakeShared<FAirState>();
	BuildParkedAircraft(Scenario, State);
	Scenario.Do(TEXT("pack up"), [&Scenario, State]
	{
		if (State->Base.IsValid())
		{
			const ECommandQueueError Error = State->Base->ConvertToVehicle(true);
			(void)Scenario.Check(Error == ECommandQueueError::NoError, TEXT("pack_up_ordered"));
		}
	});
	Scenario.Wait(0.5f);
	Scenario.KillPoint(TEXT("packing_base"), [State] { return One(State->Base.Get()); });
	Scenario.KillPoint(TEXT("packing_aircraft"), [State] { return One(State->Aircraft.Get()); });
	Scenario.Wait(3.f);
	Scenario.KillPoint(TEXT("lifted_base"), [State] { return One(State->Base.Get()); });
	Scenario.Wait(4.f);
	Scenario.Do(TEXT("order aircraft"), [State] { OrderReturn(State); });
	Scenario.Wait(2.f);
}

// An aircraft changes airbases; the old base, the new base and the aircraft die while the change is queued.
// About 30 simulated seconds per run.
RTS_CRASH_SCENARIO(FAirAbilityAirbaseTransfer, "Air.Airbase.ChangeOwner", EGroup::Field, TEXT("queued_old"),
                   TEXT("queued_new"), TEXT("flying_new"), TEXT("flying_aircraft"))
{
	using namespace AirAbility::Aircraft;
	const FAirStateRef State = MakeShared<FAirState>();
	Scenario.Do(TEXT("second airbase"), [&Scenario, State]
	{
		State->OtherBase = SpawnUnpackingBase(Scenario, FVector(0.f, SecondBaseOffset, 0.f));
	});
	BuildParkedAircraft(Scenario, State);
	Scenario.WaitUntil(TEXT("second unpacked"), [State] { return TickUnpack(State->OtherBase, true); },
	                   UnpackTimeoutSeconds);
	Scenario.Do(TEXT("change owner while parked"), [State]
	{
		UAircraftOwnerComp* NewOwner = GetBays(State->OtherBase);
		if (GetIsFlying(*State) && IsValid(NewOwner))
		{
			State->Aircraft->ChangeOwnerForAircraft(NewOwner);
		}
	});
	Scenario.Wait(0.1f);
	Scenario.KillPoint(TEXT("queued_old"), [State] { return One(State->Base.Get()); });
	Scenario.KillPoint(TEXT("queued_new"), [State] { return One(State->OtherBase.Get()); });
	WaitAirborne(Scenario, State);
	Scenario.Wait(1.f);
	Scenario.KillPoint(TEXT("flying_new"), [State] { return One(State->OtherBase.Get()); });
	Scenario.KillPoint(TEXT("flying_aircraft"), [State] { return One(State->Aircraft.Get()); });
	Scenario.Wait(8.f);
}

// An aircraft dives on a tank; the target dies under it, then the attacker itself in mid-dive.
RTS_CRASH_SCENARIO(FAirAbilityAttackDive, "Air.Attack.Dive", EGroup::Field, TEXT("approach_target"),
                   TEXT("dive_target"), TEXT("dive_self"))
{
	using namespace AirAbility::Aircraft;
	const FAirStateRef State = MakeShared<FAirState>();
	Scenario.Do(TEXT("spawn"), [&Scenario, State]
	{
		State->Aircraft = Scenario.SpawnUnitAs<AAircraftMaster>(
			AirborneAircraftClass, Human, Scenario.GetGround(FVector::ZeroVector) + FVector(0.f, 0.f, FlightHeight));
		State->Target = Scenario.SpawnUnit(TargetTankClass, Enemy,
		                                   Scenario.GetGround(FVector(TargetDistance, 0.f, 0.f)));
		State->SecondTarget = Scenario.SpawnUnit(
			TargetTankClass, Enemy, Scenario.GetGround(FVector(TargetDistance, SecondTargetSpacing, 0.f)));
	});
	Scenario.Wait(1.f);
	Scenario.Do(TEXT("attack"), [State] { OrderAttack(State, State->Target); });
	Scenario.Wait(0.5f);
	Scenario.KillPoint(TEXT("approach_target"), [State] { return One(State->Target.Get()); });
	Scenario.WaitUntil(TEXT("diving"), [State]
	{
		return not GetIsFlying(*State) || not State->Target.IsValid() || State->Aircraft->GetIsFlyingAttackDive();
	}, FlightTimeoutSeconds);
	Scenario.KillPoint(TEXT("dive_target"), [State] { return One(State->Target.Get()); });
	Scenario.KillPoint(TEXT("dive_self"), [State] { return One(State->Aircraft.Get()); });
	Scenario.Wait(2.f);
	Scenario.Do(TEXT("next target"), [State] { OrderAttack(State, State->SecondTarget); });
	Scenario.Wait(4.f);
}

// Anti-air guns track and hit a circling aircraft: aircraft or gun die with projectiles in the air.
RTS_CRASH_SCENARIO(FAirAbilityAntiAir, "Air.AntiAir.Shooting", EGroup::Field, TEXT("tracking_aircraft"),
                   TEXT("tracking_gun"), TEXT("late_aircraft"))
{
	using namespace AirAbility::Aircraft;
	const FAirStateRef State = MakeShared<FAirState>();
	Scenario.Do(TEXT("spawn"), [&Scenario, State]
	{
		State->Target = Scenario.SpawnUnit(AntiAirClass, Human, Scenario.GetGround(FVector::ZeroVector));
		State->Aircraft = Scenario.SpawnUnitAs<AAircraftMaster>(
			AirborneAircraftClass, Enemy,
			Scenario.GetGround(FVector(SecondTargetSpacing, 0.f, 0.f)) + FVector(0.f, 0.f, FlightHeight));
	});
	Scenario.Wait(2.5f);
	Scenario.KillPoint(TEXT("tracking_aircraft"), [State] { return One(State->Aircraft.Get()); });
	Scenario.KillPoint(TEXT("tracking_gun"), [State] { return One(State->Target.Get()); });
	Scenario.Wait(3.f);
	Scenario.KillPoint(TEXT("late_aircraft"), [State] { return One(State->Aircraft.Get()); });
	// The wreck falls and crashes.
	Scenario.Wait(4.f);
}

#endif // RTS_WITH_CRASH_SUITE
