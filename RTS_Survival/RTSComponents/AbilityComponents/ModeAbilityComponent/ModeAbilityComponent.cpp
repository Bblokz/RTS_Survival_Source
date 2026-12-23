// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ModeAbilityComponent.h"

#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"


UModeAbilityComponent::UModeAbilityComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UModeAbilityComponent::ActivateMode()
{
	ActivateModeInternal(true);
}

void UModeAbilityComponent::BeginModeWithoutCommand()
{
	ActivateModeInternal(false);
}

void UModeAbilityComponent::EndModeWithoutCommand()
{
	DeactivateModeInternal(false);
}

void UModeAbilityComponent::ActivateModeInternal(const bool bShouldNotifyCommand)
{
	if (bM_IsModeActive || not GetIsValidOwnerBehaviourComponent())
	{
		if (bShouldNotifyCommand)
		{
			NotifyDoneExecuting(EAbilityID::IdActivateMode);
		}
		return;
	}

	for (const TSubclassOf<UBehaviour>& BehaviourClass : ModeAbilitySettings.BehavioursToApply)
	{
		if (not BehaviourClass)
		{
			continue;
		}

		M_OwnerBehaviourComponent->AddBehaviour(BehaviourClass);
	}

	bM_IsModeActive = true;

	ClearAutoDeactivateTimer();
	if (ModeAbilitySettings.bAutoDeactivates && ModeAbilitySettings.ActiveTime > 0.0f)
	{
		if (UWorld* World = GetWorld())
		{
			TWeakObjectPtr<UModeAbilityComponent> WeakThis(this);
			FTimerDelegate TimerDelegate;
			TimerDelegate.BindLambda([WeakThis]()
			{
				if (not WeakThis.IsValid())
				{
					return;
				}
				WeakThis->HandleAutoDeactivate();
			});
			World->GetTimerManager().SetTimer(M_AutoDeactivateTimerHandle, TimerDelegate, ModeAbilitySettings.ActiveTime,
			                                false);
		}
	}

	SwapModeAbilityOnOwner(EAbilityID::IdActivateMode, EAbilityID::IdDisableMode);
	OnModeActivated();
	M_OnModeActiveChanged.Broadcast(true);

	if (bShouldNotifyCommand)
	{
		NotifyDoneExecuting(EAbilityID::IdActivateMode);
	}
}

void UModeAbilityComponent::DeactivateMode()
{
	DeactivateModeInternal(true);
}

bool UModeAbilityComponent::GetIsModeActive() const
{
	return bM_IsModeActive;
}

EModeAbilityType UModeAbilityComponent::GetModeAbilityType() const
{
	return ModeAbilitySettings.ModeType;
}

void UModeAbilityComponent::InitModeAbilitySettings(const FModeAbilitySettings& NewSettings)
{
	if (HasBegunPlay())
	{
		RTSFunctionLibrary::ReportError(
			"InitModeAbilitySettings called after BeginPlay; the ability is already on the command card: "
			+ GetDebugName());
		return;
	}
	ModeAbilitySettings = NewSettings;
}

void UModeAbilityComponent::PostInitProperties()
{
	Super::PostInitProperties();
	if (not GetOwner())
	{
		return;
	}

	ICommands* CommandsInterface = Cast<ICommands>(GetOwner());
	if (CommandsInterface)
	{
		M_OwnerCommandsInterface.SetInterface(CommandsInterface);
		M_OwnerCommandsInterface.SetObject(GetOwner());
	}

	M_OwnerBehaviourComponent = Cast<UBehaviourComp>(
		GetOwner()->GetComponentByClass(UBehaviourComp::StaticClass())
	);
}

void UModeAbilityComponent::BeginPlay()
{
	Super::BeginPlay();
	(void)GetIsValidOwnerCommandsInterface();
	(void)GetIsValidOwnerBehaviourComponent();
	BeginPlay_CheckSettings();
	BeginPlay_AddAbility();
}

bool UModeAbilityComponent::GetIsValidOwnerCommandsInterface() const
{
	if (IsValid(M_OwnerCommandsInterface.GetObject()))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_OwnerCommandsInterface",
		"GetIsValidOwnerCommandsInterface",
	GetOwner()	
	);
	return false;
}

bool UModeAbilityComponent::GetIsValidOwnerBehaviourComponent() const
{
	if (M_OwnerBehaviourComponent.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_OwnerBehaviourComponent",
		"GetIsValidOwnerBehaviourComponent",
		GetOwner()
	);
	return false;
}

void UModeAbilityComponent::BeginPlay_CheckSettings() const
{
	// The rolling shields are the whole effect of their mode.
	const bool bNeedsBehaviours = ModeAbilitySettings.ModeType != EModeAbilityType::RollingShields;
	if (bNeedsBehaviours && ModeAbilitySettings.BehavioursToApply.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("No behaviours configured for mode ability component: " + GetDebugName());
	}

	if (ModeAbilitySettings.bAutoDeactivates && ModeAbilitySettings.ActiveTime <= 0.0f)
	{
		RTSFunctionLibrary::ReportError(
			"Mode ability component set to auto deactivate without valid active time: " + GetDebugName());
	}
}

void UModeAbilityComponent::BeginPlay_AddAbility()
{
	if (not GetOwner())
	{
		return;
	}

	ASquadController* SquadController = Cast<ASquadController>(GetOwner());
	if (SquadController)
	{
		AddAbilityToSquad(SquadController);
		return;
	}

	// An owner that is still in BeginPlay fills its command card afterwards (ATankMaster), which would drop the button.
	UWorld* const World = GetWorld();
	if (GetOwner()->HasActorBegunPlay() || not World)
	{
		AddAbilityToCommands();
		return;
	}
	World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateWeakLambda(this, [this]() { AddAbilityToCommands(); }));
}

void UModeAbilityComponent::AddAbilityToSquad(ASquadController* Squad)
{
	TWeakObjectPtr<UModeAbilityComponent> WeakThis(this);
	auto ApplyLambda = [WeakThis]() -> void
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->AddAbilityToCommands();
	};
	Squad->SquadDataCallbacks.CallbackOnSquadDataLoaded(ApplyLambda, WeakThis);
}

void UModeAbilityComponent::AddAbilityToCommands()
{
	if (not GetIsValidOwnerCommandsInterface())
	{
		return;
	}

	M_OwnerCommandsInterface->AddAbility(MakeAbilityEntry(), ModeAbilitySettings.PreferredAbilityIndex);
}

FUnitAbilityEntry UModeAbilityComponent::MakeAbilityEntry() const
{
	FUnitAbilityEntry NewAbility;
	NewAbility.AbilityId = EAbilityID::IdActivateMode;
	NewAbility.CustomType = static_cast<int32>(ModeAbilitySettings.ModeType);
	return NewAbility;
}

void UModeAbilityComponent::ClearAutoDeactivateTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_AutoDeactivateTimerHandle);
	}
}

void UModeAbilityComponent::HandleAutoDeactivate()
{
	DeactivateModeInternal(false);
}

void UModeAbilityComponent::SwapModeAbilityOnOwner(const EAbilityID OldAbility, const EAbilityID NewAbility) const
{
	if (not GetIsValidOwnerCommandsInterface())
	{
		return;
	}

	FUnitAbilityEntry ModeAbilityEntry;
	ModeAbilityEntry.AbilityId = NewAbility;
	ModeAbilityEntry.CustomType = static_cast<int32>(ModeAbilitySettings.ModeType);

	if (not M_OwnerCommandsInterface->SwapAbility(OldAbility, ModeAbilityEntry))
	{
		const FString FromAbility = Global_GetAbilityIDAsString(OldAbility);
		const FString ToAbility = Global_GetAbilityIDAsString(NewAbility);
		RTSFunctionLibrary::ReportError(
			"Could not swap mode ability from " + FromAbility + " to " + ToAbility + ": " + GetDebugName());
	}
}

void UModeAbilityComponent::DeactivateModeInternal(const bool bShouldNotifyCommand)
{
	if (not bM_IsModeActive)
	{
		if (bShouldNotifyCommand)
		{
			NotifyDoneExecuting(EAbilityID::IdDisableMode);
		}
		return;
	}

	ClearAutoDeactivateTimer();

	if (not GetIsValidOwnerBehaviourComponent())
	{
		bM_IsModeActive = false;
		SwapModeAbilityOnOwner(EAbilityID::IdDisableMode, EAbilityID::IdActivateMode);
		OnModeDeactivated();
		M_OnModeActiveChanged.Broadcast(false);
		if (bShouldNotifyCommand)
		{
			NotifyDoneExecuting(EAbilityID::IdDisableMode);
		}
		return;
	}

	for (const TSubclassOf<UBehaviour>& BehaviourClass : ModeAbilitySettings.BehavioursToApply)
	{
		if (not BehaviourClass)
		{
			continue;
		}

		M_OwnerBehaviourComponent->RemoveBehaviour(BehaviourClass);
	}

	bM_IsModeActive = false;
	SwapModeAbilityOnOwner(EAbilityID::IdDisableMode, EAbilityID::IdActivateMode);
	OnModeDeactivated();
	M_OnModeActiveChanged.Broadcast(false);

	if (bShouldNotifyCommand)
	{
		NotifyDoneExecuting(EAbilityID::IdDisableMode);
	}
}

FString UModeAbilityComponent::GetDebugName() const
{
	const AActor* Owner = GetOwner();
	if (IsValid(Owner))
	{
		return Owner->GetName() + " with component: " + GetName();
	}
	return "Null Owner";
}

void UModeAbilityComponent::NotifyDoneExecuting(const EAbilityID AbilityId) const
{
	if (not GetIsValidOwnerCommandsInterface())
	{
		return;
	}

	M_OwnerCommandsInterface->DoneExecutingCommand(AbilityId);
}
