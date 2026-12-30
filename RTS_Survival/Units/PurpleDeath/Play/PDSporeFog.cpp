// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDSporeFog.h"

#include "PDFogBlindBehaviour.h"
#include "PDFogCoverComponent.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"

namespace PDSporeFogStatics
{
	// Shorter than the blindness and the hiding last, so that they do not flicker.
	constexpr float WorkEverySeconds = 1.f;
	static_assert(WorkEverySeconds < PDUnitNumbers::SporeFog::HideSeconds && WorkEverySeconds < PDUnitNumbers::SporeFog::BlindSeconds);
	// Its own side sees what stands in it, the others hardly.
	constexpr float VeilForFriends = 0.55f;
	constexpr float VeilForHostiles = 0.9f;
}

FPDHull APDSporeFog::GetHull() const
{
	using namespace PDUnitNumbers::SporeFog;
	return {ETankSubtype::Tank_PD_SporeFog, Armor, Armor, Armor};
}

FPDCloudLook APDSporeFog::GetLook() const
{
	FPDCloudLook Look;
	Look.CellCm = 150.f;
	Look.LookRadiusCm = 75.f;
	// What rises more than this from one cell to the next is a wall.
	Look.ClearanceCm = 150.f;
	Look.bLiesOverWalls = false;
	return Look;
}

FPDCloudWeakness APDSporeFog::GetWeakness() const
{
	using namespace PDUnitNumbers::SporeFog;
	return {FireFelt, BlastFelt, DirectFelt};
}

float APDSporeFog::GetClearanceCm() const { return PDUnitNumbers::SporeFog::ClearanceCm; }
float APDSporeFog::GetAccelerationCms() const { return PDUnitNumbers::SporeFog::AccelerationCms; }
float APDSporeFog::GetRiseCms() const { return PDUnitNumbers::SporeFog::RiseCms; }

void APDSporeFog::BeginPlay_SetupNativeVehicle()
{
	Super::BeginPlay_SetupNativeVehicle();
	if (not IsValid(Cloud) || not GetIsValidRTSComponent())
	{
		return;
	}
	const bool bIsHostile = FRTSPlayers::AreHostile(GetRTSComponent()->GetOwningPlayer(), FRTSPlayerStates::GetLocalPlayer(this));
	Cloud->SetVeil(bIsHostile ? PDSporeFogStatics::VeilForHostiles : PDSporeFogStatics::VeilForFriends);
}

void APDSporeFog::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive())
	{
		return;
	}
	M_SecondsToWork -= DeltaSeconds;
	if (M_SecondsToWork <= 0.f)
	{
		M_SecondsToWork = PDSporeFogStatics::WorkEverySeconds;
		BlindHostilesInIt();
		HideFriendsInIt();
	}
}

void APDSporeFog::BlindHostilesInIt()
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	FRTS_AOE::ApplyToActorsAsync(this, GetActorLocation(), PDUnitNumbers::SporeFog::EffectRadiusCm,
	                             FAoeInstigator::HostilesOf(GetRTSComponent()->GetOwningPlayer()),
	                             [](AActor& Unit) { UPDFogBlindBehaviour::ApplyTo(Unit); });
}

void APDSporeFog::HideFriendsInIt()
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	FRTS_AOE::ApplyToActorsAsync(this, GetActorLocation(), PDUnitNumbers::SporeFog::EffectRadiusCm,
	                             FAoeInstigator::AlliesOf(GetRTSComponent()->GetOwningPlayer()),
	                             [](AActor& Unit) { UPDFogCoverComponent::Cover(Unit); });
}
