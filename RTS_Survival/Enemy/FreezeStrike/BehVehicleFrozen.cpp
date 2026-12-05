// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BehVehicleFrozen.h"

#include "GameFramework/Actor.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"

namespace BehVehicleFrozenConstants
{
	// Only used when the behaviour is added without a duration; the freeze strike always passes its own.
	constexpr float DefaultFreezeSeconds = 10.f;
	// The behaviour component ticks every 2 s by default; the thaw must come on time.
	constexpr float ComponentTickIntervalSeconds = 0.25f;
}

UBehVehicleFrozen::UBehVehicleFrozen()
{
	using namespace BehVehicleFrozenConstants;
	// Everything else (stack rule, icon, hidden abilities, text placement) is the crew stun's.
	AnimatedTextSettings.TextSettings.TextOnSubjects = FRTSRichTextConverter::MakeRTSRich(
		"Frozen!", ERTSRichText::Text_Bad14);
	M_TitleText = FRTSRichTextConverter::MakeRTSRich("Frozen", ERTSRichText::Text_BadTitle);
	M_DisplayText = "Frozen in place: the vehicle can neither move nor fire. Orders wait until it thaws.";
	M_BuffType = EBuffDebuffType::Debuff;
	M_LifeTimeDuration = DefaultFreezeSeconds;
	M_ComponentTickIntervalSeconds = ComponentTickIntervalSeconds;
}

void UBehVehicleFrozen::OnAdded(AActor* BehaviourOwner)
{
	// The stun idles the vehicle and clears its queue first; the hold then keeps every later order waiting.
	Super::OnAdded(BehaviourOwner);
	HoldOwnerOrders(BehaviourOwner);
}

void UBehVehicleFrozen::OnRemoved(AActor* BehaviourOwner)
{
	// The stun gives the move abilities back first: an order that waited is checked against the card when it starts.
	Super::OnRemoved(BehaviourOwner);
	ReleaseOwnerOrders(BehaviourOwner);
}

UCommandData* UBehVehicleFrozen::GetCommandDataOfOwner(AActor* BehaviourOwner) const
{
	if (not IsValid(BehaviourOwner))
	{
		return nullptr;
	}
	ICommands* CommandsInterface = Cast<ICommands>(BehaviourOwner);
	if (CommandsInterface == nullptr)
	{
		return nullptr;
	}
	return CommandsInterface->GetIsValidCommandData();
}

void UBehVehicleFrozen::HoldOwnerOrders(AActor* BehaviourOwner)
{
	UCommandData* CommandData = GetCommandDataOfOwner(BehaviourOwner);
	if (not IsValid(CommandData))
	{
		return;
	}
	CommandData->BeginCommandExecutionHold(this);
}

void UBehVehicleFrozen::ReleaseOwnerOrders(AActor* BehaviourOwner)
{
	// A vehicle destroyed while frozen has no orders left to resume; the hold lapses with this behaviour.
	if (not IsValid(BehaviourOwner) || BehaviourOwner->IsActorBeingDestroyed())
	{
		return;
	}
	UCommandData* CommandData = GetCommandDataOfOwner(BehaviourOwner);
	if (not IsValid(CommandData))
	{
		return;
	}
	CommandData->EndCommandExecutionHold(this);
}
