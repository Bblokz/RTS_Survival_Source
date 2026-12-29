// Copyright (C) Bas Blokzijl - All rights reserved.

#include "AttackMoveGiveUp.h"

#include "GameFramework/Actor.h"

void FAttackMoveGiveUp::ForgetAll()
{
	M_LeftTargets.Reset();
	M_Target.Reset();
	bM_HasLeftBehindWall = false;
}

void FAttackMoveGiveUp::BeginFight(const AActor* const Target)
{
	M_Target = Target;
	M_LowestHealth = 0.f;
	M_BlockedSeconds = 0.f;
	M_InReachSeconds = 0.f;
	M_OutOfReachSeconds = 0.f;
	bM_HasLooked = false;
}

bool FAttackMoveGiveUp::GetMustLeave(const FAttackMoveLook& Look, const float SecondsSinceLastLook)
{
	// Compared with the lowest health so far: a target that is healed as fast as it is hurt will never die.
	const bool bIsHurt = not bM_HasLooked || Look.TargetHealth < M_LowestHealth;
	if (bIsHurt)
	{
		M_LowestHealth = Look.TargetHealth;
		M_BlockedSeconds = 0.f;
		M_InReachSeconds = 0.f;
		M_OutOfReachSeconds = 0.f;
		bM_HasLooked = true;
		return false;
	}
	if (not Look.bCanFight)
	{
		return false;
	}
	const float UselessAfter = FMath::Max(UselessSeconds, ReloadsBeforeUseless * Look.SlowestReloadSeconds);
	if (not Look.bIsInReach)
	{
		M_BlockedSeconds = 0.f;
		M_OutOfReachSeconds += SecondsSinceLastLook;
		if (M_OutOfReachSeconds < UselessAfter)
		{
			return false;
		}
		Leave(Look, false);
		return true;
	}
	M_InReachSeconds += SecondsSinceLastLook;
	M_BlockedSeconds = Look.bIsLineBlocked ? M_BlockedSeconds + SecondsSinceLastLook : 0.f;
	const bool bIsBlocked = M_BlockedSeconds >= BlockedSeconds;
	if (not bIsBlocked && M_InReachSeconds < UselessAfter)
	{
		return false;
	}
	Leave(Look, not Look.bIsLineBlocked);
	return true;
}

void FAttackMoveGiveUp::Leave(const FAttackMoveLook& Look, const bool bIsUseless)
{
	M_LeftTargets.RemoveAll([this](const FLeftTarget& Left)
	{
		return not Left.Target.IsValid() || Left.Target == M_Target;
	});
	M_LeftTargets.Add({M_Target, bIsUseless});
	bM_HasLeftBehindWall |= Look.bIsInReach && Look.bIsLineBlocked;
	M_Target.Reset();
}

bool FAttackMoveGiveUp::GetIsLeftAlone(const AActor& Target, const FVector& /*UnitPlace*/, const TFunctionRef<bool()> GetIsLineClear)
{
	const int32 Index = M_LeftTargets.IndexOfByPredicate([&Target](const FLeftTarget& Left)
	{
		return Left.Target.Get() == &Target;
	});
	const bool bWasLeft = Index != INDEX_NONE;
	if (not bWasLeft && not bM_HasLeftBehindWall)
	{
		return false;
	}
	if (bWasLeft && M_LeftTargets[Index].bIsUseless)
	{
		return true;
	}
	if (not GetIsLineClear())
	{
		return true;
	}
	if (bWasLeft)
	{
		M_LeftTargets.RemoveAtSwap(Index);
	}
	return false;
}
