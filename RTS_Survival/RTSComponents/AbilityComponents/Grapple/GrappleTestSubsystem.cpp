#include "GrappleTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

TStatId UGrappleTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGrappleTestSubsystem, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS
#include "GrappleComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/SceneCapture2D.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Misc/Paths.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Enemy/Skirmish/Walls/SkirmishWallComponent.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "EngineUtils.h"
#include "Engine/DataTable.h"
#include "Sound/SoundWave.h"
#include "RTS_Survival/Player/PlayerAimAbilitiy/PlayerAimAbility.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerAimAbilitiy/GrenadeThrowPreview/GrenadeThrowPreview.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

namespace GrappleTest
{
	const TCHAR* const Squads[] = {
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/T2/SturmPioneer/Squad_Ger_SturmPioneers.Squad_Ger_SturmPioneers_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Burrowers/Squad_Ger_Burrowers.Squad_Ger_Burrowers_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_HazmatBazooka.Rus_Squad_HazmatBazooka_C")
	};
	constexpr double Timeout = 75.;
	constexpr float StartDelay = 4.f;
	constexpr float Settle = 1.5f;
	constexpr float Height = 640.f;
	constexpr float WalkDistance = 2050.f;
	constexpr float ReturnDistance = 680.f;
	constexpr float RowOffset = 390.f;
	constexpr float Tolerance = 100.f;
}

bool UGrappleTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("GrappleValidate"));
}

void UGrappleTestSubsystem::Check(const bool bSuccess, const TCHAR* Label)
{
	M_Failures += bSuccess ? 0 : 1;
	UE_LOG(LogTemp, Display, TEXT("GRAPPLE_TEST squad=%d %s %s"), M_Index, bSuccess ? TEXT("PASS") : TEXT("FAIL"), Label);
}

void UGrappleTestSubsystem::Next(const EStep Step)
{
	M_Step = Step;
	M_Deadline = FPlatformTime::Seconds() + GrappleTest::Timeout;
	M_StepTime = GetWorld()->GetTimeSeconds();
	UE_LOG(LogTemp, Display, TEXT("GRAPPLE_TEST squad=%d step=%d"), M_Index, static_cast<int32>(Step));
}

void UGrappleTestSubsystem::Tick(float DeltaTime)
{
	if (M_Step == EStep::Done)
	{
		return;
	}
	if (M_Started == 0.)
	{
		M_Started = FPlatformTime::Seconds();
		Next(EStep::Setup);
	}
	if (FPlatformTime::Seconds() > M_Deadline)
	{
		Check(false, TEXT("timeout"));
		Finish();
		return;
	}
	if (M_Step == EStep::Setup)
	{
		Setup();
		return;
	}
	FGrenadeTestHelpers::KeepGameRunning(*GetWorld(), M_Player.Get());
	if (M_Step == EStep::Spawn)
	{
		Spawn();
		return;
	}
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Squad) || not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		return;
	}
	UGrappleComponent* Grapple = Squad->FindComponentByClass<UGrappleComponent>();
	if (not IsValid(Grapple))
	{
		Check(false, TEXT("component present"));
		Finish();
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("GrappleDemo")))
	{
		CaptureDemo(*Squad, *Grapple);
	}
	Exercise(*Squad, *Grapple);
}

void UGrappleTestSubsystem::CaptureDemo(ASquadController& Squad, UGrappleComponent& Grapple)
{
	if (M_Step == EStep::Cancel)
	{
		return;
	}
	if (not M_DemoCamera.IsValid())
	{
		ASceneCapture2D* Camera = nullptr;
		UTextureRenderTarget2D* Target = nullptr;
		if (not FGrenadeTestHelpers::CreateCaptureCamera(*GetWorld(), 48.f, Camera, Target))
		{
			return;
		}
		M_DemoCamera = Camera;
		// Shipping locks the show flags, so opt out of fog darkening in the demo world.
		for (TActorIterator<AFowManager> It(GetWorld()); It; ++It)
		{
			TInlineComponentArray<UPostProcessComponent*> Effects(*It);
			for (UPostProcessComponent* Effect : Effects)
			{
				if (IsValid(Effect))
				{
					Effect->bEnabled = false;
				}
			}
		}
		UPointLightComponent* Fill = NewObject<UPointLightComponent>(Camera);
		Fill->SetupAttachment(Camera->GetRootComponent());
		Fill->SetMobility(EComponentMobility::Movable);
		Fill->SetRelativeLocation(FVector(940., 0., 300.));
		Fill->SetIntensity(70000.f);
		Fill->SetAttenuationRadius(3200.f);
		Fill->SetCastShadows(false);
		Fill->RegisterComponent();
		Target->ResizeTarget(1280, 720);
		Camera->GetCaptureComponent2D()->bCaptureEveryFrame = false;
		Camera->GetCaptureComponent2D()->ShowFlags.SetMotionBlur(false);
	}
	// Keep the test wall visible to the offscreen camera outside the player's viewport.
	for (TActorIterator<ABuildingExpansion> It(GetWorld()); It; ++It)
	{
		if (not It->ActorHasTag(SkirmishWalls::WallPieceTag))
		{
			continue;
		}
		It->SetActorHiddenInGame(false);
		UStaticMeshComponent* Deck = It->GetBuildingMeshComponent();
		if (IsValid(Deck))
		{
			Deck->SetVisibility(true);
			Deck->SetHiddenInGame(false);
			Deck->SetRenderInMainPass(true);
			Deck->SetHiddenInSceneCapture(false);
			Deck->SetCullDistance(0.f);
		}
	}
	if (M_Step == EStep::Ready && M_Index == 0)
	{
		TActorIterator<APlayerAimAbility> Aim(GetWorld());
		if (Aim)
		{
			if (M_DemoFrame == 0)
			{
				Aim->DetermineShowAimRadiusForAbility(EAbilityID::IdGrapple, 0, &Squad);
				Aim->SetActorLocation(M_Top);
			}
			Aim->UpdateGrenadeThrowPreview(M_Top, {&Squad});
		}
	}
	const FVector Center = Squad.GetSquadLocation();
	const double Gap = FMath::Max(0., M_Top.X - Center.X - 1050.);
	const double Yaw = M_Index == 1 ? 62. : -64.;
	const FRotator Rotation(-28., Yaw, 0.);
	const FVector LookAt = M_Top - FVector(530. + Gap * 0.75, 0., 118. + Gap * 0.32);
	const double Distance = (M_Index == 2 ? 2090. : 2250.) + Gap * 0.36;
	M_DemoCamera->SetActorLocationAndRotation(LookAt - Rotation.Vector() * Distance, Rotation);
	USceneCaptureComponent2D* Capture = M_DemoCamera->GetCaptureComponent2D();
	Capture->CaptureScene();
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("GrappleReel");
	const FString Name = FString::Printf(TEXT("s%d_%05d_%d_%d.png"), M_Index, M_DemoFrame++,
		static_cast<int32>(M_Step), Grapple.IsReeling() ? 1 : 0);
	FGrenadeTestHelpers::SaveCapture(*GetWorld(), *Capture->TextureTarget, Directory, Name);
}

void UGrappleTestSubsystem::Setup()
{
	using namespace GrappleTest;
	UWorld& World = *GetWorld();
	if (FPlatformTime::Seconds() - M_Started < StartDelay || not FGrenadeTestHelpers::TryStartGame(World, M_Player))
	{
		return;
	}
	if (not FGrenadeTestHelpers::FindTestSpot(World, TEXT("GrappleAt="), M_Ground) ||
		not FGrenadeTestHelpers::ProjectOntoNavMesh(World, M_Ground, FVector(2000.)))
	{
		return;
	}
	const UDataTable* Cards = LoadObject<UDataTable>(nullptr, TEXT("/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb"));
	Check(IsValid(Cards) && Cards->GetRowNames().Contains(FName(TEXT("IdGrapple"))), TEXT("action card cooked"));
	for (const TCHAR* Name : {TEXT("S_Grapple_Reel"), TEXT("S_Grapple_Land")})
	{
		const FString SoundPath = FString(TEXT("/Game/RTS_Survival/Blueprints/Squads/Grapple/")) + Name;
		USoundWave* Sound = LoadObject<USoundWave>(nullptr, *SoundPath);
		Check(IsValid(Sound) && Sound->GetDuration() > 0.f, Name);
	}
	const FTransform Site(M_Ground + FVector(WalkDistance - 70., 570., 0.));
	UClass* WallClass = LoadClass<ABuildingExpansion>(nullptr,
		SkirmishWallLayout::GetPieceClassPath(ESkirmishWallPiece::Straight));
	if (not IsValid(WallClass))
	{
		Check(false, TEXT("skirmish wall class cooked"));
		Finish();
		return;
	}
	ABuildingExpansion* Wall = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		World, WallClass, Site, FParse::Param(FCommandLine::Get(), TEXT("GrappleDemo")) ? 1 : 2, ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [](AActor& Actor)
		{
			Actor.Tags.AddUnique(SkirmishWalls::WallPieceTag);
			CastChecked<ABuildingExpansion>(&Actor)->PrepareForStandaloneConstruction();
		}));
	if (not IsValid(Wall))
	{
		Check(false, TEXT("spawn Soviet skirmish wall"));
		Finish();
		return;
	}
	Wall->StartFieldDefenseConstruction(Site.GetLocation(), Site.Rotator());
	Wall->SyncFieldDefenseConstructionProgress(1.f, 1.f, false);
	Wall->FinishFieldDefenseConstruction();
	Check(Wall->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built, TEXT("Soviet skirmish wall built"));
	UE_LOG(LogTemp, Display, TEXT("GRAPPLE_TEST ground=%s wall=%s"), *M_Ground.ToString(), *Wall->GetName());
	Next(EStep::Spawn);
}

void UGrappleTestSubsystem::Spawn()
{
	using namespace GrappleTest;
	if (M_Index >= UE_ARRAY_COUNT(Squads))
	{
		Finish();
		return;
	}
	bM_SawReel = false;
	M_Top = M_Ground + FVector(WalkDistance, (M_Index - 1) * RowOffset, Height);
	FHitResult Cursor;
	const FVector Above = FVector::UpVector * Height;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Cursor, M_Top + Above, M_Top - Above, ECC_Visibility);
	Check(bHit && Cursor.Location.Z > M_Ground.Z + Height * 0.5f, TEXT("cursor trace hits wall"));
	if (bHit)
	{
		M_Top = Cursor.Location;
		UE_LOG(LogTemp, Display, TEXT("GRAPPLE_TEST hit=%s actor=%s"), *M_Top.ToString(), *GetNameSafe(Cursor.GetActor()));
	}
	const FVector Start(M_Ground.X, M_Top.Y, M_Ground.Z);
	M_Squad = Cast<ASquadController>(FGrenadeTestHelpers::SpawnUnitForPlayer(*GetWorld(), Squads[M_Index], FTransform(Start), 1));
	Check(M_Squad.IsValid(), TEXT("squad spawned"));
	Next(EStep::Ready);
}

void UGrappleTestSubsystem::CheckReel(ASquadController& Squad)
{
	bM_SawReel = true;
	const TArray<ASquadUnit*> Soldiers = Squad.GetSquadUnitsChecked();
	bool bReady = not Soldiers.IsEmpty();
	for (ASquadUnit* Soldier : Soldiers)
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Soldier);
		int32 Parts = 0;
		const FString Expected = M_Index == 2 ? TEXT("SM_Grapple_Rus") : TEXT("SM_Grapple_Ger");
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			const FString Name = GetNameSafe(Mesh->GetStaticMesh());
			Parts += Name == Expected || Name == TEXT("SM_Grapple_Line") || Name == TEXT("SM_Grapple_Hook");
		}
		bReady &= Parts == 3 && IsValid(Soldier->GetInfantryWeapon()) && Soldier->GetInfantryWeapon()->IsHidden();
	}
	Check(bReady, TEXT("all held items hidden, faction prop, hook and cable equipped"));
}

void UGrappleTestSubsystem::CheckRestored(ASquadController& Squad)
{
	const TArray<ASquadUnit*> Soldiers = Squad.GetSquadUnitsChecked();
	bool bRestored = not Soldiers.IsEmpty();
	for (ASquadUnit* Soldier : Soldiers)
	{
		bRestored &= IsValid(Soldier->GetInfantryWeapon()) && not Soldier->GetInfantryWeapon()->IsHidden();
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Soldier);
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			bRestored &= not GetNameSafe(Mesh->GetStaticMesh()).StartsWith(TEXT("SM_Grapple_"));
		}
	}
	Check(bRestored, TEXT("held items restored and traversal props removed"));
}

void UGrappleTestSubsystem::TestPreview(ASquadController& Squad)
{
	TActorIterator<APlayerAimAbility> Aim(GetWorld());
	if (not Aim)
	{
		Check(false, TEXT("aim actor available"));
		return;
	}
	Aim->DetermineShowAimRadiusForAbility(EAbilityID::IdGrapple, 0, &Squad);
	Aim->UpdateGrenadeThrowPreview(M_Top, {&Squad});
	const FGrenadeThrowPreview& Preview = Aim->GetGrenadeThrowPreview();
	Check(Preview.GetIsVisible() && Preview.GetShownDashCount() > 0 &&
		Preview.GetShownThrowerCount() == Squad.GetSquadUnitsChecked().Num(), TEXT("dashes and positions drawn"));
	const TArray<ASquadUnit*> Soldiers = Squad.GetSquadUnitsChecked();
	for (ASquadUnit* Soldier : Soldiers)
	{
		Check(IsValid(Soldier->GetInfantryWeapon()) && Soldier->GetInfantryWeapon()->IsHidden(), TEXT("swap on activation"));
	}
	Aim->HideRadius();
	Check(not Preview.GetIsVisible(), TEXT("cancel aim clears preview"));
	CheckRestored(Squad);
}

void UGrappleTestSubsystem::Exercise(ASquadController& Squad, UGrappleComponent& Grapple)
{
	using namespace GrappleTest;
	const float Age = GetWorld()->GetTimeSeconds() - M_StepTime;
	if (M_Step == EStep::Ready && Age > Settle)
	{
		FGrenadeThrowPreviewSquad Preview;
		Check(Grapple.Preview(Squad, M_Top, Preview) && Preview.PathPoints.Num() >= 2 &&
			Preview.ThrowerLocations.Num() == Squad.GetSquadUnitsChecked().Num(), TEXT("out of range walk preview"));
		if (Preview.PathPoints.Num() >= 2)
		{
			const FVector Elevation = FVector::UpVector * (Squad.GetSquadLocation().Z - Preview.PathPoints[0].Z);
			Check(FMath::Abs(FVector::Dist(Preview.PathPoints.Last() + Elevation, M_Top) - UGrappleComponent::Range) < 1.,
				TEXT("walk preview stops at cast range"));
		}
		TestPreview(Squad);
		Check(Squad.GrappleToLocation(M_Top, true) == ECommandQueueError::NoError, TEXT("ability accepted"));
		Next(EStep::Approach);
		return;
	}
	if (Grapple.IsReeling() && not bM_SawReel)
	{
		CheckReel(Squad);
	}
	if (M_Step == EStep::Approach && Squad.GetActiveCommandID() != EAbilityID::IdGrapple)
	{
		CheckRestored(Squad);
		M_Landed = Squad.GetSquadLocation();
		UE_LOG(LogTemp, Display, TEXT("GRAPPLE_TEST landed=%s target=%s"), *M_Landed.ToString(), *M_Top.ToString());
		Check(Grapple.IsPerched() && bM_SawReel, TEXT("walk, reel and perch"));
		Check(FVector::Dist2D(M_Landed, M_Top) < Tolerance && M_Landed.Z >= M_Top.Z - Tolerance,
			TEXT("squad reached wall cursor"));
		Squad.GrappleToLocation(M_Ground, true);
		Check(Grapple.IsPerched() && not Grapple.IsReeling() && Squad.GetActiveCommandID() != EAbilityID::IdGrapple,
			TEXT("distant rappel refused while perched"));
		Squad.MoveToLocation(M_Ground, true, FRotator::ZeroRotator);
		Next(EStep::Perched);
		return;
	}
	if (M_Step == EStep::Perched && Age > Settle)
	{
		Check(Grapple.IsPerched() && FVector::Dist(M_Landed, Squad.GetSquadLocation()) < Tolerance, TEXT("ordinary move cannot descend"));
		FVector Destination(M_Top.X - ReturnDistance, M_Top.Y, M_Ground.Z);
		Check(FGrenadeTestHelpers::DropToGround(*GetWorld(), Destination), TEXT("ground exists"));
		FGrenadeThrowPreviewSquad Preview;
		Check(not Grapple.Preview(Squad, Destination, Preview), TEXT("in range requires no approach"));
		Check(Squad.GrappleToLocation(Destination, true) == ECommandQueueError::NoError, TEXT("rappel accepted"));
		Next(EStep::Descend);
		return;
	}
	if (M_Step == EStep::Descend && Age > Settle)
	{
		CheckRestored(Squad);
		Check(not Grapple.IsPerched() && Squad.GetSquadLocation().Z < M_Landed.Z - Height * 0.5f, TEXT("returned to ground"));
		Squad.GrappleToLocation(M_Top, true);
		Next(EStep::Cancel);
		return;
	}
	if (M_Step != EStep::Cancel || Age < 0.12f)
	{
		return;
	}
	Check(Grapple.IsReeling(), TEXT("second ascent in progress"));
	Squad.StopCommand();
	CheckRestored(Squad);
	const TArray<ASquadUnit*> Soldiers = Squad.GetSquadUnitsChecked();
	for (ASquadUnit* Soldier : Soldiers)
	{
		Check(IsValid(Soldier->GetInfantryWeapon()) && not Soldier->GetInfantryWeapon()->IsHidden() &&
			Soldier->GetCharacterMovement()->MovementMode != MOVE_None, TEXT("cancel restored equipment and movement"));
	}
	++M_Index;
	Next(EStep::Spawn);
}

void UGrappleTestSubsystem::Finish()
{
	Next(EStep::Done);
	UE_LOG(LogTemp, Display, TEXT("GRAPPLE_TEST finished failures=%d squads=%d"), M_Failures, M_Index);
	FPlatformMisc::RequestExitWithStatus(false, M_Failures == 0 ? 0 : 1);
}
#else
bool UGrappleTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UGrappleTestSubsystem::Tick(float DeltaTime) {}
#endif
