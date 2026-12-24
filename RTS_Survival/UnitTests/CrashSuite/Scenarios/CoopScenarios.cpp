// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Coop/Enemy/Claims/CoopUnitClaims.h"
#include "RTS_Survival/Game/Coop/Missions/Journal/CoopMissionCut.h"
#include "RTS_Survival/Game/Coop/Missions/View/CoopMissionView.h"
#include "RTS_Survival/Game/Coop/Players/Supply/CoopSupplyCoordinator.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/SupplyPoints/SupplyPointSubsystem.h"
#include "RTS_Survival/SupplyPoints/SupplyTruckComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "UObject/StrongObjectPtr.h"

namespace RTSCrashSuite::Coop
{
	constexpr uint8 HostSeat = 1;
	constexpr uint8 GuestSeat = 2;
	constexpr uint8 NoSeat = 0;
	// In line with the bay (7 m beside the point, approach 14 m before it), so the truck drives straight in.
	constexpr float BaseDistance = 2600.f;
	constexpr float BaySideOffset = 700.f;
	constexpr float WreckClearRadius = 6000.f;
	constexpr float BayStepSeconds = 0.1f;
	// The coordinator takes its time from us: running it fast keeps the authored delays short.
	constexpr double BayClockScale = 4.0;
	constexpr double MillisecondsPerSecond = 1000.0;
	constexpr float SuppliesReadySeconds = 10.f;
	constexpr float LoadingSeconds = 6.f;
	constexpr float BetweenTrucksSeconds = 2.f;
	constexpr float DispatchTimeoutSeconds = 12.f;
	// The drive in, and the way home before the next truck, took from 10 to over 25 seconds.
	constexpr float LoadingTimeoutSeconds = 60.f;
	constexpr float LeavingTimeoutSeconds = 10.f;
	constexpr float SettleSeconds = 3.f;

	/** The bay under test; shared with the timer that steps it, which outlives single steps. */
	struct FBayState
	{
		TWeakObjectPtr<ASupplyPoint> Point;
		TWeakObjectPtr<USupplyTruckComponent> Truck;
		TArray<TWeakObjectPtr<ATankMaster>> Trucks;
		FTimerHandle StepTimer;
		int32 CallbackHits = 0;

		FCoopSupplyCoordinator* GetBay() const
		{
			return Point.IsValid() ? Point->M_CoopBay.Get() : nullptr;
		}

		// Remembers the truck in the bay: the bay lets go of it once it drives home.
		bool NoteTruck()
		{
			const FCoopSupplyCoordinator* Bay = GetBay();
			USupplyTruckComponent* Occupant = Bay ? Bay->Occupant() : nullptr;
			if (not IsValid(Occupant) || not IsValid(Occupant->GetTruck()))
			{
				return false;
			}
			Truck = Occupant;
			Trucks.AddUnique(Occupant->GetTruck());
			return true;
		}

		bool GetIsTruckIn(const ESupplyTruckState State)
		{
			NoteTruck();
			return Truck.IsValid() && Truck->GetSupplyTruckState() == State;
		}

		bool GetIsTruckLeaving()
		{
			return GetIsTruckIn(ESupplyTruckState::DrivingToExit) || GetIsTruckIn(ESupplyTruckState::DrivingToBase);
		}

		TArray<AActor*> GetTruckVictims()
		{
			NoteTruck();
			TArray<AActor*> Alive;
			if (Truck.IsValid() && IsValid(Truck->GetTruck()))
			{
				Alive.Add(Truck->GetTruck());
			}
			return Alive;
		}
	};

	void StartStepping(UWorld& World, const TSharedRef<FBayState>& State)
	{
		const TWeakObjectPtr<UWorld> WeakWorld(&World);
		World.GetTimerManager().SetTimer(State->StepTimer, FTimerDelegate::CreateLambda([WeakWorld, State]()
		{
			if (not WeakWorld.IsValid())
			{
				return;
			}
			if (not State->Point.IsValid())
			{
				WeakWorld->GetTimerManager().ClearTimer(State->StepTimer);
				return;
			}
			// Held for the step: a callback inside it may destroy the point that owns the bay.
			const TSharedPtr<FCoopSupplyCoordinator> Bay = State->Point->M_CoopBay;
			if (Bay.IsValid())
			{
				// A standalone game has one human seat: no second one can be given a truck.
				Bay->Step(HostSeat, HostSeat);
			}
		}), BayStepSeconds, true);
	}

	ASupplyPoint* SpawnNeutralPoint(FScenario& Scenario, const bool bRepeat)
	{
		const FTransform Where(Scenario.GetGround(FVector::ZeroVector));
		ASupplyPoint* Point = Scenario.GetWorld().SpawnActorDeferred<ASupplyPoint>(
			ASupplyPoint::StaticClass(), Where, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (not IsValid(Point))
		{
			return nullptr;
		}
		FSupplyPointSettings Settings;
		Settings.InitialOwningPlayer = NoSeat;
		Settings.SuppliesReadyTime = SuppliesReadySeconds;
		Settings.TruckLoadingTime = LoadingSeconds;
		Settings.TimeBetweenTrucks = BetweenTrucksSeconds;
		Settings.bRepeatSupplyRuns = bRepeat;
		// Nothing is paid out, so the players' stores are not changed for later scenarios.
		Settings.SuppliesPerTrip.Radixite = 0;
		Settings.SuppliesPerTrip.Metal = 0;
		Settings.SuppliesPerTrip.VehicleParts = 0;
		Point->SetSupplyPointSettings(Settings);
		Point->FinishSpawning(Where);
		Scenario.Track(Point);
		return Point;
	}

	// Wrecks of earlier runs stay on the arena all runs share and can block the truck's road.
	void ClearOldWrecks(FScenario& Scenario)
	{
		for (TActorIterator<AActor> It(&Scenario.GetWorld()); It; ++It)
		{
			const bool bIsRuntimeWreck = not It->IsNetStartupActor()
				&& It->GetClass()->GetName().StartsWith(TEXT("Env_Dest_"));
			if (bIsRuntimeWreck && FVector::Dist2D(It->GetActorLocation(), Scenario.GetArena()) < WreckClearRadius)
			{
				It->Destroy();
			}
		}
	}

	void StartBay(FScenario& Scenario, const TSharedRef<FBayState>& State, const bool bRepeat)
	{
		UWorld& World = Scenario.GetWorld();
		USupplyPointSubsystem* System = USupplyPointSubsystem::Get(&World);
		if (not Scenario.Check(IsValid(System), TEXT("supply_subsystem")))
		{
			return;
		}
		ClearOldWrecks(Scenario);
		System->SetSupplyBaseOverride(HostSeat,
		                              FTransform(Scenario.GetGround(FVector(-BaseDistance, BaySideOffset, 0.f))));
		ASupplyPoint* Point = SpawnNeutralPoint(Scenario, bRepeat);
		if (not Scenario.Check(IsValid(Point), TEXT("supply_point_spawns")))
		{
			return;
		}
		State->Point = Point;
		const TSharedPtr<FCoopSupplyCoordinator> Bay = FCoopSupplyCoordinator::Bind(*Point);
		if (not Scenario.Check(Bay.IsValid(), TEXT("bay_binds")))
		{
			return;
		}
		const TWeakObjectPtr<UWorld> WeakWorld(&World);
		Bay->Clock = [WeakWorld]() -> int64
		{
			const double Seconds = WeakWorld.IsValid() ? WeakWorld->GetTimeSeconds() : 0.0;
			return static_cast<int64>(Seconds * BayClockScale * MillisecondsPerSecond);
		};
		Point->ForceCaptureByPlayer(HostSeat);
		StartStepping(World, State);
	}

	void EndBay(FScenario& Scenario, const TSharedRef<FBayState>& State)
	{
		UWorld& World = Scenario.GetWorld();
		World.GetTimerManager().ClearTimer(State->StepTimer);
		if (State->Point.IsValid())
		{
			State->Point->M_CoopBay.Reset();
		}
		USupplyPointSubsystem* System = USupplyPointSubsystem::Get(&World);
		if (IsValid(System))
		{
			System->ClearSupplyBaseOverride(HostSeat);
		}
	}

	void QueueBayStart(FScenario& Scenario, const TSharedRef<FBayState>& State, const bool bRepeat)
	{
		Scenario.Do(TEXT("start_bay"), [&Scenario, State, bRepeat]() { StartBay(Scenario, State, bRepeat); })
		        .WaitUntil(TEXT("truck_dispatched"), [State]() { return State->NoteTruck(); }, DispatchTimeoutSeconds);
	}

	void QueueBayEnd(FScenario& Scenario, const TSharedRef<FBayState>& State)
	{
		Scenario.Wait(SettleSeconds)
		        .Do(TEXT("end_bay"), [&Scenario, State]() { EndBay(Scenario, State); });
	}

	/** The truck of the bay dies on the way, while loading and on the way home; the bay keeps serving. */
	RTS_CRASH_SCENARIO(FCoopSupplyTruckDies, "Coop.Supply.TruckDies", EGroup::Coop,
	                   TEXT("driving"), TEXT("loading"), TEXT("leaving"))
	{
		const TSharedRef<FBayState> State = MakeShared<FBayState>();
		QueueBayStart(Scenario, State, true);
		Scenario.KillPoint(TEXT("driving"), [State]() { return State->GetTruckVictims(); })
		        .WaitUntil(TEXT("loading"), [State]()
		        {
			        return State->GetIsTruckIn(ESupplyTruckState::BeingLoaded);
		        }, LoadingTimeoutSeconds)
		        .KillPoint(TEXT("loading"), [State]() { return State->GetTruckVictims(); })
		        .WaitUntil(TEXT("leaving"), [State]() { return State->GetIsTruckLeaving(); }, LeavingTimeoutSeconds)
		        .KillPoint(TEXT("leaving"), [State]() { return State->GetTruckVictims(); })
		        // The next turn is a new truck: a replacement, or the one after the delivery.
		        .WaitUntil(TEXT("next_truck"), [State]()
		        {
			        State->NoteTruck();
			        return State->Trucks.Num() > 1;
		        }, LoadingTimeoutSeconds);
		QueueBayEnd(Scenario, State);
	}

	/** The point itself is removed while the bay holds a truck and, in one variant, after that truck died. */
	RTS_CRASH_SCENARIO(FCoopSupplyPointRemoved, "Coop.Supply.PointRemoved", EGroup::Coop, TEXT("loading"))
	{
		const TSharedRef<FBayState> State = MakeShared<FBayState>();
		QueueBayStart(Scenario, State, true);
		Scenario.WaitUntil(TEXT("loading"), [State]()
		        {
			        return State->GetIsTruckIn(ESupplyTruckState::BeingLoaded);
		        }, LoadingTimeoutSeconds)
		        .KillPoint(TEXT("loading"), [State]() { return State->GetTruckVictims(); })
		        .Do(TEXT("remove_point"), [&Scenario, State]()
		        {
			        Scenario.Kill(State->Point.Get(), EDeath::Destroy);
			        Scenario.CollectGarbageNow();
		        });
		QueueBayEnd(Scenario, State);
	}

	/** Co-op shutdown drops the bay mid run; the truck still drives, parks or reports its end. */
	RTS_CRASH_SCENARIO(FCoopSupplyBayDropped, "Coop.Supply.BayDropped", EGroup::Coop,
	                   TEXT("before_drop"), TEXT("after_drop"))
	{
		const TSharedRef<FBayState> State = MakeShared<FBayState>();
		QueueBayStart(Scenario, State, false);
		Scenario.KillPoint(TEXT("before_drop"), [State]() { return State->GetTruckVictims(); })
		        .Do(TEXT("drop_bay"), [State]()
		        {
			        if (State->Point.IsValid())
			        {
				        State->Point->M_CoopBay.Reset();
				        State->Point->ForceCaptureByPlayer(NoSeat);
			        }
		        })
		        .Do(TEXT("collect"), [&Scenario]() { Scenario.CollectGarbageNow(); })
		        .KillPoint(TEXT("after_drop"), [State]()
		        {
			        TArray<AActor*> Alive;
			        for (const TWeakObjectPtr<ATankMaster>& Truck : State->Trucks)
			        {
				        if (Truck.IsValid())
				        {
					        Alive.Add(Truck.Get());
				        }
			        }
			        return Alive;
		        });
		QueueBayEnd(Scenario, State);
	}

	/** The point goes neutral and back to its seat while that seat's truck is dead or still on its way. */
	RTS_CRASH_SCENARIO(FCoopSupplyRecaptured, "Coop.Supply.Recaptured", EGroup::Coop,
	                   TEXT("loading"), TEXT("called_back"))
	{
		const TSharedRef<FBayState> State = MakeShared<FBayState>();
		QueueBayStart(Scenario, State, true);
		Scenario.WaitUntil(TEXT("loading"), [State]()
		        {
			        return State->GetIsTruckIn(ESupplyTruckState::BeingLoaded);
		        }, LoadingTimeoutSeconds)
		        .KillPoint(TEXT("loading"), [State]() { return State->GetTruckVictims(); })
		        .Do(TEXT("neutralise"), [State]()
		        {
			        if (State->Point.IsValid())
			        {
				        State->Point->ForceCaptureByPlayer(NoSeat);
			        }
		        })
		        .KillPoint(TEXT("called_back"), [State]() { return State->GetTruckVictims(); })
		        .Do(TEXT("capture_back"), [State]()
		        {
			        if (State->Point.IsValid())
			        {
				        State->Point->ForceCaptureByPlayer(HostSeat);
			        }
		        })
		        .WaitUntil(TEXT("new_truck"), [State]()
		        {
			        State->NoteTruck();
			        return State->Trucks.Num() > 1;
		        }, LoadingTimeoutSeconds);
		QueueBayEnd(Scenario, State);
	}

	/** A listener destroys the truck inside the bay's "loading started" broadcast. */
	RTS_CRASH_SCENARIO(FCoopSupplyKilledByLoadStart, "Coop.Supply.DestroyedInLoadingStarted", EGroup::Coop,
	                   TEXT("driving"))
	{
		const TSharedRef<FBayState> State = MakeShared<FBayState>();
		Scenario.Do(TEXT("start_bay"), [&Scenario, State]()
		{
			StartBay(Scenario, State, true);
			if (not State->Point.IsValid())
			{
				return;
			}
			State->Point->OnTruckLoadingStartedNative.AddLambda(
				[State](ATankMaster* Truck, const float, const FSupplyTruckCargo&)
				{
					if (State->CallbackHits++ == 0 && IsValid(Truck))
					{
						Truck->Destroy();
					}
				});
		});
		Scenario.WaitUntil(TEXT("truck_dispatched"), [State]() { return State->NoteTruck(); }, DispatchTimeoutSeconds)
		        .KillPoint(TEXT("driving"), [State]() { return State->GetTruckVictims(); })
		        .WaitUntil(TEXT("callback_ran"), [State]() { return State->CallbackHits > 0; }, LoadingTimeoutSeconds);
		QueueBayEnd(Scenario, State);
	}

	/** A listener removes the point inside the bay's "supplies ready" broadcast, mid step. */
	RTS_CRASH_SCENARIO(FCoopSupplyPointDiesWhenReady, "Coop.Supply.PointDestroyedWhenReady", EGroup::Coop,
	                   TEXT("driving"))
	{
		const TSharedRef<FBayState> State = MakeShared<FBayState>();
		Scenario.Do(TEXT("start_bay"), [&Scenario, State]()
		{
			StartBay(Scenario, State, true);
			if (not State->Point.IsValid())
			{
				return;
			}
			State->Point->OnSuppliesReadyNative.AddLambda([State]()
			{
				++State->CallbackHits;
				if (State->Point.IsValid())
				{
					State->Point->Destroy();
				}
			});
		});
		// The supplies are ready after the truck was dispatched (developer setting DispatchDelayAfterCapture, scaled).
		Scenario.WaitUntil(TEXT("truck_dispatched"), [State]() { return State->NoteTruck(); }, DispatchTimeoutSeconds)
		        .KillPoint(TEXT("driving"), [State]() { return State->GetTruckVictims(); })
		        .WaitUntil(TEXT("callback_ran"), [State]() { return State->CallbackHits > 0; }, LoadingTimeoutSeconds);
		QueueBayEnd(Scenario, State);
	}

	/** A listener takes the point away inside "truck loaded", then the loaded truck dies on the way home. */
	RTS_CRASH_SCENARIO(FCoopSupplyNeutralisedByLoaded, "Coop.Supply.NeutralisedInTruckLoaded", EGroup::Coop,
	                   TEXT("loaded"))
	{
		const TSharedRef<FBayState> State = MakeShared<FBayState>();
		QueueBayStart(Scenario, State, true);
		Scenario.Do(TEXT("listen_loaded"), [State]()
		{
			if (not State->Truck.IsValid())
			{
				return;
			}
			State->Truck->OnSupplyTruckLoaded.AddLambda([State](USupplyTruckComponent*)
			{
				++State->CallbackHits;
				if (State->Point.IsValid())
				{
					State->Point->ForceCaptureByPlayer(NoSeat);
				}
			});
		});
		Scenario.WaitUntil(TEXT("callback_ran"), [State]() { return State->CallbackHits > 0; }, LoadingTimeoutSeconds)
		        .KillPoint(TEXT("loaded"), [State]() { return State->GetTruckVictims(); })
		        .Do(TEXT("capture_again"), [State]()
		        {
			        if (State->Point.IsValid())
			        {
				        State->Point->ForceCaptureByPlayer(HostSeat);
			        }
		        });
		QueueBayEnd(Scenario, State);
	}

	// ---- Unit claims of the co-op enemy.

	constexpr float ClaimSpacing = 500.f;
	const TCHAR* const ClaimTankClass = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const ClaimSquadClass = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");

	struct FClaimState
	{
		FCoopUnitClaims Claims;
		TArray<uint64> Keys;
		TArray<TWeakObjectPtr<AActor>> Units;

		TArray<AActor*> GetUnits() const
		{
			TArray<AActor*> Alive;
			for (const TWeakObjectPtr<AActor>& Unit : Units)
			{
				if (Unit.IsValid())
				{
					Alive.Add(Unit.Get());
				}
			}
			return Alive;
		}
	};

	void ClaimUnit(FScenario& Scenario, FClaimState& State, AActor* Unit)
	{
		FCoopClaim Claim;
		Claim.Issuer = ECoopIssuer::ScriptPatrol;
		Claim.bPurchased = true;
		Claim.Charge.CV = 1;
		const uint64 Key = State.Claims.Allocate(Claim);
		(void)Scenario.Check(State.Claims.Bind(Key, Unit), TEXT("claim_binds"));
		State.Keys.Add(Key);
		State.Units.Add(Unit);
	}

	/** Claimed patrol units die; their claims are then handed over, looked up and removed. */
	RTS_CRASH_SCENARIO(FCoopClaimsDeadUnits, "Coop.Claims.DeadUnits", EGroup::Coop, TEXT("claimed"))
	{
		const TSharedRef<FClaimState> State = MakeShared<FClaimState>();
		Scenario.Do(TEXT("claim_units"), [&Scenario, State]()
		        {
			        const TCHAR* const Classes[] = {ClaimTankClass, ClaimSquadClass, ClaimTankClass};
			        float Offset = 0.f;
			        for (const TCHAR* ClassPath : Classes)
			        {
				        AActor* Unit = Scenario.SpawnUnit(ClassPath, GuestSeat,
				                                          Scenario.GetGround(FVector(0.f, Offset, 0.f)));
				        ClaimUnit(Scenario, State.Get(), Unit);
				        Offset += ClaimSpacing;
			        }
		        })
		        .Wait(1.f)
		        .KillPoint(TEXT("claimed"), [State]() { return State->GetUnits(); })
		        .Do(TEXT("hand_over_and_remove"), [&Scenario, State]()
		        {
			        FCoopUnitClaims& Claims = State->Claims;
			        for (const uint64 Key : State->Keys)
			        {
				        (void)Claims.Quarantine(Key);
				        (void)Claims.Adopt(Key);
			        }
			        AActor* Replacement = Scenario.SpawnUnit(ClaimTankClass, GuestSeat,
			                                                 Scenario.GetGround(FVector(ClaimSpacing, 0.f, 0.f)));
			        ClaimUnit(Scenario, State.Get(), Replacement);
			        const FCoopClaim* Found = Claims.Find(Replacement);
			        (void)Scenario.Check(Found && Found->Charge.Ticket == State->Keys.Last(), TEXT("replacement_claim"));
			        for (const uint64 Key : State->Keys)
			        {
				        Claims.Remove(Key);
			        }
			        (void)Scenario.Check(Claims.Rows.IsEmpty() && Claims.ByUnit.IsEmpty(), TEXT("claims_released"));
			        (void)Scenario.Check(Claims.ArmyCV == 0, TEXT("army_value_released"));
		        });
	}

	// ---- Mission journal, reader and view.

	constexpr uint32 MissionStages = 16;
	constexpr int32 MissionMarkers = 8;
	constexpr uint32 MissionStamp = 1000;
	constexpr uint64 ViewGeneration = 7;

	bool FillJournal(FCoopMissionJournal& Journal, const TArray<uint32>& UnitIds)
	{
		FCoopRow Match;
		Match.Fields.SetNumZeroed(FCoopRow::MatchSize);
		bool bPut = Journal.Put(Match);
		for (uint32 Id = 1; Id <= MissionStages; ++Id)
		{
			FCoopRow Stage{ECoopRow::Stage, Id, {}};
			Stage.Fields.SetNumZeroed(FCoopRow::PlateSize);
			Stage.Fields[FCoopRow::Title] = 1;
			bPut = Journal.Put(Stage) && bPut;
		}
		uint32 MarkerId = 1;
		for (const uint32 UnitId : UnitIds)
		{
			FCoopRow Marker{ECoopRow::Marker, MarkerId++, {}};
			Marker.Fields.SetNumZeroed(FCoopRow::MarkerSize);
			Marker.Fields[FCoopRow::Icon] = 1;
			Marker.Fields[FCoopRow::Policy] = 1;
			Marker.Fields[FCoopRow::AddressLow] = UnitId;
			Marker.Fields[FCoopRow::Incarnation] = 1;
			bPut = Journal.Put(Marker) && bPut;
		}
		return bPut;
	}

	// Every truncation and every single damaged byte of one mission body; a reader must take or refuse it.
	int32 FeedDamagedBodies(const TArray<uint8>& Body)
	{
		int32 TruncatedAccepted = 0;
		for (int32 Length = 0; Length < Body.Num(); ++Length)
		{
			const TArray<uint8> Short(Body.GetData(), Length);
			FCoopMissionCodec Packet;
			uint8 Index = 0;
			uint8 Count = 0;
			TruncatedAccepted += FCoopMissionCodec::Decode(Short, Packet, Index, Count) ? 1 : 0;
			FCoopMissionReader Reader;
			(void)Reader.Receive(Short);
		}
		constexpr uint8 Damage[] = {0x00, 0x01, 0x7F, 0x80, 0xFF};
		for (int32 Position = 0; Position < Body.Num(); ++Position)
		{
			for (const uint8 Value : Damage)
			{
				TArray<uint8> Broken = Body;
				Broken[Position] = Value;
				FCoopMissionReader Reader;
				(void)Reader.Receive(Broken);
				(void)Reader.Receive(Broken);
				(void)Reader.SeedSnapshot();
				(void)Reader.TakeLive(MissionStamp);
				(void)Reader.Receive(Body);
			}
		}
		return TruncatedAccepted;
	}

	struct FMissionState
	{
		FCoopMissionJournal Journal;
		TArray<TWeakObjectPtr<AActor>> Units;
		TStrongObjectPtr<UCoopMissionView> View;
		CoopMissionWire::FParts Parts;
	};

	void PublishMarkers(FScenario& Scenario, FMissionState& State)
	{
		TArray<uint32> Ids;
		for (int32 Index = 0; Index < MissionMarkers; ++Index)
		{
			AActor* Unit = Scenario.SpawnUnit(ClaimTankClass, GuestSeat,
			                                  Scenario.GetGround(FVector(0.f, Index * ClaimSpacing, 0.f)));
			if (not IsValid(Unit))
			{
				continue;
			}
			State.Units.Add(Unit);
			Ids.Add(Unit->GetUniqueID());
		}
		State.View.Reset(NewObject<UCoopMissionView>());
		State.View->Bind(ViewGeneration);
		(void)Scenario.Check(FillJournal(State.Journal, Ids), TEXT("rows_accepted"));
		(void)Scenario.Check(State.Journal.Flush(MissionStamp, State.Parts) && not State.Parts.IsEmpty(),
		                     TEXT("journal_flushes"));
		for (const TArray<uint8>& Body : State.Parts)
		{
			(void)State.View->Receive(ViewGeneration, Body);
		}
		(void)Scenario.Check(not State.View->Reader().Fenced(), TEXT("view_applied"));
	}

	void SampleAfterDeaths(FScenario& Scenario, FMissionState& State)
	{
		FCoopMissionPicture Picture;
		const auto CanShow = [&State](const uint64 Address, const uint32, const uint32)
		{
			return State.Units.ContainsByPredicate([Address](const TWeakObjectPtr<AActor>& Unit)
			{
				return Unit.IsValid() && Unit->GetUniqueID() == Address;
			});
		};
		(void)Scenario.Check(State.View->Sample(MissionStamp, CanShow, Picture), TEXT("view_samples"));
		FCoopMissionCut Cut;
		(void)Scenario.Check(Cut.Capture(State.Journal), TEXT("cut_captures"));
		// The cut goes to a new connection, which the view is bound to first.
		State.View->Bind(ViewGeneration + 1);
		(void)Scenario.Check(Cut.Apply(*State.View, ViewGeneration + 1), TEXT("cut_applies"));
		// The dead units' markers leave the journal and the change reaches the view.
		for (int32 Index = 0; Index < State.Units.Num(); ++Index)
		{
			if (not State.Units[Index].IsValid())
			{
				State.Journal.Remove(ECoopRow::Marker, Index + 1);
			}
		}
		CoopMissionWire::FParts Delta;
		(void)Scenario.Check(State.Journal.Flush(MissionStamp + 1, Delta), TEXT("delta_flushes"));
		for (const TArray<uint8>& Body : Delta)
		{
			(void)State.View->Receive(ViewGeneration + 1, Body);
			// A second delivery and one from the old connection.
			(void)State.View->Receive(ViewGeneration + 1, Body);
			(void)State.View->Receive(ViewGeneration, Body);
		}
		(void)Scenario.Check(State.View->Sample(MissionStamp + 1, CanShow, Picture), TEXT("view_samples_delta"));
	}

	/** Mission markers that follow units, sampled, cut and updated after those units died. */
	RTS_CRASH_SCENARIO(FCoopMissionMarkersDie, "Coop.Mission.MarkedUnitsDie", EGroup::Coop, TEXT("published"))
	{
		const TSharedRef<FMissionState> State = MakeShared<FMissionState>();
		Scenario.Do(TEXT("publish_markers"), [&Scenario, State]() { PublishMarkers(Scenario, State.Get()); })
		        .Wait(1.f)
		        .KillPoint(TEXT("published"), [State]()
		        {
			        TArray<AActor*> Alive;
			        for (const TWeakObjectPtr<AActor>& Unit : State->Units)
			        {
				        if (Unit.IsValid())
				        {
					        Alive.Add(Unit.Get());
				        }
			        }
			        return Alive;
		        })
		        .Do(TEXT("sample_after_deaths"), [&Scenario, State]() { SampleAfterDeaths(Scenario, State.Get()); })
		        .Do(TEXT("damaged_bodies"), [&Scenario, State]()
		        {
			        int32 TruncatedAccepted = 0;
			        for (const TArray<uint8>& Body : State->Parts)
			        {
				        TruncatedAccepted += FeedDamagedBodies(Body);
			        }
			        (void)Scenario.Check(TruncatedAccepted == 0, TEXT("truncated_mission_bodies_refused"));
		        });
	}
}

#endif // RTS_WITH_CRASH_SUITE
