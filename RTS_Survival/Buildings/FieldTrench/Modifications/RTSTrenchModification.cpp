// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/RTSNetHostDrivenCopy.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorKinds.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "Components/CapsuleComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Engine/Texture2D.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "RTS_Survival/Units/SquadController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowType.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/Turret/Embedded/EmbeddedTurretsMaster.h"
namespace RTSTrenchModificationPrivate
{
	const FName PlacementOkayParameter(TEXT("PlacementOkay"));
	const TCHAR* const PreviewMaterialPath =
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/ConstructionPreview/Materials/MI_ConstructionPrev.MI_ConstructionPrev");
	// The tags and names the pit turret Blueprints give the animated crew, loader and ammo box they bring.
	const FName PitCrewTag(TEXT("PitCrew"));
	const FName PitLoaderTag(TEXT("PitLoader"));
	const TCHAR* const CrewComponentNamePrefix = TEXT("Crew");
	const TCHAR* const LoaderComponentNamePrefix = TEXT("Loader");
	// An unmanned position looks this often for a soldier who already holds its socket.
	constexpr float OperatorSearchSeconds = 0.5f;
	// How fast the soldier walks around the post to stay behind the barrel.
	constexpr float OperatorWalkDegreesPerSecond = 240.0f;
	// How fast he steps from his cover socket to his place at the gun.
	constexpr float OperatorStepCmPerSecond = 150.0f;
	constexpr float SameSocketToleranceCm = 2.0f;
	// Vacant positions retry a crew request after this interval.
	constexpr float CrewCallSeconds = 3.0f;

	// The slot of the squad unit's animation Blueprint that overrides the whole body.
	const FName OperatorAnimationSlot(TEXT("FullBody"));
	constexpr float OperatorBlendSeconds = 0.15f;
	// A reload shorter than this is not acted out; longer ones are stretched over the reload.
	constexpr float MinimumAnimatedReloadSeconds = 0.75f;
	// The reload clip ends this long before the gun is loaded, so his hands are back on it for the next shot.
	constexpr float ReloadEndMarginSeconds = 0.2f;

	bool GetIsGunCrewComponent(const UMeshComponent& MeshComponent)
	{
		if (MeshComponent.ComponentHasTag(PitCrewTag) || MeshComponent.ComponentHasTag(PitLoaderTag))
		{
			return true;
		}
		const FString ComponentName = MeshComponent.GetName();
		return ComponentName.StartsWith(CrewComponentNamePrefix) || ComponentName.StartsWith(LoaderComponentNamePrefix);
	}
}

ARTSTrenchModification::ARTSTrenchModification()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	PillarMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PillarMesh"));
	PillarMesh->SetupAttachment(RootComponent);
	// The post stands inside the trench: nothing walks into it, shoots at it or reads it as cover.
	PillarMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PillarMesh->SetGenerateOverlapEvents(false);
	PillarMesh->SetCanEverAffectNavigation(false);
}

void ARTSTrenchModification::InitTrenchModification(
	const EBuildingExpansionType Type,
	const int32 OwningPlayer,
	const FTrenchModificationSlot& Slot,
	const bool bIsPreview)
{
	M_Type = Type;
	M_OwningPlayer = OwningPlayer;
	M_Slot = Slot;
	bM_IsPreview = bIsPreview;
	const FTrenchModificationDefinition* Definition = GetDefinition();
	if (Definition == nullptr)
	{
		RTSFunctionLibrary::ReportError("Not a trench position type: " + Global_GetBxpTypeEnumAsString(Type) +
			"\n See ARTSTrenchModification::InitTrenchModification");
		return;
	}
	PlaceOnSlot();
	InitPillar(*Definition);
	InitGun(*Definition);
	InitVision(*Definition);
	if (not bIsPreview)
	{
		M_OperatorIcon = LoadObject<UTexture2D>(nullptr, Definition->OperatorIconPath);
		LoadOperatorAnimations(*Definition);
	}
	if (bM_IsPreview)
	{
		ApplyPreviewMaterial();
	}
}

void ARTSTrenchModification::MoveToSlot(const FTrenchModificationSlot& Slot)
{
	M_Slot = Slot;
	PlaceOnSlot();
}

void ARTSTrenchModification::SetPreviewIsValid(const bool bIsValid)
{
	if (not IsValid(M_PreviewMaterial))
	{
		return;
	}
	M_PreviewMaterial->SetScalarParameterValue(
		RTSTrenchModificationPrivate::PlacementOkayParameter, bIsValid ? 1.0f : 0.0f);
}

void ARTSTrenchModification::SetTrench(ARTSFieldTrench* Trench)
{
	M_Trench = Trench;
	ACPPTurretsMaster* Gun = GetGun();
	if (IsValid(Gun) && IsValid(Trench))
	{
		// The barrel stands inside the trench; its shots must not end in the trench's own bag walls.
		Gun->RegisterIgnoreActor(Trench, true);
	}
}

void ARTSTrenchModification::CrewFromOccupiedPiece()
{
	if (FRTSNetHostDrivenCopy::GetIsCopy(*this))
	{
		return;
	}
	if (ASquadUnit* Holder = FindSoldierOnOperatorSocket())
	{
		OnSoldierTookCoverSocket(Holder);
		return;
	}
	RequestOperatorForPiece();
}

void ARTSTrenchModification::OnSoldierTookCoverSocket(ASquadUnit* SquadUnit)
{
	if (bM_IsPreview || GetIsManned() || not IsValid(SquadUnit) || FRTSNetHostDrivenCopy::GetIsCopy(*this))
	{
		return;
	}
	if (GetCanBeOperatedBy(*SquadUnit))
	{
		TakeOperator(*SquadUnit);
	}
}

void ARTSTrenchModification::ReleaseOperator()
{
	ASquadUnit* Operator = M_Operator.Get();
	const bool bHadActiveOperator = bM_OperatorActive;
	M_Operator.Reset();
	bM_OperatorActive = false;
	// The order was his squad's; whoever takes the gun next brings his own.
	bM_HasAttackGroundOrder = false;
	if (IsValid(Operator))
	{
		UpdateOperatorPose(*Operator, false);
		StopMovingOperator(*Operator);
	}
	if (IsValid(Operator) && Operator->GetOperatedEmplacement() == this)
	{
		Operator->SetOperatedEmplacement(nullptr);
	}
	ACPPTurretsMaster* Gun = GetGun();
	if (IsValid(Gun) && (IsValid(Operator) || bHadActiveOperator))
	{
		Gun->DisableTurret();
	}
	SetIsGivingVision(false);
}

#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification_TryTakeAttackGroundOrder.inl"
void ARTSTrenchModification::ClearAttackGroundOrder()
{
	if (not bM_HasAttackGroundOrder)
	{
		return;
	}
	bM_HasAttackGroundOrder = false;
	ACPPTurretsMaster* Gun = GetGun();
	if (IsValid(Gun) && bM_OperatorActive)
	{
		StartGunEngagement(*Gun);
	}
}

bool ARTSTrenchModification::GetCanGunReachLocation(const FVector& Location) const
{
	const ACPPTurretsMaster* Gun = GetGun();
	if (not IsValid(Gun))
	{
		return false;
	}
	return FVector::DistSquared(Gun->GetActorLocation(), Location) <= FMath::Square(Gun->GetMaxWeaponRange()) &&
		Gun->GetCanTraverseToLocation(Location);
}

ACPPTurretsMaster* ARTSTrenchModification::GetGun() const
{
	// Silent: an unarmed position has no gun.
	if (not IsValid(M_GunChildActor))
	{
		return nullptr;
	}
	return Cast<ACPPTurretsMaster>(M_GunChildActor->GetChildActor());
}

float ARTSTrenchModification::GetGunWorldYaw() const
{
	const ACPPTurretsMaster* Gun = GetGun();
	if (not IsValid(Gun))
	{
		return M_Slot.FacingYaw;
	}
	if (const AEmbeddedTurretsMaster* EmbeddedGun = Cast<AEmbeddedTurretsMaster>(Gun))
	{
		return EmbeddedGun->GetEmbeddedTurretWorldYaw();
	}
	return Gun->GetActorRotation().Yaw;
}

void ARTSTrenchModification::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not bM_GunCrewHidden)
	{
		// Again on the first tick: the pit turret attaches its crew and sets up its weapons while it begins play.
		HideGunCrew();
		SetTrench(M_Trench.Get());
		bM_GunCrewHidden = true;
	}
	if (bM_IsPreview)
	{
		return;
	}
	ASquadUnit* Operator = M_Operator.Get();
	if ((not IsValid(Operator) && (bM_OperatorActive || bM_IsGivingVision)) ||
		(IsValid(Operator) && not GetCanBeOperatedBy(*Operator)))
	{
		ReleaseOperator();
		Operator = nullptr;
	}
	if (not IsValid(Operator))
	{
		TickSearchForOperator(DeltaSeconds);
		return;
	}
	TickMannedGun(*Operator, DeltaSeconds);
}

void ARTSTrenchModification::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (FRTSNetHostDrivenCopy::GetIsCopy(*this))
	{
		NetCopy_EndOperator();
	}
	ReleaseOperator();
	Super::EndPlay(EndPlayReason);
}

void ARTSTrenchModification::OnTurretOutOfRange(const FVector TargetLocation, ACPPTurretsMaster* CallingTurret)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	// The gun cannot follow its target: it looks for another one from where it stands. Ordered ground it cannot reach
	// is dropped the same way; the order was only taken for ground in range.
	if (IsValid(CallingTurret) && GetIsManned())
	{
		bM_HasAttackGroundOrder = false;
		CallingTurret->SetAutoEngageTargets(false);
	}
}

void ARTSTrenchModification::OnTurretInRange(ACPPTurretsMaster* CallingTurret)
{
}

void ARTSTrenchModification::OnMountedWeaponTargetDestroyed(
	ACPPTurretsMaster* CallingTurret,
	UHullWeaponComponent* CallingHullWeapon,
	AActor* DestroyedActor,
	const bool bWasDestroyedByOwnWeapons)
{
}

void ARTSTrenchModification::OnFireWeapon(ACPPTurretsMaster* CallingTurret)
{
#if RTS_WITH_MAP_TESTS
	++M_MapTestShotsFired;
	M_MapTestUnmannedShotsFired += GetIsManned() ? 0 : 1;
#endif
	const UAnimInstance* Anim = GetOperatorAnimInstance();
	const UAnimMontage* PlayingAction = M_OperatorAnimations.PlayingAction;
	// A burst keeps one shake going, and a reload that started with this shot is not cut off by it.
	if (not IsValid(Anim) || (IsValid(PlayingAction) && Anim->Montage_IsPlaying(PlayingAction)))
	{
		return;
	}
	constexpr float FirePlayRate = 1.0f;
	if (PlayOperatorAction(M_OperatorAnimations.Fire, FirePlayRate))
	{
#if RTS_WITH_MAP_TESTS
		++M_MapTestOperatorFireAnimations;
#endif
	}
}

void ARTSTrenchModification::OnTurretWeaponReloadStart(
	ACPPTurretsMaster* CallingTurret,
	const int32 WeaponIndex,
	const float ReloadTime)
{
	using namespace RTSTrenchModificationPrivate;
#if RTS_WITH_MAP_TESTS
	M_MapTestLastReloadSeconds = ReloadTime;
#endif
	const UAnimSequenceBase* Reload = M_OperatorAnimations.Reload;
	// A reload shorter than this would only make him twitch.
	if (not IsValid(Reload) || ReloadTime < MinimumAnimatedReloadSeconds)
	{
		return;
	}
	// His hands are back on the gun a moment before it can fire again.
	const float DrillSeconds = FMath::Max(ReloadTime - ReloadEndMarginSeconds, MinimumAnimatedReloadSeconds);
	if (PlayOperatorAction(M_OperatorAnimations.Reload, Reload->GetPlayLength() / DrillSeconds))
	{
#if RTS_WITH_MAP_TESTS
		++M_MapTestOperatorReloadAnimations;
#endif
	}
}

void ARTSTrenchModification::OnProjectileHit(const bool bBounced)
{
}

bool ARTSTrenchModification::GetCanMountedWeaponsEngage() const
{
	const ASquadUnit* Soldier = GetOperator();
	return IsValid(Soldier) && not bM_IsPreview && not Soldier->GetIsStressed() && not Soldier->GetIsSuppressed() &&
		Soldier->GetCoverRuntimeState().State == ESquadUnitCoverState::Exposed;
}

const FTrenchModificationDefinition* ARTSTrenchModification::GetDefinition() const
{
	return TrenchModifications::FindDefinition(M_Type);
}

void ARTSTrenchModification::InitPillar(const FTrenchModificationDefinition& Definition)
{
	UStaticMesh* PillarStaticMesh = Definition.PillarMeshPath != nullptr
		? Cast<UStaticMesh>(FSoftObjectPath(Definition.PillarMeshPath).TryLoad())
		: nullptr;
	if (not IsValid(PillarStaticMesh))
	{
		RTSFunctionLibrary::ReportError("Trench position " + Global_GetBxpTypeEnumAsString(M_Type) +
			" could not load its post mesh; it stands without one."
			"\n See ARTSTrenchModification::InitPillar");
		return;
	}
	PillarMesh->SetStaticMesh(PillarStaticMesh);
}

void ARTSTrenchModification::InitGun(const FTrenchModificationDefinition& Definition)
{
	if (not Definition.GetHasGun())
	{
		return;
	}
	UClass* GunClass = FSoftClassPath(Definition.TurretClassPath).TryLoadClass<ACPPTurretsMaster>();
	if (not IsValid(GunClass))
	{
		RTSFunctionLibrary::ReportError("Trench position " + Global_GetBxpTypeEnumAsString(M_Type) +
			" could not load its turret class; it has no gun."
			"\n See ARTSTrenchModification::InitGun");
		return;
	}
	M_GunChildActor = NewObject<UChildActorComponent>(this, TEXT("TrenchPositionGun"));
	M_GunChildActor->SetChildActorClass(GunClass);
	M_GunChildActor->SetupAttachment(RootComponent);
	M_GunChildActor->SetRelativeLocation(FVector(0.0f, 0.0f, Definition.TurretHeightAboveFloor));
	M_GunChildActor->SetRelativeScale3D(FVector(Definition.TurretScale));
	M_GunChildActor->SetCanEverAffectNavigation(false);
	AddInstanceComponent(M_GunChildActor);
	// Registering spawns the turret, which begins play at once and finds this actor as its owner.
	M_GunChildActor->RegisterComponent();
	ACPPTurretsMaster* Gun = GetGun();
	if (not IsValid(Gun))
	{
		RTSFunctionLibrary::ReportError("Trench position " + Global_GetBxpTypeEnumAsString(M_Type) +
			" failed to spawn its turret.\n See ARTSTrenchModification::InitGun");
		return;
	}
	// Nothing collides with the gun: it cannot be hit or walked into, like its post.
	Gun->SetActorEnableCollision(false);
	// The turret set itself up before it was attached to the post and took its world yaw for the yaw it rests at.
	// Attached, it rests the way the position faces, so its soldier stays on his own side of the post.
	if (AEmbeddedTurretsMaster* EmbeddedGun = Cast<AEmbeddedTurretsMaster>(Gun))
	{
		EmbeddedGun->RefreshIdleBaseLocalYaw();
	}
	// Silent until a soldier works it, also when the turret Blueprint started searching on its own.
	Gun->DisableTurret();
	HideGunCrew();
	SetTrench(M_Trench.Get());
}

void ARTSTrenchModification::InitVision(const FTrenchModificationDefinition& Definition)
{
	// Only the human reads the fog of war.
	if (bM_IsPreview || Definition.MannedVisionRadius <= 0.0f || not FRTSPlayers::IsHumanPlayer(M_OwningPlayer))
	{
		return;
	}
	M_VisionComponent = NewObject<UFowComp>(this, TEXT("TrenchPositionVision"));
	AddInstanceComponent(M_VisionComponent);
	M_VisionComponent->RegisterComponent();
	M_VisionComponent->SetVisionRadius(Definition.MannedVisionRadius);
}

void ARTSTrenchModification::PlaceOnSlot()
{
	SetActorLocationAndRotation(M_Slot.PivotLocation, FRotator(0.0f, M_Slot.FacingYaw, 0.0f));
}

void ARTSTrenchModification::HideGunCrew()
{
	const ACPPTurretsMaster* Gun = GetGun();
	if (not IsValid(Gun))
	{
		return;
	}
	TArray<UMeshComponent*> GunMeshes;
	Gun->GetComponents<UMeshComponent>(GunMeshes);
	for (UMeshComponent* GunMesh : GunMeshes)
	{
		if (IsValid(GunMesh) && RTSTrenchModificationPrivate::GetIsGunCrewComponent(*GunMesh))
		{
			// With what they hold: rounds and ammo boxes attached to the crew.
			GunMesh->SetHiddenInGame(true, true);
		}
	}
}

void ARTSTrenchModification::ApplyPreviewMaterial()
{
	UMaterialInterface* BaseMaterial = Cast<UMaterialInterface>(
		FSoftObjectPath(RTSTrenchModificationPrivate::PreviewMaterialPath).TryLoad());
	if (not IsValid(BaseMaterial))
	{
		return;
	}
	M_PreviewMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
	M_PreviewMaterial->SetScalarParameterValue(RTSTrenchModificationPrivate::PlacementOkayParameter, 1.0f);
	ApplyPreviewMaterialToActor(*this);
	if (const ACPPTurretsMaster* Gun = GetGun())
	{
		ApplyPreviewMaterialToActor(*Gun);
	}
}

void ARTSTrenchModification::ApplyPreviewMaterialToActor(const AActor& Actor) const
{
	TArray<UMeshComponent*> MeshComponents;
	Actor.GetComponents<UMeshComponent>(MeshComponents);
	for (UMeshComponent* MeshComponent : MeshComponents)
	{
		if (not IsValid(MeshComponent))
		{
			continue;
		}
		MeshComponent->SetCastShadow(false);
		const int32 MaterialCount = MeshComponent->GetNumMaterials();
		for (int32 MaterialIndex = 0; MaterialIndex < MaterialCount; ++MaterialIndex)
		{
			MeshComponent->SetMaterial(MaterialIndex, M_PreviewMaterial);
		}
	}
}

bool ARTSTrenchModification::GetCanBeOperatedBy(const ASquadUnit& SquadUnit) const
{
	if (not SquadUnit.GetIsHoldingCoverSocketAt(M_Slot.OperatorSocketLocation))
	{
		return false;
	}
	// An enemy who took the trench stands in it like anywhere else, but does not turn the gun on its builder.
	if (SquadUnit.GetOwningPlayer() != M_OwningPlayer)
	{
		return false;
	}
	// He let the gun go for an attack order it cannot reach and fights that with his own weapon from the socket.
	if (SquadUnit.GetIsEmplacementRefusedForOrder())
	{
		return false;
	}
	const AActor* OperatedEmplacement = SquadUnit.GetOperatedEmplacement();
	return OperatedEmplacement == nullptr || OperatedEmplacement == this;
}

void ARTSTrenchModification::TakeOperator(ASquadUnit& SquadUnit)
{
	M_Operator = &SquadUnit;
	bM_OperatorFollowsGun = false;
	// What the last soldier played ended with him.
	M_OperatorAnimations.PlayingLoop = nullptr;
	M_OperatorAnimations.PlayingAction = nullptr;
	SquadUnit.SetOperatedEmplacement(this);
	if (SquadUnit.GetHasSquadController())
	{
		M_LastOperatorSquad = SquadUnit.GetSquadControllerChecked();
	}
	bM_OperatorActive = false;
	// A soldier who arrives while his squad attacks ground brings that order to the gun when it reaches.
	FVector OrderedGround = FVector::ZeroVector;
	if (SquadUnit.GetActiveAttackGroundLocation(OrderedGround) && GetCanGunReachLocation(OrderedGround))
	{
		M_OrderedGroundLocation = OrderedGround;
		bM_HasAttackGroundOrder = true;
	}
	TickMannedGun(SquadUnit, 0.0f);
}

void ARTSTrenchModification::TickSearchForOperator(const float DeltaSeconds)
{
	M_TimeUntilOperatorSearch -= DeltaSeconds;
	if (M_TimeUntilOperatorSearch > 0.0f)
	{
		return;
	}
	M_TimeUntilOperatorSearch = RTSTrenchModificationPrivate::OperatorSearchSeconds;
	ASquadUnit* SoldierOnSocket = FindSoldierOnOperatorSocket();
	if (IsValid(SoldierOnSocket) && GetCanBeOperatedBy(*SoldierOnSocket))
	{
		TakeOperator(*SoldierOnSocket);
		return;
	}
	TickCallForCrew(RTSTrenchModificationPrivate::OperatorSearchSeconds);
}

void ARTSTrenchModification::TickCallForCrew(const float DeltaSeconds)
{
	M_TimeUntilCrewCall -= DeltaSeconds;
	if (M_TimeUntilCrewCall > 0.0f)
	{
		return;
	}
	M_TimeUntilCrewCall = RTSTrenchModificationPrivate::CrewCallSeconds;
	RequestOperatorForPiece();
}

void ARTSTrenchModification::RequestOperatorForPiece()
{
	const UWorld* World = GetWorld();
	const URTSCoverFinderWorldSubsystem* CoverSubsystem = IsValid(World)
		? World->GetSubsystem<URTSCoverFinderWorldSubsystem>()
		: nullptr;
	if (not IsValid(CoverSubsystem))
	{
		return;
	}
	int64 OperatorPointId = 0;
	ASquadUnit* NearestSoldier = nullptr;
	float NearestDistance = TNumericLimits<float>::Max();
	const ARTSFieldTrench* Trench = M_Trench.Get();
	if (not IsValid(Trench))
	{
		return;
	}
	const FFieldTrenchPieceRuntime* Piece = Trench->GetPieces().FindByPredicate(
		[this](const FFieldTrenchPieceRuntime& Candidate) { return Candidate.Modification == this; });
	if (Piece == nullptr || not IsValid(Piece->Component))
	{
		return;
	}
	TArray<FVector> PieceSockets;
	for (const FName Name : Piece->Component->GetAllSocketNames())
	{
		PieceSockets.Add(Piece->Component->GetSocketLocation(Name));
	}
	for (const FRTSCoverPoint& CoverPoint : CoverSubsystem->GetCoverPointsView())
	{
		if (not CoverPoint.bSnapSoldierToSocket)
		{
			continue;
		}
		// The cover finder hands out the soldier as const; the position sends him to its gun.
		ASquadUnit* Holder = const_cast<ASquadUnit*>(CoverSubsystem->GetCoverReservationOwner(CoverPoint.PointId));
		if (CoverPoint.SnapLocation.Equals(M_Slot.OperatorSocketLocation, RTSTrenchModificationPrivate::SameSocketToleranceCm))
		{
			if (IsValid(Holder))
			{
				// Somebody is on his way to the gun, or an enemy holds the spot.
				return;
			}
			OperatorPointId = CoverPoint.PointId;
			continue;
		}
		const float Distance = FVector::Dist2D(CoverPoint.SnapLocation, M_Slot.PivotLocation);
		const bool bCanBeCalled = Distance < NearestDistance && IsValid(Holder) &&
			Holder->GetOwningPlayer() == M_OwningPlayer && not Holder->GetIsOperatingEmplacement() &&
			Holder->GetIsHoldingCoverSocketAt(CoverPoint.SnapLocation) &&
			(not M_LastOperatorSquad.IsValid() || (Holder->GetHasSquadController() &&
			 Holder->GetSquadControllerChecked() == M_LastOperatorSquad.Get())) &&
			PieceSockets.ContainsByPredicate([&CoverPoint](const FVector& Socket)
			{
				return Socket.Equals(CoverPoint.SnapLocation, RTSTrenchModificationPrivate::SameSocketToleranceCm);
			});
		if (bCanBeCalled)
		{
			NearestSoldier = Holder;
			NearestDistance = Distance;
		}
	}
	if (OperatorPointId == 0)
	{
		return;
	}
	if (IsValid(NearestSoldier) && NearestSoldier->TryMoveToCoverPoint(OperatorPointId))
	{
		return;
	}
	if (not FRTSPlayers::IsHumanPlayer(M_OwningPlayer))
	{
		CallIdleInfantry(OperatorPointId);
	}
}

void ARTSTrenchModification::CallIdleInfantry(const int64 PointId)
{
	TArray<ASquadUnit*> Candidates;
	for (TActorIterator<ASquadUnit> Soldier(GetWorld()); Soldier; ++Soldier)
	{
		if (Soldier->GetOwningPlayer() == M_OwningPlayer && Soldier->IsUnitAlive() &&
			Soldier->GetIsSquadUnitIdleAndNotEvading() && not Soldier->GetIsOperatingEmplacement() &&
			not Soldier->GetIsOccupyingCover() && not Soldier->GetIsOnItsWayIntoCover() &&
			not Soldier->GetIsPathFollowingActive() && not Soldier->GetIsUnitInCombat() && not Soldier->IsHidden())
		{
			Candidates.Add(*Soldier);
		}
	}
	Candidates.Sort([this](const ASquadUnit& Left, const ASquadUnit& Right)
	{
		return FVector::DistSquared2D(Left.GetActorLocation(), M_Slot.PivotLocation) <
			FVector::DistSquared2D(Right.GetActorLocation(), M_Slot.PivotLocation);
	});
	for (ASquadUnit* Soldier : Candidates)
	{
		if (Soldier->TryMoveToCoverPoint(PointId))
		{
			return;
		}
	}
}

ASquadUnit* ARTSTrenchModification::FindSoldierOnOperatorSocket()
{
	const UWorld* World = GetWorld();
	const URTSCoverFinderWorldSubsystem* CoverSubsystem = IsValid(World)
		? World->GetSubsystem<URTSCoverFinderWorldSubsystem>()
		: nullptr;
	// Silent: a world without a cover finder has no soldiers in cover.
	if (not IsValid(CoverSubsystem))
	{
		return nullptr;
	}
	for (const FRTSCoverPoint& CoverPoint : CoverSubsystem->GetCoverPointsView())
	{
		const bool bIsOperatorSocket = CoverPoint.bSnapSoldierToSocket && CoverPoint.SnapLocation.Equals(
			M_Slot.OperatorSocketLocation, RTSTrenchModificationPrivate::SameSocketToleranceCm);
		if (not bIsOperatorSocket)
		{
			continue;
		}
		// The cover finder hands out the soldier as const; the position makes him its crew.
		return const_cast<ASquadUnit*>(CoverSubsystem->GetCoverReservationOwner(CoverPoint.PointId));
	}
	return nullptr;
}

void ARTSTrenchModification::TickMannedGun(ASquadUnit& Operator, const float DeltaSeconds)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		UpdateOperatorPose(Operator, GetCanMountedWeaponsEngage());
		return;
	}
	Operator.SetEmplacementWantsOperatorStanding(not Operator.GetIsStressed() && not Operator.GetIsSuppressed());
	const bool bActive = GetCanMountedWeaponsEngage();
	ACPPTurretsMaster* Gun = GetGun();
	if (bActive != bM_OperatorActive)
	{
		bM_OperatorActive = bActive;
		if (IsValid(Gun) && bActive)
		{
			StartGunEngagement(*Gun);
		}
		else if (IsValid(Gun))
		{
			Gun->DisableTurret();
		}
		SetIsGivingVision(bActive && not IsValid(Gun));
	}
	UpdateOperatorPose(Operator, bActive);
	if (bActive)
	{
		MoveOperatorWithGun(Operator, DeltaSeconds);
	}
}

void ARTSTrenchModification::LoadOperatorAnimations(const FTrenchModificationDefinition& Definition)
{
	// Silent for a missing path: a position without that clip leaves its soldier in his loop, or in his cover pose.
	const auto LoadClip = [](const TCHAR* Path) -> UAnimSequenceBase*
	{
		return Path != nullptr ? LoadObject<UAnimSequenceBase>(nullptr, Path) : nullptr;
	};
	M_OperatorAnimations.IdleLoop = LoadClip(Definition.OperatorAnimationPath);
	M_OperatorAnimations.Fire = LoadClip(Definition.OperatorFireAnimationPath);
	M_OperatorAnimations.Reload = LoadClip(Definition.OperatorReloadAnimationPath);
}

UAnimInstance* ARTSTrenchModification::GetOperatorAnimInstance() const
{
	const ASquadUnit* Operator = M_Operator.Get();
	const USkeletalMeshComponent* OperatorMesh = IsValid(Operator) ? Operator->GetMesh() : nullptr;
	return IsValid(OperatorMesh) ? OperatorMesh->GetAnimInstance() : nullptr;
}

void ARTSTrenchModification::UpdateOperatorPose(ASquadUnit& Soldier, const bool bActive)
{
	using namespace RTSTrenchModificationPrivate;
	UAnimInstance* Anim = Soldier.GetMesh() ? Soldier.GetMesh()->GetAnimInstance() : nullptr;
	if (not IsValid(Anim))
	{
		return;
	}
	if (not bActive)
	{
		StopOperatorAnimations(*Anim);
		return;
	}
	if (GetIsOperatorActionPlaying(*Anim))
	{
		return;
	}
	FTrenchOperatorAnimationState& Animations = M_OperatorAnimations;
	const bool bLoopIsPlaying = IsValid(Animations.PlayingLoop) && Anim->Montage_IsPlaying(Animations.PlayingLoop);
	if (bLoopIsPlaying || not IsValid(Animations.IdleLoop))
	{
		return;
	}
	// Starting the loop ends what is left of the shot or reload, so the two cross-fade.
	Animations.PlayingAction = nullptr;
	constexpr float LoopPlayRate = 1.0f;
	Animations.PlayingLoop = Anim->PlaySlotAnimationAsDynamicMontage(
		Animations.IdleLoop, OperatorAnimationSlot, OperatorBlendSeconds, OperatorBlendSeconds, LoopPlayRate, MAX_int32);
}

bool ARTSTrenchModification::PlayOperatorAction(UAnimSequenceBase* Sequence, const float PlayRate)
{
	using namespace RTSTrenchModificationPrivate;
	UAnimInstance* Anim = GetOperatorAnimInstance();
	// Silent: a ducked soldier keeps his cover pose, and a position without this clip has nothing to play.
	if (not bM_OperatorActive || not IsValid(Sequence) || not IsValid(Anim))
	{
		return false;
	}
	constexpr int32 PlayOnce = 1;
	UAnimMontage* Action = Anim->PlaySlotAnimationAsDynamicMontage(
		Sequence, OperatorAnimationSlot, OperatorBlendSeconds, OperatorBlendSeconds, PlayRate, PlayOnce);
	if (not IsValid(Action))
	{
		return false;
	}
	// A montage in the same slot ends the loop; UpdateOperatorPose starts it again when the action is nearly over.
	M_OperatorAnimations.PlayingAction = Action;
	M_OperatorAnimations.PlayingLoop = nullptr;
	return true;
}

bool ARTSTrenchModification::GetIsOperatorActionPlaying(const UAnimInstance& Anim) const
{
	const UAnimMontage* Action = M_OperatorAnimations.PlayingAction;
	if (not IsValid(Action) || not Anim.Montage_IsPlaying(Action))
	{
		return false;
	}
	const float PlayRate = FMath::Max(Anim.Montage_GetPlayRate(Action), UE_KINDA_SMALL_NUMBER);
	const float SecondsLeft = (Action->GetPlayLength() - Anim.Montage_GetPosition(Action)) / PlayRate;
	return SecondsLeft > RTSTrenchModificationPrivate::OperatorBlendSeconds;
}

void ARTSTrenchModification::StopOperatorAnimations(UAnimInstance& Anim)
{
	FTrenchOperatorAnimationState& Animations = M_OperatorAnimations;
	if (IsValid(Animations.PlayingLoop))
	{
		Anim.Montage_Stop(RTSTrenchModificationPrivate::OperatorBlendSeconds, Animations.PlayingLoop);
	}
	if (IsValid(Animations.PlayingAction))
	{
		Anim.Montage_Stop(RTSTrenchModificationPrivate::OperatorBlendSeconds, Animations.PlayingAction);
	}
	Animations.PlayingLoop = nullptr;
	Animations.PlayingAction = nullptr;
}

#if RTS_WITH_MAP_TESTS
bool ARTSTrenchModification::MapTest_IsOperatorPosePlaying() const
{
	const UAnimInstance* Anim = GetOperatorAnimInstance();
	const UAnimMontage* Loop = M_OperatorAnimations.PlayingLoop;
	const bool bLoopIsPlaying = IsValid(Anim) && IsValid(Loop) && Anim->Montage_IsPlaying(Loop);
	return bLoopIsPlaying || MapTest_IsOperatorActionPlaying();
}

bool ARTSTrenchModification::MapTest_IsOperatorActionPlaying() const
{
	const UAnimInstance* Anim = GetOperatorAnimInstance();
	const UAnimMontage* Action = M_OperatorAnimations.PlayingAction;
	return IsValid(Anim) && IsValid(Action) && Anim->Montage_IsPlaying(Action);
}

bool ARTSTrenchModification::MapTest_GetDrawnBarrelWorldYaw(float& OutYaw) const
{
	const FName MuzzleSocket(TEXT("Muzzle"));
	const ACPPTurretsMaster* Gun = GetGun();
	if (not IsValid(Gun))
	{
		return false;
	}
	TArray<USkeletalMeshComponent*> GunMeshes;
	Gun->GetComponents<USkeletalMeshComponent>(GunMeshes);
	for (const USkeletalMeshComponent* GunMesh : GunMeshes)
	{
		if (not IsValid(GunMesh) || RTSTrenchModificationPrivate::GetIsGunCrewComponent(*GunMesh) ||
			not GunMesh->DoesSocketExist(MuzzleSocket))
		{
			continue;
		}
		const FVector Barrel = GunMesh->GetSocketLocation(MuzzleSocket) - GunMesh->GetComponentLocation();
		OutYaw = Barrel.GetSafeNormal2D().Rotation().Yaw;
		return true;
	}
	return false;
}

float ARTSTrenchModification::MapTest_GetOperatorOffPlaceCm() const
{
	constexpr float FarFromAnyPlaceCm = 100000.0f;
	const FTrenchModificationDefinition* Definition = GetDefinition();
	const ASquadUnit* Operator = M_Operator.Get();
	const UCapsuleComponent* OperatorCapsule = IsValid(Operator) ? Operator->GetCapsuleComponent() : nullptr;
	if (Definition == nullptr || not IsValid(OperatorCapsule))
	{
		return FarFromAnyPlaceCm;
	}
	const FVector Place(Definition->OperatorDistance, Definition->OperatorSideOffset, Definition->OperatorStepHeight);
	const FVector Feet = Operator->GetActorLocation() -
		FVector::UpVector * OperatorCapsule->GetScaledCapsuleHalfHeight();
	return FVector::Dist(Feet, GetOperatorFeetLocation(Place, GetGunWorldYaw()));
}
#endif

void ARTSTrenchModification::MoveOperatorWithGun(ASquadUnit& Operator, const float DeltaSeconds)
{
	const FTrenchModificationDefinition* Definition = GetDefinition();
	if (Definition == nullptr)
	{
		return;
	}
	constexpr float ScanAmplitudeDegrees = 18.0f;
	constexpr float ScanRadiansPerSecond = 0.6f;
	const float GunYaw = Definition->GetHasGun() ? GetGunWorldYaw() : M_Slot.FacingYaw +
		ScanAmplitudeDegrees * FMath::Sin(GetWorld()->GetTimeSeconds() * ScanRadiansPerSecond);
	if (not Definition->GetHasGun())
	{
		PillarMesh->SetWorldRotation(FRotator(0.0f, GunYaw, 0.0f));
	}
	if (not bM_OperatorFollowsGun)
	{
		bM_OperatorFollowsGun = true;
		// From where he stands now, so the walk around the post starts without a jump: on the trench floor, straight
		// behind the pivot by his own distance to it.
		const FVector ToPivot = M_Slot.PivotLocation - Operator.GetActorLocation();
		M_OperatorYaw = ToPivot.GetSafeNormal2D().IsNearlyZero() ? GunYaw : ToPivot.Rotation().Yaw;
		M_OperatorPlace = FVector(ToPivot.Size2D(), 0.0f, 0.0f);
	}
	M_OperatorYaw = FMath::FixedTurn(
		M_OperatorYaw, GunYaw, RTSTrenchModificationPrivate::OperatorWalkDegreesPerSecond * DeltaSeconds);
	// He steps to his place at the gun: behind or under it, beside its line, up on its duckboard.
	const FVector WantedPlace(
		Definition->OperatorDistance, Definition->OperatorSideOffset, Definition->OperatorStepHeight);
	M_OperatorPlace = FMath::VInterpConstantTo(
		M_OperatorPlace, WantedPlace, DeltaSeconds, RTSTrenchModificationPrivate::OperatorStepCmPerSecond);
	// Standing or ducked: under fire he stays down, and still at the gun.
	Operator.SetEmplacementOperatorPlace(GetOperatorFeetLocation(M_OperatorPlace, M_OperatorYaw), M_OperatorYaw);
}

FVector ARTSTrenchModification::GetOperatorFeetLocation(const FVector& Place, const float Yaw) const
{
	const FRotator LookRotation(0.0f, Yaw, 0.0f);
	const FVector LeftOfBarrel = -FRotationMatrix(LookRotation).GetUnitAxis(EAxis::Y);
	FVector FeetLocation = M_Slot.PivotLocation - LookRotation.Vector() * Place.X + LeftOfBarrel * Place.Y;
	FeetLocation.Z = M_Slot.OperatorSocketLocation.Z + Place.Z;
	return FeetLocation;
}

void ARTSTrenchModification::StopMovingOperator(ASquadUnit& Operator)
{
	if (not bM_OperatorFollowsGun)
	{
		return;
	}
	bM_OperatorFollowsGun = false;
	const UCapsuleComponent* OperatorCapsule = Operator.GetCapsuleComponent();
	if (not IsValid(OperatorCapsule) || not Operator.GetIsHoldingCoverSocketAt(M_Slot.OperatorSocketLocation))
	{
		// He left the socket or fell at the gun: whatever took him from it places him.
		return;
	}
	// Still on the socket but no longer the crew: back where the cover logic expects him, looking over his wall.
	constexpr float HalfTurnDegrees = 180.0f;
	Operator.SetActorLocationAndRotation(
		M_Slot.OperatorSocketLocation + FVector::UpVector * OperatorCapsule->GetScaledCapsuleHalfHeight(),
		FRotator(0.0f, M_Slot.FacingYaw + HalfTurnDegrees, 0.0f),
		false,
		nullptr,
		ETeleportType::TeleportPhysics);
}
void ARTSTrenchModification::SetIsGivingVision(const bool bGiveVision)
{
	// Silent: only an observation post of the human has a vision component.
	if (not IsValid(M_VisionComponent) || bM_IsGivingVision == bGiveVision)
	{
		return;
	}
	bM_IsGivingVision = bGiveVision;
	if (not bGiveVision)
	{
		M_VisionComponent->StopFowParticipation();
		return;
	}
	constexpr bool bStartImmediately = true;
	M_VisionComponent->SetMatchVisionOwner(M_OwningPlayer);
	M_VisionComponent->StartFow(EFowBehaviour::Fow_Active, bStartImmediately);
}

bool ARTSTrenchModification::NetCopy_ShowOperator(ASquadUnit& Soldier, const bool bOnGun)
{
	// He stands within a step of his gun; the next gun of a trench is at least a trench piece away.
	constexpr double MaxGunDistance = 300.0;
	double Best = FMath::Square(MaxGunDistance);
	ARTSTrenchModification* Nearest = nullptr;
	for (TActorIterator<ARTSTrenchModification> It(Soldier.GetWorld()); It; ++It)
	{
		if (It->M_Operator.Get() == &Soldier)
		{
			It->NetCopy_EndOperator();
		}
		const double Distance = FVector::DistSquared2D(It->GetActorLocation(), Soldier.GetActorLocation());
		if (bOnGun && Distance < Best && It->M_OwningPlayer == Soldier.GetOwningPlayer() && IsValid(It->GetGun()))
		{
			Best = Distance;
			Nearest = *It;
		}
	}
	if (Nearest)
	{
		Nearest->NetCopy_StartOperator(Soldier);
	}
	return Nearest != nullptr;
}

void ARTSTrenchModification::NetCopy_StartOperator(ASquadUnit& Soldier)
{
	NetCopy_EndOperator();
	const auto* const Definition = GetDefinition();
	if (not Definition)
	{
		return;
	}
	if (not IsValid(M_OperatorAnimations.IdleLoop))
	{
		LoadOperatorAnimations(*Definition);
	}
	M_Operator = &Soldier;
	bM_OperatorActive = true;
	NetCopy_KeepOperatorPose();
	// A copy does not tick, and the loop starts again after every shot and reload.
	constexpr float PoseSeconds = 0.2f;
	GetWorldTimerManager().SetTimer(M_NetOperatorTimer, this, &ARTSTrenchModification::NetCopy_KeepOperatorPose,
	                                PoseSeconds, true);
}

void ARTSTrenchModification::NetCopy_KeepOperatorPose()
{
	ASquadUnit* const Operator = M_Operator.Get();
	if (not IsValid(Operator) || not Operator->IsUnitAlive())
	{
		NetCopy_EndOperator();
		return;
	}
	UpdateOperatorPose(*Operator, true);
}

void ARTSTrenchModification::NetCopy_EndOperator()
{
	GetWorldTimerManager().ClearTimer(M_NetOperatorTimer);
	ASquadUnit* const Operator = M_Operator.Get();
	M_Operator.Reset();
	bM_OperatorActive = false;
	if (IsValid(Operator))
	{
		UpdateOperatorPose(*Operator, false);
	}
}

void ARTSTrenchModification::NetCopy_ReadPosition(const uint32 ParentId, FRTSNetRuntimeActorState& State) const
{
	const auto* const Trench = M_Trench.Get();
	if (not Trench || bM_IsPreview || not GetDefinition())
	{
		return;
	}
	FRTSNetPositionLink Link;
	Link.Line = ParentId;
	for (int32 Index = 0; Index < Trench->GetPieceCount(); ++Index)
	{
		if (Trench->GetModificationOfPiece(Index) == this)
		{
			Link.Piece = Index;
			break;
		}
	}
	if (Link.Piece == INDEX_NONE)
	{
		return;
	}
	State.OwningPlayer = static_cast<uint8>(M_OwningPlayer);
	State.Status = static_cast<uint8>(M_Type);
	if (M_OwningPlayer == FRTSMatchSlots::Guest)
	{
		for (const auto& Cost : M_PaidCost)
		{
			Link.Paid.Add(static_cast<uint8>(Cost.Key), FMath::Max(0, Cost.Value));
		}
	}
	Link.Write(State.Extra);
}

void ARTSTrenchModification::NetCopy_Unlink()
{
	if (ARTSFieldTrench* Trench = M_Trench.Get())
	{
		Trench->NetCopy_UnlinkPosition(*this);
	}
	M_Trench.Reset();
}

bool ARTSTrenchModification::NetCopy_ShowPosition(const FRTSNetRuntimeActorApplyContext& Context,
                                                  const FRTSNetRuntimeActorState& State)
{
	const auto Type = static_cast<EBuildingExpansionType>(State.Status);
	const auto* const Definition = TrenchModifications::FindDefinition(Type);
	FRTSNetPositionLink Link;
	if (not Definition || not Link.Read(State.Extra) || not FRTSNetHostDrivenCopy::GetIsCopy(*this)
		|| not GetIsValidPillarMesh())
	{
		return false;
	}
	M_OwningPlayer = State.OwningPlayer;
	M_Slot.PivotLocation = GetActorLocation();
	M_Slot.FacingYaw = GetActorRotation().Yaw;
	M_PaidCost.Reset();
	for (const auto& Cost : Link.Paid)
	{
		M_PaidCost.Add(static_cast<ERTSResourceType>(Cost.Key), Cost.Value);
	}
	if (M_Type == EBuildingExpansionType::BXT_Invalid)
	{
		// Owner and facing must already be set when the child begins play. No vision or operator search.
		M_Type = Type;
		InitPillar(*Definition);
		InitGun(*Definition);
		// A copy does not tick, so it repeats the hiding that Tick does on the host by timer.
		GetWorldTimerManager().SetTimerForNextTick(this, &ARTSTrenchModification::HideGunCrew);
	}
	if (M_Type != Type || not PillarMesh->GetStaticMesh() || (Definition->GetHasGun() && not IsValid(GetGun())))
	{
		return false;
	}
	NetCopy_Unlink();
	if (not Link.Line)
	{
		return true;
	}
	auto* const Trench = Context.FindCopy ? Cast<ARTSFieldTrench>(Context.FindCopy(Link.Line)) : nullptr;
	if (not IsValid(Trench) || not Trench->NetCopy_LinkPosition(Link.Piece, *this))
	{
		return false;
	}
	M_Trench = Trench;
	return true;
}

bool ARTSTrenchModification::GetIsValidPillarMesh() const
{
	if (IsValid(PillarMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "PillarMesh", "GetIsValidPillarMesh", this);
	return false;
}
