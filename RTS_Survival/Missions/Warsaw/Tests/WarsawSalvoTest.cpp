// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawSalvoTest.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "EngineUtils.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyRoute.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawBattery.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawUnits.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawSitesPart.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace WarsawSalvoTestPrivate
{
	constexpr int32 HarvestPlayer = 2;
	constexpr int32 BatteryMm = 152;
	constexpr int32 TankCount = 3;
	constexpr double CmPerMetre = 100.0;
	// The group of the lost battle: 5 to 7 m between the tanks.
	const FVector Offsets[TankCount] = {FVector(0.0, 0.0, 0.0), FVector(600.0, 0.0, 0.0), FVector(300.0, 550.0, 0.0)};
	constexpr double LiftCm = 60.0;
	constexpr double QuietCm = 13000.0;
	constexpr double GunRingCm = 8000.0;
	constexpr double DriveCm = 5000.0;
	constexpr double MissedCm = 800.0;
	constexpr double ProjectCm = 1000.0;
	// Eyes and hand of a player who watches.
	constexpr double ReactSeconds = 2.0;
	constexpr double SettleSeconds = 3.0;
	constexpr double GiveUpSeconds = 90.0;
	constexpr double LongestFlightSeconds = 25.0;

	const TCHAR* const TankClasses[TankCount] = {
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/Stug/Ger_Vehicle_StugIII.Ger_Vehicle_StugIII_C")
	};

	/** @brief Writes down whether a tank took its order and whether the search finds a way to its goal. */
	void TellOrder(const AActor& Tank, const int32 Index, const FVector& Goal, const ESkirmishOrderResult Result)
	{
		FVector Start;
		FVector End;
		TArray<FVector> Way;
		const UWorld* const World = Tank.GetWorld();
		const bool bHasWay = UConvoyRouteLibrary::ProjectToVehicleNavmesh(World, Tank.GetActorLocation(), Start)
			&& UConvoyRouteLibrary::ProjectToVehicleNavmesh(World, Goal, End)
			&& UConvoyRouteLibrary::FindChainedVehiclePath(World, Start, End, Way);
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW salvo order tank=%d %s from=(%.0f, %.0f) goal=(%.0f, %.0f) result=%d way=%d points=%d"),
		       Index, *Tank.GetName(), Tank.GetActorLocation().X / CmPerMetre, Tank.GetActorLocation().Y / CmPerMetre,
		       Goal.X / CmPerMetre, Goal.Y / CmPerMetre, static_cast<int32>(Result), bHasWay ? 1 : 0, Way.Num());
	}

	/** @return True when every tank of the group finds navmesh for vehicles at its goal. */
	bool GetCanAllStandAt(const UWorld& World, const FVector& Place)
	{
		for (const FVector& Offset : Offsets)
		{
			FVector Found;
			if (not UConvoyRouteLibrary::ProjectToVehicleNavmesh(&World, Place + Offset, Found)
				|| FVector::Dist2D(Found, Place + Offset) > MissedCm)
			{
				return false;
			}
		}
		return true;
	}

	const AWarsawBattery* FindBattery(const UWorld& World)
	{
		for (TActorIterator<AWarsawBattery> It(&World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}

	bool GetIsAnyGunAiming(const UWorld& World)
	{
		const AWarsawBattery* const Battery = FindBattery(World);
		for (TActorIterator<ACPPTurretsMaster> It(&World); IsValid(Battery) && It; ++It)
		{
			const bool bIsOfBattery = It->GetOwningPlayer() == HarvestPlayer
				&& FVector::Dist2D(It->GetActorLocation(), Battery->GetActorLocation()) < GunRingCm;
			if (bIsOfBattery && It->GetHasTargetOrGroundOrder())
			{
				return true;
			}
		}
		return false;
	}

	TArray<AProjectile*> FindShells(const UWorld& World)
	{
		TArray<AProjectile*> Shells;
		for (TActorIterator<AProjectile> It(&World); It; ++It)
		{
			if (not It->IsHidden() && It->GetOwningPlayer() == HarvestPlayer && It->GetWeaponCalibre() == BatteryMm)
			{
				Shells.Add(*It);
			}
		}
		return Shells;
	}
}

FString FWarsawSalvoTest::Start(const AWarsawDirector& Director, const TArray<FString>& Words)
{
	using namespace WarsawSalvoTestPrivate;
	const AWarsawBattery* const Battery = FindBattery(*Director.GetWorld());
	if (not Words.IsValidIndex(3) || not Director.TryGetGround(FName(*Words[3]), M_Place) || not IsValid(Battery))
	{
		return TEXT("Needs a battery and: Salvo <Stand|Move> <trials> <layout point>");
	}
	M_Place = WarsawUnits::FindGunRoom(Director, M_Place);
	bM_DrivesOff = Words[1] == TEXT("Move");
	M_Trials = FCString::Atoi(*Words[2]);
	M_Trial = 0;
	FMemory::Memzero(M_DeadCounts);
	M_Tanks = MakeShared<FTanks>();
	M_Away = M_Place;
	constexpr int32 Directions = 8;
	for (int32 Index = 0; Index < Directions; ++Index)
	{
		const FVector Wanted = M_Place + FRotator(0.0, Index * 360.0 / Directions, 0.0).Vector() * DriveCm;
		const FVector Found = WarsawUnits::Project(Director, Wanted);
		if (M_Away == M_Place && FVector::Dist2D(Found, Wanted) < MissedCm && GetCanAllStandAt(*Director.GetWorld(), Found))
		{
			M_Away = Found;
		}
	}
	M_Phase = EPhase::Clearing;
	M_PhaseAt = Director.GetWorld()->GetTimeSeconds();
	return FString::Printf(TEXT("place=%s metres_to_battery=%.0f away=%s"), *(M_Place / CmPerMetre).ToCompactString(),
	                       FVector::Dist2D(M_Place, Battery->GetActorLocation()) / CmPerMetre, *(M_Away / CmPerMetre).ToCompactString());
}

void FWarsawSalvoTest::Step(AWarsawDirector& Director)
{
	const double Now = Director.GetWorld()->GetTimeSeconds();
	RemoveOthers(Director);
	switch (M_Phase)
	{
	case EPhase::Clearing: Step_Clearing(Director, Now);
		break;
	case EPhase::Waiting: Step_Waiting(Director, Now);
		break;
	case EPhase::Flying: Step_Flying(Director, Now);
		break;
	default:
		break;
	}
}

void FWarsawSalvoTest::RemoveOthers(const AWarsawDirector& Director) const
{
	using namespace WarsawSalvoTestPrivate;
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&Director);
	if (not IsValid(Manager))
	{
		return;
	}
	for (AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, HarvestPlayer))
	{
		if (FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), M_Place) < QuietCm)
		{
			(void)Unit->Destroy();
		}
	}
}

void FWarsawSalvoTest::Step_Clearing(AWarsawDirector& Director, const double Now)
{
	using namespace WarsawSalvoTestPrivate;
	for (const TWeakObjectPtr<AActor>& Tank : *M_Tanks)
	{
		if (Tank.IsValid())
		{
			(void)Tank->Destroy();
		}
	}
	M_Tanks->Reset();
	const UWorld& World = *Director.GetWorld();
	if (GetIsAnyGunAiming(World) || not FindShells(World).IsEmpty())
	{
		M_PhaseAt = Now;
		return;
	}
	if (Now - M_PhaseAt < SettleSeconds)
	{
		return;
	}
	SpawnTanks(Director);
	M_Phase = EPhase::Waiting;
	M_PhaseAt = Now;
	M_WarnedAt = -1.0;
	M_Shells.Reset();
	bM_HasOrdered = false;
}

void FWarsawSalvoTest::SpawnTanks(AWarsawDirector& Director)
{
	using namespace WarsawSalvoTestPrivate;
	for (int32 Index = 0; Index < TankCount; ++Index)
	{
		const FTransform Place(M_Place + Offsets[Index] + FVector(0.0, 0.0, LiftCm));
		const TSharedPtr<FTanks> Tanks = M_Tanks;
		WarsawUnits::RequestClass(Director, TSoftClassPtr<AActor>(FSoftObjectPath(TankClasses[Index])), Place,
		                          UWarsawSitesPart::HumanPlayer, [Tanks](AActor* const Tank) { Tanks->Add(Tank); });
	}
}

void FWarsawSalvoTest::Step_Waiting(AWarsawDirector& Director, const double Now)
{
	using namespace WarsawSalvoTestPrivate;
	const UWorld& World = *Director.GetWorld();
	if (Now - M_PhaseAt > GiveUpSeconds)
	{
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW salvo no_fire tanks=%d"), M_Tanks->Num());
		++M_Trial;
		M_Phase = M_Trial < M_Trials ? EPhase::Clearing : EPhase::Off;
		M_PhaseAt = Now;
		return;
	}
	if (M_Tanks->Num() < TankCount)
	{
		return;
	}
	if (M_WarnedAt < 0.0 && GetIsAnyGunAiming(World))
	{
		M_WarnedAt = Now;
	}
	if (bM_DrivesOff && not bM_HasOrdered && M_WarnedAt >= 0.0 && Now - M_WarnedAt >= ReactSeconds)
	{
		DriveOff(Director);
		bM_HasOrdered = true;
	}
	if (not FindShells(World).IsEmpty())
	{
		M_Phase = EPhase::Flying;
		M_PhaseAt = Now;
	}
}

void FWarsawSalvoTest::DriveOff(const AWarsawDirector&) const
{
	using namespace WarsawSalvoTestPrivate;
	for (int32 Step = 0; Step < M_Tanks->Num(); ++Step)
	{
		// Another tank gets the first order in each trial; every tank keeps its own goal.
		const int32 Index = (Step + M_Trial) % M_Tanks->Num();
		AActor* const Tank = (*M_Tanks)[Index].Get();
		if (WarsawUnits::GetIsLiving(Tank))
		{
			const FVector Goal = M_Away + Offsets[Index % TankCount];
			TellOrder(*Tank, Index, Goal, SkirmishUnitOrders::IssueMove(*Tank, Goal, ProjectCm));
		}
	}
}

void FWarsawSalvoTest::Step_Flying(const AWarsawDirector& Director, const double Now)
{
	using namespace WarsawSalvoTestPrivate;
	const TArray<AProjectile*> Flying = FindShells(*Director.GetWorld());
	for (AProjectile* const Shell : Flying)
	{
		M_Shells.Add(Shell);
	}
	if (bM_DrivesOff && not bM_HasOrdered && Now - M_WarnedAt >= ReactSeconds)
	{
		DriveOff(Director);
		bM_HasOrdered = true;
	}
	const int32 Landed = M_Shells.Num() - Flying.Num();
	const AWarsawBattery* const Battery = FindBattery(*Director.GetWorld());
	const int32 Guns = IsValid(Battery) ? FMath::Max(1, Battery->GetGunCount()) : 1;
	if (Landed >= Guns || Flying.IsEmpty() || Now - M_PhaseAt > LongestFlightSeconds)
	{
		Judge(Now);
	}
}

void FWarsawSalvoTest::Judge(const double Now)
{
	using namespace WarsawSalvoTestPrivate;
	int32 Dead = 0;
	FString Text;
	for (const TWeakObjectPtr<AActor>& Tank : *M_Tanks)
	{
		const bool bIsLiving = WarsawUnits::GetIsLiving(Tank.Get());
		const UHealthComponent* const Health = bIsLiving ? Tank->FindComponentByClass<UHealthComponent>() : nullptr;
		Dead += bIsLiving ? 0 : 1;
		Text += FString::Printf(TEXT("%.0f%% "), IsValid(Health) ? Health->GetHealthPercentage() * 100.f : 0.f);
		if (Tank.IsValid())
		{
			Text += FString::Printf(TEXT("(%.0f, %.0f) "), Tank->GetActorLocation().X / CmPerMetre, Tank->GetActorLocation().Y / CmPerMetre);
		}
	}
	++M_DeadCounts[FMath::Clamp(Dead, 0, TankCount)];
	++M_Trial;
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW salvo %s trial=%d dead=%d health=%s shells=%d aim_to_shot=%.1f flight=%.1f"),
	       bM_DrivesOff ? TEXT("Move") : TEXT("Stand"), M_Trial, Dead, *Text, M_Shells.Num(), M_PhaseAt - M_WarnedAt, Now - M_PhaseAt);
	M_Phase = M_Trial < M_Trials ? EPhase::Clearing : EPhase::Off;
	M_PhaseAt = Now;
	if (M_Phase == EPhase::Off)
	{
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW salvo %s sum: dead0=%d dead1=%d dead2=%d dead3=%d"),
		       bM_DrivesOff ? TEXT("Move") : TEXT("Stand"), M_DeadCounts[0], M_DeadCounts[1], M_DeadCounts[2], M_DeadCounts[3]);
	}
}
