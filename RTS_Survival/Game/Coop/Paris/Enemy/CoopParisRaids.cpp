// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisRaids.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "CoopParisEnemyController.h"
#include "CoopParisSovietUnits.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSupplyCaptureComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisRaidsPrivate
{
	constexpr double CheckSeconds = 5.0;
	// Long enough to walk to a base and fight there.
	constexpr double RaidLifeSeconds = 300.0;
	constexpr double TargetExtentCm = 3000.0;
	// Two raids never meet at one base.
	constexpr double ApartSeconds = 90.0;

	const TCHAR* GetBankName(const int32 Bank)
	{
		return Bank == 0 ? TEXT("south") : TEXT("north");
	}
}

void FCoopParisRaids::Start(const ACoopParisEnemyController& Controller, const FVector (&Targets)[2],
                            const float FirstSeconds, const float NorthDelaySeconds)
{
	const double First = Controller.GetWorld()->GetTimeSeconds() + FirstSeconds;
	M_NextRaid[0] = First;
	M_NextRaid[1] = First + NorthDelaySeconds;
	M_Targets[0] = Targets[0];
	M_Targets[1] = Targets[1];
	bM_IsRunning = true;
}

void FCoopParisRaids::Step(ACoopParisEnemyController& Controller, const FCoopParisEnemyPace& Pace,
                           const FCoopParisEnemyPlaces& Places)
{
	using namespace CoopParisRaidsPrivate;
	if (not bM_IsRunning)
	{
		return;
	}
	const double Now = Controller.GetWorld()->GetTimeSeconds();
	const bool bChecks = Now >= M_NextCheck;
	M_NextCheck = bChecks ? Now + CheckSeconds : M_NextCheck;
	for (int32 Bank = 0; Bank < Banks; ++Bank)
	{
		if (bChecks)
		{
			KeepGoing(Controller, Bank);
		}
		if (Now < M_NextRaid[Bank])
		{
			continue;
		}
		M_NextRaid[Bank] += Pace.RaidSeconds;
		(void)Send(Controller, Places, Bank, Pace.RaidSize);
	}
}

int32 FCoopParisRaids::GetExtraBank(const ECoopParisCrown Spared, const int32 ExtraRaids)
{
	if (Spared == ECoopParisCrown::Tower)
	{
		return ExtraRaids % Banks;
	}
	return Spared == ECoopParisCrown::Invalides ? 0 : 1;
}

bool FCoopParisRaids::TrySendExtra(ACoopParisEnemyController& Controller, const FCoopParisEnemyPace& Pace,
                                   const FCoopParisEnemyPlaces& Places, const ECoopParisCrown Spared)
{
	using namespace CoopParisRaidsPrivate;
	const int32 Bank = GetExtraBank(Spared, M_ExtraRaids);
	const double Now = Controller.GetWorld()->GetTimeSeconds();
	const bool bIsAlone = Now - M_LastRaid[Bank] >= ApartSeconds && M_NextRaid[Bank] - Now >= ApartSeconds;
	if (not bM_IsRunning || not bIsAlone || Send(Controller, Places, Bank, FMath::Min(Pace.GroupSize, Pace.RaidSize)) <= 0)
	{
		return false;
	}
	++M_ExtraRaids;
	UE_LOG(LogTemp, Display, TEXT("RTS_PARIS extra_raid %d on %s, spared crown %s"), M_ExtraRaids, GetBankName(Bank), CoopParis::Name(Spared));
	return true;
}

int32 FCoopParisRaids::Send(ACoopParisEnemyController& Controller, const FCoopParisEnemyPlaces& Places, const int32 Bank,
                           const int32 Units)
{
	const int32 FreePlaces = Controller.GetFreePlaces();
	TArray<AActor*> Spare;
	(void)CoopParisSovietUnits::TryTakeFromPool(Controller, 1, FreePlaces > 0 ? Units - 1 : Units, Spare);
	for (AActor* const Unit : Spare)
	{
		AddUnit(Controller, Bank, *Unit);
	}
	const int32 CalledIn = FMath::Min(Units - Spare.Num(), FreePlaces);
	M_LastRaid[Bank] = Controller.GetWorld()->GetTimeSeconds();
	UE_LOG(LogTemp, Display, TEXT("RTS_PARIS raid on %s units=%d called_in=%d"), CoopParisRaidsPrivate::GetBankName(Bank),
	       Spare.Num() + CalledIn, CalledIn);
	const FVector Gate = CoopParisSovietUnits::GetGate(Places.Base, M_Targets[Bank]);
	for (int32 Index = 0; Index < CalledIn; ++Index)
	{
		CoopParisSovietUnits::CallIn(Controller, FCoopParisEnemyPlan::GetAttackOption(Index),
		                             CoopParisSovietUnits::Spread(Gate, Index), M_Targets[Bank] - Gate, M_Targets[Bank],
		                             [WeakController = TWeakObjectPtr<ACoopParisEnemyController>(&Controller), Bank](AActor& Unit)
		                             {
			                             if (WeakController.IsValid())
			                             {
				                             WeakController->OnRaiderCalledIn(Bank, Unit);
			                             }
		                             });
	}
	return Spare.Num() + CalledIn;
}

void FCoopParisRaids::AddUnit(ACoopParisEnemyController& Controller, const int32 Bank, AActor& Unit)
{
	if (not bM_IsRunning)
	{
		return;
	}
	Unit.Tags.AddUnique(SkirmishSupplyCapture::CapturerTag);
	M_Raiders[Bank].Add({&Unit, Controller.GetWorld()->GetTimeSeconds() + CoopParisRaidsPrivate::RaidLifeSeconds});
}

void FCoopParisRaids::KeepGoing(ACoopParisEnemyController& Controller, const int32 Bank)
{
	using namespace CoopParisRaidsPrivate;
	const double Now = Controller.GetWorld()->GetTimeSeconds();
	for (int32 Index = M_Raiders[Bank].Num() - 1; Index >= 0; --Index)
	{
		AActor* const Unit = M_Raiders[Bank][Index].Unit.Get();
		if (not RTSFunctionLibrary::RTSIsValid(Unit))
		{
			M_Raiders[Bank].RemoveAt(Index);
			continue;
		}
		if (Now >= M_Raiders[Bank][Index].LeavesPoolAt)
		{
			CoopParisSovietUnits::GiveToPool(Controller, *Unit);
			M_Raiders[Bank].RemoveAt(Index);
			continue;
		}
		// A squad whose soldiers still load refuses its first order, so this check also sends the raid off.
		const bool bIsUnderWay = FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), M_Targets[Bank]) > ArrivedCm;
		if (bIsUnderWay && CoopParisSovietUnits::GetIsIdle(*Unit))
		{
			SkirmishUnitOrders::IssueAttackMove(*Unit, M_Targets[Bank], TargetExtentCm);
		}
	}
}

TArray<TWeakObjectPtr<AActor>> FCoopParisRaids::GetRaiders(const int32 Bank) const
{
	TArray<TWeakObjectPtr<AActor>> Units;
	for (const FRaider& Raider : M_Raiders[Bank])
	{
		Units.Add(Raider.Unit);
	}
	return Units;
}

void FCoopParisRaids::Dismiss()
{
	bM_IsRunning = false;
	for (TArray<FRaider>& Raiders : M_Raiders)
	{
		for (const FRaider& Raider : Raiders)
		{
			if (Raider.Unit.IsValid())
			{
				Raider.Unit->Tags.Remove(SkirmishSupplyCapture::CapturerTag);
			}
		}
		Raiders.Reset();
	}
}
