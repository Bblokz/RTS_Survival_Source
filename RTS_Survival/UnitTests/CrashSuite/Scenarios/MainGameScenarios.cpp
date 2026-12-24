// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/CaptureMechanic/CaptureActor/CaptureActor.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Scavenging/ScvangeObjectAsyncLoader/ScavObjectAsyncLoader.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/SupplyPoints/SupplyPointSubsystem.h"
#include "RTS_Survival/SupplyPoints/SupplyTruckComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Aircraft/VTOLDropship/VTOLDropshipAircraft.h"
#include "RTS_Survival/Units/Aircraft/VTOLDropship/VTOLDropshipDeliveryComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "UObject/UnrealType.h"

namespace RTSCrashSuite::AirAbility::MainGame
{
	const TCHAR* const ScavengerClass = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/Scavengers/"
		"Squad_Ger_Scavengers.Squad_Ger_Scavengers_C");
	const TCHAR* const CapturerClass = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/SteelFistAssaultSquad/"
		"Squad_Ger_Faust.Squad_Ger_Faust_C");
	// The bunker takes four men; the three of the Faust squad are refused.
	const TCHAR* const BunkerSquadClass = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/JagerTrupp/"
		"Squad_Ger_JagerTrupp.Squad_Ger_JagerTrupp_C");
	const TCHAR* const ScavObjectClass = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/ScavengeObjects/Radixite/"
		"BP_ScavObj_RadixiteDump.BP_ScavObj_RadixiteDump_C");
	const TCHAR* const ScavWreckClass = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/ScavengeObjects/DestroyedTanks/German/Light/PZ38T/"
		"ScavObj_Ger_Pz38T.ScavObj_Ger_Pz38T_C");
	const TCHAR* const BunkerClass = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/Bunkers/"
		"BP_CaptureBunker_37MM.BP_CaptureBunker_37MM_C");
	const TCHAR* const DropshipClass = TEXT(
		"/Game/RTS_Survival/Blueprints/Aircraft/DropShips/BP_DropShip_Ger_Ju87.BP_DropShip_Ger_Ju87_C");

	constexpr int32 Human = 1;
	constexpr int32 Enemy = 2;
	constexpr float SquadDistance = 1200.f;
	constexpr float SecondSquadOffset = 500.f;
	constexpr float SquadLoadSeconds = 2.f;
	constexpr float ActionTimeoutSeconds = 45.f;
	constexpr float DumpScavengeSeconds = 5.f;
	constexpr float AreaRadius = 8000.f;
	constexpr float ReplacementRadius = 500.f;
	constexpr int32 DumpRadixite = 10;
	constexpr float CaptureRadius = 1200.f;
	constexpr float CaptureSeconds = 4.f;
	constexpr float BunkerCaptureSeconds = 5.f;
	constexpr float SquadLoadTimeoutSeconds = 20.f;
	constexpr float SuppliesReadySeconds = 3.f;
	constexpr float TruckLoadingSeconds = 4.f;
	constexpr float BetweenTrucksSeconds = 2.f;
	constexpr float SupplyBaseDistance = 3500.f;
	constexpr float CapturerDistance = 500.f;
	constexpr float DropshipStartHeight = 2500.f;
	constexpr float DropshipLandedSeconds = 2.f;
	constexpr float DropshipBetweenRunsSeconds = 3.f;
	constexpr float DropshipSpawnRadius = 400.f;

	struct FGameState
	{
		TWeakObjectPtr<ASquadController> Squad;
		TWeakObjectPtr<ASquadController> SecondSquad;
		TWeakObjectPtr<AActor> Object;
		TWeakObjectPtr<ASupplyPoint> Point;
		TWeakObjectPtr<UVTOLDropshipDeliveryComponent> Delivery;
		int32 SquadSize = 0;
	};

	using FGameRef = TSharedRef<FGameState>;

	TArray<AActor*> One(AActor* Actor)
	{
		TArray<AActor*> Found;
		if (IsValid(Actor))
		{
			Found.Add(Actor);
		}
		return Found;
	}

	template <typename TActor>
	TArray<AActor*> AllOf(const FScenario& Scenario)
	{
		TArray<AActor*> Found;
		for (TActorIterator<TActor> It(&Scenario.GetWorld()); It; ++It)
		{
			if (IsValid(*It))
			{
				Found.Add(*It);
			}
		}
		return Found;
	}

	template <typename TActor>
	void DestroyAll(const FScenario& Scenario)
	{
		for (AActor* Actor : AllOf<TActor>(Scenario))
		{
			Actor->Destroy();
		}
	}

	/** Removes what game code spawned around the test spot; units are cleaned up by the suite. */
	void DestroyScavengeObjects(const FScenario& Scenario)
	{
		const FVector Centre = Scenario.GetGround(FVector::ZeroVector);
		for (AActor* Actor : AllOf<AScavengeableObject>(Scenario))
		{
			if (FVector::Dist2D(Actor->GetActorLocation(), Centre) <= AreaRadius)
			{
				Actor->Destroy();
			}
		}
	}

	/** The captured actor if it still stands, otherwise whatever the capture put in its place. */
	TArray<AActor*> CapturedSpot(const FScenario& Scenario, const FGameState& State)
	{
		if (State.Object.IsValid())
		{
			return One(State.Object.Get());
		}
		const FVector Centre = Scenario.GetGround(FVector::ZeroVector);
		TArray<AActor*> Found = AllOf<AActor>(Scenario);
		Found.RemoveAll([&Centre](const AActor* Actor)
		{
			return Actor->IsA<ASquadController>() || FVector::Dist2D(Actor->GetActorLocation(), Centre) > ReplacementRadius
				|| not IsValid(Actor->FindComponentByClass<UHealthComponent>());
		});
		return Found;
	}

	int32 SizeOfSquad(const TWeakObjectPtr<ASquadController>& Squad)
	{
		return Squad.IsValid() ? Squad->GetSquadUnitsChecked().Num() : 0;
	}

	AActor* SpawnProp(FScenario& Scenario, const TCHAR* ClassPath, const FVector& Offset)
	{
		UClass* Class = LoadClass<AActor>(nullptr, ClassPath);
		if (not Scenario.Check(Class != nullptr, TEXT("prop_class")))
		{
			return nullptr;
		}
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Prop = Scenario.GetWorld().SpawnActor<AActor>(Class, Scenario.GetGround(Offset), FRotator::ZeroRotator,
		                                                      Parameters);
		if (IsValid(Prop))
		{
			Scenario.Track(Prop);
		}
		return Prop;
	}

	void SpawnSquads(FScenario& Scenario, const FGameRef& State, const TCHAR* ClassPath)
	{
		State->Squad = Scenario.SpawnUnitAs<ASquadController>(
			ClassPath, Human, Scenario.GetGround(FVector(-SquadDistance, 0.f, 0.f)));
		State->SecondSquad = Scenario.SpawnUnitAs<ASquadController>(
			ClassPath, Human, Scenario.GetGround(FVector(-SquadDistance, SecondSquadOffset, 0.f)));
	}

	void OrderScavenge(const FGameRef& State, const TWeakObjectPtr<ASquadController>& Squad)
	{
		if (Squad.IsValid() && State->Object.IsValid())
		{
			(void)Squad->ScavengeObject(State->Object.Get(), true);
		}
	}

	void OrderCapture(FScenario& Scenario, const FGameRef& State, const TWeakObjectPtr<ASquadController>& Squad)
	{
		if (Squad.IsValid() && State->Object.IsValid())
		{
			const ECommandQueueError Error = Squad->CaptureActor(State->Object.Get(), true);
			(void)Scenario.Check(Error == ECommandQueueError::NoError, TEXT("capture_ordered"));
		}
	}

	int32 MenNeededFor(const FGameState& State)
	{
		const ACaptureActor* Bunker = Cast<ACaptureActor>(State.Object.Get());
		return IsValid(Bunker) ? Bunker->GetCaptureUnitAmountNeeded() : 0;
	}

	/** The Blueprint's capture time is long; the timer code is the same with a short one. */
	void ShortenCapture(AActor* Bunker)
	{
		const FStructProperty* Property =
			FindFProperty<FStructProperty>(ACaptureActor::StaticClass(), TEXT("CaptureSettings"));
		if (IsValid(Bunker) && Property)
		{
			Property->ContainerPtrToValuePtr<FCaptureSettings>(Bunker)->CaptureDuration = BunkerCaptureSeconds;
		}
	}

	void OrderAway(const FScenario& Scenario, const TWeakObjectPtr<ASquadController>& Squad)
	{
		if (Squad.IsValid())
		{
			(void)Squad->MoveToLocation(Scenario.GetGround(FVector(-SquadDistance, -SquadDistance, 0.f)), true,
			                            FRotator::ZeroRotator);
		}
	}

	bool GetIsBeingScavenged(const FGameState& State)
	{
		const AScavengeableObject* Object = Cast<AScavengeableObject>(State.Object.Get());
		return not IsValid(Object) || not State.Squad.IsValid() || not Object->GetCanScavenge();
	}

	void BuildScavenging(FScenario& Scenario, const FGameRef& State, const TCHAR* ObjectPath)
	{
		Scenario.Do(TEXT("spawn"), [&Scenario, State, ObjectPath]
		{
			State->Object = SpawnProp(Scenario, ObjectPath, FVector::ZeroVector);
			if (AScavengeableObject* Object = Cast<AScavengeableObject>(State->Object.Get()))
			{
				// A short known duration, so every run reaches the reward and the clean up after it.
				Object->SetFixedScavengeRewards({{ERTSResourceType::Resource_Radixite, DumpRadixite}},
				                                DumpScavengeSeconds);
			}
			SpawnSquads(Scenario, State, ScavengerClass);
		});
		Scenario.WaitUntil(TEXT("squads loaded"), [State]
		{
			return SizeOfSquad(State->Squad) > 0 && SizeOfSquad(State->SecondSquad) > 0;
		}, SquadLoadTimeoutSeconds);
		Scenario.Wait(SquadLoadSeconds);
		Scenario.Do(TEXT("scavenge"), [State] { OrderScavenge(State, State->Squad); });
		Scenario.Wait(0.3f);
		Scenario.KillPoint(TEXT("moving_object"), [State] { return One(State->Object.Get()); });
		Scenario.KillPoint(TEXT("moving_squad"), [State] { return One(State->Squad.Get()); });
		Scenario.WaitUntil(TEXT("scavenging"), [State] { return GetIsBeingScavenged(*State); }, ActionTimeoutSeconds);
		Scenario.Do(TEXT("second squad"), [State] { OrderScavenge(State, State->SecondSquad); });
		Scenario.Wait(1.f);
		Scenario.KillPoint(TEXT("busy_object"), [State] { return One(State->Object.Get()); });
		Scenario.KillPoint(TEXT("busy_squad"), [State] { return One(State->Squad.Get()); });
		// Both squads are sent off and back: pause and resume of a running scavenge timer.
		Scenario.Wait(0.5f);
		Scenario.Do(TEXT("interrupt"), [&Scenario, State] { OrderAway(Scenario, State->Squad); });
		Scenario.Wait(0.5f);
		Scenario.KillPoint(TEXT("paused_object"), [State] { return One(State->Object.Get()); });
		Scenario.Do(TEXT("resume"), [State] { OrderScavenge(State, State->Squad); });
		Scenario.WaitUntil(TEXT("scavenge finished"), [State]
		{
			const AScavengeableObject* Object = Cast<AScavengeableObject>(State->Object.Get());
			return not IsValid(Object) || not State->Squad.IsValid() || Object->GetIsScavengedOrDestroyed();
		}, ActionTimeoutSeconds);
		Scenario.Wait(1.f);
		Scenario.Do(TEXT("order survivors"), [&Scenario, State]
		{
			OrderAway(Scenario, State->Squad);
			OrderAway(Scenario, State->SecondSquad);
		});
		Scenario.Wait(1.f);
	}

	FSupplyPointSettings MakeSupplySettings()
	{
		FSupplyPointSettings Settings;
		Settings.InitialOwningPlayer = Enemy;
		Settings.CaptureRadius = CaptureRadius;
		Settings.CaptureDuration = CaptureSeconds;
		Settings.SuppliesReadyTime = SuppliesReadySeconds;
		Settings.TruckLoadingTime = TruckLoadingSeconds;
		Settings.TimeBetweenTrucks = BetweenTrucksSeconds;
		return Settings;
	}

	void SpawnSupplyPoint(FScenario& Scenario, const FGameRef& State)
	{
		USupplyPointSubsystem* Subsystem = USupplyPointSubsystem::Get(&Scenario.GetWorld());
		if (not Scenario.Check(IsValid(Subsystem), TEXT("supply_subsystem")))
		{
			return;
		}
		Subsystem->SetSupplyBaseOverride(
			Human, FTransform(Scenario.GetGround(FVector(-SupplyBaseDistance, 0.f, 0.f))));
		const FTransform PointTransform(Scenario.GetGround(FVector::ZeroVector));
		ASupplyPoint* Point = Scenario.GetWorld().SpawnActorDeferred<ASupplyPoint>(
			ASupplyPoint::StaticClass(), PointTransform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (not IsValid(Point))
		{
			return;
		}
		Point->SetSupplyPointSettings(MakeSupplySettings());
		Point->FinishSpawning(PointTransform);
		Scenario.Track(Point);
		State->Point = Point;
		State->Squad = Scenario.SpawnUnitAs<ASquadController>(
			CapturerClass, Human, Scenario.GetGround(FVector(-CapturerDistance, 0.f, 0.f)));
	}

	USupplyTruckComponent* GetTruckComponent(const FScenario& Scenario, const FGameState& State)
	{
		const USupplyPointSubsystem* Subsystem = USupplyPointSubsystem::Get(&Scenario.GetWorld());
		if (not IsValid(Subsystem) || not State.Point.IsValid())
		{
			return nullptr;
		}
		return Subsystem->GetSupplyTruckOfPoint(State.Point.Get());
	}

	TArray<AActor*> SupplyTruck(const FScenario& Scenario, const FGameState& State)
	{
		const USupplyTruckComponent* Truck = GetTruckComponent(Scenario, State);
		return One(IsValid(Truck) ? Truck->GetTruck() : nullptr);
	}

	void CleanupSupply(FScenario& Scenario, const FGameRef& State)
	{
		const USupplyTruckComponent* Truck = GetTruckComponent(Scenario, *State);
		if (IsValid(Truck) && IsValid(Truck->GetTruck()))
		{
			Truck->GetTruck()->Destroy();
		}
		if (State->Point.IsValid())
		{
			State->Point->Destroy();
		}
		if (USupplyPointSubsystem* Subsystem = USupplyPointSubsystem::Get(&Scenario.GetWorld()))
		{
			Subsystem->ClearSupplyBaseOverride(Human);
		}
	}

	void StartDeliveries(FScenario& Scenario, const FGameRef& State)
	{
		AActor* Owner = Scenario.GetWorld().SpawnActor<AActor>();
		if (not IsValid(Owner))
		{
			return;
		}
		Scenario.Track(Owner);
		State->Object = Owner;
		UStaticMeshComponent* Pad = NewObject<UStaticMeshComponent>(Owner);
		Owner->SetRootComponent(Pad);
		Pad->RegisterComponent();
		Pad->SetWorldLocation(Scenario.GetGround(FVector::ZeroVector));
		UVTOLDropshipDeliveryComponent* Delivery = NewObject<UVTOLDropshipDeliveryComponent>(Owner);
		Delivery->RegisterComponent();
		State->Delivery = Delivery;
		const TArray<TSoftClassPtr<AActor>> Payload{TSoftClassPtr<AActor>(FSoftObjectPath(CapturerClass))};
		// The mesh has no socket of that name, so the pad is the component itself.
		Delivery->InitVTOLDropshipDeliveryComponent(
			DropshipStartHeight, Pad, TEXT("Landing"), FUnitCost(), Payload, DropshipLandedSeconds,
			DropshipBetweenRunsSeconds, TSoftClassPtr<AVTOLDropshipAircraft>(FSoftObjectPath(DropshipClass)),
			DropshipSpawnRadius, true);
	}

	void SetDeliveries(const FGameState& State, const bool bEnabled)
	{
		if (State.Delivery.IsValid())
		{
			State.Delivery->SetDropshipDeliveryEnabled(bEnabled);
		}
	}

	void SpawnScavLoader(FScenario& Scenario, const FGameRef& State)
	{
		const FTransform Transform(Scenario.GetGround(FVector::ZeroVector));
		AScavObjectAsyncLoader* Loader = Scenario.GetWorld().SpawnActorDeferred<AScavObjectAsyncLoader>(
			AScavObjectAsyncLoader::StaticClass(), Transform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (not IsValid(Loader))
		{
			return;
		}
		const FSoftClassProperty* Property =
			FindFProperty<FSoftClassProperty>(AScavObjectAsyncLoader::StaticClass(), TEXT("ScavObjectToLoad"));
		if (Scenario.Check(Property != nullptr, TEXT("loader_property")))
		{
			*Property->ContainerPtrToValuePtr<FSoftObjectPtr>(Loader) =
				FSoftObjectPtr(FSoftObjectPath(ScavWreckClass));
		}
		Loader->FinishSpawning(Transform);
		Scenario.Track(Loader);
		State->Object = Loader;
	}
}

using namespace RTSCrashSuite;

// Object or squad dies on the way, during the scavenge timer and while it is paused. About 15 s per run.
RTS_CRASH_SCENARIO(FAirAbilityScavengeDump, "Game.Scavenging.Dump", EGroup::Field, TEXT("moving_object"),
                   TEXT("moving_squad"), TEXT("busy_object"), TEXT("busy_squad"), TEXT("paused_object"))
{
	using namespace AirAbility::MainGame;
	const FGameRef State = MakeShared<FGameState>();
	BuildScavenging(Scenario, State, ScavObjectClass);
	Scenario.Do(TEXT("clean up"), [&Scenario] { DestroyScavengeObjects(Scenario); });
}

// A destroyed tank as scavenge object has its own setup and rewards.
RTS_CRASH_SCENARIO(FAirAbilityScavengeWreck, "Game.Scavenging.Wreck", EGroup::Field, TEXT("moving_object"),
                   TEXT("moving_squad"), TEXT("busy_object"), TEXT("busy_squad"), TEXT("paused_object"))
{
	using namespace AirAbility::MainGame;
	const FGameRef State = MakeShared<FGameState>();
	BuildScavenging(Scenario, State, ScavWreckClass);
	Scenario.Do(TEXT("clean up"), [&Scenario] { DestroyScavengeObjects(Scenario); });
}

// The placeholder dies before its delayed async load starts, or while it is loading.
RTS_CRASH_SCENARIO(FAirAbilityScavLoader, "Game.Scavenging.AsyncLoader", EGroup::Field, TEXT("waiting"),
                   TEXT("loading_or_spawned"))
{
	using namespace AirAbility::MainGame;
	const FGameRef State = MakeShared<FGameState>();
	Scenario.Do(TEXT("spawn loader"), [&Scenario, State] { SpawnScavLoader(Scenario, State); });
	Scenario.Wait(1.f);
	Scenario.KillPoint(TEXT("waiting"), [State] { return One(State->Object.Get()); });
	// The load starts two seconds after BeginPlay.
	Scenario.Wait(1.01f);
	// An already loaded class replaces the loader at once; then the fresh object is the victim.
	Scenario.KillPoint(TEXT("loading_or_spawned"), [&Scenario, State]
	{
		return State->Object.IsValid() ? One(State->Object.Get()) : AllOf<AScavengeableObject>(Scenario);
	});
	Scenario.Wait(3.f);
	Scenario.Do(TEXT("clean up"), [&Scenario] { DestroyScavengeObjects(Scenario); });
}

// Bunker or capturing squad dies on the way, during the capture and after it, with a second squad arriving.
RTS_CRASH_SCENARIO(FAirAbilityCaptureBunker, "Game.Capture.Bunker", EGroup::Field, TEXT("moving_bunker"),
                   TEXT("moving_squad"), TEXT("capturing_bunker"), TEXT("capturing_squads"), TEXT("captured_bunker"))
{
	using namespace AirAbility::MainGame;
	const FGameRef State = MakeShared<FGameState>();
	Scenario.Do(TEXT("spawn"), [&Scenario, State]
	{
		State->Object = SpawnProp(Scenario, BunkerClass, FVector::ZeroVector);
		ShortenCapture(State->Object.Get());
		SpawnSquads(Scenario, State, BunkerSquadClass);
	});
	// Soldiers spawn over several frames after their classes loaded; a squad still too small is refused silently.
	Scenario.WaitUntil(TEXT("squads loaded"), [State]
	{
		const int32 Needed = MenNeededFor(*State);
		return SizeOfSquad(State->Squad) >= Needed && SizeOfSquad(State->SecondSquad) >= Needed;
	}, SquadLoadTimeoutSeconds);
	Scenario.Wait(SquadLoadSeconds);
	Scenario.Do(TEXT("capture"), [&Scenario, State]
	{
		State->SquadSize = SizeOfSquad(State->Squad);
		OrderCapture(Scenario, State, State->Squad);
	});
	Scenario.Wait(0.3f);
	Scenario.KillPoint(TEXT("moving_bunker"), [State] { return One(State->Object.Get()); });
	Scenario.KillPoint(TEXT("moving_squad"), [State] { return One(State->Squad.Get()); });
	Scenario.WaitUntil(TEXT("capturing"), [State]
	{
		return not State->Object.IsValid() || SizeOfSquad(State->Squad) < State->SquadSize;
	}, ActionTimeoutSeconds);
	Scenario.Do(TEXT("second squad"), [&Scenario, State]
	{
		OrderCapture(Scenario, State, State->SecondSquad);
	});
	Scenario.Wait(0.5f);
	Scenario.KillPoint(TEXT("capturing_bunker"), [State] { return One(State->Object.Get()); });
	Scenario.KillPoint(TEXT("capturing_squads"), [State]
	{
		TArray<AActor*> Squads = One(State->SecondSquad.Get());
		Squads.Append(One(State->Squad.Get()));
		return Squads;
	});
	// The capture Blueprint replaces the neutral actor when the timer ends.
	Scenario.WaitUntil(TEXT("captured"), [State]
	{
		return not State->Object.IsValid() || (not State->Squad.IsValid() && not State->SecondSquad.IsValid());
	}, ActionTimeoutSeconds);
	Scenario.Wait(0.5f);
	Scenario.KillPoint(TEXT("captured_bunker"), [&Scenario, State] { return CapturedSpot(Scenario, *State); });
	Scenario.Do(TEXT("order survivors"), [&Scenario, State] { OrderAway(Scenario, State->SecondSquad); });
	Scenario.Wait(2.f);
}

// Capture timer, supply timer and truck run: capturer, point or truck die. About 25 s per run.
RTS_CRASH_SCENARIO(FAirAbilitySupplyPoint, "Game.SupplyPoint.TruckRun", EGroup::Field, TEXT("capturing_squad"),
                   TEXT("capturing_point"), TEXT("held_point"), TEXT("truck_driving"), TEXT("point_loading"),
                   TEXT("truck_loading"))
{
	using namespace AirAbility::MainGame;
	const FGameRef State = MakeShared<FGameState>();
	Scenario.Do(TEXT("spawn"), [&Scenario, State] { SpawnSupplyPoint(Scenario, State); });
	Scenario.Wait(2.f);
	Scenario.KillPoint(TEXT("capturing_squad"), [State] { return One(State->Squad.Get()); });
	Scenario.KillPoint(TEXT("capturing_point"), [State] { return One(State->Point.Get()); });
	Scenario.Do(TEXT("make sure the point is ours"), [State]
	{
		if (State->Point.IsValid() && State->Point->GetOwningPlayer() != Human)
		{
			State->Point->ForceCaptureByPlayer(Human);
		}
	});
	Scenario.Wait(0.5f);
	Scenario.KillPoint(TEXT("held_point"), [State] { return One(State->Point.Get()); });
	Scenario.WaitUntil(TEXT("truck sent"), [&Scenario, State]
	{
		return not State->Point.IsValid() || IsValid(GetTruckComponent(Scenario, *State));
	}, ActionTimeoutSeconds);
	Scenario.Wait(0.5f);
	Scenario.KillPoint(TEXT("truck_driving"), [&Scenario, State] { return SupplyTruck(Scenario, *State); });
	Scenario.WaitUntil(TEXT("truck loading"), [&Scenario, State]
	{
		const USupplyTruckComponent* Truck = GetTruckComponent(Scenario, *State);
		return not IsValid(Truck) || Truck->GetSupplyTruckState() == ESupplyTruckState::BeingLoaded;
	}, ActionTimeoutSeconds);
	Scenario.Wait(1.f);
	Scenario.KillPoint(TEXT("point_loading"), [State] { return One(State->Point.Get()); });
	Scenario.KillPoint(TEXT("truck_loading"), [&Scenario, State] { return SupplyTruck(Scenario, *State); });
	Scenario.Wait(8.f);
	Scenario.Do(TEXT("clean up"), [&Scenario, State] { CleanupSupply(Scenario, State); });
}

// The building that calls the dropship dies, or the dropship itself, in each part of its run.
RTS_CRASH_SCENARIO(FAirAbilityDropship, "Game.Dropship.Delivery", EGroup::Field, TEXT("descending_owner"),
                   TEXT("descending_ship"), TEXT("landed_owner"), TEXT("landed_ship"), TEXT("cached_owner"),
                   TEXT("cached_ship"))
{
	using namespace AirAbility::MainGame;
	const FGameRef State = MakeShared<FGameState>();
	Scenario.Do(TEXT("start deliveries"), [&Scenario, State] { StartDeliveries(Scenario, State); });
	Scenario.WaitUntil(TEXT("dropship spawned"), [&Scenario]
	{
		return AllOf<AVTOLDropshipAircraft>(Scenario).Num() > 0;
	}, ActionTimeoutSeconds);
	Scenario.Wait(0.5f);
	Scenario.KillPoint(TEXT("descending_owner"), [State] { return One(State->Object.Get()); });
	Scenario.KillPoint(TEXT("descending_ship"), [&Scenario] { return AllOf<AVTOLDropshipAircraft>(Scenario); });
	// The payload squad appearing means the dropship touched down.
	Scenario.WaitUntil(TEXT("touched down"), [&Scenario, State]
	{
		return not State->Object.IsValid() || AllOf<ASquadController>(Scenario).Num() > 0;
	}, ActionTimeoutSeconds);
	Scenario.KillPoint(TEXT("landed_owner"), [State] { return One(State->Object.Get()); });
	Scenario.KillPoint(TEXT("landed_ship"), [&Scenario] { return AllOf<AVTOLDropshipAircraft>(Scenario); });
	// Switched off while the ship still has to fly up, then on again once it waits hidden above the pad.
	Scenario.Do(TEXT("disable"), [State] { SetDeliveries(*State, false); });
	Scenario.WaitUntil(TEXT("ship cached"), [&Scenario]
	{
		return not AllOf<AVTOLDropshipAircraft>(Scenario).ContainsByPredicate([](const AActor* Ship)
		{
			return not Ship->IsHidden();
		});
	}, ActionTimeoutSeconds);
	Scenario.KillPoint(TEXT("cached_owner"), [State] { return One(State->Object.Get()); });
	Scenario.KillPoint(TEXT("cached_ship"), [&Scenario] { return AllOf<AVTOLDropshipAircraft>(Scenario); });
	Scenario.Do(TEXT("enable"), [State] { SetDeliveries(*State, true); });
	Scenario.Wait(5.f);
	Scenario.Do(TEXT("clean up"), [&Scenario, State]
	{
		if (State->Object.IsValid())
		{
			State->Object->Destroy();
		}
		DestroyAll<AVTOLDropshipAircraft>(Scenario);
	});
}

#endif // RTS_WITH_CRASH_SUITE
