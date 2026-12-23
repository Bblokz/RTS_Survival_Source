// Copyright (C) Bas Blokzijl - All rights reserved.
// Wall ram step of UHarvestVariantsTestSubsystem, run with -RTSHarvestWallTest: both Yozhs and a plain T-34/85 are
// each ordered straight through a heavy-only ruin wall.

#include "HarvestVariantsTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSHarvestWall, Log, All);

namespace HarvestWallRam
{
	// The Berlin ruin walls only heavy tanks break otherwise.
	const TCHAR* const WallClass = TEXT("/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/"
		"BP_BerlinRuin_B2_Facade2St_A.BP_BerlinRuin_B2_Facade2St_A_C");
	const TCHAR* const Root = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/");

	struct FLane
	{
		const TCHAR* Name;
		const TCHAR* Asset;
		bool bBreaksWall;
	};

	const FLane Lanes[] = {
		{TEXT("Yozh85"), TEXT("Harvest/Rus_Vehicle_T3485_Harvest_Yozh"), true},
		{TEXT("Yozh100"), TEXT("Harvest/Rus_Vehicle_T34100_Harvest_Yozh"), true},
		{TEXT("T34_85"), TEXT("Rus_Vehicle_T3485"), false},
	};
	constexpr int32 LaneCount = UE_ARRAY_COUNT(Lanes);
	constexpr float LaneSpacing = 3000.f;
	// Start and goal lie this far either side of the wall.
	constexpr float RunUp = 1500.f;
	constexpr float SettleSeconds = 4.f;
	constexpr float PictureSeconds = 6.f;
	constexpr float DriveSeconds = 30.f;
	constexpr float ArrivedCm = 700.f;
	// Only the human player's tanks break walls.
	constexpr uint8 HumanPlayer = 1;

	FVector LaneCentre(const FVector& Base, const int32 Lane)
	{
		return Base + FVector(0.f, (Lane - 1) * LaneSpacing, 0.f);
	}

	FString ClassPath(const TCHAR* Asset)
	{
		const FString Path = FString(Root) + Asset;
		return Path + TEXT(".") + FPaths::GetBaseFilename(Path) + TEXT("_C");
	}

	float RemovedShare(const AActor* Wall)
	{
		const UWallHoleDamageComponent* const Holes =
			IsValid(Wall) ? Wall->FindComponentByClass<UWallHoleDamageComponent>() : nullptr;
		return IsValid(Holes) ? Holes->GetRemovedFaceShare() : -1.f;
	}
}

void UHarvestVariantsTestSubsystem::TickWallRam()
{
	using namespace HarvestWallRam;
	if (M_Phase == 0)
	{
		SpawnWallRamLanes();
		M_Phase = 1;
		return;
	}
	if (M_Phase == 1)
	{
		if (GetStepGameSeconds() < SettleSeconds)
		{
			return;
		}
		OrderThroughWalls();
		M_Phase = 2;
		AimCamera(LaneCentre(M_Base, 0), FVector(-1500.f, -1900.f, 1100.f));
		return;
	}
	if (M_Phase == 2 && GetStepGameSeconds() >= SettleSeconds + PictureSeconds)
	{
		SavePicture(TEXT("WallRam_Breach"));
		M_Phase = 3;
		return;
	}
	if (GetStepGameSeconds() < SettleSeconds + DriveSeconds)
	{
		return;
	}
	CheckWallRam();
	SavePicture(TEXT("WallRam_After"));
	Finish();
}

void UHarvestVariantsTestSubsystem::SpawnWallRamLanes()
{
	using namespace HarvestWallRam;
	UClass* const Wall = LoadClass<AActor>(nullptr, WallClass);
	M_Versions.Reset();
	M_RamWalls.Reset();
	for (int32 Lane = 0; Lane < LaneCount; ++Lane)
	{
		const FVector Centre = LaneCentre(M_Base, Lane);
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* const SpawnedWall =
			Wall ? GetWorld()->SpawnActor<AActor>(Wall, OnGround(Centre), FRotator::ZeroRotator, Parameters) : nullptr;
		M_RamWalls.Add(SpawnedWall);
		const FString TankPath = ClassPath(Lanes[Lane].Asset);
		ATankMaster* const Tank = SpawnTank(*TankPath, Centre - FVector(RunUp, 0.f, 0.f), 0.f, HumanPlayer);
		DisableGuns(Tank);
		M_Versions.Add(Tank);
		Expect(IsValid(SpawnedWall) && IsValid(Tank),
		       FString::Printf(TEXT("%s and its wall spawn"), Lanes[Lane].Name));
	}
}

void UHarvestVariantsTestSubsystem::OrderThroughWalls()
{
	using namespace HarvestWallRam;
	for (int32 Lane = 0; Lane < LaneCount; ++Lane)
	{
		ICommands* const Commands = Cast<ICommands>(M_Versions[Lane].Get());
		const FVector Goal = OnGround(LaneCentre(M_Base, Lane) + FVector(RunUp, 0.f, 0.f));
		const bool bOrdered = Commands
			&& Commands->MoveToLocation(Goal, true, FRotator::ZeroRotator) == ECommandQueueError::NoError;
		Expect(bOrdered, FString::Printf(TEXT("%s accepts the move order"), Lanes[Lane].Name));
	}
}

void UHarvestVariantsTestSubsystem::CheckWallRam()
{
	using namespace HarvestWallRam;
	for (int32 Lane = 0; Lane < LaneCount; ++Lane)
	{
		const ATankMaster* const Tank = M_Versions[Lane].Get();
		const float Removed = RemovedShare(M_RamWalls[Lane].Get());
		const FVector Goal = LaneCentre(M_Base, Lane) + FVector(RunUp, 0.f, 0.f);
		const float Short = IsValid(Tank) ? FVector::Dist2D(Tank->GetActorLocation(), Goal) : -1.f;
		UE_LOG(LogRTSHarvestWall, Display, TEXT("RTS_HARVEST %s wall removed=%.2f short of goal=%.0f cm"),
		       Lanes[Lane].Name, Removed, Short);
		if (Lanes[Lane].bBreaksWall)
		{
			Expect(Removed > 0.f, FString::Printf(TEXT("%s breaks the heavy-only wall"), Lanes[Lane].Name));
			Expect(Short >= 0.f && Short < ArrivedCm,
			       FString::Printf(TEXT("%s drives through to its goal"), Lanes[Lane].Name));
			continue;
		}
		Expect(FMath::IsNearlyZero(Removed),
		       FString::Printf(TEXT("%s leaves the heavy-only wall standing"), Lanes[Lane].Name));
	}
}
