// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeRuntimeActorsDrive.h"
#include "RTS_Survival/Game/Net/State/RTSNetLinePieces.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorKinds.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTSNetSmokeCopyScope.h"

#if RTS_WITH_MAP_TESTS

#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "UObject/UObjectIterator.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSBarbedWireLine.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeDriveSite.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostRuntimeActors.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ResourceDrop/ParachutedResourcePayload.h"
#include "RTS_Survival/PickupItems/Items/ResourcePickup/SupplyCratePickup.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldConstruction.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeRuntimeActors, Log, All);

namespace RTSNetSmokeRuntimeActorsDrivePrivate
{
	const TCHAR* const DriveSwitch = TEXT("NetSmokeDriveRuntimeActors");
	const TCHAR* const PackUpSwitch = TEXT("NetSmokeDrivePackUp");

	constexpr double LineIntervalSeconds = 1.0;
	// The other drives spawn at 6 s; this one follows when their vehicles stand.
	constexpr double CreateDelaySeconds = 10.0;
	constexpr float ExpansionBuildSeconds = 12.f;
	constexpr double DestroyDelaySeconds = 45.0;
	// The vehicle the drive spawned is killed here, by damage, so that its death leaves what it leaves.
	constexpr double KillDelaySeconds = 25.0;
	constexpr float FatalDamage = 10000000.f;
	constexpr double ParachuteReleaseHeightCm = 3000.0;
	constexpr float PackUpSeconds = 6.f;
	constexpr uint8 HumanPlayer = 1;
	constexpr uint8 SecondPlayer = 2;
	// The actors stand in a row beside the site of the other drives.
	constexpr double RowOffsetCm = 2500.0;
	constexpr double RowStepCm = 900.0;
	constexpr double LineLengthCm = 1600.0;
	constexpr double GroundTraceHalfHeightCm = 5000.0;

	struct FDriveState
	{
		TWeakObjectPtr<UWorld> World;
		double FirstTickSeconds = 0.0;
		double LastLineSeconds = 0.0;
		TArray<TPair<double, int64>> ByteSamples;
		int64 PeakSecondBytes = 0;
		int64 ExpiredBytes = 0;
		bool bHasCreated = false;
		bool bHasFinishedExpansion = false;
		bool bHasDestroyed = false;
		bool bHasKilled = false;
		TWeakObjectPtr<AActor> VehicleToKill;
		TWeakObjectPtr<ABuildingExpansion> ExpansionBuiltOverTime;
		TWeakObjectPtr<ABuildingExpansion> ExpansionBuiltAtOnce;
		TArray<TWeakObjectPtr<AActor>> ToDestroy;
	};

	FDriveState& GetState(UWorld& World, const double NowSeconds)
	{
		static FDriveState State;
		if (State.World.Get() != &World)
		{
			State = FDriveState();
			State.World = &World;
			State.FirstTickSeconds = NowSeconds;
			State.LastLineSeconds = NowSeconds;
		}
		return State;
	}

	const ARTSNetStateChannel* FindChannel(UWorld& World, const bool bIsHost)
	{
		for (TActorIterator<ARTSNetStateChannel> Iterator(&World); Iterator; ++Iterator)
		{
			const ARTSNetStateChannel* const Channel = *Iterator;
			if (IsValid(Channel) && Channel->GetIsHostSide() == bIsHost)
			{
				return Channel;
			}
		}
		return nullptr;
	}

	/** @return The first class by name that is loaded, can be spawned and is of the family; null when none is. */
	UClass* FindLoadedClassOf(const UClass& Family, const UClass* const NotOf = nullptr)
	{
		UClass* Best = nullptr;
		for (TObjectIterator<UClass> Iterator; Iterator; ++Iterator)
		{
			UClass* const Class = *Iterator;
			const bool bIsUsable = Class->IsChildOf(&Family) && not Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)
				&& not Class->GetName().StartsWith(TEXT("SKEL_")) && not Class->GetName().StartsWith(TEXT("REINST_"))
				&& (NotOf == nullptr || not Class->IsChildOf(NotOf));
			if (bIsUsable && (Best == nullptr || Class->GetName() < Best->GetName()))
			{
				Best = Class;
			}
		}
		return Best;
	}

	/** @return The class of the first actor of the map (by name) that is of the family; else a loaded class of it. */
	template <typename TActor>
	UClass* FindClassInUse(UWorld& World)
	{
		const TActor* Best = nullptr;
		for (TActorIterator<TActor> Iterator(&World); Iterator; ++Iterator)
		{
			if (IsValid(*Iterator) && (Best == nullptr || Iterator->GetName() < Best->GetName()))
			{
				Best = *Iterator;
			}
		}
		return Best != nullptr ? Best->GetClass() : FindLoadedClassOf(*TActor::StaticClass());
	}

	FVector FindGround(UWorld& World, const FVector& Around)
	{
		FHitResult Hit;
		const FVector Up(0.0, 0.0, GroundTraceHalfHeightCm);
		const bool bHasHit = World.LineTraceSingleByChannel(Hit, Around + Up, Around - Up, ECC_WorldStatic);
		return bHasHit ? Hit.ImpactPoint : Around;
	}

	void LogStep(const TCHAR* Step, const TCHAR* What, const AActor* Actor, const double NowSeconds, const TCHAR* Reason = TEXT(""))
	{
		UE_LOG(LogRTSNetSmokeRuntimeActors, Display,
		       TEXT("RTS_NET_SMOKE RTDRIVE lt=%.3f step=%s what=%s name=%s class=%s reason=%s"), NowSeconds, Step, What,
		       Actor != nullptr ? *Actor->GetName() : TEXT("none"),
		       Actor != nullptr ? *Actor->GetClass()->GetName() : TEXT("none"), Reason);
	}

	ABuildingExpansion* SpawnExpansion(UWorld& World, UClass* Class, const FVector& Ground)
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABuildingExpansion* const Expansion = World.SpawnActor<ABuildingExpansion>(Class, Ground, FRotator::ZeroRotator, SpawnParameters);
		if (not IsValid(Expansion))
		{
			return nullptr;
		}
		// The standalone path the HQ's field defenses use: no expansion owner, progress driven from outside.
		Expansion->StartFieldDefenseConstruction(Ground, FRotator::ZeroRotator);
		return Expansion;
	}

	void CreateTrench(UWorld& World, FDriveState& State, const FVector& Ground, const double NowSeconds)
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ARTSFieldTrench* const Trench = World.SpawnActor<ARTSFieldTrench>(ARTSFieldTrench::StaticClass(), Ground,
		                                                                  FRotator::ZeroRotator, SpawnParameters);
		if (not IsValid(Trench))
		{
			LogStep(TEXT("skipped"), TEXT("trench"), nullptr, NowSeconds, TEXT("spawn_failed"));
			return;
		}
		Trench->SetKit(EFieldTrenchKit::German);
		const TArray<FVector2D> Path = {FVector2D(Ground), FVector2D(Ground) + FVector2D(LineLengthCm, 0.0)};
		const TArray<FFieldTrenchPiecePlacement> Pieces = Trench->PlanOnGround(Path, LineLengthCm, Ground.Z);
		if (Pieces.IsEmpty())
		{
			Trench->Destroy();
			LogStep(TEXT("skipped"), TEXT("trench"), nullptr, NowSeconds, TEXT("no_plan_on_this_ground"));
			return;
		}
		// As the placement does when the player confirms: free of cost here.
		Trench->StartConstruction(Pieces, HumanPlayer, TMap<ERTSResourceType, int32>());
		State.ToDestroy.Add(Trench);
		LogStep(TEXT("created"), TEXT("trench"), Trench, NowSeconds);
	}

	void CreateBarrierLine(UWorld& World, const FVector& Ground, const double NowSeconds)
	{
		UClass* const LineClass = FindLoadedClassOf(*ARTSBarbedWireLine::StaticClass());
		if (LineClass == nullptr)
		{
			LogStep(TEXT("skipped"), TEXT("barrier_line"), nullptr, NowSeconds, TEXT("no_class_loaded"));
			return;
		}
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ARTSBarbedWireLine* const Line = World.SpawnActor<ARTSBarbedWireLine>(LineClass, Ground, FRotator::ZeroRotator, SpawnParameters);
		if (not IsValid(Line))
		{
			LogStep(TEXT("skipped"), TEXT("barrier_line"), nullptr, NowSeconds, TEXT("spawn_failed"));
			return;
		}
		const TArray<FVector2D> Path = {FVector2D(Ground), FVector2D(Ground) + FVector2D(LineLengthCm, 0.0)};
		const TArray<FBarbedWireSpan> Spans = ARTSBarbedWireLine::PlanAlongPath(Path, Line->GetPieceLength(), LineLengthCm, false,
		                                                                       Line->GetClosingFit());
		if (Spans.IsEmpty())
		{
			Line->Destroy();
			LogStep(TEXT("skipped"), TEXT("barrier_line"), nullptr, NowSeconds, TEXT("no_plan"));
			return;
		}
		Line->SetPlannedPieces(Spans, Ground.Z);
		Line->StartConstruction(HumanPlayer, TMap<ERTSResourceType, int32>());
		LogStep(TEXT("created"), TEXT("barrier_line"), Line, NowSeconds);
	}

	void CreateOwnedUnit(UWorld& World, FDriveState& State, UClass* Class, const TCHAR* What, const FVector& Ground,
	                     const double NowSeconds, const uint8 Player = HumanPlayer)
	{
		if (Class == nullptr)
		{
			LogStep(TEXT("skipped"), What, nullptr, NowSeconds, TEXT("no_class_loaded"));
			return;
		}
		AActor* const Unit = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, Class, FTransform(Ground), Player);
		if (not IsValid(Unit))
		{
			LogStep(TEXT("skipped"), What, nullptr, NowSeconds, TEXT("spawn_failed"));
			return;
		}
		State.ToDestroy.Add(Unit);
		LogStep(TEXT("created"), What, Unit, NowSeconds);
	}

	void CreateAll(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		UNavigationSystemV1* const NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		FVector Anchor = FVector::ZeroVector;
		bool bHasAnchor = false;
		if (NavigationSystem != nullptr)
		{
			const RTSNetSmoke::FSmallDriveSite& Site = RTSNetSmoke::GetSmallDriveSite(World, *NavigationSystem, NowSeconds);
			bHasAnchor = Site.bIsFound;
			Anchor = Site.Anchor;
		}
		const ABuildingExpansion* ReferenceExpansion = nullptr;
		for (TActorIterator<ABuildingExpansion> Iterator(&World); Iterator; ++Iterator)
		{
			if (IsValid(*Iterator) && (ReferenceExpansion == nullptr || Iterator->GetName() < ReferenceExpansion->GetName()))
			{
				ReferenceExpansion = *Iterator;
			}
		}
		if (not bHasAnchor && ReferenceExpansion != nullptr)
		{
			bHasAnchor = true;
			Anchor = ReferenceExpansion->GetActorLocation();
		}
		if (not bHasAnchor)
		{
			LogStep(TEXT("skipped"), TEXT("all"), nullptr, NowSeconds, TEXT("no_site"));
			return;
		}
		int32 RowIndex = 0;
		auto NextGround = [&World, &Anchor, &RowIndex]()
		{
			const FVector Spot = Anchor + FVector(RowOffsetCm, RowStepCm * RowIndex++, 0.0);
			return FindGround(World, Spot);
		};
		UE_LOG(LogRTSNetSmokeRuntimeActors, Display, TEXT("RTS_NET_SMOKE RTDRIVE lt=%.3f step=site x=%.0f y=%.0f z=%.0f"),
		       NowSeconds, Anchor.X, Anchor.Y, Anchor.Z);

		UClass* const ExpansionClass = ReferenceExpansion != nullptr
			                               ? ReferenceExpansion->GetClass()
			                               : FindLoadedClassOf(*ABuildingExpansion::StaticClass());
		if (ExpansionClass != nullptr)
		{
			State.ExpansionBuiltOverTime = SpawnExpansion(World, ExpansionClass, NextGround());
			LogStep(State.ExpansionBuiltOverTime.IsValid() ? TEXT("created") : TEXT("skipped"), TEXT("expansion_built_over_time"),
			        State.ExpansionBuiltOverTime.Get(), NowSeconds);
			State.ExpansionBuiltAtOnce = SpawnExpansion(World, ExpansionClass, NextGround());
			if (State.ExpansionBuiltAtOnce.IsValid())
			{
				State.ExpansionBuiltAtOnce->FinishFieldDefenseConstruction();
			}
			LogStep(State.ExpansionBuiltAtOnce.IsValid() ? TEXT("created") : TEXT("skipped"), TEXT("expansion_built_at_once"),
			        State.ExpansionBuiltAtOnce.Get(), NowSeconds);
		}
		else
		{
			LogStep(TEXT("skipped"), TEXT("expansion_built_over_time"), nullptr, NowSeconds, TEXT("no_class_loaded"));
		}
		CreateOwnedUnit(World, State, FindClassInUse<AStandaloneTurret>(World), TEXT("standalone_turret"), NextGround(), NowSeconds, SecondPlayer);
		UClass* const MineClass = FindLoadedClassOf(*AFieldMine::StaticClass());
		CreateOwnedUnit(World, State, MineClass, TEXT("mine"), NextGround(), NowSeconds);
		CreateOwnedUnit(World, State, FindLoadedClassOf(*AFieldConstruction::StaticClass(), AFieldMine::StaticClass()),
		                TEXT("field_construction"), NextGround(), NowSeconds);
		CreateTrench(World, State, NextGround(), NowSeconds);
		CreateBarrierLine(World, NextGround(), NowSeconds);
		// A crate as a resource drop leaves it; its mesh is borrowed from the expansion, the test has no other.
		UStaticMesh* const CrateMesh = ReferenceExpansion != nullptr && ReferenceExpansion->GetBuildingMeshComponent() != nullptr
			                               ? ReferenceExpansion->GetBuildingMeshComponent()->GetStaticMesh()
			                               : nullptr;
		if (CrateMesh != nullptr)
		{
			FResourceDropPickupSettings CrateSettings;
			CrateSettings.CrateMesh = CrateMesh;
			CrateSettings.CrateMeshScale = 0.25f;
			ASupplyCratePickup* const Crate =
				ResourceDropSpawning::SpawnSupplyCratePickup(World, FTransform(NextGround()), CrateSettings, CrateMesh, 0.25f);
			State.ToDestroy.Add(Crate);
			LogStep(IsValid(Crate) ? TEXT("created") : TEXT("skipped"), TEXT("supply_crate"), Crate, NowSeconds);
		}
		else
		{
			LogStep(TEXT("skipped"), TEXT("supply_crate"), nullptr, NowSeconds, TEXT("no_mesh"));
		}
		// A parachuted crate, as UGA_ResourceDrop releases one from its aircraft: it falls, lands, leaves a
		// supply crate and destroys itself.
		AParachutedResourcePayload* const Payload = CrateMesh != nullptr ? World.SpawnActor<AParachutedResourcePayload>() : nullptr;
		if (IsValid(Payload))
		{
			FResourceDropSettings DropSettings;
			DropSettings.PayloadKind = EResourceDropPayloadKind::Pickup;
			DropSettings.FallSettings.FallingMesh = CrateMesh;
			DropSettings.FallSettings.FallingMeshScale = 0.25f;
			DropSettings.FallSettings.ParachuteMesh = CrateMesh;
			DropSettings.FallSettings.ParachuteScale = 0.5f;
			const FVector DropGround = NextGround();
			Payload->StartFall(DropGround + FVector(0.0, 0.0, ParachuteReleaseHeightCm), DropGround,
			                   ASupplyCratePickup::StaticClass(), DropSettings);
		}
		LogStep(IsValid(Payload) ? TEXT("created") : TEXT("skipped"), TEXT("parachute_drop"), Payload, NowSeconds,
		        IsValid(Payload) ? TEXT("") : TEXT("no_mesh_or_spawn_failed"));
		// A vehicle of a class the map already uses; killed later.
		const int32 NumBeforeVehicle = State.ToDestroy.Num();
		CreateOwnedUnit(World, State, FindClassInUse<ATankMaster>(World), TEXT("vehicle_to_kill"), NextGround(), NowSeconds);
		if (State.ToDestroy.Num() > NumBeforeVehicle)
		{
			State.VehicleToKill = State.ToDestroy.Pop().Get();
		}
		// Not driven: a dig-in wall (needs a digging vehicle's ability).
		LogStep(TEXT("skipped"), TEXT("dig_in_wall"), nullptr, NowSeconds, TEXT("needs_a_digging_vehicle"));
	}

	void TickHostDrive(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		const double RunSeconds = NowSeconds - State.FirstTickSeconds;
		if (not State.bHasCreated && RunSeconds >= CreateDelaySeconds)
		{
			State.bHasCreated = true;
			CreateAll(World, State, NowSeconds);
		}
		ABuildingExpansion* const Building = State.ExpansionBuiltOverTime.Get();
		if (State.bHasCreated && not State.bHasFinishedExpansion && IsValid(Building))
		{
			const float BuiltSeconds = static_cast<float>(RunSeconds - CreateDelaySeconds);
			if (BuiltSeconds >= ExpansionBuildSeconds)
			{
				State.bHasFinishedExpansion = true;
				Building->FinishFieldDefenseConstruction();
				LogStep(TEXT("finished"), TEXT("expansion_built_over_time"), Building, NowSeconds);
			}
			else
			{
				// As the queue item that builds a field defense does every tick.
				Building->SyncFieldDefenseConstructionProgress(ExpansionBuildSeconds, BuiltSeconds, false);
			}
		}
		if (State.bHasCreated && not State.bHasKilled && RunSeconds >= KillDelaySeconds)
		{
			State.bHasKilled = true;
			if (ATankMaster* const Vehicle = Cast<ATankMaster>(State.VehicleToKill.Get()))
			{
				Vehicle->AddWreckSpawnedHook([](AActor* Wreck)
				{
					LogStep(TEXT("created"), TEXT("vehicle_remnant"), Wreck, FPlatformTime::Seconds());
				});
				LogStep(TEXT("killed"), TEXT("vehicle_to_kill"), Vehicle, NowSeconds);
				FDamageEvent DamageEvent;
				DamageEvent.DamageTypeClass = FRTSWeaponHelpers::GetDamageTypeClass(ERTSDamageType::Kinetic);
				Vehicle->TakeDamage(FatalDamage, DamageEvent, nullptr, nullptr);
			}
		}
		if (State.bHasCreated && not State.bHasDestroyed && RunSeconds >= DestroyDelaySeconds)
		{
			State.bHasDestroyed = true;
			for (const TWeakObjectPtr<AActor>& Entry : State.ToDestroy)
			{
				if (AActor* const Actor = Entry.Get())
				{
					LogStep(TEXT("destroyed"), TEXT("actor"), Actor, NowSeconds);
					Actor->Destroy();
				}
			}
			ABuildingExpansion* const Packed = State.ExpansionBuiltAtOnce.Get();
			if (IsValid(Packed) && FParse::Param(FCommandLine::Get(), PackUpSwitch))
			{
				LogStep(TEXT("pack_up_started"), TEXT("expansion_built_at_once"), Packed, NowSeconds);
				Packed->StartPackUpBuildingExpansion(PackUpSeconds);
			}
		}
	}

	uint32 ShownMeshCrc(const AActor& Actor, const FRTSNetRuntimeActorState& Shown)
	{
		// Mesh names are assets. Component names and registration order may differ on the two machines.
		TArray<FString> Meshes;
		TInlineComponentArray<UStaticMeshComponent*> Components(&Actor);
		for (const UStaticMeshComponent* const Component : Components)
		{
			const UStaticMesh* const Mesh = Component->GetStaticMesh();
			if (IsValid(Mesh) && Component->IsVisible() && not Component->bHiddenInGame)
			{
				Meshes.Add(Mesh->GetPathName());
			}
		}
		Meshes.Sort();
		// The copy stores rise durations separately. Compare the layout and piece states it actually shows.
		TArray<FRTSNetLinePiece> Pieces;
		uint8 Header = 0;
		uint32 PieceCrc = 0;
		if (FRTSNetLinePieceWire::TryRead(Shown.Extra.GetData(), Shown.Extra.Num(), Pieces, Header))
		{
			for (FRTSNetLinePiece& Piece : Pieces)
			{
				Piece.RiseDeciSeconds = 0;
			}
			TArray<uint8> Layout;
			FRTSNetLinePieceWire::Write(Pieces, Header, Layout);
			PieceCrc = FCrc::MemCrc32(Layout.GetData(), Layout.Num());
		}
		return FCrc::StrCrc32(*FString::Join(Meshes, TEXT("|")), PieceCrc);
	}

	void LogActorLine(const TCHAR* Side, const double NowSeconds, const AActor& Actor, const uint32 Id,
	                  const ERTSNetRuntimeActorKind Kind, const FRTSNetRuntimeActorState& State)
	{
		const FVector Location = Actor.GetActorLocation();
		FRTSNetRuntimeActorState Shown;
		FRTSNetRuntimeActorKinds::ReadState(Actor, Kind, FRTSNetRuntimeActorReadContext(), Shown);
		if (const URTSComponent* const Component = Actor.FindComponentByClass<URTSComponent>())
		{
			Shown.OwningPlayer = Component->GetOwningPlayer();
		}
		UE_LOG(LogRTSNetSmokeRuntimeActors, Display,
		       TEXT("RTS_NET_SMOKE RTACTOR side=%s lt=%.3f id=%u kind=%d class=%s name=%s x=%.1f y=%.1f z=%.1f yaw=%.1f "
			       "told_x=%d told_y=%d told_z=%d owner=%d status=%d progress=%d level=%d hidden=%d moving=%d extra=%d "
			       "extra_crc=%08x actor_hidden=%d ticking=%d actor_owner=%d actor_status=%d actor_progress=%d "
			       "actor_level=%d actor_looks=%08x actor_scale=%d,%d,%d"),
		       Side, NowSeconds, Id, static_cast<int32>(Kind), *Actor.GetClass()->GetName(), *Actor.GetName(), Location.X,
		       Location.Y, Location.Z, Actor.GetActorRotation().Yaw, State.LocationCm.X, State.LocationCm.Y, State.LocationCm.Z,
		       static_cast<int32>(State.OwningPlayer), static_cast<int32>(State.Status), static_cast<int32>(State.Progress),
		       static_cast<int32>(State.LevelPlusOne), State.bIsHidden ? 1 : 0, State.bIsMoving ? 1 : 0, State.Extra.Num(),
		       FCrc::MemCrc32(State.Extra.GetData(), State.Extra.Num()), Actor.IsHidden() ? 1 : 0,
		       Actor.IsActorTickEnabled() ? 1 : 0, Shown.OwningPlayer, Shown.Status, Shown.Progress,
		       Shown.LevelPlusOne, ShownMeshCrc(Actor, Shown), Shown.ScaleMilli.X, Shown.ScaleMilli.Y, Shown.ScaleMilli.Z);
	}

	void MeasurePeak(UWorld& World, FDriveState& State, const double NowSeconds)
	{
		const ARTSNetStateChannel* const Channel = FindChannel(World, true);
		if (Channel == nullptr)
		{
			return;
		}
		const int64 Total = Channel->GetRuntimeActorFeed().GetStats().BodyBytes;
		constexpr double WindowSeconds = 1.0;
		int32 Expired = 0;
		while (State.ByteSamples.IsValidIndex(Expired) && State.ByteSamples[Expired].Key <= NowSeconds - WindowSeconds)
		{
			State.ExpiredBytes = State.ByteSamples[Expired++].Value;
		}
		State.ByteSamples.RemoveAt(0, Expired, EAllowShrinking::No);
		const int64 Previous = State.ByteSamples.IsEmpty() ? State.ExpiredBytes : State.ByteSamples.Last().Value;
		if (Total != Previous)
		{
			State.ByteSamples.Emplace(NowSeconds, Total);
			State.PeakSecondBytes = FMath::Max(State.PeakSecondBytes, Total - State.ExpiredBytes);
		}
	}

	void LogHostLines(UWorld& World, const double NowSeconds, const int64 PeakSecondBytes)
	{
		const FRTSNetHostRuntimeActors* const Watch = FRTSNetHostRuntimeActors::Find(&World);
		if (Watch == nullptr)
		{
			return;
		}
		const FRTSNetRuntimeActorLedger& Ledger = Watch->GetLedger();
		const FRTSNetHostRuntimeActorStats& Stats = Watch->GetStats();
		const FRTSNetRuntimeActorLedgerStats& LedgerStats = Ledger.GetStats();
		const ARTSNetStateChannel* const Channel = FindChannel(World, true);
		const FRTSNetRuntimeActorFeedStats FeedStats = Channel != nullptr ? Channel->GetRuntimeActorFeed().GetStats() : FRTSNetRuntimeActorFeedStats();
		UE_LOG(LogRTSNetSmokeRuntimeActors, Display,
		       TEXT("RTS_NET_SMOKE RTACTORS side=host lt=%.3f tracked=%d entries=%d changes=%d paths=%d added=%lld "
			       "removed=%lld state_changes=%lld owner_changes=%lld spawns_of_told_classes=%lld reads=%lld "
			       "timed_reads=%lld notes=%lld gone_before_read=%lld owners_not_told_for_level=%lld class_records=%lld "
			       "spawned_records=%lld state_records=%lld removed_records=%lld owner_records=%lld never_told=%lld "
			       "body_bytes=%lld feed_present=%d paths_refused=%lld peak_second_bytes=%lld"),
		       NowSeconds, Watch->GetNumTracked(), Ledger.GetNumEntries(), Ledger.GetNumChanges(), Ledger.GetNumClasses(),
		       LedgerStats.ActorsAdded, LedgerStats.ActorsRemoved, LedgerStats.StateChanges, LedgerStats.MapActorOwnerChanges,
		       Stats.SpawnsOfToldClasses, Stats.ActorsRead, Stats.TimedReads, Stats.Notes, Stats.GoneBeforeRead,
		       Stats.OwnersNotToldForLevel, FeedStats.ClassRecords, FeedStats.SpawnedRecords, FeedStats.StateRecords,
		       FeedStats.RemovedRecords, FeedStats.MapActorOwnerRecords, FeedStats.NeverTold, FeedStats.BodyBytes, Channel != nullptr ? 1 : 0,
		       FeedStats.PathsRefused, PeakSecondBytes);
		Watch->ForEachTracked([&Ledger, NowSeconds](const AActor& Actor, const uint32 Id, const ERTSNetRuntimeActorKind Kind)
		{
			if (const FRTSNetRuntimeActorLedger::FEntry* const Entry = Ledger.Find(Id))
			{
				LogActorLine(TEXT("host"), NowSeconds, Actor, Id, Kind, Entry->State);
			}
		});
	}

	void LogClientLines(UWorld& World, const double NowSeconds)
	{
		const ARTSNetStateChannel* const Channel = FindChannel(World, false);
		if (Channel == nullptr)
		{
			return;
		}
		const FRTSNetClientWorld& ClientWorld = Channel->GetClientWorld();
		const FRTSNetClientRuntimeActors& Copies = ClientWorld.GetRuntimeActors();
		const FRTSNetClientRuntimeActorStats& Stats = Copies.GetStats();
		int32 NumCopiesTicking = 0;
		Copies.ForEachCopy([&NumCopiesTicking](const AActor& Copy, uint32, ERTSNetRuntimeActorKind, const FRTSNetRuntimeActorState&)
		{
			NumCopiesTicking += Copy.IsActorTickEnabled() ? 1 : 0;
		});
		UE_LOG(LogRTSNetSmokeRuntimeActors, Display,
		       TEXT("RTS_NET_SMOKE RTACTORS side=client lt=%.3f copies=%d busy=%d records_applied=%lld records_refused=%lld "
			       "records_unreadable=%lld paths_told=%lld path_loads=%lld spawned=%lld removed=%lld "
			       "removed_before_spawn=%lld states_applied=%lld spawns_given_up=%lld longest_spawn_wait_ms=%.1f "
			       "owners_applied=%lld owners_not_found=%lld copies_ticking=%d paths_refused=%lld spawned_by_copy_code=%d"),
		       NowSeconds, Copies.GetNumCopies(), Copies.GetNumBusy(), Stats.RecordsApplied, Stats.RecordsRefused,
		       ClientWorld.GetStats().RuntimeActorRecordsUnreadable, Stats.PathsTold, Stats.PathLoadsRequested, Stats.CopiesSpawned,
		       Stats.CopiesRemoved, Stats.RemovedBeforeSpawn, Stats.StatesApplied, Stats.SpawnsGivenUp,
		       Stats.LongestSpawnWaitSeconds * 1000.0, ClientWorld.GetStats().MapActorOwnersApplied,
		       ClientWorld.GetStats().MapActorOwnersNotFound, NumCopiesTicking, Stats.PathsRefused,
		       FRTSNetSmokeCopyScope::Count(World));
		Copies.ForEachCopy([NowSeconds](const AActor& Copy, const uint32 Id, const ERTSNetRuntimeActorKind Kind,
		                                const FRTSNetRuntimeActorState& State)
		{
			LogActorLine(TEXT("client"), NowSeconds, Copy, Id, Kind, State);
		});
	}
}

void RTSNetSmoke::TickRuntimeActorsDrive(UWorld* World, const bool bIsHost, const double NowSeconds)
{
	using namespace RTSNetSmokeRuntimeActorsDrivePrivate;
	if (not IsValid(World))
	{
		return;
	}
	FDriveState& State = GetState(*World, NowSeconds);
	static const bool bDrives = FParse::Param(FCommandLine::Get(), DriveSwitch);
	if (bIsHost && bDrives)
	{
		TickHostDrive(*World, State, NowSeconds);
	}
	if (bIsHost && bDrives)
	{
		MeasurePeak(*World, State, NowSeconds);
	}
	if (NowSeconds - State.LastLineSeconds < LineIntervalSeconds)
	{
		return;
	}
	State.LastLineSeconds = NowSeconds;
	if (bIsHost)
	{
		LogHostLines(*World, NowSeconds, State.PeakSecondBytes);
		return;
	}
	LogClientLines(*World, NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
