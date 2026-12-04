// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ResourceDepletionTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Algo/Find.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallChunkLayout.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceDepletion/ResourceDepletionComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSResourceDepletionTest, Log, All);

namespace ResourceDepletionTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("ResourceDepletionValidate");
	// Every resource Blueprint under these folders is drained once.
	const TCHAR* const FieldClassFolders[] = {
		TEXT("RTS_Survival/Blueprints/Resources/ChildBps/Radixite"),
		TEXT("RTS_Survival/Blueprints/Resources/ChildBps/Metal")
	};
	constexpr float StartDelaySeconds = 3.f;
	// The component builds its chunk order on the first tick after BeginPlay.
	constexpr float InitSeconds = 1.5f;
	constexpr float StepIntervalSeconds = 0.25f;
	constexpr int32 DrainSteps = 9;
	constexpr float StepShare = 0.1f;
	// Thresholds are jittered by up to half a chunk's own share and chunks are coarse on small meshes.
	constexpr float ShareTolerance = 0.2f;
	constexpr float CollapseSettleSeconds = 1.f;
	// DestroyDelayAfterCollapse (4.5 s) plus margin.
	constexpr float DestroyWaitSeconds = 7.f;
	constexpr int32 MaxHarvestCalls = 100000;
	constexpr int32 FieldsPerRow = 9;
	constexpr float FieldSpacingCm = 2500.f;
	constexpr float RowDistanceCm = 3000.f;
	constexpr int32 FramesBeforeExit = 3;
	// The crater stays (only its crystals and core break); every other resource goes after collapsing.
	const TCHAR* const KeptAfterEmptyClassPart = TEXT("Crater");
	// -ResourceDepletionShots=<folder>: rendered run only (no -nullrhi), pictures at 0, 50 and 90% harvested.
	const TCHAR* const ShotsSwitch = TEXT("ResourceDepletionShots=");
	const TCHAR* const ShowcaseClasses[] = {
		TEXT("Resource_Radixite_Crystal"), TEXT("Resource_Radixite_Crystal_Large"), TEXT("Resource_Radixite_Crater0"),
		TEXT("Resource_Metal_Ore_Gelbguss"), TEXT("Resource_Metal_Ore_Glaskopf"), TEXT("Resource_Metal_Barrels"),
		TEXT("Resource_Metal_Rails"), TEXT("Resource_MetalTower"), TEXT("Resource_Metal_BrokenWaterTank"),
		TEXT("Resource_Metal_Ruin1")
	};
	// Steps after which the drain stops for pictures (50% and 90% harvested).
	constexpr int32 ShotAfterStepHalf = 5;
	constexpr int32 ShotAfterStepLast = 9;
	constexpr int32 PercentPerStep = 10;
	// Frames for the view target, the chunk mask and temporal AA to settle, then for the capture to finish.
	constexpr int32 ShotSettleFrames = 12;
	constexpr int32 ShotCaptureFrames = 4;
	constexpr float ShotPitchDegrees = -40.f;
	constexpr float ShotYawDegrees = 45.f;
	constexpr float ShotFieldOfViewDegrees = 60.f;
	// Distance in bounds radii: the resource fills about two thirds of the picture.
	constexpr float ShotDistanceInRadii = 2.2f;
}

bool UResourceDepletionTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), ResourceDepletionTestPrivate::ValidateSwitch);
}

TStatId UResourceDepletionTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UResourceDepletionTestSubsystem, STATGROUP_Tickables);
}

void UResourceDepletionTestSubsystem::Tick(const float DeltaTime)
{
	if (bM_IsExitPending)
	{
		TickExitPending();
		return;
	}
	const UWorld* World = GetWorld();
	if (M_Phase == EResourceDepletionTestPhase::Inactive || not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (M_PhaseStartSeconds < 0.f)
	{
		M_PhaseStartSeconds = World->GetTimeSeconds();
		UE_LOG(LogRTSResourceDepletionTest, Display, TEXT("RTS_DEPLETION_TEST started map=%s"), *World->GetName());
	}
	switch (M_Phase)
	{
	case EResourceDepletionTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EResourceDepletionTestPhase::WaitingForInit:
		TickWaitingForInit();
		return;
	case EResourceDepletionTestPhase::Draining:
		TickDraining();
		return;
	case EResourceDepletionTestPhase::WaitingAfterEmpty:
		TickWaitingAfterEmpty();
		return;
	case EResourceDepletionTestPhase::WaitingForDestroy:
		TickWaitingForDestroy();
		return;
	case EResourceDepletionTestPhase::Shooting:
		TickShooting();
		return;
	default:
		return;
	}
}

void UResourceDepletionTestSubsystem::TickWaitingForStart()
{
	StartGameAndUnpause();
	if (GetPhaseSeconds() < ResourceDepletionTestPrivate::StartDelaySeconds)
	{
		return;
	}
	SpawnEveryFieldClass();
	EnterPhase(EResourceDepletionTestPhase::WaitingForInit);
}

void UResourceDepletionTestSubsystem::TickWaitingForInit()
{
	if (GetPhaseSeconds() < ResourceDepletionTestPrivate::InitSeconds)
	{
		return;
	}
	for (FResourceDepletionTestField& EachField : M_Fields)
	{
		CheckInitialState(EachField);
	}
	M_StepIndex = 0;
	QueueShotsOrDrain(0);
}

void UResourceDepletionTestSubsystem::TickDraining()
{
	using namespace ResourceDepletionTestPrivate;
	if (GetPhaseSeconds() < StepIntervalSeconds)
	{
		return;
	}
	if (M_StepIndex < DrainSteps)
	{
		const float HarvestedShare = StepShare * (M_StepIndex + 1);
		for (FResourceDepletionTestField& EachField : M_Fields)
		{
			DrainStep(EachField, HarvestedShare);
		}
		++M_StepIndex;
		const bool bShootNow = M_StepIndex == ShotAfterStepHalf || M_StepIndex == ShotAfterStepLast;
		if (bShootNow)
		{
			QueueShotsOrDrain(M_StepIndex * PercentPerStep);
			return;
		}
		EnterPhase(EResourceDepletionTestPhase::Draining);
		return;
	}
	for (FResourceDepletionTestField& EachField : M_Fields)
	{
		EmptyField(EachField);
	}
	EnterPhase(EResourceDepletionTestPhase::WaitingAfterEmpty);
}

void UResourceDepletionTestSubsystem::TickWaitingAfterEmpty()
{
	if (GetPhaseSeconds() < ResourceDepletionTestPrivate::CollapseSettleSeconds)
	{
		return;
	}
	for (const FResourceDepletionTestField& EachField : M_Fields)
	{
		CheckCollapsed(EachField);
	}
	EnterPhase(EResourceDepletionTestPhase::WaitingForDestroy);
}

void UResourceDepletionTestSubsystem::TickWaitingForDestroy()
{
	if (GetPhaseSeconds() < ResourceDepletionTestPrivate::DestroyWaitSeconds)
	{
		return;
	}
	for (const FResourceDepletionTestField& EachField : M_Fields)
	{
		const ACPPResourceMaster* Field = EachField.Field.Get();
		const bool bIsGone = not IsValid(Field) || Field->IsActorBeingDestroyed();
		Check(bIsGone == EachField.bExpectDestroyed, TEXT("owner_after_empty"),
		      FString::Printf(TEXT("%s gone=%d expected=%d"), *EachField.ClassName, bIsGone ? 1 : 0,
		                      EachField.bExpectDestroyed ? 1 : 0));
	}
	Finish();
}

void UResourceDepletionTestSubsystem::QueueShotsOrDrain(const int32 HarvestedPercent)
{
	using namespace ResourceDepletionTestPrivate;
	M_ShotQueue.Reset();
	FString Folder;
	if (FParse::Value(FCommandLine::Get(), ShotsSwitch, Folder))
	{
		M_ShotFolder = Folder;
		for (int32 Index = 0; Index < M_Fields.Num(); ++Index)
		{
			const bool bIsShowcase = Algo::FindByPredicate(ShowcaseClasses, [this, Index](const TCHAR* const Name)
			{
				return M_Fields[Index].ClassName == Name;
			}) != nullptr;
			if (bIsShowcase)
			{
				M_ShotQueue.Add(Index);
			}
		}
	}
	M_ShotPercent = HarvestedPercent;
	M_ShotFrame = 0;
	EnterPhase(M_ShotQueue.IsEmpty() ? EResourceDepletionTestPhase::Draining : EResourceDepletionTestPhase::Shooting);
}

void UResourceDepletionTestSubsystem::TickShooting()
{
	using namespace ResourceDepletionTestPrivate;
	if (M_ShotQueue.IsEmpty())
	{
		EnterPhase(EResourceDepletionTestPhase::Draining);
		return;
	}
	const FResourceDepletionTestField& TestField = M_Fields[M_ShotQueue[0]];
	if (M_ShotFrame == 0)
	{
		AimShotCamera(TestField);
	}
	else if (M_ShotFrame == ShotSettleFrames)
	{
		const FString File = FPaths::Combine(M_ShotFolder, FString::Printf(
			                                     TEXT("%s_%03d.png"), *TestField.ClassName, M_ShotPercent));
		FScreenshotRequest::RequestScreenshot(File, false, false);
		UE_LOG(LogRTSResourceDepletionTest, Display, TEXT("RTS_DEPLETION_TEST shot %s"), *File);
	}
	else if (M_ShotFrame >= ShotSettleFrames + ShotCaptureFrames)
	{
		M_ShotQueue.RemoveAt(0);
		M_ShotFrame = 0;
		return;
	}
	++M_ShotFrame;
}

void UResourceDepletionTestSubsystem::AimShotCamera(const FResourceDepletionTestField& TestField)
{
	using namespace ResourceDepletionTestPrivate;
	UWorld* World = GetWorld();
	const ACPPResourceMaster* Field = TestField.Field.Get();
	APlayerController* PlayerController = IsValid(World) ? World->GetFirstPlayerController() : nullptr;
	if (not IsValid(Field) || not IsValid(PlayerController))
	{
		return;
	}
	if (not M_ShotCamera.IsValid())
	{
		M_ShotCamera = World->SpawnActor<ACameraActor>();
		// The fog of war is a post-process material that blacks out unexplored ground; the pictures need the resources.
		if (GEngine != nullptr)
		{
			GEngine->Exec(World, TEXT("ShowFlag.PostProcessMaterial 0"));
		}
	}
	ACameraActor* Camera = M_ShotCamera.Get();
	if (not IsValid(Camera))
	{
		return;
	}
	// Bounds of the meshes only: the hidden geometry collections can be far larger.
	FBox Bounds(ForceInit);
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(Field);
	for (const UStaticMeshComponent* EachComponent : MeshComponents)
	{
		if (IsValid(EachComponent) && EachComponent->IsVisible())
		{
			Bounds += EachComponent->Bounds.GetBox();
		}
	}
	const FVector Centre = Bounds.IsValid ? Bounds.GetCenter() : Field->GetActorLocation();
	const float Radius = Bounds.IsValid ? Bounds.GetExtent().Size() : 500.f;
	const FRotator ViewRotation(ShotPitchDegrees, ShotYawDegrees, 0.f);
	Camera->GetCameraComponent()->SetFieldOfView(ShotFieldOfViewDegrees);
	Camera->SetActorLocationAndRotation(Centre - ViewRotation.Vector() * Radius * ShotDistanceInRadii, ViewRotation);
	PlayerController->SetViewTarget(Camera);
}

void UResourceDepletionTestSubsystem::SpawnEveryFieldClass()
{
	using namespace ResourceDepletionTestPrivate;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	TArray<FString> PackageFiles;
	for (const TCHAR* const Folder : FieldClassFolders)
	{
		TArray<FString> FolderFiles;
		IFileManager::Get().FindFilesRecursive(FolderFiles, *(FPaths::ProjectContentDir() / Folder), TEXT("*.uasset"),
		                                       true, false);
		PackageFiles.Append(FolderFiles);
	}
	PackageFiles.Sort();
	// Around the player's camera: the start area is revealed in the fog of war (rendered pictures).
	const APlayerController* PlayerController = World->GetFirstPlayerController();
	const APawn* CameraPawn = IsValid(PlayerController) ? PlayerController->GetPawn() : nullptr;
	const FVector Origin = IsValid(CameraPawn) ? FVector(CameraPawn->GetActorLocation().X,
	                                                     CameraPawn->GetActorLocation().Y, 0.f) : FVector::ZeroVector;
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (const FString& EachFile : PackageFiles)
	{
		FString PackageName;
		if (not FPackageName::TryConvertFilenameToLongPackageName(EachFile, PackageName))
		{
			continue;
		}
		const FString AssetName = FPackageName::GetShortName(PackageName);
		UClass* FieldClass = LoadClass<ACPPResourceMaster>(
			nullptr, *FString::Printf(TEXT("%s.%s_C"), *PackageName, *AssetName), nullptr, LOAD_Quiet | LOAD_NoWarn);
		if (not IsValid(FieldClass) || FieldClass->HasAnyClassFlags(CLASS_Abstract))
		{
			continue;
		}
		const int32 Index = M_Fields.Num();
		const FVector Wanted = Origin + FVector(((Index % FieldsPerRow) - FieldsPerRow / 2) * FieldSpacingCm,
		                                        (Index / FieldsPerRow == 0 ? -1.f : 1.f) * RowDistanceCm, 0.f);
		FVector Ground = Wanted;
		GlobalAbilityHelpers::TryFindGroundLocation(this, Wanted, Ground);
		ACPPResourceMaster* Field = World->SpawnActor<ACPPResourceMaster>(FieldClass, FTransform(Ground),
		                                                                  SpawnParameters);
		if (not IsValid(Field))
		{
			Check(false, TEXT("field_spawned"), AssetName);
			continue;
		}
		FResourceDepletionTestField& Entry = M_Fields.AddDefaulted_GetRef();
		Entry.Field = Field;
		Entry.Depletion = Field->FindComponentByClass<UResourceDepletionComponent>();
		Entry.ClassName = AssetName;
		Entry.bExpectDestroyed = not AssetName.Contains(KeptAfterEmptyClassPart);
	}
	Check(M_Fields.Num() > 0, TEXT("fields_spawned"),
	      FString::Printf(TEXT("classes=%d files=%d"), M_Fields.Num(), PackageFiles.Num()));
}

void UResourceDepletionTestSubsystem::CheckInitialState(FResourceDepletionTestField& TestField)
{
	const UResourceDepletionComponent* Depletion = TestField.Depletion.Get();
	Check(IsValid(Depletion), TEXT("depletion_component"), TestField.ClassName);
	if (not IsValid(Depletion))
	{
		return;
	}
	const int32 Chunks = Depletion->GetChunkCount();
	const int32 Stump = Depletion->GetStumpChunkCount();
	Check(Chunks > 0, TEXT("has_chunks"), FString::Printf(TEXT("%s chunks=%d"), *TestField.ClassName, Chunks));
	Check(Depletion->GetHiddenChunkCount() == 0, TEXT("intact_at_start"),
	      FString::Printf(TEXT("%s hidden=%d"), *TestField.ClassName, Depletion->GetHiddenChunkCount()));
	Check(Stump >= 1 && Stump < Chunks, TEXT("stump_size"),
	      FString::Printf(TEXT("%s stump=%d of %d"), *TestField.ClassName, Stump, Chunks));
	TestField.LastHiddenChunks = 0;
}

void UResourceDepletionTestSubsystem::DrainStep(FResourceDepletionTestField& TestField, const float HarvestedShare)
{
	ACPPResourceMaster* Field = TestField.Field.Get();
	UResourceComponent* Resource = IsValid(Field) ? Field->GetResourceComponent() : nullptr;
	const UResourceDepletionComponent* Depletion = TestField.Depletion.Get();
	if (not IsValid(Resource) || not IsValid(Depletion) || Depletion->GetChunkCount() == 0)
	{
		return;
	}
	const int32 TargetLeft = FMath::RoundToInt(Resource->GetOriginalTotalAmount() * (1.f - HarvestedShare));
	// Trip-sized cuts like a harvester: one AmountPerHarvest per call.
	for (int32 Call = 0; Call < ResourceDepletionTestPrivate::MaxHarvestCalls
	     && Resource->GetTotalAmount() > TargetLeft; ++Call)
	{
		Resource->HarvestResource(Resource->GetTotalAmount() - TargetLeft);
	}
	const float Harvested = 1.f - Resource->GetFractionLeft();
	const int32 Hidden = Depletion->GetHiddenChunkCount();
	const int32 Chunks = Depletion->GetChunkCount();
	const int32 Collapsed = Depletion->GetCollapsedMeshCount();
	const float Broken = Depletion->GetBrokenWeightShare();
	UE_LOG(LogRTSResourceDepletionTest, Display,
	       TEXT("RTS_DEPLETION_TEST step %s harvested=%.3f broken=%.3f hidden=%d of %d collapsed_meshes=%d"),
	       *TestField.ClassName, Harvested, Broken, Hidden, Chunks, Collapsed);
	Check(Hidden >= TestField.LastHiddenChunks, TEXT("hidden_monotonic"),
	      FString::Printf(TEXT("%s %d -> %d"), *TestField.ClassName, TestField.LastHiddenChunks, Hidden));
	TestField.LastHiddenChunks = Hidden;
	// Blueprint part collapses (tower sides) are ignored while the resource holds an amount.
	Check(Collapsed == 0, TEXT("no_part_collapse_mid_harvest"),
	      FString::Printf(TEXT("%s collapsed_meshes=%d"), *TestField.ClassName, Collapsed));
	Check(FMath::Abs(Broken - Harvested) <= ResourceDepletionTestPrivate::ShareTolerance,
	      TEXT("broken_follows_harvest"),
	      FString::Printf(TEXT("%s harvested=%.3f broken=%.3f"), *TestField.ClassName, Harvested, Broken));
	Check(Hidden <= Chunks - Depletion->GetStumpChunkCount(), TEXT("stump_kept"),
	      FString::Printf(TEXT("%s hidden=%d stump=%d of %d"), *TestField.ClassName, Hidden,
	                      Depletion->GetStumpChunkCount(), Chunks));
}

void UResourceDepletionTestSubsystem::EmptyField(const FResourceDepletionTestField& TestField) const
{
	ACPPResourceMaster* Field = TestField.Field.Get();
	UResourceComponent* Resource = IsValid(Field) ? Field->GetResourceComponent() : nullptr;
	if (not IsValid(Resource))
	{
		return;
	}
	for (int32 Call = 0; Call < ResourceDepletionTestPrivate::MaxHarvestCalls && Resource->StillContainsResources();
	     ++Call)
	{
		Resource->HarvestResource(MAX_int32);
	}
}

void UResourceDepletionTestSubsystem::CheckCollapsed(const FResourceDepletionTestField& TestField)
{
	const ACPPResourceMaster* Field = TestField.Field.Get();
	if (not IsValid(Field))
	{
		// Gone within a second is only right for a resource that is destroyed after it empties.
		Check(TestField.bExpectDestroyed, TEXT("stump_thrown"), TestField.ClassName + TEXT(" already gone"));
		return;
	}
	int32 VisibleChunkMeshes = 0;
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(Field);
	for (const UStaticMeshComponent* EachComponent : MeshComponents)
	{
		UStaticMesh* Mesh = IsValid(EachComponent) ? EachComponent->GetStaticMesh() : nullptr;
		const bool bIsChunkMesh = IsValid(Mesh) && Mesh->GetAssetUserData<UWallChunkLayout>() != nullptr;
		VisibleChunkMeshes += bIsChunkMesh && EachComponent->IsVisible() ? 1 : 0;
	}
	Check(VisibleChunkMeshes == 0, TEXT("stump_thrown"),
	      FString::Printf(TEXT("%s visible_chunk_meshes=%d"), *TestField.ClassName, VisibleChunkMeshes));
	int32 SimulatingCollections = 0;
	TInlineComponentArray<UGeometryCollectionComponent*> Collections(Field);
	for (const UGeometryCollectionComponent* EachCollection : Collections)
	{
		SimulatingCollections += IsValid(EachCollection) && EachCollection->IsVisible()
		                         && EachCollection->IsSimulatingPhysics()
			                         ? 1
			                         : 0;
	}
	Check(SimulatingCollections == 0, TEXT("no_geometry_collection_collapse"),
	      FString::Printf(TEXT("%s simulating=%d"), *TestField.ClassName, SimulatingCollections));
}

void UResourceDepletionTestSubsystem::StartGameAndUnpause() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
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
}

float UResourceDepletionTestSubsystem::GetPhaseSeconds() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) && M_PhaseStartSeconds >= 0.f ? World->GetTimeSeconds() - M_PhaseStartSeconds : 0.f;
}

void UResourceDepletionTestSubsystem::EnterPhase(const EResourceDepletionTestPhase NewPhase)
{
	M_Phase = NewPhase;
	const UWorld* World = GetWorld();
	M_PhaseStartSeconds = IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

void UResourceDepletionTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(LogRTSResourceDepletionTest, Display, TEXT("RTS_DEPLETION_TEST check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void UResourceDepletionTestSubsystem::Finish()
{
	M_Phase = EResourceDepletionTestPhase::Inactive;
	UE_LOG(LogRTSResourceDepletionTest, Display, TEXT("RTS_DEPLETION_TEST RESULT %s failed_checks=%d fields=%d"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedCheckCount, M_Fields.Num());
	bM_IsExitPending = true;
	M_ExitFramesLeft = ResourceDepletionTestPrivate::FramesBeforeExit;
}

void UResourceDepletionTestSubsystem::TickExitPending()
{
	if (--M_ExitFramesLeft > 0)
	{
		return;
	}
	bM_IsExitPending = false;
	FPlatformMisc::RequestExit(false, TEXT("ResourceDepletionValidate"));
}

#else

bool UResourceDepletionTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UResourceDepletionTestSubsystem::Tick(float DeltaTime)
{
}

TStatId UResourceDepletionTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UResourceDepletionTestSubsystem, STATGROUP_Tickables);
}

#endif
