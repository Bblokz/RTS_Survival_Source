// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ChargeLayerAimAbilityComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "RTS_Survival/Environment/ImpactDecals/LandscapeImpactDecalSubsystem.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/ChargeLayer/ChargeLayerRules.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/AssaultTank/AssaultTank.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"

namespace ChargeLayerConstants
{
	// Used when a clip is missing.
	constexpr float FallbackStepSeconds = 1.f;
	constexpr float ApproachCheckSeconds = 0.5f;
	constexpr float StandingSpeed = 15.f;
	// Longer than the pause between a move order and the first metre.
	constexpr float StuckAfterSeconds = 3.f;
	constexpr float FacingCheckSeconds = 0.1f;
	constexpr float LongestTurnSeconds = 12.f;
	// The way ahead is felt at this height, above kerbs and rubble, with a ball as wide as the charge.
	constexpr float FeelerHeight = 130.f;
	constexpr float FeelerRadius = 45.f;
	constexpr int32 MostSoldiersInTheWay = 8;
	// The damage of a blast arrives some frames later and is lost when its actor has gone by then.
	constexpr float SecondsKeptAfterBlast = 5.f;
	constexpr float PercentPerShare = 100.f;
}

UChargeLayerAimAbilityComponent::UChargeLayerAimAbilityComponent()
	: UAimAbilityComponent()
{
	M_AimAbilitySettings.AimAbilityType = EAimAbilityType::LayHeavyCharge;
	M_AimAbilitySettings.AimAssistType = EPlayerAimAbilityTypes::LargeCrosshair;
	M_AimAbilitySettings.Cooldown = 240;
	// Drives to 86 percent of PlaceRange, which is where the arms reach the ground.
	M_AimAbilitySettings.RangePercentage = 14;

	FGrenadeComponentSettings& Blast = M_ChargeSettings.Blast;
	Blast.GrenadeAbility = EGrenadeAbilityType::BreachCharge;
	Blast.FuseSecondsAfterLanding = 8.f;
	Blast.Damage = 900.f;
	Blast.AoeRange = 900.f;
	Blast.AoeDamageExponentReduction = 1.f;
	Blast.FullArmorPen = 120.f;
	Blast.MaxArmorPen = 120.f;
}

float UChargeLayerAimAbilityComponent::GetAimAbilityRadius() const
{
	return M_ChargeSettings.Blast.AoeRange;
}

// ------------------------------------------------------------------------------------------------ setup

void UChargeLayerAimAbilityComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Tank = Cast<ATrackedTankMaster>(GetOwner());
	if (not GetIsValidTank())
	{
		return;
	}
	BeginPlay_FindGear();
	if (FRTSNetRole::GetIsConnectedClient(*M_Tank))
	{
		M_Tank->OnDeployedPartsChanged.AddUObject(this, &UChargeLayerAimAbilityComponent::NetCopy_OnDeployedPartsChanged);
		NetCopy_OnDeployedPartsChanged();
		return;
	}
	M_Tank->OnUnitDies.AddUObject(this, &UChargeLayerAimAbilityComponent::OnVehicleDies);
}

void UChargeLayerAimAbilityComponent::BeginPlay_FindGear()
{
	M_Gear = M_Tank->FindComponentByTag<USkeletalMeshComponent>(M_ChargeSettings.GearComponentTag);
	if (not M_Gear.IsValid() || not IsValid(M_ChargeSettings.Blast.GrenadeMesh))
	{
		RTSFunctionLibrary::ReportError("Charge layer on " + GetNameSafe(GetOwner()) + " needs a skeletal mesh with tag "
			+ M_ChargeSettings.GearComponentTag.ToString() + " and a mesh for the charge on the ground.");
	}
}

void UChargeLayerAimAbilityComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearDerivedTimers();
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ReloadTimerHandle);
	}
	if (M_Tank.IsValid())
	{
		M_Tank->OnUnitDies.RemoveAll(this);
		M_Tank->OnDeployedPartsChanged.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool UChargeLayerAimAbilityComponent::GetIsValidTank() const
{
	if (M_Tank.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_Tank (the owner must be a tracked vehicle)", "UChargeLayerAimAbilityComponent::GetIsValidTank",
		GetOwner());
	return false;
}

bool UChargeLayerAimAbilityComponent::GetUsesWeaponBehaviour() const
{
	return false;
}

bool UChargeLayerAimAbilityComponent::GetAbilityMaxRange(float& OutMaxRange) const
{
	OutMaxRange = M_ChargeSettings.PlaceRange;
	return OutMaxRange > 0.f && M_Tank.IsValid();
}

bool UChargeLayerAimAbilityComponent::GetStartsCooldownWhenFinished() const
{
	return bM_HasPlacedCharge;
}

// ------------------------------------------------------------------------------------------------ driving there

void UChargeLayerAimAbilityComponent::RequestMoveToLocation(const FVector& MoveToLocation)
{
	bM_HasPlacedCharge = false;
	UWorld* const World = GetWorld();
	if (not IsValid(World) || not GetIsValidTank())
	{
		return;
	}
	M_ApproachStandStill = FVehicleStandStill();
	World->GetTimerManager().SetTimer(M_ApproachTimerHandle, this, &UChargeLayerAimAbilityComponent::CheckApproach,
	                                  ChargeLayerConstants::ApproachCheckSeconds, true);
	// The rights to steer the vehicle belong to the base class of all tanks.
	ATankMaster* const Tank = M_Tank.Get();
	if (not Tank->GetIsValidAIController())
	{
		return;
	}
	const bool bHasNavCollision = Tank->GetIsValidRTSNavCollision();
	if (bHasNavCollision)
	{
		Tank->RTSNavCollision->EnableAffectNavmesh(false);
	}
	if (not Tank->GetAIController()->MoveToLocationWithGoalAcceptance(MoveToLocation) && bHasNavCollision)
	{
		Tank->RTSNavCollision->EnableAffectNavmesh(true);
	}
}

void UChargeLayerAimAbilityComponent::StopMovementForAbility()
{
	ATankMaster* const Tank = M_Tank.Get();
	if (not IsValid(Tank) || not Tank->GetIsValidAIController())
	{
		return;
	}
	Tank->GetAIController()->StopMovement();
	if (Tank->GetIsValidRTSNavCollision())
	{
		Tank->RTSNavCollision->EnableAffectNavmesh(true);
	}
}

void UChargeLayerAimAbilityComponent::CheckApproach()
{
	using namespace ChargeLayerConstants;
	if (not M_Tank.IsValid()
		|| M_ApproachStandStill.Update(*M_Tank, ApproachCheckSeconds, StandingSpeed) < StuckAfterSeconds)
	{
		return;
	}
	StopMovementForAbility();
	ClearDerivedTimers();
	const FVector Target = GetAbilityTargetLocation();
	const float Distance = static_cast<float>(FVector::Dist2D(M_Tank->GetActorLocation(), Target));
	if (ChargeLayerRules::GetMayLayFromHere(Distance, M_ChargeSettings.Blast.AoeRange))
	{
		HandleAbilityInRange(Target);
		return;
	}
	HandleBehaviourDurationFinished(true);
}

// ------------------------------------------------------------------------------------------------ laying

void UChargeLayerAimAbilityComponent::ExecuteAbilityInRange(const FVector& TargetLocation)
{
	bM_HasPlacedCharge = false;
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	UWorld* const World = GetWorld();
	if (not bM_IsLoaded || not GetIsValidTank() || not IsValid(World))
	{
		HandleBehaviourDurationFinished(true);
		return;
	}
	SetIsHullTurnReserved(true);
	const FVector ToTarget = TargetLocation - M_Tank->GetActorLocation();
	if (ChargeLayerRules::GetIsFacing(M_Tank->GetActorRotation().Yaw, FVector2D(ToTarget)))
	{
		LowerArms();
		return;
	}
	bM_IsTurning = true;
	M_SecondsTurning = 0.f;
	constexpr bool bIsQueueCommand = false;
	static_cast<ATankMaster*>(M_Tank.Get())->ExecuteRotateTowardsCommand(
		FRotator(0.f, ToTarget.Rotation().Yaw, 0.f), bIsQueueCommand);
	World->GetTimerManager().SetTimer(M_StepTimerHandle, this, &UChargeLayerAimAbilityComponent::CheckFacing,
	                                  ChargeLayerConstants::FacingCheckSeconds, true);
}

void UChargeLayerAimAbilityComponent::CheckFacing()
{
	using namespace ChargeLayerConstants;
	if (not M_Tank.IsValid())
	{
		return;
	}
	const FVector ToTarget = GetAbilityTargetLocation() - M_Tank->GetActorLocation();
	if (ChargeLayerRules::GetIsFacing(M_Tank->GetActorRotation().Yaw, FVector2D(ToTarget)))
	{
		ClearDerivedTimers();
		StopTurning();
		LowerArms();
		return;
	}
	M_SecondsTurning += FacingCheckSeconds;
	if (M_SecondsTurning > LongestTurnSeconds)
	{
		// No room to turn: the charge stays on the arms and the next order can start.
		HandleBehaviourDurationFinished(true);
	}
}

void UChargeLayerAimAbilityComponent::StopTurning()
{
	if (not bM_IsTurning || not M_Tank.IsValid())
	{
		return;
	}
	bM_IsTurning = false;
	static_cast<ATankMaster*>(M_Tank.Get())->TerminateRotateTowardsCommand();
}

void UChargeLayerAimAbilityComponent::SetIsHullTurnReserved(const bool bIsReserved) const
{
	// Only assault guns turn their hull for a gun; other vehicles have nothing to reserve.
	if (AAssaultTank* const AssaultTank = Cast<AAssaultTank>(M_Tank.Get()))
	{
		AssaultTank->SetIsHullTurnReserved(bIsReserved);
	}
}

void UChargeLayerAimAbilityComponent::LowerArms()
{
	if (not FindPlace().IsSet())
	{
		HandleBehaviourDurationFinished(true);
		return;
	}
	bM_AreArmsOut = true;
	bM_AreArmsDown = false;
	StartStepTimer(PlayStep(EChargeLayerStep::LoweringArms), &UChargeLayerAimAbilityComponent::OnArmsLowered);
}

void UChargeLayerAimAbilityComponent::OnArmsLowered()
{
	bM_AreArmsDown = true;
	StartStepTimer(PlayStep(EChargeLayerStep::SettingDown), &UChargeLayerAimAbilityComponent::OnChargeOnGround);
}

void UChargeLayerAimAbilityComponent::OnChargeOnGround()
{
	// Asked again: a wall may have been built in front meanwhile.
	const TOptional<FVector> Place = FindPlace();
	if (Place.IsSet())
	{
		PlaceCharge(Place.GetValue());
		BackAway();
	}
	HandleBehaviourDurationFinished(true);
}

void UChargeLayerAimAbilityComponent::StartStepTimer(const float Seconds,
                                                     void (UChargeLayerAimAbilityComponent::*Next)())
{
	if (UWorld* const World = GetWorld())
	{
		constexpr bool bLoops = false;
		World->GetTimerManager().SetTimer(M_StepTimerHandle, this, Next, FMath::Max(Seconds, 0.05f), bLoops);
	}
}

TOptional<FVector> UChargeLayerAimAbilityComponent::FindPlace() const
{
	using namespace ChargeLayerConstants;
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not M_Tank.IsValid())
	{
		return {};
	}
	const FTransform VehicleTransform = M_Tank->GetActorTransform();
	const FVector Middle = VehicleTransform.GetLocation();
	const FVector Wanted = VehicleTransform.TransformPosition(M_ChargeSettings.PlaceOffset);
	const FVector Up = FVector::UpVector * FeelerHeight;
	const float WantedDistance = static_cast<float>(FVector::Dist(Middle, Wanted));
	const TOptional<float> Distance = ChargeLayerRules::GetPlaceDistance(
		WantedDistance, GetFreeDistanceAhead(Middle + Up, Wanted + Up), M_ChargeSettings.LeastPlaceDistance);
	if (not Distance.IsSet())
	{
		return {};
	}
	const FVector Place = Middle + (Wanted - Middle).GetSafeNormal() * Distance.GetValue();
	FHitResult Ground;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(ChargeLayerGround), false, M_Tank.Get());
	const bool bHasGround = World->LineTraceSingleByObjectType(
		Ground, Place + Up, Place - Up * 2.f, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	return bHasGround ? FVector(Ground.ImpactPoint) : Place;
}

float UChargeLayerAimAbilityComponent::GetFreeDistanceAhead(const FVector& Start, const FVector& End) const
{
	using namespace ChargeLayerConstants;
	const float FullDistance = static_cast<float>(FVector::Dist(Start, End));
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ChargeLayerWayAhead), false, M_Tank.Get());
	TArray<AActor*> Carried;
	constexpr bool bResetArray = true;
	constexpr bool bRecursively = true;
	M_Tank->GetAttachedActors(Carried, bResetArray, bRecursively);
	Params.AddIgnoredActors(Carried);
	const FCollisionShape Feeler = FCollisionShape::MakeSphere(FeelerRadius);
	for (int32 Attempt = 0; Attempt <= MostSoldiersInTheWay; ++Attempt)
	{
		FHitResult Hit;
		if (not GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility, Feeler, Params))
		{
			return FullDistance;
		}
		// Soldiers step aside; only walls, wrecks and vehicles are in the way.
		const ACharacter* const Soldier = Cast<ACharacter>(Hit.GetActor());
		if (not IsValid(Soldier))
		{
			return Hit.Distance;
		}
		Params.AddIgnoredActor(Soldier);
	}
	return FullDistance;
}

void UChargeLayerAimAbilityComponent::PlaceCharge(const FVector& Place)
{
	bM_HasPlacedCharge = true;
	bM_AreArmsOut = false;
	auto* const Host = FRTSPlayerStates::NetworkWorlds ? FRTSNetHostEvents::Find(GetWorld()) : nullptr;
	const uint16 ShotId = Host && FRTSNetFeedback::Allowed(GetOwner()) ? Host->NextShot() : static_cast<uint16>(0);
	SetIsLoaded(false);
	SpawnCharge(Place, M_ChargeSettings.Blast.FuseSecondsAfterLanding, 1.f, ShotId);
	if (ShotId)
	{
		NoteStep(EChargeLayerStep::ChargePlaced, ShotId, Place);
	}
	// The arms go back while the vehicle already drives.
	PlayStep(EChargeLayerStep::RaisingEmptyArms);
	if (UWorld* const World = GetWorld())
	{
		constexpr bool bLoops = false;
		World->GetTimerManager().SetTimer(M_ReloadTimerHandle, this, &UChargeLayerAimAbilityComponent::OnReloaded,
		                                  FMath::Max(M_AimAbilitySettings.Cooldown, 1), bLoops);
	}
}

int32 UChargeLayerAimAbilityComponent::GetOwningPlayer() const
{
	const URTSComponent* const RTSComponent = M_Tank.IsValid() ? M_Tank->GetRTSComponent() : nullptr;
	return IsValid(RTSComponent) ? RTSComponent->GetOwningPlayer() : INDEX_NONE;
}

FGrenadeComponentSettings UChargeLayerAimAbilityComponent::MakeBlastSettings(const float FuseSeconds,
                                                                             const float DamageShare) const
{
	FGrenadeComponentSettings Settings = M_ChargeSettings.Blast;
	// The type stands for the rules: a countdown, a shock wave and no losses on the own side.
	Settings.GrenadeAbility = EGrenadeAbilityType::BreachCharge;
	Settings.FuseSecondsAfterLanding = FuseSeconds;
	Settings.Damage *= DamageShare;
	Settings.InfantryShockRadius = M_ChargeSettings.ShockRadius;
	Settings.InfantryThrowScale = M_ChargeSettings.InfantryThrowScale;
	return Settings;
}

void UChargeLayerAimAbilityComponent::SpawnCharge(const FVector& Location, const float FuseSeconds,
                                                  const float DamageShare, const uint16 ShotId) const
{
	UWorld* const World = GetWorld();
	const int32 OwningPlayer = GetOwningPlayer();
	if (not IsValid(World) || OwningPlayer == INDEX_NONE)
	{
		return;
	}
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FRotator Yaw(0.f, GetOwner()->GetActorRotation().Yaw, 0.f);
	AGrenadeActor* const Charge = World->SpawnActor<AGrenadeActor>(AGrenadeActor::StaticClass(), Location, Yaw, Parameters);
	if (not IsValid(Charge))
	{
		RTSFunctionLibrary::ReportError("Charge layer could not spawn its charge for " + GetNameSafe(GetOwner()));
		return;
	}
	if (ShotId)
	{
		Charge->M_NetVehicle = GetOwner();
		Charge->M_NetThrowId = ShotId;
	}
	const float Calibre = M_ChargeSettings.CraterCalibreMm;
	if (Calibre > 0.f)
	{
		Charge->OnGrenadeExploded.AddLambda([Calibre](AGrenadeActor* Grenade, const FVector& At)
		{
			ULandscapeImpactDecalSubsystem::RequestImpactDecalBelowExplosion(Grenade, Calibre, At);
		});
	}
	const FGrenadeComponentSettings Settings = MakeBlastSettings(FuseSeconds, DamageShare);
	// Not ReleaseFromPool: that destroys the actor in the frame of the blast, before its damage arrives.
	Charge->SetLifeSpan(FuseSeconds + ChargeLayerConstants::SecondsKeptAfterBlast);
	Charge->ThrowAndExplode(Settings, Location, Location, OwningPlayer, Settings.GrenadeMesh);
}

void UChargeLayerAimAbilityComponent::BackAway() const
{
	const UCommandData* const Commands = M_Tank.IsValid() ? M_Tank->GetIsValidCommandData() : nullptr;
	// The player's next drive order already takes the vehicle away.
	if (M_ChargeSettings.BackAwayDistance <= 0.f || not IsValid(Commands)
		|| Commands->GetHasQueuedMovementCommandAfterActive())
	{
		return;
	}
	const FVector Behind =
		M_Tank->GetActorLocation() - M_Tank->GetActorForwardVector() * M_ChargeSettings.BackAwayDistance;
	// Queued behind the running ability, which ends right after this.
	constexpr bool bSetUnitToIdle = false;
	(void)M_Tank->ReverseUnitToLocation(Behind, bSetUnitToIdle);
}

void UChargeLayerAimAbilityComponent::OnReloaded()
{
	SetIsLoaded(true);
}

// ------------------------------------------------------------------------------------------------ ending

void UChargeLayerAimAbilityComponent::OnAbilityInRangeFinished()
{
	StopTurning();
	SetIsHullTurnReserved(false);
	if (not bM_AreArmsOut)
	{
		return;
	}
	// Called back while the arms were moving: the charge stays on them.
	bM_AreArmsOut = false;
	PlayStep(EChargeLayerStep::RaisingLoadedArms, ChargeLayerRules::GetRaiseStartShare(GetLoweredShare()));
}

void UChargeLayerAimAbilityComponent::ClearDerivedTimers()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_StepTimerHandle);
		World->GetTimerManager().ClearTimer(M_ApproachTimerHandle);
	}
}

void UChargeLayerAimAbilityComponent::OnVehicleDies()
{
	ClearDerivedTimers();
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ReloadTimerHandle);
	}
	if (not bM_IsLoaded || M_ChargeSettings.DestroyedWhileLoadedShare <= 0.f || not M_Tank.IsValid())
	{
		return;
	}
	bM_IsLoaded = false;
	const FVector Location = M_Tank->GetActorLocation();
	NoteStep(EChargeLayerStep::ChargeBlewUpOnArms, 0, Location);
	constexpr float NoFuse = 0.f;
	constexpr uint16 NoShotId = 0;
	SpawnCharge(Location, NoFuse, M_ChargeSettings.DestroyedWhileLoadedShare, NoShotId);
}

// ------------------------------------------------------------------------------------------------ looks

void UChargeLayerAimAbilityComponent::SetIsLoaded(const bool bIsLoaded)
{
	bM_IsLoaded = bIsLoaded;
	ShowCarriedCharge(bIsLoaded);
	if (M_Tank.IsValid())
	{
		M_Tank->SetDeployedPart(DeployedPartChannels::External, not bIsLoaded);
	}
}

void UChargeLayerAimAbilityComponent::NetCopy_OnDeployedPartsChanged()
{
	const bool bIsLoaded = M_Tank.IsValid() && not M_Tank->GetIsPartDeployed(DeployedPartChannels::External);
	if (bIsLoaded == bM_IsLoaded)
	{
		return;
	}
	bM_IsLoaded = bIsLoaded;
	ShowCarriedCharge(bIsLoaded);
}

void UChargeLayerAimAbilityComponent::ShowCarriedCharge(const bool bIsVisible) const
{
	if (not M_Gear.IsValid())
	{
		return;
	}
	if (not bIsVisible)
	{
		M_Gear->HideBoneByName(M_ChargeSettings.ChargeBone, PBO_None);
		return;
	}
	M_Gear->UnHideBoneByName(M_ChargeSettings.ChargeBone);
	if (IsValid(M_ChargeSettings.StowedAnim))
	{
		constexpr bool bLoops = false;
		M_Gear->PlayAnimation(M_ChargeSettings.StowedAnim, bLoops);
	}
}

UAnimSequence* UChargeLayerAimAbilityComponent::GetClip(const EChargeLayerStep Step) const
{
	switch (Step)
	{
	case EChargeLayerStep::LoweringArms: return M_ChargeSettings.LowerAnim;
	case EChargeLayerStep::SettingDown: return M_ChargeSettings.SetDownAnim;
	case EChargeLayerStep::RaisingEmptyArms: return M_ChargeSettings.RaiseEmptyAnim;
	case EChargeLayerStep::RaisingLoadedArms: return M_ChargeSettings.RaiseLoadedAnim;
	default: return nullptr;
	}
}

float UChargeLayerAimAbilityComponent::GetLoweredShare() const
{
	const UAnimSequence* const LowerAnim = M_ChargeSettings.LowerAnim;
	if (bM_AreArmsDown || not IsValid(LowerAnim) || not M_Gear.IsValid())
	{
		return 1.f;
	}
	return M_Gear->GetPosition() / FMath::Max(LowerAnim->GetPlayLength(), UE_KINDA_SMALL_NUMBER);
}

float UChargeLayerAimAbilityComponent::PlayStep(const EChargeLayerStep Step, const float StartShare) const
{
	NoteStep(Step, FMath::RoundToInt(StartShare * ChargeLayerConstants::PercentPerShare), {});
	constexpr float NotLate = 0.f;
	return PlayClip(Step, StartShare, NotLate);
}

float UChargeLayerAimAbilityComponent::PlayClip(const EChargeLayerStep Step, const float StartShare,
                                                const float LateSeconds) const
{
	UAnimSequence* const Clip = GetClip(Step);
	if (not IsValid(Clip) || not M_Gear.IsValid())
	{
		return ChargeLayerConstants::FallbackStepSeconds;
	}
	const float Length = Clip->GetPlayLength();
	const float Start = FMath::Clamp(Length * StartShare + LateSeconds, 0.f, Length);
	constexpr bool bLoops = false;
	constexpr bool bFiresNotifies = false;
	M_Gear->PlayAnimation(Clip, bLoops);
	M_Gear->SetPosition(Start, bFiresNotifies);
	return Length - Start;
}

// ------------------------------------------------------------------------------------------------ networked match

void UChargeLayerAimAbilityComponent::NoteStep(const EChargeLayerStep Step, const int32 Amount,
                                               const TOptional<FVector>& Point) const
{
	if (not IsValid(GetOwner()))
	{
		return;
	}
	FRTSNetCue Cue;
	Cue.Kind = ERTSNetCue::ChargeLayerStep;
	Cue.Param = static_cast<uint8>(Step);
	Cue.Amount = Amount;
	Cue.Point = Point;
	FRTSNetCues::Note(*GetOwner(), Cue, ERTSNetCueAudience::Seers);
}

void UChargeLayerAimAbilityComponent::NetCopy_PlayStep(const FRTSNetCuePlayArgs& Args)
{
	const auto* const Layer =
		IsValid(Args.Target) ? Args.Target->FindComponentByClass<UChargeLayerAimAbilityComponent>() : nullptr;
	if (not IsValid(Layer) || Args.bEndStateOnly)
	{
		return;
	}
	const EChargeLayerStep Step = static_cast<EChargeLayerStep>(Args.Cue.Param);
	switch (Step)
	{
	case EChargeLayerStep::ChargePlaced:
		Layer->ShowCarriedCharge(false);
		Layer->NetCopy_ShowCharge(Args, false);
		return;
	case EChargeLayerStep::ChargeBlewUpOnArms:
		Layer->NetCopy_ShowCharge(Args, true);
		return;
	default:
		(void)Layer->PlayClip(Step, Args.Cue.Amount / ChargeLayerConstants::PercentPerShare, Args.LateSeconds);
	}
}

void UChargeLayerAimAbilityComponent::NetCopy_ShowCharge(const FRTSNetCuePlayArgs& Args, const bool bExplodesNow) const
{
	if (not Args.Cue.Point.IsSet() || (not bExplodesNow && (Args.Cue.Amount <= 0 || Args.Cue.Amount > MAX_uint16)))
	{
		return;
	}
	const FVector Place = Args.Cue.Point.GetValue();
	const FRotator Yaw(0.f, Args.Target->GetActorRotation().Yaw, 0.f);
	AGrenadeActor* const Charge = Args.World.SpawnActor<AGrenadeActor>(Place, Yaw);
	if (not IsValid(Charge))
	{
		return;
	}
	constexpr float FullDamage = 1.f;
	Charge->M_ThrowSettings = MakeBlastSettings(M_ChargeSettings.Blast.FuseSecondsAfterLanding, FullDamage);
	Charge->M_ThrowOwningPlayer = GetOwningPlayer();
	Charge->M_EndLocation = Place;
	if (bExplodesNow)
	{
		Charge->CacheEffectData(Charge->M_ThrowSettings);
		Charge->NetCopy_Impact(Place);
	}
	else
	{
		// Counts down like the host's charge; the host tells when it explodes.
		Charge->M_NetThrowId = static_cast<uint16>(Args.Cue.Amount);
		Charge->NetCopy_Release(Args.LateSeconds);
	}
	Charge->ReleaseFromPool();
}

namespace ChargeLayerReplay
{
	const bool Registered = []()
	{
		FRTSNetCues::Register(ERTSNetCue::ChargeLayerStep, UChargeLayerAimAbilityComponent::NetCopy_PlayStep);
		return true;
	}();
}
