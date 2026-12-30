// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDCarrier.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "PDCrawler.h"
#include "PDCrawlerSquad.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDCarrierAnimInstance.h"
#include "RTS_Survival/Units/SquadController.h"
#include "TimerManager.h"

namespace PDCarrierStatics
{
	// Its sockets are where the feet of a Crawler belong; the actor of a Crawler is this far above them.
	const FVector SeatOffset(0.f, 0.f, 96.f);
	constexpr float CorpseSinkDepthCm = 500.f;
}

APDCarrier::APDCarrier(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NavAgentType = ERTSNavAgents::MediumTank;
	Cargo = CreateDefaultSubobject<UCargo>(TEXT("Cargo"));
}

FPDHull APDCarrier::GetHull() const
{
	using namespace PDUnitNumbers::Carrier;
	return {ETankSubtype::Tank_PD_Carrier, Armor, Armor, Armor};
}

FPDCorpse APDCarrier::GetCorpse() const
{
	FPDCorpse Corpse;
	Corpse.SinkDepthCm = PDCarrierStatics::CorpseSinkDepthCm;
	return Corpse;
}

float APDCarrier::GetClearanceCm() const
{
	return PDUnitNumbers::Carrier::ClearanceCm;
}

float APDCarrier::GetHoverCm() const
{
	return GetIsUnderway() ? PDUnitNumbers::Carrier::HoverCm : 0.f;
}

float APDCarrier::GetAccelerationCms() const
{
	return PDUnitNumbers::Carrier::AccelerationCms;
}

float APDCarrier::GetRiseCms() const
{
	return PDUnitNumbers::Carrier::RiseCms;
}

void APDCarrier::BeginPlay_SetupNativeVehicle()
{
	Super::BeginPlay_SetupNativeVehicle();
	if (not IsValid(Cargo) || not IsValid(ChassisMesh))
	{
		return;
	}
	constexpr int32 OnePack = 1;
	Cargo->SetupCargo(ChassisMesh, OnePack, PDCarrierStatics::SeatOffset, EGarrisonSeatsTextType::Seats);
	Cargo->SetPassengersBailOutOnOwnerDeath(PDUnitNumbers::Carrier::DropHealthShare);
	Cargo->GetOnSquadEnteredCargo().AddUObject(this, &APDCarrier::OnSquadEntered);
}

void APDCarrier::OnSquadEntered(UCargo* /*EnteredCargo*/, ASquadController* const Squad)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not IsValid(Squad) || Squad->IsA<APDCrawlerSquad>())
	{
		return;
	}
	// Not now: the squad is still busy with getting in.
	const TWeakObjectPtr<ASquadController> WeakSquad = Squad;
	World->GetTimerManager().SetTimerForNextTick([WeakSquad]()
	{
		if (WeakSquad.IsValid())
		{
			ThrowOutStrangers(*WeakSquad);
		}
	});
}

void APDCarrier::ThrowOutStrangers(ASquadController& Squad)
{
	UCargoSquad* const Riding = Squad.FindComponentByClass<UCargoSquad>();
	if (IsValid(Riding) && Riding->GetIsInsideCargo())
	{
		constexpr bool bSwapAbilities = true;
		Riding->ExitCargoImmediate(bSwapAbilities);
		// Who sits inside is still busy with getting in; outside it would wait for ever.
		Squad.DoneExecutingCommand(EAbilityID::IdEnterCargo);
	}
}

int32 APDCarrier::GetNumCarried() const
{
	// By what hangs on it and not by the seats: those only the host knows.
	TArray<AActor*> Hanging;
	GetAttachedActors(Hanging);
	int32 NumCrawlers = 0;
	for (const AActor* const Actor : Hanging)
	{
		NumCrawlers += IsValid(Actor) && Actor->IsA<APDCrawler>() ? 1 : 0;
	}
	return NumCrawlers;
}

void APDCarrier::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const int32 NumCarried = GetNumCarried();
	if (NumCarried == M_NumCarriedShown || not IsValid(ChassisMesh))
	{
		return;
	}
	if (UPDCarrierAnimInstance* const Body = Cast<UPDCarrierAnimInstance>(ChassisMesh->GetAnimInstance()))
	{
		M_NumCarriedShown = NumCarried;
		Body->SetNumCarried(NumCarried);
	}
}

void APDCarrier::PlayDeathPose(const FVector& Push)
{
	if (not IsValid(ChassisMesh))
	{
		return;
	}
	if (UPDCarrierAnimInstance* const Body = Cast<UPDCarrierAnimInstance>(ChassisMesh->GetAnimInstance()))
	{
		Body->StartDeath(Push);
	}
}
