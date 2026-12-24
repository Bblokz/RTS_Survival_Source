// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#include "BxpTeamBandTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallChunkDamageComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "Particles/ParticleSystemComponent.h"
#include "ShaderCompiler.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSBxpTeamBand, Log, All);

namespace BxpTeamBandTestPrivate
{
	const TCHAR* const ListSwitch = TEXT("BxpTeamBandTest=");
	constexpr float StartDelaySeconds = 4.f;
	// Real seconds the construction gets to put every slot material back.
	constexpr float BuiltSeconds = 1.f;
	constexpr float AfterHitSeconds = 0.3f;
	constexpr float AfterRepairSeconds = 0.3f;
	// Drawing the pictures leaves far fewer frames per second for baking and restoring the holed mesh.
	constexpr float WaitFactorWithPictures = 5.f;
	constexpr float DamagedHealthShare = 0.5f;
	constexpr float TestHitCalibreMm = 105.f;
	constexpr float TestHitStandOff = 400.f;
	constexpr int32 TestHitDirectionCount = 4;
	constexpr uint8 PlayerIndex = 1;
	constexpr uint8 OtherPlayerIndex = 2;
	constexpr float ColorTolerance = 0.001f;
	constexpr int32 ColorFloatCount = 4;
	const FName BuildingMeshName(TEXT("BuildingMeshComponent"));
	const FName NomadicBuildingMeshName(TEXT("BuildingMeshComp"));
	// Pictures: what every building is shown in before it is hit. Alpha 0 is the menu's Camo choice.
	struct FPictureLook
	{
		const TCHAR* Name;
		FLinearColor TeamColor;
		bool bShowOriginals = false;
	};
	const FPictureLook PictureLooks[] = {
		{TEXT("camo"), FLinearColor(0.f, 0.f, 0.f, 0.f)},
		{TEXT("original"), FLinearColor(0.f, 0.f, 0.f, 0.f), true},
		{TEXT("camo_again"), FLinearColor(0.f, 0.f, 0.f, 0.f)},
		{TEXT("red"), FLinearColor(0.80f, 0.02f, 0.02f, 1.f)},
		{TEXT("blue"), FLinearColor(0.02f, 0.10f, 0.80f, 1.f)},
	};
	constexpr float PictureSeconds = 0.7f;
	// The screenshot is written a frame later; the look must stay until then.
	constexpr float PictureHoldSeconds = 0.15f;
	constexpr float CameraPitchDeg = 50.f;
	constexpr float DefaultCameraYawDeg = 35.f;
	constexpr float CameraDistancePerBoundsRadius = 1.75f;
	constexpr float MinCameraRadius = 300.f;
	// The faction menu's Red swatch.
	const FLinearColor TestTeamColor(0.80f, 0.02f, 0.02f, 1.f);

	FString GetSlotMaterialName(const UMeshComponent& Mesh, const int32 Slot)
	{
		const UMaterialInterface* Material = Mesh.GetMaterial(Slot);
		if (const UMaterialInstanceDynamic* const Dynamic = Cast<UMaterialInstanceDynamic>(Material))
		{
			Material = Dynamic->Parent;
		}
		return GetNameSafe(Material);
	}

	UMeshComponent* FindMesh(const AActor& Actor, const FName Name)
	{
		TInlineComponentArray<UMeshComponent*> Meshes(&Actor);
		for (UMeshComponent* const Mesh : Meshes)
		{
			if (IsValid(Mesh) && Mesh->GetFName() == Name)
			{
				return Mesh;
			}
		}
		return nullptr;
	}
}

bool UBxpTeamBandTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	FString ListPath;
	return FParse::Value(FCommandLine::Get(), BxpTeamBandTestPrivate::ListSwitch, ListPath);
}

TStatId UBxpTeamBandTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBxpTeamBandTestSubsystem, STATGROUP_Tickables);
}

void UBxpTeamBandTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Stage)
	{
	case EBxpTeamBandTestStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case EBxpTeamBandTestStage::SpawningNext:
		TickSpawningNext();
		return;
	case EBxpTeamBandTestStage::WaitingForBuilt:
		TickWaitingForBuilt();
		return;
	case EBxpTeamBandTestStage::PicturingBuilt:
		TickPicturingBuilt();
		return;
	case EBxpTeamBandTestStage::PicturingDamaged:
		TickPicturingDamaged();
		return;
	case EBxpTeamBandTestStage::WaitingAfterHit:
		TickWaitingAfterHit();
		return;
	case EBxpTeamBandTestStage::WaitingAfterRepair:
		TickWaitingAfterRepair();
		return;
	case EBxpTeamBandTestStage::Finished:
		return;
	}
}

void UBxpTeamBandTestSubsystem::TickWaitingForStart()
{
	using namespace BxpTeamBandTestPrivate;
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
	FParse::Value(FCommandLine::Get(), TEXT("BxpBandAnchorX="), AnchorX);
	FParse::Value(FCommandLine::Get(), TEXT("BxpBandAnchorY="), AnchorY);
	const bool bHasAnchor = GlobalAbilityHelpers::TryFindGroundLocation(this, FVector(AnchorX, AnchorY, 0.f), M_Anchor);
	Check(bHasAnchor, TEXT("anchor_found"));
	const bool bHasSubjects = LoadSubjects();
	Check(bHasSubjects, TEXT("list_loaded"), FString::FromInt(M_Subjects.Num()));
	if (not bHasAnchor || not bHasSubjects)
	{
		Finish();
		return;
	}
	// Set straight on the game instance, as the faction menu does after a swatch click; no profile is saved.
	if (URTSGameInstance* const GameInstance = Cast<URTSGameInstance>(GetWorld()->GetGameInstance()))
	{
		GameInstance->SetPlayerTeamColor(TestTeamColor);
	}
	if (FParse::Value(FCommandLine::Get(), TEXT("BxpBandPictures="), M_PictureFolder))
	{
		M_Camera = GetWorld()->SpawnActor<ACameraActor>();
		if (IsValid(M_Camera) && IsValid(M_Camera->GetCameraComponent()))
		{
			// No eye adaptation between two pictures of the same building.
			FPostProcessSettings& Settings = M_Camera->GetCameraComponent()->PostProcessSettings;
			Settings.bOverride_AutoExposureSpeedUp = true;
			Settings.AutoExposureSpeedUp = 100.f;
			Settings.bOverride_AutoExposureSpeedDown = true;
			Settings.AutoExposureSpeedDown = 100.f;
			M_Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		}
	}
	EnterStage(EBxpTeamBandTestStage::SpawningNext);
}

bool UBxpTeamBandTestSubsystem::LoadSubjects()
{
	FString ListPath;
	FParse::Value(FCommandLine::Get(), BxpTeamBandTestPrivate::ListSwitch, ListPath);
	TArray<FString> Lines;
	if (not FFileHelper::LoadFileToStringArray(Lines, *ListPath))
	{
		return false;
	}
	for (const FString& Line : Lines)
	{
		TArray<FString> Parts;
		Line.ParseIntoArray(Parts, TEXT("|"), false);
		if (Parts.Num() < 3 || Parts[0].IsEmpty())
		{
			continue;
		}
		FBxpTeamBandSubject Subject;
		Subject.ClassPath = Parts[0];
		TArray<FString> Entries;
		Parts[1].ParseIntoArray(Entries, TEXT(","));
		for (const FString& Entry : Entries)
		{
			FString Slot;
			FString Material;
			if (Entry.Split(TEXT("="), &Slot, &Material))
			{
				Subject.BuiltMaterials.Add(Slot, Material);
			}
		}
		Parts[2].ParseIntoArray(Entries, TEXT(","));
		for (const FString& Entry : Entries)
		{
			FString Slot;
			FString Material;
			if (Entry.Split(TEXT("="), &Slot, &Material))
			{
				Subject.DamagedMaterials.Add(FCString::Atoi(*Slot), Material);
			}
		}
		if (Parts.IsValidIndex(3))
		{
			Parts[3].ParseIntoArray(Entries, TEXT(","));
			for (const FString& Entry : Entries)
			{
				FString Slot;
				FString Material;
				if (Entry.Split(TEXT("="), &Slot, &Material))
				{
					Subject.OriginalMaterials.Add(Slot, Material);
				}
			}
		}
		M_Subjects.Add(Subject);
	}
	return not M_Subjects.IsEmpty();
}

void UBxpTeamBandTestSubsystem::TickSpawningNext()
{
	using namespace BxpTeamBandTestPrivate;
	++M_SubjectIndex;
	if (not M_Subjects.IsValidIndex(M_SubjectIndex))
	{
		Finish();
		return;
	}
	UClass* const BuildingClass = LoadClass<AActor>(nullptr, *M_Subjects[M_SubjectIndex].ClassPath);
	AActor* const Spawned = IsValid(BuildingClass) ? SpawnBuilding(BuildingClass) : nullptr;
	Check(IsValid(Spawned), GetCurrentName() + TEXT("_spawns"));
	if (not IsValid(Spawned))
	{
		return;
	}
	M_Building = Spawned;
	EnterStage(EBxpTeamBandTestStage::WaitingForBuilt);
}

AActor* UBxpTeamBandTestSubsystem::SpawnBuilding(UClass* const BuildingClass) const
{
	using namespace BxpTeamBandTestPrivate;
	AActor* const Spawned = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), BuildingClass, FTransform(M_Anchor), PlayerIndex, ESpawnActorCollisionHandlingMethod::AlwaysSpawn,
		[](AActor& Deferred)
		{
			const FBoolProperty* const StartsBuilt = FindFProperty<FBoolProperty>(
				ANomadicVehicle::StaticClass(), TEXT("bStartAsConvertedToBuilding"));
			if (Deferred.IsA<ANomadicVehicle>() && StartsBuilt != nullptr)
			{
				StartsBuilt->SetPropertyValue_InContainer(&Deferred, true);
			}
		});
	if (ABuildingExpansion* const Bxp = Cast<ABuildingExpansion>(Spawned))
	{
		Bxp->StartFieldDefenseConstruction(M_Anchor, FRotator::ZeroRotator);
		Bxp->FinishFieldDefenseConstruction();
	}
	return Spawned;
}

void UBxpTeamBandTestSubsystem::TickWaitingForBuilt()
{
	using namespace BxpTeamBandTestPrivate;
	if (GetStageElapsed() < BuiltSeconds)
	{
		return;
	}
	AActor* const Building = M_Building.Get();
	Check(IsValid(Building), GetCurrentName() + TEXT("_alive_after_construction"));
	if (not IsValid(Building))
	{
		EnterStage(EBxpTeamBandTestStage::SpawningNext);
		return;
	}
	if (ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(Building))
	{
		Check(Nomadic->ShippingTest_ForceFinishConversionToBuilding(), GetCurrentName() + TEXT("_is_building"));
	}
	CheckBuiltMaterials(*Building, M_Subjects[M_SubjectIndex], TEXT("built"));
	if (IsValid(M_Camera))
	{
		M_PictureLookIndex = 0;
		ClearSmokeOfPreviousBuilding(*Building);
		EnterStage(EBxpTeamBandTestStage::PicturingBuilt);
		return;
	}
	DamageAndWait();
}

void UBxpTeamBandTestSubsystem::DamageAndWait()
{
	if (AActor* const Building = M_Building.Get())
	{
		FireTestHits(*Building, M_Subjects[M_SubjectIndex]);
	}
	EnterStage(EBxpTeamBandTestStage::WaitingAfterHit);
}

void UBxpTeamBandTestSubsystem::TickPicturingBuilt()
{
	using namespace BxpTeamBandTestPrivate;
	if (M_PictureLookIndex < static_cast<int32>(UE_ARRAY_COUNT(PictureLooks)))
	{
		const FPictureLook& Look = PictureLooks[M_PictureLookIndex];
		const AActor* const Building = M_Building.Get();
		if (Look.bShowOriginals && IsValid(Building))
		{
			ShowOriginalMaterials(*Building, true);
		}
		if (TickPictureAndGetIsDone(Look.TeamColor, Look.Name))
		{
			if (Look.bShowOriginals && IsValid(Building))
			{
				ShowOriginalMaterials(*Building, false);
			}
			++M_PictureLookIndex;
			EnterStage(EBxpTeamBandTestStage::PicturingBuilt);
		}
		return;
	}
	if (URTSGameInstance* const GameInstance = Cast<URTSGameInstance>(GetWorld()->GetGameInstance()))
	{
		GameInstance->SetPlayerTeamColor(TestTeamColor);
		FRTS_TeamColor::RefreshPlayerTeamColorOnActor(M_Building.Get());
	}
	DamageAndWait();
}

float UBxpTeamBandTestSubsystem::GetWaitFactor() const
{
	return IsValid(M_Camera) ? BxpTeamBandTestPrivate::WaitFactorWithPictures : 1.f;
}

void UBxpTeamBandTestSubsystem::ClearSmokeOfPreviousBuilding(const AActor& Building) const
{
	for (TObjectIterator<UFXSystemComponent> It; It; ++It)
	{
		if (It->GetWorld() == GetWorld() && It->GetOwner() != &Building)
		{
			It->DestroyComponent();
		}
	}
}

void UBxpTeamBandTestSubsystem::ShowOriginalMaterials(const AActor& Building, const bool bShowOriginals)
{
	if (not bShowOriginals)
	{
		for (const TPair<FString, TObjectPtr<UMaterialInterface>>& Taken : M_BandMaterials)
		{
			FString Component;
			FString Slot;
			Taken.Key.Split(TEXT(":"), &Component, &Slot);
			if (UMeshComponent* const Mesh = BxpTeamBandTestPrivate::FindMesh(Building, FName(*Component)))
			{
				Mesh->SetMaterial(FCString::Atoi(*Slot), Taken.Value);
			}
		}
		M_BandMaterials.Empty();
		return;
	}
	for (const TPair<FString, FString>& Original : M_Subjects[M_SubjectIndex].OriginalMaterials)
	{
		FString Component;
		FString Slot;
		Original.Key.Split(TEXT(":"), &Component, &Slot);
		UMeshComponent* const Mesh = BxpTeamBandTestPrivate::FindMesh(Building, FName(*Component));
		UMaterialInterface* const Material = LoadObject<UMaterialInterface>(nullptr, *Original.Value);
		if (not IsValid(Mesh) || not IsValid(Material) || M_BandMaterials.Contains(Original.Key))
		{
			continue;
		}
		M_BandMaterials.Add(Original.Key, Mesh->GetMaterial(FCString::Atoi(*Slot)));
		Mesh->SetMaterial(FCString::Atoi(*Slot), Material);
	}
}

void UBxpTeamBandTestSubsystem::TickPicturingDamaged()
{
	if (not M_Subjects[M_SubjectIndex].DamagedMaterials.IsEmpty()
		&& not TickPictureAndGetIsDone(BxpTeamBandTestPrivate::TestTeamColor, TEXT("red_holes")))
	{
		return;
	}
	if (const AActor* const Building = M_Building.Get())
	{
		RepairFully(*Building);
	}
	EnterStage(EBxpTeamBandTestStage::WaitingAfterRepair);
}

bool UBxpTeamBandTestSubsystem::TickPictureAndGetIsDone(const FLinearColor& TeamColor, const FString& Look)
{
	using namespace BxpTeamBandTestPrivate;
	AActor* const Building = M_Building.Get();
	URTSGameInstance* const GameInstance = Cast<URTSGameInstance>(GetWorld()->GetGameInstance());
	if (not IsValid(Building) || not IsValid(GameInstance))
	{
		return true;
	}
	GameInstance->SetPlayerTeamColor(TeamColor);
	FRTS_TeamColor::RefreshPlayerTeamColorOnActor(Building);
	// The game's own camera takes the view back; the picture camera gets it again every frame.
	AimCamera(*Building);
	if (GetStageElapsed() >= PictureSeconds && not bM_IsPictureRequested)
	{
#if WITH_EDITOR
		// A material that still compiles is drawn as the grey default one.
		if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling())
		{
			GShaderCompilingManager->FinishAllCompilation();
			EnterStage(M_Stage);
			return false;
		}
#endif
		FScreenshotRequest::RequestScreenshot(
			M_PictureFolder / FString::Printf(TEXT("%s_%s.png"), *GetCurrentName(), *Look), false, false);
		bM_IsPictureRequested = true;
	}
	return GetStageElapsed() >= PictureSeconds + PictureHoldSeconds;
}

void UBxpTeamBandTestSubsystem::AimCamera(const AActor& Building) const
{
	using namespace BxpTeamBandTestPrivate;
	APlayerController* const Controller = GetWorld()->GetFirstPlayerController();
	const UMeshComponent* Mesh = FindMesh(Building, BuildingMeshName);
	if (not IsValid(Mesh))
	{
		Mesh = FindMesh(Building, NomadicBuildingMeshName);
	}
	if (not IsValid(Controller) || not IsValid(M_Camera) || not IsValid(Mesh))
	{
		return;
	}
	float CameraYawDeg = DefaultCameraYawDeg;
	FParse::Value(FCommandLine::Get(), TEXT("BxpBandPictureYaw="), CameraYawDeg);
	const FBoxSphereBounds Bounds = Mesh->Bounds;
	const float Distance = FMath::Max(static_cast<float>(Bounds.BoxExtent.Size()), MinCameraRadius)
		* CameraDistancePerBoundsRadius;
	const FVector Location = Bounds.Origin + FRotator(CameraPitchDeg, CameraYawDeg, 0.f).Vector() * Distance;
	M_Camera->SetActorLocationAndRotation(Location, UKismetMathLibrary::FindLookAtRotation(Location, Bounds.Origin));
	Controller->SetViewTarget(M_Camera);
}

void UBxpTeamBandTestSubsystem::TickWaitingAfterHit()
{
	if (GetStageElapsed() < BxpTeamBandTestPrivate::AfterHitSeconds * GetWaitFactor())
	{
		return;
	}
	if (AActor* const Building = M_Building.Get())
	{
		CheckDamagedMaterials(*Building, M_Subjects[M_SubjectIndex]);
		if (not IsValid(M_Camera))
		{
			RepairFully(*Building);
		}
	}
	EnterStage(IsValid(M_Camera) ? EBxpTeamBandTestStage::PicturingDamaged : EBxpTeamBandTestStage::WaitingAfterRepair);
}

void UBxpTeamBandTestSubsystem::RepairFully(const AActor& Building) const
{
	UHealthComponent* const Health = Building.FindComponentByClass<UHealthComponent>();
	if (not IsValid(Health))
	{
		return;
	}
	Health->SetCurrentHealth(Health->GetMaxHealth() * BxpTeamBandTestPrivate::DamagedHealthShare);
	Health->Heal(Health->GetMaxHealth());
}

void UBxpTeamBandTestSubsystem::TickWaitingAfterRepair()
{
	if (GetStageElapsed() < BxpTeamBandTestPrivate::AfterRepairSeconds * GetWaitFactor())
	{
		return;
	}
	if (AActor* const Building = M_Building.Get())
	{
		if (not M_Subjects[M_SubjectIndex].DamagedMaterials.IsEmpty())
		{
			CheckBuiltMaterials(*Building, M_Subjects[M_SubjectIndex], TEXT("repaired"));
		}
		CheckColorFollowsOwner(*Building);
		Building->Destroy();
	}
	M_Building.Reset();
	EnterStage(EBxpTeamBandTestStage::SpawningNext);
}

void UBxpTeamBandTestSubsystem::CheckBuiltMaterials(const AActor& Building, const FBxpTeamBandSubject& Subject,
                                                    const FString& Moment)
{
	using namespace BxpTeamBandTestPrivate;
	for (const TPair<FString, FString>& Expected : Subject.BuiltMaterials)
	{
		FString ComponentName;
		FString Slot;
		Expected.Key.Split(TEXT(":"), &ComponentName, &Slot);
		const UMeshComponent* const Mesh = FindMesh(Building, FName(*ComponentName));
		const FString Shown = IsValid(Mesh) ? GetSlotMaterialName(*Mesh, FCString::Atoi(*Slot)) : TEXT("no_component");
		Check(Shown == Expected.Value,
		      FString::Printf(TEXT("%s_%s_%s_%s"), *GetCurrentName(), *Moment, *ComponentName, *Slot),
		      FString::Printf(TEXT("shown=%s expected=%s"), *Shown, *Expected.Value));
	}
}

UStaticMeshComponent* UBxpTeamBandTestSubsystem::GetDamagedMesh(const AActor& Building) const
{
	return Cast<UStaticMeshComponent>(
		BxpTeamBandTestPrivate::FindMesh(Building, BxpTeamBandTestPrivate::BuildingMeshName));
}

void UBxpTeamBandTestSubsystem::FireTestHits(AActor& Building, const FBxpTeamBandSubject& Subject)
{
	using namespace BxpTeamBandTestPrivate;
	UStaticMeshComponent* const Mesh = GetDamagedMesh(Building);
	if (Subject.DamagedMaterials.IsEmpty() || not IsValid(Mesh))
	{
		return;
	}
	UWallHoleDamageComponent* const Holes = Building.FindComponentByClass<UWallHoleDamageComponent>();
	UWallChunkDamageComponent* const Chunks = Building.FindComponentByClass<UWallChunkDamageComponent>();
	const FBoxSphereBounds Bounds = Mesh->Bounds;
	for (int32 DirectionIndex = 0; DirectionIndex < TestHitDirectionCount; ++DirectionIndex)
	{
		const FVector Outward = FRotator(0.f, DirectionIndex * 360.f / TestHitDirectionCount, 0.f).Vector();
		const FVector Target = Bounds.Origin - FVector(0.f, 0.f, Bounds.BoxExtent.Z * 0.5f);
		const FVector ShotStart = Target + Outward * (Bounds.SphereRadius + TestHitStandOff);
		FHitResult Hit;
		if (not Mesh->LineTraceComponent(Hit, ShotStart, Target, FCollisionQueryParams(NAME_None, true)))
		{
			continue;
		}
		if (IsValid(Holes))
		{
			Holes->Debug_FireTestHit(Hit.Location, -Outward, TestHitCalibreMm);
		}
		if (IsValid(Chunks))
		{
			Chunks->Debug_FireTestHit(Hit.Location, -Outward, TestHitCalibreMm);
		}
	}
}

void UBxpTeamBandTestSubsystem::CheckDamagedMaterials(const AActor& Building, const FBxpTeamBandSubject& Subject)
{
	using namespace BxpTeamBandTestPrivate;
	const UStaticMeshComponent* const Mesh = GetDamagedMesh(Building);
	for (const TPair<int32, FString>& Expected : Subject.DamagedMaterials)
	{
		const FString Shown = IsValid(Mesh) ? GetSlotMaterialName(*Mesh, Expected.Key) : TEXT("no_component");
		Check(Shown == Expected.Value, FString::Printf(TEXT("%s_damaged_%d"), *GetCurrentName(), Expected.Key),
		      FString::Printf(TEXT("shown=%s expected=%s"), *Shown, *Expected.Value));
	}
}

void UBxpTeamBandTestSubsystem::CheckColorFollowsOwner(AActor& Building)
{
	using namespace BxpTeamBandTestPrivate;
	CheckColor(Building, TestTeamColor, TEXT("player_color"));
	if (not Building.IsA<ABuildingExpansion>())
	{
		// Vehicles never change owner here; their colour is written once.
		return;
	}
	URTSComponent* const RTSComponent = Building.FindComponentByClass<URTSComponent>();
	Check(IsValid(RTSComponent), GetCurrentName() + TEXT("_has_rts_component"));
	if (not IsValid(RTSComponent))
	{
		return;
	}
	RTSComponent->SetOwningPlayerRuntime(OtherPlayerIndex);
	CheckColor(Building, FLinearColor::Transparent, TEXT("other_owner_no_color"));
	RTSComponent->SetOwningPlayerRuntime(PlayerIndex);
	CheckColor(Building, TestTeamColor, TEXT("retaken_color"));
	// The Camo choice of the faction menu.
	URTSGameInstance* const GameInstance = Cast<URTSGameInstance>(GetWorld()->GetGameInstance());
	if (not IsValid(GameInstance))
	{
		return;
	}
	GameInstance->SetPlayerTeamColor(FLinearColor::Transparent);
	FRTS_TeamColor::RefreshPlayerTeamColorOnActor(&Building);
	CheckColor(Building, FLinearColor::Transparent, TEXT("camo_choice_no_color"));
	GameInstance->SetPlayerTeamColor(TestTeamColor);
}

void UBxpTeamBandTestSubsystem::CheckColor(const AActor& Building, const FLinearColor& Expected,
                                           const FString& Moment)
{
	using namespace BxpTeamBandTestPrivate;
	// A vehicle also carries meshes made after BeginPlay (deploy animation), which keep their own look.
	const bool bOnlyListed = not Building.IsA<ABuildingExpansion>();
	const TMap<FString, FString>& Listed = M_Subjects[M_SubjectIndex].BuiltMaterials;
	const auto GetIsListed = [&Listed](const UMeshComponent& Mesh)
	{
		for (const TPair<FString, FString>& Entry : Listed)
		{
			if (Entry.Key.StartsWith(Mesh.GetName() + TEXT(":")))
			{
				return true;
			}
		}
		return false;
	};
	int32 MeshCount = 0;
	int32 MatchingCount = 0;
	TInlineComponentArray<UMeshComponent*> Meshes(&Building);
	for (const UMeshComponent* const Mesh : Meshes)
	{
		if (not IsValid(Mesh) || (bOnlyListed && not GetIsListed(*Mesh)))
		{
			continue;
		}
		++MeshCount;
		const TArray<float>& Data = Mesh->GetCustomPrimitiveData().Data;
		const float Wanted[ColorFloatCount] = {Expected.R, Expected.G, Expected.B, Expected.A};
		bool bMatches = true;
		for (int32 FloatIndex = 0; FloatIndex < ColorFloatCount; ++FloatIndex)
		{
			const int32 DataIndex = FRTS_TeamColor::TeamColorPrimitiveDataIndex + FloatIndex;
			const float Value = Data.IsValidIndex(DataIndex) ? Data[DataIndex] : 0.f;
			bMatches &= FMath::IsNearlyEqual(Value, Wanted[FloatIndex], ColorTolerance);
		}
		MatchingCount += bMatches ? 1 : 0;
	}
	Check(MeshCount > 0 && MatchingCount == MeshCount, GetCurrentName() + TEXT("_") + Moment,
	      FString::Printf(TEXT("meshes=%d matching=%d"), MeshCount, MatchingCount));
}

FString UBxpTeamBandTestSubsystem::GetCurrentName() const
{
	if (not M_Subjects.IsValidIndex(M_SubjectIndex))
	{
		return TEXT("none");
	}
	FString Name;
	M_Subjects[M_SubjectIndex].ClassPath.Split(TEXT("."), nullptr, &Name, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
	Name.RemoveFromEnd(TEXT("_C"));
	return Name;
}

void UBxpTeamBandTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSBxpTeamBand, Display, TEXT("RTS_BXPBAND_TEST CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSBxpTeamBand, Error, TEXT("RTS_BXPBAND_TEST CHECK FAIL %s %s"), *Description, *Details);
}

void UBxpTeamBandTestSubsystem::EnterStage(const EBxpTeamBandTestStage NewStage)
{
	M_Stage = NewStage;
	bM_IsPictureRequested = false;
	M_StageSeconds = GetNow();
}

float UBxpTeamBandTestSubsystem::GetNow() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.f;
}

float UBxpTeamBandTestSubsystem::GetStageElapsed() const
{
	return GetNow() - M_StageSeconds;
}

bool UBxpTeamBandTestSubsystem::StartGameAndGetIsReady() const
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

void UBxpTeamBandTestSubsystem::Finish()
{
	EnterStage(EBxpTeamBandTestStage::Finished);
	UE_LOG(LogRTSBxpTeamBand, Display, TEXT("RTS_BXPBAND_TEST RESULT passed=%d failed=%d subjects=%d"),
	       M_PassedCheckCount, M_FailedCheckCount, M_Subjects.Num());
	UKismetSystemLibrary::QuitGame(GetWorld(), GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, true);
}

#else

bool UBxpTeamBandTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UBxpTeamBandTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UBxpTeamBandTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBxpTeamBandTestSubsystem, STATGROUP_Tickables);
}

#endif
