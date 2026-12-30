// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDFogBlindBehaviour.h"

#include "PDUnitNumbers.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

UPDFogBlindBehaviour::UPDFogBlindBehaviour()
{
	BehaviourLifeTime = EBehaviourLifeTime::Timed;
	BehaviourStackRule = EBehaviourStackRule::Refresh;
	BehaviourIcon = EBehaviourIcon::RadiationDamage;
	M_BuffType = EBuffDebuffType::Debuff;
	M_LifeTimeDuration = PDUnitNumbers::SporeFog::BlindSeconds;
	M_TitleText = TEXT("Spore Fog");
	M_DisplayText = TEXT("Sees less far until it is out of the fog");
}

void UPDFogBlindBehaviour::ApplyTo(AActor& Unit)
{
	const ASquadUnit* const Soldier = Cast<ASquadUnit>(&Unit);
	AActor* const Whole = Soldier != nullptr ? Cast<AActor>(Soldier->GetSquadControllerChecked()) : &Unit;
	UBehaviourComp* const Behaviours = IsValid(Whole) ? Whole->FindComponentByClass<UBehaviourComp>() : nullptr;
	if (not IsValid(Behaviours))
	{
		return;
	}
	if (UBehaviour* const Blind = Behaviours->GetBehaviourByClass(StaticClass()))
	{
		Blind->RefreshLifetime();
		return;
	}
	Behaviours->AddBehaviour(StaticClass());
}

void UPDFogBlindBehaviour::OnAdded(AActor* const BehaviourOwner)
{
	Super::OnAdded(BehaviourOwner);
	SetVision(BehaviourOwner, PDUnitNumbers::SporeFog::VisionShare);
}

void UPDFogBlindBehaviour::OnRemoved(AActor* const BehaviourOwner)
{
	constexpr float AllOfIt = 1.f;
	SetVision(BehaviourOwner, AllOfIt);
	Super::OnRemoved(BehaviourOwner);
}

void UPDFogBlindBehaviour::SetVision(const AActor* const Unit, const float Share)
{
	TArray<const AActor*> Eyes = {Unit};
	if (const ASquadController* const Squad = Cast<ASquadController>(Unit))
	{
		for (const ASquadUnit* const Soldier : Squad->GetSquadUnitsForNetRoster())
		{
			Eyes.Add(Soldier);
		}
	}
	for (const AActor* const Eye : Eyes)
	{
		UFowComp* const Fow = IsValid(Eye) ? Eye->FindComponentByClass<UFowComp>() : nullptr;
		if (IsValid(Fow))
		{
			Fow->SetTemporaryVisionMultiplier(Share);
		}
	}
}
