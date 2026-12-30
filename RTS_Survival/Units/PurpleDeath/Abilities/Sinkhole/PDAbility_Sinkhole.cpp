// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_Sinkhole.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LandscapeProxy.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "PDAbility_SinkholeGrip.h"
#include "PDAbility_SinkholeNumbers.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthInterface/HealthBarOwner.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowedActor/TowedActor.h"
#include "RTS_Survival/RTSComponents/TowMechanic/VehicleTow/VehicleTow.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Charge/PDAbility_ChargeRules.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDWormAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDReclaimer.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "Sound/SoundBase.h"

namespace PDAbilitySinkholeStatics
{
	// A turret or gun may be a child of a child of the vehicle.
	constexpr int32 MaxParentSteps = 4;
	constexpr float TraceAboveCm = 100.f;
	constexpr float TraceBelowCm = 5000.f;

	const FPDAbilityRegistrar GRegisterPDSinkhole(
		[](const AActor& Actor) { return Actor.IsA<APDReclaimer>(); },
		[]() -> UClass* { return UPDAbility_Sinkhole::StaticClass(); });
}

UPDAbility_Sinkhole::UPDAbility_Sinkhole()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// The group of the grip, so that the mouth is at most a frame behind the hull.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

FText UPDAbility_Sinkhole::GetDisplayName() const
{
	return NSLOCTEXT("PDAbility", "SinkholeName", "Sinkhole");
}

FText UPDAbility_Sinkhole::GetDescription() const
{
	return NSLOCTEXT("PDAbility", "SinkholeDescription",
	                 "Drags an enemy vehicle half into the ground, where it is stuck for 5 seconds. It can still "
	                 "fire. Trains, super heavy and dug-in vehicles cannot be dragged down.");
}

int32 UPDAbility_Sinkhole::GetCooldownSeconds() const
{
	return PDAbilitySinkholeNumbers::CooldownSeconds;
}

APDReclaimer* UPDAbility_Sinkhole::GetReclaimer() const
{
	return Cast<APDReclaimer>(GetOwner());
}

bool UPDAbility_Sinkhole::CanActivate(const FVector& /*Point*/, const AActor* Target) const
{
	APDReclaimer* const Reclaimer = GetReclaimer();
	return IsValid(Reclaimer) && Reclaimer->IsUnitAlive() && not Reclaimer->GetIsLyingDead()
		&& Reclaimer->GetIsOnGround() && Reclaimer->GetAttachParentActor() == nullptr
		// Not while it still has another one in its mouth.
		&& M_Stage != EPDSinkholeStage::Holds
		&& FindVictim(const_cast<AActor*>(Target)) != nullptr;
}

ATrackedTankMaster* UPDAbility_Sinkhole::FindVictim(AActor* Clicked) const
{
	AActor* Actor = Clicked;
	for (int32 Depth = 0; Depth < PDAbilitySinkholeStatics::MaxParentSteps && IsValid(Actor); ++Depth)
	{
		if (ATrackedTankMaster* const Vehicle = Cast<ATrackedTankMaster>(Actor))
		{
			return PDSinkholeRules::GetCanBeDragged(LookAtVictim(*Vehicle)) ? Vehicle : nullptr;
		}
		AActor* const Parent = Actor->GetParentActor();
		Actor = IsValid(Parent) ? Parent : Actor->GetAttachParentActor();
	}
	return nullptr;
}

FPDSinkholeVictim UPDAbility_Sinkhole::LookAtVictim(ATrackedTankMaster& Vehicle) const
{
	FPDSinkholeVictim Result;
	Result.bIsTrackedVehicle = true;
	Result.bIsAlive = Vehicle.IsUnitAlive();
	Result.bIsHostile = FRTSPlayers::AreHostile(GetOwnerPlayer(), FRTSPlayers::GetOwningPlayerOfActor(&Vehicle));
	Result.bIsOnTheGround = Vehicle.GetIsOnGround() && not Vehicle.GetIsSwallowed()
		&& Vehicle.GetAttachParentActor() == nullptr;

	const ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(&Vehicle);
	Result.bIsDeployedBuilding = IsValid(Nomadic) && not Nomadic->GetIsInTruckMode();
	Result.bIsAnchored = not Vehicle.GetCanBePushedAside();
	// A nomadic truck keeps another kind of subtype in the same place. Too heavy as for the Ram's charge.
	const URTSComponent* const RTS = Vehicle.GetRTSComponent();
	Result.bIsTooHeavy = not IsValid(Nomadic) && IsValid(RTS)
		&& PDAbilityChargeRules::GetWeight(RTS->GetSubtypeAsTankSubtype()) == EPDRamWeight::Fixed;

	const UVehicleTowComponent* const Tow = Vehicle.FindComponentByClass<UVehicleTowComponent>();
	const UTowedActorComponent* const Towed = Vehicle.FindComponentByClass<UTowedActorComponent>();
	Result.bIsInTow = (IsValid(Tow) && not Tow->IsTowFree()) || (IsValid(Towed) && not Towed->IsTowFree());
	Result.bIsOnStructure = GetIsOnStructure(Vehicle);

	const USkeletalMeshComponent* const Mesh = Vehicle.GetTankMesh();
	Result.bIsHeld = not IsValid(Mesh) || not Mesh->IsSimulatingPhysics()
		|| UPDAbility_SinkholeGrip::FindOn(Vehicle) != nullptr;
	return Result;
}

bool UPDAbility_Sinkhole::GetIsOnStructure(const AActor& Vehicle)
{
	using namespace PDAbilitySinkholeStatics;
	const UWorld* const World = Vehicle.GetWorld();
	if (World == nullptr)
	{
		return false;
	}
	const FVector Location = Vehicle.GetActorLocation();
	TArray<FHitResult> Hits;
	const FCollisionQueryParams Params(FName(TEXT("PDSinkholeGround")), false, &Vehicle);
	World->LineTraceMultiByObjectType(Hits, Location + FVector(0.f, 0.f, TraceAboveCm),
	                                  Location - FVector(0.f, 0.f, TraceBelowCm),
	                                  FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	for (const FHitResult& Hit : Hits)
	{
		if (Cast<ALandscapeProxy>(Hit.GetActor()))
		{
			return Location.Z - Hit.ImpactPoint.Z > PDAbilitySinkholeNumbers::OnStructureCm;
		}
	}
	// No landscape under it: a map whose ground is made of meshes.
	return false;
}

bool UPDAbility_Sinkhole::DoAbility(const FVector& /*Point*/, AActor* Target)
{
	APDReclaimer* const Reclaimer = GetReclaimer();
	ATrackedTankMaster* const Victim = FindVictim(Target);
	ICommands* const Commands = GetOwnerCommands();
	if (not IsValid(Reclaimer) || Victim == nullptr || Commands == nullptr)
	{
		return false;
	}
	StopAbility();
	// Drops a wreck it was dragging, and follows the vehicle when that one drives off.
	if (Commands->AttackActor(Victim, true) != ECommandQueueError::NoError)
	{
		return false;
	}
	const UCommandData* const Data = Commands->GetIsValidCommandData();
	if (not IsValid(Data))
	{
		return false;
	}
	M_OrderSerial = Data->GetCurrentCommandExecutionSerial();
	M_Victim = Victim;
	M_Stage = EPDSinkholeStage::Travels;
	M_TravelSeconds = 0.f;
	bM_MouthHolds = false;
	if (FOnUnitDies* const Dies = Reclaimer->GetOnUnitDiesDelegate())
	{
		M_DeathHandle = Dies->AddUObject(this, &UPDAbility_Sinkhole::OnReclaimerDies);
	}
	SetAbilityActive(true);
	SetComponentTickEnabled(true);
	return true;
}

void UPDAbility_Sinkhole::OnReclaimerDies()
{
	StopAbility();
}

void UPDAbility_Sinkhole::OnDeactivated()
{
	SetComponentTickEnabled(false);
	// The vehicle comes up by itself from here.
	if (UPDAbility_SinkholeGrip* const Grip = M_Grip.Get())
	{
		Grip->LetGo();
	}
	M_Grip.Reset();
	M_Victim.Reset();
	M_Stage = EPDSinkholeStage::Idle;
	APDReclaimer* const Reclaimer = GetReclaimer();
	if (not IsValid(Reclaimer))
	{
		return;
	}
	if (FOnUnitDies* const Dies = Reclaimer->GetOnUnitDiesDelegate())
	{
		Dies->Remove(M_DeathHandle);
	}
	if (bM_MouthHolds)
	{
		bM_MouthHolds = false;
		if (UPDWormAnimInstance* const Body = Reclaimer->GetWormBody())
		{
			Body->StopDrag();
		}
	}
	Reclaimer->ClearMobilityRestriction(this);
}

bool UPDAbility_Sinkhole::GetIsOrderUnchanged() const
{
	ICommands* const Commands = GetOwnerCommands();
	if (Commands == nullptr || Commands->GetActiveCommandID() != EAbilityID::IdAttack)
	{
		return false;
	}
	const UCommandData* const Data = Commands->GetIsValidCommandData();
	return IsValid(Data) && Data->GetCurrentCommandExecutionSerial() == M_OrderSerial;
}

void UPDAbility_Sinkhole::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                        FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	APDReclaimer* const Reclaimer = GetReclaimer();
	if (not IsValid(Reclaimer) || not Reclaimer->IsUnitAlive() || Reclaimer->GetIsLyingDead()
		|| not IsValid(Reclaimer->GetBite()))
	{
		StopAbility();
		return;
	}
	switch (M_Stage)
	{
	case EPDSinkholeStage::Travels:
		TickTravels(*Reclaimer, DeltaTime);
		return;
	case EPDSinkholeStage::Holds:
		TickHolds(*Reclaimer);
		return;
	default:
		StopAbility();
	}
}

void UPDAbility_Sinkhole::TickTravels(APDReclaimer& Reclaimer, const float DeltaSeconds)
{
	ATrackedTankMaster* const Victim = M_Victim.Get();
	M_TravelSeconds += DeltaSeconds;
	if (not IsValid(Victim) || not Victim->IsUnitAlive() || Victim->GetIsSwallowed() || not GetIsOrderUnchanged()
		|| M_TravelSeconds >= PDAbilitySinkholeNumbers::MaxTravelSeconds)
	{
		StandDown();
		return;
	}
	// One that cannot be dragged at this moment, such as while a charge rolls it, is waited for.
	if (Reclaimer.GetBite()->GetIsBeside(*Victim) && PDSinkholeRules::GetCanBeDragged(LookAtVictim(*Victim)))
	{
		Seize(Reclaimer, *Victim);
	}
}

void UPDAbility_Sinkhole::Seize(APDReclaimer& Reclaimer, ATrackedTankMaster& Victim)
{
	M_Grip = UPDAbility_SinkholeGrip::StartOn(Victim, Reclaimer.GetActorLocation());
	const UPDAbility_SinkholeGrip* const Grip = M_Grip.Get();
	if (Grip == nullptr)
	{
		return;
	}
	M_Stage = EPDSinkholeStage::Holds;
	Reclaimer.SetMobilityRestriction(this, 0.f, 0.f, 0.f);
	RestartCooldown();

	const FVector Place = Grip->GetMouthPlace();
	if (UNiagaraSystem* const Burst = SeizeBurst.LoadSynchronous())
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Burst, Victim.GetActorLocation());
	}
	if (USoundBase* const Sound = SeizeSound.LoadSynchronous())
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Place);
	}
	HoldWithMouth(Reclaimer, Place);
}

void UPDAbility_Sinkhole::TickHolds(APDReclaimer& Reclaimer)
{
	const UPDAbility_SinkholeGrip* const Grip = M_Grip.Get();
	// Time is up, the vehicle is gone, or the Reclaimer got another order.
	if (Grip == nullptr || Grip->GetIsRising() || not GetIsOrderUnchanged())
	{
		StandDown();
		return;
	}
	HoldWithMouth(Reclaimer, Grip->GetMouthPlace());
}

void UPDAbility_Sinkhole::HoldWithMouth(APDReclaimer& Reclaimer, const FVector& Place)
{
	UPDWormAnimInstance* const Body = Reclaimer.GetWormBody();
	if (not IsValid(Body))
	{
		return;
	}
	if (bM_MouthHolds)
	{
		Body->MoveDragged(Place);
		return;
	}
	// The body can only take hold while it stands.
	bM_MouthHolds = Body->StartDrag(Place);
	if (bM_MouthHolds)
	{
		return;
	}
	if (Body->GetIsCrawling())
	{
		Body->Surface(Place);
		return;
	}
	Body->LookAt(Place);
}

void UPDAbility_Sinkhole::StandDown()
{
	const uint64 Serial = M_OrderSerial;
	StopAbility();
	// Does nothing when the player has given another order since; queued orders then start as usual.
	if (ICommands* const Commands = GetOwnerCommands())
	{
		(void)Commands->TryDoneExecutingCommand(EAbilityID::IdAttack, Serial);
	}
}

void UPDAbility_Sinkhole::RestartCooldown() const
{
	ICommands* const Commands = GetOwnerCommands();
	UCommandData* const Data = Commands != nullptr ? Commands->GetIsValidCommandData() : nullptr;
	if (IsValid(Data))
	{
		Data->StartCooldownOnAbility(EAbilityID::IdPDAbility, static_cast<int32>(GetAbility()));
		Data->UpdateActionUI();
	}
}
