// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrenchPositionPoseGallerySubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/Tests/TrenchPositionTestHelpers.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/SquadMovePreview/SquadMovePreviewComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSTrenchPoseGallery, Log, All);

#if RTS_WITH_MAP_TESTS
namespace TrenchPoseGalleryPrivate
{
	const TCHAR* const GallerySwitch = TEXT("TrenchPositionPoseGallery=");
	// A squad of this class is made for the player and its soldier pictured: the men of a faction differ in build.
	const TCHAR* const SquadSwitch = TEXT("TrenchPoseGallerySquad=");
	const TCHAR* const OnlySwitch = TEXT("TrenchPoseGalleryOnly=");
	constexpr float SquadTimeoutSeconds = 30.0f;
	// The last one is pictured under enemy fire as well.
	const EBuildingExpansionType GalleryTypes[] = {
		EBuildingExpansionType::BTX_GerTrenchPanzerschreck, EBuildingExpansionType::BTX_GerTrenchMortar,
		EBuildingExpansionType::BTX_GerTrenchObservation, EBuildingExpansionType::BTX_RusTrenchDShK,
		EBuildingExpansionType::BTX_GerTrenchMG42
	};
	constexpr int32 GalleryTypeCount = UE_ARRAY_COUNT(GalleryTypes);
	constexpr float RunTimeoutSeconds = 840.0f;
	constexpr float DigTimeoutSeconds = 30.0f;
	constexpr float CoverSettleSeconds = 2.0f;
	constexpr float OperatorTimeoutSeconds = 60.0f;
	// The soldier has stepped to his place and blended into his loop this long after he took the position.
	constexpr float PoseSettleSeconds = 3.0f;
	constexpr float CameraSettleSeconds = 0.7f;
	constexpr float MomentTimeoutSeconds = 45.0f;
	// A shot is pictured this long after it starts: the recoil is on its way.
	constexpr float ShotDelaySeconds = 0.12f;
	constexpr float UnderFireDelaySeconds = 1.5f;
	constexpr int32 FramesAfterPicture = 4;
	constexpr int32 FramesBeforeExit = 5;
	constexpr int32 TrenchStraights = 3;
	constexpr int32 GunStraightNumber = 2;
	constexpr float TrenchYaw = 90.0f;
	const FVector TrenchOffsetsFromSquad[] = {
		FVector(600.0f, -300.0f, 0.0f), FVector(-600.0f, -300.0f, 0.0f), FVector(600.0f, -1500.0f, 0.0f),
		FVector(-600.0f, -1500.0f, 0.0f), FVector(1500.0f, -300.0f, 0.0f), FVector(-1500.0f, -300.0f, 0.0f)
	};
	// Further than a gun calls for its crew.
	constexpr float ClearedOfPlayerSoldiersCm = 3000.0f;
	constexpr float ToughHealth = 1000000.0f;
	constexpr float FatalDamage = 1000000000.0f;
	// The camera looks from this far and this high at the point between the soldier and his gun.
	constexpr float CameraDistanceCm = 330.0f;
	constexpr float CameraHeightCm = 110.0f;
	constexpr float CameraFieldOfView = 50.0f;
	constexpr float FocusAboveSoldierCm = 45.0f;
	// Round from the way the position faces.
	constexpr float SideViewYaw = 95.0f;
	constexpr float FrontViewYaw = 40.0f;
	constexpr float RearViewYaw = -150.0f;
	// Behind his other shoulder: out of the muzzle flash that blinds a camera in front of a firing gun.
	constexpr float RearQuarterViewYaw = 140.0f;
	// The ground the gun is ordered onto lies at these fractions of its range, where asked or a little aside of it.
	const float GroundRangeFractions[] = {0.5f, 0.7f, 0.9f, 0.3f};
	const float GroundAnglesAside[] = {0.0f, 20.0f, -20.0f};
	constexpr float QuarterTurnDegrees = 90.0f;
	constexpr float HalfTurnDegrees = 180.0f;
	// The gun is on its ground and the soldier at his place within these, a moment before the picture.
	constexpr float TurnedGunToleranceDegrees = 6.0f;
	constexpr float TurnedSoldierToleranceCm = 6.0f;
	constexpr float TurnedDelaySeconds = 0.4f;
	// A loop picture waits this long for the soldier's loop to start, then is taken as he stands.
	constexpr float LoopWaitSeconds = 6.0f;
	// The player's camera at a height he plays at.
	constexpr float GameCameraZoomLevel = 700.0f;
	const FName HandBones[] = {TEXT("hand_r"), TEXT("hand_l")};
	// Where a butt plate belongs.
	const FName RightShoulderBone = TEXT("upperarm_r");
	// Named parts of a gun's rig, logged where they are in the position's frame.
	const FName GunFrameSockets[] = {TEXT("Traverse"), TEXT("PitOrigin"), TEXT("Gun"), TEXT("Muzzle")};
	// The map's own enemies this close would be shot at, and shoot, while the soldier is pictured in his loop.
	constexpr float ClearedOfEnemiesCm = 9000.0f;
	// One hit of this much of his health stresses a soldier in cover.
	constexpr float StressingHealthFraction = 0.6f;

	FVector GetAxis(const float Yaw)
	{
		return FRotator(0.0f, Yaw, 0.0f).Vector();
	}
}
#endif

bool UTrenchPositionPoseGallerySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	FString PictureDirectory;
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld() &&
		FParse::Value(FCommandLine::Get(), TrenchPoseGalleryPrivate::GallerySwitch, PictureDirectory);
#else
	return false;
#endif
}

TStatId UTrenchPositionPoseGallerySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTrenchPositionPoseGallerySubsystem, STATGROUP_Tickables);
}

void UTrenchPositionPoseGallerySubsystem::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = GetWorld();
	if (bM_IsFinished)
	{
		if (M_ExitFramesLeft > 0 && --M_ExitFramesLeft == 0)
		{
			FPlatformMisc::RequestExit(false, TEXT("TrenchPositionPoseGallery"));
		}
		return;
	}
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (M_RunStartSeconds < 0.0f)
	{
		M_RunStartSeconds = World->GetRealTimeSeconds();
		M_StepStartSeconds = World->GetTimeSeconds();
		FParse::Value(FCommandLine::Get(), TrenchPoseGalleryPrivate::GallerySwitch, M_PictureDirectory);
		FParse::Value(FCommandLine::Get(), TrenchPoseGalleryPrivate::OnlySwitch, M_OnlyTypeName);
		UE_LOG(LogRTSTrenchPoseGallery, Display, TEXT("RTS_TRENCH_POSE_GALLERY started map=%s pictures=%s"),
		       *World->GetName(), *M_PictureDirectory);
	}
	// By the clock on the wall: a map that stays paused must not hold the run for ever.
	if (World->GetRealTimeSeconds() - M_RunStartSeconds > TrenchPoseGalleryPrivate::RunTimeoutSeconds)
	{
		UE_LOG(LogRTSTrenchPoseGallery, Display, TEXT("RTS_TRENCH_POSE_GALLERY timeout step=%s"),
		       *UEnum::GetValueAsString(M_Step));
		Finish();
		return;
	}
	KeepSoldiersAlive();
	switch (M_Step)
	{
	case ETrenchPoseGalleryStep::WaitingForCoverScan: TickWaitingForCoverScan(); return;
	case ETrenchPoseGalleryStep::Digging: TickDigging(); return;
	case ETrenchPoseGalleryStep::WaitingForSquad: TickWaitingForSquad(); return;
	case ETrenchPoseGalleryStep::SettlingCover: TickSettlingCover(); return;
	case ETrenchPoseGalleryStep::WaitingForOperator: TickWaitingForOperator(); return;
	case ETrenchPoseGalleryStep::TakingPictures: TickTakingPictures(); return;
	default: Finish(); return;
	}
#endif
}

#if RTS_WITH_MAP_TESTS
void UTrenchPositionPoseGallerySubsystem::EnterStep(const ETrenchPoseGalleryStep NewStep)
{
	M_Step = NewStep;
	M_StepStartSeconds = GetWorld()->GetTimeSeconds();
}

float UTrenchPositionPoseGallerySubsystem::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStartSeconds;
}

void UTrenchPositionPoseGallerySubsystem::Finish()
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	M_ExitFramesLeft = TrenchPoseGalleryPrivate::FramesBeforeExit;
	UE_LOG(LogRTSTrenchPoseGallery, Display, TEXT("RTS_TRENCH_POSE_GALLERY RESULT DONE pictures=%d missed=%d"),
	       M_PicturesTaken, M_PicturesMissed);
}

void UTrenchPositionPoseGallerySubsystem::TickWaitingForCoverScan()
{
	TrenchPositionTestHelpers::StartGameIfWaiting(*GetWorld());
	const URTSCoverFinderWorldSubsystem* CoverFinder = GetWorld()->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	if (not IsValid(CoverFinder) || not CoverFinder->GetHasCompletedFullScan())
	{
		return;
	}
	if (not SpawnTrenchBesideSquad())
	{
		UE_LOG(LogRTSTrenchPoseGallery, Display, TEXT("RTS_TRENCH_POSE_GALLERY no squad with ground for a trench"));
		Finish();
		return;
	}
	// The soldier goes into the trench on the gallery's order, not on his own before the position stands.
	M_Squad->SetAutomaticCoverBlocked(true);
	EnterStep(ETrenchPoseGalleryStep::Digging);
}

bool UTrenchPositionPoseGallerySubsystem::SpawnTrenchBesideSquad()
{
	using namespace TrenchPoseGalleryPrivate;
	using namespace TrenchPositionTestHelpers;
	UWorld& World = *GetWorld();
	for (TActorIterator<ASquadController> SquadIterator(&World); SquadIterator; ++SquadIterator)
	{
		const URTSComponent* RTSComponent = IsValid(*SquadIterator) ? SquadIterator->GetRTSComponent() : nullptr;
		if (not IsValid(RTSComponent) || RTSComponent->GetOwningPlayer() != RTSPlayers::HumanPlayer ||
			not USquadMovePreviewComponent::GetCanPlanForSquads({*SquadIterator}))
		{
			continue;
		}
		for (const FVector& Offset : TrenchOffsetsFromSquad)
		{
			if (not GetIsGroundFreeForTrench(World, SquadIterator->GetActorLocation() + Offset, TrenchYaw,
			                                 TrenchStraights * StraightLengthCm, M_TrenchStart))
			{
				continue;
			}
			M_Squad = *SquadIterator;
			M_Trench = SpawnStraightTrench(World, M_TrenchStart, TrenchYaw, TrenchStraights, RTSPlayers::HumanPlayer,
			                               FastDigSecondsPerMetre);
			return M_Trench.IsValid();
		}
	}
	return false;
}

void UTrenchPositionPoseGallerySubsystem::TickDigging()
{
	using namespace TrenchPoseGalleryPrivate;
	if (not TrenchPositionTestHelpers::GetIsFullyDug(M_Trench.Get()))
	{
		if (GetStepSeconds() > DigTimeoutSeconds)
		{
			UE_LOG(LogRTSTrenchPoseGallery, Display, TEXT("RTS_TRENCH_POSE_GALLERY trench not dug in time"));
			Finish();
		}
		return;
	}
	SkipTypesNotAsked();
	if (M_TypeIndex >= GalleryTypeCount || not SetPosition(GalleryTypes[M_TypeIndex]))
	{
		Finish();
		return;
	}
	SpawnAskedSquad();
	LogGunFrame();
	EnterStep(ETrenchPoseGalleryStep::WaitingForSquad);
}

void UTrenchPositionPoseGallerySubsystem::SkipTypesNotAsked()
{
	using namespace TrenchPoseGalleryPrivate;
	while (M_TypeIndex < GalleryTypeCount && not M_OnlyTypeName.IsEmpty() &&
		not Global_GetBxpTypeEnumAsString(GalleryTypes[M_TypeIndex]).Contains(M_OnlyTypeName))
	{
		++M_TypeIndex;
	}
}

void UTrenchPositionPoseGallerySubsystem::SpawnAskedSquad()
{
	FString SquadClassPath;
	if (not FParse::Value(FCommandLine::Get(), TrenchPoseGalleryPrivate::SquadSwitch, SquadClassPath))
	{
		return;
	}
	UClass* SquadClass = LoadClass<ASquadController>(nullptr, *SquadClassPath);
	const ASquadController* MapSquad = M_Squad.Get();
	// Where the map's squad stands: its soldiers are cleared away once the new ones have come.
	ASquadController* Squad = IsValid(SquadClass) && IsValid(MapSquad)
		? Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), SquadClass, FTransform(MapSquad->GetActorLocation()),
			static_cast<uint8>(RTSPlayers::HumanPlayer)))
		: nullptr;
	UE_LOG(LogRTSTrenchPoseGallery, Display, TEXT("RTS_TRENCH_POSE_GALLERY squad asked class=%s made=%d"),
	       *SquadClassPath, IsValid(Squad) ? 1 : 0);
	if (not IsValid(Squad))
	{
		return;
	}
	Squad->SetAutomaticCoverBlocked(true);
	M_Squad = Squad;
}

void UTrenchPositionPoseGallerySubsystem::TickWaitingForSquad()
{
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Squad) || not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		if (GetStepSeconds() > TrenchPoseGalleryPrivate::SquadTimeoutSeconds)
		{
			UE_LOG(LogRTSTrenchPoseGallery, Display, TEXT("RTS_TRENCH_POSE_GALLERY squad not ready in time"));
			Finish();
		}
		return;
	}
	// A squad made for the player can bring its soldiers up as the player of their Blueprint.
	for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		if (IsValid(Soldier) && Soldier->GetOwningPlayer() != RTSPlayers::HumanPlayer)
		{
			FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner(Soldier, static_cast<uint8>(RTSPlayers::HumanPlayer));
		}
	}
	LeaveOneSoldier();
	EnterStep(ETrenchPoseGalleryStep::SettlingCover);
}

bool UTrenchPositionPoseGallerySubsystem::SetPosition(const EBuildingExpansionType Type)
{
	using namespace TrenchPoseGalleryPrivate;
	using namespace TrenchPositionTestHelpers;
	ARTSFieldTrench* Trench = M_Trench.Get();
	if (not IsValid(Trench))
	{
		return false;
	}
	// The next position goes onto the piece of the last one, so the soldier on its spot takes it over.
	for (int32 PieceIndex = 0; M_Position.IsValid() && PieceIndex < Trench->GetPieceCount(); ++PieceIndex)
	{
		if (Trench->GetModificationOfPiece(PieceIndex) == M_Position.Get())
		{
			const FVector Socket = M_Position->GetSlot().OperatorSocketLocation;
			Trench->RemoveModification(PieceIndex);
			M_Position = Trench->AddModification(PieceIndex, Type, Socket);
			return M_Position.IsValid();
		}
	}
	const FVector GunSpot = GetStraightCentre(M_TrenchStart, TrenchYaw, GunStraightNumber);
	int32 PieceIndex = INDEX_NONE;
	FTrenchModificationSlot Slot;
	if (Trench->FindNearestModificationSlot(GunSpot, StraightLengthCm, PieceIndex, Slot) < 0.0f)
	{
		UE_LOG(LogRTSTrenchPoseGallery, Display, TEXT("RTS_TRENCH_POSE_GALLERY no slot on the trench"));
		return false;
	}
	M_Position = Trench->AddModification(PieceIndex, Type, GunSpot);
	return M_Position.IsValid();
}

void UTrenchPositionPoseGallerySubsystem::LeaveOneSoldier()
{
	using namespace TrenchPoseGalleryPrivate;
	ASquadController* Squad = M_Squad.Get();
	const TArray<ASquadUnit*> SquadSoldiers = IsValid(Squad) ? Squad->GetSquadUnitsChecked() : TArray<ASquadUnit*>();
	if (SquadSoldiers.IsEmpty())
	{
		return;
	}
	const ASquadUnit* Kept = SquadSoldiers[0];
	const FVector GunSpot = TrenchPositionTestHelpers::GetStraightCentre(M_TrenchStart, TrenchYaw, GunStraightNumber);
	// Collected first: a death changes the world's actors and the squad's own list.
	TArray<ASquadUnit*> Soldiers;
	for (TActorIterator<ASquadUnit> SoldierIterator(GetWorld()); SoldierIterator; ++SoldierIterator)
	{
		if (not IsValid(*SoldierIterator) || *SoldierIterator == Kept)
		{
			continue;
		}
		const bool bIsPlayerSoldier = SoldierIterator->GetOwningPlayer() == RTSPlayers::HumanPlayer;
		const float ClearedDistance = bIsPlayerSoldier ? ClearedOfPlayerSoldiersCm : ClearedOfEnemiesCm;
		if (FVector::Dist2D(SoldierIterator->GetActorLocation(), GunSpot) < ClearedDistance)
		{
			Soldiers.Add(*SoldierIterator);
		}
	}
	const FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	for (ASquadUnit* Soldier : Soldiers)
	{
		Soldier->TakeDamage(FatalDamage, DamageEvent, nullptr, nullptr);
	}
}

void UTrenchPositionPoseGallerySubsystem::KeepSoldiersAlive() const
{
	// Every tick: the soldiers of a fresh squad arrive over some frames.
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Squad))
	{
		return;
	}
	for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		UHealthComponent* Health = IsValid(Soldier) ? Soldier->GetHealthComponent() : nullptr;
		if (IsValid(Health) && Health->GetMaxHealth() < TrenchPoseGalleryPrivate::ToughHealth)
		{
			Health->SetMaxHealth(TrenchPoseGalleryPrivate::ToughHealth);
		}
	}
}

void UTrenchPositionPoseGallerySubsystem::LogGunFrame() const
{
	const ARTSTrenchModification* Position = M_Position.Get();
	const ACPPTurretsMaster* Gun = IsValid(Position) ? Position->GetGun() : nullptr;
	if (not IsValid(Gun))
	{
		return;
	}
	// In the frame of the position: X along the way it faces, Z up from the spot the soldier stands on.
	const FTrenchModificationSlot& Slot = Position->GetSlot();
	const FTransform PositionFrame(FRotator(0.0f, Slot.FacingYaw, 0.0f),
	                               FVector(Slot.PivotLocation.X, Slot.PivotLocation.Y, Slot.OperatorSocketLocation.Z));
	TArray<USceneComponent*> GunParts;
	Gun->GetComponents<USceneComponent>(GunParts);
	for (const USceneComponent* GunPart : GunParts)
	{
		const FVector InFrame = PositionFrame.InverseTransformPosition(GunPart->GetComponentLocation());
		FString NamedParts;
		for (const FName SocketName : TrenchPoseGalleryPrivate::GunFrameSockets)
		{
			if (not GunPart->DoesSocketExist(SocketName))
			{
				continue;
			}
			const FVector SocketInFrame = PositionFrame.InverseTransformPosition(GunPart->GetSocketLocation(SocketName));
			NamedParts += FString::Printf(TEXT(" %s=(%.0f,%.0f,%.0f)"), *SocketName.ToString(), SocketInFrame.X,
			                              SocketInFrame.Y, SocketInFrame.Z);
		}
		UE_LOG(LogRTSTrenchPoseGallery, Display,
		       TEXT("RTS_TRENCH_POSE_GALLERY gun_part %s class=%s at=(%.0f,%.0f,%.0f) yaw=%.0f hidden=%d named:%s"),
		       *GunPart->GetName(), *GunPart->GetClass()->GetName(), InFrame.X, InFrame.Y, InFrame.Z,
		       FMath::FindDeltaAngleDegrees(Slot.FacingYaw, GunPart->GetComponentRotation().Yaw),
		       GunPart->bHiddenInGame ? 1 : 0, *NamedParts);
	}
}

void UTrenchPositionPoseGallerySubsystem::TickSettlingCover()
{
	if (GetStepSeconds() < TrenchPoseGalleryPrivate::CoverSettleSeconds)
	{
		return;
	}
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	USquadMovePreviewComponent* Preview = IsValid(Controller)
		? Controller->FindComponentByClass<USquadMovePreviewComponent>()
		: nullptr;
	uint32 IssuedCount = 0;
	if (M_Squad.IsValid())
	{
		M_Squad->SetAutomaticCoverBlocked(false);
	}
	const bool bOrdered = IsValid(Preview) && M_Squad.IsValid() && M_Position.IsValid() &&
		Preview->TryIssuePlannedMove({M_Squad.Get()}, M_Position->GetSlot().OperatorSocketLocation, false,
		                             FRotator::ZeroRotator, false, IssuedCount);
	UE_LOG(LogRTSTrenchPoseGallery, Display, TEXT("RTS_TRENCH_POSE_GALLERY squad ordered to the position ordered=%d"),
	       bOrdered ? 1 : 0);
	if (not bOrdered)
	{
		Finish();
		return;
	}
	EnterStep(ETrenchPoseGalleryStep::WaitingForOperator);
}

void UTrenchPositionPoseGallerySubsystem::TickWaitingForOperator()
{
	using namespace TrenchPoseGalleryPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	const EBuildingExpansionType Type = GalleryTypes[M_TypeIndex];
	LogGunWhileWaiting();
	if (not IsValid(Position) || not Position->GetIsManned())
	{
		if (GetStepSeconds() > OperatorTimeoutSeconds)
		{
			UE_LOG(LogRTSTrenchPoseGallery, Display, TEXT("RTS_TRENCH_POSE_GALLERY %s was not manned in time"),
			       *Global_GetBxpTypeEnumAsString(Type));
			Finish();
		}
		return;
	}
	// From the moment he took the gun: he steps to his place and blends into his loop first.
	if (M_MannedSinceSeconds < 0.0f)
	{
		M_MannedSinceSeconds = GetWorld()->GetTimeSeconds();
	}
	if (GetWorld()->GetTimeSeconds() - M_MannedSinceSeconds < PoseSettleSeconds)
	{
		return;
	}
	M_MannedSinceSeconds = -1.0f;
	QueuePictures(Type);
	EnterPictureState(ETrenchPosePictureState::Aiming);
	EnterStep(ETrenchPoseGalleryStep::TakingPictures);
}

void UTrenchPositionPoseGallerySubsystem::LogGunWhileWaiting()
{
	constexpr float GunLogSeconds = 0.5f;
	const ARTSTrenchModification* Position = M_Position.Get();
	const ACPPTurretsMaster* Gun = IsValid(Position) ? Position->GetGun() : nullptr;
	if (not IsValid(Gun) || GetWorld()->GetTimeSeconds() < M_NextGunLogSeconds)
	{
		return;
	}
	M_NextGunLogSeconds = GetWorld()->GetTimeSeconds() + GunLogSeconds;
	const AActor* Target = Gun->GetCurrentTargetActor();
	UE_LOG(LogRTSTrenchPoseGallery, Display,
	       TEXT("RTS_TRENCH_POSE_GALLERY waiting t=%.1f manned=%d facing_world=%.0fdeg gun_off_facing=%.0fdeg target=%s ")
	       TEXT("off_place=%.0fcm"),
	       GetStepSeconds(), Position->GetIsManned() ? 1 : 0, Position->GetSlot().FacingYaw,
	       FMath::FindDeltaAngleDegrees(Position->GetSlot().FacingYaw, Position->GetGunWorldYaw()),
	       IsValid(Target) ? *Target->GetName() : TEXT("none"), Position->MapTest_GetOperatorOffPlaceCm());
}

void UTrenchPositionPoseGallerySubsystem::QueuePictures(const EBuildingExpansionType Type)
{
	using namespace TrenchPoseGalleryPrivate;
	const FString TypeName = Global_GetBxpTypeEnumAsString(Type);
	const auto Queue = [this, &TypeName](const TCHAR* Moment, const ETrenchPosePictureMoment PictureMoment,
	                                     const float CameraYaw, const TCHAR* View) -> FTrenchPosePicture&
	{
		FTrenchPosePicture& Picture = M_Pictures.AddDefaulted_GetRef();
		Picture.Name = FString::Printf(TEXT("Pose_%d_%s_%s_%s"), M_TypeIndex + 1, *TypeName, Moment, View);
		Picture.Moment = PictureMoment;
		Picture.CameraYawOffGun = CameraYaw;
		return Picture;
	};
	Queue(TEXT("1Loop"), ETrenchPosePictureMoment::Loop, SideViewYaw, TEXT("Side"));
	Queue(TEXT("1Loop"), ETrenchPosePictureMoment::Loop, FrontViewYaw, TEXT("Front"));
	Queue(TEXT("1Loop"), ETrenchPosePictureMoment::Loop, RearViewYaw, TEXT("Rear"));
	Queue(TEXT("1Loop"), ETrenchPosePictureMoment::Loop, FrontViewYaw, TEXT("GameCamera")).bFromGameCamera = true;
	if (const ASquadUnit* Soldier = M_Position.IsValid() ? M_Position->GetOperator() : nullptr)
	{
		const USkeletalMeshComponent* SoldierMesh = Soldier->GetMesh();
		UE_LOG(LogRTSTrenchPoseGallery, Display, TEXT("RTS_TRENCH_POSE_GALLERY soldier class=%s mesh=%s"),
		       *Soldier->GetClass()->GetName(),
		       IsValid(SoldierMesh) ? *GetNameSafe(SoldierMesh->GetSkeletalMeshAsset()) : TEXT("none"));
	}
	if (not M_Position.IsValid() || not IsValid(M_Position->GetGun()))
	{
		return;
	}
	Queue(TEXT("2Shot"), ETrenchPosePictureMoment::Shot, SideViewYaw, TEXT("Side"));
	Queue(TEXT("2Shot"), ETrenchPosePictureMoment::Shot, RearQuarterViewYaw, TEXT("RearQuarter"));
	constexpr float EarlyInReload = 0.3f;
	constexpr float LateInReload = 0.65f;
	Queue(TEXT("3Reload"), ETrenchPosePictureMoment::Reload, SideViewYaw, TEXT("Side")).ReloadFraction = EarlyInReload;
	Queue(TEXT("3Reload"), ETrenchPosePictureMoment::Reload, RearQuarterViewYaw, TEXT("RearQuarter")).ReloadFraction =
		LateInReload;
	// A gun on a post turns all the way round: the soldier must fit beside the bag walls and behind the gun there.
	const bool bIsTurnedType = Type == EBuildingExpansionType::BTX_GerTrenchPanzerschreck ||
		Type == EBuildingExpansionType::BTX_GerTrenchMG42 || Type == EBuildingExpansionType::BTX_RusTrenchDShK;
	if (bIsTurnedType)
	{
		Queue(TEXT("4Turned90"), ETrenchPosePictureMoment::Turned, SideViewYaw, TEXT("Side")).GunYawOffFacing =
			QuarterTurnDegrees;
		Queue(TEXT("4Turned90"), ETrenchPosePictureMoment::Turned, RearViewYaw, TEXT("Rear")).GunYawOffFacing =
			QuarterTurnDegrees;
		Queue(TEXT("5Turned180"), ETrenchPosePictureMoment::Turned, SideViewYaw, TEXT("Side")).GunYawOffFacing =
			HalfTurnDegrees;
		Queue(TEXT("5Turned180"), ETrenchPosePictureMoment::Turned, RearViewYaw, TEXT("Rear")).GunYawOffFacing =
			HalfTurnDegrees;
	}
	const bool bIsLastType = M_TypeIndex == GalleryTypeCount - 1;
	if (bIsLastType)
	{
		// The gun stays where the last pictures turned it: no new order goes to a ducked soldier's gun.
		const float GunYawOffFacing = bIsTurnedType ? HalfTurnDegrees : 0.0f;
		Queue(TEXT("6UnderFire"), ETrenchPosePictureMoment::UnderFire, SideViewYaw, TEXT("Side")).GunYawOffFacing =
			GunYawOffFacing;
		Queue(TEXT("6UnderFire"), ETrenchPosePictureMoment::UnderFire, RearQuarterViewYaw, TEXT("RearQuarter")).
			GunYawOffFacing = GunYawOffFacing;
	}
}

void UTrenchPositionPoseGallerySubsystem::OrderGunOntoGround(const float AngleOffFacing)
{
	using namespace TrenchPoseGalleryPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	const ACPPTurretsMaster* Gun = IsValid(Position) ? Position->GetGun() : nullptr;
	ASquadController* Squad = M_Squad.Get();
	if (not IsValid(Gun) || not IsValid(Squad))
	{
		return;
	}
	const FTrenchModificationSlot& Slot = Position->GetSlot();
	for (const float RangeFraction : GroundRangeFractions)
	{
		for (const float AngleAside : GroundAnglesAside)
		{
			FVector Ground = Slot.PivotLocation +
				GetAxis(Slot.FacingYaw + AngleOffFacing + AngleAside) * Gun->GetMaxWeaponRange() * RangeFraction;
			if (not TrenchPositionTestHelpers::TryProjectToNavigation(*GetWorld(), Ground, Ground) ||
				not Position->GetCanGunReachLocation(Ground))
			{
				continue;
			}
			const bool bAccepted = Squad->AttackGround(Ground, true) == ECommandQueueError::NoError;
			M_OrderedGround = Ground;
			M_OrderedGunYawOffFacing = AngleOffFacing;
			bM_HasOrderedGround = bAccepted;
			UE_LOG(LogRTSTrenchPoseGallery, Display,
			       TEXT("RTS_TRENCH_POSE_GALLERY attack_ground accepted=%d off_facing=%.0f distance=%.0f gun_range=%.0f"),
			       bAccepted ? 1 : 0, AngleOffFacing + AngleAside, FVector::Dist2D(Ground, Slot.PivotLocation),
			       Gun->GetMaxWeaponRange());
			return;
		}
	}
	UE_LOG(LogRTSTrenchPoseGallery, Display, TEXT("RTS_TRENCH_POSE_GALLERY no ground in reach of the gun off_facing=%.0f"),
	       AngleOffFacing);
}

void UTrenchPositionPoseGallerySubsystem::StressSoldier() const
{
	ASquadUnit* Soldier = M_Position.IsValid() ? M_Position->GetOperator() : nullptr;
	const UHealthComponent* Health = IsValid(Soldier) ? Soldier->GetHealthComponent() : nullptr;
	if (not IsValid(Health) || Soldier->GetIsStressed())
	{
		return;
	}
	// A hit as enemy fire deals it, only heavy enough to stress him at once; he is too tough to die of it.
	const FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	Soldier->TakeDamage(Health->GetMaxHealth() * TrenchPoseGalleryPrivate::StressingHealthFraction, DamageEvent,
	                    nullptr, nullptr);
}

void UTrenchPositionPoseGallerySubsystem::EnterNextPosition()
{
	using namespace TrenchPoseGalleryPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	if (IsValid(Position))
	{
		UE_LOG(LogRTSTrenchPoseGallery, Display,
		       TEXT("RTS_TRENCH_POSE_GALLERY %s done shots=%d shot_animations=%d reload_animations=%d reload_seconds=%.2f"),
		       *Global_GetBxpTypeEnumAsString(GalleryTypes[M_TypeIndex]), Position->MapTest_GetShotsFired(),
		       Position->MapTest_GetOperatorFireAnimationCount(), Position->MapTest_GetOperatorReloadAnimationCount(),
		       Position->MapTest_GetLastReloadSeconds());
	}
	++M_TypeIndex;
	SkipTypesNotAsked();
	if (M_TypeIndex >= GalleryTypeCount)
	{
		Finish();
		return;
	}
	// The order goes with the old position; the next one is pictured in its loop first.
	if (ASquadController* Squad = M_Squad.Get())
	{
		Squad->StopCommand();
	}
	bM_HasOrderedGround = false;
	if (not SetPosition(GalleryTypes[M_TypeIndex]))
	{
		Finish();
		return;
	}
	LogGunFrame();
	EnterStep(ETrenchPoseGalleryStep::WaitingForOperator);
}

void UTrenchPositionPoseGallerySubsystem::EnterPictureState(const ETrenchPosePictureState NewState)
{
	M_PictureState = NewState;
	M_PictureStateStartSeconds = GetWorld()->GetTimeSeconds();
}

void UTrenchPositionPoseGallerySubsystem::TickTakingPictures()
{
	using namespace TrenchPoseGalleryPrivate;
	if (M_Pictures.IsEmpty())
	{
		EnterNextPosition();
		return;
	}
	const ARTSTrenchModification* Position = M_Position.Get();
	if (not IsValid(Position) || not Position->GetIsManned())
	{
		UE_LOG(LogRTSTrenchPoseGallery, Display, TEXT("RTS_TRENCH_POSE_GALLERY the soldier left the position"));
		M_PicturesMissed += M_Pictures.Num();
		M_Pictures.Reset();
		return;
	}
	const FTrenchPosePicture Picture = M_Pictures[0];
	const float StateSeconds = GetWorld()->GetTimeSeconds() - M_PictureStateStartSeconds;
	switch (M_PictureState)
	{
	case ETrenchPosePictureState::Aiming:
		AimCameraFor(Picture);
		EnterPictureState(ETrenchPosePictureState::WaitingForMoment);
		return;
	case ETrenchPosePictureState::WaitingForMoment:
		PlaceCloseUpCamera(Picture);
		if (StateSeconds > CameraSettleSeconds && GetHasMomentCome(Picture))
		{
			EnterPictureState(ETrenchPosePictureState::WaitingForDelay);
		}
		else if (StateSeconds > MomentTimeoutSeconds)
		{
			TakePicture(Picture, true);
		}
		return;
	case ETrenchPosePictureState::WaitingForDelay:
		PlaceCloseUpCamera(Picture);
		if (StateSeconds >= M_PictureDelaySeconds)
		{
			TakePicture(Picture, false);
		}
		return;
	default:
		if (--M_PictureFramesLeft <= 0)
		{
			M_Pictures.RemoveAt(0);
			EnterPictureState(ETrenchPosePictureState::Aiming);
		}
		return;
	}
}

void UTrenchPositionPoseGallerySubsystem::AimCameraFor(const FTrenchPosePicture& Picture)
{
	using namespace TrenchPoseGalleryPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	if (not IsValid(Position) || not Position->GetIsManned())
	{
		return;
	}
	if (Picture.bFromGameCamera)
	{
		PlaceGameCamera();
	}
	else
	{
		PlaceCloseUpCamera(Picture);
	}
	M_ShotsWhenArmed = Position->MapTest_GetShotsFired();
	M_ReloadAnimationsWhenArmed = Position->MapTest_GetOperatorReloadAnimationCount();
	if (Picture.Moment == ETrenchPosePictureMoment::UnderFire)
	{
		StressSoldier();
		return;
	}
	const bool bWaitsForGun = Picture.Moment != ETrenchPosePictureMoment::Loop;
	const bool bIsOnWantedGround = bM_HasOrderedGround &&
		FMath::IsNearlyEqual(M_OrderedGunYawOffFacing, Picture.GunYawOffFacing);
	if (bWaitsForGun && not bIsOnWantedGround)
	{
		OrderGunOntoGround(Picture.GunYawOffFacing);
	}
}

void UTrenchPositionPoseGallerySubsystem::PlaceCloseUpCamera(const FTrenchPosePicture& Picture)
{
	using namespace TrenchPoseGalleryPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	const ASquadUnit* Soldier = IsValid(Position) ? Position->GetOperator() : nullptr;
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (Picture.bFromGameCamera || not IsValid(Soldier) || not IsValid(Controller))
	{
		return;
	}
	if (not M_Camera.IsValid())
	{
		M_Camera = GetWorld()->SpawnActor<ACameraActor>();
	}
	ACameraActor* Camera = M_Camera.Get();
	if (not IsValid(Camera))
	{
		return;
	}
	Camera->GetCameraComponent()->SetFieldOfView(CameraFieldOfView);
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	// Round the gun as it points now, at the height of the spot he took: the view stays the same while he walks
	// round the post and steps up to his place.
	const FTrenchModificationSlot& Slot = Position->GetSlot();
	const UCapsuleComponent* SoldierCapsule = Soldier->GetCapsuleComponent();
	const float HalfHeight = IsValid(SoldierCapsule) ? SoldierCapsule->GetScaledCapsuleHalfHeight() : 0.0f;
	const FVector Focus(Slot.PivotLocation.X, Slot.PivotLocation.Y,
	                    Slot.OperatorSocketLocation.Z + HalfHeight + FocusAboveSoldierCm);
	const FVector CameraLocation = Focus +
		GetAxis(Position->GetGunWorldYaw() + Picture.CameraYawOffGun) * CameraDistanceCm +
		FVector::UpVector * CameraHeightCm;
	Camera->SetActorLocationAndRotation(CameraLocation, (Focus - CameraLocation).Rotation());
	if (Controller->GetViewTarget() != Camera)
	{
		Controller->SetViewTarget(Camera);
	}
}

void UTrenchPositionPoseGallerySubsystem::PlaceGameCamera() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller) || not M_Position.IsValid())
	{
		return;
	}
	Controller->SetViewTarget(Controller->GetPawn());
	// The camera only moves while unlocked; it is locked again so the machine's cursor does not scroll it away.
	Controller->SetCameraMovementDisabled(false);
	if (const UPlayerCameraController* CameraController = Controller->GetValidPlayerCameraController())
	{
		CameraController->SetCustomCameraZoomLevel(TrenchPoseGalleryPrivate::GameCameraZoomLevel);
	}
	Controller->FocusCameraOnLocation(M_Position->GetSlot().PivotLocation);
	Controller->SetCameraMovementDisabled(true);
}

FVector UTrenchPositionPoseGallerySubsystem::GetSoldierBoneInGunFrame(const FName BoneName) const
{
	const ARTSTrenchModification* Position = M_Position.Get();
	const ASquadUnit* Soldier = IsValid(Position) ? Position->GetOperator() : nullptr;
	const USkeletalMeshComponent* SoldierMesh = IsValid(Soldier) ? Soldier->GetMesh() : nullptr;
	if (not IsValid(SoldierMesh))
	{
		return FVector::ZeroVector;
	}
	const FTrenchModificationSlot& Slot = Position->GetSlot();
	const FTransform GunFrame(FRotator(0.0f, Position->GetGunWorldYaw(), 0.0f),
	                          FVector(Slot.PivotLocation.X, Slot.PivotLocation.Y, Slot.OperatorSocketLocation.Z));
	return GunFrame.InverseTransformPosition(SoldierMesh->GetSocketLocation(BoneName));
}

bool UTrenchPositionPoseGallerySubsystem::GetHasMomentCome(const FTrenchPosePicture& Picture)
{
	using namespace TrenchPoseGalleryPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	const ASquadUnit* Soldier = IsValid(Position) ? Position->GetOperator() : nullptr;
	if (not IsValid(Soldier))
	{
		return false;
	}
	switch (Picture.Moment)
	{
	case ETrenchPosePictureMoment::Shot:
		M_PictureDelaySeconds = ShotDelaySeconds;
		return Position->MapTest_GetShotsFired() > M_ShotsWhenArmed;
	case ETrenchPosePictureMoment::Reload:
		M_PictureDelaySeconds = Position->MapTest_GetLastReloadSeconds() * Picture.ReloadFraction;
		return Position->MapTest_GetOperatorReloadAnimationCount() > M_ReloadAnimationsWhenArmed;
	case ETrenchPosePictureMoment::UnderFire:
		M_PictureDelaySeconds = UnderFireDelaySeconds;
		return Soldier->GetIsStressed();
	case ETrenchPosePictureMoment::Turned:
		M_PictureDelaySeconds = TurnedDelaySeconds;
		return GetIsGunTurnedWithSoldier();
	default:
		M_PictureDelaySeconds = 0.0f;
		return Position->MapTest_IsOperatorPosePlaying() ||
			GetWorld()->GetTimeSeconds() - M_PictureStateStartSeconds > LoopWaitSeconds;
	}
}

bool UTrenchPositionPoseGallerySubsystem::GetIsGunTurnedWithSoldier() const
{
	using namespace TrenchPoseGalleryPrivate;
	const ARTSTrenchModification* Position = M_Position.Get();
	if (not IsValid(Position) || not bM_HasOrderedGround)
	{
		return false;
	}
	const float YawToGround = (M_OrderedGround - Position->GetSlot().PivotLocation).GetSafeNormal2D().Rotation().Yaw;
	const float GunOffGround = FMath::Abs(FMath::FindDeltaAngleDegrees(Position->GetGunWorldYaw(), YawToGround));
	return GunOffGround < TurnedGunToleranceDegrees &&
		Position->MapTest_GetOperatorOffPlaceCm() < TurnedSoldierToleranceCm;
}

void UTrenchPositionPoseGallerySubsystem::TakePicture(const FTrenchPosePicture& Picture, const bool bMissed)
{
	const ARTSTrenchModification* Position = M_Position.Get();
	const ASquadUnit* Soldier = IsValid(Position) ? Position->GetOperator() : nullptr;
	M_PictureFramesLeft = TrenchPoseGalleryPrivate::FramesAfterPicture;
	EnterPictureState(ETrenchPosePictureState::Requested);
	if (bMissed || not IsValid(Soldier))
	{
		++M_PicturesMissed;
		UE_LOG(LogRTSTrenchPoseGallery, Display,
		       TEXT("RTS_TRENCH_POSE_GALLERY missed %s: its moment never came (shots=%d reload_seconds=%.2f)"),
		       *Picture.Name, IsValid(Position) ? Position->MapTest_GetShotsFired() : 0,
		       IsValid(Position) ? Position->MapTest_GetLastReloadSeconds() : 0.0f);
		return;
	}
	++M_PicturesTaken;
	const FString PicturePath = FPaths::Combine(M_PictureDirectory, Picture.Name + TEXT(".png"));
	FScreenshotRequest::RequestScreenshot(PicturePath, false, false);
	const FTrenchModificationSlot& Slot = Position->GetSlot();
	float BarrelYaw = Slot.FacingYaw;
	(void)Position->MapTest_GetDrawnBarrelWorldYaw(BarrelYaw);
	const FVector RightHand = GetSoldierBoneInGunFrame(TrenchPoseGalleryPrivate::HandBones[0]);
	const FVector LeftHand = GetSoldierBoneInGunFrame(TrenchPoseGalleryPrivate::HandBones[1]);
	const FVector RightShoulder = GetSoldierBoneInGunFrame(TrenchPoseGalleryPrivate::RightShoulderBone);
	UE_LOG(LogRTSTrenchPoseGallery, Display,
	       TEXT("RTS_TRENCH_POSE_GALLERY picture %s pose=%d action=%d stressed=%d from_gun=%.0fcm off_place=%.0fcm ")
	       TEXT("soldier_off_barrel=%.0fdeg soldier_z_over_spot=%.0fcm gun_off_facing=%.0fdeg ")
	       TEXT("hand_r=(%.0f,%.0f,%.0f) hand_l=(%.0f,%.0f,%.0f) shoulder_r=(%.0f,%.0f,%.0f)"),
	       *Picture.Name, Position->MapTest_IsOperatorPosePlaying() ? 1 : 0,
	       Position->MapTest_IsOperatorActionPlaying() ? 1 : 0, Soldier->GetIsStressed() ? 1 : 0,
	       FVector::Dist2D(Soldier->GetActorLocation(), Slot.PivotLocation), Position->MapTest_GetOperatorOffPlaceCm(),
	       FMath::Abs(FMath::FindDeltaAngleDegrees(Soldier->GetActorRotation().Yaw, BarrelYaw)),
	       Soldier->GetActorLocation().Z - Slot.OperatorSocketLocation.Z,
	       FMath::FindDeltaAngleDegrees(Slot.FacingYaw, Position->GetGunWorldYaw()),
	       RightHand.X, RightHand.Y, RightHand.Z, LeftHand.X, LeftHand.Y, LeftHand.Z,
	       RightShoulder.X, RightShoulder.Y, RightShoulder.Z);
}
#endif
