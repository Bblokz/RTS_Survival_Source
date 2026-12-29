// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailDerrick.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailSettings.h"

namespace ShieldRailDerrickPrivate
{
	// As in rotunda_manifest.json: the middle of the drum on the dome, and where the rope leaves the boom.
	const FVector Axis(-540.0, 0.0, 1662.0);
	const FVector RopeTop(1852.9, 0.0, 902.6);

	// Degrees per second.
	constexpr double IdleTurnSpeed = 3.5;
	constexpr double WorkTurnSpeed = 9.0;
	constexpr double HoistSpeed = 90.0;
	constexpr double IdleHoldSeconds = 6.0;
	constexpr double WorkHoldSeconds = 2.5;
	constexpr double ShortestMoveSeconds = 0.5;
	// The load hangs 13 m above the ground.
	constexpr double RopeUp = 1050.0;

	constexpr double SwayDegrees = 0.8;
	constexpr double SwayPeriod = 6.0;
	// The length of the rope mesh.
	constexpr double RopeMeshLength = 100.0;

	struct FStop
	{
		double Yaw = 0.0;
		// How far the load goes down there. It stays above the bays, which are up to nine metres high.
		double Rope = RopeUp;
	};

	const TArray<FStop>& GetStops(const bool bWorks)
	{
		static const TArray<FStop> Idle = {{-98.0, RopeUp}, {-50.0, RopeUp}};
		// The yard behind the med bay, the med bay, the yard again, the repair bay.
		static const TArray<FStop> Work = {{-100.0, 1600.0}, {-74.0, 1270.0}, {-100.0, 1600.0}, {-40.0, 1270.0}};
		return bWorks ? Work : Idle;
	}

	UStaticMeshComponent* MakePart(USceneComponent& Parent, const TSoftObjectPtr<UStaticMesh>& Mesh, const FName Name)
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Parent.GetOwner(), Name);
		Part->SetStaticMesh(Mesh.LoadSynchronous());
		Part->SetupAttachment(&Parent);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetGenerateOverlapEvents(false);
		Part->SetReceivesDecals(false);
		Part->RegisterComponent();
		return Part;
	}
}

void FShieldRailDerrickMotion::Advance(const double Seconds, const bool bWorks)
{
	M_Seconds += Seconds;
	const double Alpha = FMath::SmoothStep(0.0, 1.0, M_Seconds / M_MoveSeconds);
	M_Yaw = FMath::Lerp(M_FromYaw, M_ToYaw, Alpha);
	M_Rope = FMath::Lerp(M_FromRope, M_ToRope, Alpha);
	if (M_Seconds >= M_MoveSeconds)
	{
		StartNextMove(bWorks);
	}
}

void FShieldRailDerrickMotion::StartNextMove(const bool bWorks)
{
	using namespace ShieldRailDerrickPrivate;
	M_Seconds = 0.0;
	M_FromYaw = M_ToYaw;
	M_FromRope = M_ToRope;
	switch (M_Move)
	{
	case EMove::Turn:
		M_Move = EMove::Lower;
		M_ToRope = GetStops(bM_Works)[M_StopIndex].Rope;
		break;
	case EMove::Lower:
		M_Move = EMove::Hold;
		break;
	case EMove::Hold:
		M_Move = EMove::Lift;
		M_ToRope = RopeUp;
		break;
	case EMove::Lift:
		M_Move = EMove::Turn;
		M_StopIndex = bWorks == bM_Works ? (M_StopIndex + 1) % GetStops(bWorks).Num() : 0;
		bM_Works = bWorks;
		M_ToYaw = GetStops(bWorks)[M_StopIndex].Yaw;
		break;
	}
	const double TurnSeconds = FMath::Abs(M_ToYaw - M_FromYaw) / (bM_Works ? WorkTurnSpeed : IdleTurnSpeed);
	const double HoistSeconds = FMath::Abs(M_ToRope - M_FromRope) / HoistSpeed;
	const double HoldSeconds = M_Move == EMove::Hold ? (bM_Works ? WorkHoldSeconds : IdleHoldSeconds) : 0.0;
	M_MoveSeconds = FMath::Max3(TurnSeconds, HoistSeconds, FMath::Max(HoldSeconds, ShortestMoveSeconds));
}

void UShieldRailDerrick::SetUp()
{
	using namespace ShieldRailDerrickPrivate;
	const UShieldRailSettings& Settings = *GetDefault<UShieldRailSettings>();
	M_Boom = MakePart(*this, Settings.HQDerrickBoom, TEXT("DerrickBoom"));
	M_Rope = MakePart(*M_Boom, Settings.HQDerrickRope, TEXT("DerrickRope"));
	M_Load = MakePart(*M_Boom, Settings.HQDerrickLoad, TEXT("DerrickLoad"));
	SetHeight(0.0);
	Show();
}

bool UShieldRailDerrick::GetIsValidParts() const
{
	if (IsValid(M_Boom) && IsValid(M_Rope) && IsValid(M_Load))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Boom", "GetIsValidParts", GetOwner());
	return false;
}

void UShieldRailDerrick::SetHeight(const double Height)
{
	SetRelativeLocation(ShieldRailDerrickPrivate::Axis + FVector(0.0, 0.0, Height));
}

void UShieldRailDerrick::Paint(const FVector4& TeamColor) const
{
	if (GetIsValidParts())
	{
		M_Boom->SetCustomPrimitiveDataVector4(FRTS_TeamColor::TeamColorPrimitiveDataIndex, TeamColor);
	}
}

void UShieldRailDerrick::Advance(const double Seconds, const bool bWorks)
{
	if (not GetIsValidParts())
	{
		return;
	}
	M_Motion.Advance(Seconds, bWorks);
	M_SwaySeconds = FMath::Fmod(M_SwaySeconds + Seconds, ShieldRailDerrickPrivate::SwayPeriod);
	Show();
}

void UShieldRailDerrick::Show() const
{
	using namespace ShieldRailDerrickPrivate;
	const double Sway = SwayDegrees * FMath::Sin(UE_DOUBLE_TWO_PI * M_SwaySeconds / SwayPeriod);
	const FRotator Hanging(0.0, 0.0, Sway);
	const double Length = M_Motion.GetRopeLength();
	M_Boom->SetRelativeRotation(FRotator(0.0, M_Motion.GetYawDegrees(), 0.0));
	M_Rope->SetRelativeTransform(FTransform(Hanging, RopeTop, FVector(1.0, 1.0, Length / RopeMeshLength)));
	M_Load->SetRelativeLocationAndRotation(RopeTop + Hanging.RotateVector(FVector(0.0, 0.0, -Length)), Hanging);
}
