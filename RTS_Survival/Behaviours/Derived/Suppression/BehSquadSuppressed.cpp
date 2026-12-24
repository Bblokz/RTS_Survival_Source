// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BehSquadSuppressed.h"

#include "Engine/World.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace BehSquadSuppressedConstants
{
	constexpr float SuppressionSeconds = 3.f;
	// A strafe lands dozens of impacts a second around a squad; one refresh for all of them is enough.
	constexpr float MinSecondsBetweenRefreshes = 0.25f;
	// The behaviour component ticks every 2 s by default; a 3 s suppression must end on time and catch soldiers who
	// are still braking.
	constexpr float ComponentTickIntervalSeconds = 0.1f;
	constexpr float TextHeightAboveSquadCm = 300.f;
	constexpr float TextRiseCm = 75.f;
	constexpr float TextVisibleSeconds = 1.5f;
	constexpr float TextFadeOutSeconds = 0.5f;
}

UBehSquadSuppressed::UBehSquadSuppressed()
{
	using namespace BehSquadSuppressedConstants;
	BehaviourLifeTime = EBehaviourLifeTime::Timed;
	M_LifeTimeDuration = SuppressionSeconds;
	BehaviourStackRule = EBehaviourStackRule::Refresh;
	M_MaxStackCount = 1;
	// The tick lies soldiers back down that were still moving when the suppression started.
	bM_UsesTick = true;
	M_ComponentTickIntervalSeconds = ComponentTickIntervalSeconds;

	BehaviourIcon = EBehaviourIcon::SuppresiveShockline;
	M_BuffType = EBuffDebuffType::Debuff;
	M_TitleText = FRTSRichTextConverter::MakeRTSRich("Suppressed", ERTSRichText::Text_BadTitle);
	M_DisplayText = "Pinned down: the squad lies flat and can neither move nor fire. Orders wait until it is up.";

	AnimatedTextSettings.AmountRepeats = 1;
	AnimatedTextSettings.RepeatStrategy = EBehaviourRepeatedVerticalTextStrategy::PerAmountRepeats;
	AnimatedTextSettings.TextSettings.bUseText = true;
	AnimatedTextSettings.TextSettings.TextOnSubjects = FRTSRichTextConverter::MakeRTSRich(
		"Suppressed!", ERTSRichText::Text_Bad14);
	AnimatedTextSettings.TextSettings.bAutoWrap = false;
	AnimatedTextSettings.TextSettings.InJustification = ETextJustify::Center;
	AnimatedTextSettings.TextSettings.TextOffset = FVector(0.f, 0.f, TextHeightAboveSquadCm);
	AnimatedTextSettings.TextSettings.InSettings.VisibleDuration = TextVisibleSeconds;
	AnimatedTextSettings.TextSettings.InSettings.FadeOutDuration = TextFadeOutSeconds;
	AnimatedTextSettings.TextSettings.InSettings.DeltaZ = TextRiseCm;
}

bool UBehSquadSuppressed::SuppressSquadOf(AActor* SoldierOrSquad, TSubclassOf<UBehSquadSuppressed> SuppressionClass)
{
	ASquadController* Squad = FindSquadOf(SoldierOrSquad);
	if (not IsValid(Squad) || not GetMayBeSuppressed(*Squad))
	{
		return false;
	}
	UBehaviourComp* BehaviourComp = Squad->GetBehaviourComponentOfSquad();
	if (not IsValid(BehaviourComp))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			Squad, TEXT("BehaviourComponent"), TEXT("UBehSquadSuppressed::SuppressSquadOf"), Squad);
		return false;
	}
	const TSubclassOf<UBehSquadSuppressed> AppliedClass = SuppressionClass
		                                                      ? SuppressionClass
		                                                      : TSubclassOf<UBehSquadSuppressed>(StaticClass());
	const UBehSquadSuppressed* ActiveSuppression = Cast<UBehSquadSuppressed>(
		BehaviourComp->GetBehaviourByClass(AppliedClass));
	const UWorld* World = Squad->GetWorld();
	if (IsValid(ActiveSuppression) && IsValid(World) && World->GetTimeSeconds() - ActiveSuppression->M_LastAppliedWorldSeconds
		< BehSquadSuppressedConstants::MinSecondsBetweenRefreshes)
	{
		return true;
	}
	BehaviourComp->AddBehaviour(AppliedClass);
	return true;
}

bool UBehSquadSuppressed::GetIsSquadSuppressed(const ASquadController& Squad)
{
	const UBehaviourComp* BehaviourComp = Squad.GetBehaviourComponentOfSquad();
	if (not IsValid(BehaviourComp))
	{
		return false;
	}
	const TArray<UBehaviour*> Behaviours = BehaviourComp->GetBehaviours();
	for (const UBehaviour* Behaviour : Behaviours)
	{
		if (IsValid(Behaviour) && Behaviour->IsA<UBehSquadSuppressed>())
		{
			return true;
		}
	}
	return false;
}

void UBehSquadSuppressed::OnAdded(AActor* BehaviourOwner)
{
	M_SquadController = Cast<ASquadController>(BehaviourOwner);
	M_LastAppliedWorldSeconds = GetWorldSeconds();
	if (GetIsValidSquadController())
	{
		// Orders first: stopping the squad's command halts its soldiers, who then go down where they stand.
		HoldSquadOrders();
		SuppressSoldiers();
		BlockSquadWeapons();
	}
	// Make sure to call the bp event.
	Super::OnAdded(BehaviourOwner);
}

void UBehSquadSuppressed::OnRemoved(AActor* BehaviourOwner)
{
	// A squad that carries on with an order gets up at once instead of sliding along the ground while it stands up.
	ReleaseSoldiers(not GetWillSquadResumeOrder());
	ReleaseSquadWeapons();
	ReleaseSquadOrders();
	M_SquadController.Reset();
	// Make sure to call the bp event.
	Super::OnRemoved(BehaviourOwner);
}

void UBehSquadSuppressed::OnTick(const float DeltaTime)
{
	static_cast<void>(DeltaTime);
	for (const TWeakObjectPtr<ASquadUnit>& WeakSoldier : M_SuppressedSoldiers)
	{
		if (ASquadUnit* Soldier = WeakSoldier.Get())
		{
			Soldier->MaintainSuppression();
		}
	}
}

void UBehSquadSuppressed::OnRefreshed(UBehaviour* RefreshingBehaviour)
{
	static_cast<void>(RefreshingBehaviour);
	M_LastAppliedWorldSeconds = GetWorldSeconds();
}

bool UBehSquadSuppressed::GetIsValidSquadController() const
{
	if (M_SquadController.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_SquadController"),
		TEXT("UBehSquadSuppressed::GetIsValidSquadController (only squads can be suppressed)"),
		this);
	return false;
}

void UBehSquadSuppressed::HoldSquadOrders() const
{
	UCommandData* CommandData = M_SquadController->GetIsValidCommandData();
	if (not IsValid(CommandData))
	{
		return;
	}
	CommandData->BeginCommandExecutionHold(const_cast<UBehSquadSuppressed*>(this));
}

void UBehSquadSuppressed::ReleaseSquadOrders() const
{
	// Silent: a squad destroyed while suppressed has no orders left to resume. Its queue goes with it, and the hold
	// lapses with this behaviour, so nothing starts on a squad that is being torn down.
	if (not M_SquadController.IsValid() || M_SquadController->IsActorBeingDestroyed())
	{
		return;
	}
	UCommandData* CommandData = M_SquadController->GetIsValidCommandData();
	if (not IsValid(CommandData))
	{
		return;
	}
	CommandData->EndCommandExecutionHold(const_cast<UBehSquadSuppressed*>(this));
}

void UBehSquadSuppressed::SuppressSoldiers()
{
	M_SuppressedSoldiers.Reset();
	// Stopping the squad's command can end this behaviour, which clears the squad.
	if (not M_SquadController.IsValid())
	{
		return;
	}
	const TArray<ASquadUnit*> Soldiers = M_SquadController->GetSquadUnitsChecked();
	for (ASquadUnit* Soldier : Soldiers)
	{
		// Seated in a vehicle or a building: out of the fire, and nowhere to lie down.
		if (not RTSFunctionLibrary::RTSIsValid(Soldier) || IsValid(Soldier->GetAttachParentActor()))
		{
			continue;
		}
		Soldier->BeginSuppression(this);
		M_SuppressedSoldiers.Add(Soldier);
	}
}

void UBehSquadSuppressed::ReleaseSoldiers(const bool bStandUpInPlace)
{
	for (const TWeakObjectPtr<ASquadUnit>& WeakSoldier : M_SuppressedSoldiers)
	{
		if (ASquadUnit* Soldier = WeakSoldier.Get())
		{
			Soldier->EndSuppression(this, bStandUpInPlace);
		}
	}
	M_SuppressedSoldiers.Reset();
}

void UBehSquadSuppressed::BlockSquadWeapons()
{
	M_BlockedWeapons.Reset();
	if (not M_SquadController.IsValid())
	{
		return;
	}
	const TArray<UWeaponState*> Weapons = M_SquadController->GetWeaponsOfSquad();
	for (UWeaponState* Weapon : Weapons)
	{
		if (not IsValid(Weapon))
		{
			continue;
		}
		// Keyed on this suppression, like the soldiers' own block: adding it twice to a rifle changes nothing.
		Weapon->SetModuleFireRestriction(this, true);
		M_BlockedWeapons.Add(Weapon);
	}
}

void UBehSquadSuppressed::ReleaseSquadWeapons()
{
	for (const TWeakObjectPtr<UWeaponState>& WeakWeapon : M_BlockedWeapons)
	{
		if (UWeaponState* Weapon = WeakWeapon.Get())
		{
			Weapon->SetModuleFireRestriction(this, false);
		}
	}
	M_BlockedWeapons.Reset();
}

bool UBehSquadSuppressed::GetWillSquadResumeOrder() const
{
	// Silent: called on removal, also when the squad is already gone.
	if (not M_SquadController.IsValid())
	{
		return false;
	}
	const UCommandData* CommandData = M_SquadController->GetIsValidCommandData();
	return IsValid(CommandData) && CommandData->GetIsActiveCommandWaitingForHoldRelease() &&
		CommandData->GetCurrentActiveCommand() != EAbilityID::IdIdle;
}

float UBehSquadSuppressed::GetWorldSeconds() const
{
	const AActor* OwningActor = GetOwningActor();
	const UWorld* World = IsValid(OwningActor) ? OwningActor->GetWorld() : nullptr;
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

ASquadController* UBehSquadSuppressed::FindSquadOf(AActor* SoldierOrSquad)
{
	if (ASquadController* Squad = Cast<ASquadController>(SoldierOrSquad))
	{
		return Squad;
	}
	const ASquadUnit* Soldier = Cast<ASquadUnit>(SoldierOrSquad);
	if (not IsValid(Soldier) || not Soldier->GetHasSquadController())
	{
		return nullptr;
	}
	return Soldier->GetSquadControllerChecked();
}

bool UBehSquadSuppressed::GetMayBeSuppressed(const ASquadController& Squad)
{
	if (Squad.GetIsInParachuteDrop() || not Squad.GetIsSquadFullyLoadedAndInitialized())
	{
		return false;
	}
	const UCargoSquad* CargoSquad = Squad.FindComponentByClass<UCargoSquad>();
	return not IsValid(CargoSquad) || not CargoSquad->GetIsInsideCargo();
}
