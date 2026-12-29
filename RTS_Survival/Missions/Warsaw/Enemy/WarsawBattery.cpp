// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawBattery.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/MasterObjects/ActorObjectsMaster.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawEnemyRules.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawShellMarks.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawUnits.h"
#include "RTS_Survival/Missions/Warsaw/Hud/WarsawScreenPart.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawSitesPart.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace WarsawBatteryPrivate
{
	const FName BatteryName = TEXT("WAR_CitadelBattery");
	// Target points of the Citadel, one in every gun pit.
	const FName GunSpotTag = TEXT("WAR_CIT_GunSpot");
	const FName BatteryPoint = TEXT("battery");
	constexpr int32 Harvest = 2;
	// Tells that the shells come from the ammo dump.
	const FName WarningCue = TEXT("Warsaw_Battery_HowTo");
	// Guns without a spot stand this far round the battery point.
	constexpr double LooseSpreadCm = 1500.0;
	// Machine guns next to the howitzers do not get the long reach.
	constexpr float SmallestGunMm = 70.f;
	// Topped up while the dump stands, so it only has to outlast a few steps.
	constexpr float SupplySeconds = 60.f;
	// The shells scatter on both axes after the gun has checked its aim point.
	constexpr float ScatterCm = UE_SQRT_2 * 100.f * DeveloperSettings::GameBalance::Weapons::ArchProjectileAccuracyMlt;

	/** @return The gun spots of the map, however many there are. Without any: places for LooseCount guns round the battery point. */
	TArray<FTransform> FindGunPlaces(const AWarsawDirector& Director, const int32 LooseCount)
	{
		TArray<const AActor*> Spots;
		for (TActorIterator<AActor> It(Director.GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(GunSpotTag))
			{
				Spots.Add(*It);
			}
		}
		Spots.Sort([](const AActor& First, const AActor& Second) { return First.GetName() < Second.GetName(); });
		TArray<FTransform> Places;
		for (const AActor* const Spot : Spots)
		{
			Places.Emplace(Spot->GetActorRotation(), Spot->GetActorLocation());
		}
		FVector Centre;
		if (not Places.IsEmpty() || not Director.TryGetGround(BatteryPoint, Centre))
		{
			return Places;
		}
		const float* const Yaw = Director.GetLayout().Yaws.Find(BatteryPoint);
		const FRotator Facing(0.0, Yaw ? *Yaw : 0.f, 0.0);
		for (int32 Index = 0; Index < LooseCount; ++Index)
		{
			const FVector Offset = WarsawEnemyRules::GetSpread(Index, LooseCount, LooseSpreadCm);
			Places.Emplace(Facing, WarsawUnits::Project(Director, Centre + Offset));
		}
		return Places;
	}

	bool GetIsAnyAiming(const TArray<AActor*>& Guns)
	{
		for (AActor* const Gun : Guns)
		{
			for (const ACPPTurretsMaster* const Turret : WarsawUnits::GetTurrets(*Gun))
			{
				if (IsValid(Turret) && Turret->GetHasTargetOrGroundOrder())
				{
					return true;
				}
			}
		}
		return false;
	}

	TArray<FVector> FindLivingYards(const AWarsawDirector& Director)
	{
		TArray<FVector> Yards;
		for (int32 Index = 0; Index < FWarsawState::PocketCount; ++Index)
		{
			const FName Tag = UWarsawSitesPart::GetPocketTag(static_cast<EWarsawPocket>(Index));
			const AActor* const Yard = Director.FindTagged(Tag);
			if (IsValid(Yard) && Director.GetState().Pockets[Index].GetIsAlive())
			{
				Yards.Add(Yard->GetActorLocation());
			}
		}
		return Yards;
	}
}

void AWarsawBattery::SetUp(const AWarsawDirector& Director)
{
	const FWarsawWorldNumbers& World = Director.GetTuning().World;
	const FWarsawFighterNumbers& Fighters = Director.GetTuning().Fighters;
	M_RangeCm = World.BatteryRange;
	M_YardRadiusCm = World.BatteryYardRadius + WarsawBatteryPrivate::ScatterCm;
	BatteryId = WarsawBatteryPrivate::BatteryName;
	// The crew names its guns itself; other Harvest pits near the Citadel do not belong to it.
	Pits.bAutoCollectPits = false;
	Pits.MinimumCalibreMm = WarsawBatteryPrivate::SmallestGunMm;
	Supply.MaxSuppliedSeconds = WarsawBatteryPrivate::SupplySeconds;
	Supply.SuppliedRangeCm = World.BatteryRange;
	Barrage.BarrageIntervalSeconds = Fighters.BatteryVolleySeconds;
	Barrage.AimSpreadRadiusCm = Fighters.BatterySpread;
	Barrage.bOnlyVisibleTargets = Fighters.bBatteryNeedsVision;
	TruckDetection.bAutoDetectAmmoTrucks = false;
}

void AWarsawBattery::StepBattery(const TArray<AActor*>& Guns, const TArray<FVector>& LivingYards, const bool bHasAmmo,
                                 const bool bMayFire)
{
	M_Yards = LivingYards;
	M_GunCount = Guns.Num();
	if (bM_MayFire != bMayFire)
	{
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW battery may_fire=%d t=%.1f"), bMayFire ? 1 : 0, GetWorld()->GetTimeSeconds());
		bM_MayFire = bMayFire;
	}
	WatchGuns(Guns);
	if (bM_HasAmmo != bHasAmmo)
	{
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW battery ammo=%d guns=%d"), bHasAmmo ? 1 : 0, Guns.Num());
		bM_HasAmmo = bHasAmmo;
	}
	if (not bHasAmmo)
	{
		EndSupplyNow();
		return;
	}
	if (not bM_MayFire)
	{
		// Without supply there is no barrage, and GetMayTurretFireAt keeps the guns from targets of their own.
		return;
	}
	constexpr float HalfOfSupply = 0.5f;
	if (GetSuppliedSecondsLeft() < Supply.MaxSuppliedSeconds * HalfOfSupply)
	{
		AddSuppliedSeconds(Supply.MaxSuppliedSeconds);
	}
}

bool AWarsawBattery::GetMayTurretFireAt(const FVector& Target, const TWeakObjectPtr<ACPPTurretsMaster> Turret) const
{
	if (not Turret.IsValid() || not bM_HasAmmo || not bM_MayFire || not GetIsInReach(Target))
	{
		return false;
	}
	return GetIsOnBarrage(Turret.Get())
		|| FVector::DistSquared2D(Target, Turret->GetActorLocation()) <= FMath::Square(Barrage.SelfDefenceRadiusCm);
}

bool AWarsawBattery::GetIsInReach(const FVector& Target) const
{
	return WarsawEnemyRules::GetMayBatteryFireAt(Target, GetActorLocation(), M_RangeCm, M_Yards, M_YardRadiusCm);
}

bool AWarsawBattery::GetHasTarget() const
{
	using namespace WarsawBatteryPrivate;
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager))
	{
		return false;
	}
	const auto GetIsTarget = [this](AActor* const Unit)
	{
		return IsValid(Unit) && GetIsInReach(Unit->GetActorLocation())
			&& RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(Unit, UWarsawSitesPart::HumanPlayer, Harvest);
	};
	const uint8 Human = static_cast<uint8>(UWarsawSitesPart::HumanPlayer);
	for (ATankMaster* const Tank : Manager->GetTanksOfPlayerView(Human))
	{
		if (GetIsTarget(Tank))
		{
			return true;
		}
	}
	for (ASquadUnit* const Soldier : Manager->GetSquadUnitsOfPlayerView(Human))
	{
		if (GetIsTarget(Soldier))
		{
			return true;
		}
	}
	return false;
}

void AWarsawBattery::WatchGuns(const TArray<AActor*>& Guns)
{
	for (AActor* const Gun : Guns)
	{
		for (ACPPTurretsMaster* const Turret : WarsawUnits::GetTurrets(*Gun))
		{
			if (IsValid(Turret) && not M_WatchedTurrets.Contains(Turret))
			{
				WatchTurret(*Turret);
			}
		}
		// The gun of a crew comes after its squad. Adding a pit twice does nothing.
		const ATeamWeaponController* const Crew = Cast<ATeamWeaponController>(Gun);
		AActor* const Pit = Crew ? Crew->GetControlledTeamWeaponNoReport() : Gun;
		if (IsValid(Pit))
		{
			AddPitActor(Pit);
		}
	}
}

void AWarsawBattery::WatchTurret(ACPPTurretsMaster& Turret)
{
	Turret.EngagementAreaFilter.BindUObject(this, &AWarsawBattery::GetMayTurretFireAt, MakeWeakObjectPtr(&Turret));
	M_WatchedTurrets.Add(&Turret);
}

void UWarsawBatteryCrew::Begin(const AWarsawDirector& Director)
{
	const UWarsawForces& Forces = Director.GetForces();
	const int32 Count = Forces.BatteryPits.Num() + Forces.BatteryGuns.Units.Num();
	if (Count == 0)
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: the Citadel battery has no guns; fill BatteryPits or BatteryGuns."));
		return;
	}
	SpawnGuns(Director, WarsawBatteryPrivate::FindGunPlaces(Director, Count));
}

void UWarsawBatteryCrew::SpawnGuns(const AWarsawDirector& Director, const TArray<FTransform>& Places)
{
	const UWarsawForces& Forces = Director.GetForces();
	const TWeakObjectPtr<UWarsawBatteryCrew> WeakThis(this);
	const WarsawUnits::FOnArrived OnArrived = [WeakThis](AActor* const Gun)
	{
		if (WeakThis.IsValid())
		{
			WeakThis->OnGunArrived(Gun);
		}
	};
	const int32 PitCount = Forces.BatteryPits.Num();
	const int32 GunCount = Forces.BatteryGuns.Units.Num();
	M_GunsComing = Places.Num();
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW battery places=%d"), Places.Num());
	for (int32 Index = 0; Index < Places.Num(); ++Index)
	{
		const FTransform& Place = Places[Index];
		// A map with more spots than the lists have entries repeats the last pit, or the last gun when there are no pits.
		if (Index < PitCount || (Index >= PitCount + GunCount && PitCount > 0))
		{
			const int32 Pit = FMath::Min(Index, PitCount - 1);
			WarsawUnits::RequestClass(*this, Forces.BatteryPits[Pit], Place, WarsawBatteryPrivate::Harvest, OnArrived);
			continue;
		}
		const int32 Gun = FMath::Min(Index - PitCount, GunCount - 1);
		WarsawUnits::RequestHarvest(Director, *this, Forces.BatteryGuns.Units[Gun], Place.GetLocation(),
		                            static_cast<float>(Place.Rotator().Yaw), OnArrived);
	}
}

void UWarsawBatteryCrew::OnGunArrived(AActor* const Gun)
{
	--M_GunsComing;
	if (not IsValid(Gun))
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: a gun of the Citadel battery did not appear."));
		return;
	}
	constexpr bool bGoesAfterEnemies = false;
	WarsawUnits::HideUntilSeen(*Gun);
	WarsawUnits::TakeForMission(*Gun);
	WarsawUnits::SetStance(*Gun, bGoesAfterEnemies);
	M_Guns.Add(Gun);
}

TArray<AActor*> UWarsawBatteryCrew::GetLivingGuns() const
{
	TArray<AActor*> Guns;
	for (const TWeakObjectPtr<AActor>& Gun : M_Guns)
	{
		if (WarsawUnits::GetIsLiving(Gun.Get()))
		{
			Guns.Add(Gun.Get());
		}
	}
	return Guns;
}

void UWarsawBatteryCrew::SpawnFireControl(const AWarsawDirector& Director)
{
	FVector Centre = FVector::ZeroVector;
	const TArray<AActor*> Guns = GetLivingGuns();
	for (const AActor* const Gun : Guns)
	{
		Centre += Gun->GetActorLocation() / Guns.Num();
	}
	UWorld* const World = Director.GetWorld();
	AWarsawBattery* const FireControl = World->SpawnActorDeferred<AWarsawBattery>(
		AWarsawBattery::StaticClass(), FTransform(Centre));
	if (not IsValid(FireControl))
	{
		return;
	}
	FireControl->SetUp(Director);
	FireControl->FinishSpawning(FTransform(Centre));
	M_FireControl = FireControl;
}

void UWarsawBatteryCrew::Step(const AWarsawDirector& Director)
{
	if (Director.GetState().GetIsOver() && IsValid(M_Marks))
	{
		// Shells that are in the air still land, but no ring lies in the end film.
		M_Marks->End();
	}
	const TArray<AActor*> Guns = GetLivingGuns();
	if (M_GunsComing > 0 || Guns.IsEmpty())
	{
		return;
	}
	if (not M_FireControl.IsValid())
	{
		SpawnFireControl(Director);
	}
	if (M_FireControl.IsValid())
	{
		const bool bHasAmmo = WarsawEnemyRules::GetHasBatteryShells(Director.GetState());
		const bool bMayFire = bHasAmmo && StepWarning(Director);
		M_FireControl->StepBattery(Guns, WarsawBatteryPrivate::FindLivingYards(Director), bHasAmmo, bMayFire);
		StepMarks(Director, bHasAmmo);
		if (bHasAmmo && WarsawBatteryPrivate::GetIsAnyAiming(Guns) && IsValid(Director.GetScreen()))
		{
			// Asked in every step: the cue itself keeps the pause between two warnings.
			Director.GetScreen()->Say(TEXT("Warsaw_Battery"));
		}
	}
}

bool UWarsawBatteryCrew::StepWarning(const AWarsawDirector& Director)
{
	if (M_Warning.GetMayFire())
	{
		return true;
	}
	UWarsawScreenPart* const Screen = Director.GetScreen();
	const bool bHasTarget = M_FireControl->GetHasTarget();
	const TOptional<double> ToldAt = IsValid(Screen) ? Screen->GetPlayedAt(WarsawBatteryPrivate::WarningCue) : TOptional<double>();
	if (bHasTarget && IsValid(Screen) && not ToldAt.IsSet())
	{
		// Asked in every step: a line that waits too long behind others is dropped.
		Screen->Say(WarsawBatteryPrivate::WarningCue);
	}
	return M_Warning.Step(Director.GetWorld()->GetTimeSeconds(), bHasTarget, ToldAt, IsValid(Screen) && Screen->GetIsAnybodySpeaking());
}

void UWarsawBatteryCrew::StepMarks(const AWarsawDirector& Director, const bool bHasAmmo)
{
	if (bHasAmmo && not IsValid(M_Marks))
	{
		M_Marks = NewObject<UWarsawShellMarks>(this);
		M_Marks->Begin(Director.GetTuning().Fighters.BatteryBlast);
	}
}
