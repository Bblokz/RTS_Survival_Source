// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyAceTestSetupSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "RTS_Survival/Enemy/Ace/EnemyAceEncounter.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyRoute.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSEnemyAceSetup, Log, All);

namespace EnemyAceTestSetupPrivate
{
	const TCHAR* const PantherPath = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/"
		"PantherG/Ger_Vehicle_PantherG.Ger_Vehicle_PantherG_C");
	const TCHAR* const TigerPath = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/"
		"Tiger/Ger_Vehicle_TigerH1.Ger_Vehicle_TigerH1_C");
	constexpr int32 HumanPlayer = 1;

	constexpr float DefaultRunDistance = 12000.f;
	constexpr float MinRunDistance = 3000.f;
	constexpr float CmPerMetre = 100.f;
	// Far enough that the first shots are fired after the player gave an order.
	constexpr float AceDistance = 8000.f;

	constexpr float YawStep = 15.f;
	constexpr float FullTurn = 360.f;
	// Degrees off straight back that are tried for her exit.
	constexpr float ExitTurns[] = {0.f, 20.f, -20.f, 40.f, -40.f, 60.f, -60.f};
	// A drive may be this much longer than the straight line.
	constexpr float MaxDetour = 1.3f;
	constexpr float MaxProjectionShift = 1000.f;

	constexpr float GroundTraceHalfHeight = 100000.f;
	constexpr float SpawnHeight = 100.f;
	constexpr float PlayerTankSpacing = 1100.f;
	constexpr float MessageSeconds = 12.f;

	const FVector EscortPosts[] = {FVector(600.f, 1500.f, 0.f), FVector(600.f, -1500.f, 0.f)};

	FEnemyAceMeeting MakeMeeting(const FTransform& AceTransform, const FVector& ExitLocation)
	{
		FEnemyAceMeeting Meeting;
		Meeting.ExitPoint = AceTransform.InverseTransformPosition(ExitLocation);
		for (const FVector& Post : EscortPosts)
		{
			FEnemyAceEscortPost& Escort = Meeting.Escorts.AddDefaulted_GetRef();
			Escort.Unit = FEnemyPlacementUnit::MakeVehicle(ETankSubtype::Tank_T34_85);
			Escort.Post = FTransform(Post);
		}
		return Meeting;
	}

	void ShowMessage(const FString& Message)
	{
		UE_LOG(LogRTSEnemyAceSetup, Display, TEXT("RTS_ACE_SETUP %s"), *Message);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(INDEX_NONE, MessageSeconds, FColor::Yellow, Message);
		}
	}
}

#if RTS_WITH_MAP_TESTS
static FAutoConsoleCommandWithWorldAndArgs GEnemyAceStartTestCommand(
	TEXT("RTS.EnemyAce.StartTest"),
	TEXT("RTS.EnemyAce.StartTest [metres]: starts the enemy ace encounter at the camera; her exit is that far behind her."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		using namespace EnemyAceTestSetupPrivate;
		UEnemyAceTestSetupSubsystem* const Setup = UWorld::GetSubsystem<UEnemyAceTestSetupSubsystem>(World);
		if (not IsValid(Setup))
		{
			return;
		}
		const float RunDistance = Args.IsEmpty() ? DefaultRunDistance : FCString::Atof(*Args[0]) * CmPerMetre;
		constexpr bool bSpawnPlayerTanks = true;
		Setup->StartTry(FMath::Max(RunDistance, MinRunDistance), bSpawnPlayerTanks);
	}));
#endif

bool UEnemyAceTestSetupSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld();
#else
	return false;
#endif
}

AEnemyAceEncounter* UEnemyAceTestSetupSubsystem::StartTry(const float RunDistance, const bool bSpawnPlayerTanks)
{
	using namespace EnemyAceTestSetupPrivate;
	ClearLastTry();
	if (not FindLayout(RunDistance, M_Layout))
	{
		ShowMessage(TEXT("No room for the ace here. Move the camera to open ground, or use a shorter distance."));
		return nullptr;
	}
	const FRotator TowardsPlayer(0.f, (M_Layout.PlayerLocation - M_Layout.AceLocation).Rotation().Yaw, 0.f);
	const FTransform AceTransform(TowardsPlayer, M_Layout.AceLocation);
	AEnemyAceEncounter* const Encounter = GetWorld()->SpawnActorDeferred<AEnemyAceEncounter>(
		AEnemyAceEncounter::StaticClass(), AceTransform);
	if (not IsValid(Encounter))
	{
		return nullptr;
	}
	Encounter->ConfigureEncounter(TEXT("WidowTest"), MakeMeeting(AceTransform, M_Layout.ExitLocation));
	Encounter->FinishSpawning(AceTransform);
	Encounter->StartEncounter();
	M_Encounter = Encounter;
	if (bSpawnPlayerTanks)
	{
		SpawnPlayerForce();
	}
	ShowMessage(FString::Printf(TEXT("The Widow is %.0f m away, her exit %.0f m behind her."),
	                            FVector::Dist2D(M_Layout.PlayerLocation, M_Layout.AceLocation) / CmPerMetre,
	                            FVector::Dist2D(M_Layout.AceLocation, M_Layout.ExitLocation) / CmPerMetre));
	return Encounter;
}

void UEnemyAceTestSetupSubsystem::ClearLastTry()
{
	if (M_Encounter.IsValid())
	{
		M_Encounter->RemoveEncounter();
	}
	for (const TWeakObjectPtr<ATankMaster>& PlayerTank : M_PlayerTanks)
	{
		if (PlayerTank.IsValid())
		{
			PlayerTank->Destroy();
		}
	}
	M_PlayerTanks.Reset();
}

void UEnemyAceTestSetupSubsystem::SpawnPlayerForce()
{
	using namespace EnemyAceTestSetupPrivate;
	const FRotator TowardsAce(0.f, (M_Layout.AceLocation - M_Layout.PlayerLocation).Rotation().Yaw, 0.f);
	const FVector Sideways = TowardsAce.RotateVector(FVector::RightVector);
	const TCHAR* const Force[] = {PantherPath, TigerPath, PantherPath, PantherPath};
	const int32 ForceSize = UE_ARRAY_COUNT(Force);
	for (int32 TankIndex = 0; TankIndex < ForceSize; ++TankIndex)
	{
		const float Offset = (TankIndex - 0.5f * (ForceSize - 1)) * PlayerTankSpacing;
		SpawnPlayerTank(Force[TankIndex], M_Layout.PlayerLocation + Sideways * Offset, TowardsAce.Yaw);
	}
}

ATankMaster* UEnemyAceTestSetupSubsystem::SpawnPlayerTank(const TCHAR* ClassPath, const FVector& Location,
                                                          const float Yaw)
{
	using namespace EnemyAceTestSetupPrivate;
	UClass* const TankClass = LoadClass<ATankMaster>(nullptr, ClassPath);
	if (not IsValid(TankClass))
	{
		ShowMessage(FString::Printf(TEXT("Could not load %s"), ClassPath));
		return nullptr;
	}
	FVector SpawnLocation = Location;
	UConvoyRouteLibrary::ProjectToVehicleNavmesh(GetWorld(), Location, SpawnLocation);
	SpawnLocation.Z += SpawnHeight;
	ATankMaster* const Tank = Cast<ATankMaster>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), TankClass, FTransform(FRotator(0.f, Yaw, 0.f), SpawnLocation), HumanPlayer,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn));
	if (IsValid(Tank))
	{
		M_PlayerTanks.Add(Tank);
	}
	return Tank;
}

// ---------------------------------------------------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------------------------------------------------

bool UEnemyAceTestSetupSubsystem::FindCameraGround(FVector& OutLocation) const
{
	const APlayerController* const PlayerController = GetWorld()->GetFirstPlayerController();
	const APawn* const CameraPawn = IsValid(PlayerController) ? PlayerController->GetPawn() : nullptr;
	if (not IsValid(CameraPawn))
	{
		return false;
	}
	const FVector TraceOffset(0.f, 0.f, EnemyAceTestSetupPrivate::GroundTraceHalfHeight);
	const FVector CameraLocation = CameraPawn->GetActorLocation();
	FHitResult Ground;
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(EnemyAceTestGround), false);
	const bool bHasGround = GetWorld()->LineTraceSingleByObjectType(
		Ground, CameraLocation + TraceOffset, CameraLocation - TraceOffset,
		FCollisionObjectQueryParams(ECC_WorldStatic), QueryParams);
	return UConvoyRouteLibrary::ProjectToVehicleNavmesh(GetWorld(), bHasGround ? Ground.ImpactPoint : CameraLocation,
	                                                    OutLocation);
}

bool UEnemyAceTestSetupSubsystem::FindLayout(const float RunDistance, FEnemyAceTestLayout& OutLayout) const
{
	using namespace EnemyAceTestSetupPrivate;
	if (not FindCameraGround(OutLayout.PlayerLocation))
	{
		return false;
	}
	for (float Yaw = 0.f; Yaw < FullTurn; Yaw += YawStep)
	{
		const FVector Wanted = OutLayout.PlayerLocation + FRotator(0.f, Yaw, 0.f).Vector() * AceDistance;
		if (UConvoyRouteLibrary::ProjectToVehicleNavmesh(GetWorld(), Wanted, OutLayout.AceLocation)
			&& GetIsDirectDrive(OutLayout.PlayerLocation, OutLayout.AceLocation)
			&& FindExit(OutLayout.AceLocation, Yaw, RunDistance, OutLayout.ExitLocation))
		{
			return true;
		}
	}
	return false;
}

bool UEnemyAceTestSetupSubsystem::FindExit(const FVector& AceLocation, const float AwayYaw, const float RunDistance,
                                           FVector& OutExit) const
{
	using namespace EnemyAceTestSetupPrivate;
	for (const float Turn : ExitTurns)
	{
		const FVector Wanted = AceLocation + FRotator(0.f, AwayYaw + Turn, 0.f).Vector() * RunDistance;
		if (UConvoyRouteLibrary::ProjectToVehicleNavmesh(GetWorld(), Wanted, OutExit)
			&& FVector::Dist2D(OutExit, Wanted) <= MaxProjectionShift && GetIsDirectDrive(AceLocation, OutExit))
		{
			return true;
		}
	}
	return false;
}

bool UEnemyAceTestSetupSubsystem::GetIsDirectDrive(const FVector& Start, const FVector& Goal) const
{
	TArray<FVector> Path;
	if (not UConvoyRouteLibrary::FindChainedVehiclePath(GetWorld(), Start, Goal, Path))
	{
		return false;
	}
	double Length = 0.0;
	for (int32 PointIndex = 1; PointIndex < Path.Num(); ++PointIndex)
	{
		Length += FVector::Dist2D(Path[PointIndex - 1], Path[PointIndex]);
	}
	return Length <= FVector::Dist2D(Start, Goal) * EnemyAceTestSetupPrivate::MaxDetour;
}
