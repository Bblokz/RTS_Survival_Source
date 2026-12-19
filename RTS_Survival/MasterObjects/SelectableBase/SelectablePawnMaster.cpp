// Copyright (C) Bas Blokzijl - All rights reserved.
#include "SelectablePawnMaster.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Components/BoxComponent.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowType.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"


ASelectablePawnMaster::ASelectablePawnMaster(const FObjectInitializer& ObjectInitializer)
	: AHpPawnMaster(ObjectInitializer)
{
}

bool ASelectablePawnMaster::GetIsUnitInCombat() const
{
	if(not GetIsValidRTSComponent())
	{
		return false;
	}
	return RTSComponent->GetIsUnitInCombat();
}

void ASelectablePawnMaster::PropagateNewAggroStance(const ERTSAggroBehaviour NewStance)
{
	
}

void ASelectablePawnMaster::PropagateNewTargetPreference(const ETargetPreference TargetPreference)
{
	
}

void ASelectablePawnMaster::SetUnitSelectable(const bool bIsSelectable)
{
	if (not GetIsValidSelectionComponent())
	{
		return;
	}
	SelectionComponent->SetCanBeSelected(bIsSelectable);
}

void ASelectablePawnMaster::SetUnitSelected(const bool bIsSelected) const
{
	if (not GetIsValidSelectionComponent())
	{
		return;
	}
	if (bIsSelected)
	{
		SelectionComponent->SetUnitSelected();
	}
	else
	{
		SelectionComponent->SetUnitDeselected();
	}
}

FVector ASelectablePawnMaster::GetOwnerLocation() const
{
	return GetActorLocation();
}

FString ASelectablePawnMaster::GetOwnerName() const
{
	return GetName();
}

AActor* ASelectablePawnMaster::GetOwnerActor()
{
	return this;
}

float ASelectablePawnMaster::GetUnitRepairRadius()
{
	if (not GetIsValidRTSComponent())
	{
		return 100.f;
	}
	return RTSComponent->GetFormationUnitInnerRadius() / 2;
}


void ASelectablePawnMaster::BeginPlay()
{
	Super::BeginPlay();
	// Right after the components began play, where variant Blueprints used to destroy them in their own BeginPlay.
	BeginPlay_DestroyRemovedInheritedComponents();
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		// A spectator pawn has no RTS selection UI. A playing guest keeps its real controller.
		PlayerController = Cast<ACPPController>(UGameplayStatics::GetPlayerController(this, 0));
		return;
	}
	if (const UWorld* World = GetWorld())
	{
		APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
		if (IsValid(PC))
		{
			if (ACPPController* RTSController = Cast<ACPPController>(PC))
			{
				PlayerController = RTSController;
			}
			else if (not FRTS_Statics::GetIsInPreGameHangar(this))
			{
				RTSFunctionLibrary::ReportFailedCastError("RTSPlayerController",
				                                          "ACPPController",
				                                          "ASelectablePawnMaster::BeginPlay");
			}
		}
		else
		{
			RTSFunctionLibrary::ReportNullErrorInitialisation(this, "PlayerController",
			                                                  "ASelectablePawnMaster::BeginPlay");
		}
	}
}

void ASelectablePawnMaster::BeginPlay_DestroyRemovedInheritedComponents()
{
	if (M_RemovedInheritedComponents.IsEmpty())
	{
		return;
	}
	TInlineComponentArray<UActorComponent*> Components;
	GetComponents(Components);
	for (const FName ComponentName : M_RemovedInheritedComponents)
	{
		UActorComponent* const* const ComponentToRemove = Components.FindByPredicate(
			[ComponentName](const UActorComponent* Component)
			{
				return IsValid(Component) && Component->GetFName() == ComponentName;
			});
		if (ComponentToRemove == nullptr)
		{
			RTSFunctionLibrary::ReportError("M_RemovedInheritedComponents of " + GetName() + " lists " +
				ComponentName.ToString() + ", which the unit has no component of."
				"\nAt function: ASelectablePawnMaster::BeginPlay_DestroyRemovedInheritedComponents");
			continue;
		}
		(*ComponentToRemove)->DestroyComponent();
	}
}

void ASelectablePawnMaster::PostInitProperties()
{
	Super::PostInitProperties();
}

void ASelectablePawnMaster::PostInitializeComponents()
{
	// Important; first init the RTS component!
	Super::PostInitializeComponents();

	UnitCommandData = NewObject<UCommandData>(this);
	// Pass on a reference to self so the CommandData can access the interface.
	UnitCommandData->InitCommandData(this);
	UObject* Outer = UnitCommandData->GetOuter();
	if (Outer != this)
	{
		RTSFunctionLibrary::ReportError("The outer on this CommandData is not set to this object."
			"\n ASelectablePawnMaster::PostInitializeComponents");
	}


	// Initialize the Selection component
	SelectionComponent = FindComponentByClass<USelectionComponent>();
	if (!IsValid(SelectionComponent))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(
			this,
			"SelectionComponent",
			"ASelectablePawnMaster::PostInitializeComponents");
	}
	PostInitComp_InitFowBehaviour(RTSComponent);
}


void ASelectablePawnMaster::SetUnitToIdleSpecificLogic()
{
}

UCommandData* ASelectablePawnMaster::GetIsValidCommandData()
{
	if (UnitCommandData)
	{
		return UnitCommandData;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "UnitCommandData",
	                                                      "ASelectablePawnMaster::GetIsValidCommandData");
	return nullptr;
}


void ASelectablePawnMaster::DoneExecutingCommand(EAbilityID AbilityFinished)
{
	if (GetShouldIgnoreCommandCompletion(AbilityFinished))
	{
		return;
	}
	ICommands::DoneExecutingCommand(AbilityFinished);
}

bool ASelectablePawnMaster::GetShouldIgnoreCommandCompletion(const EAbilityID AbilityFinished)
{
	return false;
}

void ASelectablePawnMaster::StopBehaviourTree()
{
}

void ASelectablePawnMaster::StopMovement()
{
}


void ASelectablePawnMaster::UnitDies(const ERTSDeathType DeathType)
{
	// Set death flag.
	Super::UnitDies(DeathType);
	// Deselect the unit if it is selected.
	if (GetIsValidPlayerControler() && GetIsSelected())
	{
		PlayerController->RemovePawnFromSelectionAndUpdateUI(this);
	}
}

void ASelectablePawnMaster::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	// Deselect the unit if it is selected.
	if (IsValid(PlayerController) && IsValid(SelectionComponent))
	{
		// No error report as selection comp is valid.
		if (not GetIsSelected())
		{
			return;
		}
		PlayerController->RemovePawnFromSelectionAndUpdateUI(this);
	}
}

bool ASelectablePawnMaster::GetIsValidPlayerControler() const
{
	if (IsValid(PlayerController))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("No valid player controller on pawn:" + GetName());
	return false;
}

bool ASelectablePawnMaster::GetIsValidSelectionComponent() const
{
	if (IsValid(SelectionComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("No valid selection component on pawn:" + GetName());
	return false;
}

bool ASelectablePawnMaster::GetIsSelected() const
{
	if (not GetIsValidSelectionComponent())
	{
		return false;
	}
	return SelectionComponent->GetIsSelected();
}

void ASelectablePawnMaster::PostInitComp_InitFowBehaviour(URTSComponent* MyRTSComponent)
{
	if (not IsValid(MyRTSComponent))
	{
		RTSFunctionLibrary::ReportError("Cannot setup fow behaviour for pawn: + " + GetName() +
			"\n as it has no valid RTSComponent");
		return;
	}
	FowComponent = NewObject<UFowComp>(this, TEXT("FowComponent"));
	if (IsValid(FowComponent))
	{
		FowComponent->RegisterComponent();
		// Human units contribute to allied fog.
		// The unit either has a vision bubble or is hidden/shown depending on their fow position.
		// Note that pawns of the enemy should always have a vision radius and hence are passiveEnemyVision.
		const EFowBehaviour FowBehaviour = FRTSPlayers::IsHumanPlayer(MyRTSComponent->GetOwningPlayer())
			                                   ? EFowBehaviour::Fow_Active
			                                   : EFowBehaviour::Fow_PassiveEnemyVision;
		// No start immediately as this pawn could have been async loaded and does not participate yet.
		FowComponent->StartFow(FowBehaviour, false);
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this, "FowComponent", "ATankMaster::BeginPlay");
	}
}
