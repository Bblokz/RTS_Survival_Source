#include "RTS_Survival/Units/Aircraft/AircraftDeath/AircraftNet.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/State/RTSNetUnitId.h"
#include "Engine/PackageMapClient.h"
#include "Engine/NetDriver.h"
#include "RTS_Survival/Units/Aircraft/AircraftState/AircraftState.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Units/Aircraft/AircraftDeath/AircraftDeathMath.h"
#include "RTS_Survival/Units/Aircraft/AircraftAnimInstance/AircraftAnimInstance.h"
#include "TimerManager.h"
#include "RTS_Survival/Units/Aircraft/AircraftDeath/AircraftDeathComponent.h"
#include "RTS_Survival/Units/Aircraft/AircraftDeath/AircraftWreckActor.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

namespace AircraftNet
{
	constexpr uint8 Timed = 0x80;
	constexpr uint8 Preparing = 0x40;
	constexpr float Tenths = 10.f;
}

int32 AAircraftMaster::NetCopy_ReadFlightMode(const TArrayView<uint8> Out) const
{
	using namespace AircraftNet;
	const bool bPreparing = bM_NetPreparing || (GetWorld() && GetWorld()->GetTimerManager().IsTimerActive(M_AircraftLandedData.Vto_PrepareHandle));
	const bool bTimed = bPreparing || M_LandedState == EAircraftLandingState::VerticalTakeOff
		|| M_LandedState == EAircraftLandingState::VerticalLanding;
	if (Out.Num() < (bTimed ? 2 : 1))
	{
		return 0;
	}
	Out[0] = uint8(M_LandedState) | (bPreparing ? Preparing : 0);
	if (not bTimed)
	{
		return 1;
	}
	const float Duration = bPreparing && not bM_NetPreparing ? M_AircraftMovementSettings.VtoPrepareTime : M_NetFlightSeconds;
	Out[0] |= Timed;
	Out[1] = uint8(FMath::Clamp(FMath::RoundToInt(Duration * Tenths), 1, int32(MAX_uint8)));
	return 2;
}

void AAircraftMaster::NetCopy_ApplyFlightMode(const TConstArrayView<uint8> Data)
{
	using namespace AircraftNet;
	if (Data.IsEmpty() || not IsUnitAlive() || not EnsureAnimInstanceIsValid())
	{
		return;
	}
	const auto State = EAircraftLandingState(Data[0] & ~(Timed | Preparing));
	const bool bPreparing = (Data[0] & Preparing) != 0;
	M_NetFlightSeconds = Data.Num() == 2 ? Data[1] / Tenths : 0.f;
	if (State == M_LandedState && bPreparing == bM_NetPreparing)
	{
		return;
	}
	bM_NetPreparing = bPreparing;
	M_LandedState = State;
	UpdateAircraftAnimationWithLandedState();
	const float Seconds = M_NetFlightSeconds;
	if (bPreparing)
	{
		M_AnimInstAircraft->OnPrepareVto(Seconds);
		return;
	}
	switch (State)
	{
	case EAircraftLandingState::VerticalTakeOff:
		M_AnimInstAircraft->OnVtoStart(Seconds);
		break;
	case EAircraftLandingState::VerticalLanding:
		M_AnimInstAircraft->OnStartLanding(Seconds);
		break;
	case EAircraftLandingState::Airborne:
		M_AnimInstAircraft->OnVtoComplete();
		break;
	case EAircraftLandingState::Landed:
		M_AnimInstAircraft->OnLandingComplete();
		break;
	default:
		break;
	}
}

void AAircraftMaster::NetCopy_PlayDeath(const FRTSNetDeathLook& Look, const float)
{
	SetUnitDying();
	StopNetworkPawnParticipation();
	AircraftDrop_DestroyRopeSling();
	UnitDies_RemoveFromSelectionAndUI();
	if (not (Look.Flags & AircraftNet::Crash) || not GetIsValidDeathComponent())
	{
		FRTSNetClientDeaths::EndActor(*this);
		return;
	}
	M_DeathComponent->NetCopy_StartCrash(Look);
}

void UAircraftDeathComponent::BeginFalling(const FVector& VelocityAtDeath)
{
	StartEngineFire();
	StartCrashFlight(VelocityAtDeath);
	// From the hit on the wreck is drawn by its crash pieces, held together until they tear off; the engine flash
	// covers the swap. Without a collection the aircraft falls whole and still explodes.
	(void)EnsureCarriedWreck();
	if (M_DeathSettings.bBreakUpInTheAir)
	{
		const FVector2D Delay = M_DeathSettings.AirBreakupDelaySeconds;
		M_AirBreakupSeconds = M_Random.FRandRange(FMath::Min(Delay.X, Delay.Y), FMath::Max(Delay.X, Delay.Y));
	}
	SetComponentTickEnabled(true);
}

void UAircraftDeathComponent::NetCopy_StartCrash(const FRTSNetDeathLook& Look)
{
	if (M_DeathPhase != EAircraftDeathPhase::Alive || not GetIsValidAircraft())
	{
		return;
	}
	M_DeathPhase = EAircraftDeathPhase::Crashing;
	bM_WasParked = (Look.Flags & AircraftNet::Parked) != 0;
	M_Random.Initialize(Look.Seed);
	if (not bM_WasParked)
	{
		BeginFalling(FVector(Look.Velocity[0], Look.Velocity[1], Look.Velocity[2]));
	}
	if (M_PendingImpact.IsSet())
	{
		const FVector Point = M_PendingImpact.GetValue();
		M_PendingImpact.Reset();
		NetCopy_CrashImpact(Point);
	}
}

void UAircraftDeathComponent::NetCopy_BindCarriedWreck(AAircraftWreckActor& Wreck)
{
	if (FRTSNetRole::GetIsConnectedClient(*this) && M_DeathPhase != EAircraftDeathPhase::Impacted)
	{
		M_Wreck = &Wreck;
		M_BreakupPieceCount = Wreck.GetPieceCount();
	}
}

void UAircraftDeathComponent::TickDrawnCrash(const float DeltaTime)
{
	if (not GetIsValidAircraft() || bM_WasParked)
	{
		return;
	}
	const FVector Previous = M_FlightState.Location;
	// Movement samples carry location and yaw only. Integrate the seeded crash attitude without a hit test.
	FAircraftDeathMath::StepCrashFlight(M_FlightState, M_DeathSettings, M_FireOrigin, DeltaTime, GetWorld()->GetGravityZ());
	M_FlightState.Location = M_Aircraft->GetActorLocation();
	const FRotator Drawn = M_Aircraft->GetActorRotation();
	FRotator Attitude = FAircraftDeathMath::GetCrashRotation(M_FlightState, Drawn);
	Attitude.Yaw = Drawn.Yaw;
	M_Aircraft->SetActorRotation(Attitude, ETeleportType::TeleportPhysics);
	M_DistanceSinceSmokePuff += FVector::Distance(Previous, M_FlightState.Location);
	DropSmokePuffs();
	TickAirBreakup();
	TickCarriedWreck(DeltaTime);
}

void UAircraftDeathComponent::NetCopy_CrashImpact(const FVector& Point)
{
	if (M_DeathPhase == EAircraftDeathPhase::Alive)
	{
		M_PendingImpact = Point;
		return;
	}
	if (M_DeathPhase != EAircraftDeathPhase::Crashing || not GetIsValidAircraft())
	{
		return;
	}
	M_DeathPhase = EAircraftDeathPhase::Impacted;
	M_ImpactLocation = Point;
	Impact_RequestCameraShake(Point);
	SetComponentTickEnabled(false);
	Impact_LetTrailsFade();
	Impact_SpawnEffects(Point, FVector::UpVector);
	Impact_HideAircraft();
	// The host keeps the owner alive through the detached trail fade.
	if (auto* const Ledger = FRTSNetDeathLedger::Get(GetWorld()))
	{
		Ledger->Playing.Remove(FObjectKey(M_Aircraft.Get()));
		Ledger->Stopped.Add(FObjectKey(M_Aircraft.Get()));
	}
	if (M_Aircraft->GetTearOff())
	{
		constexpr float TrailFadeSeconds = 8.f;
		M_Aircraft->SetLifeSpan(TrailFadeSeconds);
	}
}

void UAircraftDeathComponent::FinishImpactStage()
{
	bM_IsImpactStaging = false;
	SetComponentTickEnabled(false);
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetHostEvents::Enabled(GetWorld()) && IsValid(GetOwner()))
	{
		FRTSNetEventNotes::DestroyOrLinger(*GetOwner());
	}
}

void AAircraftWreckActor::NetAppendCrashSource(TArray<uint8>& Extra) const
{
	FRTSNetUnitId Source;
	Source.Value = M_CrashSourceId;
	if (not Source.GetIsValid() || Extra.IsEmpty())
	{
		return;
	}
	uint8 Bytes[FRTSNetUnitIdWire::MaxBytes];
	const int32 Length = FRTSNetUnitIdWire::Write(Source, Bytes);
	Extra.Append(Bytes, Length);
}

void AAircraftWreckActor::NetCopy_BindCrashSource(const TConstArrayView<uint8> Extra)
{
	if (M_CrashSourceId || not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	FRTSNetUnitId Collection;
	FRTSNetUnitId Source;
	int32 Offset = 0;
	int32 Length = 0;
	if (not FRTSNetUnitIdWire::TryRead(Extra.GetData(), Extra.Num(), Collection, Offset)
		|| Offset >= Extra.Num()
		|| not FRTSNetUnitIdWire::TryRead(Extra.GetData() + Offset, Extra.Num() - Offset, Source, Length)
		|| Offset + Length != Extra.Num() || not Source.GetIsValid())
	{
		return;
	}
	const UNetDriver* const Driver = GetWorld()->GetNetDriver();
	if (not Driver || not Driver->GuidCache.IsValid())
	{
		return;
	}
	FNetworkGUID Guid;
	Guid.ObjectId = Source.Value;
	auto* const Aircraft = Cast<AAircraftMaster>(Driver->GuidCache->GetObjectFromNetGUID(Guid, true));
	if (not IsValid(Aircraft))
	{
		return;
	}
	if (auto* const Death = Aircraft->FindComponentByClass<UAircraftDeathComponent>())
	{
		M_CrashSourceId = Source.Value;
		Death->NetCopy_BindCarriedWreck(*this);
	}
}
