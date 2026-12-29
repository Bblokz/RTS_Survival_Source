// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertUnits.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "AI/Navigation/NavigationTypes.h"
#include "Algo/Transform.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "EngineUtils.h"
#include "Misc/App.h"
#include "NavigationData.h"
#include "UObject/UObjectIterator.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSiteChecks.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSupplyCaptureComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertColumnRules.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertEnemyRules.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSTargetAcquisition.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/UnitData/VehicleData.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace VelbertUnitsMeantPrivate
{
	// With these orders the player picks a place, not a unit; what comes down on the column then was his act, when he aimed there.
	const TArray<EAbilityID> PlacesHeChooses = {EAbilityID::IdAttackGround, EAbilityID::IdThrowGrenade, EAbilityID::IdAimAbility};

	/** @return The places of all orders of the kind that runs now. The queue shows its places to nobody; reading them needs no change of it. */
	TArray<FVector> GetChosenPlaces(ICommands& Commands)
	{
		static const FStructProperty* const Queue = FindFProperty<FStructProperty>(UCommandData::StaticClass(), TEXT("M_TCommands"));
		UCommandData* const Data = Commands.GetIsValidCommandData();
		TArray<FVector> Places;
		if (Queue == nullptr || Queue->Struct != FQueueCommand::StaticStruct() || not IsValid(Data))
		{
			return Places;
		}
		const EAbilityID Active = Commands.GetActiveCommandID();
		for (int32 Index = 0; Index < Queue->ArrayDim; ++Index)
		{
			const FQueueCommand* const Order = Queue->ContainerPtrToValuePtr<FQueueCommand>(Data, Index);
			if (Order->CommandType == Active)
			{
				Places.Add(Order->TargetLocation);
			}
		}
		return Places;
	}

	double GetSplash(const TArray<UWeaponState*>& Weapons)
	{
		double Most = 0.0;
		for (const UWeaponState* const Weapon : Weapons)
		{
			Most = IsValid(Weapon) ? FMath::Max(Most, static_cast<double>(Weapon->GetRawWeaponData().ShrapnelRange)) : Most;
		}
		return Most;
	}

	/** @return How far the biggest blast of the unit reaches, in cm. */
	double GetBiggestSplash(AActor& Unit)
	{
		double Most = 0.0;
		for (ACPPTurretsMaster* const Turret : VelbertUnits::GetTurrets(Unit))
		{
			Most = FMath::Max(Most, GetSplash(Turret->GetWeapons()));
		}
		TArray<UHullWeaponComponent*> HullGuns;
		Unit.GetComponents(HullGuns);
		for (UHullWeaponComponent* const Gun : HullGuns)
		{
			Most = FMath::Max(Most, GetSplash(Gun->GetWeapons()));
		}
		TArray<UAimAbilityComponent*> Abilities;
		Unit.GetComponents(Abilities);
		for (const UAimAbilityComponent* const Ability : Abilities)
		{
			Most = FMath::Max(Most, static_cast<double>(Ability->GetAimAbilityRadius()));
		}
		return Most;
	}

	/** @return Where the player lets this unit fire or throw; empty when he chose no place. */
	TArray<FVector> FindAims(AActor& Unit, ICommands& Commands)
	{
		if (PlacesHeChooses.Contains(Commands.GetActiveCommandID()))
		{
			return GetChosenPlaces(Commands);
		}
		TArray<FVector> Places;
		if (Commands.GetActiveCommandID() != EAbilityID::IdFireRockets)
		{
			return Places;
		}
		// This order has no place of its own: the rockets go where the turret aims.
		for (ACPPTurretsMaster* const Turret : VelbertUnits::GetTurrets(Unit))
		{
			if (const AActor* const Target = Turret->GetCurrentTargetActor(); IsValid(Target))
			{
				Places.Add(Target->GetActorLocation());
			}
		}
		return Places;
	}

	bool GetIsAimedAt(AActor& Unit, ICommands& Commands, const TArray<FVector>& Vehicles)
	{
		const TArray<FVector> Aims = FindAims(Unit, Commands);
		const double Splash = Aims.IsEmpty() ? 0.0 : GetBiggestSplash(Unit);
		return Aims.ContainsByPredicate([&Vehicles, Splash](const FVector& Aim)
		{
			return VelbertColumnRules::GetIsAimedAtColumn(Aim, Vehicles, Splash);
		});
	}

	bool GetIsMineBefore(const AFieldMine& Mine, const TArray<AActor*>& Vehicles)
	{
		constexpr double BeforeCm = 1200.0;
		const URTSComponent* const Identity = Mine.FindComponentByClass<URTSComponent>();
		return IsValid(Identity) && Identity->GetOwningPlayer() == RTSPlayers::HumanPlayer && Vehicles.ContainsByPredicate([&Mine](const AActor* const Vehicle)
		{
			return IsValid(Vehicle) && FVector::Dist2D(Vehicle->GetActorLocation(), Mine.GetActorLocation()) <= BeforeCm;
		});
	}
}

namespace VelbertUnitsPrivate
{
	const FVector NavExtent(600.0, 600.0, 2000.0);
	constexpr double LiftCm = 50.0;
	constexpr int32 Shield = 2;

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
		const FVector Start = VelbertUnits::Project(Context, Place);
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
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT soldier %s of %s stood off the ground at %s, now %s"), *Soldier.GetName(),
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

void VelbertUnits::RequestShield(const AVelbertDirector& Director, UObject& Owner, const FEnemyPlacementUnit& Unit,
                                 const FVector& Place, const float Yaw, FOnArrived OnArrived)
{
	using namespace VelbertUnitsPrivate;
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&Director);
	if (not IsValid(Spawner) || not Unit.GetIsSet())
	{
		RTSFunctionLibrary::ReportError(TEXT("Velbert: a Shield unit cannot come; no spawner or no unit type."));
		OnArrived(nullptr);
		return;
	}
	const AEnemyController* const Enemy = Director.GetEnemy();
	const int32 OwnerOverride = IsValid(Enemy) ? Enemy->GetSpawnOwnerOverride() : INDEX_NONE;
	constexpr int32 NoId = 0;
	const bool bIsStarted = Spawner->AsyncSpawnOptionForPlayer(
		Shield, Unit.ToTrainingOption(), Place + FVector(0.0, 0.0, LiftCm), &Owner, NoId,
		[OnArrived](const FTrainingOption&, AActor* const Made, int32) { OnArrived(Made); },
		FRotator(0.0, Yaw, 0.0), OwnerOverride);
	if (not bIsStarted)
	{
		OnArrived(nullptr);
	}
}

void VelbertUnits::RequestClass(UObject& Owner, const TSoftClassPtr<AActor>& Class, const FTransform& Transform,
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
			OnArrived(IsValid(World) ? VelbertUnitsPrivate::SpawnClass(*World, Class.Get(), Transform, Player) : nullptr);
		});
	const TSharedPtr<FStreamableHandle> Handle =
		UAssetManager::GetStreamableManager().RequestAsyncLoad(Class.ToSoftObjectPath(), OnLoaded);
	if (not Handle.IsValid())
	{
		OnArrived(nullptr);
	}
}

bool VelbertUnits::GetIsLiving(AActor* const Unit)
{
	return RTSFunctionLibrary::RTSIsValid(Unit);
}

void VelbertUnits::HideUntilSeen(const UWorld& World)
{
	for (TObjectIterator<UFowComp> It; It; ++It)
	{
		AActor* const Unit = It->GetOwner();
		const URTSComponent* const Identity = It->GetWorld() == &World && IsValid(Unit)
			? Unit->FindComponentByClass<URTSComponent>() : nullptr;
		if (IsValid(Identity) && Identity->GetOwningPlayer() == VelbertUnitsPrivate::Shield)
		{
			HideUntilSeen(*Unit);
		}
	}
}

void VelbertUnits::HideUntilSeen(AActor& Unit)
{
	UFowComp* const Fog = Unit.FindComponentByClass<UFowComp>();
	if (FApp::CanEverRender() && IsValid(Fog) && not Fog->Retired())
	{
		// Does nothing for a unit that the fog knows already.
		Fog->StartFowNowHiddenUntilSeen();
	}
}

void VelbertUnits::SetInMapPicture(const UWorld& World, const bool bIsIn)
{
	if (not FApp::CanEverRender())
	{
		return;
	}
	for (TObjectIterator<URTSComponent> It; It; ++It)
	{
		const AActor* const Unit = It->GetOwner();
		if (It->GetWorld() != &World || not IsValid(Unit) || It->GetOwningPlayer() != VelbertUnitsPrivate::Shield)
		{
			continue;
		}
		// The gun of a pit is an actor of its own.
		TArray<AActor*> Actors;
		constexpr bool bEmptiesList = true;
		constexpr bool bTakesTheirsToo = true;
		Unit->GetAttachedActors(Actors, bEmptiesList, bTakesTheirsToo);
		VelbertUnitsPrivate::SetPartsInMapPicture(*Unit, bIsIn);
		for (const AActor* const Attached : Actors)
		{
			VelbertUnitsPrivate::SetPartsInMapPicture(*Attached, bIsIn);
		}
	}
}

bool VelbertUnits::GetIsReady(AActor& Unit)
{
	const ASquadController* const Squad = Cast<ASquadController>(&Unit);
	return not Squad || Squad->GetIsSquadFullyLoadedAndInitialized();
}

bool VelbertUnits::GetIsFighting(const AActor& Unit)
{
	const URTSComponent* const Identity = Unit.FindComponentByClass<URTSComponent>();
	return IsValid(Identity) && Identity->GetIsUnitInCombat();
}

bool VelbertUnits::GetIsIdle(AActor& Unit)
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	return Commands && Commands->GetIsUnitIdle();
}

bool VelbertUnits::GetIsDugIn(AActor& Unit)
{
	const UDigInComponent* const Wall = Unit.FindComponentByClass<UDigInComponent>();
	return IsValid(Wall) && Wall->GetIsDiggingInOrDugIn();
}

double VelbertUnits::GetFacing(AActor& Unit)
{
	const ATeamWeaponController* const Crew = Cast<ATeamWeaponController>(&Unit);
	const ATeamWeapon* const Gun = Crew ? Crew->GetControlledTeamWeaponNoReport() : nullptr;
	return IsValid(Gun) ? Gun->GetActorRotation().Yaw : Unit.GetActorRotation().Yaw;
}

FVector VelbertUnits::Project(const UObject& Context, const FVector& Place)
{
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Context.GetWorld());
	FNavLocation Found;
	const bool bIsFound = IsValid(Navigation)
		&& Navigation->ProjectPointToNavigation(Place, Found, VelbertUnitsPrivate::NavExtent);
	return bIsFound ? Found.Location : Place;
}

bool VelbertUnits::GetIsGroundUnfinished(const UObject& Context)
{
	// Later builds are single tiles around new buildings; nobody waits for those.
	constexpr double LongestBuildSeconds = 20.0;
	UWorld* const World = Context.GetWorld();
	UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	return IsValid(Navigation) && World->GetTimeSeconds() < LongestBuildSeconds && Navigation->IsNavigationBuildInProgress();
}

FVector VelbertUnits::FindRoom(const UObject& Context, const FVector& Place)
{
	return VelbertUnitsPrivate::FindFreePlace(Context, Place, VelbertUnitsPrivate::RoomCm);
}

FVector VelbertUnits::FindGunRoom(const UObject& Context, const FVector& Place)
{
	return VelbertUnitsPrivate::FindFreePlace(Context, Place, VelbertUnitsPrivate::GunRoomCm);
}

FVector VelbertUnits::FindRoomWithWay(const UObject& Context, const FVector& Place, const FVector& Reach)
{
	const FVector Goal = FindRoom(Context, Reach);
	const FVector Found = FindRoom(Context, Place);
	return VelbertUnitsPrivate::GetIsReachable(Context, Found, Goal) ? Found : Goal;
}

void VelbertUnits::PutOnWalkableGround(AActor& Unit)
{
	PutOnWalkableGround(Unit, Unit.GetActorLocation());
}

void VelbertUnits::PutOnWalkableGround(AActor& Unit, const FVector& Reach)
{
	ASquadController* const Squad = Cast<ASquadController>(&Unit);
	// The crew of a gun stands where its gun needs it.
	if (not Squad || Squad->IsA<ATeamWeaponController>())
	{
		return;
	}
	VelbertUnitsPrivate::WhenLoaded(*Squad, [Reach](ASquadController& Loaded)
	{
		VelbertUnitsPrivate::GroundSoldiers(Loaded, FindRoomWithWay(Loaded, Loaded.GetActorLocation(), Reach));
	});
}

FVector VelbertUnits::GetMarchPlace(AActor& Unit)
{
	ASquadController* const Squad = Cast<ASquadController>(&Unit);
	if (not IsValid(Squad))
	{
		return SkirmishUnitOrders::GetUnitLocation(Unit);
	}
	TArray<FVector> Places;
	Algo::Transform(Squad->GetSquadUnitsChecked(), Places, [](const ASquadUnit* const Soldier) { return Soldier->GetActorLocation(); });
	const int32 Middle = VelbertEnemyRules::FindMostCentral(Places);
	return Middle == INDEX_NONE ? SkirmishUnitOrders::GetUnitLocation(Unit) : Places[Middle];
}

void VelbertUnits::BringStragglers(AActor& Unit, const FVector& Goal, const double FarCm)
{
	ASquadController* const Squad = Cast<ASquadController>(&Unit);
	if (not IsValid(Squad))
	{
		return;
	}
	const FVector Middle = GetMarchPlace(Unit);
	const FVector Ground = Project(Unit, Goal);
	for (ASquadUnit* const Soldier : Squad->GetSquadUnitsChecked())
	{
		const double Away = FVector::Dist2D(Soldier->GetActorLocation(), Middle);
		if (Away <= FarCm)
		{
			continue;
		}
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT straggler unit=%s soldier=%s away_m=%.0f at=%s"), *Unit.GetName(),
		       *Soldier->GetName(), Away / 100.0, *Soldier->GetActorLocation().ToCompactString());
		Soldier->ExecuteMoveToSelfPathFinding(Ground, EAbilityID::IdMove);
	}
}

void VelbertUnits::TakeForMission(AActor& Unit)
{
	Unit.Tags.AddUnique(SkirmishSupplyCapture::CapturerTag);
	VelbertUnitsPrivate::HideUntilSeen(Unit);
	if (ASquadController* const Squad = Cast<ASquadController>(&Unit))
	{
		VelbertUnitsPrivate::WhenLoaded(*Squad, [](ASquadController& Loaded) { VelbertUnitsPrivate::HideUntilSeen(Loaded); });
	}
}

void VelbertUnits::SetStance(AActor& Unit, const bool bGoesAfterEnemies)
{
	if (URTSTargetAcquisition* const Acquisition = Unit.FindComponentByClass<URTSTargetAcquisition>())
	{
		Acquisition->SetEngagementStance(bGoesAfterEnemies
			? ERTSAggroBehaviour::Stance_Aggressive : ERTSAggroBehaviour::Stance_HoldPosition);
	}
}

void VelbertUnits::KeepFromPlayer(AActor& Unit)
{
	ACPPController* const Controller = FRTS_Statics::GetRTSController(&Unit);
	if (ASquadController* const Squad = Cast<ASquadController>(&Unit))
	{
		VelbertUnitsPrivate::KeepSquadFromPlayer(*Squad, Controller);
		return;
	}
	const bool bIsSelected = VelbertUnitsPrivate::MakeUnselectable(Unit.FindComponentByClass<USelectionComponent>());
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

void VelbertUnits::SetLeftAlone(AActor& Unit, const bool bIsLeftAlone)
{
	ATankMaster* const Tank = Cast<ATankMaster>(&Unit);
	const URTSComponent* const Identity = Unit.FindComponentByClass<URTSComponent>();
	UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Unit);
	if (not RTSFunctionLibrary::RTSIsValid(Tank) || not IsValid(Identity) || not IsValid(Manager))
	{
		return;
	}
	if (bIsLeftAlone)
	{
		Manager->RemoveTankForPlayer(Tank, Identity->GetOwningPlayer());
		return;
	}
	Manager->AddTankForPlayer(Tank, Identity->GetOwningPlayer());
}

void VelbertUnits::SetWeaponsLocked(AActor& Unit, UObject& Source, const bool bIsLocked)
{
	ATankMaster* const Tank = Cast<ATankMaster>(&Unit);
	if (not Tank)
	{
		return;
	}
	if (bIsLocked)
	{
		Tank->AcquireMountedWeaponLock(&Source);
		return;
	}
	constexpr bool bUseLastTarget = false;
	Tank->ReleaseMountedWeaponLock(&Source, bUseLastTarget);
}

void VelbertUnits::SetTopSpeed(AActor& Unit, UObject& Source, const float Cms)
{
	ATankMaster* const Tank = Cast<ATankMaster>(&Unit);
	URTSComponent* const Identity = Unit.FindComponentByClass<URTSComponent>();
	if (not Tank || not IsValid(Identity))
	{
		return;
	}
	const float OwnKmh = URTSBlueprintFunctionLibrary::BP_GetTankDataOfPlayer(
		Identity->GetOwningPlayer(), Identity->GetSubtypeAsTankSubtype(), Tank).VehicleMaxSpeedKmh;
	if (Cms <= 0.f || OwnKmh <= 0.f)
	{
		Tank->ClearMobilityRestriction(&Source);
		return;
	}
	constexpr float CmsPerKmh = 100000.f / 3600.f;
	constexpr float FullTurn = 1.f;
	Tank->SetMobilityRestriction(&Source, Cms / (OwnKmh * CmsPerKmh), FullTurn);
}

void VelbertUnits::PlaceVehicle(AActor& Unit, const FVector& Ground, const float Yaw)
{
	if (ICommands* const Commands = Cast<ICommands>(&Unit))
	{
		(void)Commands->StopCommand();
	}
	Unit.SetActorLocationAndRotation(Ground + FVector(0.0, 0.0, VelbertUnitsPrivate::LiftCm), FRotator(0.0, Yaw, 0.0), false, nullptr,
	                                 ETeleportType::TeleportPhysics);
}

bool VelbertUnits::GetIsSeenByPlayer(AActor& Unit)
{
	ASquadController* const Squad = Cast<ASquadController>(&Unit);
	if (not Squad)
	{
		return not Unit.IsHidden();
	}
	return Squad->GetSquadUnitsChecked().ContainsByPredicate(
		[](const ASquadUnit* const Soldier) { return IsValid(Soldier) && not Soldier->IsHidden(); });
}

float VelbertUnits::GetHealthShare(const AActor& Unit)
{
	const UHealthComponent* const Health = Unit.FindComponentByClass<UHealthComponent>();
	return IsValid(Health) && Health->GetMaxHealth() > 0.f ? Health->GetHealthPercentage() : 1.f;
}

void VelbertUnits::SetHarmless(const AActor& Unit, const bool bIsHarmless, TOptional<float>& KeptShare)
{
	// Not zero: the component refuses that.
	constexpr float NoDamage = 0.000001f;
	UHealthComponent* const Health = Unit.FindComponentByClass<UHealthComponent>();
	if (not IsValid(Health))
	{
		return;
	}
	if (bIsHarmless && Health->GetDamageReductionMultiplier() > NoDamage)
	{
		KeptShare = Health->GetDamageReductionMultiplier();
		Health->SetDamageReductionMultiplier(NoDamage);
	}
	if (not bIsHarmless && KeptShare.IsSet())
	{
		Health->SetDamageReductionMultiplier(KeptShare.GetValue());
		KeptShare.Reset();
	}
}

const AActor* VelbertUnits::FindWhoMeans(const UGameUnitManager& Manager, const TArray<AActor*>& Vehicles)
{
	using namespace VelbertUnitsMeantPrivate;
	TArray<FVector> Places;
	Algo::Transform(Vehicles, Places, [](const AActor* const Vehicle) { return Vehicle->GetActorLocation(); });
	for (AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(Manager, RTSPlayers::HumanPlayer))
	{
		ICommands* const Commands = Cast<ICommands>(Unit);
		if (Commands && (Vehicles.Contains(Commands->GetActiveCommandTargetActor()) || GetIsAimedAt(*Unit, *Commands, Places)))
		{
			return Unit;
		}
	}
	for (TActorIterator<AFieldMine> Mine(Manager.GetWorld()); Mine; ++Mine)
	{
		if (GetIsMineBefore(**Mine, Vehicles))
		{
			return *Mine;
		}
	}
	return nullptr;
}

void VelbertUnits::Hurt(AActor& Unit, const float Share)
{
	const UHealthComponent* const Health = Unit.FindComponentByClass<UHealthComponent>();
	if (not IsValid(Health))
	{
		return;
	}
	(void)Unit.TakeDamage(Health->GetMaxHealth() * Share, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic),
	                      nullptr, nullptr);
}

void VelbertUnits::ShowToShield(AActor& Building)
{
	Building.Tags.AddUnique(DeveloperSettings::GamePlay::FoW::TagUnitInEnemyVision);
}

bool VelbertUnits::GetHasWay(const UObject& Context, const FVector& From, const FVector& To)
{
	UWorld* const World = Context.GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	bool bIsPartial = true;
	const TArray<FVector> Way = SkirmishSiteChecks::FindStagedPath(*World, SkirmishSiteChecks::FindAttackNavData(*World), From, To,
	                                                               bIsPartial);
	return not Way.IsEmpty() && not bIsPartial;
}

void VelbertUnits::Remove(AActor& Unit)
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

TArray<ACPPTurretsMaster*> VelbertUnits::GetTurrets(AActor& Unit)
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
