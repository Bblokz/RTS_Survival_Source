#include "CoopBerlinEffects.h"

#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Missions/PlayerAirDrop/BuildingFreeDropSpots.h"
#include "RTS_Survival/Missions/PlayerAirDrop/PlayerAirDropSubsystem.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

namespace CoopBerlinRewards
{
	constexpr float CargoClearance = 800.f;

	FPlayerAirDropPayload Forge(const ERTSGameDifficulty Difficulty, const uint8 Owner)
	{
		FPlayerAirDropPayload Payload;
		Payload.OwningPlayer = Owner;
		Payload.Squads.Add(ESquadSubtype::Squad_Ger_JagerTruppKar98k);
		if (Difficulty != ERTSGameDifficulty::Hard)
		{
			Payload.Squads.Add(ESquadSubtype::Squad_Ger_LMGSquad);
		}
		if (Difficulty == ERTSGameDifficulty::NewToRTS || Difficulty == ERTSGameDifficulty::Normal)
		{
			Payload.Vehicles.Add(ETankSubtype::Tank_PzIV_F1);
		}
		if (Difficulty == ERTSGameDifficulty::NewToRTS)
		{
			Payload.Vehicles.Add(ETankSubtype::Tank_Sdkfz251);
		}
		if (Difficulty == ERTSGameDifficulty::Hard)
		{
			Payload.Vehicles.Add(ETankSubtype::Tank_PzIII_J);
		}
		return Payload;
	}

	FPlayerAirDropPayload Train(const bool bStrike, const uint8 Owner)
	{
		constexpr int32 StrikeCount = 2;
		constexpr int32 OtherCount = 3;
		constexpr auto StrikeClass = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_AA.Ger_Vehicle_PanzerIII_AA_C");
		constexpr auto OtherClass = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/PanzerII_Luchs/Ger_Vehicle_PanzerII_Luchs_FlakLuchs.Ger_Vehicle_PanzerII_Luchs_FlakLuchs_C");
		const int32 Count = bStrike ? StrikeCount : OtherCount;
		const FSoftObjectPath Path(bStrike ? StrikeClass : OtherClass);
		FPlayerAirDropPayload Payload;
		Payload.OwningPlayer = Owner;
		Payload.BuildingClearanceRadius = CargoClearance;
		Payload.Vehicles.Init(bStrike ? ETankSubtype::Tank_PzIII_AA : ETankSubtype::Tank_PzII_Luchs, Count);
		Payload.VehicleClassOverrides.Init(TSoftClassPtr<ATankMaster>(Path), Count);
		return Payload;
	}

	FVector Ground(UWorld& World, const FVector& Point, const float Height)
	{
		FHitResult Hit;
		const FVector Vertical = FVector::UpVector * Height;
		return World.LineTraceSingleByChannel(Hit, Point + Vertical, Point - Vertical, ECC_Visibility)
			? Hit.ImpactPoint : Point;
	}

	FVector Landing(UWorld& World, const FVector& Point, const float Clearance)
	{
		constexpr float TraceHeight = 20000.f;
		const FVector Terrain = Ground(World, Point, TraceHeight);
		bool bProjected = false;
		const FVector Projected = RTSFunctionLibrary::GetLocationProjected(&World, Terrain, true, bProjected);
		const FVector Anchor = bProjected ? Projected : Terrain;
		FVector Clear = Anchor;
		FBuildingFreeDropSpots::FindBuildingFreeSpot(&World, Anchor, Clearance, Clear);
		return Clear;
	}

	bool Deliver(UWorld& World, const EBerlinGrant Grant, const uint8 Owner, const bool bCargo)
	{
		const auto* Setup = URTSLobbyService::Frozen(&World);
		auto* Drop = UPlayerAirDropSubsystem::Get(&World);
		if (not Setup || not IsValid(Drop) || not Owner || Owner > CoopBerlin::Seats
			|| (Grant != EBerlinGrant::Forge && Grant != EBerlinGrant::Train))
		{
			return false;
		}
		if (Grant == EBerlinGrant::Forge)
		{
			const FVector StationLanding(1600, 3550, 0);
			constexpr float TraceHeight = 50000.f;
			// The subsystem reports success if either ability launches. Submit one at a time.
			auto Payload = Forge(Setup->Shared.Difficulty, Owner);
			if (bCargo)
			{
				Payload.Squads.Reset();
			}
			else
			{
				Payload.Vehicles.Reset();
			}
			return Payload.GetIsEmpty() || Drop->DeliverPlayerUnitsByAir(Ground(World, StationLanding, TraceHeight), Payload);
		}
		const auto* Headquarters = EnemyMissionPlayers::LivingHQ(&World, Owner);
		const FVector Fallback(250, 300, 0);
		const bool bHasHQ = IsValid(Headquarters);
		const FVector Origin = bHasHQ ? FVector(FVector2D(Headquarters->GetActorLocation()), 0) : Fallback;
		const FVector GliderOffset(0, -2500, 0);
		const FVector CargoOffset(-1200, 0, 0);
		constexpr float GliderClearance = 1200.f;
		// The solo approach (-90) crosses the power station wall; these two runs are clear at the co-op starts.
		constexpr float FirstStartYaw = -170.f;
		constexpr float SecondStartYaw = -10.f;
		const float ApproachYaw = Setup->Row(Owner).StartId == 2 ? SecondStartYaw : FirstStartYaw;
		const bool bStrike = Setup->Row(Owner).Choices.Faction == ERTSFaction::GerStrikeDivision;
		const auto Ability = bStrike ? EGlobalAbility::GA_GerE50Drop : EGlobalAbility::GA_GerKingTiger105Drop;
		if (bCargo)
		{
			const FVector Cargo = Landing(World, bHasHQ ? Origin + CargoOffset : Fallback, CargoClearance);
			return Drop->DeliverPlayerUnitsByAir(Cargo, Train(bStrike, Owner));
		}
		const FVector Stop = Landing(World, bHasHQ ? Origin + GliderOffset : Fallback, GliderClearance);
		return Drop->DeliverPlayerTankByGlider(Stop, Ability, true, ApproachYaw, Owner);
	}
}

bool FCoopBerlinEffects::SpawnSquad(UWorld& World, const EBerlinGrant Grant, const uint8 Owner)
{
	auto* Spawner = FRTS_Statics::GetAsyncSpawner(&World);
	if (not IsValid(Spawner))
	{
		return false;
	}
	const FVector Cellar(-7600, 36400, 0);
	const FVector Crash(-17350, 2750, 0);
	const FVector CrashRally(-16900, 1700, 0);
	const FRotator CrashRotation(0, -60, 0);
	const FVector Door(640, 210, 0);
	const FVector FirstRally(1150, 40, 0);
	const FVector SecondRally(1150, 380, 0);
	const bool bCellar = Grant == EBerlinGrant::Cellar;
	const bool bCrash = Grant == EBerlinGrant::Crash;
	const auto Type = bCellar ? ESquadSubtype::Squad_Ger_Burrowers :
		bCrash ? ESquadSubtype::Squad_Ger_JagerTruppKar98k : ESquadSubtype::Squad_Ger_Medic;
	const FTrainingOption Option(EAllUnitType::UNType_Squad, uint8(Type));
	auto* Class = Spawner->GetTrainingOptionClassForPlayer(Option, Owner).LoadSynchronous();
	if (not IsValid(Class) || not Class->IsChildOf(ASquadController::StaticClass()))
	{
		return false;
	}
	const FVector Position = bCellar ? Cellar : bCrash ? Crash : M_Hospital.TransformPosition(Door);
	const FRotator Rotation = bCellar ? FRotator::ZeroRotator : bCrash ? CrashRotation : M_Hospital.Rotator();
	auto* Squad = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		World, Class, FTransform(Rotation, Position), Owner));
	if (not IsValid(Squad) || FRTSPlayers::GetOwningPlayerOfActor(Squad) != Owner)
	{
		return false;
	}
	if (bCellar)
	{
		return true;
	}
	Squad->SetActorRotation(Rotation, ETeleportType::ResetPhysics);
	const FVector Offset = Grant == EBerlinGrant::HospitalFirst ? FirstRally : SecondRally;
	M_Rallies.Add(FRally{Squad, bCrash ? CrashRally : M_Hospital.TransformPosition(Offset), Owner});
	return true;
}

void FCoopBerlinEffects::Rally()
{
	auto Pending = MoveTemp(M_Rallies);
	for (const FRally& Order : Pending)
	{
		auto* Squad = Order.Squad.Get();
		if (not Squad || FRTSPlayers::GetOwningPlayerOfActor(Squad) != Order.Owner)
		{
			continue;
		}
		if (not Squad->GetIsSquadFullyLoaded())
		{
			M_Rallies.Add(Order);
			continue;
		}
		auto* Commands = Cast<ICommands>(Squad);
		if (not Commands || Commands->MoveToLocation(Order.Destination, true, FRotator::ZeroRotator)
			!= ECommandQueueError::NoError)
		{
			RTSFunctionLibrary::ReportError(TEXT("Berlin reward squad could not move to its rally."));
		}
	}
}
