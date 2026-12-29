// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawUnits.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "AI/Navigation/NavigationTypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Misc/App.h"
#include "NavigationData.h"
#include "UObject/UObjectIterator.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSupplyCaptureComponent.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSTargetAcquisition.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace WarsawUnitsPrivate
{
	const FVector NavExtent(600.0, 600.0, 2000.0);
	constexpr double LiftCm = 50.0;
	constexpr int32 Harvest = 2;

	// A soldier this close to the navmesh can walk; the height covers his capsule and a slope.
	const FVector SoldierExtent(40.0, 40.0, 250.0);
	const FVector SearchExtent(1000.0, 1000.0, 400.0);
	// Soldiers of a squad appear up to 2.8 m around it, and the guards of a gun stand 3.5 m behind it.
	constexpr double RoomCm = 380.0;
	constexpr double GunRoomCm = 750.0;
	constexpr double RoomRingCm = 200.0;
	constexpr int32 RoomRings = 5;
	constexpr int32 RoomWays = 8;

	bool TryProjectClose(const UObject& Context, const FVector& Place, const FVector& Extent, FNavLocation& OutFound)
	{
		const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Context.GetWorld());
		return IsValid(Navigation) && Navigation->ProjectPointToNavigation(Place, OutFound, Extent);
	}

	FVector GetWay(const int32 Way)
	{
		constexpr double FullTurn = 360.0;
		return FRotator(0.0, FullTurn / RoomWays * Way, 0.0).Vector();
	}

	/** @return How many of the eight directions can be walked for the length of the room. */
	int32 CountFreeWays(const UObject& Context, const FVector& Place, const double FreeCm)
	{
		int32 Free = 0;
		for (int32 Way = 0; Way < RoomWays; ++Way)
		{
			FVector Hit;
			const bool bIsBlocked = UNavigationSystemV1::NavigationRaycast(
				Context.GetWorld(), Place, Place + GetWay(Way) * FreeCm, Hit);
			Free += bIsBlocked ? 0 : 1;
		}
		return Free;
	}

	bool GetIsReachable(const UObject& Context, const FVector& From, const FVector& To)
	{
		const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Context.GetWorld());
		const ANavigationData* const Data = IsValid(Navigation) ? Navigation->GetDefaultNavDataInstance() : nullptr;
		if (not IsValid(Data))
		{
			return false;
		}
		FPathFindingQuery Query(&Context, *Data, From, To);
		Query.SetAllowPartialPaths(false);
		return Navigation->TestPathSync(Query);
	}

	/** @return The nearest place with the most free ways of this length around it. */
	FVector FindFreePlace(const UObject& Context, const FVector& Place, const double FreeCm)
	{
		const FVector Start = WarsawUnits::Project(Context, Place);
		FVector Best = Start;
		int32 MostWays = CountFreeWays(Context, Start, FreeCm);
		for (int32 Try = 0; Try < RoomRings * RoomWays && MostWays < RoomWays; ++Try)
		{
			FNavLocation Found;
			const FVector Wanted = Start + GetWay(Try % RoomWays) * RoomRingCm * (Try / RoomWays + 1);
			if (not TryProjectClose(Context, Wanted, SoldierExtent, Found) || not GetIsReachable(Context, Found.Location, Start))
			{
				continue;
			}
			const int32 Ways = CountFreeWays(Context, Found.Location, FreeCm);
			Best = Ways > MostWays ? Found.Location : Best;
			MostWays = FMath::Max(MostWays, Ways);
		}
		return Best;
	}

	void GroundSoldier(const ASquadController& Squad, ASquadUnit& Soldier, const FVector& Centre)
	{
		const FVector Here = Soldier.GetActorLocation();
		FNavLocation Found;
		if (TryProjectClose(Squad, Here, SoldierExtent, Found) && GetIsReachable(Squad, Found.Location, Centre))
		{
			return;
		}
		const bool bIsNear = TryProjectClose(Squad, Here, SearchExtent, Found) && GetIsReachable(Squad, Found.Location, Centre);
		const FVector Ground = bIsNear ? Found.Location : Centre;
		const double HalfHeight = Soldier.GetSimpleCollisionHalfHeight();
		Soldier.SetActorLocation(Ground + FVector(0.0, 0.0, HalfHeight), false, nullptr, ETeleportType::TeleportPhysics);
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW soldier %s of %s stood off the ground at %s, now %s"), *Soldier.GetName(),
		       *Squad.GetName(), *Here.ToCompactString(), *Ground.ToCompactString());
	}

	void GroundSoldiers(ASquadController& Squad, const FVector& Centre)
	{
		for (ASquadUnit* const Soldier : Squad.GetSquadUnitsChecked())
		{
			if (IsValid(Soldier))
			{
				GroundSoldier(Squad, *Soldier, Centre);
			}
		}
	}

	void HideUntilSeen(AActor& Unit)
	{
		TArray<AActor*> Actors = {&Unit};
		if (ASquadController* const Squad = Cast<ASquadController>(&Unit))
		{
			Actors.Append(Squad->GetSquadUnitsChecked());
		}
		for (const AActor* const Actor : Actors)
		{
			if (UFowComp* const Fog = IsValid(Actor) ? Actor->FindComponentByClass<UFowComp>() : nullptr)
			{
				Fog->StartFowNowHiddenUntilSeen();
			}
		}
	}

	void SetPartsInMapPicture(const AActor& Unit, const bool bIsIn)
	{
		TInlineComponentArray<UPrimitiveComponent*> Parts(&Unit);
		for (UPrimitiveComponent* const Part : Parts)
		{
			// Does nothing when it is so already.
			Part->SetHiddenInSceneCapture(not bIsIn);
		}
	}

	/** Soldiers come later than their squad, so what they need is done when all are there. */
	void WhenLoaded(ASquadController& Squad, const TFunction<void(ASquadController&)>& Then)
	{
		if (Squad.GetIsSquadFullyLoadedAndInitialized())
		{
			Then(Squad);
			return;
		}
		Squad.OnSquadFullyLoaded.AddWeakLambda(&Squad, [Then](ASquadController* const Loaded)
		{
			if (IsValid(Loaded))
			{
				Then(*Loaded);
			}
		});
	}

	void GiveSoldiersOwner(ASquadController& Squad, const uint8 Player)
	{
		for (ASquadUnit* const Soldier : Squad.GetSquadUnitsChecked())
		{
			FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner(Soldier, Player);
		}
	}

	AActor* SpawnClass(UWorld& World, UClass* const Class, const FTransform& Transform, const int32 Player)
	{
		if (not IsValid(Class))
		{
			return nullptr;
		}
		const uint8 Owner = static_cast<uint8>(Player);
		AActor* const Unit = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, Class, Transform, Owner);
		if (ASquadController* const Squad = Cast<ASquadController>(Unit))
		{
			WhenLoaded(*Squad, [Owner](ASquadController& Loaded) { GiveSoldiersOwner(Loaded, Owner); });
		}
		return Unit;
	}

	/** @return True when it was selected until now. */
	bool MakeUnselectable(USelectionComponent* const Selection)
	{
		if (not IsValid(Selection))
		{
			return false;
		}
		Selection->SetCanBeSelected(false);
		return Selection->GetIsSelected();
	}

	void KeepSquadFromPlayer(ASquadController& Squad, ACPPController* const Controller)
	{
		if (not Squad.GetIsSquadFullyLoadedAndInitialized())
		{
			return;
		}
		bool bIsSelected = false;
		for (const ASquadUnit* const Soldier : Squad.GetSquadUnitsChecked())
		{
			bIsSelected |= IsValid(Soldier) && MakeUnselectable(Soldier->FindComponentByClass<USelectionComponent>());
		}
		// A click on a soldier does not ask whether it can be selected, so it is taken back here.
		if (bIsSelected && IsValid(Controller))
		{
			Controller->RemoveSquadFromSelectionAndUpdateUI(&Squad);
		}
	}
}

void WarsawUnits::RequestHarvest(const AWarsawDirector& Director, UObject& Owner, const FEnemyPlacementUnit& Unit,
                                 const FVector& Place, const float Yaw, FOnArrived OnArrived)
{
	using namespace WarsawUnitsPrivate;
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&Director);
	if (not IsValid(Spawner) || not Unit.GetIsSet())
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: a Harvest unit cannot come; no spawner or no unit type."));
		OnArrived(nullptr);
		return;
	}
	const AEnemyController* const Enemy = Director.GetEnemy();
	const int32 OwnerOverride = IsValid(Enemy) ? Enemy->GetSpawnOwnerOverride() : INDEX_NONE;
	constexpr int32 NoId = 0;
	const bool bIsStarted = Spawner->AsyncSpawnOptionForPlayer(
		Harvest, Unit.ToTrainingOption(), Place + FVector(0.0, 0.0, LiftCm), &Owner, NoId,
		[OnArrived](const FTrainingOption&, AActor* const Made, int32) { OnArrived(Made); },
		FRotator(0.0, Yaw, 0.0), OwnerOverride);
	if (not bIsStarted)
	{
		OnArrived(nullptr);
	}
}

void WarsawUnits::RequestClass(UObject& Owner, const TSoftClassPtr<AActor>& Class, const FTransform& Transform,
                               const int32 Player, FOnArrived OnArrived)
{
	if (Class.IsNull())
	{
		OnArrived(nullptr);
		return;
	}
	const FStreamableDelegate OnLoaded = FStreamableDelegate::CreateWeakLambda(
		&Owner, [WeakOwner = MakeWeakObjectPtr(&Owner), Class, Transform, Player, OnArrived]()
		{
			UWorld* const World = WeakOwner->GetWorld();
			OnArrived(IsValid(World) ? WarsawUnitsPrivate::SpawnClass(*World, Class.Get(), Transform, Player) : nullptr);
		});
	const TSharedPtr<FStreamableHandle> Handle =
		UAssetManager::GetStreamableManager().RequestAsyncLoad(Class.ToSoftObjectPath(), OnLoaded);
	if (not Handle.IsValid())
	{
		OnArrived(nullptr);
	}
}

bool WarsawUnits::GetIsLiving(AActor* const Unit)
{
	return RTSFunctionLibrary::RTSIsValid(Unit);
}

void WarsawUnits::HideUntilSeen(const UWorld& World)
{
	for (TObjectIterator<UFowComp> It; It; ++It)
	{
		AActor* const Unit = It->GetOwner();
		const URTSComponent* const Identity = It->GetWorld() == &World && IsValid(Unit)
			? Unit->FindComponentByClass<URTSComponent>() : nullptr;
		if (IsValid(Identity) && Identity->GetOwningPlayer() == WarsawUnitsPrivate::Harvest)
		{
			HideUntilSeen(*Unit);
		}
	}
}

void WarsawUnits::HideUntilSeen(AActor& Unit)
{
	UFowComp* const Fog = Unit.FindComponentByClass<UFowComp>();
	if (FApp::CanEverRender() && IsValid(Fog) && not Fog->Retired())
	{
		// Does nothing for a unit that the fog knows already.
		Fog->StartFowNowHiddenUntilSeen();
	}
}

void WarsawUnits::SetInMapPicture(const UWorld& World, const bool bIsIn)
{
	if (not FApp::CanEverRender())
	{
		return;
	}
	for (TObjectIterator<URTSComponent> It; It; ++It)
	{
		const AActor* const Unit = It->GetOwner();
		if (It->GetWorld() != &World || not IsValid(Unit) || It->GetOwningPlayer() != WarsawUnitsPrivate::Harvest)
		{
			continue;
		}
		// The gun of a pit is an actor of its own.
		TArray<AActor*> Actors;
		constexpr bool bEmptiesList = true;
		constexpr bool bTakesTheirsToo = true;
		Unit->GetAttachedActors(Actors, bEmptiesList, bTakesTheirsToo);
		WarsawUnitsPrivate::SetPartsInMapPicture(*Unit, bIsIn);
		for (const AActor* const Attached : Actors)
		{
			WarsawUnitsPrivate::SetPartsInMapPicture(*Attached, bIsIn);
		}
	}
}

bool WarsawUnits::GetIsReady(AActor& Unit)
{
	const ASquadController* const Squad = Cast<ASquadController>(&Unit);
	return not Squad || Squad->GetIsSquadFullyLoadedAndInitialized();
}

bool WarsawUnits::GetIsFighting(const AActor& Unit)
{
	const URTSComponent* const Identity = Unit.FindComponentByClass<URTSComponent>();
	return IsValid(Identity) && Identity->GetIsUnitInCombat();
}

bool WarsawUnits::GetIsIdle(AActor& Unit)
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	return Commands && Commands->GetIsUnitIdle();
}

bool WarsawUnits::GetIsDugIn(AActor& Unit)
{
	const UDigInComponent* const Wall = Unit.FindComponentByClass<UDigInComponent>();
	return IsValid(Wall) && Wall->GetIsDiggingInOrDugIn();
}

double WarsawUnits::GetFacing(AActor& Unit)
{
	const ATeamWeaponController* const Crew = Cast<ATeamWeaponController>(&Unit);
	const ATeamWeapon* const Gun = Crew ? Crew->GetControlledTeamWeaponNoReport() : nullptr;
	return IsValid(Gun) ? Gun->GetActorRotation().Yaw : Unit.GetActorRotation().Yaw;
}

FVector WarsawUnits::Project(const UObject& Context, const FVector& Place)
{
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Context.GetWorld());
	FNavLocation Found;
	const bool bIsFound = IsValid(Navigation)
		&& Navigation->ProjectPointToNavigation(Place, Found, WarsawUnitsPrivate::NavExtent);
	return bIsFound ? Found.Location : Place;
}

bool WarsawUnits::GetIsGroundUnfinished(const UObject& Context)
{
	// Later builds are single tiles around new buildings; nobody waits for those.
	constexpr double LongestBuildSeconds = 20.0;
	UWorld* const World = Context.GetWorld();
	UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	return IsValid(Navigation) && World->GetTimeSeconds() < LongestBuildSeconds && Navigation->IsNavigationBuildInProgress();
}

FVector WarsawUnits::FindRoom(const UObject& Context, const FVector& Place)
{
	return WarsawUnitsPrivate::FindFreePlace(Context, Place, WarsawUnitsPrivate::RoomCm);
}

FVector WarsawUnits::FindGunRoom(const UObject& Context, const FVector& Place)
{
	return WarsawUnitsPrivate::FindFreePlace(Context, Place, WarsawUnitsPrivate::GunRoomCm);
}

FVector WarsawUnits::FindRoomWithWay(const UObject& Context, const FVector& Place, const FVector& Reach)
{
	const FVector Goal = FindRoom(Context, Reach);
	const FVector Found = FindRoom(Context, Place);
	return WarsawUnitsPrivate::GetIsReachable(Context, Found, Goal) ? Found : Goal;
}

void WarsawUnits::PutOnWalkableGround(AActor& Unit)
{
	PutOnWalkableGround(Unit, Unit.GetActorLocation());
}

void WarsawUnits::PutOnWalkableGround(AActor& Unit, const FVector& Reach)
{
	ASquadController* const Squad = Cast<ASquadController>(&Unit);
	// The crew of a gun stands where its gun needs it.
	if (not Squad || Squad->IsA<ATeamWeaponController>())
	{
		return;
	}
	WarsawUnitsPrivate::WhenLoaded(*Squad, [Reach](ASquadController& Loaded)
	{
		WarsawUnitsPrivate::GroundSoldiers(Loaded, FindRoomWithWay(Loaded, Loaded.GetActorLocation(), Reach));
	});
}

void WarsawUnits::TakeForMission(AActor& Unit)
{
	Unit.Tags.AddUnique(SkirmishSupplyCapture::CapturerTag);
	WarsawUnitsPrivate::HideUntilSeen(Unit);
	if (ASquadController* const Squad = Cast<ASquadController>(&Unit))
	{
		WarsawUnitsPrivate::WhenLoaded(*Squad, [](ASquadController& Loaded) { WarsawUnitsPrivate::HideUntilSeen(Loaded); });
	}
}

void WarsawUnits::SetStance(AActor& Unit, const bool bGoesAfterEnemies)
{
	if (URTSTargetAcquisition* const Acquisition = Unit.FindComponentByClass<URTSTargetAcquisition>())
	{
		Acquisition->SetEngagementStance(bGoesAfterEnemies
			? ERTSAggroBehaviour::Stance_Aggressive : ERTSAggroBehaviour::Stance_HoldPosition);
	}
}

void WarsawUnits::KeepFromPlayer(AActor& Unit)
{
	ACPPController* const Controller = FRTS_Statics::GetRTSController(&Unit);
	if (ASquadController* const Squad = Cast<ASquadController>(&Unit))
	{
		WarsawUnitsPrivate::KeepSquadFromPlayer(*Squad, Controller);
		return;
	}
	const bool bIsSelected = WarsawUnitsPrivate::MakeUnselectable(Unit.FindComponentByClass<USelectionComponent>());
	if (not bIsSelected || not IsValid(Controller))
	{
		return;
	}
	if (ASelectablePawnMaster* const Pawn = Cast<ASelectablePawnMaster>(&Unit))
	{
		Controller->RemovePawnFromSelectionAndUpdateUI(Pawn);
		return;
	}
	if (ASelectableActorObjectsMaster* const Building = Cast<ASelectableActorObjectsMaster>(&Unit))
	{
		Controller->RemoveActorFromSelectionAndUpdateUI(Building);
	}
}

void WarsawUnits::Remove(AActor& Unit)
{
	// Only a death takes the wall down by itself.
	if (UDigInComponent* const Wall = Unit.FindComponentByClass<UDigInComponent>())
	{
		Wall->OnOwningUnitDeath();
	}
	ASquadController* const Squad = Cast<ASquadController>(&Unit);
	if (not Squad)
	{
		Unit.Destroy();
		return;
	}
	const ATeamWeaponController* const Crew = Cast<ATeamWeaponController>(Squad);
	ATeamWeapon* const Gun = Crew ? Crew->GetControlledTeamWeaponNoReport() : nullptr;
	const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
	// The squad goes first: a soldier that goes while his squad lives reports a death to it.
	Squad->Destroy();
	for (ASquadUnit* const Soldier : Soldiers)
	{
		if (IsValid(Soldier))
		{
			Soldier->Destroy();
		}
	}
	if (IsValid(Gun))
	{
		Gun->Destroy();
	}
}

TArray<ACPPTurretsMaster*> WarsawUnits::GetTurrets(AActor& Unit)
{
	if (const ABuildingExpansion* const Pit = Cast<ABuildingExpansion>(&Unit))
	{
		return Pit->GetTurrets();
	}
	const ATeamWeaponController* const Crew = Cast<ATeamWeaponController>(&Unit);
	AActor* const Carrier = Crew ? Crew->GetControlledTeamWeaponNoReport() : &Unit;
	TArray<ACPPTurretsMaster*> Turrets;
	if (not IsValid(Carrier))
	{
		return Turrets;
	}
	// A team weapon is a turret itself.
	if (ACPPTurretsMaster* const Bare = Cast<ACPPTurretsMaster>(Carrier))
	{
		Turrets.Add(Bare);
	}
	TArray<AActor*> Attached;
	Carrier->GetAttachedActors(Attached);
	for (AActor* const Actor : Attached)
	{
		if (ACPPTurretsMaster* const Turret = Cast<ACPPTurretsMaster>(Actor))
		{
			Turrets.Add(Turret);
		}
	}
	return Turrets;
}
