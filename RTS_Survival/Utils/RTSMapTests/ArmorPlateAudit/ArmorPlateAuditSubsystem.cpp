// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ArmorPlateAuditSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBalance.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSArmorPlateAudit, Log, All);

namespace ArmorPlateAuditConstants
{
	const TCHAR* const AuditSwitch = TEXT("ArmorPlateAudit");
	const TCHAR* const ListSwitch = TEXT("ArmorPlateAuditList=");
	const TCHAR* const AsDrawnSwitch = TEXT("ArmorPlateAuditAsDrawn");
	const TCHAR* const AsDrawnSuffix = TEXT("@asdrawn");
	// Lines "<VehicleName> aim x,y,z ...", "<VehicleName> plate <slot> <index> loc|rot|scale|boxmin|boxmax|type|armour|addon
	// <value>" (rot is pitch,yaw,roll) or "<VehicleName> plate <slot> add <type> <armour>": a new plate at the end of the
	// slot, unit scale with a +-32 box, placed by later edits of its index.
	const TCHAR* const WhatIfSwitch = TEXT("ArmorPlateAuditWhatIf=");
	const TCHAR* const AnchorClassPrefix = TEXT("BP_UnitImage_LandscapeAnchor");
	const FName DifficultyButtonName(TEXT("M_NormalDifficultyButton"));

	// Real seconds: the HUD and start widget need a moment before the game can be started.
	constexpr double HudBuildSeconds = 5.0;
	constexpr double MaxStartSeconds = 60.0;
	// Game seconds. Modules finalize a tick after the turrets register; a vehicle that never finalizes is audited
	// after the wait and reported. Kept short: the map's artillery and infantry can kill a tank within two seconds.
	constexpr float LandingSeconds = 0.5f;
	constexpr float MaxModuleWaitSeconds = 3.f;

	constexpr float SpawnHeight = 150.f;
	constexpr float GroundTraceHalfHeight = 5000.f;
	// Probe shells start this far outside the registered meshes' bounds.
	constexpr float ProbeStartMargin = 300.f;
	constexpr float ProbePenetration = 100.f;

	// Along the side as a fraction of the length (sides) or width (front and rear), from the centre.
	const TArray<float> SideAlongFractions = {-0.4f, -0.2f, 0.f, 0.2f, 0.4f};
	const TArray<float> FrontAlongFractions = {-0.25f, 0.f, 0.25f};
	// Height as a fraction of the registered meshes' height, from their bottom.
	// Render bounds reach above the armoured hull (antennas, crew, guns), so the probes stay in the lower half.
	const TArray<float> HeightFractions = {0.2f, 0.35f, 0.5f};

	// Shell probes: shooters on a ring around the vehicle, muzzle above the ground, firing at the tank's aim points.
	constexpr int32 ShellAzimuthSteps = 36;
	constexpr float ShellAzimuthStepDegrees = 10.f;
	// Turret shell grid: the front arc of the turret, across its width and height (fractions of its own bounds).
	const TArray<float> TurretAzimuthsDegrees = {-45.f, -30.f, -15.f, 0.f, 15.f, 30.f, 45.f};
	const TArray<float> TurretWidthFractions = {-0.4f, -0.2f, 0.f, 0.2f, 0.4f};
	const TArray<float> TurretHeightFractions = {0.15f, 0.3f, 0.5f, 0.7f, 0.85f};
	// Hull front grid: the same width and height pattern on the hull, out to the front corners.
	const TArray<float> HullFrontAzimuthsDegrees = {-60.f, -45.f, -30.f, -15.f, 0.f, 15.f, 30.f, 45.f, 60.f};
	constexpr float ShellShooterDistance = 2500.f;
	constexpr float ShellMuzzleHeight = 180.f;
	// The shell flies this far past the aim point before the probe gives up.
	constexpr float ShellOverflightDistance = 1500.f;
	// Typical medium gun penetration at range; only labels which hits would bounce.
	constexpr float ShellReferencePenetration = 100.f;

	/** Which way a plate faces on the vehicle; Neutral plates may be hit from several sides. */
	enum class EPlateFacing : uint8
	{
		Left,
		Right,
		Front,
		Rear,
		// Turret_SidesAndRear: every side but the front.
		SidesAndRear,
		Neutral
	};

	EPlateFacing GetPlateFacing(const EArmorPlate Plate)
	{
		switch (Plate)
		{
		case EArmorPlate::Plate_SideLeft:
		case EArmorPlate::Plate_SideLowerLeft:
		case EArmorPlate::Turret_SideLeft:
			return EPlateFacing::Left;
		case EArmorPlate::Plate_SideRight:
		case EArmorPlate::Plate_SideLowerRight:
		case EArmorPlate::Turret_SideRight:
			return EPlateFacing::Right;
		case EArmorPlate::Plate_Front:
		case EArmorPlate::Plate_FrontUpperGlacis:
		case EArmorPlate::Plate_FrontLowerGlacis:
		case EArmorPlate::Turret_Front:
		case EArmorPlate::Turret_Mantlet:
			return EPlateFacing::Front;
		case EArmorPlate::Plate_Rear:
		case EArmorPlate::Plate_RearLowerGlacis:
		case EArmorPlate::Plate_RearUpperGlacis:
		case EArmorPlate::Turret_Rear:
			return EPlateFacing::Rear;
		case EArmorPlate::Turret_SidesAndRear:
			return EPlateFacing::SidesAndRear;
		default:
			return EPlateFacing::Neutral;
		}
	}

	/** Which way a hit surface faces in its mesh's space (+X forward, +Y right); Neutral for roofs and floors. */
	EPlateFacing GetSurfaceFacing(const FVector& LocalNormal)
	{
		constexpr float RoofNormalZ = 0.8f;
		if (FMath::Abs(LocalNormal.Z) > RoofNormalZ)
		{
			return EPlateFacing::Neutral;
		}
		const float HeadingDegrees = FMath::RadiansToDegrees(FMath::Atan2(LocalNormal.Y, LocalNormal.X));
		constexpr float FrontHalfArcDegrees = 45.f;
		constexpr float RearHalfArcDegrees = 135.f;
		if (FMath::Abs(HeadingDegrees) <= FrontHalfArcDegrees)
		{
			return EPlateFacing::Front;
		}
		if (FMath::Abs(HeadingDegrees) >= RearHalfArcDegrees)
		{
			return EPlateFacing::Rear;
		}
		return HeadingDegrees > 0.f ? EPlateFacing::Right : EPlateFacing::Left;
	}

	const TCHAR* GetFacingName(const EPlateFacing Facing)
	{
		switch (Facing)
		{
		case EPlateFacing::Front:
			return TEXT("front");
		case EPlateFacing::Rear:
			return TEXT("rear");
		case EPlateFacing::Left:
			return TEXT("left");
		case EPlateFacing::Right:
			return TEXT("right");
		default:
			return TEXT("top");
		}
	}

	/** A plate the hit surface cannot belong to: a front face read as side or rear armour, and the reverse. */
	bool GetIsPlateWrongForFace(const EArmorPlate Plate, const EPlateFacing Face)
	{
		const EPlateFacing PlateFacing = GetPlateFacing(Plate);
		switch (Face)
		{
		case EPlateFacing::Front:
			return PlateFacing == EPlateFacing::Left || PlateFacing == EPlateFacing::Right
				|| PlateFacing == EPlateFacing::Rear || PlateFacing == EPlateFacing::SidesAndRear;
		case EPlateFacing::Rear:
			return PlateFacing == EPlateFacing::Front;
		case EPlateFacing::Left:
			return PlateFacing == EPlateFacing::Right;
		case EPlateFacing::Right:
			return PlateFacing == EPlateFacing::Left;
		default:
			return false;
		}
	}

	const TCHAR* GetShellVerdictName(const EArmorPlateAuditShellVerdict Verdict)
	{
		switch (Verdict)
		{
		case EArmorPlateAuditShellVerdict::Ok:
			return TEXT("ok");
		case EArmorPlateAuditShellVerdict::Bounce:
			return TEXT("bounce");
		case EArmorPlateAuditShellVerdict::WrongFace:
			return TEXT("WRONG_FACE");
		case EArmorPlateAuditShellVerdict::Unregistered:
			return TEXT("UNREGISTERED");
		case EArmorPlateAuditShellVerdict::Ghost:
			return TEXT("GHOST");
		default:
			return TEXT("miss");
		}
	}

	const TCHAR* GetSideName(const EArmorPlateAuditSide Side)
	{
		switch (Side)
		{
		case EArmorPlateAuditSide::Left:
			return TEXT("left");
		case EArmorPlateAuditSide::Right:
			return TEXT("right");
		case EArmorPlateAuditSide::Front:
			return TEXT("front");
		default:
			return TEXT("rear");
		}
	}

	// Out: the facing that must never resolve from this side, and the two facings that are only noted.
	void GetForbiddenAndNotedFacings(const EArmorPlateAuditSide Side, EPlateFacing& OutForbidden,
	                                 EPlateFacing& OutNotedA, EPlateFacing& OutNotedB)
	{
		const bool bIsSideProbe = Side == EArmorPlateAuditSide::Left || Side == EArmorPlateAuditSide::Right;
		OutNotedA = bIsSideProbe ? EPlateFacing::Front : EPlateFacing::Left;
		OutNotedB = bIsSideProbe ? EPlateFacing::Rear : EPlateFacing::Right;
		switch (Side)
		{
		case EArmorPlateAuditSide::Left:
			OutForbidden = EPlateFacing::Right;
			return;
		case EArmorPlateAuditSide::Right:
			OutForbidden = EPlateFacing::Left;
			return;
		case EArmorPlateAuditSide::Front:
			OutForbidden = EPlateFacing::Rear;
			return;
		default:
			OutForbidden = EPlateFacing::Front;
		}
	}

	FString GetMeshAssetName(const UMeshComponent* Mesh)
	{
		if (const UStaticMeshComponent* const StaticMeshComponent = Cast<UStaticMeshComponent>(Mesh))
		{
			return GetNameSafe(StaticMeshComponent->GetStaticMesh());
		}
		if (const USkeletalMeshComponent* const SkeletalMeshComponent = Cast<USkeletalMeshComponent>(Mesh))
		{
			return GetNameSafe(SkeletalMeshComponent->GetSkeletalMeshAsset());
		}
		return TEXT("none");
	}

	FString GetPlateName(const EArmorPlate Plate)
	{
		return UEnum::GetValueAsString(Plate).Replace(TEXT("EArmorPlate::"), TEXT(""));
	}

	/** The first plate (lookup order) whose box holds the hit; INDEX_NONE when the armour falls back to the nearest
	 * box centre. */
	int32 FindContainingPlate(const FArmorSettings* Plates, const int32 PlateCount, const FTransform& MeshTransform,
	                          const FVector& WorldHit)
	{
		for (int32 PlateIndex = 0; PlateIndex < PlateCount; ++PlateIndex)
		{
			const FTransform WorldArmorTransform = Plates[PlateIndex].ArmorBoxTransform * MeshTransform;
			if (Plates[PlateIndex].ArmorBox.IsInside(WorldArmorTransform.InverseTransformPosition(WorldHit)))
			{
				return PlateIndex;
			}
		}
		return INDEX_NONE;
	}

	/** Whether a plate of this facing may cover a surface of that facing. */
	bool GetCanPlateCoverFace(const EPlateFacing PlateFacing, const EPlateFacing Face)
	{
		if (Face == EPlateFacing::Front)
		{
			return PlateFacing == EPlateFacing::Front;
		}
		return PlateFacing == Face || PlateFacing == EPlateFacing::SidesAndRear;
	}

	/**
	 * @brief Where a shell hit sits in the plate setup and, for a wrong face, two ways to fix it.
	 * grow=<index>:<point>:<cm>: the cheapest plate of the face's facing that the lookup reaches before the box that
	 * holds the hit; <point> is the hit in that plate's authored box space (what a Make Box would need to include), <cm>
	 * roughly how far the box must grow. add=<point>: the hit in the mesh's space, for a new unit-scale plate.
	 * ref=<index>: the plate of the face's facing with the nearest centre, whose type and armour a new plate would copy.
	 * box=-1 means the hit is outside every box and resolves to the nearest box centre.
	 */
	FString DescribeShellBox(const FArmorSetup& Setup, const UPrimitiveComponent* HitComponent, const FVector& WorldHit,
	                         const EPlateFacing Face, const bool bWrongFace)
	{
		const UMeshComponent* const Meshes[] = {Setup.MeshWithArmor0, Setup.MeshWithArmor1, Setup.MeshWithArmor2};
		const FArmorSettings* const PlateArrays[] = {Setup.ArmorSettings0, Setup.ArmorSettings1, Setup.ArmorSettings2};
		const int32 PlateCounts[] = {Setup.NumArmorPlates0, Setup.NumArmorPlates1, Setup.NumArmorPlates2};
		int32 Slot = INDEX_NONE;
		for (int32 MeshSlot = 0; MeshSlot < UE_ARRAY_COUNT(Meshes) && Slot == INDEX_NONE; ++MeshSlot)
		{
			Slot = IsValid(Meshes[MeshSlot]) && Meshes[MeshSlot] == HitComponent ? MeshSlot : INDEX_NONE;
		}
		if (Slot == INDEX_NONE)
		{
			return TEXT("slot=- box=-");
		}
		const FArmorSettings* const Plates = PlateArrays[Slot];
		const int32 PlateCount = PlateCounts[Slot];
		const FTransform MeshTransform = Meshes[Slot]->GetComponentTransform();
		const int32 BoxIndex = FindContainingPlate(Plates, PlateCount, MeshTransform, WorldHit);
		FString Report = FString::Printf(TEXT("slot=%d box=%d"), Slot, BoxIndex);
		if (not bWrongFace)
		{
			return Report;
		}
		const int32 LookupEnd = BoxIndex == INDEX_NONE ? PlateCount : BoxIndex;
		int32 GrowIndex = INDEX_NONE;
		FVector GrowPoint = FVector::ZeroVector;
		float GrowCm = TNumericLimits<float>::Max();
		int32 ReferenceIndex = INDEX_NONE;
		float ReferenceDistanceSquared = TNumericLimits<float>::Max();
		for (int32 PlateIndex = 0; PlateIndex < PlateCount; ++PlateIndex)
		{
			const FArmorSettings& Plate = Plates[PlateIndex];
			if (not GetCanPlateCoverFace(GetPlateFacing(Plate.ArmorType), Face) || Plate.ArmorValue <= 0.f)
			{
				continue;
			}
			const FTransform WorldArmorTransform = Plate.ArmorBoxTransform * MeshTransform;
			const float CentreDistanceSquared = FVector::DistSquared(
				WorldArmorTransform.TransformPosition(Plate.ArmorBox.GetCenter()), WorldHit);
			if (CentreDistanceSquared < ReferenceDistanceSquared)
			{
				ReferenceDistanceSquared = CentreDistanceSquared;
				ReferenceIndex = PlateIndex;
			}
			if (PlateIndex >= LookupEnd)
			{
				continue;
			}
			// Registration multiplies the authored box by the scale and the hit test divides the point by it again.
			const FVector Scale = Plate.ArmorBoxTransform.GetScale3D();
			const FVector AuthoredPoint = WorldArmorTransform.InverseTransformPosition(WorldHit) / Scale;
			const FBox AuthoredBox(Plate.ArmorBox.Min / Scale, Plate.ArmorBox.Max / Scale);
			const float PlateGrowCm = ((AuthoredPoint - AuthoredBox.GetClosestPointTo(AuthoredPoint)) * Scale * Scale).Size();
			if (PlateGrowCm < GrowCm)
			{
				GrowCm = PlateGrowCm;
				GrowIndex = PlateIndex;
				GrowPoint = AuthoredPoint;
			}
		}
		if (GrowIndex != INDEX_NONE)
		{
			Report += FString::Printf(TEXT(" grow=%d:%.1f,%.1f,%.1f:%.0f"), GrowIndex, GrowPoint.X, GrowPoint.Y,
			                          GrowPoint.Z, GrowCm);
		}
		const FVector MeshPoint = MeshTransform.InverseTransformPosition(WorldHit);
		Report += FString::Printf(TEXT(" add=%.1f,%.1f,%.1f ref=%d"), MeshPoint.X, MeshPoint.Y, MeshPoint.Z,
		                          ReferenceIndex);
		return Report;
	}
}

bool UArmorPlateAuditSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), ArmorPlateAuditConstants::AuditSwitch);
}

void UArmorPlateAuditSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Error dialogs are answered automatically in unattended runs; log them instead.
	RTSFunctionLibrary::PushModalDialogSuppression();
	bM_IsSuppressingErrorDialogs = true;
	bM_RunAsDrawn = FParse::Param(FCommandLine::Get(), ArmorPlateAuditConstants::AsDrawnSwitch);
	EnterStep(EArmorPlateAuditStep::WaitingForGameStart);
	if (not LoadVehicleList() || not LoadWhatIfFile())
	{
		Finish();
		return;
	}
	UE_LOG(LogRTSArmorPlateAudit, Display, TEXT("RTS_ARMOR_AUDIT started vehicles=%d"), M_VehicleClassPaths.Num());
}

void UArmorPlateAuditSubsystem::Deinitialize()
{
	if (bM_IsSuppressingErrorDialogs)
	{
		RTSFunctionLibrary::PopModalDialogSuppression();
		bM_IsSuppressingErrorDialogs = false;
	}
	Super::Deinitialize();
}

TStatId UArmorPlateAuditSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UArmorPlateAuditSubsystem, STATGROUP_Tickables);
}

void UArmorPlateAuditSubsystem::Tick(const float DeltaTime)
{
	using namespace ArmorPlateAuditConstants;
	switch (M_Step)
	{
	case EArmorPlateAuditStep::WaitingForGameStart:
		if (FPlatformTime::Seconds() - M_StepStartRealSeconds > MaxStartSeconds)
		{
			UE_LOG(LogRTSArmorPlateAudit, Error, TEXT("RTS_ARMOR_AUDIT FAIL the game did not start"));
			Finish();
			return;
		}
		if (FPlatformTime::Seconds() - M_StepStartRealSeconds < HudBuildSeconds || not TryStartGame())
		{
			return;
		}
		FindBaseLocation();
		EnterStep(EArmorPlateAuditStep::SpawnNext);
		return;
	case EArmorPlateAuditStep::SpawnNext:
		KeepGameRunning();
		SpawnNextVehicle();
		return;
	case EArmorPlateAuditStep::WaitingForModules:
		KeepGameRunning();
		if (not M_Tank.IsValid())
		{
			UE_LOG(LogRTSArmorPlateAudit, Error, TEXT("RTS_ARMOR_AUDIT FAIL vehicle %d was lost before its audit"),
			       M_NextVehicleIndex - 1);
			EnterStep(EArmorPlateAuditStep::SpawnNext);
			return;
		}
		if (GetGameSecondsInStep() < LandingSeconds)
		{
			return;
		}
		if (M_Armor.IsValid() && not M_Armor->GetAreModulesFinalized() && GetGameSecondsInStep() < MaxModuleWaitSeconds)
		{
			return;
		}
		AuditCurrentVehicle();
		M_Tank->Destroy();
		EnterStep(EArmorPlateAuditStep::SpawnNext);
		return;
	default:
		return;
	}
}

void UArmorPlateAuditSubsystem::EnterStep(const EArmorPlateAuditStep NewStep)
{
	M_Step = NewStep;
	M_StepStartRealSeconds = FPlatformTime::Seconds();
	M_StepStartGameSeconds = IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

float UArmorPlateAuditSubsystem::GetGameSecondsInStep() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() - M_StepStartGameSeconds : 0.f;
}

bool UArmorPlateAuditSubsystem::TryStartGame()
{
	UWorld* World = GetWorld();
	M_PlayerController = IsValid(World) ? Cast<ACPPController>(World->GetFirstPlayerController()) : nullptr;
	if (not M_PlayerController.IsValid())
	{
		return false;
	}
	UPlayerStartGameControl* StartGameControl = M_PlayerController->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	KeepGameRunning();
	return true;
}

void UArmorPlateAuditSubsystem::KeepGameRunning() const
{
	TArray<UUserWidget*> Pickers;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Pickers, UW_GameDifficultyPicker::StaticClass(), false);
	for (UUserWidget* const Picker : Pickers)
	{
		if (not IsValid(Picker) || not IsValid(Picker->WidgetTree) || not Picker->IsInViewport())
		{
			continue;
		}
		UButton* const NormalButton = Cast<UButton>(
			Picker->WidgetTree->FindWidget(ArmorPlateAuditConstants::DifficultyButtonName));
		if (IsValid(NormalButton))
		{
			NormalButton->OnClicked.Broadcast();
		}
	}
	if (M_PlayerController.IsValid() && M_PlayerController->GetIsGameOnPause())
	{
		M_PlayerController->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

bool UArmorPlateAuditSubsystem::LoadVehicleList()
{
	FString ListFile;
	if (not FParse::Value(FCommandLine::Get(), ArmorPlateAuditConstants::ListSwitch, ListFile))
	{
		UE_LOG(LogRTSArmorPlateAudit, Error, TEXT("RTS_ARMOR_AUDIT FAIL no -ArmorPlateAuditList=<file>"));
		return false;
	}
	TArray<FString> Lines;
	if (not FFileHelper::LoadFileToStringArray(Lines, *ListFile))
	{
		UE_LOG(LogRTSArmorPlateAudit, Error, TEXT("RTS_ARMOR_AUDIT FAIL cannot read %s"), *ListFile);
		return false;
	}
	for (const FString& Line : Lines)
	{
		const FString ClassPath = Line.TrimStartAndEnd();
		if (not ClassPath.IsEmpty() && not ClassPath.StartsWith(TEXT("#")))
		{
			M_VehicleClassPaths.Add(ClassPath);
		}
	}
	return M_VehicleClassPaths.Num() > 0;
}

void UArmorPlateAuditSubsystem::FindBaseLocation()
{
	using namespace ArmorPlateAuditConstants;
	UWorld* World = GetWorld();
	for (TActorIterator<AActor> It(World); It && M_BaseLocation.IsZero(); ++It)
	{
		if (It->GetClass()->GetName().StartsWith(AnchorClassPrefix))
		{
			M_BaseLocation = It->GetActorLocation();
		}
	}
	for (TActorIterator<APlayerStart> It(World); It && M_BaseLocation.IsZero(); ++It)
	{
		M_BaseLocation = It->GetActorLocation();
	}
	const FVector TraceOffset(0.f, 0.f, GroundTraceHalfHeight);
	FHitResult GroundHit;
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ArmorPlateAuditGround), false);
	if (World->LineTraceSingleByChannel(GroundHit, M_BaseLocation + TraceOffset, M_BaseLocation - TraceOffset,
	                                    ECC_Visibility, QueryParams))
	{
		M_BaseLocation = GroundHit.ImpactPoint;
	}
}

void UArmorPlateAuditSubsystem::SpawnNextVehicle()
{
	if (M_NextVehicleIndex >= M_VehicleClassPaths.Num())
	{
		Finish();
		return;
	}
	const FString& ClassPath = M_VehicleClassPaths[M_NextVehicleIndex++];
	UClass* const TankClass = LoadClass<ATankMaster>(nullptr, *ClassPath);
	if (not IsValid(TankClass))
	{
		UE_LOG(LogRTSArmorPlateAudit, Error, TEXT("RTS_ARMOR_AUDIT FAIL class does not load: %s"), *ClassPath);
		return;
	}
	const FTransform SpawnTransform(FRotator::ZeroRotator,
	                                M_BaseLocation + FVector(0.f, 0.f, ArmorPlateAuditConstants::SpawnHeight));
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATankMaster* const Tank = GetWorld()->SpawnActor<ATankMaster>(TankClass, SpawnTransform, SpawnParameters);
	if (not IsValid(Tank))
	{
		UE_LOG(LogRTSArmorPlateAudit, Error, TEXT("RTS_ARMOR_AUDIT FAIL %s does not spawn"), *ClassPath);
		return;
	}
	M_Tank = Tank;
	M_Armor = Tank->FindComponentByClass<UArmorCalculation>();
	EnterStep(EArmorPlateAuditStep::WaitingForModules);
}

void UArmorPlateAuditSubsystem::AuditCurrentVehicle()
{
	const FString VehicleName = M_Tank->GetClass()->GetName().LeftChop(2);
	if (not M_Armor.IsValid())
	{
		++M_VehiclesWithoutModules;
		UE_LOG(LogRTSArmorPlateAudit, Warning, TEXT("RTS_ARMOR_AUDIT vehicle %s armour_component=0"), *VehicleName);
		return;
	}
	LogModules(VehicleName);
	LogPlateBoxes(VehicleName);
	const int32 WrongProbes = RunProbes(VehicleName);
	RunShellProbes(VehicleName);
	M_VehiclesWithWrongPlates += WrongProbes > 0 ? 1 : 0;
	M_VehiclesWithoutModules += M_Armor->GetAreModulesFinalized() ? 0 : 1;
	if (const TArray<FString>* const WhatIfOperations = M_WhatIfByVehicle.Find(VehicleName))
	{
		ApplyWhatIf(VehicleName, *WhatIfOperations);
		const FString WhatIfName = VehicleName + TEXT("@whatif");
		LogPlateBoxes(WhatIfName);
		(void)RunProbes(WhatIfName);
		RunShellProbes(WhatIfName);
	}
	if (not bM_RunAsDrawn)
	{
		return;
	}
	ReRegisterPlatesAtDrawnSize();
	const FString AsDrawnName = VehicleName + ArmorPlateAuditConstants::AsDrawnSuffix;
	LogPlateBoxes(AsDrawnName);
	(void)RunProbes(AsDrawnName);
	RunShellProbes(AsDrawnName);
}

void UArmorPlateAuditSubsystem::ReRegisterPlatesAtDrawnSize() const
{
	const FArmorSetup Setup = M_Armor->GetArmorSetup();
	UMeshComponent* const Meshes[] = {Setup.MeshWithArmor0, Setup.MeshWithArmor1, Setup.MeshWithArmor2};
	const FArmorSettings* const PlateArrays[] = {Setup.ArmorSettings0, Setup.ArmorSettings1, Setup.ArmorSettings2};
	const int32 PlateCounts[] = {Setup.NumArmorPlates0, Setup.NumArmorPlates1, Setup.NumArmorPlates2};
	const URTSComponent* const RTSComponent = M_Tank->FindComponentByClass<URTSComponent>();
	const uint8 OwningPlayer = IsValid(RTSComponent) ? RTSComponent->GetOwningPlayer() : 0;
	M_Armor->ClearArmorSetup();
	for (int32 MeshSlot = 0; MeshSlot < UE_ARRAY_COUNT(Meshes); ++MeshSlot)
	{
		if (not IsValid(Meshes[MeshSlot]))
		{
			continue;
		}
		TArray<FArmorSettings> DrawnPlates;
		for (int32 PlateIndex = 0; PlateIndex < PlateCounts[MeshSlot]; ++PlateIndex)
		{
			// The stored box is already extent * scale: the drawn size. Unit scale keeps it at that size.
			FArmorSettings Plate = PlateArrays[MeshSlot][PlateIndex];
			Plate.ArmorBoxTransform.SetScale3D(FVector::OneVector);
			DrawnPlates.Add(Plate);
		}
		M_Armor->InitArmorCalculation(Meshes[MeshSlot], DrawnPlates, OwningPlayer);
	}
}

bool UArmorPlateAuditSubsystem::LoadWhatIfFile()
{
	FString WhatIfFile;
	if (not FParse::Value(FCommandLine::Get(), ArmorPlateAuditConstants::WhatIfSwitch, WhatIfFile))
	{
		return true;
	}
	TArray<FString> Lines;
	if (not FFileHelper::LoadFileToStringArray(Lines, *WhatIfFile))
	{
		UE_LOG(LogRTSArmorPlateAudit, Error, TEXT("RTS_ARMOR_AUDIT FAIL cannot read %s"), *WhatIfFile);
		return false;
	}
	for (const FString& Line : Lines)
	{
		const FString Trimmed = Line.TrimStartAndEnd();
		FString VehicleName;
		FString Operation;
		if (Trimmed.IsEmpty() || Trimmed.StartsWith(TEXT("#")) || not Trimmed.Split(TEXT(" "), &VehicleName, &Operation))
		{
			continue;
		}
		M_WhatIfByVehicle.FindOrAdd(VehicleName).Add(Operation.TrimStartAndEnd());
	}
	return true;
}

namespace ArmorPlateAuditWhatIf
{
	bool ParseVector(const FString& Text, FVector& OutVector)
	{
		TArray<FString> Components;
		Text.ParseIntoArray(Components, TEXT(","));
		if (Components.Num() != 3)
		{
			return false;
		}
		OutVector = FVector(FCString::Atof(*Components[0]), FCString::Atof(*Components[1]), FCString::Atof(*Components[2]));
		return true;
	}

	bool ParsePlateType(const FString& Text, EArmorPlate& OutPlate)
	{
		const UEnum* const PlateEnum = StaticEnum<EArmorPlate>();
		const int64 Value = PlateEnum->GetValueByNameString(Text);
		if (Value == INDEX_NONE)
		{
			return false;
		}
		OutPlate = static_cast<EArmorPlate>(Value);
		return true;
	}

	/** One plate edit in authored terms (what the Blueprint's Make Transform and Make Box take). */
	bool ApplyPlateEdit(FArmorSettings& Plate, const FString& Field, const FString& Value)
	{
		FVector Vector;
		if (Field == TEXT("type"))
		{
			return ParsePlateType(Value, Plate.ArmorType);
		}
		if (Field == TEXT("armour"))
		{
			Plate.ArmorValue = FCString::Atof(*Value);
			return true;
		}
		if (Field == TEXT("addon"))
		{
			Plate.AddOnArmorValue = FCString::Atof(*Value);
			return true;
		}
		if (not ParseVector(Value, Vector))
		{
			return false;
		}
		if (Field == TEXT("loc"))
		{
			Plate.ArmorBoxTransform.SetLocation(Vector);
			return true;
		}
		if (Field == TEXT("rot"))
		{
			Plate.ArmorBoxTransform.SetRotation(FRotator(Vector.X, Vector.Y, Vector.Z).Quaternion());
			return true;
		}
		if (Field == TEXT("scale"))
		{
			Plate.ArmorBoxTransform.SetScale3D(Vector);
			return true;
		}
		if (Field == TEXT("boxmin"))
		{
			Plate.ArmorBox.Min = Vector;
			return true;
		}
		if (Field == TEXT("boxmax"))
		{
			Plate.ArmorBox.Max = Vector;
			return true;
		}
		return false;
	}

	/** A new plate as a Blueprint's Make ArmorSettings starts it: unit scale, a +-32 box, no add-on armour. */
	bool AddPlate(TArray<FArmorSettings>& Plates, const FString& TypeText, const FString& ArmourText)
	{
		constexpr float DefaultBoxHalfSize = 32.f;
		FArmorSettings Plate;
		if (not ParsePlateType(TypeText, Plate.ArmorType))
		{
			return false;
		}
		Plate.ArmorValue = FCString::Atof(*ArmourText);
		Plate.AddOnArmorValue = 0.f;
		Plate.ArmorBoxTransform = FTransform::Identity;
		Plate.ArmorBox = FBox(FVector(-DefaultBoxHalfSize), FVector(DefaultBoxHalfSize));
		Plates.Add(Plate);
		return true;
	}
}

void UArmorPlateAuditSubsystem::ApplyWhatIf(const FString& VehicleName, const TArray<FString>& Operations) const
{
	using namespace ArmorPlateAuditWhatIf;
	const FArmorSetup Setup = M_Armor->GetArmorSetup();
	UMeshComponent* const Meshes[] = {Setup.MeshWithArmor0, Setup.MeshWithArmor1, Setup.MeshWithArmor2};
	const FArmorSettings* const PlateArrays[] = {Setup.ArmorSettings0, Setup.ArmorSettings1, Setup.ArmorSettings2};
	const int32 PlateCounts[] = {Setup.NumArmorPlates0, Setup.NumArmorPlates1, Setup.NumArmorPlates2};
	// Authored plates: the registration multiplied each box by its scale, so divide it out again.
	TArray<FArmorSettings> AuthoredPlates[UE_ARRAY_COUNT(Meshes)];
	for (int32 MeshSlot = 0; MeshSlot < UE_ARRAY_COUNT(Meshes); ++MeshSlot)
	{
		for (int32 PlateIndex = 0; PlateIndex < PlateCounts[MeshSlot]; ++PlateIndex)
		{
			FArmorSettings Plate = PlateArrays[MeshSlot][PlateIndex];
			const FVector Scale = Plate.ArmorBoxTransform.GetScale3D();
			Plate.ArmorBox.Min /= Scale;
			Plate.ArmorBox.Max /= Scale;
			AuthoredPlates[MeshSlot].Add(Plate);
		}
	}
	for (const FString& Operation : Operations)
	{
		TArray<FString> Tokens;
		Operation.ParseIntoArrayWS(Tokens);
		bool bApplied = false;
		if (Tokens.Num() >= 2 && Tokens[0] == TEXT("aim"))
		{
			TArray<FVector> AimPoints;
			for (int32 TokenIndex = 1; TokenIndex < Tokens.Num(); ++TokenIndex)
			{
				FVector AimPoint;
				if (ParseVector(Tokens[TokenIndex], AimPoint))
				{
					AimPoints.Add(AimPoint);
				}
			}
			// AimOffsetPoints is protected on the tank; the audit writes it through reflection like the Blueprint does.
			const FArrayProperty* const AimProperty = FindFProperty<FArrayProperty>(ATankMaster::StaticClass(),
				TEXT("AimOffsetPoints"));
			if (AimProperty != nullptr && AimPoints.Num() == Tokens.Num() - 1)
			{
				*AimProperty->ContainerPtrToValuePtr<TArray<FVector>>(M_Tank.Get()) = AimPoints;
				bApplied = true;
			}
		}
		else if (Tokens.Num() == 5 && Tokens[0] == TEXT("plate"))
		{
			const int32 MeshSlot = FCString::Atoi(*Tokens[1]);
			const bool bValidSlot = MeshSlot >= 0 && MeshSlot < UE_ARRAY_COUNT(Meshes);
			if (bValidSlot && Tokens[2] == TEXT("add"))
			{
				bApplied = AddPlate(AuthoredPlates[MeshSlot], Tokens[3], Tokens[4]);
			}
			else
			{
				const int32 PlateIndex = FCString::Atoi(*Tokens[2]);
				bApplied = bValidSlot && AuthoredPlates[MeshSlot].IsValidIndex(PlateIndex)
					&& ApplyPlateEdit(AuthoredPlates[MeshSlot][PlateIndex], Tokens[3], Tokens[4]);
			}
		}
		UE_LOG(LogRTSArmorPlateAudit, Display, TEXT("RTS_ARMOR_AUDIT whatif %s %s %s"), *VehicleName, *Operation,
		       bApplied ? TEXT("applied") : TEXT("FAILED"));
	}
	const URTSComponent* const RTSComponent = M_Tank->FindComponentByClass<URTSComponent>();
	const uint8 OwningPlayer = IsValid(RTSComponent) ? RTSComponent->GetOwningPlayer() : 0;
	M_Armor->ClearArmorSetup();
	for (int32 MeshSlot = 0; MeshSlot < UE_ARRAY_COUNT(Meshes); ++MeshSlot)
	{
		if (IsValid(Meshes[MeshSlot]))
		{
			M_Armor->InitArmorCalculation(Meshes[MeshSlot], AuthoredPlates[MeshSlot], OwningPlayer);
		}
	}
}

void UArmorPlateAuditSubsystem::LogModules(const FString& VehicleName) const
{
	TArray<FString> ModuleNames;
	for (int32 SlotIndex = 0; SlotIndex < VehicleModuleBalance::MaxModuleInstances; ++SlotIndex)
	{
		const FVehicleModuleSnapshot Snapshot = M_Armor->GetModuleSnapshotForSlot(SlotIndex);
		if (Snapshot.bInstalled)
		{
			ModuleNames.Add(UEnum::GetValueAsString(Snapshot.Type).Replace(TEXT("EVehicleModuleTypes::"), TEXT("")));
		}
	}
	UE_LOG(LogRTSArmorPlateAudit, Display, TEXT("RTS_ARMOR_AUDIT vehicle %s armour_component=1 modules_finalized=%d modules=%s"),
	       *VehicleName, M_Armor->GetAreModulesFinalized() ? 1 : 0,
	       ModuleNames.IsEmpty() ? TEXT("none") : *FString::Join(ModuleNames, TEXT(",")));
}

void UArmorPlateAuditSubsystem::LogPlateBoxes(const FString& VehicleName) const
{
	using namespace ArmorPlateAuditConstants;
	const FArmorSetup Setup = M_Armor->GetArmorSetup();
	const UMeshComponent* const Meshes[] = {Setup.MeshWithArmor0, Setup.MeshWithArmor1, Setup.MeshWithArmor2};
	const FArmorSettings* const PlateArrays[] = {Setup.ArmorSettings0, Setup.ArmorSettings1, Setup.ArmorSettings2};
	const int32 PlateCounts[] = {Setup.NumArmorPlates0, Setup.NumArmorPlates1, Setup.NumArmorPlates2};
	const FTransform ActorTransform = M_Tank->GetActorTransform();
	for (int32 MeshSlot = 0; MeshSlot < UE_ARRAY_COUNT(Meshes); ++MeshSlot)
	{
		const UMeshComponent* const Mesh = Meshes[MeshSlot];
		if (not IsValid(Mesh))
		{
			continue;
		}
		const FTransform MeshTransform = Mesh->GetComponentTransform();
		UE_LOG(LogRTSArmorPlateAudit, Display, TEXT("RTS_ARMOR_AUDIT mesh %s slot=%d component=%s asset=%s actor_rotation=%s plates=%d"),
		       *VehicleName, MeshSlot, *Mesh->GetName(), *GetMeshAssetName(Mesh),
		       *MeshTransform.GetRelativeTransform(ActorTransform).Rotator().ToCompactString(), PlateCounts[MeshSlot]);
		for (int32 PlateIndex = 0; PlateIndex < PlateCounts[MeshSlot]; ++PlateIndex)
		{
			const FArmorSettings& Plate = PlateArrays[MeshSlot][PlateIndex];
			// The hit test inverts this transform, so its corners mapped forward are the space that resolves the plate.
			const FTransform WorldArmorTransform = Plate.ArmorBoxTransform * MeshTransform;
			FVector Corners[8];
			Plate.ArmorBox.GetVertices(Corners);
			FBox ActorSpaceBox(ForceInit);
			for (const FVector& Corner : Corners)
			{
				ActorSpaceBox += ActorTransform.InverseTransformPosition(WorldArmorTransform.TransformPosition(Corner));
			}
			UE_LOG(LogRTSArmorPlateAudit, Display,
			       TEXT("RTS_ARMOR_AUDIT plate %s slot=%d index=%d type=%s armour=%.1f addon=%.1f box_scale=%s actor_min=%s actor_max=%s loc=%s rot=%s authored_min=%s authored_max=%s"),
			       *VehicleName, MeshSlot, PlateIndex, *GetPlateName(Plate.ArmorType), Plate.ArmorValue,
			       Plate.AddOnArmorValue, *Plate.ArmorBoxTransform.GetScale3D().ToCompactString(),
			       *ActorSpaceBox.Min.ToCompactString(), *ActorSpaceBox.Max.ToCompactString(),
			       *Plate.ArmorBoxTransform.GetLocation().ToCompactString(),
			       *Plate.ArmorBoxTransform.Rotator().ToCompactString(),
			       *(Plate.ArmorBox.Min / Plate.ArmorBoxTransform.GetScale3D()).ToCompactString(),
			       *(Plate.ArmorBox.Max / Plate.ArmorBoxTransform.GetScale3D()).ToCompactString());
		}
	}
}

FBox UArmorPlateAuditSubsystem::GetRegisteredMeshes(TArray<UMeshComponent*>& OutMeshes) const
{
	const FArmorSetup Setup = M_Armor->GetArmorSetup();
	UMeshComponent* const Meshes[] = {Setup.MeshWithArmor0, Setup.MeshWithArmor1, Setup.MeshWithArmor2};
	const FTransform ActorTransform = M_Tank->GetActorTransform();
	FBox ActorBounds(ForceInit);
	for (UMeshComponent* const Mesh : Meshes)
	{
		if (not IsValid(Mesh))
		{
			continue;
		}
		OutMeshes.Add(Mesh);
		ActorBounds += Mesh->CalcBounds(Mesh->GetComponentTransform().GetRelativeTransform(ActorTransform)).GetBox();
	}
	return ActorBounds;
}

int32 UArmorPlateAuditSubsystem::RunProbes(const FString& VehicleName) const
{
	TArray<UMeshComponent*> Meshes;
	const FBox ActorBounds = GetRegisteredMeshes(Meshes);
	if (not ActorBounds.IsValid)
	{
		UE_LOG(LogRTSArmorPlateAudit, Warning, TEXT("RTS_ARMOR_AUDIT summary %s registered_meshes=0"), *VehicleName);
		return 0;
	}
	int32 WrongProbes = RunProbePattern(VehicleName, ActorBounds, Meshes);
	// Turrets sit above the hull probes' heights: probe every further registered mesh on its own bounds.
	const FTransform ActorTransform = M_Tank->GetActorTransform();
	for (int32 MeshIndex = 1; MeshIndex < Meshes.Num(); ++MeshIndex)
	{
		UMeshComponent* const TurretMesh = Meshes[MeshIndex];
		const FBox TurretBounds = TurretMesh->CalcBounds(
			TurretMesh->GetComponentTransform().GetRelativeTransform(ActorTransform)).GetBox();
		WrongProbes += RunProbePattern(VehicleName + TEXT("#") + TurretMesh->GetName(), TurretBounds, {TurretMesh});
	}
	return WrongProbes;
}

int32 UArmorPlateAuditSubsystem::RunProbePattern(const FString& VehicleName, const FBox& ActorBounds,
                                                 const TArray<UMeshComponent*>& Meshes) const
{
	using namespace ArmorPlateAuditConstants;
	TArray<TPair<EArmorPlateAuditSide, const TArray<float>*>> Patterns = {
		{EArmorPlateAuditSide::Left, &SideAlongFractions}, {EArmorPlateAuditSide::Right, &SideAlongFractions},
		{EArmorPlateAuditSide::Front, &FrontAlongFractions}, {EArmorPlateAuditSide::Rear, &FrontAlongFractions}
	};
	int32 WrongProbes = 0;
	int32 NotedProbes = 0;
	int32 MissedProbes = 0;
	for (const TPair<EArmorPlateAuditSide, const TArray<float>*>& Pattern : Patterns)
	{
		EPlateFacing Forbidden;
		EPlateFacing NotedA;
		EPlateFacing NotedB;
		GetForbiddenAndNotedFacings(Pattern.Key, Forbidden, NotedA, NotedB);
		for (const float HeightFraction : HeightFractions)
		{
			for (const float AlongFraction : *Pattern.Value)
			{
				const FArmorPlateAuditProbe Probe = ResolveProbe(Pattern.Key, AlongFraction, HeightFraction, ActorBounds, Meshes);
				const EPlateFacing Facing = GetPlateFacing(Probe.PlateHit);
				const bool bResolved = Probe.bHitMesh && Probe.PlateRegistrationId != INDEX_NONE;
				const TCHAR* Verdict = not bResolved ? TEXT("MISS")
					: Facing == Forbidden ? TEXT("WRONG")
					: Facing == NotedA || Facing == NotedB ? TEXT("NOTE") : TEXT("ok");
				WrongProbes += bResolved && Facing == Forbidden ? 1 : 0;
				NotedProbes += bResolved && (Facing == NotedA || Facing == NotedB) ? 1 : 0;
				MissedProbes += bResolved ? 0 : 1;
				UE_LOG(LogRTSArmorPlateAudit, Display,
				       TEXT("RTS_ARMOR_AUDIT probe %s from=%s along=%.2f height=%.2f %s mesh=%s hit=%s plate=%s raw=%.1f"),
				       *VehicleName, GetSideName(Pattern.Key), AlongFraction, HeightFraction, Verdict, *Probe.HitMeshName,
				       *Probe.ActorSpaceHit.ToCompactString(), bResolved ? *GetPlateName(Probe.PlateHit) : TEXT("none"),
				       Probe.RawArmor);
			}
		}
	}
	UE_LOG(LogRTSArmorPlateAudit, Display, TEXT("RTS_ARMOR_AUDIT summary %s modules_finalized=%d wrong=%d noted=%d missed=%d bounds_min=%s bounds_max=%s"),
	       *VehicleName, M_Armor->GetAreModulesFinalized() ? 1 : 0, WrongProbes, NotedProbes, MissedProbes,
	       *ActorBounds.Min.ToCompactString(), *ActorBounds.Max.ToCompactString());
	return WrongProbes;
}

FArmorPlateAuditProbe UArmorPlateAuditSubsystem::ResolveProbe(const EArmorPlateAuditSide Side, const float AlongFraction,
                                                              const float HeightFraction, const FBox& ActorBounds,
                                                              const TArray<UMeshComponent*>& Meshes) const
{
	using namespace ArmorPlateAuditConstants;
	FArmorPlateAuditProbe Probe;
	Probe.Side = Side;
	Probe.AlongFraction = AlongFraction;
	Probe.HeightFraction = HeightFraction;
	const FVector Centre = ActorBounds.GetCenter();
	const FVector Size = ActorBounds.GetSize();
	const float Height = ActorBounds.Min.Z + HeightFraction * Size.Z;
	const bool bIsSideProbe = Side == EArmorPlateAuditSide::Left || Side == EArmorPlateAuditSide::Right;
	// The vehicle faces +X; its left side is -Y.
	FVector LocalStart;
	FVector LocalEnd;
	if (bIsSideProbe)
	{
		const float AlongX = Centre.X + AlongFraction * Size.X;
		const bool bFromLeft = Side == EArmorPlateAuditSide::Left;
		LocalStart = FVector(AlongX, bFromLeft ? ActorBounds.Min.Y - ProbeStartMargin : ActorBounds.Max.Y + ProbeStartMargin, Height);
		LocalEnd = FVector(AlongX, bFromLeft ? ActorBounds.Max.Y + ProbeStartMargin : ActorBounds.Min.Y - ProbeStartMargin, Height);
	}
	else
	{
		const float AlongY = Centre.Y + AlongFraction * Size.Y;
		const bool bFromFront = Side == EArmorPlateAuditSide::Front;
		LocalStart = FVector(bFromFront ? ActorBounds.Max.X + ProbeStartMargin : ActorBounds.Min.X - ProbeStartMargin, AlongY, Height);
		LocalEnd = FVector(bFromFront ? ActorBounds.Min.X - ProbeStartMargin : ActorBounds.Max.X + ProbeStartMargin, AlongY, Height);
	}
	const FTransform ActorTransform = M_Tank->GetActorTransform();
	const FVector Start = ActorTransform.TransformPosition(LocalStart);
	const FVector End = ActorTransform.TransformPosition(LocalEnd);
	const FVector Direction = (End - Start).GetSafeNormal();

	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ArmorPlateAuditProbe), true);
	FHitResult NearestHit;
	UMeshComponent* NearestMesh = nullptr;
	for (UMeshComponent* const Mesh : Meshes)
	{
		FHitResult Hit;
		if (Mesh->LineTraceComponent(Hit, Start, End, QueryParams) && (NearestMesh == nullptr || Hit.Time < NearestHit.Time))
		{
			NearestHit = Hit;
			NearestMesh = Mesh;
		}
	}
	if (NearestMesh == nullptr)
	{
		Probe.HitMeshName = TEXT("none");
		return Probe;
	}
	Probe.bHitMesh = true;
	Probe.HitMeshName = NearestMesh->GetName();
	Probe.ActorSpaceHit = ActorTransform.InverseTransformPosition(NearestHit.ImpactPoint);
	float AdjustedPenetration = ProbePenetration;
	(void)M_Armor->GetEffectiveArmorOnHit(NearestMesh, NearestHit.ImpactPoint, Direction, NearestHit.ImpactNormal,
	                                      Probe.RawArmor, AdjustedPenetration, Probe.PlateHit,
	                                      Probe.PlateRegistrationId);
	return Probe;
}

void UArmorPlateAuditSubsystem::RunShellProbes(const FString& VehicleName) const
{
	using namespace ArmorPlateAuditConstants;
	TArray<UMeshComponent*> Meshes;
	(void)GetRegisteredMeshes(Meshes);
	const URTSComponent* const RTSComponent = M_Tank->FindComponentByClass<URTSComponent>();
	const int32 OwningPlayer = IsValid(RTSComponent) ? RTSComponent->GetOwningPlayer() : RTSPlayers::HumanPlayer;
	int32 ShooterPlayer = INDEX_NONE;
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers && ShooterPlayer == INDEX_NONE; ++Player)
	{
		ShooterPlayer = FRTSPlayers::AreHostile(Player, OwningPlayer) ? Player : INDEX_NONE;
	}
	if (ShooterPlayer == INDEX_NONE || Meshes.IsEmpty())
	{
		UE_LOG(LogRTSArmorPlateAudit, Warning, TEXT("RTS_ARMOR_AUDIT shellsummary %s skipped owner=%d meshes=%d"),
		       *VehicleName, OwningPlayer, Meshes.Num());
		return;
	}
	LogVehicleComponents(VehicleName, ShooterPlayer, Meshes);

	FArmorPlateAuditShellContext Context;
	Context.VehicleName = VehicleName;
	Context.ShooterPlayer = ShooterPlayer;
	Context.Meshes = Meshes;
	CollectActorsOtherThanVehicle(Context.IgnoredActors);

	// Hull: shells at the tank's own aim points from all around. A miss is a ghost: the game aims exactly there.
	TArray<FVector> LocalAimPoints;
	M_Tank->GetAimOffsetPoints(LocalAimPoints);
	const FTransform ActorTransform = M_Tank->GetActorTransform();
	FArmorPlateAuditShellCounts HullCounts;
	for (int32 AimPointIndex = 0; AimPointIndex < LocalAimPoints.Num(); ++AimPointIndex)
	{
		const FVector WorldAimPoint = ActorTransform.TransformPosition(LocalAimPoints[AimPointIndex]);
		for (int32 AzimuthStep = 0; AzimuthStep < ShellAzimuthSteps; ++AzimuthStep)
		{
			const float AzimuthDegrees = AzimuthStep * ShellAzimuthStepDegrees;
			const FString Label = FString::Printf(TEXT("hull aim=%d az=%.0f"), AimPointIndex, AzimuthDegrees);
			HullCounts.Add(FireShellProbe(Context, Label, ActorTransform, AzimuthDegrees, WorldAimPoint, true));
		}
	}
	UE_LOG(LogRTSArmorPlateAudit, Display,
	       TEXT("RTS_ARMOR_AUDIT shellsummary %s hull aim_points=%s shells=%d ghosts=%d wrong_face=%d unregistered=%d"),
	       *VehicleName,
	       *FString::JoinBy(LocalAimPoints, TEXT(";"), [](const FVector& Point) { return Point.ToCompactString(); }),
	       HullCounts.Shells, HullCounts.Ghosts, HullCounts.WrongFace, HullCounts.Unregistered);

	// Hull, then each turret: a grid of shells across the mesh's front, from its own front arc.
	RunFrontShellGrid(Context, Meshes[0], TEXT("front"), HullFrontAzimuthsDegrees);
	for (int32 MeshIndex = 1; MeshIndex < Meshes.Num(); ++MeshIndex)
	{
		RunFrontShellGrid(Context, Meshes[MeshIndex], TEXT("turret"), TurretAzimuthsDegrees);
	}
}

void UArmorPlateAuditSubsystem::RunFrontShellGrid(const FArmorPlateAuditShellContext& Context,
                                                  UMeshComponent* TurretMesh, const TCHAR* GridName,
                                                  const TArray<float>& AzimuthsDegrees) const
{
	using namespace ArmorPlateAuditConstants;
	const FBox LocalBounds = TurretMesh->CalcBounds(FTransform::Identity).GetBox();
	const FVector Centre = LocalBounds.GetCenter();
	const FVector Extent = LocalBounds.GetExtent();
	const FTransform TurretTransform = TurretMesh->GetComponentTransform();
	FArmorPlateAuditShellCounts TurretCounts;
	for (const float AzimuthDegrees : AzimuthsDegrees)
	{
		for (const float WidthFraction : TurretWidthFractions)
		{
			for (const float HeightFraction : TurretHeightFractions)
			{
				const FVector LocalTarget(Centre.X, Centre.Y + WidthFraction * Extent.Y,
				                          LocalBounds.Min.Z + HeightFraction * 2.f * Extent.Z);
				const FString Label = FString::Printf(TEXT("%s %s az=%.0f w=%.2f h=%.2f"), GridName,
				                                      *TurretMesh->GetName(), AzimuthDegrees, WidthFraction,
				                                      HeightFraction);
				TurretCounts.Add(FireShellProbe(Context, Label, TurretTransform, AzimuthDegrees,
				                                TurretTransform.TransformPosition(LocalTarget), false));
			}
		}
	}
	UE_LOG(LogRTSArmorPlateAudit, Display,
	       TEXT("RTS_ARMOR_AUDIT shellsummary %s %s=%s shells=%d misses=%d wrong_face=%d unregistered=%d"),
	       *Context.VehicleName, GridName, *TurretMesh->GetName(), TurretCounts.Shells, TurretCounts.Ghosts,
	       TurretCounts.WrongFace, TurretCounts.Unregistered);
}

void UArmorPlateAuditSubsystem::LogVehicleComponents(const FString& VehicleName, const int32 ShooterPlayer,
                                                     const TArray<UMeshComponent*>& Meshes) const
{
	using namespace ArmorPlateAuditConstants;
	const ECollisionChannel ShellChannel = FRTSPlayerCollision::GetWeaponTraceChannel(ShooterPlayer);
	TArray<UPrimitiveComponent*> VehiclePrimitives;
	M_Tank->GetComponents<UPrimitiveComponent>(VehiclePrimitives, true);
	for (const UPrimitiveComponent* const Primitive : VehiclePrimitives)
	{
		if (not IsValid(Primitive) || not Primitive->IsA<UMeshComponent>())
		{
			continue;
		}
		const FBox LocalBox = Primitive->CalcBounds(Primitive->GetComponentTransform().GetRelativeTransform(
			M_Tank->GetActorTransform())).GetBox();
		UE_LOG(LogRTSArmorPlateAudit, Display,
		       TEXT("RTS_ARMOR_AUDIT component %s %s owner_actor=%s asset=%s visible=%d query=%d shell_response=%d registered=%d actor_min=%s actor_max=%s"),
		       *VehicleName, *Primitive->GetName(), *GetNameSafe(Primitive->GetOwner()),
		       *GetMeshAssetName(Cast<UMeshComponent>(Primitive)), Primitive->IsVisible() ? 1 : 0,
		       Primitive->IsQueryCollisionEnabled() ? 1 : 0,
		       static_cast<int32>(Primitive->GetCollisionResponseToChannel(ShellChannel)),
		       Meshes.Contains(Cast<UMeshComponent>(Primitive)) ? 1 : 0,
		       *LocalBox.Min.ToCompactString(), *LocalBox.Max.ToCompactString());
	}
}

void UArmorPlateAuditSubsystem::CollectActorsOtherThanVehicle(TArray<const AActor*>& OutActors) const
{
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const AActor* const Actor = *It;
		bool bBelongsToVehicle = false;
		for (const AActor* Parent = Actor; Parent != nullptr && not bBelongsToVehicle; Parent = Parent->GetAttachParentActor())
		{
			bBelongsToVehicle = Parent == M_Tank.Get() || Parent->GetParentActor() == M_Tank.Get();
		}
		if (not bBelongsToVehicle)
		{
			OutActors.Add(Actor);
		}
	}
}

EArmorPlateAuditShellVerdict UArmorPlateAuditSubsystem::FireShellProbe(
	const FArmorPlateAuditShellContext& Context, const FString& Label, const FTransform& ReferenceTransform,
	const float AzimuthDegrees, const FVector& WorldTarget, const bool bMissIsGhost) const
{
	using namespace ArmorPlateAuditConstants;
	const FVector WorldShooterDirection = ReferenceTransform.TransformVectorNoScale(
		FRotator(0.f, AzimuthDegrees, 0.f).Vector()).GetSafeNormal2D();
	FVector Start = WorldTarget + WorldShooterDirection * ShellShooterDistance;
	Start.Z = M_BaseLocation.Z + ShellMuzzleHeight;
	const FVector Direction = (WorldTarget - Start).GetSafeNormal();
	const FVector End = WorldTarget + Direction * ShellOverflightDistance;

	// The projectile's own query: weapon channel of the shooter, simple collision, its allies ignored. The map's
	// actors are ignored too, so only the vehicle can stop the shell.
	FCollisionQueryParams ShellParams(SCENE_QUERY_STAT(ArmorPlateAuditShell), false);
	ShellParams.bReturnPhysicalMaterial = true;
	FRTSPlayerCollision::ApplyWeaponIgnoreMask(ShellParams, Context.ShooterPlayer);
	ShellParams.AddIgnoredActors(Context.IgnoredActors);
	FHitResult ShellHit;
	const bool bShellHit = GetWorld()->LineTraceSingleByChannel(
		ShellHit, Start, End, FRTSPlayerCollision::GetWeaponTraceChannel(Context.ShooterPlayer), ShellParams);
	AActor* ShellHitActor = nullptr;
	const UArmorCalculation* const ShellArmor = bShellHit
		                                            ? FRTSWeaponHelpers::GetArmorAndActorOrParentFromHit(ShellHit, ShellHitActor)
		                                            : nullptr;
	const bool bShellHitTank = ShellArmor == M_Armor.Get() && ShellHitActor == M_Tank.Get();

	EArmorPlateAuditShellVerdict Verdict = bMissIsGhost ? EArmorPlateAuditShellVerdict::Ghost
		                                       : EArmorPlateAuditShellVerdict::Miss;
	FString PlateName = TEXT("none");
	FString FaceName = TEXT("-");
	float RawArmor = 0.f;
	float EffectiveArmor = 0.f;
	FString BoxReport = TEXT("slot=- box=-");
	if (bShellHitTank)
	{
		UPrimitiveComponent* const HitComponent = ShellHit.GetComponent();
		float AdjustedPenetration = ShellReferencePenetration;
		EArmorPlate PlateHit = EArmorPlate::Plate_Front;
		int32 PlateRegistrationId = INDEX_NONE;
		EffectiveArmor = M_Armor->GetEffectiveArmorOnHit(HitComponent, ShellHit.Location, Direction,
		                                                 ShellHit.ImpactNormal, RawArmor, AdjustedPenetration,
		                                                 PlateHit, PlateRegistrationId);
		PlateName = PlateRegistrationId != INDEX_NONE ? GetPlateName(PlateHit) : TEXT("none");
		const FVector LocalNormal = HitComponent->GetComponentTransform().InverseTransformVectorNoScale(
			ShellHit.ImpactNormal);
		const EPlateFacing Face = GetSurfaceFacing(LocalNormal);
		FaceName = GetFacingName(Face);
		const bool bWouldBounce = EffectiveArmor >= AdjustedPenetration
			&& ShellReferencePenetration <
			DeveloperSettings::GameBalance::Weapons::Projectiles::AllowPenRegardlessOfAngleFactor * RawArmor;
		Verdict = not Context.Meshes.Contains(Cast<UMeshComponent>(HitComponent))
			          ? EArmorPlateAuditShellVerdict::Unregistered
			          : GetIsPlateWrongForFace(PlateHit, Face)
			          ? EArmorPlateAuditShellVerdict::WrongFace
			          : bWouldBounce
			          ? EArmorPlateAuditShellVerdict::Bounce
			          : EArmorPlateAuditShellVerdict::Ok;
		BoxReport = DescribeShellBox(M_Armor->GetArmorSetup(), HitComponent, ShellHit.Location, Face,
		                             Verdict == EArmorPlateAuditShellVerdict::WrongFace);
	}
	const FTransform ActorTransform = M_Tank->GetActorTransform();
	UE_LOG(LogRTSArmorPlateAudit, Display,
	       TEXT("RTS_ARMOR_AUDIT shell %s %s %s target=%s hit=%s/%s at=%s face=%s plate=%s raw=%.1f eff=%.1f %s"),
	       *Context.VehicleName, *Label, GetShellVerdictName(Verdict),
	       *ActorTransform.InverseTransformPosition(WorldTarget).ToCompactString(),
	       bShellHit ? *GetNameSafe(ShellHit.GetActor()) : TEXT("none"),
	       bShellHit ? *GetNameSafe(ShellHit.GetComponent()) : TEXT("none"),
	       bShellHit ? *ActorTransform.InverseTransformPosition(ShellHit.ImpactPoint).ToCompactString() : TEXT("-"),
	       *FaceName, *PlateName, RawArmor, EffectiveArmor, *BoxReport);
	return Verdict;
}

void UArmorPlateAuditSubsystem::Finish()
{
	M_Step = EArmorPlateAuditStep::Done;
	UE_LOG(LogRTSArmorPlateAudit, Display, TEXT("RTS_ARMOR_AUDIT RESULT vehicles=%d with_wrong_plates=%d without_finalized_modules=%d"),
	       M_NextVehicleIndex, M_VehiclesWithWrongPlates, M_VehiclesWithoutModules);
	FPlatformMisc::RequestExit(false, TEXT("ArmorPlateAudit"));
}

#else

bool UArmorPlateAuditSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UArmorPlateAuditSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
}

void UArmorPlateAuditSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void UArmorPlateAuditSubsystem::Tick(float DeltaTime)
{
}

TStatId UArmorPlateAuditSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UArmorPlateAuditSubsystem, STATGROUP_Tickables);
}

#endif // RTS_WITH_MAP_TESTS
