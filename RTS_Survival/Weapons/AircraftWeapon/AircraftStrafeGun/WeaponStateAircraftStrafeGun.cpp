// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/WeaponStateAircraftStrafeGun.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "LandscapeProxy.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "TimerManager.h"
#include "RTS_Survival/Audio/AircraftGuns/AircraftGunAudioPlayer.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadSuppressed.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/Physics/FRTS_PhysicsHelper.h"
#include "RTS_Survival/Physics/RTSSurfaceSubtypes.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/AircraftStrafeShotRecorder.h"
#include "RTS_Survival/Weapons/BulletStream/BulletStreamComponent.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponOwner/WeaponOwner.h"
namespace AircraftStrafeGunPrivate
{
	// Normal distribution sample clamped to +-MaxSigma (Box-Muller).
	float GetClampedGaussian(const float MaxSigma, FRandomStream* Stream = nullptr)
	{
		const float UniformA = FMath::Max((Stream ? Stream->FRand() : FMath::FRand()), UE_SMALL_NUMBER);
		const float UniformB = (Stream ? Stream->FRand() : FMath::FRand());
		const float Gaussian = FMath::Sqrt(-2.f * FMath::Loge(UniformA)) * FMath::Cos(2.f * PI * UniformB);
		return FMath::Clamp(Gaussian, -MaxSigma, MaxSigma);
	}
	// A turret is an actor of its own, attached to its vehicle.
	const AActor& GetWholeUnit(const AActor& Part)
	{
		const AActor* Whole = &Part;
		while (IsValid(Whole->GetAttachParentActor()))
		{
			Whole = Whole->GetAttachParentActor();
		}
		return *Whole;
	}
	FVector GetFlatDirection(const FVector& Direction, const FVector& Fallback)
	{
		const FVector Flat = FVector(Direction.X, Direction.Y, 0.f).GetSafeNormal();
		return Flat.IsNearlyZero() ? Fallback : Flat;
	}

	// More volleys than any magazine holds: the burst takes what is left in it and ends with the dive.
	constexpr int32 WholeMagazine = 1000;

	// The Ho 229's twin MK 108: one run must kill a T-34. 600 rounds a minute is what their fire loop is baked at; the
	// guns sit 2.6 m apart. A run puts 9 or 10 rounds through a T-34 and 4 on the worst one in a hundred: 4 must do, also
	// when the damage flux is against it.
	constexpr FTankKillerCannon Mk108{
		.VolleyIntervalSeconds = 0.1f, .MinCrossTrackSigmaCm = 55.f, .WingGunSpacingKept = 0.25f,
		.VehicleDamageMlt = 3.1f, .RoundSpeedCmPerSecond = 14000.f, .StreamStyle = EBulletStreamStyle::AircraftCannon30,
		.OtherGunsVolleyIntervalSeconds = 0.f, .bReturnsAtOnce = false
	};

	// The Il-2's twin VYa-23, 5 m apart: weaker than the Ho 229. With its rockets a pair of Il-2s destroys one Panzer IV
	// in a pass, or takes about a third of a Tiger's health (-Il2AttackRunValidate measures both).
	FTankKillerCannon GetVya23()
	{
		FTankKillerCannon Cannon{
			.VolleyIntervalSeconds = 0.12f, .MinCrossTrackSigmaCm = 55.f, .WingGunSpacingKept = 0.15f,
			.VehicleDamageMlt = 1.3f, .RoundSpeedCmPerSecond = 19000.f,
			.StreamStyle = EBulletStreamStyle::AircraftCannon23,
			.OtherGunsVolleyIntervalSeconds = 0.15f, .bReturnsAtOnce = true
		};
#if RTS_WITH_MAP_TESTS
		FParse::Value(FCommandLine::Get(), TEXT("Il2CannonDamageMlt="), Cannon.VehicleDamageMlt);
#endif
		return Cannon;
	}
}

const FTankKillerCannon* UWeaponStateAircraftStrafeGun::FindTankKillerCannon(const EWeaponName WeaponName)
{
	static const FTankKillerCannon Vya23 = AircraftStrafeGunPrivate::GetVya23();
	switch (WeaponName)
	{
	case EWeaponName::MK108_30MM_Horten:
		return &AircraftStrafeGunPrivate::Mk108;
	case EWeaponName::VYa_23MM_Il2:
		return &Vya23;
	default:
		return nullptr;
	}
}
bool UWeaponStateAircraftStrafeGun::GetIsLegacyAircraftGunsRequested()
{
	static const bool bIsLegacyRequested = FParse::Param(FCommandLine::Get(), TEXT("AircraftStrafeLegacyGuns"));
	return bIsLegacyRequested;
}
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/WeaponStateAircraftStrafeGun_FireWeaponSystem.inl"
void UWeaponStateAircraftStrafeGun::CreateLaunchVfx(
	const FVector& LaunchLocation,
	const FVector& ForwardVector,
	const bool bCreateShellCase)
{
	// The stream draws a flash at both muzzles for every round.
	const TGuardValue<UNiagaraSystem*> LaunchEffect(
		M_WeaponVfx.LaunchEffectSettings.LaunchEffect,
		M_CannonStream.IsValid() ? nullptr : M_WeaponVfx.LaunchEffectSettings.LaunchEffect);
	UAircraftGunAudioPlayer* const GunAudio = GetOrCreateGunAudio();
	if (GunAudio == nullptr)
	{
		Super::CreateLaunchVfx(LaunchLocation, ForwardVector, bCreateShellCase);
		return;
	}
	// The fire loop is the sound of every volley; the Blueprint's single shot would only stutter on top of it.
	USoundCue* const BlueprintLaunchSound = M_WeaponVfx.LaunchSound;
	M_WeaponVfx.LaunchSound = nullptr;
	Super::CreateLaunchVfx(LaunchLocation, ForwardVector, bCreateShellCase);
	M_WeaponVfx.LaunchSound = BlueprintLaunchSound;
	GunAudio->OnVolleyFired();
}
UAircraftGunAudioPlayer* UWeaponStateAircraftStrafeGun::GetOrCreateGunAudio()
{
	if (bM_HasTriedCreatingGunAudio)
	{
		return M_GunAudio;
	}
	if (not IsValid(MeshComponent))
	{
		return nullptr;
	}
	bM_HasTriedCreatingGunAudio = true;
	// Anything of 30 mm uses the heavy cannon set (the Ho 229's MK 108), smaller strafe cannons the strafe cannon set
	// (the Il-2's 23 mm VYa volleys), rifle-calibre MGs the MG set.
	const UAircraftGunAudioDataAsset* const AudioData = UAircraftGunAudioDataAsset::Get();
	const EAircraftGunAudioKind Kind = AudioData != nullptr
		                                   ? AudioData->GetStrafeGunKind(GetIsStrafeCannon(WeaponData.WeaponName),
		                                                                 WeaponData.WeaponCalibre)
		                                   : EAircraftGunAudioKind::MachineGun;
	M_GunAudio = UAircraftGunAudioPlayer::Create(this, Kind, MeshComponent,
	                                             M_FireSocketNames.Num(),
	                                             GetNameSafe(MeshComponent->GetOwner()) + TEXT(".") + GetName());
	return M_GunAudio;
}
void UWeaponStateAircraftStrafeGun::ApplyTankKillerFireMode(FInitWeaponStateMultiTrace& Parameters)
{
	using AircraftStrafeGunPrivate::WholeMagazine;
	const FTankKillerCannon* const Cannon = FindTankKillerCannon(Parameters.GetWeaponNameEnum());
	if (Cannon == nullptr)
	{
		return;
	}
	Parameters.WeaponBurstMode = EWeaponFireMode::RandomBurst;
	Parameters.MinBurstAmount = WholeMagazine;
	Parameters.SingleBurstAmountMaxBurstAmount = WholeMagazine;
	Parameters.BurstCooldown = Cannon->VolleyIntervalSeconds;
	Parameters.CreateShellCasingOnEveryRandomBurst = true;
}

void UWeaponStateAircraftStrafeGun::FireThroughWholeDive(const float VolleyIntervalSeconds)
{
	SetRandomBurstMode(AircraftStrafeGunPrivate::WholeMagazine, VolleyIntervalSeconds);
}

float UWeaponStateAircraftStrafeGun::GetRoundSpeed() const
{
	const FTankKillerCannon* const Cannon = M_CannonStream.IsValid() ? GetTankKiller() : nullptr;
	return Cannon != nullptr
		       ? Cannon->RoundSpeedCmPerSecond
		       : static_cast<float>(DeveloperSettings::GamePlay::Projectile::SmallArmsProjectileSpeed);
}

float UWeaponStateAircraftStrafeGun::GetRoundFlightSeconds(const FVector& From, const FVector& To) const
{
	return FVector::Dist(From, To) / GetRoundSpeed();
}

void UWeaponStateAircraftStrafeGun::InitCannonStream()
{
	const FTankKillerCannon* const Cannon = GetTankKiller();
	if (Cannon == nullptr || M_CannonStream.IsValid() || not IsValid(World) || not IsValid(MeshComponent)
		|| not IsValid(MeshComponent->GetOwner()) || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	UBulletStreamComponent* const Stream = NewObject<UBulletStreamComponent>(MeshComponent->GetOwner());
	Stream->SetupAttachment(MeshComponent);
	Stream->Configure(M_WeaponVfx, Cannon->VolleyIntervalSeconds, Cannon->StreamStyle);
	Stream->RegisterComponent();
	M_CannonStream = Stream;
}

void UWeaponStateAircraftStrafeGun::FireTracerProjectile(
	const FVector& LaunchLocation,
	const FVector& EndLocation,
	const float ProjectileLaunchTime) const
{
	if (UBulletStreamComponent* const Stream = M_CannonStream.Get())
	{
		// Air to air: the trace path drew the hit already.
		Stream->EmitCannonRound(LaunchLocation, EndLocation, false, ProjectileLaunchTime,
		                        GetRoundFlightSeconds(LaunchLocation, EndLocation));
		return;
	}
	Super::FireTracerProjectile(LaunchLocation, EndLocation, ProjectileLaunchTime);
}

bool UWeaponStateAircraftStrafeGun::GetShouldUseRegularMultiTrace() const
{
	if (GetIsLegacyAircraftGunsRequested() || not WeaponOwner.GetObject())
	{
		return true;
	}
	// Air-to-air: the guns keep converging on the other aircraft.
	return IsValid(Cast<AAircraftMaster>(WeaponOwner->GetTargetActor(WeaponIndex)));
}
FVector UWeaponStateAircraftStrafeGun::GetAimLocation() const
{
	if (bM_NetClient)
	{
		return ExplicitAimPoint;
	}
	// The owner cycles its aim over points on a unit; the narrow zone of the tank killer goes on a vehicle's middle.
	const ATankMaster* const Vehicle = GetIsTankKiller()
		                                   ? Cast<ATankMaster>(WeaponOwner->GetTargetActor(WeaponIndex))
		                                   : nullptr;
	return IsValid(Vehicle)
		       ? GetAimPointOnVehicle(*Vehicle, GetGunsCentre())
		       : WeaponOwner->GetTargetLocation(WeaponIndex);
}

FVector UWeaponStateAircraftStrafeGun::GetAimPointOnVehicle(const AActor& Vehicle, const FVector& AircraftLocation)
{
	const FVector Location = Vehicle.GetActorLocation();
	return Location + AircraftStrafeGunPrivate::GetFlatDirection(Location - AircraftLocation, FVector::ZeroVector)
		* AircraftStrafeGunSettings::TankKillerAimPastMiddleCm;
}

bool UWeaponStateAircraftStrafeGun::ComputeStrafeGunAim(FStrafeGunAim& OutAim) const
{
	using namespace AircraftStrafeGunSettings;
	if (not IsValid(World) || not IsValid(MeshComponent) || not IsValid(MeshComponent->GetOwner()))
	{
		return false;
	}
	const FRotator NoseRotation = MeshComponent->GetOwner()->GetActorRotation();
	// Reading the fire direction advances the owner's aim point cycling over an actor target; the direction itself
	// is replaced by the gun line below.
	if (not bM_NetClient)
	{
		(void)WeaponOwner->GetFireDirection(WeaponIndex);
	}
	const FVector TargetLocation = GetAimLocation();
	OutAim.GunsCentre = GetGunsCentre();
	const FVector DesiredDirection = (TargetLocation - OutAim.GunsCentre).GetSafeNormal();
	OutAim.GunLineDirection = DesiredDirection.IsNearlyZero()
		                          ? NoseRotation.Vector()
		                          : ClampDirectionToNoseCone(DesiredDirection, NoseRotation);
	OutAim.FlightForward2D = AircraftStrafeGunPrivate::GetFlatDirection(
		NoseRotation.Vector(), AircraftStrafeGunPrivate::GetFlatDirection(OutAim.GunLineDirection, FVector::ForwardVector));
	OutAim.FlightRight2D = FVector::CrossProduct(FVector::UpVector, OutAim.FlightForward2D);
	const float Reach = WeaponData.Range * DeveloperSettings::GameBalance::Ranges::TraceSimulationRangeMlt
		* GetFlightRangeMltForCurrentTarget();
	const float HeightAboveAimPlane = OutAim.GunsCentre.Z - TargetLocation.Z;
	const float DescentPerCm = -OutAim.GunLineDirection.Z;
	const float DistanceToAimPlane = DescentPerCm > UE_KINDA_SMALL_NUMBER && HeightAboveAimPlane > 0.f
		                                 ? HeightAboveAimPlane / DescentPerCm
		                                 : TNumericLimits<float>::Max();
	OutAim.bReachesGround = DistanceToAimPlane <= Reach;
	OutAim.SlantDistance = FMath::Min(DistanceToAimPlane, Reach);
	OutAim.AimCentre = OutAim.GunsCentre + OutAim.GunLineDirection * OutAim.SlantDistance;
	// A round coming in at angle a covers 1/sin(a) as much ground along its path as across it.
	OutAim.AlongTrackStretch = FMath::Clamp(1.f / FMath::Max(DescentPerCm, UE_KINDA_SMALL_NUMBER), 1.f,
	                                        MaxAlongTrackStretch);
	const float Inaccuracy = FMath::Clamp(1.f - WeaponData.Accuracy / 100.f, 0.f, 1.f);
	const FTankKillerCannon* const Cannon = GetTankKiller();
	OutAim.CrossTrackSigma = FMath::Max(
		Cannon != nullptr ? Cannon->MinCrossTrackSigmaCm : MinCrossTrackSigmaCm,
		CrossTrackSigmaAtReferenceCm * Inaccuracy * OutAim.SlantDistance / ReferenceDistanceCm);
	return true;
}
FVector UWeaponStateAircraftStrafeGun::ClampDirectionToNoseCone(
	const FVector& DesiredDirection,
	const FRotator& NoseRotation) const
{
	using namespace AircraftStrafeGunSettings;
	const FVector LocalDirection = NoseRotation.UnrotateVector(DesiredDirection);
	const float YawDeg = FMath::RadiansToDegrees(FMath::Atan2(LocalDirection.Y, LocalDirection.X));
	const float PitchDeg = FMath::RadiansToDegrees(
		FMath::Atan2(LocalDirection.Z, FVector2D(LocalDirection.X, LocalDirection.Y).Size()));
	const FRotator ClampedLocal(
		FMath::Clamp(PitchDeg, -MaxDepressionBelowNoseDeg, MaxElevationAboveNoseDeg),
		FMath::Clamp(YawDeg, -MaxYawFromNoseDeg, MaxYawFromNoseDeg),
		0.f);
	return NoseRotation.RotateVector(ClampedLocal.Vector());
}
FVector UWeaponStateAircraftStrafeGun::GetGunsCentre() const
{
	FVector Sum = FVector::ZeroVector;
	int32 SocketCount = 0;
	for (const FName& SocketName : M_FireSocketNames)
	{
		if (not MeshComponent->DoesSocketExist(SocketName))
		{
			continue;
		}
		Sum += MeshComponent->GetSocketLocation(SocketName);
		++SocketCount;
	}
	return SocketCount > 0 ? Sum / SocketCount : MeshComponent->GetComponentLocation();
}
FVector UWeaponStateAircraftStrafeGun::SampleBeatenZonePoint(
	const FStrafeGunAim& Aim,
	const FVector& MuzzleLocation, FRandomStream* Stream) const
{
	using namespace AircraftStrafeGunSettings;
	const float AlongTrackSigma = Aim.CrossTrackSigma * Aim.AlongTrackStretch;
	const FTankKillerCannon* const Cannon = GetTankKiller();
	const float WingGunOffset = FVector::DotProduct(MuzzleLocation - Aim.GunsCentre, Aim.FlightRight2D)
		* (Cannon != nullptr ? Cannon->WingGunSpacingKept : WingGunSpacingKeptOnGround);
	const float CrossTrackOffset = WingGunOffset
		+ AircraftStrafeGunPrivate::GetClampedGaussian(MaxSigmaClamp, Stream) * Aim.CrossTrackSigma;
	const float AlongTrackOffset = AircraftStrafeGunPrivate::GetClampedGaussian(MaxSigmaClamp, Stream) * AlongTrackSigma;
	return Aim.AimCentre + Aim.FlightRight2D * CrossTrackOffset + Aim.FlightForward2D * AlongTrackOffset;
}
void UWeaponStateAircraftStrafeGun::PlanVolley(const FStrafeGunAim& Aim, FStrafeVolley& OutVolley)
{
	FRandomStream Stream(OutVolley.Seed);
	FRandomStream* const Samples = FRTSNetRole::GetIsNetworkedMatch(World) ? &Stream : nullptr;
	OutVolley.Aim = Aim;
	OutVolley.LaunchTime = World->GetTimeSeconds();
	OutVolley.Rounds.Reserve(M_FireSocketNames.Num());
	for (const FName& SocketName : M_FireSocketNames)
	{
		FStrafeRoundPlan Round;
		Round.LaunchLocation = GetLaunchAndForwardVectorForSocket(SocketName).Key;
		Round.AimPoint = SampleBeatenZonePoint(Aim, Round.LaunchLocation, Samples);
		OutVolley.Rounds.Add(Round);
	}
}
void UWeaponStateAircraftStrafeGun::RequestGroundProbe(const FStrafeVolley& Volley)
{
	using namespace AircraftStrafeGunSettings;
	const FVector ProbeStart = Volley.Aim.AimCentre + FVector::UpVector * GroundProbeAboveCm;
	const FVector ProbeEnd = Volley.Aim.AimCentre - FVector::UpVector * GroundProbeBelowCm;
	FCollisionQueryParams ProbeParams(FName(TEXT("AircraftStrafeGroundProbe")), false, nullptr);
	ProbeParams.bReturnPhysicalMaterial = true;
	AppendIgnoredActorsToQuery(ProbeParams);
	FTraceDelegate ProbeDelegate;
	TWeakObjectPtr<UWeaponStateAircraftStrafeGun> WeakThis(this);
	ProbeDelegate.BindLambda([WeakThis, Volley](const FTraceHandle& TraceHandle, FTraceDatum& TraceDatum) -> void
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->OnGroundProbeComplete(TraceDatum, Volley);
	});
	// Landscape and static scenery only: the probe must find the ground under the units, not a unit's roof.
	World->AsyncLineTraceByObjectType(EAsyncTraceType::Single, ProbeStart, ProbeEnd,
	                                  FCollisionObjectQueryParams(ECC_WorldStatic), ProbeParams, &ProbeDelegate);
}
void UWeaponStateAircraftStrafeGun::OnGroundProbeComplete(const FTraceDatum& TraceDatum, const FStrafeVolley& Volley)
{
	FStrafeGroundPlane Ground;
	Ground.Point = Volley.Aim.AimCentre;
#if RTS_WITH_MAP_TESTS
	FAircraftStrafeShotRecorder::RecordGroundProbe(TraceDatum.OutHits.Num() > 0);
#endif
	if (TraceDatum.OutHits.Num() > 0)
	{
		const FHitResult& GroundHit = TraceDatum.OutHits[0];
		Ground.Point = GroundHit.ImpactPoint;
		Ground.Normal = GroundHit.ImpactNormal;
		Ground.PhysicalMaterial = GroundHit.PhysMaterial;
		Ground.Surface = UAircraftStrafeImpactBatcher::GetSurfaceForPhysicalSurface(
			FRTS_PhysicsHelper::GetRTSSurfaceType(GroundHit.PhysMaterial));
		Ground.Landscape = Cast<ALandscapeProxy>(GroundHit.GetActor());
	}
	ResolveVolley(Volley, &Ground);
}
FVector UWeaponStateAircraftStrafeGun::ProjectOntoGround(const FVector& Point, const FStrafeGroundPlane& Ground) const
{
	if (ALandscapeProxy* Landscape = Ground.Landscape.Get())
	{
		const TOptional<float> SurfaceHeight = Landscape->GetHeightAtLocation(Point);
		if (SurfaceHeight.IsSet())
		{
			return FVector(Point.X, Point.Y, SurfaceHeight.GetValue());
		}
	}
	const float NormalZ = FMath::Max(Ground.Normal.Z, AircraftStrafeGunSettings::MinGroundNormalZ);
	const float HeightOnPlane = Ground.Point.Z - (Ground.Normal.X * (Point.X - Ground.Point.X)
		+ Ground.Normal.Y * (Point.Y - Ground.Point.Y)) / NormalZ;
	return FVector(Point.X, Point.Y, HeightOnPlane);
}
void UWeaponStateAircraftStrafeGun::ResolveVolley(const FStrafeVolley& Volley, const FStrafeGroundPlane* Ground)
{
	if (not IsValid(World))
	{
		return;
	}
	if (FRTSNetRole::GetIsNetworkedMatch(World) && not bM_NetClient)
	{
		const auto Source = RTSWeaponReplay::Source(*this);
		if (IsValid(Source.Owner))
		{
			const int16 Height = Ground ? int16(FMath::Clamp(FMath::RoundToInt(Ground->Point.Z), -32767, 32767)) : MIN_int16;
			FRTSNetEventNotes::NoteStrafeVolley(*Source.Owner, Source.Weapon, Volley.Aim.AimCentre, Height, Volley.Seed);
		}
	}
	constexpr int32 SpurtSeedOffset = MAX_uint16 + 1;
	FRandomStream SpurtStream(Volley.Seed + SpurtSeedOffset);
	FRandomStream* const Samples = FRTSNetRole::GetIsNetworkedMatch(World) ? &SpurtStream : nullptr;
	const TArray<FStrafeUnitCandidate> Candidates = Ground != nullptr
		                                                ? FindUnitsUnderVolley(Volley, *Ground)
		                                                : TArray<FStrafeUnitCandidate>();
	const TSharedPtr<const FNearMissSoldiers> NearMissSoldiers = bM_NetClient ? TSharedPtr<const FNearMissSoldiers>() : CollectNearMissSoldiers(Candidates);
	for (const FStrafeRoundPlan& RoundPlan : Volley.Rounds)
	{
		FStrafeRoundInFlight Round;
		Round.NearMissSoldiers = NearMissSoldiers;
		Round.LaunchLocation = RoundPlan.LaunchLocation;
		Round.AimCentre = Volley.Aim.AimCentre;
		Round.FlightForward2D = Volley.Aim.FlightForward2D;
		Round.LaunchTime = Volley.LaunchTime;
		Round.ImpactLocation = RoundPlan.AimPoint + (RoundPlan.AimPoint - RoundPlan.LaunchLocation).GetSafeNormal()
			* AircraftStrafeGunSettings::TraceOvershootCm;
		if (Ground != nullptr)
		{
			const FVector GroundPoint = ProjectOntoGround(RoundPlan.AimPoint, *Ground);
			Round.bHasImpact = true;
			Round.ImpactLocation = GroundPoint;
			Round.ImpactNormal = Ground->Normal;
			Round.Surface = Ground->Surface;
			Round.GroundMaterial = Ground->PhysicalMaterial;
			// The guest finds the unit as well, only to draw the hit on it.
			const FStrafeUnitCandidate* Unit = nullptr;
			FVector TraceEndPoint = RoundPlan.AimPoint;
			if (GetIsTankKiller())
			{
				// Along the round's own line, not down to the probed ground: that can be the top of a rock or a tree
				// beside the tank, and the line to it passes over the turret.
				Unit = FindVehicleOnFlightLine(
					Candidates, RoundPlan.LaunchLocation,
					TraceEndPoint + (TraceEndPoint - RoundPlan.LaunchLocation).GetSafeNormal()
					* AircraftStrafeGunSettings::UnitHitTraceOvershootCm);
			}
			if (Unit == nullptr)
			{
				Unit = FindUnitUnderPoint(Candidates, GroundPoint);
				TraceEndPoint = GroundPoint;
			}
			FHitResult UnitHit;
			const bool bHitsUnit = Unit != nullptr && Unit->Actor.IsValid()
				&& TraceRoundIntoUnit(RoundPlan, TraceEndPoint, *Unit->Actor, UnitHit);
#if RTS_WITH_MAP_TESTS
			if (not bHitsUnit && GetIsTankKiller() && not bM_NetClient)
			{
				LogTankKillerMiss(RoundPlan, GroundPoint, Unit != nullptr ? Unit->Actor.Get() : nullptr, UnitHit);
			}
#endif
			if (bHitsUnit)
			{
				Round.UnitHits.Add(UnitHit);
				Round.ImpactLocation = UnitHit.ImpactPoint;
				Round.ImpactNormal = UnitHit.ImpactNormal;
				if (GetIsTankKiller())
				{
					// The hit is settled as the round leaves; it is drawn where the driving vehicle will be by then.
					Round.ImpactLocation += AircraftStrafeGunPrivate::GetWholeUnit(*Unit->Actor).GetVelocity()
						* GetRoundFlightSeconds(Round.LaunchLocation, UnitHit.ImpactPoint);
				}
			}
			AddExtraSpurts(Volley, *Ground, Round, Samples);
		}
#if RTS_WITH_MAP_TESTS
		// The ground probe answers a frame later; the aircraft can be destroyed in between.
		if (IsValid(MeshComponent) && IsValid(MeshComponent->GetOwner()))
		{
			FAircraftStrafeShotRecorder::RecordShot(
				this, Round.LaunchLocation, Round.ImpactLocation - Round.LaunchLocation,
				MeshComponent->GetOwner()->GetActorForwardVector(), Round.AimCentre);
		}
#endif
		// The tracer starts at once; impact and damage wait until it gets there.
		const float FlightSeconds = GetRoundFlightSeconds(Round.LaunchLocation, Round.ImpactLocation);
		if (UBulletStreamComponent* const Stream = M_CannonStream.Get())
		{
			Stream->EmitCannonRound(Round.LaunchLocation, Round.ImpactLocation, Round.bHasImpact, Round.LaunchTime,
			                        FlightSeconds);
		}
		else
		{
			FireTracerProjectile(Round.LaunchLocation, Round.ImpactLocation, Round.LaunchTime);
		}
		Round.ArrivalTime = Round.LaunchTime + FlightSeconds;
		QueueRoundArrival(MoveTemp(Round));
	}
}
TArray<UWeaponStateAircraftStrafeGun::FStrafeUnitCandidate> UWeaponStateAircraftStrafeGun::FindUnitsUnderVolley(
	const FStrafeVolley& Volley,
	const FStrafeGroundPlane& Ground) const
{
	TArray<FStrafeUnitCandidate> Candidates;
	float ZoneRadius = 0.f;
	for (const FStrafeRoundPlan& Round : Volley.Rounds)
	{
		ZoneRadius = FMath::Max(ZoneRadius, FVector::Dist2D(Round.AimPoint, Ground.Point));
	}
	// The object channels hostile units can be on; allied AI units share one with hostile ones, so each overlap is
	// checked against its owner below.
	FCollisionObjectQueryParams ObjectQueryParams;
	FRTSPlayerCollision::AddObjectTypesForOverlapLogic(
		ObjectQueryParams, FRTSPlayerCollision::GetOverlapLogicForHostilesOf(OwningPlayer));
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AircraftStrafeUnitSearch), false);
	AppendIgnoredActorsToQuery(QueryParams);
	TArray<FOverlapResult> Overlaps;
	// The probed ground can be a roof or a tree top far above the vehicle the tank killer aims at.
	const FVector SearchCentre = GetIsTankKiller() ? Volley.Aim.AimCentre : Ground.Point;
	World->OverlapMultiByObjectType(Overlaps, SearchCentre, FQuat::Identity, ObjectQueryParams,
	                                FCollisionShape::MakeSphere(ZoneRadius + AircraftStrafeGunSettings::UnitSearchMarginCm),
	                                QueryParams);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* OverlapActor = Overlap.GetActor();
		const bool bIsKnown = Candidates.ContainsByPredicate([OverlapActor](const FStrafeUnitCandidate& Candidate)
		{
			return Candidate.Actor.Get() == OverlapActor;
		});
		if (not IsValid(OverlapActor) || bIsKnown)
		{
			continue;
		}
		if (not FRTSPlayerCollision::IsHitDamageableByPlayer(OverlapActor, Overlap.GetComponent(), OwningPlayer))
		{
			continue;
		}
		FStrafeUnitCandidate Candidate;
		Candidate.Actor = OverlapActor;
		Candidate.ActorTransform = OverlapActor->GetActorTransform();
		Candidate.LocalBounds = OverlapActor->CalculateComponentsBoundingBoxInLocalSpace(false);
		Candidates.Add(Candidate);
	}
	return Candidates;
}
const UWeaponStateAircraftStrafeGun::FStrafeUnitCandidate* UWeaponStateAircraftStrafeGun::FindUnitUnderPoint(
	const TArray<FStrafeUnitCandidate>& Candidates,
	const FVector& GroundPoint) const
{
	for (const FStrafeUnitCandidate& Candidate : Candidates)
	{
		if (not Candidate.LocalBounds.IsValid)
		{
			continue;
		}
		const FVector LocalPoint = Candidate.ActorTransform.InverseTransformPosition(GroundPoint);
		const bool bIsInsideFootprint = LocalPoint.X >= Candidate.LocalBounds.Min.X
			&& LocalPoint.X <= Candidate.LocalBounds.Max.X
			&& LocalPoint.Y >= Candidate.LocalBounds.Min.Y
			&& LocalPoint.Y <= Candidate.LocalBounds.Max.Y;
		if (bIsInsideFootprint)
		{
			return &Candidate;
		}
	}
	return nullptr;
}
const UWeaponStateAircraftStrafeGun::FStrafeUnitCandidate* UWeaponStateAircraftStrafeGun::FindVehicleOnFlightLine(
	const TArray<FStrafeUnitCandidate>& Candidates,
	const FVector& LaunchLocation,
	const FVector& EndPoint) const
{
	const FStrafeUnitCandidate* FirstVehicle = nullptr;
	float FirstHitTime = TNumericLimits<float>::Max();
	for (const FStrafeUnitCandidate& Candidate : Candidates)
	{
		if (not Candidate.LocalBounds.IsValid || not Candidate.Actor.IsValid() || Candidate.Actor->IsA<ASquadUnit>())
		{
			continue;
		}
		FVector HitLocation;
		FVector HitNormal;
		float HitTime = 0.f;
		const bool bIsOnLine = FMath::LineExtentBoxIntersection(
			Candidate.LocalBounds, Candidate.ActorTransform.InverseTransformPosition(LaunchLocation),
			Candidate.ActorTransform.InverseTransformPosition(EndPoint), FVector::ZeroVector, HitLocation, HitNormal,
			HitTime);
		if (bIsOnLine && HitTime < FirstHitTime)
		{
			FirstHitTime = HitTime;
			FirstVehicle = &Candidate;
		}
	}
	return FirstVehicle;
}

bool UWeaponStateAircraftStrafeGun::TraceRoundIntoUnit(
	const FStrafeRoundPlan& Round,
	const FVector& GroundPoint,
	const AActor& Unit,
	FHitResult& OutHit) const
{
	// Only rounds already known to land on a unit trace, and only to find its surface: the armour check needs the
	// plate, the angle and the physical material of the hit.
	const FVector Direction = (GroundPoint - Round.LaunchLocation).GetSafeNormal();
	const FVector TraceEnd = GroundPoint + Direction * AircraftStrafeGunSettings::UnitHitTraceOvershootCm;
	FCollisionQueryParams TraceParams(FName(TEXT("AircraftStrafeUnitHit")), false, nullptr);
	TraceParams.bReturnPhysicalMaterial = true;
	AppendIgnoredActorsToQuery(TraceParams);
	if (not World->LineTraceSingleByChannel(OutHit, Round.LaunchLocation, TraceEnd, TraceChannel, TraceParams))
	{
		return false;
	}
	// Only a hit on this unit (or a part attached to it, like a turret) counts; anything else in front of it, a
	// wall or the ground, takes the round and it stays a ground impact.
	for (const AActor* HitActor = OutHit.GetActor(); IsValid(HitActor); HitActor = HitActor->GetAttachParentActor())
	{
		if (HitActor == &Unit)
		{
			return true;
		}
	}
	if (not GetIsTankKiller() || not IsValid(OutHit.GetActor()))
	{
		return false;
	}
	// The unit may be the turret, an actor of its own, while the round strikes the hull under it: the same vehicle.
	using AircraftStrafeGunPrivate::GetWholeUnit;
	return &GetWholeUnit(*OutHit.GetActor()) == &GetWholeUnit(Unit);
}
void UWeaponStateAircraftStrafeGun::AddExtraSpurts(
	const FStrafeVolley& Volley,
	const FStrafeGroundPlane& Ground,
	FStrafeRoundInFlight& Round, FRandomStream* Samples) const
{
	using namespace AircraftStrafeGunSettings;
	const float CrossSigma = Volley.Aim.CrossTrackSigma * ExtraSpurtSpreadShareOfZone;
	const float AlongSigma = CrossSigma * Volley.Aim.AlongTrackStretch;
	const FVector GroundImpact = ProjectOntoGround(Round.ImpactLocation, Ground);
	Round.ExtraSpurts.Reserve(ExtraSpurtsPerRound);
	for (int32 SpurtIndex = 0; SpurtIndex < ExtraSpurtsPerRound; ++SpurtIndex)
	{
		const FVector Offset = Volley.Aim.FlightRight2D * AircraftStrafeGunPrivate::GetClampedGaussian(MaxSigmaClamp, Samples) * CrossSigma
			+ Volley.Aim.FlightForward2D * AircraftStrafeGunPrivate::GetClampedGaussian(MaxSigmaClamp, Samples) * AlongSigma;
		Round.ExtraSpurts.Add(ProjectOntoGround(GroundImpact + Offset, Ground));
	}
}
void UWeaponStateAircraftStrafeGun::QueueRoundArrival(FStrafeRoundInFlight&& Round)
{
	if (M_RoundsInFlight.Num() >= AircraftStrafeGunSettings::MaxRoundsInFlight)
	{
		ApplyRoundImpact(Round);
		return;
	}
	M_RoundsInFlight.Add(MoveTemp(Round));
	StartArrivalTimerIfNeeded();
}
void UWeaponStateAircraftStrafeGun::StartArrivalTimerIfNeeded()
{
	if (not IsValid(World) || M_RoundsInFlight.IsEmpty())
	{
		return;
	}
	FTimerManager& TimerManager = World->GetTimerManager();
	if (TimerManager.IsTimerActive(M_ArrivalTimerHandle))
	{
		return;
	}
	// Looping while rounds are in the air; ApplyArrivedRounds stops it once the queue is empty. Bound to this object,
	// so the timer manager drops it if the weapon is destroyed.
	TimerManager.SetTimer(M_ArrivalTimerHandle,
	                      FTimerDelegate::CreateUObject(this, &UWeaponStateAircraftStrafeGun::ApplyArrivedRounds),
	                      AircraftStrafeGunSettings::ArrivalCheckIntervalSeconds, true);
}
void UWeaponStateAircraftStrafeGun::ApplyArrivedRounds()
{
	if (not IsValid(World))
	{
		return;
	}
	const float Now = World->GetTimeSeconds();
	// Taken out first: applying damage can run kill callbacks that must not see a half-edited queue.
	TArray<FStrafeRoundInFlight> ArrivedRounds;
	for (int32 RoundIndex = M_RoundsInFlight.Num() - 1; RoundIndex >= 0; --RoundIndex)
	{
		if (M_RoundsInFlight[RoundIndex].ArrivalTime > Now)
		{
			continue;
		}
		ArrivedRounds.Add(MoveTemp(M_RoundsInFlight[RoundIndex]));
		M_RoundsInFlight.RemoveAtSwap(RoundIndex);
	}
	for (const FStrafeRoundInFlight& ArrivedRound : ArrivedRounds)
	{
		ApplyRoundImpact(ArrivedRound);
	}
	if (M_RoundsInFlight.IsEmpty())
	{
		World->GetTimerManager().ClearTimer(M_ArrivalTimerHandle);
	}
}
void UWeaponStateAircraftStrafeGun::ApplyRoundImpact(const FStrafeRoundInFlight& Round)
{
#if RTS_WITH_MAP_TESTS
	if (IsValid(World))
	{
		FAircraftStrafeShotRecorder::RecordImpact(this, Round.bHasImpact, Round.LaunchLocation, Round.ImpactLocation,
		                                          Round.AimCentre, Round.FlightForward2D, Round.LaunchTime,
		                                          World->GetTimeSeconds());
	}
#endif
	if (not Round.bHasImpact)
	{
		// A round that flew past everything leaves no puff in the sky.
		return;
	}
	if (bM_NetClient && Round.UnitHits.IsEmpty())
	{
		DrawGroundImpact(Round);
		PlayRoundImpactSound(Round);
		return;
	}
	if (Round.UnitHits.Num() > 0)
	{
		// The regular trace path resolves armour, damage, kills and the hit's own impact effect.
#if RTS_WITH_MAP_TESTS
		LogUnitHitArmour(Round.UnitHits[0]);
#endif
		FTraceDatum UnitTrace;
		UnitTrace.OutHits = Round.UnitHits;
		ApplyQueuedRoundThroughTracePath(UnitTrace, Round);
		if (UAircraftStrafeImpactBatcher* Batcher = GetReadyStrafeImpactBatcher())
		{
			Batcher->AddImpact(EAircraftStrafeImpactGroup::Unit, Round.ImpactLocation, Round.ImpactNormal,
			                   WeaponData.WeaponCalibre, EAircraftStrafeImpactSurface::Metal);
		}
	}
	else
	{
		DrawGroundImpact(Round);
		ApplyNearMissDamage(Round);
	}
	if (bM_NetClient)
	{
		PlayRoundImpactSound(Round);
		return;
	}
	ApplySuppression(Round);
	if (GetUsesCannonSplash())
	{
		ApplyCannonSplash(Round);
		ApplyCannonInfantryDamage(Round);
	}
	PlayRoundImpactSound(Round);
}
float UWeaponStateAircraftStrafeGun::GetRadiusForWeaponCalibre(const float RadiusAtReferenceCalibreCm) const
{
	using namespace AircraftStrafeGunSettings;
	// Guards the division and the power against a calibre left at zero in the weapon data.
	constexpr float MinCalibreMm = 1.f;
	const float CalibreRatio = FMath::Max(WeaponData.WeaponCalibre, MinCalibreMm) / ImpactReferenceCalibreMm;
	return RadiusAtReferenceCalibreCm * FMath::Pow(CalibreRatio, ImpactCalibreScaleExponent);
}
TSharedPtr<const UWeaponStateAircraftStrafeGun::FNearMissSoldiers> UWeaponStateAircraftStrafeGun::CollectNearMissSoldiers(
	const TArray<FStrafeUnitCandidate>& Candidates) const
{
	// Cannons too: their rounds splash instead of hitting near misses, but they suppress like any gun.
	TSharedPtr<FNearMissSoldiers> Soldiers;
	for (const FStrafeUnitCandidate& Candidate : Candidates)
	{
		ASquadUnit* Soldier = Cast<ASquadUnit>(Candidate.Actor.Get());
		if (not IsValid(Soldier))
		{
			continue;
		}
		if (not Soldiers.IsValid())
		{
			Soldiers = MakeShared<FNearMissSoldiers>();
		}
		Soldiers->Add(Soldier);
	}
	return Soldiers;
}
void UWeaponStateAircraftStrafeGun::ApplyNearMissDamage(const FStrafeRoundInFlight& Round)
{
	// Explosive filler splashes instead (ApplyCannonSplash).
	if (GetUsesCannonSplash() || not Round.NearMissSoldiers.IsValid())
	{
		return;
	}
	// Held for the whole round: a kill callback must not free the list while it is read.
	const TSharedPtr<const FNearMissSoldiers> Soldiers = Round.NearMissSoldiers;
	const float RadiusCm = GetRadiusForWeaponCalibre(AircraftStrafeGunSettings::NearMissRadiusAtReferenceCalibreCm);
	ApplyNearMissAtImpact(Round.ImpactLocation, *Soldiers, RadiusCm);
	// Without the strafe impact system the extra spurts are not drawn, so they hurt no one either.
	if (GetReadyStrafeImpactBatcher() == nullptr)
	{
		return;
	}
	for (const FVector& ExtraSpurt : Round.ExtraSpurts)
	{
		ApplyNearMissAtImpact(ExtraSpurt, *Soldiers, RadiusCm);
	}
}
void UWeaponStateAircraftStrafeGun::ApplyNearMissAtImpact(
	const FVector& ImpactLocation,
	const FNearMissSoldiers& Soldiers,
	const float RadiusCm)
{
	ASquadUnit* Soldier = FindNearestSoldierInReach(ImpactLocation, Soldiers, RadiusCm);
	if (Soldier == nullptr)
	{
		return;
	}
	const bool bDidSoldierDie = FluxDamageHitActor_DidActorDie(
		Soldier, WeaponData.BaseDamage * AircraftStrafeGunSettings::NearMissDamageMlt);
#if RTS_WITH_MAP_TESTS
	FAircraftStrafeShotRecorder::RecordNearMissHit(bDidSoldierDie);
#endif
	if (bDidSoldierDie)
	{
		OnActorKilled(Soldier);
	}
}
ASquadUnit* UWeaponStateAircraftStrafeGun::FindNearestSoldierInReach(
	const FVector& ImpactLocation,
	const FNearMissSoldiers& Soldiers,
	const float RadiusCm)
{
	ASquadUnit* NearestSoldier = nullptr;
	float NearestDistanceSquared = FMath::Square(RadiusCm);
	for (const TWeakObjectPtr<ASquadUnit>& WeakSoldier : Soldiers)
	{
		ASquadUnit* Soldier = WeakSoldier.Get();
		if (not GetCanImpactReachSoldier(Soldier, ImpactLocation))
		{
			continue;
		}
		const float DistanceSquared = FVector::DistSquared2D(Soldier->GetActorLocation(), ImpactLocation);
		if (DistanceSquared > NearestDistanceSquared)
		{
			continue;
		}
		NearestDistanceSquared = DistanceSquared;
		NearestSoldier = Soldier;
	}
	return NearestSoldier;
}
bool UWeaponStateAircraftStrafeGun::GetCanImpactReachSoldier(ASquadUnit* Soldier, const FVector& ImpactLocation)
{
	// Dead, seated in cargo (a building or a vehicle takes the hits) or not deployed yet: out of the strafe's reach.
	// Not IsHidden(): fog of war hides enemy soldiers that the strafe can still hit.
	if (not RTSFunctionLibrary::RTSIsValid(Soldier) || IsValid(Soldier->GetAttachParentActor())
		|| not Soldier->GetActorEnableCollision())
	{
		return false;
	}
	return FMath::Abs(Soldier->GetActorLocation().Z - ImpactLocation.Z)
		<= AircraftStrafeGunSettings::NearMissMaxHeightDifferenceCm;
}
void UWeaponStateAircraftStrafeGun::ApplySuppression(const FStrafeRoundInFlight& Round) const
{
	if (not Round.NearMissSoldiers.IsValid())
	{
		return;
	}
	const TSharedPtr<const FNearMissSoldiers> Soldiers = Round.NearMissSoldiers;
	const float RadiusCm = GetRadiusForWeaponCalibre(AircraftStrafeGunSettings::SuppressionRadiusAtReferenceCalibreCm);
	// Collected first: suppressing a squad stops and lies down its soldiers, which must not happen mid-search.
	TArray<ASquadUnit*, TInlineAllocator<8>> SoldiersInReach;
	for (const TWeakObjectPtr<ASquadUnit>& WeakSoldier : *Soldiers)
	{
		ASquadUnit* Soldier = WeakSoldier.Get();
		if (GetCanImpactReachSoldier(Soldier, Round.ImpactLocation)
			&& GetIsAnyImpactInReach(Round, Soldier->GetActorLocation(), RadiusCm))
		{
			SoldiersInReach.Add(Soldier);
		}
	}
	for (ASquadUnit* Soldier : SoldiersInReach)
	{
		// Soldiers of one squad share its suppression; the behaviour drops repeats within a split second.
		if (UBehSquadSuppressed::SuppressSquadOf(Soldier))
		{
#if RTS_WITH_MAP_TESTS
			FAircraftStrafeShotRecorder::RecordSquadSuppressed();
#endif
		}
	}
}
bool UWeaponStateAircraftStrafeGun::GetIsAnyImpactInReach(
	const FStrafeRoundInFlight& Round,
	const FVector& SoldierLocation,
	const float RadiusCm)
{
	const float RadiusSquared = FMath::Square(RadiusCm);
	if (FVector::DistSquared2D(SoldierLocation, Round.ImpactLocation) <= RadiusSquared)
	{
		return true;
	}
	for (const FVector& ExtraSpurt : Round.ExtraSpurts)
	{
		if (FVector::DistSquared2D(SoldierLocation, ExtraSpurt) <= RadiusSquared)
		{
			return true;
		}
	}
	return false;
}
void UWeaponStateAircraftStrafeGun::ApplyCannonInfantryDamage(const FStrafeRoundInFlight& Round)
{
	using namespace AircraftStrafeGunSettings;
	if (not Round.NearMissSoldiers.IsValid())
	{
		return;
	}
	const TSharedPtr<const FNearMissSoldiers> Soldiers = Round.NearMissSoldiers;
	const AActor* DirectlyHitActor = Round.UnitHits.IsEmpty() ? nullptr : Round.UnitHits[0].GetActor();
	const float RadiusCm = GetRadiusForWeaponCalibre(CannonSplashRadiusAtReferenceCalibreCm);
	const float CentreDamage = WeaponData.BaseDamage * CannonInfantryDamageShareOfRound;
	// Collected first: a kill callback must not run while the list is read.
	TArray<TPair<ASquadUnit*, float>, TInlineAllocator<8>> SoldierHits;
	for (const TWeakObjectPtr<ASquadUnit>& WeakSoldier : *Soldiers)
	{
		ASquadUnit* Soldier = WeakSoldier.Get();
		// A soldier the round hit directly took the whole round already.
		if (Soldier == DirectlyHitActor || not GetCanImpactReachSoldier(Soldier, Round.ImpactLocation))
		{
			continue;
		}
		const float DistanceCm = FVector::Dist2D(Soldier->GetActorLocation(), Round.ImpactLocation);
		if (DistanceCm < RadiusCm)
		{
			SoldierHits.Emplace(Soldier, CentreDamage * (1.f - DistanceCm / RadiusCm));
		}
	}
	for (const TPair<ASquadUnit*, float>& SoldierHit : SoldierHits)
	{
		if (IsValid(SoldierHit.Key) && FluxDamageHitActor_DidActorDie(SoldierHit.Key, SoldierHit.Value))
		{
			OnActorKilled(SoldierHit.Key);
		}
	}
}
void UWeaponStateAircraftStrafeGun::ApplyCannonSplash(const FStrafeRoundInFlight& Round) const
{
	using namespace AircraftStrafeGunSettings;
	if (not IsValid(MeshComponent) || not IsValid(MeshComponent->GetOwner()))
	{
		return;
	}
	TArray<TWeakObjectPtr<AActor>> ActorsToIgnore;
	for (const FHitResult& UnitHit : Round.UnitHits)
	{
		// The directly hit unit (and the part of it that was hit, like a turret) already took the round.
		for (AActor* HitActor = UnitHit.GetActor(); IsValid(HitActor); HitActor = HitActor->GetAttachParentActor())
		{
			ActorsToIgnore.Add(HitActor);
		}
	}
	const float DamageFallOff = FRTSWeaponHelpers::GetAoEFalloffExponentFromShrapnelParticles(
		WeaponData.ShrapnelParticles,
		DeveloperSettings::GameBalance::Weapons::ImpactAOE::AOEMaxParticlesScaleDamageFallOffExponent,
		DeveloperSettings::GameBalance::Weapons::ImpactAOE::AOEMinParticlesScaleDamageFallOffExponent);
#if RTS_WITH_MAP_TESTS
	FAircraftStrafeShotRecorder::RecordCannonSplash();
#endif
	FRTS_AOE::DealDamageVsRearArmorInRadiusAsync(
		MeshComponent->GetOwner(),
		Round.ImpactLocation,
		GetRadiusForWeaponCalibre(CannonSplashRadiusAtReferenceCalibreCm),
		WeaponData.BaseDamage * CannonSplashDamageShareOfRound,
		DamageFallOff,
		WeaponData.ShrapnelPen,
		CannonSplashArmorPenFallOff,
		WeaponData.ShrapnelPen * CannonSplashMaxArmorPenMlt,
		WeaponData.DamageType,
		FAoeInstigator::HostilesOf(OwningPlayer),
		EShieldDamageSource::Shrapnel,
		ActorsToIgnore,
		EVehicleModuleSplashPolicy::DamageExternalModules,
		WeaponData.ShellType,
		// The impact is on the ground and a soldier's origin about a metre above it: measured to the origin, a shell
		// at his feet would do a quarter of its damage.
		EAoeFalloffDistance::ClosestCollision);
}

void UWeaponStateAircraftStrafeGun::ApplyQueuedRoundThroughTracePath(
	FTraceDatum& TraceDatum,
	const FStrafeRoundInFlight& Round)
{
	bM_IsApplyingQueuedRound = true;
	OnAsyncTraceComplete(TraceDatum, Round.LaunchTime, Round.LaunchLocation, Round.ImpactLocation);
	bM_IsApplyingQueuedRound = false;
}

void UWeaponStateAircraftStrafeGun::OnAsyncTraceHitValidActor(
	const FHitResult& TraceHit,
	FVector& OutEndLocation,
	const FRotator& ImpactRotation,
	const ERTSSurfaceType SurfaceTypeHit)
{
	Super::OnAsyncTraceHitValidActor(TraceHit, OutEndLocation, ImpactRotation, SurfaceTypeHit);
	if (not bM_NetClient && GetIsTankKiller() && bM_IsApplyingQueuedRound)
	{
		ApplyTankKillerExtraDamage(TraceHit);
	}
}

void UWeaponStateAircraftStrafeGun::ApplyTankKillerExtraDamage(const FHitResult& UnitHit)
{
	// Read after the round's own damage: a vehicle it destroyed is no longer valid here and is not killed twice.
	AActor* const HitPart = UnitHit.GetActor();
	if (not RTSFunctionLibrary::RTSIsValid(HitPart))
	{
		return;
	}
	// A nomadic vehicle is a tank in the class tree, but it is an HQ or another base building.
	const AActor& WholeUnit = AircraftStrafeGunPrivate::GetWholeUnit(*HitPart);
	if (not WholeUnit.IsA<ATankMaster>() || WholeUnit.IsA<ANomadicVehicle>())
	{
		return;
	}
	const FTankKillerCannon* const Cannon = GetTankKiller();
	AActor* Receiver = nullptr;
	if (Cannon == nullptr || Cannon->VehicleDamageMlt <= 1.f || not DidTracePen(UnitHit, Receiver)
		|| not RTSFunctionLibrary::RTSIsValid(Receiver))
	{
		return;
	}
	if (FluxDamageHitActor_DidActorDie(Receiver, WeaponData.BaseDamage * (Cannon->VehicleDamageMlt - 1.f)))
	{
		OnActorKilled(Receiver);
	}
}

#if RTS_WITH_MAP_TESTS
void UWeaponStateAircraftStrafeGun::LogTankKillerMiss(
	const FStrafeRoundPlan& Round,
	const FVector& GroundPoint,
	const AActor* Unit,
	const FHitResult& Hit) const
{
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_STRAFE_TANK_KILLER_MISS unit=%s stopped_by=%s component=%s aim=%s ground_above_aim=%.0f"),
	       *GetNameSafe(Unit), *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()),
	       *Round.AimPoint.ToCompactString(), GroundPoint.Z - Round.AimPoint.Z);
}

void UWeaponStateAircraftStrafeGun::LogUnitHitArmour(const FHitResult& UnitHit) const
{
	if (not IsValid(UnitHit.GetActor()))
	{
		// The target died while the round was in flight; the trace path draws it as a plain impact.
		return;
	}
	AActor* HitActor = nullptr;
	UArmorCalculation* const ArmorCalculation = FRTSWeaponHelpers::GetArmorAndActorOrParentFromHit(UnitHit, HitActor);
	float RawArmor = 0.f;
	float EffectiveArmor = 0.f;
	float PenAtAngle = WeaponData.ArmorPen;
	EArmorPlate PlateHit = EArmorPlate::Plate_Front;
	if (IsValid(ArmorCalculation))
	{
		EffectiveArmor = ArmorCalculation->GetEffectiveArmorOnHit(
			UnitHit.Component, UnitHit.Location, UnitHit.TraceEnd - UnitHit.TraceStart, UnitHit.ImpactNormal, RawArmor,
			PenAtAngle, PlateHit);
	}
	const float DownAngleDegrees = FMath::RadiansToDegrees(
		FMath::Asin(FMath::Clamp(-(UnitHit.TraceEnd - UnitHit.TraceStart).GetSafeNormal().Z, -1.f, 1.f)));
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_STRAFE_UNIT_HIT weapon=%s target=%s component=%s armour_comp=%d plate=%s raw=%.0f effective=%.0f "
		       "pen_at_angle=%.0f pen=%d down_angle=%.0f"),
	       *Global_GetWeaponEnumAsString(WeaponData.WeaponName), *GetNameSafe(HitActor),
	       *GetNameSafe(UnitHit.GetComponent()), IsValid(ArmorCalculation) ? 1 : 0,
	       *UEnum::GetValueAsString(PlateHit), RawArmor, EffectiveArmor, PenAtAngle,
	       not IsValid(ArmorCalculation) || EffectiveArmor < PenAtAngle ? 1 : 0, DownAngleDegrees);
}
#endif

void UWeaponStateAircraftStrafeGun::DrawGroundImpact(const FStrafeRoundInFlight& Round)
{
	UAircraftStrafeImpactBatcher* Batcher = GetReadyStrafeImpactBatcher();
	if (Batcher == nullptr)
	{
		// No strafe impact system: draw the round as a regular trace impact on the ground (no extra spurts).
		if (bM_NetClient)
		{
			CreateTraceImpact(Round.ImpactLocation, ERTSSurfaceType::Sand, Round.ImpactNormal,
			                  FRotationMatrix::MakeFromZ(Round.ImpactNormal).Rotator());
			return;
		}
		FHitResult GroundHit;
		GroundHit.bBlockingHit = true;
		GroundHit.Location = Round.ImpactLocation;
		GroundHit.ImpactPoint = Round.ImpactLocation;
		GroundHit.ImpactNormal = Round.ImpactNormal;
		GroundHit.Normal = Round.ImpactNormal;
		GroundHit.PhysMaterial = Round.GroundMaterial;
		FTraceDatum GroundTrace;
		GroundTrace.OutHits.Add(GroundHit);
		ApplyQueuedRoundThroughTracePath(GroundTrace, Round);
		return;
	}
	Batcher->AddImpact(EAircraftStrafeImpactGroup::Ground, Round.ImpactLocation, Round.ImpactNormal,
	                   WeaponData.WeaponCalibre, Round.Surface);
	if (FMath::FRand() < AircraftStrafeGunSettings::BulletPockChancePerRound)
	{
		Batcher->AddBulletPock(Round.ImpactLocation, Round.ImpactNormal, WeaponData.WeaponCalibre);
	}
	for (const FVector& ExtraSpurt : Round.ExtraSpurts)
	{
		Batcher->AddImpact(EAircraftStrafeImpactGroup::Ground, ExtraSpurt, Round.ImpactNormal,
		                   WeaponData.WeaponCalibre, Round.Surface);
	}
}

void UWeaponStateAircraftStrafeGun::PlayRoundImpactSound(const FStrafeRoundInFlight& Round)
{
	UAircraftGunAudioPlayer* const GunAudio = GetOrCreateGunAudio();
	if (GunAudio == nullptr)
	{
		PlayThrottledImpactSound(Round.ImpactLocation);
		return;
	}
	const bool bHitUnit = Round.UnitHits.Num() > 0;
	GunAudio->OnRoundArrived(Round.ImpactLocation, bHitUnit ? EAircraftStrafeImpactSurface::Metal : Round.Surface,
	                         bHitUnit);
}

void UWeaponStateAircraftStrafeGun::PlayThrottledImpactSound(const FVector& Location)
{
	const float Now = IsValid(World) ? World->GetTimeSeconds() : 0.f;
	if (M_LastImpactSoundTime >= 0.f && Now - M_LastImpactSoundTime < AircraftStrafeGunSettings::ImpactSoundIntervalSeconds)
	{
		return;
	}
	const FRTSSurfaceImpactData* SandImpact = M_WeaponVfx.SurfaceImpactEffects.Find(ERTSSurfaceType::Sand);
	if (SandImpact == nullptr || SandImpact->ImpactSound == nullptr)
	{
		return;
	}
	M_LastImpactSoundTime = Now;
	PlayPooledImpactSound(Location, SandImpact->ImpactSound);
}

UAircraftStrafeImpactBatcher* UWeaponStateAircraftStrafeGun::GetReadyStrafeImpactBatcher() const
{
	const ASmallArmsProjectileManager* ProjectileManager = GetTraceProjectileManager();
	if (ProjectileManager == nullptr)
	{
		return nullptr;
	}
	UAircraftStrafeImpactBatcher* Batcher = ProjectileManager->GetAircraftStrafeImpactBatcher();
	return Batcher != nullptr && Batcher->GetIsReadyToDraw() ? Batcher : nullptr;
}
