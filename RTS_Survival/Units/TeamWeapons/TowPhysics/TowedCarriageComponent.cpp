// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TowedCarriageComponent.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/TowMechanic/VehicleTow/VehicleTow.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DECLARE_CYCLE_STAT(TEXT("Towed carriage"), STAT_TowedCarriage, STATGROUP_Game);

namespace TowedCarriagePrivate
{
	TAutoConsoleVariable<int32> CVarTowPhysics(
		TEXT("RTS.TowPhysics"), 1,
		TEXT("1: guns with a carriage roll on their own wheels. 0: the old sway and wheel animation."));

	TAutoConsoleVariable<int32> CVarTowPhysicsTrace(
		TEXT("RTS.TowPhysics.Trace"), 0, TEXT("1: writes what every towed gun does to the log, each frame."));

	// Rays start this far above hook and wheels: a crest between two frames would otherwise be above the start.
	constexpr float GroundRayClearance = 300.f;
	constexpr float GroundRayLength = 1500.f;
	constexpr int32 MaxUnitsBelowRay = 4;
	// The slope found last is followed until a wheel has gone this far, or for this long.
	constexpr float RelookDistance = 12.f;
	constexpr double RelookSeconds = 1.0;

	constexpr float TeleportDistance = 500.f;
	constexpr float LongestFrame = 0.5f;
	// A gun just hooked up is let down on its springs before it is shown.
	constexpr int32 SettleRounds = 12;
	constexpr float SettleRoundSeconds = 0.1f;

	constexpr float RestingHookStep = 0.02f;
	constexpr float RestingSpeed = 1.5f;
	constexpr float RestingSpin = 0.01f;
	constexpr float SecondsUntilRest = 0.5f;

	// The same as the wheels of the vehicles.
	constexpr float WheelFollowRate = 22.f;
	constexpr float FastestWheelTravel = 200.f;
	constexpr float SettledDeflection = 0.05f;
	constexpr double SmallestTravel = 0.05;
	constexpr float SteerFollowDistance = 60.f;
}

UTowedCarriageComponent::UTowedCarriageComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// The physics moves the truck, and with it the hook; before that the gun would trail a frame behind.
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

UTowedCarriageComponent* UTowedCarriageComponent::SetupOn(AActor& Gun, USkeletalMeshComponent& Mesh)
{
	const UTowedCarriageData* const GunData = UTowedCarriageData::FindOn(Mesh.GetSkeletalMeshAsset());
	USkeletalMesh* const TravelCarriage = GunData ? GunData->TravelCarriage.Get() : nullptr;
	const UTowedCarriageData* const Data = IsValid(TravelCarriage) ? UTowedCarriageData::FindOn(TravelCarriage) : GunData;
	if (not Data)
	{
		return nullptr;
	}
	FString Problem;
	if (not Data->Layout.GetIsValid(Problem))
	{
		RTSFunctionLibrary::ReportError(TEXT("The carriage of ") + Gun.GetName() + TEXT(" cannot be used: ") + Problem);
		return nullptr;
	}
	UTowedCarriageComponent* const Carriage = NewObject<UTowedCarriageComponent>(&Gun, TEXT("TowedCarriage"));
	Carriage->M_Mesh = &Mesh;
	Carriage->InitCarriage(Mesh, Data->Layout, Data->Tuning);
	if (IsValid(TravelCarriage))
	{
		Carriage->AddTravelCarriage(Gun, *TravelCarriage, GunData->HeightOnTravelCarriage);
	}
	Carriage->RegisterComponent();
	return Carriage;
}

void UTowedCarriageComponent::AddTravelCarriage(AActor& Gun, USkeletalMesh& CarriageMesh, const float Height)
{
	M_HeightOnCarriage = Height;
	M_TravelCarriage = NewObject<UPoseableMeshComponent>(&Gun, TEXT("TravelCarriage"));
	M_TravelCarriage->SetSkinnedAssetAndUpdate(&CarriageMesh);
	M_TravelCarriage->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_TravelCarriage->SetCanEverAffectNavigation(false);
	M_TravelCarriage->SetupAttachment(Gun.GetRootComponent());
	M_TravelCarriage->SetRelativeLocation(FVector(0.0, 0.0, -Height));
	M_TravelCarriage->SetVisibility(false);
	M_TravelCarriage->RegisterComponent();
}

USkinnedMeshComponent* UTowedCarriageComponent::GetWheelMesh() const
{
	return IsValid(M_TravelCarriage) ? static_cast<USkinnedMeshComponent*>(M_TravelCarriage) : M_Mesh;
}

void UTowedCarriageComponent::ShowTravelCarriage(const bool bShow) const
{
	if (IsValid(M_TravelCarriage) && M_TravelCarriage->GetVisibleFlag() != bShow)
	{
		M_TravelCarriage->SetVisibility(bShow);
	}
}

void UTowedCarriageComponent::PoseTravelCarriage() const
{
	for (int32 WheelIndex = 0; WheelIndex < M_Wheels.Num(); ++WheelIndex)
	{
		const FTowedCarriageAxle& Axle = M_MeshLayout.Axles[WheelIndex / 2];
		const bool bIsLeft = WheelIndex % 2 == 0;
		const FVector& Centre = bIsLeft ? Axle.LeftCentre : Axle.RightCentre;
		const FTowedWheelState& Wheel = M_Wheels[WheelIndex];
		const FQuat Turn = FQuat(FVector::UpVector, Wheel.SteerAngle)
			* FQuat(FVector::RightVector, FMath::Fmod(Wheel.RollAngle, UE_DOUBLE_TWO_PI));
		FTransform Pose = bIsLeft ? Axle.LeftBonePose : Axle.RightBonePose;
		Pose.SetLocation(Centre + Turn.RotateVector(Pose.GetLocation() - Centre) + FVector(0.0, 0.0, Wheel.Deflection));
		Pose.SetRotation(Turn * Pose.GetRotation());
		M_TravelCarriage->SetBoneTransformByName(
			bIsLeft ? Axle.LeftBone : Axle.RightBone, Pose, EBoneSpaces::ComponentSpace);
	}
}

bool UTowedCarriageComponent::GetIsSwitchedOn()
{
	return TowedCarriagePrivate::CVarTowPhysics.GetValueOnGameThread() != 0;
}

void UTowedCarriageComponent::InitCarriage(
	const USkeletalMeshComponent& Mesh, const FTowedCarriageLayout& Layout, const FTowedCarriageTuning& Tuning)
{
	M_Scale = FMath::Max(static_cast<float>(Mesh.GetComponentScale().X), UE_KINDA_SMALL_NUMBER);
	M_MeshLayout = Layout;
	M_Layout = Layout.GetScaled(M_Scale);
	M_Tuning = Tuning;
	M_Solver.Init(M_Layout, M_Tuning);
	M_Wheels.SetNum(M_Layout.Axles.Num() * 2);
	M_Ground.SetNum(M_Wheels.Num());
	for (int32 WheelIndex = 0; WheelIndex < M_Wheels.Num(); ++WheelIndex)
	{
		if (GetAxle(WheelIndex).bCarriesWeight && M_CarryingWheels.Num() < M_Solver.GetNumWheels())
		{
			M_CarryingWheels.Add(WheelIndex);
		}
	}
	M_SolverSamples.SetNum(M_CarryingWheels.Num());
}

void UTowedCarriageComponent::KeepTowing()
{
	M_LastTowedFrame = GFrameCounter;
}

bool UTowedCarriageComponent::GetIsHookedByMuzzle() const
{
	return bM_IsTowing && M_Layout.Axles.Num() > 0 && M_Layout.TowEye.X > M_Layout.Axles[0].LeftCentre.X;
}

void UTowedCarriageComponent::StartTow()
{
	EndTow();
	if (not GetIsSwitchedOn())
	{
		return;
	}
	// Not first in the next tick: a truck that spawns with its gun can take many steps before that.
	StopBeingGround();
	KeepTowing();
}

void UTowedCarriageComponent::EndTow()
{
	SetIsTowing(false);
	M_LastTowedFrame = 0;
}

void UTowedCarriageComponent::TickComponent(
	const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	SCOPE_CYCLE_COUNTER(STAT_TowedCarriage);
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (DeltaTime <= UE_KINDA_SMALL_NUMBER || not IsValid(M_Mesh) || not GetIsSwitchedOn())
	{
		return;
	}
	const bool bIsKeptOnHook = M_LastTowedFrame != 0 && GFrameCounter - M_LastTowedFrame <= 1;
	if (bIsKeptOnHook || GetIsTowedOnGuest())
	{
		TickTow(DeltaTime);
	}
	else
	{
		SetIsTowing(false);
	}
	ShowTravelCarriage(bM_IsTowing);
	if (not IsValid(M_TravelCarriage))
	{
		TickWheels(DeltaTime);
	}
	else if (bM_IsTowing)
	{
		TickWheels(DeltaTime);
		PoseTravelCarriage();
	}
}

void UTowedCarriageComponent::PlaceGun() const
{
	const FTransform Pose = M_Solver.GetBodyTransform();
	GetOwner()->SetActorLocationAndRotation(Pose.GetLocation() + Pose.GetRotation().GetUpVector() * M_HeightOnCarriage,
		Pose.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
}

bool UTowedCarriageComponent::GetIsTowedOnGuest() const
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}
	// The crew sits in the truck then, so on this machine its controller does not know which gun is its own.
	const ATankMaster* const Truck = Cast<ATankMaster>(GetOwner()->GetAttachParentActor());
	return IsValid(Truck) && IsValid(Truck->FindComponentByClass<UVehicleTowComponent>());
}

float UTowedCarriageComponent::GetHookSeconds(const float HookStep, const float DeltaTime)
{
	// A truck can move by the length of the frame before this one. With uneven frames that would look like a jerk.
	const float LastSeconds = M_LastDeltaTime > UE_KINDA_SMALL_NUMBER ? M_LastDeltaTime : DeltaTime;
	const bool bIsLastFrame = FMath::Abs(HookStep / LastSeconds - M_LastHookSpeed) < FMath::Abs(HookStep / DeltaTime - M_LastHookSpeed);
	const float Seconds = bIsLastFrame ? LastSeconds : DeltaTime;
	M_LastDeltaTime = DeltaTime;
	M_LastHookSpeed = HookStep / Seconds;
	return Seconds;
}

bool UTowedCarriageComponent::TryGetHook(FVector& OutHook, const AActor*& OutTruck) const
{
	const USceneComponent* const Root = GetOwner()->GetRootComponent();
	const USceneComponent* const Parent = IsValid(Root) ? Root->GetAttachParent() : nullptr;
	OutTruck = GetOwner()->GetAttachParentActor();
	if (not IsValid(Parent) || not IsValid(OutTruck))
	{
		return false;
	}
	OutHook = Parent->GetSocketLocation(Root->GetAttachSocketName());
	return true;
}

void UTowedCarriageComponent::TickTow(const float DeltaTime)
{
	using namespace TowedCarriagePrivate;
	FVector Hook;
	const AActor* Truck = nullptr;
	if (not TryGetHook(Hook, Truck))
	{
		SetIsTowing(false);
		return;
	}
	const float TruckYaw = static_cast<float>(Truck->GetActorRotation().Yaw);
	if (not bM_IsTowing || DeltaTime > LongestFrame || FVector::DistSquared(Hook, M_LastHook) > FMath::Square(TeleportDistance))
	{
		BeginTow(Hook, *Truck);
	}
	else if (GetIsAtRest(Hook, DeltaTime))
	{
		// On the machine of a guest the copied pose of the host pulls at a gun that nobody places.
		PlaceGun();
		return;
	}
	else
	{
		const float HookSeconds = GetHookSeconds(static_cast<float>(FVector::Dist(Hook, M_LastHook)), DeltaTime);
		FTowHookMotion Motion;
		Motion.Start = M_LastHook;
		Motion.End = Hook;
		Motion.Backwards = Truck->GetActorQuat().RotateVector(M_BackwardsInTruck).GetSafeNormal2D();
		Motion.YawRate = FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(M_LastTruckYaw, TruckYaw)) / HookSeconds;
		SampleGroundForSolver(static_cast<float>(Hook.Z));
		M_Solver.Step(Motion, M_SolverSamples, HookSeconds);
		if (CVarTowPhysicsTrace.GetValueOnGameThread() != 0)
		{
			TraceTow(Motion, HookSeconds);
		}
	}
	M_LastHook = Hook;
	M_LastTruckYaw = TruckYaw;
	PlaceGun();
}

void UTowedCarriageComponent::TraceTow(const FTowHookMotion& Motion, const float DeltaTime) const
{
	FString Wheels;
	for (int32 SampleIndex = 0; SampleIndex < M_CarryingWheels.Num(); ++SampleIndex)
	{
		const FTrackGroundSample& Ground = M_SolverSamples[SampleIndex];
		const float Height = Ground.bHasGround
			? static_cast<float>(FVector::DotProduct(M_Solver.GetWheelContact(SampleIndex) - Ground.Point, Ground.Normal)) : -999.f;
		Wheels += FString::Printf(TEXT(" [load %.2f height %.1f spring %.1f]"), M_Solver.GetLoadShare(SampleIndex), Height,
			M_Wheels[M_CarryingWheels[SampleIndex]].Deflection);
	}
	const FRotator Pose = M_Solver.GetBodyTransform().Rotator();
	const FVector HookVelocity = (Motion.End - Motion.Start) / DeltaTime;
	UE_LOG(LogTemp, Display, TEXT("RTS_TOW %s t=%.2f angle=%.1f pitch=%.1f roll=%.1f steer=%.1f hook_speed=%.0f hook_up=%.0f back=%.0f spin=%.2f%s"),
		*GetNameSafe(GetOwner()), GetWorld()->GetTimeSeconds(), FMath::RadiansToDegrees(M_Solver.GetYawAngle(Motion.Backwards)),
		Pose.Pitch, Pose.Roll, FMath::RadiansToDegrees(M_Solver.GetSteerAngle()), HookVelocity.Size2D(), HookVelocity.Z,
		FVector::DotProduct(HookVelocity, Motion.Backwards), M_Solver.GetAngularVelocity().Size(), *Wheels);
}

void UTowedCarriageComponent::SetIsTowing(const bool bIsTowing)
{
	const bool bWasTowing = bM_IsTowing;
	bM_IsTowing = bIsTowing;
	if (not bIsTowing)
	{
		for (const TWeakObjectPtr<UPrimitiveComponent>& Part : M_PartsThatAreGround)
		{
			if (Part.IsValid())
			{
				Part->SetCollisionResponseToChannel(COLLISION_TRACE_LANDSCAPE, ECR_Block);
			}
		}
		M_PartsThatAreGround.Reset();
		return;
	}
	if (not bWasTowing)
	{
		StopBeingGround();
	}
}

void UTowedCarriageComponent::OnGunCollisionReset()
{
	if (bM_IsTowing || not M_PartsThatAreGround.IsEmpty())
	{
		StopBeingGround();
	}
}

void UTowedCarriageComponent::StopBeingGround()
{
	// Trucks look for the ground with this trace. Trails that reach below the truck would lift it, and the gun with it.
	TInlineComponentArray<UPrimitiveComponent*> Parts(GetOwner());
	for (UPrimitiveComponent* const Part : Parts)
	{
		if (Part->GetCollisionResponseToChannel(COLLISION_TRACE_LANDSCAPE) == ECR_Block)
		{
			Part->SetCollisionResponseToChannel(COLLISION_TRACE_LANDSCAPE, ECR_Ignore);
			M_PartsThatAreGround.AddUnique(Part);
		}
	}
}

void UTowedCarriageComponent::BeginTow(const FVector& Hook, const AActor& Truck)
{
	using namespace TowedCarriagePrivate;
	// The gun trails to the side of the truck that has the hook.
	const FVector HookInTruck = Truck.GetActorTransform().InverseTransformPosition(Hook);
	M_BackwardsInTruck = FMath::Abs(HookInTruck.X) >= FMath::Abs(HookInTruck.Y)
		? FVector(HookInTruck.X >= 0.0 ? 1.0 : -1.0, 0.0, 0.0) : FVector(0.0, HookInTruck.Y >= 0.0 ? 1.0 : -1.0, 0.0);
	const FVector Backwards = Truck.GetActorQuat().RotateVector(M_BackwardsInTruck);
	FQuat Heading(FVector::UpVector, FMath::DegreesToRadians(GetOwner()->GetActorRotation().Yaw));
	// A mortar is hooked on by its muzzle, and then its wheels lie at the other side of the eye.
	const double AwaySign = M_Layout.Axles[0].LeftCentre.X >= M_Layout.TowEye.X ? 1.0 : -1.0;
	if (FVector::DotProduct(Heading.GetForwardVector() * AwaySign, Backwards) < 0.0)
	{
		Heading = FQuat(FVector::UpVector, UE_DOUBLE_PI) * Heading;
	}

	for (FGroundSpot& Spot : M_Ground)
	{
		Spot = FGroundSpot();
	}
	M_Solver.Place(Hook, Heading);
	FTowHookMotion Still;
	Still.Start = Hook;
	Still.End = Hook;
	Still.Backwards = Truck.GetActorQuat().RotateVector(M_BackwardsInTruck).GetSafeNormal2D();
	for (int32 Round = 0; Round < SettleRounds; ++Round)
	{
		SampleGroundForSolver(static_cast<float>(Hook.Z));
		M_Solver.Step(Still, M_SolverSamples, SettleRoundSeconds);
	}
	M_Solver.SetVelocity(Truck.GetVelocity());
	M_RestingSeconds = 0.f;
	M_LastDeltaTime = 0.f;
	M_LastHookSpeed = static_cast<float>(Truck.GetVelocity().Size());
	SetIsTowing(true);
	// The jump onto the hook is not a way the wheels rolled.
	bM_HasLastGunTransform = false;
}

void UTowedCarriageComponent::SampleGroundForSolver(const float TopHeight)
{
	for (int32 SampleIndex = 0; SampleIndex < M_CarryingWheels.Num(); ++SampleIndex)
	{
		M_SolverSamples[SampleIndex] = LookUpGround(
			M_CarryingWheels[SampleIndex], M_Solver.GetWheelContact(SampleIndex), TopHeight);
	}
}

bool UTowedCarriageComponent::GetIsAtRest(const FVector& Hook, const float DeltaTime)
{
	using namespace TowedCarriagePrivate;
	const bool bIsStill = FVector::DistSquared(Hook, M_LastHook) < FMath::Square(RestingHookStep)
		&& M_Solver.GetVelocity().SizeSquared() < FMath::Square(RestingSpeed)
		&& M_Solver.GetAngularVelocity().SizeSquared() < FMath::Square(RestingSpin);
	M_RestingSeconds = bIsStill ? M_RestingSeconds + DeltaTime : 0.f;
	return M_RestingSeconds > SecondsUntilRest;
}

void UTowedCarriageComponent::TickWheels(const float DeltaTime)
{
	const FQuat Rotation = GetOwner()->GetActorQuat();
	const FTransform Gun(Rotation, GetOwner()->GetActorLocation() - Rotation.GetUpVector() * M_HeightOnCarriage);
	const bool bStandsStill = bM_HasLastGunTransform && Gun.Equals(M_LastGunTransform, 0.001);
	if (bStandsStill && bM_AreWheelsSettled)
	{
		return;
	}
	const bool bHasMoved = bM_HasLastGunTransform && not bStandsStill &&
		FVector::DistSquared(Gun.GetLocation(), M_LastGunTransform.GetLocation()) <
			FMath::Square(TowedCarriagePrivate::TeleportDistance);
	bM_AreWheelsSettled = bStandsStill;
	for (int32 WheelIndex = 0; WheelIndex < M_Wheels.Num(); ++WheelIndex)
	{
		bM_AreWheelsSettled &= not UpdateWheel(WheelIndex, Gun, bHasMoved, DeltaTime);
	}
	M_LastGunTransform = Gun;
	bM_HasLastGunTransform = true;
}

bool UTowedCarriageComponent::UpdateWheel(
	const int32 WheelIndex, const FTransform& Gun, const bool bHasMoved, const float DeltaTime)
{
	using namespace TowedCarriagePrivate;
	FTowedWheelState& Wheel = M_Wheels[WheelIndex];
	const FTowedCarriageAxle& Axle = GetAxle(WheelIndex);
	const FVector& Centre = GetWheelCentre(WheelIndex);
	if (bHasMoved)
	{
		const FVector Travel = Gun.TransformPosition(Centre) - M_LastGunTransform.TransformPosition(Centre);
		if (Axle.Role == ETowedAxleRole::Steered)
		{
			UpdateSteering(Wheel, Travel, Gun);
		}
		const FVector Forwards = Gun.TransformVectorNoScale(FQuat(FVector::UpVector, Wheel.SteerAngle).GetForwardVector());
		Wheel.RollAngle += FVector::DotProduct(Travel, Forwards) / Axle.Radius;
	}
	if (not Axle.bCarriesWeight || Axle.Role == ETowedAxleRole::Roller)
	{
		return false;
	}
	const FTrackGroundSample& LastGround = M_Ground[WheelIndex].Sample;
	const FVector Contact = Gun.TransformPosition(Centre) + Axle.Radius * FTowedCarriageSolver::GetDirectionToGround(
		Gun.GetRotation(), LastGround.bHasGround ? LastGround.Normal : FVector::ZeroVector);
	const FTrackGroundSample& Ground = LookUpGround(WheelIndex, Contact, static_cast<float>(Contact.Z));
	const float Wanted = Ground.bHasGround
		? FMath::Clamp(FTrackSuspensionSolver::GetDeflection(Contact, Gun.GetRotation().GetUpVector(), Ground),
			-M_Tuning.MaxDroop, M_Tuning.MaxCompression) / M_Scale
		: 0.f;
	const float Missing = Wanted - Wheel.Deflection;
	const float Largest = bHasMoved || bM_HasLastGunTransform ? FastestWheelTravel * DeltaTime : MAX_flt;
	const float Alpha = bM_HasLastGunTransform ? 1.f - FMath::Exp(-WheelFollowRate * DeltaTime) : 1.f;
	Wheel.Deflection += FMath::Clamp(Missing * Alpha, -Largest, Largest);
	return FMath::Abs(Missing) > SettledDeflection;
}

void UTowedCarriageComponent::UpdateSteering(
	FTowedWheelState& Wheel, const FVector& Travel, const FTransform& Gun) const
{
	using namespace TowedCarriagePrivate;
	if (bM_IsTowing)
	{
		Wheel.SteerAngle = M_Solver.GetSteerAngle();
		return;
	}
	FVector InGun = Gun.GetRotation().UnrotateVector(Travel);
	const double Distance = InGun.Size2D();
	if (Distance < SmallestTravel)
	{
		return;
	}
	InGun *= InGun.X < 0.0 ? -1.0 : 1.0;
	const float MaxAngle = FMath::DegreesToRadians(M_Tuning.MaxSteerDegrees);
	const float Wanted = FMath::Clamp(static_cast<float>(FMath::Atan2(InGun.Y, InGun.X)), -MaxAngle, MaxAngle);
	Wheel.SteerAngle = FMath::Lerp(
		Wheel.SteerAngle, Wanted, 1.f - FMath::Exp(static_cast<float>(-Distance / SteerFollowDistance)));
}

const FVector& UTowedCarriageComponent::GetWheelCentre(const int32 WheelIndex) const
{
	const FTowedCarriageAxle& Axle = GetAxle(WheelIndex);
	return WheelIndex % 2 == 0 ? Axle.LeftCentre : Axle.RightCentre;
}

const FTrackGroundSample& UTowedCarriageComponent::LookUpGround(
	const int32 WheelIndex, const FVector& Contact, const float TopHeight)
{
	using namespace TowedCarriagePrivate;
	FGroundSpot& Spot = M_Ground[WheelIndex];
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector2D Place(Contact);
	if (Now - Spot.Seconds < RelookSeconds && FVector2D::DistSquared(Place, Spot.Looked) < FMath::Square(RelookDistance))
	{
		return Spot.Sample;
	}
	Spot.Sample = TraceGround(Contact, TopHeight);
	Spot.Looked = Place;
	Spot.Seconds = Now;
	return Spot.Sample;
}

FTrackGroundSample UTowedCarriageComponent::TraceGround(const FVector& Contact, const float TopHeight) const
{
	using namespace TowedCarriagePrivate;
	FTrackGroundSample Sample;
	const FVector Start(Contact.X, Contact.Y, FMath::Max(Contact.Z, static_cast<double>(TopHeight)) + GroundRayClearance);
	const FVector End = Start - FVector(0.0, 0.0, GroundRayLength);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TowedCarriageGround), false, GetOwner());
	QueryParams.AddIgnoredActor(GetOwner()->GetAttachParentActor());
	// Units answer in this channel as well; the ground is below them.
	for (int32 Attempt = 0; Attempt <= MaxUnitsBelowRay; ++Attempt)
	{
		FHitResult Hit;
		if (not GetWorld()->LineTraceSingleByChannel(Hit, Start, End, COLLISION_TRACE_LANDSCAPE, QueryParams))
		{
			return Sample;
		}
		const AActor* const HitActor = Hit.GetActor();
		if (IsValid(HitActor) && (HitActor->IsA<APawn>() || HitActor->IsA<ATeamWeapon>()))
		{
			QueryParams.AddIgnoredActor(HitActor);
			continue;
		}
		Sample.Point = Hit.ImpactPoint;
		Sample.Normal = Hit.ImpactNormal;
		Sample.bHasGround = Hit.ImpactNormal.Z > 0.3;
		return Sample;
	}
	return Sample;
}
