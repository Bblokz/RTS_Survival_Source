// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BehSquadElectroShocked.h"

#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"

namespace BehSquadElectroShockedConstants
{
	// Longer than the armour's check interval, so the slow does not flicker while the squad stays close.
	constexpr float ShockSeconds = 1.5f;
	constexpr float WalkSpeedMultiplier = 0.55f;
	// With the component's own 2 s interval the slow would outlast the shock.
	constexpr float TickIntervalSeconds = 0.5f;
}

UBehSquadElectroShocked::UBehSquadElectroShocked()
{
	BehaviourLifeTime = EBehaviourLifeTime::Timed;
	M_LifeTimeDuration = BehSquadElectroShockedConstants::ShockSeconds;
	M_ComponentTickIntervalSeconds = BehSquadElectroShockedConstants::TickIntervalSeconds;
	BehaviourStackRule = EBehaviourStackRule::Refresh;
	M_MaxStackCount = 1;
	BehaviourIcon = EBehaviourIcon::SuppresiveShockline;
	M_BuffType = EBuffDebuffType::Debuff;
	M_TitleText = FRTSRichTextConverter::MakeRTSRich("Shocked", ERTSRichText::Text_BadTitle);
	M_DisplayText = "Too close to charged armour: the squad walks slowly.";
	BehaviourMovementMultipliers.MaxWalkSpeedMultiplier = BehSquadElectroShockedConstants::WalkSpeedMultiplier;
}

bool UBehSquadElectroShocked::ShockSquadOf(ASquadUnit& Soldier)
{
	if (not Soldier.GetHasSquadController())
	{
		return false;
	}
	ASquadController* const Squad = Soldier.GetSquadControllerChecked();
	if (not IsValid(Squad) || Squad->GetIsInParachuteDrop() || not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		return false;
	}
	const UCargoSquad* const CargoSquad = Squad->FindComponentByClass<UCargoSquad>();
	if (IsValid(CargoSquad) && CargoSquad->GetIsInsideCargo())
	{
		return false;
	}
	UBehaviourComp* const BehaviourComp = Squad->GetBehaviourComponentOfSquad();
	if (not IsValid(BehaviourComp))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			Squad, TEXT("BehaviourComponent"), TEXT("UBehSquadElectroShocked::ShockSquadOf"), Squad);
		return false;
	}
	BehaviourComp->AddBehaviour(StaticClass());
	return true;
}
