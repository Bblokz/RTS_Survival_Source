// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLatcher.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "PDUnitNumbers.h"
#include "PDUnits.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDLegsGrabShapes.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDLatcher, Log, All);

namespace PDLatcherStatics
{
	constexpr float PreyCheckSeconds = 0.2f;
	constexpr float HurtEverySeconds = 0.5f;
	// The leap takes about a second. When the legs never report a landing the unit does not wait for them for ever.
	constexpr float LongestLeapSeconds = 3.f;
	constexpr float LongestLandingSeconds = 2.2f;
	// The sting is heard each time it goes deeper than this.
	constexpr float SoundAtDepth = 0.5f;
	// How far from where the host aims the vehicle can be on a guest's screen.
	constexpr float GuestPreySearchCm = 900.f;
}

APDLatcher::APDLatcher(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Its legs stand five metres apart.
	NavAgentType = ERTSNavAgents::MediumTank;
}

FPDHull APDLatcher::GetHull() const
{
	using namespace PDUnitNumbers::Latcher;
	return {ETankSubtype::Tank_PD_Latcher, ArmorFront, ArmorSide, ArmorRear};
}

FPDContact APDLatcher::GetContact() const
{
	using namespace PDUnitNumbers::Latcher;
	static const FName StingName(TEXT("PD_LatcherSting"));
	return {StingName, StabReachCm, StabYawDegrees, StabSecondsBetween, HuntRangeCm};
}

bool APDLatcher::GetNeedsPoseNow() const
{
	// The leap decides where the unit is, and the sting how much it hurts.
	const UPDVehicleLegsAnimInstance* const Legs = GetLegs();
	return M_Latch != EPDLatch::OnGround || (IsValid(Legs) && Legs->GetIsGrabbing());
}

void APDLatcher::SetupWeapons(const int32 OwningPlayer)
{
	Super::SetupWeapons(OwningPlayer);
	if (IsValid(ContactWeapon))
	{
		ContactWeapon->OnAskIsInReach.BindUObject(this, &APDLatcher::AnswerIsInReach);
	}
}

void APDLatcher::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (M_Prey.IsValid())
	{
		M_Prey->ClearMobilityRestriction(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool APDLatcher::GetIsPrey(const AActor& Target) const
{
	// Asking a unit whether it lives is not const in this code base; nothing is changed here.
	ATankMaster* const Vehicle = Cast<ATankMaster>(const_cast<AActor*>(&Target));
	if (Vehicle == nullptr || not Vehicle->IsUnitAlive() || not Vehicle->GetIsOnGround() || Vehicle->GetIsSwallowed()
		|| Vehicle->GetAttachParentActor() != nullptr || PDUnits::GetIsOfGrowth(Vehicle))
	{
		return false;
	}
	for (TActorIterator<APDLatcher> It(GetWorld()); It; ++It)
	{
		if (*It != this && It->GetPrey() == Vehicle)
		{
			return false;
		}
	}
	return true;
}

bool APDLatcher::GetIsPreyAlive() const
{
	return M_Prey.IsValid() && M_Prey->IsUnitAlive() && not M_Prey->GetIsSwallowed()
		&& not M_Prey->IsActorBeingDestroyed();
}

TOptional<bool> APDLatcher::AnswerIsInReach(const AActor& Target) const
{
	if (M_Latch != EPDLatch::OnGround)
	{
		return TOptional<bool>(&Target == M_Prey.Get());
	}
	if (M_SecondsToLeap > 0.f || not GetIsPrey(Target))
	{
		return TOptional<bool>();
	}
	return TOptional<bool>(ContactWeapon->GetGapTo(Target) <= PDUnitNumbers::Latcher::LeapGapCm);
}

void APDLatcher::SetLatch(const EPDLatch NewLatch)
{
	UE_LOG(LogPDLatcher, Verbose, TEXT("PD_LATCH %s %d -> %d prey %s after %.2f s"), *GetName(), static_cast<int32>(M_Latch),
	       static_cast<int32>(NewLatch), *GetNameSafe(M_Prey.Get()), M_SecondsInLatch);
	M_Latch = NewLatch;
	M_SecondsInLatch = 0.f;
}

void APDLatcher::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not IsUnitAlive() || not IsValid(ContactWeapon) || not IsValid(GetLegs()))
	{
		return;
	}
	PlayStingSound();
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		TickGuest(DeltaSeconds);
		return;
	}
	M_SecondsInLatch += DeltaSeconds;
	switch (M_Latch)
	{
	case EPDLatch::OnGround: return TickOnGround(DeltaSeconds);
	case EPDLatch::Leaping: return TickLeaping();
	case EPDLatch::Riding: return TickRiding(DeltaSeconds);
	case EPDLatch::LettingGo: return TickLettingGo();
	}
}

void APDLatcher::TickOnGround(const float DeltaSeconds)
{
	M_SecondsToLeap -= DeltaSeconds;
	M_SecondsToPreyCheck -= DeltaSeconds;
	if (M_SecondsToPreyCheck > 0.f)
	{
		return;
	}
	M_SecondsToPreyCheck = PDLatcherStatics::PreyCheckSeconds;
	AActor* const Target = ContactWeapon->GetCurrentTargetActor();
	const bool bLeaps = IsValid(Target) && M_SecondsToLeap <= 0.f && GetIsPrey(*Target);
	ContactWeapon->SetIsHoldingStab(bLeaps);
	const EAbilityID Order = GetActiveCommandID();
	const bool bMayLeap = Order == EAbilityID::IdAttack || Order == EAbilityID::IdIdle;
	if (bLeaps && bMayLeap && ContactWeapon->GetGapTo(*Target) <= PDUnitNumbers::Latcher::LeapGapCm)
	{
		StartLeap(*CastChecked<ATankMaster>(Target));
	}
}

void APDLatcher::StartLeap(ATankMaster& Prey)
{
	if (not GetLegs()->StartGrab(&Prey))
	{
		// No hold on this one: it goes nearer and stabs, and tries again later.
		M_SecondsToLeap = PDUnitNumbers::Latcher::SecondsBetweenLeaps;
		ContactWeapon->SetIsHoldingStab(false);
		UE_LOG(LogPDLatcher, Verbose, TEXT("PD_LATCH %s finds no hold on %s"), *GetName(), *Prey.GetName());
		return;
	}
	M_Prey = &Prey;
	SetLatch(EPDLatch::Leaping);
	// The unit stands still while its mesh leaps.
	constexpr float NoMovement = 0.f;
	SetMobilityRestriction(this, NoMovement, NoMovement, NoMovement);
	SetDeployedPart(DeployedPartChannels::External, true);
}

void APDLatcher::TickLeaping()
{
	const UPDVehicleLegsAnimInstance* const Legs = GetLegs();
	if (not GetIsPreyAlive() || not Legs->GetIsGrabbing() || M_SecondsInLatch > PDLatcherStatics::LongestLeapSeconds)
	{
		LetGo(false);
		return;
	}
	if (not Legs->GetIsOnGrabTarget())
	{
		return;
	}
	using namespace PDUnitNumbers::Latcher;
	MountVehicle(*M_Prey, Legs->GetGrabPlace());
	M_Prey->SetMobilityRestriction(this, PreyTravelMlt, PreyTurnMlt, PreyTravelMlt);
	M_SecondsToHurt = PDLatcherStatics::HurtEverySeconds;
	M_StingSeconds = 0.f;
	SetLatch(EPDLatch::Riding);
}

void APDLatcher::TickRiding(const float DeltaSeconds)
{
	const AActor* const Target = ContactWeapon->GetCurrentTargetActor();
	const bool bHasOtherTarget = IsValid(Target) && Target != M_Prey.Get();
	if (not GetIsPreyAlive() || GetAttachParentActor() != M_Prey.Get() || bHasOtherTarget
		|| not GetLegs()->GetIsOnGrabTarget())
	{
		LetGo(false);
		return;
	}
	HurtPrey(DeltaSeconds);
}

void APDLatcher::HurtPrey(const float DeltaSeconds)
{
	M_StingSeconds += DeltaSeconds * GetLegs()->GetGrabStingDepth();
	M_SecondsToHurt -= DeltaSeconds;
	if (M_SecondsToHurt > 0.f)
	{
		return;
	}
	M_SecondsToHurt = PDLatcherStatics::HurtEverySeconds;
	const float Damage = PDUnitNumbers::Latcher::RoofDamagePerSecond * M_StingSeconds;
	M_StingSeconds = 0.f;
	if (Damage > 0.f)
	{
		// May kill it; the next tick then lets go.
		ContactWeapon->HurtThroughArmor(*M_Prey, Damage);
	}
}

void APDLatcher::LetGo(const bool bDead)
{
	if (M_Latch == EPDLatch::OnGround || M_Latch == EPDLatch::LettingGo)
	{
		return;
	}
	if (M_Prey.IsValid())
	{
		M_Prey->ClearMobilityRestriction(this);
	}
	// First the unit, so that the legs know where to jump.
	DismountVehicle(bDead);
	M_SecondsToLeap = PDUnitNumbers::Latcher::SecondsBetweenLeaps;
	SetLatch(EPDLatch::LettingGo);
	M_Prey.Reset();
	SetDeployedPart(DeployedPartChannels::External, false);
	if (UPDVehicleLegsAnimInstance* const Legs = GetLegs(); IsValid(Legs) && not bDead)
	{
		Legs->StopGrab(false);
	}
}

void APDLatcher::TickLettingGo()
{
	if (GetLegs()->GetIsGrabbing() && M_SecondsInLatch < PDLatcherStatics::LongestLandingSeconds)
	{
		return;
	}
	ClearMobilityRestriction(this);
	SetLatch(EPDLatch::OnGround);
}

bool APDLatcher::GetMayTurnToTarget()
{
	return M_Latch == EPDLatch::OnGround && Super::GetMayTurnToTarget();
}

void APDLatcher::OnCommandExecutionStarting(const EAbilityID AbilityStarting)
{
	// An attack on the same vehicle changes nothing; one on another target is seen by TickRiding.
	if (AbilityStarting != EAbilityID::IdAttack && not FRTSNetRole::GetIsConnectedClient(*this))
	{
		LetGo(false);
	}
	Super::OnCommandExecutionStarting(AbilityStarting);
}

void APDLatcher::UnitDies(const ERTSDeathType DeathType)
{
	if (IsUnitAlive() && not FRTSNetRole::GetIsConnectedClient(*this))
	{
		LetGo(true);
	}
	Super::UnitDies(DeathType);
}

void APDLatcher::PlayDeathPose(const FVector& Push)
{
	UPDVehicleLegsAnimInstance* const Legs = GetLegs();
	if (not IsValid(Legs) || not Legs->GetIsGrabbing())
	{
		Super::PlayDeathPose(Push);
		return;
	}
	// Falls off the vehicle.
	Legs->StopGrab(true);
}

void APDLatcher::PlayStingSound()
{
	const float Depth = GetLegs()->GetGrabStingDepth();
	const bool bGoesIn = Depth >= PDLatcherStatics::SoundAtDepth && M_LastStingDepth < PDLatcherStatics::SoundAtDepth;
	M_LastStingDepth = Depth;
	const FWeaponVFX& Vfx = ContactWeapon->GetContactVfx();
	if (bGoesIn && IsValid(Vfx.LaunchSound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Vfx.LaunchSound, GetActorLocation(), 1.f, 1.f, 0.f,
		                                      Vfx.LaunchAttenuation, Vfx.LaunchConcurrency);
	}
}

void APDLatcher::TickGuest(const float DeltaSeconds)
{
	UPDVehicleLegsAnimInstance* const Legs = GetLegs();
	M_SecondsToPreyCheck -= DeltaSeconds;
	if (M_SecondsToPreyCheck > 0.f)
	{
		return;
	}
	M_SecondsToPreyCheck = PDLatcherStatics::PreyCheckSeconds;
	const bool bHolds = GetIsPartDeployed(DeployedPartChannels::External);
	ATankMaster* const Carrier = Cast<ATankMaster>(GetAttachParentActor());
	const bool bIsOnWrongOne = Carrier != nullptr && M_Prey.IsValid() && Carrier != M_Prey.Get();
	if (Legs->GetIsGrabbing())
	{
		// The attachment ends by itself; until then the unit does not stand where the legs would jump to.
		if (bIsOnWrongOne || (not bHolds && Carrier == nullptr))
		{
			Legs->StopGrab(false);
			M_Prey.Reset();
		}
		return;
	}
	ATankMaster* const Prey = bHolds ? FindPreyOfHost() : nullptr;
	if (Prey != nullptr && Legs->StartGrab(Prey))
	{
		M_Prey = Prey;
	}
}

ATankMaster* APDLatcher::FindPreyOfHost() const
{
	if (ATankMaster* const Carrier = Cast<ATankMaster>(GetAttachParentActor()))
	{
		return Carrier;
	}
	const int32 OwningPlayer = FRTSPlayers::GetOwningPlayerOfActor(this);
	const FVector Aim = ContactWeapon->GetAimPoint();
	ATankMaster* Nearest = nullptr;
	double NearestSquared = FMath::Square(PDLatcherStatics::GuestPreySearchCm);
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		const double DistanceSquared = FVector::DistSquared2D(It->GetActorLocation(), Aim);
		if (DistanceSquared < NearestSquared && It->IsUnitAlive()
			&& FRTSPlayers::AreHostile(OwningPlayer, FRTSPlayers::GetOwningPlayerOfActor(*It)))
		{
			Nearest = *It;
			NearestSquared = DistanceSquared;
		}
	}
	return Nearest;
}

float APDLatcher::GetFootMarkCm() const
{
	return PDUnitNumbers::FootMarks::SmallCm;
}
