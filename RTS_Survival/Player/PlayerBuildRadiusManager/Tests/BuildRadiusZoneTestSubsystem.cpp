// Copyright (C) Bas Blokzijl - All rights reserved.
#include "BuildRadiusZoneTestSubsystem.h"

#include "EngineUtils.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerBuildRadiusManager/PlayerBuildRadiusManager.h"
#include "RTS_Survival/Player/PlayerBuildRadiusManager/BuildRadiusZoneDecal/BuildRadiusZoneDecal.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/BuildRadiusComp/BuildRadiusComp.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSBuildRadiusZoneTest, Log, All);

namespace BuildRadiusZoneTestPrivate
{
	constexpr float StartDelaySeconds = 3.f;
	constexpr float CheckDelaySeconds = 0.75f;
	constexpr float CaptureDelaySeconds = 2.5f;
	constexpr float StepSeconds = 3.5f;
	constexpr int32 ExitFrames = 30;
	constexpr float GroundTraceHalfHeight = 100000.f;
	constexpr float TestRadiusMeshUnitsPerScale = 100.f;
	const TCHAR* EnginePlanePath = TEXT("/Engine/BasicShapes/Plane.Plane");
	const TCHAR* ZoneCircleCountParameter = TEXT("CircleCount");

	struct FTestCircle
	{
		FVector2D Offset;
		float Radius;
	};

	// A base like the in-game one: the big HQ radius, expansions crossing it, one radius crossing four others and a
	// small one fully inside the HQ radius (it adds no area, so the zone skips it).
	const FTestCircle TestCircles[] = {
		{FVector2D(0.f, 0.f), 3200.f},
		{FVector2D(2600.f, -1200.f), 2600.f},
		{FVector2D(2200.f, 2200.f), 2300.f},
		{FVector2D(-2600.f, 1800.f), 2200.f},
		{FVector2D(500.f, 2600.f), 1600.f},
		{FVector2D(400.f, -300.f), 1200.f},
	};
	constexpr int32 TestCircleCount = UE_ARRAY_COUNT(TestCircles);
	constexpr int32 CoveredCircleCount = 1;
	// The radius switched off in the second step (as when an expansion packs up).
	constexpr int32 DisabledCircleIndex = 1;
}

bool UBuildRadiusZoneTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), TEXT("BuildRadiusZoneValidate"));
}

void UBuildRadiusZoneTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FParse::Value(FCommandLine::Get(), TEXT("BuildRadiusZoneCapture="), M_CaptureDirectory);
	UE_LOG(LogRTSBuildRadiusZoneTest, Display, TEXT("RTS_BUILD_RADIUS_ZONE started map=%s capture=%s"),
	       *InWorld.GetName(), *M_CaptureDirectory);
	EnterPhase(EBuildRadiusZoneTestPhase::WaitingForStart);
}

TStatId UBuildRadiusZoneTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBuildRadiusZoneTestSubsystem, STATGROUP_Tickables);
}

void UBuildRadiusZoneTestSubsystem::Tick(const float DeltaTime)
{
	if (bM_IsExitPending)
	{
		TickExitPending();
		return;
	}
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	TakeDueCapture();
	if (M_Phase != EBuildRadiusZoneTestPhase::WaitingForStart)
	{
		HoldCameraStill();
	}
	switch (M_Phase)
	{
	case EBuildRadiusZoneTestPhase::WaitingForStart:
		TickWaitingForStart();
		break;
	case EBuildRadiusZoneTestPhase::ShowingMerged:
		TickShowingMerged();
		break;
	case EBuildRadiusZoneTestPhase::ShowingOneDisabled:
		TickShowingOneDisabled();
		break;
	case EBuildRadiusZoneTestPhase::Hidden:
		TickHidden();
		break;
	default:
		break;
	}
}

void UBuildRadiusZoneTestSubsystem::TickWaitingForStart()
{
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	ACPPController* Controller = GetController();
	UPlayerStartGameControl* StartGameControl = IsValid(Controller)
		                                            ? Controller->FindComponentByClass<UPlayerStartGameControl>()
		                                            : nullptr;
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (IsValid(Controller) && Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	if (GetPhaseSeconds() < BuildRadiusZoneTestPrivate::StartDelaySeconds)
	{
		return;
	}
	UPlayerBuildRadiusManager* Manager = GetBuildRadiusManager();
	Check(IsValid(Controller) && IsValid(Manager), TEXT("controller_and_manager_found"));
	if (not IsValid(Controller) || not IsValid(Manager))
	{
		Finish();
		return;
	}
	SpawnTestRadii();
	Controller->FocusCameraOnLocation(M_ClusterCenter);
	Manager->ShowBuildRadius(true);
	EnterPhase(EBuildRadiusZoneTestPhase::ShowingMerged);
	ScheduleCapture(TEXT("zone_merged"), BuildRadiusZoneTestPrivate::CaptureDelaySeconds);
}

void UBuildRadiusZoneTestSubsystem::TickShowingMerged()
{
	using namespace BuildRadiusZoneTestPrivate;
	if (not bM_HasCheckedPhase && GetPhaseSeconds() >= CheckDelaySeconds)
	{
		bM_HasCheckedPhase = true;
		M_MergedCircleCount = GetZoneCircleCount();
		const int32 ExpectedTestCircles = TestCircleCount - CoveredCircleCount;
		Check(GetIsZoneVisible(), TEXT("zone_visible_when_shown"));
		// The map may bring its own deployed radii; the test cluster must add exactly its uncovered circles.
		Check(M_MergedCircleCount >= ExpectedTestCircles, TEXT("zone_has_uncovered_test_circles"),
		      FString::Printf(TEXT("zone=%d expected_at_least=%d"), M_MergedCircleCount, ExpectedTestCircles));
		int32 RadiusMeshComponents = 0;
		for (const UBuildRadiusComp* RadiusComp : M_TestRadii)
		{
			TArray<UStaticMeshComponent*> MeshComponents;
			RadiusComp->GetOwner()->GetComponents(MeshComponents);
			RadiusMeshComponents += MeshComponents.Num();
		}
		Check(RadiusMeshComponents == 0, TEXT("build_radius_draws_no_own_mesh"),
		      FString::Printf(TEXT("mesh_components=%d"), RadiusMeshComponents));
		UPlayerBuildRadiusManager* Manager = GetBuildRadiusManager();
		const int32 ConstructionRadii = IsValid(Manager) ? Manager->GetBuildRadiiForConstruction().Num() : 0;
		// Placement still tests every enabled radius, the covered one included.
		Check(ConstructionRadii >= TestCircleCount, TEXT("construction_radii_unchanged"),
		      FString::Printf(TEXT("construction_radii=%d"), ConstructionRadii));
	}
	if (GetPhaseSeconds() < StepSeconds)
	{
		return;
	}
	if (M_TestRadii.IsValidIndex(DisabledCircleIndex) && IsValid(M_TestRadii[DisabledCircleIndex]))
	{
		M_TestRadii[DisabledCircleIndex]->SetEnabled(false);
	}
	EnterPhase(EBuildRadiusZoneTestPhase::ShowingOneDisabled);
	ScheduleCapture(TEXT("zone_one_disabled"), CaptureDelaySeconds);
}

void UBuildRadiusZoneTestSubsystem::TickShowingOneDisabled()
{
	using namespace BuildRadiusZoneTestPrivate;
	if (not bM_HasCheckedPhase && GetPhaseSeconds() >= CheckDelaySeconds)
	{
		bM_HasCheckedPhase = true;
		const int32 CircleCount = GetZoneCircleCount();
		// The refresh timer picks up a radius disabled while the zone is shown.
		Check(CircleCount == M_MergedCircleCount - 1, TEXT("zone_follows_disabled_radius"),
		      FString::Printf(TEXT("zone=%d merged=%d"), CircleCount, M_MergedCircleCount));
	}
	if (GetPhaseSeconds() < StepSeconds)
	{
		return;
	}
	UPlayerBuildRadiusManager* Manager = GetBuildRadiusManager();
	if (IsValid(Manager))
	{
		Manager->ShowBuildRadius(false);
	}
	EnterPhase(EBuildRadiusZoneTestPhase::Hidden);
	ScheduleCapture(TEXT("zone_hidden"), CheckDelaySeconds * 2.f);
}

void UBuildRadiusZoneTestSubsystem::TickHidden()
{
	if (GetPhaseSeconds() < BuildRadiusZoneTestPrivate::CheckDelaySeconds)
	{
		return;
	}
	Check(not GetIsZoneVisible(), TEXT("zone_hidden_when_hidden"));
	EnterPhase(EBuildRadiusZoneTestPhase::Done);
	Finish();
}

void UBuildRadiusZoneTestSubsystem::TickExitPending()
{
	if (not M_PendingCaptures.IsEmpty())
	{
		TakeDueCapture();
		return;
	}
	if (--M_ExitFramesLeft > 0)
	{
		return;
	}
	bM_IsExitPending = false;
	FPlatformMisc::RequestExit(false, TEXT("BuildRadiusZoneValidate"));
}

void UBuildRadiusZoneTestSubsystem::EnterPhase(const EBuildRadiusZoneTestPhase NewPhase)
{
	M_Phase = NewPhase;
	bM_HasCheckedPhase = false;
	M_PhaseStartSeconds = IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
	UE_LOG(LogRTSBuildRadiusZoneTest, Display, TEXT("RTS_BUILD_RADIUS_ZONE phase=%d"), static_cast<int32>(NewPhase));
}

float UBuildRadiusZoneTestSubsystem::GetPhaseSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() - M_PhaseStartSeconds : 0.f;
}

void UBuildRadiusZoneTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (not bCondition)
	{
		++M_FailedChecks;
	}
	UE_LOG(LogRTSBuildRadiusZoneTest, Display, TEXT("RTS_BUILD_RADIUS_ZONE check %s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void UBuildRadiusZoneTestSubsystem::Finish()
{
	UE_LOG(LogRTSBuildRadiusZoneTest, Display, TEXT("RTS_BUILD_RADIUS_ZONE RESULT %s failed_checks=%d"),
	       M_FailedChecks == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedChecks);
	M_ExitFramesLeft = BuildRadiusZoneTestPrivate::ExitFrames;
	bM_IsExitPending = true;
}

void UBuildRadiusZoneTestSubsystem::SpawnTestRadii()
{
	using namespace BuildRadiusZoneTestPrivate;
	const ACPPController* Controller = GetController();
	const APawn* CameraPawn = IsValid(Controller) ? Controller->GetPawn() : nullptr;
	const FVector2D CameraLocation = IsValid(CameraPawn) ? FVector2D(CameraPawn->GetActorLocation()) : FVector2D::ZeroVector;
	M_ClusterCenter = TraceGround(CameraLocation);
	// InitRadiusComp gets a real mesh so the test proves a build radius never draws it.
	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, EnginePlanePath);
	for (const FTestCircle& TestCircle : TestCircles)
	{
		UBuildRadiusComp* RadiusComp = SpawnTestRadius(TestCircle.Offset, TestCircle.Radius, PlaneMesh);
		if (IsValid(RadiusComp))
		{
			M_TestRadii.Add(RadiusComp);
		}
	}
	Check(M_TestRadii.Num() == BuildRadiusZoneTestPrivate::TestCircleCount, TEXT("test_radii_spawned"));
	UE_LOG(LogRTSBuildRadiusZoneTest, Display, TEXT("RTS_BUILD_RADIUS_ZONE cluster_center=%s"),
	       *M_ClusterCenter.ToString());
}

UBuildRadiusComp* UBuildRadiusZoneTestSubsystem::SpawnTestRadius(const FVector2D& Offset, const float Radius,
                                                                 UStaticMesh* RadiusMesh)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return nullptr;
	}
	const FVector Location = TraceGround(FVector2D(M_ClusterCenter) + Offset);
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* RadiusOwner = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Location), SpawnParameters);
	if (not IsValid(RadiusOwner))
	{
		return nullptr;
	}
	USceneComponent* Root = NewObject<USceneComponent>(RadiusOwner, TEXT("Root"));
	RadiusOwner->SetRootComponent(Root);
	Root->RegisterComponent();
	RadiusOwner->SetActorLocation(Location);
	UBuildRadiusComp* RadiusComp = NewObject<UBuildRadiusComp>(RadiusOwner, TEXT("BuildRadius"));
	RadiusComp->RegisterComponent();
	RadiusComp->InitRadiusComp(RadiusMesh, Radius, BuildRadiusZoneTestPrivate::TestRadiusMeshUnitsPerScale, 1.f, 0.f);
	UPlayerBuildRadiusManager* Manager = GetBuildRadiusManager();
	if (IsValid(Manager))
	{
		Manager->RegisterBuildRadiusComponent(RadiusComp);
	}
	return RadiusComp;
}

FVector UBuildRadiusZoneTestSubsystem::TraceGround(const FVector2D& Location) const
{
	const UWorld* World = GetWorld();
	const FVector Start(Location, BuildRadiusZoneTestPrivate::GroundTraceHalfHeight);
	const FVector End(Location, -BuildRadiusZoneTestPrivate::GroundTraceHalfHeight);
	FHitResult Hit;
	if (IsValid(World) && World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility))
	{
		return Hit.ImpactPoint;
	}
	return FVector(Location, 0.f);
}

void UBuildRadiusZoneTestSubsystem::ScheduleCapture(const FString& MomentName, const float DelaySeconds)
{
	if (M_CaptureDirectory.IsEmpty() || not IsValid(GetWorld()))
	{
		return;
	}
	M_PendingCaptures.Add(TPair<float, FString>(GetWorld()->GetTimeSeconds() + DelaySeconds, MomentName));
}

void UBuildRadiusZoneTestSubsystem::TakeDueCapture()
{
	if (M_PendingCaptures.IsEmpty() || not IsValid(GetWorld()))
	{
		return;
	}
	// One request per frame: the engine keeps only the last screenshot request of a frame.
	const int32 DueIndex = M_PendingCaptures.IndexOfByPredicate([Now = GetWorld()->GetTimeSeconds()](
		const TPair<float, FString>& PendingCapture)
		{
			return Now >= PendingCapture.Key;
		});
	if (DueIndex == INDEX_NONE)
	{
		return;
	}
	const FString CapturePath = FPaths::Combine(M_CaptureDirectory, M_PendingCaptures[DueIndex].Value + TEXT(".png"));
	FScreenshotRequest::RequestScreenshot(CapturePath, true, false);
	UE_LOG(LogRTSBuildRadiusZoneTest, Display, TEXT("RTS_BUILD_RADIUS_ZONE capture %s"), *CapturePath);
	M_PendingCaptures.RemoveAt(DueIndex);
}

void UBuildRadiusZoneTestSubsystem::HoldCameraStill() const
{
	// Edge scrolling reads the machine's cursor even offscreen; hold the camera on the cluster.
	const ACPPController* Controller = GetController();
	if (IsValid(Controller))
	{
		Controller->SetCameraMovementDisabled(true);
	}
}

ACPPController* UBuildRadiusZoneTestSubsystem::GetController() const
{
	return FRTS_Statics::GetRTSController(GetWorld());
}

UPlayerBuildRadiusManager* UBuildRadiusZoneTestSubsystem::GetBuildRadiusManager() const
{
	return FRTS_Statics::GetPlayerBuildRadiusManager(GetWorld());
}

ABuildRadiusZoneDecal* UBuildRadiusZoneTestSubsystem::FindZoneDecal() const
{
	for (TActorIterator<ABuildRadiusZoneDecal> It(GetWorld()); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

bool UBuildRadiusZoneTestSubsystem::GetIsZoneVisible() const
{
	const ABuildRadiusZoneDecal* ZoneDecal = FindZoneDecal();
	const UDecalComponent* Decal = IsValid(ZoneDecal) ? ZoneDecal->FindComponentByClass<UDecalComponent>() : nullptr;
	return IsValid(Decal) && Decal->IsVisible() && IsValid(Decal->GetDecalMaterial());
}

int32 UBuildRadiusZoneTestSubsystem::GetZoneCircleCount() const
{
	const ABuildRadiusZoneDecal* ZoneDecal = FindZoneDecal();
	const UDecalComponent* Decal = IsValid(ZoneDecal) ? ZoneDecal->FindComponentByClass<UDecalComponent>() : nullptr;
	const UMaterialInstanceDynamic* ZoneMaterial = IsValid(Decal)
		                                               ? Cast<UMaterialInstanceDynamic>(Decal->GetDecalMaterial())
		                                               : nullptr;
	float CircleCount = 0.f;
	if (IsValid(ZoneMaterial))
	{
		ZoneMaterial->GetScalarParameterValue(FMaterialParameterInfo(BuildRadiusZoneTestPrivate::ZoneCircleCountParameter),
		                                      CircleCount);
	}
	return FMath::RoundToInt(CircleCount);
}
