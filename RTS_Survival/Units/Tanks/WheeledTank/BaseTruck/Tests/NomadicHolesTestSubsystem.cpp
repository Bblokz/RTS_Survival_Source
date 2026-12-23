// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#include "NomadicHolesTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "ShaderCompiler.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNomadicHoles, Log, All);

namespace NomadicHolesTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("NomadicHolesValidate");
	constexpr float StartDelaySeconds = 4.f;
	constexpr float BuiltSeconds = 1.f;
	// Textures stream in and new shaders compile before the first picture.
	constexpr float BuiltSecondsWithPictures = 6.f;
	const FLinearColor NoTeamColor(0.f, 0.f, 0.f, 0.f);
	const FLinearColor RedTeamColor(0.80f, 0.02f, 0.02f, 1.f);
	const FLinearColor BlueTeamColor(0.02f, 0.10f, 0.80f, 1.f);
	constexpr float CameraRadiusFactor = 1.75f;
	constexpr float AfterRepairSeconds = 0.3f;
	constexpr float AfterDeathSeconds = 1.5f;
	constexpr float SpawnYawDeg = 90.f;
	constexpr float YawToleranceDeg = 1.f;
	constexpr float HitDamageShare = 0.1f;
	constexpr float KillDamageFactor = 100.f;
	constexpr int32 ShellDirectionCount = 4;
	// Tried from high to low until a shell meets the mesh: the airbase is a low ring round an open court.
	constexpr float ShellHeightShares[] = {0.4f, 0.25f, 0.12f};
	constexpr float ShellStandOff = 500.f;
	constexpr uint8 PlayerIndex = 1;
	const FName BuildingMeshName(TEXT("BuildingMeshComp"));
	const TCHAR* const HoleMaterialSuffix = TEXT("_WallHoles");
}

bool UNomadicHolesTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), NomadicHolesTestPrivate::TestSwitch);
}

TStatId UNomadicHolesTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UNomadicHolesTestSubsystem, STATGROUP_Tickables);
}

void UNomadicHolesTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Stage)
	{
	case ENomadicHolesTestStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case ENomadicHolesTestStage::SpawningNext:
		TickSpawningNext();
		return;
	case ENomadicHolesTestStage::WaitingForBuilt:
		TickWaitingForBuilt();
		return;
	case ENomadicHolesTestStage::WaitingAfterRepair:
		TickWaitingAfterRepair();
		return;
	case ENomadicHolesTestStage::WaitingAfterDeath:
		TickWaitingAfterDeath();
		return;
	case ENomadicHolesTestStage::Finished:
		return;
	}
}

void UNomadicHolesTestSubsystem::TickWaitingForStart()
{
	using namespace NomadicHolesTestPrivate;
	if (not StartGameAndGetIsReady())
	{
		return;
	}
	if (M_BootSeconds < 0.f)
	{
		M_BootSeconds = GetNow();
		return;
	}
	if (GetNow() - M_BootSeconds < StartDelaySeconds)
	{
		return;
	}
	float AnchorX = 0.f;
	float AnchorY = 0.f;
	FString Classes;
	FParse::Value(FCommandLine::Get(), TEXT("NomadicHolesAnchorX="), AnchorX);
	FParse::Value(FCommandLine::Get(), TEXT("NomadicHolesAnchorY="), AnchorY);
	FParse::Value(FCommandLine::Get(), TEXT("NomadicHolesClasses="), Classes, false);
	Classes.ParseIntoArray(M_ClassPaths, TEXT(","));
	const bool bHasAnchor = GlobalAbilityHelpers::TryFindGroundLocation(this, FVector(AnchorX, AnchorY, 0.f), M_Anchor);
	Check(bHasAnchor && not M_ClassPaths.IsEmpty(), TEXT("anchor_and_classes"), FString::FromInt(M_ClassPaths.Num()));
	if (not bHasAnchor)
	{
		Finish();
		return;
	}
	FString PictureFolder;
	if (FParse::Value(FCommandLine::Get(), TEXT("NomadicHolesCapture="), PictureFolder))
	{
		M_CaptureRig.Init(*GetWorld(), PictureFolder);
	}
	EnterStage(ENomadicHolesTestStage::SpawningNext);
}

void UNomadicHolesTestSubsystem::TickSpawningNext()
{
	using namespace NomadicHolesTestPrivate;
	++M_ClassIndex;
	if (not M_ClassPaths.IsValidIndex(M_ClassIndex))
	{
		Finish();
		return;
	}
	UClass* const BuildingClass = LoadClass<ANomadicVehicle>(nullptr, *M_ClassPaths[M_ClassIndex]);
	// The class itself has to start as a building: these are placed on site.
	ANomadicVehicle* const Building = IsValid(BuildingClass)
		? Cast<ANomadicVehicle>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), BuildingClass, FTransform(FRotator(0.f, SpawnYawDeg, 0.f), M_Anchor), PlayerIndex,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [](AActor&) {}))
		: nullptr;
	UWallHoleDamageComponent* const Holes = IsValid(Building)
		? Building->FindComponentByClass<UWallHoleDamageComponent>() : nullptr;
	Check(IsValid(Building) && IsValid(Holes), GetCurrentName() + TEXT("_spawns_with_holes_component"));
	if (not IsValid(Building) || not IsValid(Holes) || not IsValid(Building->GetHealthComponent()))
	{
		return;
	}
	M_Building = Building;
	M_Holes = Holes;
	const float HealthBefore = Building->GetHealthComponent()->GetCurrentHealth();
	DealShellDamage(*Building, HealthBefore * HitDamageShare, Building->GetActorLocation() + FVector(0.0, 0.0, 200.0),
	                FVector::ForwardVector);
	Check(Building->GetNomadicStatus() != ENomadStatus::Building && Holes->GetHoleCount() == 0,
	      GetCurrentName() + TEXT("_no_hole_before_it_stands"),
	      FString::Printf(TEXT("health %.0f -> %.0f"), HealthBefore, Building->GetHealthComponent()->GetCurrentHealth()));
	EnterStage(ENomadicHolesTestStage::WaitingForBuilt);
}

void UNomadicHolesTestSubsystem::TickWaitingForBuilt()
{
	using namespace NomadicHolesTestPrivate;
	if (GetStageElapsed() < BuiltSeconds)
	{
		return;
	}
	ANomadicVehicle* const Building = M_Building.Get();
	UWallHoleDamageComponent* const Holes = M_Holes.Get();
	const bool bStands = IsValid(Building) && Building->ShippingTest_ForceFinishConversionToBuilding();
	if (bStands && M_CaptureRig.GetIsEnabled() && GetStageElapsed() < BuiltSecondsWithPictures)
	{
		return;
	}
	Check(bStands, GetCurrentName() + TEXT("_becomes_a_building"));
	UStaticMeshComponent* const Mesh = bStands ? FindBuildingMesh(*Building) : nullptr;
	if (not IsValid(Mesh) || not IsValid(Holes))
	{
		Check(false, GetCurrentName() + TEXT("_has_a_building_mesh"));
		EnterStage(ENomadicHolesTestStage::SpawningNext);
		return;
	}
	CheckBuilt(*Building, *Mesh);
	CaptureBuilding(*Building, *Mesh, NoTeamColor, TEXT("none"));
	CaptureBuilding(*Building, *Mesh, RedTeamColor, TEXT("red"));
	CaptureBuilding(*Building, *Mesh, BlueTeamColor, TEXT("blue"));
	Check(CountHoleMaterials(*Mesh) == 0, GetCurrentName() + TEXT("_opaque_while_intact"));
	const int32 HitCount = FireShells(*Building, *Mesh, HitDamageShare);
	const int32 HoleCount = Holes->GetHoleCount();
	Check(HitCount > 0 && HoleCount > 0, GetCurrentName() + TEXT("_shells_cut_holes"),
	      FString::Printf(TEXT("hits=%d holes=%d"), HitCount, HoleCount));
	Check(CountHoleMaterials(*Mesh) > 0, GetCurrentName() + TEXT("_hole_materials_on"),
	      FString::FromInt(CountHoleMaterials(*Mesh)));
	Building->GetHealthComponent()->Heal(Building->GetHealthComponent()->GetMaxHealth());
	EnterStage(ENomadicHolesTestStage::WaitingAfterRepair);
}

void UNomadicHolesTestSubsystem::CaptureBuilding(ANomadicVehicle& Building, const UStaticMeshComponent& Mesh,
                                                  const FLinearColor& TeamColor, const FString& Look) const
{
	URTSGameInstance* const GameInstance = Cast<URTSGameInstance>(GetWorld()->GetGameInstance());
	if (not M_CaptureRig.GetIsEnabled() || not IsValid(GameInstance))
	{
		return;
	}
	GameInstance->SetPlayerTeamColor(TeamColor);
	FRTS_TeamColor::RefreshPlayerTeamColorOnActor(&Building);
#if WITH_EDITOR
	// A material that still compiles is drawn as the grey default one.
	if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling())
	{
		GShaderCompilingManager->FinishAllCompilation();
	}
#endif
	const float Distance = Mesh.Bounds.SphereRadius * NomadicHolesTestPrivate::CameraRadiusFactor;
	const TArray<FB4HowitzerCameraView> Views = {
		{TEXT("front"), FVector(0.62, -0.42, 0.66) * Distance, FVector::ZeroVector, 55.f},
		{TEXT("rear"), FVector(-0.62, 0.42, 0.66) * Distance, FVector::ZeroVector, 55.f}
	};
	M_CaptureRig.CaptureViews(*GetWorld(), FTransform(Mesh.GetComponentQuat(), Mesh.Bounds.Origin), Views,
	                          GetCurrentName() + TEXT("_") + Look);
}

void UNomadicHolesTestSubsystem::CheckBuilt(const ANomadicVehicle& Building, const UStaticMeshComponent& Mesh)
{
	using namespace NomadicHolesTestPrivate;
	Check(IsValid(Mesh.GetStaticMesh()) && Mesh.IsVisible(), GetCurrentName() + TEXT("_mesh_shows"),
	      GetNameSafe(Mesh.GetStaticMesh()));
	const float MeshYaw = Mesh.GetComponentRotation().Yaw;
	Check(FMath::Abs(FMath::FindDeltaAngleDegrees(MeshYaw, SpawnYawDeg)) < YawToleranceDeg,
	      GetCurrentName() + TEXT("_faces_the_way_it_was_placed"),
	      FString::Printf(TEXT("mesh yaw %.1f, actor yaw %.1f"), MeshYaw, Building.GetActorRotation().Yaw));
	int32 AttachmentCount = 0;
	FString Names;
	TArray<AActor*> Children;
	Building.GetAttachedActors(Children);
	for (const AActor* const Child : Children)
	{
		if (IsValid(Child) && not Child->GetAttachParentSocketName().IsNone())
		{
			++AttachmentCount;
			Names += Child->GetClass()->GetName() + TEXT("@") + Child->GetAttachParentSocketName().ToString()
				+ FString::Printf(TEXT(" yaw %.0f; "), Child->GetActorRotation().Yaw);
		}
	}
	FString Expected;
	TArray<FString> ExpectedCounts;
	FParse::Value(FCommandLine::Get(), TEXT("NomadicHolesAttachments="), Expected, false);
	Expected.ParseIntoArray(ExpectedCounts, TEXT(","));
	if (ExpectedCounts.IsValidIndex(M_ClassIndex))
	{
		Check(AttachmentCount == FCString::Atoi(*ExpectedCounts[M_ClassIndex]), GetCurrentName() + TEXT("_attachments"),
		      FString::Printf(TEXT("%d of %s"), AttachmentCount, *ExpectedCounts[M_ClassIndex]));
	}
	UE_LOG(LogRTSNomadicHoles, Display, TEXT("RTS_NOMADHOLES_TEST INFO %s attachments=%d %s"), *GetCurrentName(),
	       AttachmentCount, *Names);
	Check(Mesh.GetNumMaterials() > 0 && IsValid(Mesh.GetMaterial(0)), GetCurrentName() + TEXT("_has_materials"));
}

void UNomadicHolesTestSubsystem::TickWaitingAfterRepair()
{
	using namespace NomadicHolesTestPrivate;
	if (GetStageElapsed() < AfterRepairSeconds)
	{
		return;
	}
	ANomadicVehicle* const Building = M_Building.Get();
	UWallHoleDamageComponent* const Holes = M_Holes.Get();
	UStaticMeshComponent* const Mesh = IsValid(Building) ? FindBuildingMesh(*Building) : nullptr;
	if (not IsValid(Mesh) || not IsValid(Holes))
	{
		Check(false, GetCurrentName() + TEXT("_still_there_after_repair"));
		EnterStage(ENomadicHolesTestStage::SpawningNext);
		return;
	}
	Check(Holes->GetHoleCount() == 0 && CountHoleMaterials(*Mesh) == 0, GetCurrentName() + TEXT("_repair_closes_holes"),
	      FString::Printf(TEXT("holes=%d"), Holes->GetHoleCount()));
	FireShells(*Building, *Mesh, HitDamageShare);
	CaptureBuilding(*Building, *Mesh, RedTeamColor, TEXT("holes"));
	const int32 HolesBeforeClear = Holes->GetHoleCount();
	Holes->ClearAllDamage();
	Check(HolesBeforeClear > 0 && Holes->GetHoleCount() == 0 && CountHoleMaterials(*Mesh) == 0,
	      GetCurrentName() + TEXT("_packing_up_clears_holes"), FString::Printf(TEXT("holes before=%d"), HolesBeforeClear));
	FireShells(*Building, *Mesh, HitDamageShare);
	DealShellDamage(*Building, Building->GetHealthComponent()->GetMaxHealth() * KillDamageFactor, Mesh->Bounds.Origin,
	                FVector::RightVector);
	// The Blueprint removes the actor in its death event, so the component may already be on its way out.
	const UWallHoleDamageComponent* const HolesAfterDeath = M_Holes.Get(true);
	Check(HolesAfterDeath != nullptr && HolesAfterDeath->GetHasCollapsed(), GetCurrentName() + TEXT("_death_throws_pieces"));
	EnterStage(ENomadicHolesTestStage::WaitingAfterDeath);
}

void UNomadicHolesTestSubsystem::TickWaitingAfterDeath()
{
	if (GetStageElapsed() < NomadicHolesTestPrivate::AfterDeathSeconds)
	{
		return;
	}
	Check(not M_Building.IsValid(), GetCurrentName() + TEXT("_gone_after_death"));
	EnterStage(ENomadicHolesTestStage::SpawningNext);
}

int32 UNomadicHolesTestSubsystem::FireShells(ANomadicVehicle& Building, UStaticMeshComponent& Mesh,
                                             const float DamageShare) const
{
	using namespace NomadicHolesTestPrivate;
	const FBoxSphereBounds Bounds = Mesh.Bounds;
	int32 HitCount = 0;
	for (int32 Index = 0; Index < ShellDirectionCount; ++Index)
	{
		const FVector Direction = FRotator(0.f, 360.f * Index / ShellDirectionCount + 20.f, 0.f).Vector();
		FHitResult Hit;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(NomadicHolesTest), false);
		bool bHasHit = false;
		for (const float HeightShare : ShellHeightShares)
		{
			const FVector Target(Bounds.Origin.X, Bounds.Origin.Y,
			                     Bounds.Origin.Z - Bounds.BoxExtent.Z + 2.0 * Bounds.BoxExtent.Z * HeightShare);
			const FVector Muzzle = Target - Direction * (Bounds.SphereRadius + ShellStandOff);
			bHasHit = Mesh.LineTraceComponent(Hit, Muzzle, Target, Params);
			if (bHasHit)
			{
				break;
			}
		}
		if (not bHasHit)
		{
			continue;
		}
		++HitCount;
		DealShellDamage(Building, Building.GetHealthComponent()->GetMaxHealth() * DamageShare, Hit.Location, Direction);
	}
	return HitCount;
}

void UNomadicHolesTestSubsystem::DealShellDamage(ANomadicVehicle& Building, const float Damage, const FVector& Location,
                                                 const FVector& Direction)
{
	FHitResult Hit;
	Hit.Location = Location;
	Hit.ImpactPoint = Location;
	const FPointDamageEvent Event(Damage, Hit, Direction, nullptr);
	Building.TakeDamage(Damage, Event, nullptr, nullptr);
}

int32 UNomadicHolesTestSubsystem::CountHoleMaterials(const UStaticMeshComponent& Mesh)
{
	int32 Count = 0;
	for (int32 Slot = 0; Slot < Mesh.GetNumMaterials(); ++Slot)
	{
		const UMaterialInterface* const Material = Mesh.GetMaterial(Slot);
		Count += IsValid(Material) && Material->GetName().EndsWith(NomadicHolesTestPrivate::HoleMaterialSuffix) ? 1 : 0;
	}
	return Count;
}

UStaticMeshComponent* UNomadicHolesTestSubsystem::FindBuildingMesh(const ANomadicVehicle& Building)
{
	TInlineComponentArray<UStaticMeshComponent*> Meshes(&Building);
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		if (IsValid(Mesh) && Mesh->GetFName() == NomadicHolesTestPrivate::BuildingMeshName)
		{
			return Mesh;
		}
	}
	return nullptr;
}

bool UNomadicHolesTestSubsystem::StartGameAndGetIsReady() const
{
	ACPPController* const Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return false;
	}
	UPlayerStartGameControl* const StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return true;
}

FString UNomadicHolesTestSubsystem::GetCurrentName() const
{
	return M_ClassPaths.IsValidIndex(M_ClassIndex) ? FPaths::GetExtension(M_ClassPaths[M_ClassIndex]) : TEXT("none");
}

void UNomadicHolesTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSNomadicHoles, Display, TEXT("RTS_NOMADHOLES_TEST CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSNomadicHoles, Error, TEXT("RTS_NOMADHOLES_TEST CHECK FAIL %s %s"), *Description, *Details);
}

void UNomadicHolesTestSubsystem::EnterStage(const ENomadicHolesTestStage NewStage)
{
	M_Stage = NewStage;
	M_StageSeconds = GetNow();
}

float UNomadicHolesTestSubsystem::GetNow() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.f;
}

float UNomadicHolesTestSubsystem::GetStageElapsed() const
{
	return GetNow() - M_StageSeconds;
}

void UNomadicHolesTestSubsystem::Finish()
{
	EnterStage(ENomadicHolesTestStage::Finished);
	UE_LOG(LogRTSNomadicHoles, Display, TEXT("RTS_NOMADHOLES_TEST RESULT passed=%d failed=%d classes=%d"),
	       M_PassedCheckCount, M_FailedCheckCount, M_ClassPaths.Num());
	UKismetSystemLibrary::QuitGame(GetWorld(), GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, true);
}

#else

bool UNomadicHolesTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UNomadicHolesTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UNomadicHolesTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UNomadicHolesTestSubsystem, STATGROUP_Tickables);
}

#endif
