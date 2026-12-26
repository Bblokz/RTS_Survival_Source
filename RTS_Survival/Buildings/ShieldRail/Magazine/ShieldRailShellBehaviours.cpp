// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailShellBehaviours.h"

#include "GameFramework/Actor.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/AnimatedIconTypes.h"
#include "ShieldRailMagazineComponent.h"

namespace ShieldRailShellBehavioursPrivate
{
	constexpr EShieldRailShellKind Kinds[] = {
		EShieldRailShellKind::ArmourPiercing, EShieldRailShellKind::HighExplosive, EShieldRailShellKind::Radixite};
	constexpr EBehaviourAbilityType Buttons[] = {
		EBehaviourAbilityType::RailShellsArmourPiercing, EBehaviourAbilityType::RailShellsHighExplosive,
		EBehaviourAbilityType::RailShellsRadixite};
}

TSubclassOf<UBehaviour> UBehShieldRailLoaded::GetClassOfKind(const EShieldRailShellKind Kind)
{
	switch (Kind)
	{
	case EShieldRailShellKind::ArmourPiercing:
		return UBehShieldRailLoadedAP::StaticClass();
	case EShieldRailShellKind::HighExplosive:
		return UBehShieldRailLoadedHE::StaticClass();
	default:
		return UBehShieldRailLoadedRadixite::StaticClass();
	}
}

void UBehShieldRailLoaded::Setup(const EBehaviourIcon Icon, const TCHAR* Title, const TCHAR* Text)
{
	BehaviourLifeTime = EBehaviourLifeTime::Permanent;
	BehaviourStackRule = EBehaviourStackRule::Exclusive;
	BehaviourIcon = Icon;
	M_BuffType = EBuffDebuffType::Buff;
	M_TitleText = Title;
	M_DisplayText = Text;
	AnimatedIconSettings.IconSettings.bUseIcons = true;
	AnimatedIconSettings.IconSettings.IconType = ERTSVerticalAnimatedIcon::AmmoResupply;
	AnimatedIconSettings.IconSettings.LocalOffset = FVector(0.0, 0.0, 300.0);
	AnimatedIconSettings.RepeatStrategy = EBehaviourRepeatedVerticalIconStrategy::InfiniteRepeats;
	AnimatedIconSettings.RepeatInterval = 6.f;
}

UBehShieldRailLoadedAP::UBehShieldRailLoadedAP()
{
	Setup(EBehaviourIcon::APCR_Rounds, TEXT("Armour-piercing salvo"), TEXT("Next salvo: more penetration."));
}

UBehShieldRailLoadedHE::UBehShieldRailLoadedHE()
{
	Setup(EBehaviourIcon::ExplosiveShells, TEXT("High-explosive salvo"), TEXT("Next salvo: more damage and a wider blast."));
}

UBehShieldRailLoadedRadixite::UBehShieldRailLoadedRadixite()
{
	Setup(EBehaviourIcon::FlameNapalmAbility, TEXT("Radixite salvo"), TEXT("Next salvo: more damage, and the ground burns."));
}

TSubclassOf<UBehaviour> UBehShieldRailKind::GetClassOfKind(const EShieldRailShellKind Kind)
{
	switch (Kind)
	{
	case EShieldRailShellKind::ArmourPiercing:
		return UBehShieldRailKindAP::StaticClass();
	case EShieldRailShellKind::HighExplosive:
		return UBehShieldRailKindHE::StaticClass();
	default:
		return UBehShieldRailKindRadixite::StaticClass();
	}
}

void UBehShieldRailKind::Setup(const EShieldRailShellKind Kind, const EBehaviourIcon Icon, const TCHAR* Title)
{
	M_Kind = Kind;
	BehaviourLifeTime = EBehaviourLifeTime::Permanent;
	BehaviourStackRule = EBehaviourStackRule::Exclusive;
	BehaviourIcon = Icon;
	M_BuffType = EBuffDebuffType::Neutral;
	M_TitleText = Title;
	M_DisplayText = TEXT("The next cart gets these shells.");
}

void UBehShieldRailKind::OnAdded(AActor* BehaviourOwner)
{
	Super::OnAdded(BehaviourOwner);
	UShieldRailMagazineComponent* Magazine =
		IsValid(BehaviourOwner) ? BehaviourOwner->FindComponentByClass<UShieldRailMagazineComponent>() : nullptr;
	UBehaviourComp* Behaviours = GetOwningBehaviourComp();
	if (not IsValid(Magazine) || not IsValid(Behaviours))
	{
		return;
	}
	Magazine->SetKind(M_Kind);
	for (const EShieldRailShellKind Kind : ShieldRailShellBehavioursPrivate::Kinds)
	{
		if (Kind != M_Kind)
		{
			Behaviours->RemoveBehaviour(GetClassOfKind(Kind));
		}
	}
}

UBehShieldRailKindAP::UBehShieldRailKindAP()
{
	Setup(EShieldRailShellKind::ArmourPiercing, EBehaviourIcon::APCR_Rounds, TEXT("Armour-piercing shells"));
}

UBehShieldRailKindHE::UBehShieldRailKindHE()
{
	Setup(EShieldRailShellKind::HighExplosive, EBehaviourIcon::ExplosiveShells, TEXT("High-explosive shells"));
}

UBehShieldRailKindRadixite::UBehShieldRailKindRadixite()
{
	Setup(EShieldRailShellKind::Radixite, EBehaviourIcon::FlameNapalmAbility, TEXT("Radixite shells"));
}

void UShieldRailKindAbility::AddAll(AActor& Building)
{
	if (IsValid(Building.FindComponentByClass<UShieldRailKindAbility>()))
	{
		return;
	}
	for (const EShieldRailShellKind Kind : ShieldRailShellBehavioursPrivate::Kinds)
	{
		UShieldRailKindAbility* Button = NewObject<UShieldRailKindAbility>(&Building);
		Button->SetKind(Kind);
		Button->RegisterComponent();
		Building.AddInstanceComponent(Button);
	}
}

void UShieldRailKindAbility::SetKind(const EShieldRailShellKind Kind)
{
	const int32 Index = static_cast<int32>(Kind);
	BehaviourAbilitySettings.BehaviourAbility = ShieldRailShellBehavioursPrivate::Buttons[Index];
	BehaviourAbilitySettings.PreferredAbilityIndex = Index;
	BehaviourAbilitySettings.Cooldown = 1;
	BehaviourAbilitySettings.BehaviourApplied = UBehShieldRailKind::GetClassOfKind(Kind);
}
