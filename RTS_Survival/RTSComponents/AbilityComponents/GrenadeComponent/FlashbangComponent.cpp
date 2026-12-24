// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FlashbangComponent.h"

#include "Components/PointLightComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "NiagaraSystem.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/InfantryKnockdown.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ApplyBehaviourAbilityComponent/ApplyBehaviourAbilityComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"

namespace Flashbang
{
	constexpr float ShockSeconds = 4.f;

	void PlayFlash(UWorld& World, const FVector& Location, const float Radius)
	{
		if (World.GetNetMode() == NM_DedicatedServer)
		{
			return;
		}
		constexpr float FlashHeight = 110.f;
		constexpr float FlashIntensity = 8000000.f;
		constexpr float FlashSeconds = 0.14f;
		constexpr float LightRadiusScale = 1.8f;
		UPointLightComponent* Light = NewObject<UPointLightComponent>(&World);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetWorldLocation(Location + FVector::UpVector * FlashHeight);
		Light->SetCastShadows(false);
		Light->SetLightColor(FLinearColor(0.78f, 0.91f, 1.f));
		Light->SetAttenuationRadius(Radius * LightRadiusScale);
		Light->SetIntensity(FlashIntensity);
		Light->RegisterComponentWithWorld(&World);
		FTimerHandle Timer;
		World.GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(Light, [Light]()
		{
			Light->DestroyComponent();
		}), FlashSeconds, false);
	}
}

void UFlashbangComponent::Concuss(ASquadController& Squad, const FVector& Location)
{
	UBehaviourComp* Behaviours = Squad.GetBehaviourComponentOfSquad();
	if (not IsValid(Behaviours) || not Squad.GetIsSquadFullyLoadedAndInitialized() || Squad.GetIsInParachuteDrop())
	{
		return;
	}
	// Interrupt before applying the hold so the interrupted order cannot restart when the squad gets up.
	// A normal order change leaves an in-progress throw running. Shock also cancels its release timer.
	const TInlineComponentArray<UGrenadeComponent*> Grenades(&Squad);
	for (UGrenadeComponent* Grenade : Grenades)
	{
		if (not IsValid(Grenade) || Grenade->M_AbilityState != EGrenadeAbilityState::Throwing)
		{
			continue;
		}
		Grenade->CancelThrowGrenade();
	}
	Squad.SetUnitToIdle();
	const TInlineComponentArray<UApplyBehaviourAbilityComponent*> Abilities(&Squad);
	for (const UApplyBehaviourAbilityComponent* Ability : Abilities)
	{
		if (not IsValid(Ability))
		{
			continue;
		}
		Ability->CancelTimedAbility();
	}
	Behaviours->AddBehaviour(UBehSquadConcussed::StaticClass());
	UBehSquadConcussed* Shock = Cast<UBehSquadConcussed>(
		Behaviours->GetBehaviourByClass(UBehSquadConcussed::StaticClass()));
	if (not IsValid(Shock))
	{
		return;
	}
	for (ASquadUnit* Soldier : Squad.GetSquadUnitsChecked())
	{
		Shock->KnockDownSoldier(Soldier, Location);
	}
}

UBehSquadConcussed::UBehSquadConcussed()
{
	M_LifeTimeDuration = Flashbang::ShockSeconds;
	M_TitleText = FRTSRichTextConverter::MakeRTSRich("Concussed", ERTSRichText::Text_BadTitle);
	M_DisplayText = "Flashbang shock. Orders cancelled. Cannot move or fire for 4 seconds.";
	AnimatedTextSettings.TextSettings.TextOnSubjects = FRTSRichTextConverter::MakeRTSRich(
		"Shocked!", ERTSRichText::Text_Bad14);
}

void UBehSquadConcussed::OnAdded(AActor* BehaviourOwner)
{
	Super::OnAdded(BehaviourOwner);
	ASquadController* Squad = Cast<ASquadController>(BehaviourOwner);
	UCommandData* Commands = IsValid(Squad) ? Squad->GetIsValidCommandData() : nullptr;
	if (not IsValid(Commands))
	{
		return;
	}
	// Instant buffs bypass the normal command queue hold.
	const EAbilityID InstantAbilities[] = { EAbilityID::IdApplyBehaviour };
	M_InstantAbilityHold = Commands->BeginAbilitySuppression(this, InstantAbilities);
}

void UBehSquadConcussed::OnRemoved(AActor* BehaviourOwner)
{
	ASquadController* Squad = Cast<ASquadController>(BehaviourOwner);
	UCommandData* Commands = IsValid(Squad) ? Squad->GetIsValidCommandData() : nullptr;
	if (Commands)
	{
		Commands->EndAbilitySuppression(M_InstantAbilityHold);
	}
	Super::OnRemoved(BehaviourOwner);
}

UFlashbangComponent::UFlashbangComponent()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(
		TEXT("/Game/RTS_Survival/Meshes/Weapons/Grenades/Soviet/SM_Rus_RG42.SM_Rus_RG42"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Burst(
		TEXT("/Game/RTS_Survival/SpecialEffects/AdvancedMagicFX13/Particles/Niagara/NS_ky_flash2.NS_ky_flash2"));
	static ConstructorHelpers::FObjectFinder<USoundWave> Sound(
		TEXT("/Game/RTS_Survival/Sounds/Explosions/Grenades/S_Flashbang.S_Flashbang"));
	M_Settings.GrenadeAbility = EGrenadeAbilityType::Flashbang;
	M_Settings.Cooldown = 120.f;
	M_Settings.ThrowRange = 1000.f;
	M_Settings.FuseSecondsAfterLanding = 1.f;
	M_Settings.AoeRange = 300.f;
	M_Settings.Damage = 50.f;
	M_Settings.AoeDamageExponentReduction = 0.f;
	M_Settings.FullArmorPen = 10.f;
	M_Settings.ArmorPenFallOff = 5.f;
	M_Settings.MaxArmorPen = 19.f;
	M_Settings.GrenadeMesh = Mesh.Object;
	M_Settings.ExplosionEffect = Burst.Object;
	M_Settings.ExplosionEffectScale = FVector(2.f);
	M_Settings.ExplosionSound = Sound.Object;
}

void UFlashbangComponent::AddToEligibleSquad(ASquadController& Squad)
{
	static const TSet<FName> EligibleClasses = {
		TEXT("Squad_Ger_Mauser_C"), TEXT("Squad_Ger_MG34_C"), TEXT("Squad_Ger_STG_C"),
		TEXT("Squad_Ger_JagerTrupp_C"), TEXT("Squad_Ger_LMG_C"),
		TEXT("Rus_T2Squad_RedHammer_C"), TEXT("Rus_T2Squad_RedHammerPTRS_C")
	};
	const UClass* Type = Squad.GetClass();
	while (Type && not EligibleClasses.Contains(Type->GetFName()))
	{
		Type = Type->GetSuperClass();
	}
	if (Type && not Squad.FindComponentByClass<UFlashbangComponent>())
	{
		NewObject<UFlashbangComponent>(&Squad)->RegisterComponent();
	}
}

void UFlashbangComponent::NetCopy_Flash(UWorld& World, const FVector& Location, const float Radius)
{
	Flashbang::PlayFlash(World, Location, Radius);
}

void UFlashbangComponent::Detonate(UWorld& World, const FVector& Location, const float Radius, const int32 ThrowingPlayer)
{
	Flashbang::PlayFlash(World, Location, Radius);
	FCollisionObjectQueryParams Objects;
	FRTSPlayerCollision::AddObjectTypesForOverlapLogic(
		Objects, FRTSPlayerCollision::GetOverlapLogicForHostilesOf(ThrowingPlayer));
	TArray<FOverlapResult> Hits;
	World.OverlapMultiByObjectType(Hits, Location, FQuat::Identity, Objects, FCollisionShape::MakeSphere(Radius));
	TSet<ASquadController*> Squads;
	for (const FOverlapResult& Hit : Hits)
	{
		ASquadUnit* Soldier = Cast<ASquadUnit>(Hit.GetActor());
		if (not IsValid(Soldier) || not Soldier->IsUnitAlive() || not Soldier->GetHasSquadController() ||
			not FInfantryKnockdown::GetIsSoldierInTheOpen(*Soldier) ||
			not FRTSPlayerCollision::IsHitDamageableByPlayer(Soldier, Hit.GetComponent(), ThrowingPlayer))
		{
			continue;
		}
		Squads.Add(Soldier->GetSquadControllerChecked());
	}
	for (ASquadController* Squad : Squads)
	{
		if (not IsValid(Squad))
		{
			continue;
		}
		Concuss(*Squad, Location);
	}
}
