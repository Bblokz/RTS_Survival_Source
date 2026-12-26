// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Animation/AnimMontage.h"
#include "Components/SlateWrapperTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

/** Test only: whether a soldier kneels to fire depends on the cover he leaves, so a test has to ask for it. */
namespace WarsawDeathKneel
{
	constexpr float StandsStillCmPerSecond = 10.f;

	template <typename StructType>
	StructType* FindData(USquadUnitAnimInstance& Anim, const TCHAR* const Name)
	{
		const FStructProperty* const Property = FindFProperty<FStructProperty>(USquadUnitAnimInstance::StaticClass(), Name);
		return Property ? Property->ContainerPtrToValuePtr<StructType>(&Anim) : nullptr;
	}

	void Kneel(USquadUnitAnimInstance& Anim)
	{
		FAimOffsetTypes* const Offsets = FindData<FAimOffsetTypes>(Anim, TEXT("AimOffsets"));
		FAimPositionMontages* const Stances = FindData<FAimPositionMontages>(Anim, TEXT("AimPositionMontages"));
		if (Offsets == nullptr || Stances == nullptr || Stances->AimPosition != ESquadAimPosition::Standing)
		{
			return;
		}
		Offsets->UpdateAOForNewAimPosition(ESquadAimPosition::Crouch);
		UAnimMontage* const Montage = Stances->GetToCrouchAimPositionMontage(Offsets->M_AimOffsetType);
		if (IsValid(Montage))
		{
			(void)Anim.Montage_Play(Montage);
		}
		Stances->ActiveAimPositionMontage = ESquadAimPositionMontage::NoActiveAimPositionMontage;
	}

	FAutoConsoleCommandWithWorldAndArgs Command(
		TEXT("WAR.Death.Kneel"), TEXT("<x> <y> <radius>: soldiers of player 1 who stand still there kneel."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() < 3 || not IsValid(World))
			{
				return;
			}
			const FVector Centre(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), 0.f);
			for (TActorIterator<ASquadUnit> Soldier(World); Soldier; ++Soldier)
			{
				const bool bIsMeant = FRTSPlayers::GetOwningPlayerOfActor(*Soldier) == RTSPlayers::HumanPlayer &&
					FVector::Dist2D(Soldier->GetActorLocation(), Centre) < FCString::Atof(*Args[2]) &&
					Soldier->GetVelocity().Size() < StandsStillCmPerSecond;
				if (bIsMeant && IsValid(Soldier->GetAnimBP_SquadUnit()))
				{
					Kneel(*Soldier->GetAnimBP_SquadUnit());
				}
			}
		}));
}

#endif
