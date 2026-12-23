#include "BerlinRun.h"

#if RTS_WITH_MAP_TESTS
#include "NavigationSystem.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace BerlinWar
{
	// What the owner's own 48 minute match looked like: about one new unit a minute per side, up to 25.
	constexpr double SecondsPerUnit = 60.;
	constexpr int32 UnitsPerSide = 25;
	constexpr int32 KindsOfUnits = 4;
	constexpr double SecondsPerView = 10.;
	/** The host's vehicles of this war; the test camera visits them. */
	TArray<TWeakObjectPtr<APawn>> HostVehicles;

	FTrainingOption Kind(const int32 Index)
	{
		const FTrainingOption Kinds[KindsOfUnits] = {
			FTrainingOption(EAllUnitType::UNType_Squad, uint8(ESquadSubtype::Squad_Ger_JagerTruppKar98k)),
			FTrainingOption(EAllUnitType::UNType_Tank, uint8(ETankSubtype::Tank_PzIV_H)),
			FTrainingOption(EAllUnitType::UNType_Squad, uint8(ESquadSubtype::Squad_Ger_SturmPionieren)),
			FTrainingOption(EAllUnitType::UNType_Tank, uint8(ETankSubtype::Tank_PzIV_H))};
		return Kinds[Index % KindsOfUnits];
	}

	bool Near(UWorld& World, const FVector& Home, const double Distance, const int32 Index, FVector& Out)
	{
		// The golden angle spreads the units all round without two of them on one spot.
		constexpr double Turn = 137.5;
		const FVector Extent(600., 600., 1400.);
		auto* const Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		FNavLocation Point;
		if (not IsValid(Nav) || not Nav->ProjectPointToNavigation(
			Home + FRotator(0., Turn * Index, 0.).Vector() * Distance, Point, Extent))
		{
			return false;
		}
		Out = Point.Location;
		return true;
	}

	void Reinforce(UWorld& World, const uint8 Player, const int32 Index)
	{
		constexpr double SpawnDistance = 2500.;
		constexpr double FrontDistance = 6000.;
		constexpr double Lift = 100.;
		auto* const Home = EnemyMissionPlayers::LivingHQ(&World, Player);
		auto* const Spawner = FRTS_Statics::GetAsyncSpawner(&World);
		FVector Spot;
		FVector Front;
		if (not IsValid(Home) || not IsValid(Spawner) || not Near(World, Home->GetActorLocation(), SpawnDistance, Index, Spot)
			|| not Near(World, Home->GetActorLocation(), FrontDistance, Index, Front))
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_WAR unit=%d player=%d asked=0"), Index, int32(Player));
			return;
		}
		const bool bAsked = Spawner->AsyncSpawnOptionForPlayer(Player, Kind(Index), Spot + FVector::UpVector * Lift, Home,
			Index, [Front, Player](const FTrainingOption&, AActor* const Actor, int32)
			{
				if (auto* const Vehicle = Cast<APawn>(Actor); Vehicle && Player == FRTSMatchSlots::Host)
				{
					HostVehicles.Add(Vehicle);
				}
				if (auto* const Unit = Cast<ICommands>(Actor))
				{
					constexpr bool bReplaceOrders = true;
					Unit->AttackMoveToLocation(Front, bReplaceOrders, FRotator::ZeroRotator);
				}
			}, FRotator::ZeroRotator, Player);
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_WAR unit=%d player=%d asked=%d"), Index, int32(Player),
			int32(bAsked));
	}

	/** @brief Shows the host's HQ and its fighting vehicles in turn: a camera left on dark ground draws no battle. */
	void Watch(UWorld& World, const double WarSeconds)
	{
		static int32 LastView = INDEX_NONE;
		const int32 View = FMath::FloorToInt32(WarSeconds / SecondsPerView);
		auto* const Controller = Cast<ACPPController>(World.GetFirstPlayerController());
		if (View == LastView || not IsValid(Controller))
		{
			return;
		}
		LastView = View;
		HostVehicles.RemoveAll([](const TWeakObjectPtr<APawn>& Vehicle) { return not Vehicle.IsValid(); });
		const bool bShowVehicle = View % 2 == 1 && not HostVehicles.IsEmpty();
		const AActor* const Shown = bShowVehicle
			? static_cast<const AActor*>(HostVehicles[View / 2 % HostVehicles.Num()].Get())
			: EnemyMissionPlayers::LivingHQ(&World, FRTSMatchSlots::Host);
		if (not IsValid(Shown))
		{
			return;
		}
		if (auto* const Camera = Controller->FindComponentByClass<UPlayerCameraController>())
		{
			// The unattended mouse rests on the window's edge and would scroll the view away.
			Camera->SetIsEdgeScrollSuppressed(true);
		}
		Controller->FocusCameraOnLocation(Shown->GetActorLocation());
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_WAR view=%d shown=%s vehicles=%d"), View, *Shown->GetName(),
			HostVehicles.Num());
	}
}

void FBerlinRun::KeepHeadquartersAlive(UWorld& World)
{
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		auto* const Home = EnemyMissionPlayers::LivingHQ(&World, Player);
		auto* const Health = IsValid(Home) ? Home->GetHealthComponent() : nullptr;
		if (IsValid(Health) && Health->GetCurrentHealth() < Health->GetMaxHealth())
		{
			Health->SetCurrentHealth(Health->GetMaxHealth());
		}
	}
}

void FBerlinRun::FeedWar(UWorld& World)
{
	BerlinWar::Watch(World, FPlatformTime::Seconds() - Waiting);
	const int32 Due = FMath::Min(BerlinWar::UnitsPerSide,
		1 + FMath::FloorToInt32((FPlatformTime::Seconds() - Waiting) / BerlinWar::SecondsPerUnit));
	if (WarUnits >= Due)
	{
		return;
	}
	for (const uint8 Player : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		BerlinWar::Reinforce(World, Player, WarUnits);
	}
	++WarUnits;
}
#endif
