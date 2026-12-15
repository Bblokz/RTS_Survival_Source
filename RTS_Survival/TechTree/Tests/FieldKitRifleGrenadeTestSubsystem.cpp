// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "FieldKitRifleGrenadeTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "EngineUtils.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/RifleGrenade/RifleGrenadeComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ResearchTechnologyAbilityComponent/ResearchTechnologyAbilityComp.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSRifleGrenadeTest, Log, All);

namespace FieldKitRifleGrenadeTestPrivate
{
	constexpr ETechnology KitTechnology = ETechnology::Tech_FieldKit_RifleGrenadeVolley;
	constexpr EGrenadeAbilityType VolleyType = EGrenadeAbilityType::RifleGrenadeVolley;
	constexpr uint8 TestPlayer = 1;
	constexpr uint8 EnemyPlayer = 2;
	constexpr float StartDelaySeconds = 2.f;
	constexpr float SquadTimeoutSeconds = 40.f;
	constexpr double TechMapTimeoutRealSeconds = 30.0;
	constexpr float AfterResearchSeconds = 3.f;
	const FVector2D DefaultAnchor = FVector2D(16796.f, -15808.f);
	constexpr float GroundTraceHalfHeight = 200000.f;

	// Layout along +X: the Jager-Trupps, open ground, the wall (running along Y), the Mosins close behind it.
	// Well inside the 3200 volley range, so the riflemen fire from where they stand.
	constexpr float RiflesDistanceBeforeWall = 2200.f;
	constexpr float RifleSquadSpacing = 650.f;
	constexpr int32 RifleSquadCount = 2;
	constexpr float MosinDistanceBehindWall = 700.f;
	constexpr float MosinSquadSpacing = 700.f;
	constexpr int32 WallPieceCount = 2;
	constexpr float SniperLoftDistanceBehindRifles = 2200.f;

	// Volleys and checks in frames of the fixed -fps=30 step: 20 s of film is 600 frames.
	constexpr int32 FramesPerSecond = 30;
	const TArray<int32> VolleyOrderFrames = {20, 215, 400};
	// Order, about 1 s of clip to the shot, and up to about 4 s of flight when a wall makes the lob steeper.
	constexpr int32 VolleyCheckDelayFrames = 185;
	// The clip fires 1 s in: the pose is logged half a second later, while the rifle is still raised.
	constexpr int32 PoseLogFrameAfterOrder = 45;
	const FString FireClipName = TEXT("AN_RifleGrenade_HighAngleFire");

	FString GetMontageClipName(const UAnimMontage* Montage)
	{
		if (not IsValid(Montage) || Montage->SlotAnimTracks.IsEmpty()
			|| Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.IsEmpty())
		{
			return TEXT("none");
		}
		const UAnimSequenceBase* Clip = Montage->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference();
		return IsValid(Clip) ? Clip->GetName() : TEXT("none");
	}
	constexpr int32 TrackPitchFrames = 90;
	constexpr int32 FilmFrames = 600;
	constexpr float WallCrossingHalfWidth = 90.f;
	constexpr float MinimumRaisedRiflePitch = 35.f;

	const TCHAR* const RifleSquadClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/JagerTrupp/Squad_Ger_JagerTrupp"
			".Squad_Ger_JagerTrupp_C");
	const TCHAR* const MosinSquadClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const WallClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/"
			"Rus_Building_Wall_Soviet.Rus_Building_Wall_Soviet_C");
	const TCHAR* const SniperLoftClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Barracks/SniperLoft/"
		"Ger_Bxp_BarracksSniperLoft.Ger_Bxp_BarracksSniperLoft_C");
	const TCHAR* const KitMeshSuffix = TEXT("_Schiessbecher");

	constexpr int32 VideoWidth = 1920;
	constexpr int32 VideoHeight = 1080;

	/** One camera shot of the film: from frame StartFrame on, a slow move from From to To, looking at LookAt. */
	struct FVideoShot
	{
		int32 StartFrame = 0;
		int32 EndFrame = 0;
		FVector From = FVector::ZeroVector;
		FVector To = FVector::ZeroVector;
		FVector LookAt = FVector::ZeroVector;
		float FieldOfView = 60.f;
	};
}

bool UFieldKitRifleGrenadeTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), TEXT("FieldKitRifleGrenadeValidate"));
}

TStatId UFieldKitRifleGrenadeTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitRifleGrenadeTestSubsystem, STATGROUP_Tickables);
}

void UFieldKitRifleGrenadeTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Phase)
	{
	case EFieldKitRifleGrenadeTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EFieldKitRifleGrenadeTestPhase::WaitingForSquads:
		TickWaitingForSquads();
		return;
	case EFieldKitRifleGrenadeTestPhase::WaitingForTechMap:
		TickWaitingForTechMap();
		return;
	case EFieldKitRifleGrenadeTestPhase::AfterResearch:
		TickAfterResearch();
		return;
	case EFieldKitRifleGrenadeTestPhase::Volleys:
		TickVolleys();
		return;
	case EFieldKitRifleGrenadeTestPhase::Finished:
		return;
	}
}

void UFieldKitRifleGrenadeTestSubsystem::Check(const bool bCondition, const FString& Description,
                                               const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSRifleGrenadeTest, Display, TEXT("RTS_RIFLEGRENADE CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSRifleGrenadeTest, Error, TEXT("RTS_RIFLEGRENADE CHECK FAIL %s %s"), *Description, *Details);
}

float UFieldKitRifleGrenadeTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

void UFieldKitRifleGrenadeTestSubsystem::EnterPhase(const EFieldKitRifleGrenadeTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = GetNow();
}

void UFieldKitRifleGrenadeTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSRifleGrenadeTest, Display, TEXT("RTS_RIFLEGRENADE RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	M_Phase = EFieldKitRifleGrenadeTestPhase::Finished;
	FDamageMapTestHooks::OnDamageApplied().Remove(M_DamageReportHandle);
	if (APlayerController* Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UFieldKitRifleGrenadeTestSubsystem::TickWaitingForStart()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return;
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	if (M_PhaseStartSeconds < 0.f)
	{
		M_PhaseStartSeconds = GetNow();
		return;
	}
	if (GetNow() - M_PhaseStartSeconds < StartDelaySeconds)
	{
		return;
	}
	FString VideoDirectory;
	if (FParse::Value(FCommandLine::Get(), TEXT("FieldKitRifleGrenadeVideo="), VideoDirectory))
	{
		M_VideoDirectory = VideoDirectory;
		IFileManager::Get().MakeDirectory(*M_VideoDirectory, true);
	}
	if (not GetGroundAt(DefaultAnchor, M_Anchor))
	{
		M_Anchor = FVector(DefaultAnchor.X, DefaultAnchor.Y, 0.f);
	}
	SpawnScene();
	EnterPhase(EFieldKitRifleGrenadeTestPhase::WaitingForSquads);
}

void UFieldKitRifleGrenadeTestSubsystem::SpawnScene()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	UWorld* World = GetWorld();
	M_WallLineX = M_Anchor.X;
	SpawnWalls();
	SpawnSniperLoft();
	for (int32 SquadIndex = 0; SquadIndex < RifleSquadCount; ++SquadIndex)
	{
		const float SideOffset = (SquadIndex - 0.5f * (RifleSquadCount - 1)) * RifleSquadSpacing;
		const FVector RifleLocation = M_Anchor + FVector(-RiflesDistanceBeforeWall, SideOffset, 0.f);
		ASquadController* Rifles = Cast<ASquadController>(FGrenadeTestHelpers::SpawnUnitForPlayer(
			*World, RifleSquadClassPath, FTransform(FRotator::ZeroRotator, RifleLocation), TestPlayer));
		Check(IsValid(Rifles), TEXT("jager_trupp_spawned"), FString::FromInt(SquadIndex));
		M_RifleSquads.Add(Rifles);
	}
	for (int32 SquadIndex = 0; SquadIndex < 2; ++SquadIndex)
	{
		const float SideOffset = (SquadIndex == 0 ? -0.5f : 0.5f) * MosinSquadSpacing;
		const FVector MosinLocation = M_Anchor + FVector(MosinDistanceBehindWall, SideOffset, 0.f);
		ASquadController* Mosins = Cast<ASquadController>(FGrenadeTestHelpers::SpawnUnitForPlayer(
			*World, MosinSquadClassPath, FTransform(FRotator(0.f, 180.f, 0.f), MosinLocation), EnemyPlayer));
		Check(IsValid(Mosins), TEXT("mosin_squad_spawned"), FString::FromInt(SquadIndex));
		M_MosinSquads.Add(Mosins);
	}
}

ABuildingExpansion* UFieldKitRifleGrenadeTestSubsystem::SpawnWall(const FVector& Location, const float Yaw)
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	UWorld* World = GetWorld();
	UClass* WallClass = LoadClass<ABuildingExpansion>(nullptr, WallClassPath);
	if (not IsValid(World) || not IsValid(WallClass))
	{
		return nullptr;
	}
	const FRotator Rotation(0.f, Yaw, 0.f);
	ABuildingExpansion* Wall = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*World, WallClass, FTransform(Rotation, Location), EnemyPlayer, ESpawnActorCollisionHandlingMethod::AlwaysSpawn,
		[](AActor& Actor)
		{
			CastChecked<ABuildingExpansion>(&Actor)->PrepareForStandaloneConstruction();
		}));
	if (not IsValid(Wall))
	{
		return nullptr;
	}
	Wall->StartFieldDefenseConstruction(Location, Rotation);
	Wall->FinishFieldDefenseConstruction();
	return Wall;
}

void UFieldKitRifleGrenadeTestSubsystem::SpawnWalls()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	// The piece's long side must run along Y, across the line of fire; measure it once and turn it if needed.
	ABuildingExpansion* Probe = SpawnWall(M_Anchor, 0.f);
	Check(IsValid(Probe), TEXT("wall_spawned"));
	if (not IsValid(Probe))
	{
		return;
	}
	FVector Origin;
	FVector Extent;
	Probe->GetActorBounds(true, Origin, Extent);
	const bool bLongSideAlongY = Extent.Y >= Extent.X;
	const float Yaw = bLongSideAlongY ? 0.f : 90.f;
	const float PieceLength = 2.f * FMath::Max(Extent.X, Extent.Y);
	Probe->Destroy();
	M_WallTopZ = TNumericLimits<float>::Lowest();
	M_WallSpanY = FVector2D(TNumericLimits<float>::Max(), TNumericLimits<float>::Lowest());
	for (int32 PieceIndex = 0; PieceIndex < WallPieceCount; ++PieceIndex)
	{
		const float AlongY = (PieceIndex - 0.5f * (WallPieceCount - 1)) * PieceLength;
		FVector Ground;
		const FVector2D Spot(M_Anchor.X, M_Anchor.Y + AlongY);
		if (not GetGroundAt(Spot, Ground))
		{
			Ground = FVector(Spot, M_Anchor.Z);
		}
		ABuildingExpansion* Wall = SpawnWall(Ground, Yaw);
		if (not IsValid(Wall))
		{
			continue;
		}
		Wall->GetActorBounds(true, Origin, Extent);
		M_WallTopZ = FMath::Max(M_WallTopZ, static_cast<float>(Origin.Z + Extent.Z));
		M_WallSpanY.X = FMath::Min(M_WallSpanY.X, static_cast<float>(Origin.Y - Extent.Y));
		M_WallSpanY.Y = FMath::Max(M_WallSpanY.Y, static_cast<float>(Origin.Y + Extent.Y));
		M_Walls.Add(Wall);
	}
	Check(M_Walls.Num() == WallPieceCount, TEXT("walls_built"),
	      FString::Printf(TEXT("pieces=%d yaw=%.0f length=%.0f wall_height=%.0f"), M_Walls.Num(), Yaw, PieceLength,
	                      M_WallTopZ - M_Anchor.Z));
}

void UFieldKitRifleGrenadeTestSubsystem::SpawnSniperLoft()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	UWorld* World = GetWorld();
	UClass* SniperLoftClass = LoadClass<ABuildingExpansion>(nullptr, SniperLoftClassPath);
	if (not IsValid(World) || not IsValid(SniperLoftClass))
	{
		Check(false, TEXT("sniper_loft_class_loaded"));
		return;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Location = M_Anchor - FVector(RiflesDistanceBeforeWall + SniperLoftDistanceBehindRifles, 0.f, 0.f);
	ABuildingExpansion* SniperLoft = World->SpawnActor<ABuildingExpansion>(
		SniperLoftClass, Location, FRotator::ZeroRotator, SpawnParameters);
	if (not IsValid(SniperLoft))
	{
		Check(false, TEXT("sniper_loft_spawned"));
		return;
	}
	if (URTSComponent* RTSComponent = SniperLoft->GetRTSComponent())
	{
		RTSComponent->SetOwningPlayerRuntime(TestPlayer);
	}
	SniperLoft->StartFieldDefenseConstruction(Location, FRotator::ZeroRotator);
	SniperLoft->FinishFieldDefenseConstruction();
	M_SniperLoft = SniperLoft;
}

void UFieldKitRifleGrenadeTestSubsystem::TickWaitingForSquads()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	bool bAllLoaded = true;
	for (const TWeakObjectPtr<ASquadController>& Squad : M_RifleSquads)
	{
		bAllLoaded &= Squad.IsValid() && Squad->GetIsSquadFullyLoadedAndInitialized();
	}
	for (const TWeakObjectPtr<ASquadController>& Mosins : M_MosinSquads)
	{
		bAllLoaded &= Mosins.IsValid() && Mosins->GetIsSquadFullyLoadedAndInitialized();
	}
	if (not bAllLoaded)
	{
		if (GetNow() - M_PhaseStartSeconds >= SquadTimeoutSeconds)
		{
			Check(false, TEXT("squads_loaded"));
			Finish();
		}
		return;
	}
	for (const TWeakObjectPtr<ASquadController>& Mosins : M_MosinSquads)
	{
		for (ASquadUnit* Soldier : Mosins->GetSquadUnitsChecked())
		{
			FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner(Soldier, EnemyPlayer);
		}
	}
	KeepSoldiersAnimating();
	HoldMosinFire();
	M_DamageReportHandle = FDamageMapTestHooks::OnDamageApplied().AddUObject(
		this, &UFieldKitRifleGrenadeTestSubsystem::OnDamageReported);
	CheckBeforeResearch();
	CheckWallBlocksDirectFire();
	EnterPhase(EFieldKitRifleGrenadeTestPhase::WaitingForTechMap);
}

void UFieldKitRifleGrenadeTestSubsystem::CheckBeforeResearch()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	for (const TWeakObjectPtr<ASquadController>& Squad : M_RifleSquads)
	{
		CheckRifleSquadBeforeResearch(*Squad.Get());
	}
	for (const TWeakObjectPtr<ASquadController>& Mosins : M_MosinSquads)
	{
		Check(not URifleGrenadeComponent::GetIsEligibleSquad(*Mosins.Get()), TEXT("mosin_squad_not_eligible"));
	}
	const UResearchTechnologyAbilityComp* ResearchComp =
		FAbilityHelpers::GetResearchTechnologyAbilityCompOfType(KitTechnology, M_SniperLoft.Get());
	Check(IsValid(ResearchComp), TEXT("sniper_loft_offers_rifle_grenade_research"));
}

void UFieldKitRifleGrenadeTestSubsystem::CheckRifleSquadBeforeResearch(ASquadController& Squad)
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	Check(URifleGrenadeComponent::GetIsEligibleSquad(Squad), TEXT("jager_trupp_is_eligible"), Squad.GetClass()->GetName());
	Check(not IsValid(Squad.FindComponentByClass<URifleGrenadeComponent>()), TEXT("no_volley_before_research"));
	int32 Riflemen = 0;
	for (ASquadUnit* Soldier : Squad.GetSquadUnitsChecked())
	{
		const AInfantryWeaponMaster* Weapon = Soldier->GetInfantryWeapon();
		const UStaticMesh* Mesh = IsValid(Weapon) ? Weapon->GetWeaponMesh() : nullptr;
		Check(IsValid(Mesh) && not Mesh->GetName().EndsWith(KitMeshSuffix), TEXT("default_weapon_before_research"),
		      IsValid(Mesh) ? Mesh->GetName() : TEXT("none"));
		Riflemen += IsValid(URifleGrenadeComponent::FindMuzzleMesh(*Soldier)) ? 1 : 0;
	}
	Check(Riflemen >= 2, TEXT("jager_trupp_has_kar98k_riflemen"), FString::Printf(TEXT("riflemen=%d"), Riflemen));
}

FVector UFieldKitRifleGrenadeTestSubsystem::GetRifleSquadsCentre() const
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	FVector Sum = FVector::ZeroVector;
	int32 Count = 0;
	for (const TWeakObjectPtr<ASquadController>& Squad : M_RifleSquads)
	{
		if (Squad.IsValid())
		{
			Sum += GetSquadCentre(Squad.Get());
			++Count;
		}
	}
	return Count > 0 ? Sum / Count : M_Anchor - FVector(RiflesDistanceBeforeWall, 0.f, 0.f);
}

void UFieldKitRifleGrenadeTestSubsystem::CheckWallBlocksDirectFire()
{
	const UWorld* World = GetWorld();
	const FVector EyeOffset(0.f, 0.f, 150.f);
	const FVector TraceStart = GetRifleSquadsCentre() + EyeOffset;
	int32 BlockedLines = 0;
	int32 Lines = 0;
	for (const TWeakObjectPtr<ASquadController>& Mosins : M_MosinSquads)
	{
		for (ASquadUnit* Soldier : Mosins->GetSquadUnitsChecked())
		{
			FHitResult Hit;
			FCollisionQueryParams Params(TEXT("RifleGrenadeWallLine"), true);
			for (const TWeakObjectPtr<ASquadController>& Squad : M_RifleSquads)
			{
				for (ASquadUnit* Rifleman : Squad->GetSquadUnitsChecked())
				{
					Params.AddIgnoredActor(Rifleman);
				}
			}
			const bool bHit = World->LineTraceSingleByChannel(
				Hit, TraceStart, Soldier->GetActorLocation() + FVector(0.f, 0.f, 60.f), ECC_Visibility, Params);
			++Lines;
			const bool bHitWall = bHit && M_Walls.ContainsByPredicate([&Hit](const TWeakObjectPtr<ABuildingExpansion>& Wall)
			{
				return Wall.Get() == Hit.GetActor();
			});
			BlockedLines += bHitWall ? 1 : 0;
		}
	}
	Check(Lines > 0 && BlockedLines == Lines, TEXT("wall_hides_mosins_from_direct_fire"),
	      FString::Printf(TEXT("blocked=%d/%d"), BlockedLines, Lines));
}

void UFieldKitRifleGrenadeTestSubsystem::TickWaitingForTechMap()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	if (M_TechMapWaitStartRealSeconds < 0.0)
	{
		M_TechMapWaitStartRealSeconds = FPlatformTime::Seconds();
	}
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	const bool bReady = IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(KitTechnology);
	if (not bReady && FPlatformTime::Seconds() - M_TechMapWaitStartRealSeconds < TechMapTimeoutRealSeconds)
	{
		return;
	}
	ResearchKit();
	EnterPhase(EFieldKitRifleGrenadeTestPhase::AfterResearch);
}

void UFieldKitRifleGrenadeTestSubsystem::ResearchKit()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	const bool bInControllerMap = IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(KitTechnology);
	Check(bInControllerMap, TEXT("kit_in_controller_tech_map"));
	Check(IsValid(TechManager), TEXT("tech_manager"));
	// Research the way the player does it; no direct fallback.
	if (bInControllerMap && IsValid(TechManager))
	{
		TechManager->OnTechResearched(KitTechnology);
	}
}

void UFieldKitRifleGrenadeTestSubsystem::TickAfterResearch()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	if (GetNow() - M_PhaseStartSeconds < AfterResearchSeconds)
	{
		return;
	}
	CheckAfterResearch();
	if (not IsValid(GetVolleyComponent(0)))
	{
		Finish();
		return;
	}
	M_Volleys.SetNum(VolleyOrderFrames.Num());
	for (int32 VolleyIndex = 0; VolleyIndex < M_Volleys.Num(); ++VolleyIndex)
	{
		M_Volleys[VolleyIndex].OrderFrame = VolleyOrderFrames[VolleyIndex];
		M_Volleys[VolleyIndex].TargetSquadIndex = VolleyIndex % M_MosinSquads.Num();
	}
	if (GetIsFilming())
	{
		SetupVideoCamera();
	}
	for (int32 SquadIndex = 0; SquadIndex < M_MosinSquads.Num(); ++SquadIndex)
	{
		float Health = 0.f;
		int32 Soldiers = 0;
		GetEnemyState(SquadIndex, Soldiers, Health);
		M_MosinsAtFirstVolley += Soldiers;
	}
	M_VolleyFrame = 0;
	EnterPhase(EFieldKitRifleGrenadeTestPhase::Volleys);
}

void UFieldKitRifleGrenadeTestSubsystem::CheckAfterResearch()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	for (int32 SquadIndex = 0; SquadIndex < M_RifleSquads.Num(); ++SquadIndex)
	{
		CheckRifleSquadAfterResearch(*M_RifleSquads[SquadIndex].Get(), SquadIndex);
	}
	for (const TWeakObjectPtr<ASquadController>& Mosins : M_MosinSquads)
	{
		Check(not IsValid(Mosins->FindComponentByClass<URifleGrenadeComponent>()), TEXT("enemy_mosins_no_volley"));
	}
}

void UFieldKitRifleGrenadeTestSubsystem::CheckRifleSquadAfterResearch(ASquadController& Squad, const int32 SquadIndex)
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	const URifleGrenadeComponent* Volley = GetVolleyComponent(SquadIndex);
	Check(IsValid(Volley), TEXT("volley_component_after_research"));
	Check(FAbilityHelpers::GetGrenadeAbilityCompOfType(VolleyType, &Squad) == Volley,
	      TEXT("volley_found_as_grenade_ability"));
	const bool bHasCard = Squad.GetUnitAbilityEntries().ContainsByPredicate([](const FUnitAbilityEntry& Entry)
	{
		return Entry.AbilityId == EAbilityID::IdThrowGrenade && Entry.CustomType == static_cast<int32>(VolleyType);
	});
	Check(bHasCard, TEXT("volley_card_on_squad"));
	for (ASquadUnit* Soldier : Squad.GetSquadUnitsChecked())
	{
		const AInfantryWeaponMaster* Weapon = Soldier->GetInfantryWeapon();
		const UStaticMesh* Mesh = IsValid(Weapon) ? Weapon->GetWeaponMesh() : nullptr;
		const FString Details = FString::Printf(TEXT("%s mesh=%s"), IsValid(Weapon) ? *Weapon->GetClass()->GetName()
		                                                            : TEXT("none"),
		                                        IsValid(Mesh) ? *Mesh->GetName() : TEXT("none"));
		const bool bRifleman = IsValid(URifleGrenadeComponent::FindMuzzleMesh(*Soldier));
		const bool bShowsCup = IsValid(Weapon) && Weapon->GetHasFieldKitWeaponMesh() && Details.EndsWith(KitMeshSuffix);
		// Riflemen carry the cup and fire; the MG 34 gunner keeps his gun and holds fire.
		Check(bRifleman == bShowsCup, bRifleman ? TEXT("kar98k_shows_cup_launcher") : TEXT("other_gun_keeps_its_mesh"),
		      Details);
		Check(bRifleman == Volley->GetCanUnitThrow(*Soldier), TEXT("only_riflemen_fire"), Details);
	}
}

URifleGrenadeComponent* UFieldKitRifleGrenadeTestSubsystem::GetVolleyComponent(const int32 SquadIndex) const
{
	const ASquadController* Squad = M_RifleSquads.IsValidIndex(SquadIndex) ? M_RifleSquads[SquadIndex].Get() : nullptr;
	return IsValid(Squad) ? Squad->FindComponentByClass<URifleGrenadeComponent>() : nullptr;
}

void UFieldKitRifleGrenadeTestSubsystem::TickVolleys()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	if (not M_RifleSquads.ContainsByPredicate([](const TWeakObjectPtr<ASquadController>& Squad)
	{
		return Squad.IsValid();
	}))
	{
		Check(false, TEXT("jager_trupps_alive"));
		Finish();
		return;
	}
	for (int32 VolleyIndex = 0; VolleyIndex < M_Volleys.Num(); ++VolleyIndex)
	{
		FRifleGrenadeVolleyRecord& Volley = M_Volleys[VolleyIndex];
		if (not Volley.bOrdered && M_VolleyFrame >= Volley.OrderFrame)
		{
			OrderVolley(Volley);
		}
		if (Volley.bOrdered && M_VolleyFrame < Volley.OrderFrame + VolleyCheckDelayFrames)
		{
			TrackVolley(Volley);
		}
		if (Volley.bOrdered && M_VolleyFrame == Volley.OrderFrame + VolleyCheckDelayFrames)
		{
			CheckVolley(Volley, VolleyIndex);
		}
	}
	KeepSoldiersAnimating();
	HoldMosinFire();
	if (GetIsFilming())
	{
		AimVideoCamera();
		SaveVideoFrame();
	}
	++M_VolleyFrame;
	const int32 LastCheckFrame = VolleyOrderFrames.Last() + VolleyCheckDelayFrames;
	if (M_VolleyFrame > FMath::Max(FilmFrames, LastCheckFrame))
	{
		int32 SoldiersAfter = 0;
		for (int32 SquadIndex = 0; SquadIndex < M_MosinSquads.Num(); ++SquadIndex)
		{
			float Health = 0.f;
			int32 Soldiers = 0;
			GetEnemyState(SquadIndex, Soldiers, Health);
			SoldiersAfter += Soldiers;
		}
		UE_LOG(LogRTSRifleGrenadeTest, Display, TEXT("RTS_RIFLEGRENADE SUMMARY mosins %d->%d frames=%d"),
		       M_MosinsAtFirstVolley, SoldiersAfter, M_VolleyFrame);
		Finish();
	}
}

void UFieldKitRifleGrenadeTestSubsystem::OrderVolley(FRifleGrenadeVolleyRecord& Volley)
{
	for (int32 SquadIndex = 0; SquadIndex < M_RifleSquads.Num(); ++SquadIndex)
	{
		ReadyNextVolley(SquadIndex);
	}
	// Both Jager-Trupps fire at the squad with the most soldiers left when the planned one is gone.
	int32 BestSquad = Volley.TargetSquadIndex;
	int32 BestSoldiers = -1;
	for (int32 SquadIndex = 0; SquadIndex < M_MosinSquads.Num(); ++SquadIndex)
	{
		float Health = 0.f;
		int32 Soldiers = 0;
		GetEnemyState(SquadIndex, Soldiers, Health);
		const bool bPlanned = SquadIndex == Volley.TargetSquadIndex && Soldiers > 0;
		if (bPlanned || (BestSoldiers < 0 && Soldiers > 0) || Soldiers > BestSoldiers + 2)
		{
			BestSquad = SquadIndex;
			BestSoldiers = Soldiers;
			if (bPlanned)
			{
				break;
			}
		}
	}
	Volley.TargetSquadIndex = BestSquad;
	GetEnemyState(BestSquad, Volley.EnemySoldiersBefore, Volley.EnemyHealthBefore);
	Volley.TargetLocation = GetSquadCentre(M_MosinSquads[BestSquad].Get());
	Volley.bOrdered = true;
	for (int32 SquadIndex = 0; SquadIndex < M_RifleSquads.Num(); ++SquadIndex)
	{
		ICommands* Commands = Cast<ICommands>(M_RifleSquads[SquadIndex].Get());
		const ECommandQueueError Result = Commands
			                                  ? Commands->ThrowGrenade(Volley.TargetLocation, true,
			                                                           FieldKitRifleGrenadeTestPrivate::VolleyType)
			                                  : ECommandQueueError::CommandDataInvalid;
		Check(Result == ECommandQueueError::NoError, TEXT("volley_order_accepted"),
		      FString::Printf(TEXT("frame=%d squad=%d result=%d target_squad=%d"), M_VolleyFrame, SquadIndex,
		                      static_cast<int32>(Result), BestSquad));
	}
}

void UFieldKitRifleGrenadeTestSubsystem::ReadyNextVolley(const int32 SquadIndex) const
{
	URifleGrenadeComponent* Volley = GetVolleyComponent(SquadIndex);
	if (not IsValid(Volley) || Volley->M_AbilityState != EGrenadeAbilityState::ResupplyingGrenades)
	{
		return;
	}
	// The film fires three volleys inside the proposed cooldown; the test skips the wait the way a cooldown ends.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(Volley->M_CooldownTimerHandle);
	}
	Volley->ResetCooldown();
}

void UFieldKitRifleGrenadeTestSubsystem::TrackVolley(FRifleGrenadeVolleyRecord& Volley)
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	if (M_VolleyFrame < Volley.OrderFrame + TrackPitchFrames)
	{
		TrackRiflePitch(Volley);
	}
	if (M_VolleyFrame == Volley.OrderFrame + PoseLogFrameAfterOrder)
	{
		LogRiflemanPose(Volley);
	}
	for (TActorIterator<AGrenadeActor> It(GetWorld()); It; ++It)
	{
		AGrenadeActor* Grenade = *It;
		if (Grenade->GetGrenadeState() != EGrenadeActorState::Flying)
		{
			continue;
		}
		if (not Volley.GrenadesSeen.Contains(Grenade))
		{
			WatchGrenade(*Grenade);
		}
		Volley.GrenadesSeen.Add(Grenade);
		const FVector Location = Grenade->GetActorLocation();
		Volley.MaxGrenadeHeight = FMath::Max(Volley.MaxGrenadeHeight, static_cast<float>(Location.Z - M_Anchor.Z));
		// Only grenades aimed behind the wall must cross it; a defender who left cover is hit around its end.
		const FVector& Aim = Grenade->M_EndLocation;
		const bool bAimedBehindWall = Aim.X > M_WallLineX && Aim.Y >= M_WallSpanY.X && Aim.Y <= M_WallSpanY.Y;
		Volley.bAnyAimedBehindWall |= bAimedBehindWall;
		if (bAimedBehindWall && FMath::Abs(Location.X - M_WallLineX) <= WallCrossingHalfWidth)
		{
			Volley.MinHeightOverWall = FMath::Min(Volley.MinHeightOverWall, static_cast<float>(Location.Z - M_WallTopZ));
		}
	}
}

void UFieldKitRifleGrenadeTestSubsystem::OnDamageReported(const FMapTestDamageReport& Report) const
{
	// Logs every hit on the Jager-Trupps: the volley is meant to be fired from where the Mosins cannot hit back.
	if (Report.VictimOwner != FieldKitRifleGrenadeTestPrivate::TestPlayer)
	{
		return;
	}
	const AActor* Attacker = Report.AttackingActor.Get();
	const AActor* Victim = Report.Victim.Get();
	UE_LOG(LogRTSRifleGrenadeTest, Display,
	       TEXT("RTS_RIFLEGRENADE JAGER_HIT frame=%d victim=%s attacker_player=%d attacker=%s damage=%.0f killed=%d"),
	       M_VolleyFrame, IsValid(Victim) ? *Victim->GetName() : TEXT("none"), Report.AttackingPlayer,
	       IsValid(Attacker) ? *Attacker->GetName() : TEXT("none"), Report.AppliedDamage, Report.bKilled ? 1 : 0);
}

void UFieldKitRifleGrenadeTestSubsystem::KeepSoldiersAnimating() const
{
	// The optimiser judges soldiers by the player's camera, which sees none of them here: it would stop their
	// animation, and the rifles would never rise. The capture camera and -nullrhi do not count as rendering either.
	TArray<TWeakObjectPtr<ASquadController>> Squads = M_RifleSquads;
	Squads.Append(M_MosinSquads);
	for (const TWeakObjectPtr<ASquadController>& Squad : Squads)
	{
		if (not Squad.IsValid())
		{
			continue;
		}
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			KeepSoldierAnimating(*Soldier);
		}
	}
}

void UFieldKitRifleGrenadeTestSubsystem::HoldMosinFire() const
{
	// Staging: a player's own buildings do not block its own shots, so in a rendered run (where the AI has vision)
	// the Mosins shoot the Jager-Trupps through their own wall and kill riflemen before the volleys are fired. The
	// test measures the volley, so the Mosins hold fire; their weapons re-arm on many events, so this runs every frame.
	for (const TWeakObjectPtr<ASquadController>& Squad : M_MosinSquads)
	{
		if (not Squad.IsValid())
		{
			continue;
		}
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			HoldSoldierFire(*Soldier);
		}
	}
}

void UFieldKitRifleGrenadeTestSubsystem::HoldSoldierFire(const ASquadUnit& Soldier)
{
	AInfantryWeaponMaster* Weapon = Soldier.GetInfantryWeapon();
	if (not IsValid(Weapon))
	{
		return;
	}
	Weapon->DisableAllWeapons();
}

void UFieldKitRifleGrenadeTestSubsystem::KeepSoldierAnimating(ASquadUnit& Soldier)
{
	TInlineComponentArray<URTSOptimizer*> Optimizers(&Soldier);
	for (URTSOptimizer* Optimizer : Optimizers)
	{
		Optimizer->SetOptimizationEnabled(false);
	}
	USkeletalMeshComponent* SoldierMesh = Soldier.GetMesh();
	if (not IsValid(SoldierMesh))
	{
		return;
	}
	SoldierMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	SoldierMesh->bPauseAnims = false;
	SoldierMesh->SetComponentTickEnabled(true);
}

void UFieldKitRifleGrenadeTestSubsystem::TrackRiflePitch(FRifleGrenadeVolleyRecord& Volley) const
{
	for (const TWeakObjectPtr<ASquadController>& Squad : M_RifleSquads)
	{
		if (not Squad.IsValid())
		{
			continue;
		}
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			const UStaticMeshComponent* Muzzle = URifleGrenadeComponent::FindMuzzleMesh(*Soldier);
			const FName Socket = URifleGrenadeComponent::GetMuzzleSocketName();
			const float Pitch = IsValid(Muzzle) ? Muzzle->GetSocketRotation(Socket).Pitch : -90.f;
			Volley.MaxRiflePitchDegrees = FMath::Max(Volley.MaxRiflePitchDegrees, Pitch);
		}
	}
}

void UFieldKitRifleGrenadeTestSubsystem::WatchGrenade(AGrenadeActor& Grenade)
{
	UE_LOG(LogRTSRifleGrenadeTest, Display,
	       TEXT("RTS_RIFLEGRENADE ARC frame=%d grenade=%s owner_player=%d arc_height=%.0f flight=%.2fs start=%s end=%s "
		       "raised_by=%s"),
	       M_VolleyFrame, *Grenade.GetName(), Grenade.M_ThrowOwningPlayer, Grenade.M_ArcHeight, Grenade.M_ThrowDuration,
	       *(Grenade.M_StartLocation - M_Anchor).ToCompactString(), *(Grenade.M_EndLocation - M_Anchor).ToCompactString(),
	       Grenade.M_LastArcBlocker.IsEmpty() ? TEXT("nothing") : *Grenade.M_LastArcBlocker);
	if (M_WatchedGrenades.Contains(&Grenade))
	{
		return;
	}
	M_WatchedGrenades.Add(&Grenade);
	Grenade.OnGrenadeExploded.AddUObject(this, &UFieldKitRifleGrenadeTestSubsystem::OnWatchedGrenadeExploded);
}

void UFieldKitRifleGrenadeTestSubsystem::OnWatchedGrenadeExploded(AGrenadeActor* Grenade, const FVector& Location)
{
	float NearestDistance = TNumericLimits<float>::Max();
	float NearestHealth = 0.f;
	for (const TWeakObjectPtr<ASquadController>& Squad : M_MosinSquads)
	{
		if (not Squad.IsValid())
		{
			continue;
		}
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			const UHealthComponent* Health = Soldier->GetHealthComponent();
			const float Distance = FVector::Dist(Soldier->GetActorLocation(), Location);
			if (IsValid(Health) && Distance < NearestDistance)
			{
				NearestDistance = Distance;
				NearestHealth = Health->GetCurrentHealth();
			}
		}
	}
	UE_LOG(LogRTSRifleGrenadeTest, Display,
	       TEXT("RTS_RIFLEGRENADE EXPLODED frame=%d grenade=%s at=%s nearest_mosin=%.0f nearest_health=%.0f "
		       "damage=%.0f radius=%.0f pen=%.0f"),
	       M_VolleyFrame, IsValid(Grenade) ? *Grenade->GetName() : TEXT("none"), *(Location - M_Anchor).ToCompactString(),
	       NearestDistance, NearestHealth, IsValid(Grenade) ? Grenade->M_ThrowSettings.Damage : 0.f,
	       IsValid(Grenade) ? Grenade->M_ThrowSettings.AoeRange : 0.f,
	       IsValid(Grenade) ? Grenade->M_ThrowSettings.FullArmorPen : 0.f);
}

void UFieldKitRifleGrenadeTestSubsystem::LogRiflemanPose(FRifleGrenadeVolleyRecord& Volley) const
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	for (const TWeakObjectPtr<ASquadController>& Squad : M_RifleSquads)
	{
		if (not Squad.IsValid())
		{
			continue;
		}
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			const USkeletalMeshComponent* SoldierMesh = Soldier->GetMesh();
			const UAnimInstance* AnimInstance = IsValid(SoldierMesh) ? SoldierMesh->GetAnimInstance() : nullptr;
			const UAnimMontage* Montage = IsValid(AnimInstance) ? AnimInstance->GetCurrentActiveMontage() : nullptr;
			const UStaticMeshComponent* Muzzle = URifleGrenadeComponent::FindMuzzleMesh(*Soldier);
			const FString ClipName = GetMontageClipName(Montage);
			if (IsValid(Muzzle))
			{
				++Volley.RiflemenAtPoseLog;
				Volley.RiflemenOnFireClip += ClipName == FieldKitRifleGrenadeTestPrivate::FireClipName ? 1 : 0;
			}
			UE_LOG(LogRTSRifleGrenadeTest, Display,
			       TEXT("RTS_RIFLEGRENADE POSE frame=%d soldier=%s rifleman=%d clip=%s position=%.2f tick_option=%d "
				       "muzzle_pitch=%.1f"),
			       M_VolleyFrame, *Soldier->GetName(), IsValid(Muzzle) ? 1 : 0, *ClipName,
			       IsValid(Montage) ? AnimInstance->Montage_GetPosition(Montage) : -1.f,
			       IsValid(SoldierMesh) ? static_cast<int32>(SoldierMesh->VisibilityBasedAnimTickOption) : -1,
			       IsValid(Muzzle) ? Muzzle->GetSocketRotation(URifleGrenadeComponent::GetMuzzleSocketName()).Pitch : 0.f);
		}
	}
}

void UFieldKitRifleGrenadeTestSubsystem::CheckVolley(const FRifleGrenadeVolleyRecord& Volley, const int32 VolleyIndex)
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	int32 SoldiersAfter = 0;
	float HealthAfter = 0.f;
	GetEnemyState(Volley.TargetSquadIndex, SoldiersAfter, HealthAfter);
	const FString Details = FString::Printf(
		TEXT("volley=%d grenades=%d rifle_pitch=%.1f apex=%.0f over_wall=%.0f wall_height=%.0f mosins %d->%d "
			"health %.0f->%.0f mosins_behind_wall=%.0f"), VolleyIndex, Volley.GrenadesSeen.Num(), Volley.MaxRiflePitchDegrees,
		Volley.MaxGrenadeHeight, Volley.MinHeightOverWall, M_WallTopZ - M_Anchor.Z, Volley.EnemySoldiersBefore,
		SoldiersAfter, Volley.EnemyHealthBefore, HealthAfter,
		GetSquadCentre(M_MosinSquads[Volley.TargetSquadIndex].Get()).X - M_WallLineX);
	UE_LOG(LogRTSRifleGrenadeTest, Display, TEXT("RTS_RIFLEGRENADE VOLLEY %s"), *Details);
	Check(Volley.GrenadesSeen.Num() >= 4, TEXT("volley_fired_grenades"), Details);
	Check(Volley.RiflemenAtPoseLog > 0 && Volley.RiflemenOnFireClip == Volley.RiflemenAtPoseLog,
	      TEXT("riflemen_play_high_angle_clip"),
	      FString::Printf(TEXT("%d of %d"), Volley.RiflemenOnFireClip, Volley.RiflemenAtPoseLog));
	Check(Volley.MaxRiflePitchDegrees >= MinimumRaisedRiflePitch, TEXT("rifles_raised_high_to_fire"), Details);
	Check(Volley.MaxGrenadeHeight > M_WallTopZ - M_Anchor.Z, TEXT("grenades_arc_above_wall_height"), Details);
	if (Volley.bAnyAimedBehindWall)
	{
		Check(Volley.MinHeightOverWall > 0.f && Volley.MinHeightOverWall < TNumericLimits<float>::Max(),
		      TEXT("grenades_cross_over_the_wall"), Details);
	}
	if (Volley.EnemySoldiersBefore > 0)
	{
		Check(HealthAfter < Volley.EnemyHealthBefore, TEXT("volley_hurts_mosins_behind_wall"), Details);
	}
}

void UFieldKitRifleGrenadeTestSubsystem::GetEnemyState(const int32 SquadIndex, int32& OutSoldiers,
                                                       float& OutHealth) const
{
	OutSoldiers = 0;
	OutHealth = 0.f;
	ASquadController* Squad = M_MosinSquads.IsValidIndex(SquadIndex) ? M_MosinSquads[SquadIndex].Get() : nullptr;
	if (not IsValid(Squad))
	{
		return;
	}
	for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		const UHealthComponent* Health = IsValid(Soldier) ? Soldier->GetHealthComponent() : nullptr;
		if (IsValid(Health) && Health->GetCurrentHealth() > 0.f)
		{
			++OutSoldiers;
			OutHealth += Health->GetCurrentHealth();
		}
	}
}

FVector UFieldKitRifleGrenadeTestSubsystem::GetSquadCentre(const ASquadController* Squad) const
{
	if (not IsValid(Squad))
	{
		return M_Anchor;
	}
	FVector Sum = FVector::ZeroVector;
	int32 Count = 0;
	for (ASquadUnit* Soldier : const_cast<ASquadController*>(Squad)->GetSquadUnitsChecked())
	{
		Sum += Soldier->GetActorLocation();
		++Count;
	}
	return Count > 0 ? Sum / Count : Squad->GetActorLocation();
}

void UFieldKitRifleGrenadeTestSubsystem::SetupVideoCamera()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	UWorld* World = GetWorld();
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	M_VideoCamera = World->SpawnActor<ASceneCapture2D>(ASceneCapture2D::StaticClass(), FTransform::Identity,
	                                                   SpawnParameters);
	M_VideoTarget = UKismetRenderingLibrary::CreateRenderTarget2D(World, VideoWidth, VideoHeight, RTF_RGBA8_SRGB);
	if (not IsValid(M_VideoCamera) || not IsValid(M_VideoTarget))
	{
		Check(false, TEXT("video_camera_created"));
		M_VideoDirectory.Empty();
		return;
	}
	USceneCaptureComponent2D* Capture = M_VideoCamera->GetCaptureComponent2D();
	Capture->TextureTarget = M_VideoTarget;
	Capture->CaptureSource = SCS_FinalColorLDR;
	Capture->bCaptureEveryFrame = true;
	Capture->bCaptureOnMovement = false;
	Capture->bAlwaysPersistRenderingState = true;
	// The fog of war is a post-process material: the film shows the Mosins behind the wall.
	Capture->ShowFlags.SetPostProcessMaterial(false);
	AimVideoCamera();
}

void UFieldKitRifleGrenadeTestSubsystem::AimVideoCamera()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	if (not IsValid(M_VideoCamera))
	{
		return;
	}
	const float GroundZ = M_Anchor.Z;
	const FVector Rifles = GetRifleSquadsCentre();
	const FVector Mosins = M_Anchor + FVector(MosinDistanceBehindWall, 0.f, 0.f);
	const float MidX = 0.5f * (Rifles.X + Mosins.X);
	const float Y = M_Anchor.Y;
	// 0-6 s profile of the whole field from the side where the riflemen are on the left: the arcs read best side-on.
	// 6-10 s close on the riflemen raising the cup launchers; 10-13 s from behind the Mosins as the grenades drop
	// over the wall onto them; 13-20 s high three-quarter view of the last volley.
	const TArray<FVideoShot> Shots = {
		{0, 180, FVector(MidX + 300.f, Y + 3700.f, GroundZ + 650.f), FVector(MidX - 300.f, Y + 3500.f, GroundZ + 700.f),
		 FVector(MidX, Y, GroundZ + 520.f), 70.f},
		{180, 300, Rifles + FVector(750.f, -900.f, 110.f), Rifles + FVector(620.f, -800.f, 130.f),
		 Rifles + FVector(0.f, -120.f, 175.f), 55.f},
		{300, 390, FVector(M_WallLineX + 1900.f, Y - 1400.f, GroundZ + 450.f),
		 FVector(M_WallLineX + 1700.f, Y - 1100.f, GroundZ + 420.f), FVector(M_WallLineX + 450.f, Y, GroundZ + 330.f),
		 60.f},
		{390, FilmFrames, FVector(Rifles.X - 1300.f, Y - 2700.f, GroundZ + 1700.f),
		 FVector(Rifles.X - 900.f, Y - 2500.f, GroundZ + 1500.f), FVector(M_WallLineX - 500.f, Y, GroundZ + 250.f),
		 62.f}
	};
	const FVideoShot* Shot = &Shots.Last();
	for (const FVideoShot& Candidate : Shots)
	{
		if (M_VolleyFrame >= Candidate.StartFrame && M_VolleyFrame < Candidate.EndFrame)
		{
			Shot = &Candidate;
			break;
		}
	}
	const float Alpha = FMath::Clamp(static_cast<float>(M_VolleyFrame - Shot->StartFrame)
	                                 / FMath::Max(1, Shot->EndFrame - Shot->StartFrame), 0.f, 1.f);
	const FVector Location = FMath::Lerp(Shot->From, Shot->To, FMath::SmoothStep(0.f, 1.f, Alpha));
	M_VideoCamera->SetActorLocationAndRotation(Location, (Shot->LookAt - Location).Rotation());
	M_VideoCamera->GetCaptureComponent2D()->FOVAngle = Shot->FieldOfView;
}

void UFieldKitRifleGrenadeTestSubsystem::SaveVideoFrame()
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	if (not IsValid(M_VideoTarget) || M_VolleyFrame >= FilmFrames)
	{
		return;
	}
	UKismetRenderingLibrary::ExportRenderTarget(GetWorld(), M_VideoTarget, M_VideoDirectory,
	                                            FString::Printf(TEXT("frame_%04d.png"), M_VolleyFrame));
}

bool UFieldKitRifleGrenadeTestSubsystem::GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const
{
	using namespace FieldKitRifleGrenadeTestPrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const FVector Start(Location2D.X, Location2D.Y, GroundTraceHalfHeight);
	const FVector End(Location2D.X, Location2D.Y, -GroundTraceHalfHeight);
	FHitResult GroundHit;
	const FCollisionObjectQueryParams ObjectParams(ECC_WorldStatic);
	if (not World->LineTraceSingleByObjectType(GroundHit, Start, End, ObjectParams))
	{
		return false;
	}
	OutGround = GroundHit.Location;
	return true;
}

#else

bool UFieldKitRifleGrenadeTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UFieldKitRifleGrenadeTestSubsystem::Tick(float DeltaTime) {}
TStatId UFieldKitRifleGrenadeTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitRifleGrenadeTestSubsystem, STATGROUP_Tickables);
}

#endif
