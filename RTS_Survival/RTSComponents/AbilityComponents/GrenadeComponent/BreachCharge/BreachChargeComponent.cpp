// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BreachChargeComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/AOE/BlastThrow/RTSBlastThrowSubsystem.h"
#include "RTS_Survival/Weapons/Projectile/HEShellKnockdown/HEShellKnockdown.h"

UBreachChargeComponent::UBreachChargeComponent()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(
		TEXT("/Game/RTS_Survival/Meshes/Weapons/Mines/SM_PMD6APMine.SM_PMD6APMine"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Effect(
		TEXT("/Game/RTS_Survival/ImpactSfxVfx/2MediumCalibre/Air_Default/NS_MediumCaliber_HighExplosive_DefaultImpact.NS_MediumCaliber_HighExplosive_DefaultImpact"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Sound(
		TEXT("/Game/RTS_Survival/Sounds/Explosions/Grenades/LargeGrenade/Cue_Grenade_large.Cue_Grenade_large"));
	ChargeSettings.ChargeMesh = Mesh.Object;
	ChargeSettings.ExplosionEffect = Effect.Object;
	ChargeSettings.ExplosionSound = Sound.Object;
	M_Settings.GrenadeAbility = EGrenadeAbilityType::BreachCharge;
}

FUnitAbilityEntry UBreachChargeComponent::MakeAbilityEntry() const
{
	FUnitAbilityEntry Entry;
	Entry.AbilityId = EAbilityID::IdThrowGrenade;
	Entry.CustomType = static_cast<int32>(EGrenadeAbilityType::BreachCharge);
	Entry.CooldownDuration = ChargeSettings.CooldownSeconds;
	return Entry;
}

void UBreachChargeComponent::Init(ASquadController* SquadController)
{
	// Copy the Blueprint settings before the squad data callback can publish the card.
	M_Settings = FGrenadeComponentSettings();
	M_Settings.GrenadeAbility = EGrenadeAbilityType::BreachCharge;
	M_Settings.PreferredIndex = ChargeSettings.PreferredAbilityIndex;
	M_Settings.Cooldown = ChargeSettings.CooldownSeconds;
	M_Settings.FuseSecondsAfterLanding = ChargeSettings.CountdownSeconds;
	M_Settings.ThrowRange = ChargeSettings.PlacementRange;
	M_Settings.Damage = ChargeSettings.Damage;
	M_Settings.AoeRange = ChargeSettings.DamageRadius;
	M_Settings.AoeDamageExponentReduction = ChargeSettings.DamageFalloffExponent;
	M_Settings.FullArmorPen = ChargeSettings.ArmorPenetration;
	M_Settings.MaxArmorPen = ChargeSettings.ArmorPenetration;
	M_Settings.InfantryShockRadius = ChargeSettings.ShockRadius;
	M_Settings.InfantryThrowScale = ChargeSettings.InfantryThrowScale;
	M_Settings.GrenadeMesh = ChargeSettings.ChargeMesh;
	M_Settings.ExplosionEffect = ChargeSettings.ExplosionEffect;
	M_Settings.ExplosionSound = ChargeSettings.ExplosionSound;
	M_Settings.ExplosionEffectScale = FVector(ChargeSettings.ExplosionEffectScale);
	Super::Init(SquadController);
}

bool UGrenadeComponent::HasPlanterAt(const FVector& Target) const
{
	if (not GetIsValidSquadController())
	{
		return false;
	}
	for (ASquadUnit* Soldier : M_SquadController->GetSquadUnitsChecked())
	{
		if (IsValid(Soldier) && Soldier->IsUnitAlive() && not Soldier->IsHidden() &&
			FVector::DistSquared(Soldier->GetActorLocation(), Target) <= FMath::Square(M_Settings.ThrowRange))
		{
			return true;
		}
	}
	return false;
}

namespace BreachChargePlacement
{
	bool IsSquadApproaching(ASquadController& Squad)
	{
		for (ASquadUnit* Soldier : Squad.GetSquadUnitsChecked())
		{
			if (IsValid(Soldier) && Soldier->IsUnitAlive() && Soldier->GetIsPathFollowingActive())
			{
				return true;
			}
		}
		return false;
	}
}

void UGrenadeComponent::NetCopy_NotePlacedCharge(AGrenadeActor& Charge, const FVector& Target) const
{
	auto* const Host = FRTSPlayerStates::NetworkWorlds ? FRTSNetHostEvents::Find(GetWorld()) : nullptr;
	if (not Host || not GetIsValidSquadController())
	{
		return;
	}
	ASquadUnit* Planter = nullptr;
	float Nearest = TNumericLimits<float>::Max();
	for (ASquadUnit* const Soldier : M_SquadController->GetSquadUnitsChecked())
	{
		const float Distance = IsValid(Soldier) && Soldier->IsUnitAlive()
			? FVector::DistSquared(Soldier->GetActorLocation(), Target) : TNumericLimits<float>::Max();
		if (Distance < Nearest)
		{
			Nearest = Distance;
			Planter = Soldier;
		}
	}
	if (not Planter)
	{
		return;
	}
	// The client shows it as a throw without a wind-up: the charge drops from the hand and starts to count.
	constexpr float NoWindUp = 0.f;
	Charge.M_NetThrowId = Host->NextShot();
	FRTSNetEventNotes::NoteGrenadeThrow(*Planter, Charge.M_NetThrowId, uint8(EGrenadeAbilityType::BreachCharge),
		Target, NoWindUp);
}

void UGrenadeComponent::PlaceBreachCharge()
{
	const FVector Target = M_ThrowSequenceState.TargetLocation;
	if (not HasPlanterAt(Target))
	{
		// An offset soldier can finish before the planter. Defer the decision until the squad has
		// received all its paths. An aborted or partial path must never plant the charge remotely.
		const UCommandData* Commands = GetIsValidSquadController() ? M_SquadController->GetIsValidCommandData() : nullptr;
		if (not IsValid(Commands) || not IsValid(GetWorld()))
		{
			AbortUnreleasedThrow();
			return;
		}
		const uint64 OrderSerial = Commands->GetCurrentCommandExecutionSerial();
		M_ThrowSequenceState.bM_IsWaitingForArrival = false;
		constexpr float ApproachCheckSeconds = 0.1f;
		FTimerHandle ApproachCheck;
		GetWorld()->GetTimerManager().SetTimer(ApproachCheck, FTimerDelegate::CreateWeakLambda(this, [this, OrderSerial]()
		{
			if (M_AbilityState != EGrenadeAbilityState::MovingToThrowPosition || not GetIsValidSquadController() ||
				not M_SquadController->GetDoesCurrentCommandExecutionMatch(EAbilityID::IdThrowGrenade, OrderSerial))
			{
				return;
			}
			if (not HasPlanterAt(M_ThrowSequenceState.TargetLocation) &&
				not BreachChargePlacement::IsSquadApproaching(*M_SquadController))
			{
				AbortUnreleasedThrow();
				return;
			}
			PlaceBreachCharge();
		}), ApproachCheckSeconds, false);
		return;
	}
	AGrenadeActor* Charge = AcquireGrenade();
	if (not IsValid(Charge))
	{
		Charge = SpawnFallbackGrenade();
	}
	if (not IsValid(Charge))
	{
		AbortUnreleasedThrow();
		return;
	}
	M_ThrowSequenceState.bM_HasStarted = true;
	M_ThrowSequenceState.bM_IsWaitingForArrival = false;
	M_AbilityState = EGrenadeAbilityState::Throwing;
	M_GrenadesRemaining = 0;
	SetAbilityToResupplying();
	StartCooldown();
	M_ThrowSequenceState.bM_HasReleasedGrenade = true;
	NetCopy_NotePlacedCharge(*Charge, Target);
	Charge->ThrowAndExplode(M_Settings, Target, Target, M_OwningPlayer, M_Settings.GrenadeMesh);
	OnThrowFinished();
}

void AGrenadeActor::StartChargeCountdown()
{
	constexpr float LabelHeight = 230.f;
	constexpr float TextSize = 160.f;
	constexpr float UpdateInterval = 0.05f;
	UTextRenderComponent* Label = FindComponentByClass<UTextRenderComponent>();
	if (not IsValid(Label))
	{
		Label = NewObject<UTextRenderComponent>(this);
		Label->SetupAttachment(GetRootComponent());
		Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Label->SetCastShadow(false);
		Label->SetHorizontalAlignment(EHTA_Center);
		Label->SetVerticalAlignment(EVRTA_TextCenter);
		Label->SetWorldSize(TextSize);
		Label->SetRelativeLocation(FVector::UpVector * LabelHeight);
		Label->RegisterComponent();
	}
	UpdateChargeCountdown();
	GetWorldTimerManager().SetTimer(M_ChargeCountdownTimer, this, &AGrenadeActor::UpdateChargeCountdown,
	                                UpdateInterval, true);
}

void AGrenadeActor::UpdateChargeCountdown()
{
	UTextRenderComponent* Label = FindComponentByClass<UTextRenderComponent>();
	if (not IsValid(Label))
	{
		return;
	}
	const float Seconds = GetWorldTimerManager().GetTimerRemaining(M_FuseTimerHandle);
	const int32 Remaining = FMath::Max(1, FMath::CeilToInt(Seconds));
	Label->SetText(FText::AsNumber(Remaining));
	Label->SetTextRenderColor(Remaining == 1 ? FColor::Red : FColor(35, 18, 30));
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (not IsValid(Camera))
	{
		return;
	}
	Label->SetWorldRotation((-Camera->GetCameraRotation().Vector()).Rotation());
}

void AGrenadeActor::ApplyChargeShock(const FVector& Location) const
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	// The charge never opts into friendly knockdown, even when the global shell setting does.
	FHEShellKnockdown::KnockDownInRadius(World, Location, M_ThrowSettings.InfantryShockRadius,
	                                     M_ThrowOwningPlayer, false);
	URTSBlastThrowSubsystem* Blasts = World->GetSubsystem<URTSBlastThrowSubsystem>();
	if (not IsValid(Blasts))
	{
		return;
	}
	FRTSBlastThrow Throw;
	Throw.Epicenter = Location;
	Throw.InfantryThrowScale = M_ThrowSettings.InfantryThrowScale;
	constexpr float AsyncDamageWindow = 3.f;
	Blasts->RegisterBlastThrow(Throw, AsyncDamageWindow);
}

void AGrenadeActor::NetCopy_Landed()
{
	M_State = EGrenadeActorState::Fusing;
	const bool bStuck = M_ThrowSettings.bStickToVehicles && IsValid(TryStickToVehicle());
	if (not bStuck)
	{
		SettleOnGround();
	}
	const float Fuse = M_ThrowSettings.FuseSecondsAfterLanding;
	if (Fuse <= 0.f)
	{
		return;
	}
	ShowFuseWarning(Fuse, bStuck);
	if (M_ThrowSettings.GrenadeAbility == EGrenadeAbilityType::BreachCharge)
	{
		// The host impact ends the copy. The unbound timer is only the label's clock.
		GetWorldTimerManager().SetTimer(M_FuseTimerHandle, FTimerDelegate(), Fuse, false);
		StartChargeCountdown();
	}
}
