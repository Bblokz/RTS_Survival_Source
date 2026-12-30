// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDRootRunner.h"

#include "PDWormNumbers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDWormAnimInstance.h"

namespace PDRootRunnerStatics
{
	constexpr float TurnCheckSeconds = 0.2f;
	// The body goes on drilling this long after a round, so that it does not stop between two.
	constexpr float DrillsOnSeconds = 1.2f;
	// Below the yaw the drill reaches, so that it always gets to drill.
	constexpr float TurnFromDegrees = 0.6f * PDWormNumbers::RootRunner::DrillYawDegrees;
	constexpr float TouchCheckSeconds = 0.05f;
	// A place this far from the last one is on something else.
	constexpr float OtherPreyCm = 120.f;
}

APDRootRunner::APDRootRunner(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NavAgentType = ERTSNavAgents::LightTank;
}

FPDHull APDRootRunner::GetHull() const
{
	using namespace PDWormNumbers::RootRunner;
	return {ETankSubtype::Tank_PD_RootRunner, ArmorFront, ArmorSide, ArmorRear};
}

FPDWormBite APDRootRunner::GetBiteNumbers() const
{
	using namespace PDWormNumbers::RootRunner;
	FPDWormBite Numbers;
	Numbers.Weapon = TEXT("PD_RootRunnerDrill");
	Numbers.ReachCm = DrillReachCm;
	Numbers.YawDegrees = DrillYawDegrees;
	Numbers.WindUpSeconds = DrillStartsSeconds;
	Numbers.bWaitsForMouth = true;
	return Numbers;
}

float APDRootRunner::GetHuntRange() const
{
	return PDWormNumbers::RootRunner::HuntRangeCm;
}

void APDRootRunner::OnBiteStrikes(const FVector& WorldTarget)
{
	if (FVector::DistSquared2D(M_DrillPlace, WorldTarget) > FMath::Square(PDRootRunnerStatics::OtherPreyCm))
	{
		M_Touch.Restart();
		Bite->SetMouthTouches(false);
	}
	M_DrillPlace = WorldTarget;
	M_DrillSeconds = PDRootRunnerStatics::DrillsOnSeconds;
	if (UPDWormAnimInstance* const Body = GetWormBody())
	{
		Body->Drill(WorldTarget, PDRootRunnerStatics::DrillsOnSeconds);
	}
}

void APDRootRunner::UpdateTouch(const float DeltaSeconds)
{
	M_DrillSeconds -= DeltaSeconds;
	M_SecondsSinceTouchCheck += DeltaSeconds;
	if (M_SecondsSinceTouchCheck < PDRootRunnerStatics::TouchCheckSeconds || not IsValid(Bite))
	{
		return;
	}
	if (M_DrillSeconds > 0.f)
	{
		M_Touch.Update(GetGapOfMouth(), M_SecondsSinceTouchCheck);
	}
	else
	{
		M_Touch.Restart();
	}
	M_SecondsSinceTouchCheck = 0.f;
	Bite->SetMouthTouches(M_Touch.GetTouches());
}

float APDRootRunner::GetGapOfMouth() const
{
	const UPDWormAnimInstance* const Body = GetWormBody();
	if (not IsValid(Body))
	{
		// A mesh without a procedural body has no mouth to wait for.
		return 0.f;
	}
	const FVector Mouth = Body->GetMouthPlace();
	// Guests do not know its prey, and ground that it was ordered to attack is no prey: there the place itself counts.
	return IsValid(Bite->GetCurrentTargetActor()) ? Bite->GetGapToPrey(Body->GetNeckPlace(), Mouth) : FVector::Dist2D(Mouth, M_DrillPlace);
}

void APDRootRunner::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateTouch(DeltaSeconds);
	if (FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive() || not IsValid(Bite))
	{
		return;
	}
	M_SecondsToTurnCheck -= DeltaSeconds;
	if (M_SecondsToTurnCheck <= 0.f)
	{
		M_SecondsToTurnCheck = PDRootRunnerStatics::TurnCheckSeconds;
		UpdateTurnToTarget();
	}
	if (not bM_TurnsBowToTarget)
	{
		return;
	}
	// The last steps are with nothing left to turn, until the hull stands still.
	const bool bIsDone = ApplyRotateTowardsStep(IsValid(Bite->GetCurrentTargetActor()) ? GetYawToTarget() : 0.f, DeltaSeconds);
	bM_TurnsBowToTarget = not bIsDone;
}

void APDRootRunner::UpdateTurnToTarget()
{
	if (bM_TurnsBowToTarget || not IsValid(Bite->GetPreyBeside()))
	{
		return;
	}
	const EAbilityID Order = GetActiveCommandID();
	const bool bMayTurn = Order == EAbilityID::IdAttack || Order == EAbilityID::IdIdle;
	bM_TurnsBowToTarget = bMayTurn && FMath::Abs(GetYawToTarget()) > PDRootRunnerStatics::TurnFromDegrees;
}

float APDRootRunner::GetYawToTarget() const
{
	const FVector ToTarget = Bite->GetCurrentTargetActor()->GetActorLocation() - GetActorLocation();
	return FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, ToTarget.Rotation().Yaw);
}
