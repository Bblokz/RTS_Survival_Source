#include "RTS_Survival/Units/Aircraft/AircraftDeath/AircraftNet.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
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
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Game/Net/Events/RTSNetLoadedAsset.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftDrop/GA_AircraftDrop.h"
#include "RTS_Survival/Units/Aircraft/AirBase/AircraftOwnerComp/AircraftOwnerComp.h"
#include "RTS_Survival/Units/Aircraft/SlingDelivery/CargoRopeSlingComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

namespace AircraftNet
{
	constexpr uint8 Timed = 0x80;
	constexpr uint8 Preparing = 0x40;
	constexpr uint8 OnRopes = 0x20;
	constexpr float Tenths = 10.f;
	// Slower than this an aircraft hovers, climbs out of its bay or stands still, and keeps level.
	constexpr float LevelBelowSpeed = 300.f;
	constexpr float MaxPitch = 75.f;
	constexpr float GravityCm = 980.f;
	constexpr float TiltSpeed = 4.f;
}

void AAircraftMaster::NetCopy_Tick(const float DeltaTime)
{
	using namespace AircraftNet;
	const FVector Velocity = GetVelocity();
	const float Along = Velocity.Size2D();
	const FRotator Drawn = GetActorRotation();
	const float YawRate = DeltaTime > KINDA_SMALL_NUMBER
		? FRotator::NormalizeAxis(Drawn.Yaw - M_NetLastYaw) / DeltaTime : 0.f;
	M_NetLastYaw = Drawn.Yaw;
	const bool bFlies = Along > LevelBelowSpeed && M_LandedState != EAircraftLandingState::VerticalTakeOff
		&& M_LandedState != EAircraftLandingState::VerticalLanding
		&& M_LandedState != EAircraftLandingState::WaitForBayToOpen;
	// An aircraft counts as landed until it has left the runway.
	M_AnimInstAircraft->SetIsRunwayTakeOffActive(bFlies && M_LandedState == EAircraftLandingState::Landed);
	FRotator Wanted(0.f, Drawn.Yaw, 0.f);
	if (bFlies)
	{
		const float MaxBank = M_AircraftMovementSettings.IdleBankAngle * 3.f;
		Wanted.Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Velocity.Z, Along)), -MaxPitch, MaxPitch);
		// The bank of a clean turn, where the lift of the wings carries it around the corner.
		const float Bank = FMath::RadiansToDegrees(FMath::Atan(Along * FMath::DegreesToRadians(YawRate) / GravityCm));
		Wanted.Roll = FMath::Clamp(Bank, -MaxBank, MaxBank);
	}
	ATankMaster* const Payload = NetCopy_GetPayload();
	NetCopy_UpdateRopes(Payload);
	NetCopy_UpdatePayloadNoise(Payload);
	FRotator Next = Payload ? Drawn : FMath::RInterpTo(Drawn, Wanted, DeltaTime, TiltSpeed);
	Next.Yaw = Drawn.Yaw;
	if (not Next.Equals(Drawn))
	{
		SetActorRotation(Next, ETeleportType::TeleportPhysics);
	}
	M_AnimInstAircraft->UpdateAnim(Next, Velocity.Size());
	Tick_ProjectDecalToLandscape(DeltaTime);
}

ATankMaster* AAircraftMaster::NetCopy_GetPayload() const
{
	const USceneComponent* const Root = GetRootComponent();
	if (not IsValid(Root))
	{
		return nullptr;
	}
	for (const USceneComponent* const Child : Root->GetAttachChildren())
	{
		auto* const Payload = IsValid(Child) ? Cast<ATankMaster>(Child->GetOwner()) : nullptr;
		if (IsValid(Payload) && Payload->GetRootComponent() == Child)
		{
			return Payload;
		}
	}
	return nullptr;
}

void AAircraftMaster::NetCopy_UpdatePayloadNoise(ATankMaster* const Payload)
{
	if (M_NetQuietPayload == Payload)
	{
		return;
	}
	ATankMaster* const Released = M_NetQuietPayload.Get();
	if (IsValid(Released) && Released->IsUnitAlive())
	{
		Released->SetAudioCompsDisabled(false);
	}
	M_NetQuietPayload = Payload;
	if (IsValid(Payload))
	{
		Payload->SetAudioCompsDisabled(true);
		FRTSNetCues::ProofSome(Payload, TEXT("payload_quiet"));
	}
}

void AAircraftMaster::NetCopy_UpdateRopes(ATankMaster* const Payload)
{
	if (IsValid(M_CargoRopeSling))
	{
		if (not bM_NetHangsOnRopes || not Payload)
		{
			// The ropes wind up and then remove themselves.
			M_CargoRopeSling->ReleasePayload();
			M_CargoRopeSling = nullptr;
		}
		return;
	}
	if (not bM_NetHangsOnRopes || not Payload)
	{
		return;
	}
	auto* const Ropes = NewObject<UCargoRopeSlingComponent>(this);
	Ropes->RegisterComponent();
	M_CargoRopeSling = Ropes;
	const float Hang = FMath::Abs(Payload->GetRootComponent()->GetRelativeLocation().Z);
	if (not Ropes->StartSling(M_AircraftMesh, Payload, Hang))
	{
		AircraftDrop_DestroyRopeSling();
		bM_NetHangsOnRopes = false;
		return;
	}
	// The host says where the vehicle hangs, so it may not swing by itself here.
	Ropes->SnapPayloadToRest();
}

void AAircraftMaster::NetCopy_OpenBay()
{
	int32 Bay = INDEX_NONE;
	UAircraftOwnerComp* const Base = UAircraftOwnerComp::NetCopy_FindBay(*this, Bay);
	if (Base != M_NetBayOwner.Get() || Bay != M_NetBay)
	{
		NetCopy_CloseBay();
	}
	if (not IsValid(Base))
	{
		return;
	}
	M_NetBayOwner = Base;
	M_NetBay = Bay;
	Base->NetCopy_MoveDoor(Bay, true);
}

void AAircraftMaster::NetCopy_CloseBay()
{
	if (auto* const Base = M_NetBayOwner.Get())
	{
		Base->NetCopy_MoveDoor(M_NetBay, false);
	}
	M_NetBayOwner.Reset();
	M_NetBay = INDEX_NONE;
}

void AAircraftMaster::NetCopy_PlayDropOff(UWorld& World, const int32 SoundKey, const FVector& Location)
{
	for (TObjectIterator<UGA_AircraftDrop> Ability; Ability; ++Ability)
	{
		const auto& Settings = Ability->GetAircraftDropSettings();
		if (SoundKey != 0 && RTSNetLoadedAsset::Key(Settings.DropOffSound) == SoundKey)
		{
			UGameplayStatics::PlaySoundAtLocation(&World, Settings.DropOffSound, Location, FRotator::ZeroRotator,
				1.f, 1.f, 0.f, Settings.DropOffSoundAttenuation, Settings.DropOffSoundConcurrency);
			return;
		}
	}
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
	const bool bOnRopes = bM_NetHangsOnRopes || (IsValid(M_CargoRopeSling) && NetCopy_GetPayload() != nullptr);
	Out[0] = uint8(M_LandedState) | (bPreparing ? Preparing : 0) | (bOnRopes ? OnRopes : 0);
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
	const auto State = EAircraftLandingState(Data[0] & ~(Timed | Preparing | OnRopes));
	bM_NetHangsOnRopes = (Data[0] & OnRopes) != 0;
	const bool bPreparing = (Data[0] & Preparing) != 0;
	M_NetFlightSeconds = Data.Num() == 2 ? Data[1] / Tenths : 0.f;
	if (State == M_LandedState && bPreparing == bM_NetPreparing)
	{
		return;
	}
	bM_NetPreparing = bPreparing;
	const EAircraftLandingState Previous = M_LandedState;
	M_LandedState = State;
	UpdateAircraftAnimationWithLandedState();
	const float Seconds = M_NetFlightSeconds;
	if (bPreparing)
	{
		NetCopy_OpenBay();
		M_AnimInstAircraft->OnPrepareVto(Seconds);
		VerticalText_PrepTakeOff();
		return;
	}
	switch (State)
	{
	case EAircraftLandingState::WaitForBayToOpen:
		NetCopy_OpenBay();
		VerticalText_WaitForLanding();
		M_AnimInstAircraft->OnWaitForLanding();
		break;
	case EAircraftLandingState::VerticalTakeOff:
		NetCopy_OpenBay();
		M_AnimInstAircraft->OnVtoStart(Seconds);
		break;
	case EAircraftLandingState::VerticalLanding:
		NetCopy_OpenBay();
		M_AnimInstAircraft->OnStartLanding(Seconds);
		break;
	case EAircraftLandingState::Airborne:
		M_AnimInstAircraft->OnVtoComplete();
		if (Previous == EAircraftLandingState::WaitForBayToOpen)
		{
			// A new order called the landing off.
			NetCopy_CloseBay();
		}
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
	NetCopy_CloseBay();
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
	if (not NetCopy_TryStartImpactStage(Point))
	{
		Impact_SpawnEffects(Point, FVector::UpVector);
		Impact_HideAircraft();
	}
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

bool UAircraftDeathComponent::NetCopy_TryStartImpactStage(const FVector& Point)
{
	// The same condition as the host's: one that stood parked, or fell without its pieces, blows up on the spot.
	if (bM_WasParked || not M_Wreck.IsValid() || not M_Wreck->GetIsCarriedWreckShown()
		|| not M_Wreck->GetHasHeldPieces())
	{
		return false;
	}
	M_Wreck->NetCopy_SetIsStagedHere();
	FRTSNetCues::ProofSome(GetOwner(), TEXT("crash_staged"));
	Impact_HideAircraft();
	StartImpactStage(Point, FVector::UpVector);
	return true;
}

void UAircraftDeathComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bM_IsImpactStaging && not bM_HullFinished && FRTSNetRole::GetIsConnectedClient(*this))
	{
		// The host took the aircraft away early: its wreck must not hang in the air.
		ImpactStage_FinishHull();
	}
	Super::EndPlay(EndPlayReason);
}

void UAircraftDeathComponent::FinishImpactStage()
{
	bM_IsImpactStaging = false;
	SetComponentTickEnabled(false);
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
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
