// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BehVehicleChilled.h"

#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"

namespace BehVehicleChilledConstants
{
	// Only used when added without a duration; the spraying weapon always passes its own.
	constexpr float DefaultChillSeconds = 5.f;
	// The behaviour component ticks every 2 s by default; the thaw must come on time.
	constexpr float ComponentTickIntervalSeconds = 0.25f;
	// A chilled vehicle still moves; stopping it for good is the freeze strike's job.
	constexpr float MinSpeedMultiplier = 0.1f;
}

UBehVehicleChilled::UBehVehicleChilled()
{
	using namespace BehVehicleChilledConstants;
	BehaviourLifeTime = EBehaviourLifeTime::Timed;
	BehaviourStackRule = EBehaviourStackRule::Refresh;
	M_MaxStackCount = 1;
	bM_UsesTick = true;
	M_LifeTimeDuration = DefaultChillSeconds;
	M_ComponentTickIntervalSeconds = ComponentTickIntervalSeconds;
	M_BuffType = EBuffDebuffType::Debuff;
	BehaviourIcon = EBehaviourIcon::CryoChilled;

	AnimatedTextSettings.AmountRepeats = 1;
	AnimatedTextSettings.RepeatStrategy = EBehaviourRepeatedVerticalTextStrategy::PerAmountRepeats;
	AnimatedTextSettings.TextSettings.bUseText = true;
	AnimatedTextSettings.TextSettings.TextOffset = FVector(0.f, 0.f, 300.f);
	AnimatedTextSettings.TextSettings.InJustification = ETextJustify::Center;
	AnimatedTextSettings.TextSettings.TextOnSubjects = FRTSRichTextConverter::MakeRTSRich(
		"Brittle!", ERTSRichText::Text_Bad14);
	M_TitleText = FRTSRichTextConverter::MakeRTSRich("Chilled", ERTSRichText::Text_BadTitle);
	M_DisplayText = "Drives slower and its armour is brittle: the Cold Store's main gun does far more damage.";
}

void UBehVehicleChilled::SetSpeedMultiplier(const float NewSpeedMultiplier)
{
	M_SpeedMultiplier = FMath::Clamp(NewSpeedMultiplier, BehVehicleChilledConstants::MinSpeedMultiplier, 1.f);
}

void UBehVehicleChilled::OnAdded(AActor* BehaviourOwner)
{
	if (ATankMaster* const Vehicle = Cast<ATankMaster>(BehaviourOwner))
	{
		constexpr float FullTurnRate = 1.f;
		Vehicle->SetMobilityRestriction(this, M_SpeedMultiplier, FullTurnRate);
		M_SlowedVehicle = Vehicle;
	}
	// Make sure to call the bp event.
	Super::OnAdded(BehaviourOwner);
}

void UBehVehicleChilled::OnRemoved(AActor* BehaviourOwner)
{
	if (M_SlowedVehicle.IsValid())
	{
		M_SlowedVehicle->ClearMobilityRestriction(this);
	}
	M_SlowedVehicle.Reset();
	// Make sure to call the bp event.
	Super::OnRemoved(BehaviourOwner);
}
