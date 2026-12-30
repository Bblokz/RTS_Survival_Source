// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDFloater.h"

#include "Components/SkeletalMeshComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"

namespace PDFloaterStatics
{
	constexpr float CmsPerKmh = 100.f / 3.6f;
	constexpr float LookEverySeconds = 0.12f;
	// As long as a house stands in its way it looks for a new way this often.
	constexpr float NewWayEverySeconds = 0.5f;
	// Further than this it does not look for walls.
	constexpr float LongestLookCm = 1500.f;
	// Between two steps of the ground it counts from, and the highest rise in it that is no wall.
	constexpr float FloorStepCm = 150.f;
	constexpr float SteepestStepCm = 100.f;
	// The death pose of the Carrier is made for this time.
	constexpr float FallSeconds = 1.6f;
	// Further from where it put itself: somebody else has moved it.
	constexpr double MovedByOthersCm = 1.0;
}

APDFloater::APDFloater(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void APDFloater::BeginPlay_SetupNativeVehicle()
{
	Super::BeginPlay_SetupNativeVehicle();
	if (not GetIsValidRTSComponent())
	{
		return;
	}
	const FTankData Data = URTSBlueprintFunctionLibrary::BP_GetTankDataOfPlayer(
		GetRTSComponent()->GetOwningPlayer(), GetHull().Subtype, this);
	M_SpeedCms = Data.VehicleMaxSpeedKmh * PDFloaterStatics::CmsPerKmh;
	M_Ground.Setup(*this, GetClearanceCm(), GetLookRadiusCm());
	// Until it floats itself, as on a guest, it counts from where it was put.
	M_Floor = FPDFloatFloor(GetActorLocation().Z, PDFloaterStatics::SteepestStepCm);
}

FVector APDFloater::GetVelocity() const
{
	return bM_IsFloating ? M_Motion.GetVelocity() : Super::GetVelocity();
}

bool APDFloater::EnsureFloating()
{
	if (IsValid(ChassisMesh) && ChassisMesh->IsSimulatingPhysics())
	{
		SetChassisAnchored(true);
		SwitchSolidPartsOff();
		SetFooting(EVehicleFooting::AboveGround);
		if (IsValid(RTSNavCollision))
		{
			RTSNavCollision->EnableAffectNavmesh(false);
		}
		bM_IsFloating = true;
	}
	if (bM_IsFloating && not GetActorLocation().Equals(M_Motion.GetPlace(), PDFloaterStatics::MovedByOthersCm))
	{
		AdoptPlace();
	}
	return bM_IsFloating;
}

void APDFloater::AdoptPlace()
{
	const bool bHadWay = M_Motion.GetHasWay();
	const FVector Goal = M_Motion.GetGoal();
	const FVector Place = GetActorLocation();
	(void)M_Ground.Look(Place, Place.Z, M_HeightUnder);
	M_Motion.Start(Place, GetActorRotation().Yaw);
	M_Floor = FPDFloatFloor(M_HeightUnder, PDFloaterStatics::SteepestStepCm);
	M_LastFloorPlace = Place;
	if (bHadWay)
	{
		M_Motion.SetWay(FindWayTo(Goal));
		bM_IsOrderOver = not M_Motion.GetHasWay();
	}
}

TArray<FVector> APDFloater::FindWayTo(const FVector& Place) const
{
	const FVector& From = M_Motion.GetPlace();
	return M_Ground.FindWay(FVector(From.X, From.Y, M_Floor.GetHeight()), Place);
}

void APDFloater::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetIsLyingDead())
	{
		Fall(DeltaSeconds);
		return;
	}
	if (FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive() || not EnsureFloating())
	{
		return;
	}
	LookAtGround(DeltaSeconds);
	FPDFloatLimits Limits = GetLimits();
	const bool bRises = GetRisesOverWalls();
	const float Under = bRises ? PDFloatClimb::GetHighest(M_HeightUnder, M_Walls, Limits) : M_Floor.GetHeight();
	Limits.SpeedCms = bRises ? PDFloatClimb::GetSpeed(M_Motion.GetPlace().Z, M_Walls, Limits) : Limits.SpeedCms;
	const bool bArrived = M_Motion.Update(DeltaSeconds, Limits, Under + GetHoverCm());
	SetActorLocationAndRotation(M_Motion.GetPlace(), FRotator(0.f, M_Motion.GetYaw(), 0.f), false, nullptr,
	                            ETeleportType::TeleportPhysics);
	if ((bArrived || bM_IsOrderOver) && GetIsMovedByOrder())
	{
		FinishOrder();
	}
}

void APDFloater::LookAtGround(const float DeltaSeconds)
{
	using namespace PDFloaterStatics;
	M_SecondsToLook -= DeltaSeconds;
	M_SecondsToNewWay -= DeltaSeconds;
	if (M_SecondsToLook > 0.f)
	{
		return;
	}
	M_SecondsToLook = LookEverySeconds;
	const FVector Place = M_Motion.GetPlace();
	const bool bIsFreeUnder = M_Ground.Look(Place, M_Floor.GetHeight(), M_HeightUnder);
	if (bIsFreeUnder && FVector::DistSquared2D(Place, M_LastFloorPlace) >= FMath::Square(FloorStepCm))
	{
		M_LastFloorPlace = Place;
		M_Floor.Step(M_HeightUnder);
	}
	if (GetRisesOverWalls())
	{
		LookAhead();
	}
}

void APDFloater::LookAhead()
{
	using namespace PDFloaterStatics;
	M_Walls.Reset();
	const FVector Leg = M_Motion.GetNextLeg();
	const FPDFloatLimits Limits = GetLimits();
	const float ClimbsFrom = Limits.SpeedCms * PDFloatClimb::GetSeconds(GetClearanceCm(), Limits) + PDFloatClimb::StepCm;
	const float Furthest = FMath::Min3(static_cast<float>(Leg.Size()), ClimbsFrom, LongestLookCm);
	FPDFloatFloor Floor = M_Floor;
	for (float Distance = PDFloatClimb::StepCm; Distance <= Furthest; Distance += PDFloatClimb::StepCm)
	{
		float Top = 0.f;
		if (not M_Ground.Look(M_Motion.GetPlace() + Leg.GetSafeNormal() * Distance, Floor.GetHeight(), Top))
		{
			GoRoundWhatIsNew();
			return;
		}
		Floor.Step(Top);
		const bool bIsWall = Floor.GetHeight() < Top;
		if (bIsWall)
		{
			M_Walls.Add({Distance, Top});
		}
		else if (Distance <= PDFloatClimb::StepCm)
		{
			M_HeightUnder = FMath::Max(M_HeightUnder, Top);
		}
	}
}

void APDFloater::GoRoundWhatIsNew()
{
	if (not M_Motion.GetHasWay() || M_SecondsToNewWay > 0.f)
	{
		return;
	}
	M_SecondsToNewWay = PDFloaterStatics::NewWayEverySeconds;
	const TArray<FVector> Way = FindWayTo(M_Motion.GetGoal());
	if (Way.Num() > 0)
	{
		M_Motion.SetWay(Way);
	}
}

FPDFloatLimits APDFloater::GetLimits() const
{
	return {M_SpeedCms, GetAccelerationCms(), TurnRate, GetRiseCms()};
}

// ---- Orders ----

void APDFloater::ExecuteMoveCommand(const FVector MoveToLocation)
{
	// Not the parent's: that one drives along a path.
	ATankMaster::ExecuteMoveCommand(MoveToLocation);
	StartOrder(EAbilityID::IdMove, MoveToLocation);
}

void APDFloater::TerminateMoveCommand()
{
	ATankMaster::TerminateMoveCommand();
	EndOrder();
}

void APDFloater::TerminateMoveCommandForMovementReplacement()
{
	ATankMaster::TerminateMoveCommandForMovementReplacement();
	EndOrder();
}

void APDFloater::ExecuteReverseCommand(const FVector ReverseToLocation)
{
	ATankMaster::ExecuteReverseCommand(ReverseToLocation);
	StartOrder(EAbilityID::IdReverseMove, ReverseToLocation);
}

void APDFloater::TerminateReverseCommand()
{
	ATankMaster::TerminateReverseCommand();
	EndOrder();
}

void APDFloater::TerminateReverseCommandForMovementReplacement()
{
	ATankMaster::TerminateReverseCommandForMovementReplacement();
	EndOrder();
}

void APDFloater::OnUnitIdleAndNoNewCommands()
{
	Super::OnUnitIdleAndNoNewCommands();
	if (IsValid(RTSNavCollision))
	{
		// The parent makes a parked hull an obstacle; the others drive and walk through under this one.
		RTSNavCollision->EnableAffectNavmesh(false);
	}
}

void APDFloater::StartOrder(const EAbilityID Order, const FVector& Place)
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || not EnsureFloating())
	{
		return;
	}
	M_Order = Order;
	M_Motion.SetWay(FindWayTo(Place));
	// Not from here: the queue is still busy with starting this order.
	bM_IsOrderOver = not M_Motion.GetHasWay();
}

void APDFloater::EndOrder()
{
	M_Order = EAbilityID::IdIdle;
	bM_IsOrderOver = false;
	const UCommandData* const Orders = GetIsValidCommandData();
	if (not IsValid(Orders) || not Orders->GetHasQueuedMovementCommandAfterActive())
	{
		M_Motion.Stop();
	}
}

void APDFloater::FinishOrder()
{
	const EAbilityID Order = M_Order;
	M_Order = EAbilityID::IdIdle;
	bM_IsOrderOver = false;
	DoneExecutingCommand(Order);
}

bool APDFloater::ApplyRotateTowardsStep(const float RemainingYawDegrees, const float DeltaSeconds)
{
	const float Most = TurnRate * DeltaSeconds;
	M_Motion.SetYaw(M_Motion.GetYaw() + FMath::Clamp(RemainingYawDegrees, -Most, Most));
	return FMath::Abs(RemainingYawDegrees) <= Most;
}

bool APDFloater::GoOnItsOwn(const FVector& Place)
{
	if (GetIsMovedByOrder() || not bM_IsFloating)
	{
		return false;
	}
	M_Motion.SetWay(FindWayTo(Place));
	return M_Motion.GetHasWay();
}

void APDFloater::StopOnItsOwn()
{
	if (not GetIsMovedByOrder())
	{
		M_Motion.Stop();
	}
}

void APDFloater::Fall(const float DeltaSeconds)
{
	using namespace PDFloaterStatics;
	if (M_SecondsFalling >= FallSeconds)
	{
		// Lies there: from now on it only sinks.
		return;
	}
	const FVector Place = GetActorLocation();
	if (M_SecondsFalling <= 0.f)
	{
		M_FallFromHeight = Place.Z;
		if (not M_Ground.Look(Place, Place.Z - GetClearanceCm(), M_FallToHeight) || M_FallToHeight > Place.Z)
		{
			M_FallToHeight = Place.Z;
		}
	}
	M_SecondsFalling += DeltaSeconds;
	const float Share = FMath::Square(FMath::Min(M_SecondsFalling / FallSeconds, 1.f));
	SetActorLocation(FVector(Place.X, Place.Y, FMath::Lerp(M_FallFromHeight, M_FallToHeight, Share)), false, nullptr,
	                 ETeleportType::TeleportPhysics);
}
