// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisStrike.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "RTS_Survival/Game/Coop/Paris/Data/CoopParisData.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisStrikePrivate
{
	// The barrage first; the commander who has it gets the large one.
	constexpr EGlobalAbility Candidates[] = {EGlobalAbility::GA_Barrage, EGlobalAbility::GA_LargeBarrage};

	bool GetIsParis(const UWorld* const World)
	{
		const FRTSCoopMatchSetup* const Setup = World && World->URL.HasOption(TEXT("RTSCoop"))
			? URTSLobbyService::Frozen(World) : nullptr;
		return Setup && Setup->Shared.Map == ERTSCoopMap::Paris;
	}

	const FText& GetReason()
	{
		static const FText Reason = INVTEXT("Needs the Arc de Triomphe");
		return Reason;
	}
}

void FCoopParisRecharge::See(const int32 RemainingSeconds, const bool bIsUsable)
{
	const bool bIsCharging = RemainingSeconds > 0;
	if (bM_IsCharging && not bIsCharging && bIsUsable)
	{
		bM_HasFinished = true;
	}
	bM_HasFinished = bM_HasFinished && not bIsCharging && bIsUsable;
	bM_IsCharging = bIsCharging;
}

bool FCoopParisRecharge::Take()
{
	const bool bHasFinished = bM_HasFinished;
	bM_HasFinished = false;
	return bHasFinished;
}

EGlobalAbility CoopParisStrike::Choose(const TArray<EGlobalAbility>& Kit)
{
	for (const EGlobalAbility Candidate : CoopParisStrikePrivate::Candidates)
	{
		if (not Kit.Contains(Candidate))
		{
			return Candidate;
		}
	}
	return EGlobalAbility::GA_None;
}

void UCoopParisStrikeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	M_LoadedHandle = UGlobalAbilitiesManager::OnPlayerAbilitiesLoaded().AddUObject(
		this, &UCoopParisStrikeSubsystem::OnAbilitiesLoaded);
}

void UCoopParisStrikeSubsystem::Deinitialize()
{
	UGlobalAbilitiesManager::OnPlayerAbilitiesLoaded().Remove(M_LoadedHandle);
	M_Strikes.Reset();
	Super::Deinitialize();
}

void UCoopParisStrikeSubsystem::OnAbilitiesLoaded(UGlobalAbilitiesManager& Manager)
{
	const bool bIsHere = Manager.GetWorld() == GetWorld() && CoopParisStrikePrivate::GetIsParis(GetWorld());
	if (not bIsHere || Manager.GetIsAbilityPreviewManager())
	{
		return;
	}
	TArray<EGlobalAbility> Kit;
	for (const TObjectPtr<UGlobalAbility>& Loaded : Manager.GetLoadedAbilities())
	{
		if (IsValid(Loaded))
		{
			Kit.Add(Loaded->GetAbilityType());
		}
	}
	FMissionGrantedGlobalAbility Grant;
	Grant.Ability = CoopParisStrike::Choose(Kit);
	Grant.CooldownSeconds = FMath::RoundToInt32(UCoopParisData::Load()->Gifts.StrikeSeconds);
	Grant.bFreeOfCost = true;
	constexpr bool bNeedsSight = true;
	if (not IsValid(Manager.AddMatchAbility(Grant, bNeedsSight)))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: a player could not get the strike of the Arc de Triomphe."));
		return;
	}
	M_Strikes.Add(&Manager, Grant.Ability);
	constexpr bool bIsUsable = false;
	SetIsUsable(Manager, bIsUsable);
}

UGlobalAbility* UCoopParisStrikeSubsystem::FindStrike(const UGlobalAbilitiesManager* const Manager) const
{
	const EGlobalAbility* const Strike = M_Strikes.Find(Manager);
	return Strike && IsValid(Manager) ? Manager->FindLoadedAbilityByType(*Strike) : nullptr;
}

void UCoopParisStrikeSubsystem::SetIsUsable(UGlobalAbilitiesManager& Manager, const bool bIsUsable) const
{
	if (const EGlobalAbility* const Strike = M_Strikes.Find(&Manager))
	{
		Manager.SetMatchAbilitySuspended(*Strike, not bIsUsable, CoopParisStrikePrivate::GetReason());
	}
}
