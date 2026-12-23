// Copyright (C) Bas Blokzijl - All rights reserved.


#include "FieldConstructionAbilityComponent.h"
#include "RTS_Survival/Environment/Net/RTSNetUnitBars.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetLoadedAsset.h"


#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/KismetMathLibrary.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/GameUI/Pooled_TimedProgressBars/Pooling/Manager/RTSTimedProgressBarManager.h"
#include "RTS_Survival/GameUI/Pooled_TimedProgressBars/Pooling/WorldSubSystem/RTSTimedProgressBarWorldSubsystem.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldConstruction.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"


UFieldConstructionAbilityComponent::UFieldConstructionAbilityComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UFieldConstructionAbilityComponent::AddStaticPreviewWaitingForConstruction(AStaticPreviewMesh* StaticPreview)
{
	M_StaticPreviewsWaitingForConstruction.Add(StaticPreview);
}


void UFieldConstructionAbilityComponent::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_SetOwningSquadController();
	BeginPlay_SetFieldTypeOnConstructionData();
	BeginPlay_ValidateSettings();
	BeginPlay_CacheTimedProgressBarManager();
	BeginPlay_AddAbility();
}

void UFieldConstructionAbilityComponent::BeginPlay_SetFieldTypeOnConstructionData()
{
	// This needs to be saved for the player preview mesh system so we can provide back what type of field construction is placed after a valid placement.
	FieldConstructionAbilitySettings.FieldConstructionData.FieldConstructionType = FieldConstructionAbilitySettings.
		FieldConstructionType;
}

void UFieldConstructionAbilityComponent::BeginPlay_SetOwningSquadController()
{
	if (not GetOwner())
	{
		RTSFunctionLibrary::ReportError("Owner missing for FieldConstructionAbilityComponent.");
		return;
	}
	M_OwningSquadController = Cast<ASquadController>(GetOwner());
	const bool bIsOnVehicle = not IsValid(M_OwningSquadController) && Cast<ICommands>(GetOwner()) != nullptr;
	if (bIsOnVehicle)
	{
		// A derived component does the building there.
		return;
	}
	(void)GetIsValidSquadController();
}

void UFieldConstructionAbilityComponent::BeginPlay_ValidateSettings() const
{
	if (FieldConstructionAbilitySettings.Cooldown < 0)
	{
		RTSFunctionLibrary::ReportError("Field construction ability has negative cooldown configured.");
	}

	if (FieldConstructionAbilitySettings.ConstructionTime <= 0.f)
	{
		RTSFunctionLibrary::ReportError(
			"Field construction ability has non-positive base construction time configured.");
	}

	if (not FieldConstructionAbilitySettings.FieldConstructionClass)
	{
		RTSFunctionLibrary::ReportError("Field construction ability is missing FieldConstructionClass.");
	}

	if (not FieldConstructionAbilitySettings.PreviewMesh)
	{
		RTSFunctionLibrary::ReportError("Field construction ability is missing PreviewMesh.");
	}
}

void UFieldConstructionAbilityComponent::BeginPlay_CacheTimedProgressBarManager()
{
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError(
			"World missing while caching timed progress bar manager for field construction component.");
		return;
	}

	URTSTimedProgressBarWorldSubsystem* ProgressBarSubsystem = World->GetSubsystem<
		URTSTimedProgressBarWorldSubsystem>();
	if (not IsValid(ProgressBarSubsystem))
	{
		RTSFunctionLibrary::ReportError("Failed to access timed progress bar world subsystem.");
		return;
	}

	M_TimedProgressBarManager = ProgressBarSubsystem->GetTimedProgressBarManager();
	(void)GetIsValidTimedProgressBarManager();
}

void UFieldConstructionAbilityComponent::BeginPlay_AddAbility()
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
	if (UWorld* World = GetWorld())
	{
		TWeakObjectPtr<UFieldConstructionAbilityComponent> WeakThis(this);
		FTimerDelegate Del;
		Del.BindLambda([WeakThis]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}

			UFieldConstructionAbilityComponent* StrongThis = WeakThis.Get();
			StrongThis->AddAbilityToCommands();
		});
		World->GetTimerManager().SetTimerForNextTick(Del);
	}
}

void UFieldConstructionAbilityComponent::AddAbilityToCommands()
{
	ICommands* const Commands = Cast<ICommands>(GetOwner());
	if (Commands == nullptr)
	{
		(void)GetIsValidCommandsInterface();
		return;
	}
	Commands->AddAbility(MakeAbilityEntry(), FieldConstructionAbilitySettings.PreferredAbilityIndex);
}

FUnitAbilityEntry UFieldConstructionAbilityComponent::MakeAbilityEntry() const
{
	FUnitAbilityEntry NewAbility;
	NewAbility.AbilityId = EAbilityID::IdFieldConstruction;
	NewAbility.CooldownDuration = FieldConstructionAbilitySettings.Cooldown;
	NewAbility.Costs = FieldConstructionAbilitySettings.Costs;
	NewAbility.CustomType = static_cast<int32>(FieldConstructionAbilitySettings.FieldConstructionType);
	return NewAbility;
}

void UFieldConstructionAbilityComponent::AddAbilityToSquad(ASquadController* Squad)
{
	TWeakObjectPtr<UFieldConstructionAbilityComponent> WeakThis(this);
	auto ApplyLambda = [WeakThis]() -> void
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		UFieldConstructionAbilityComponent* StrongThis = WeakThis.Get();
		StrongThis->AddAbilityToCommands();
	};
	Squad->SquadDataCallbacks.CallbackOnSquadDataLoaded(ApplyLambda, WeakThis);
}

bool UFieldConstructionAbilityComponent::GetIsValidCommandsInterface() const
{
	if (not GetIsValidSquadController())
	{
		return false;
	}

	return true;
}

bool UFieldConstructionAbilityComponent::GetIsValidSquadController() const
{
	if (IsValid(M_OwningSquadController))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_OwningSquadController",
		"UFieldConstructionAbilityComponent::GetIsValidSquadController");
	return false;
}

bool UFieldConstructionAbilityComponent::GetIsValidPreviewActor() const
{
	if (M_ActiveConstructionState.M_PreviewActor.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_ActiveConstructionState.M_PreviewActor",
		"UFieldConstructionAbilityComponent::GetIsValidPreviewActor");
	return false;
}

bool UFieldConstructionAbilityComponent::GetIsValidSpawnedConstruction() const
{
	if (M_ActiveConstructionState.M_SpawnedConstruction.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_ActiveConstructionState.M_SpawnedConstruction",
		"UFieldConstructionAbilityComponent::GetIsValidSpawnedConstruction");
	return false;
}

bool UFieldConstructionAbilityComponent::GetIsValidTimedProgressBarManager() const
{
	if (M_TimedProgressBarManager.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_TimedProgressBarManager",
		"UFieldConstructionAbilityComponent::GetIsValidTimedProgressBarManager");
	return false;
}

void UFieldConstructionAbilityComponent::ExecuteFieldConstruction(const FVector& ConstructionLocation,
                                                                  const FRotator& ConstructionRotation,
                                                                  AStaticPreviewMesh* StaticPreviewActor)
{
	if (not GetIsValidSquadController())
	{
		RTSFunctionLibrary::ReportError("Cannot execute field construction without a valid squad controller.");
		return;
	}

	ResetConstructionState();

	M_ActiveConstructionState.M_TargetLocation = ConstructionLocation;
	M_ActiveConstructionState.M_TargetRotation = ConstructionRotation;
	M_ActiveConstructionState.M_PreviewActor = StaticPreviewActor;
	M_ActiveConstructionState.M_ConstructionType = FieldConstructionAbilitySettings.FieldConstructionType;
	M_ActiveConstructionState.M_CurrentPhase = EFieldConstructionAbilityPhase::MovingToLocation;

	StartMovementToConstruction();
}

void UFieldConstructionAbilityComponent::TerminateFieldConstructionCommand(AActor* StaticPreviewActor)
{
	StopConstructionRangeCheckTimer();
	StopConstructionDurationTimer();

	if (M_ActiveConstructionState.M_CurrentPhase == EFieldConstructionAbilityPhase::MovingToLocation)
	{
		DestroyPreviewActor(StaticPreviewActor);
		// The preview is optional here (AI orders have none, and the caller may have destroyed it already): no error.
		AStaticPreviewMesh* PreviewActor = M_ActiveConstructionState.M_PreviewActor.Get();
		DestroyPreviewActor(PreviewActor);
		if (GetIsValidSquadController())
		{
			M_OwningSquadController->TerminateMoveCommand();
		}
		ResetConstructionState();
		return;
	}

	if (M_ActiveConstructionState.M_CurrentPhase == EFieldConstructionAbilityPhase::Constructing)
	{
		if (GetIsValidSpawnedConstruction())
		{
			M_ActiveConstructionState.M_SpawnedConstruction->StopConstructionMaterialTimer();
		}
		DestroyPreviewActor(StaticPreviewActor);
		DisableSquadWeapons(false);
		RemoveEquipmentFromSquad();
		StopConstructionAnimation();
		StopConstructionProgressBar();
		ResetConstructionState();
		DestroyConstructionAtTerminateWhileConstructing();
		return;
	}

	DestroyPreviewActor(StaticPreviewActor);
	M_FieldConstructionInProgress = nullptr;
	ResetConstructionState();
}

void UFieldConstructionAbilityComponent::StartMovementToConstruction()
{
	if (not GetIsValidSquadController())
	{
		ReportError_InvalidConstructionState("StartMovementToConstruction");
		return;
	}

	M_OwningSquadController->StartFieldConstructionMove(M_ActiveConstructionState.M_TargetLocation);

	if (UWorld* World = GetWorld())
	{
		constexpr float RangeCheckIntervalSeconds = 0.15f;
		World->GetTimerManager().SetTimer(
			M_FieldConstructionRangeCheckHandle,
			this,
			&UFieldConstructionAbilityComponent::OnUnitCloseEnoughForConstruction,
			RangeCheckIntervalSeconds,
			true);
	}
}

void UFieldConstructionAbilityComponent::OnUnitCloseEnoughForConstruction()
{
	if (GetAnySquadUnitWithinConstructionRange())
	{
		StopConstructionRangeCheckTimer();
		StartConstructionPhase();
	}
}

bool UFieldConstructionAbilityComponent::GetAnySquadUnitWithinConstructionRange() const
{
	if (not GetIsValidSquadController())
	{
		return false;
	}

	using DeveloperSettings::GamePlay::Navigation::SquadUnitFieldConstructionDistance;
	const TArray<ASquadUnit*> SquadUnits = M_OwningSquadController->GetSquadUnitsChecked();

	for (ASquadUnit* SquadUnit : SquadUnits)
	{
		if (not IsValid(SquadUnit))
		{
			continue;
		}

		const float DistanceToConstruction = FVector::Dist(M_ActiveConstructionState.M_TargetLocation,
		                                                   SquadUnit->GetActorLocation());
		if (DistanceToConstruction <= SquadUnitFieldConstructionDistance)
		{
			return true;
		}
	}

	return false;
}

void UFieldConstructionAbilityComponent::StartConstructionPhase()
{
	M_ActiveConstructionState.M_CurrentPhase = EFieldConstructionAbilityPhase::Constructing;
	M_ActiveConstructionState.M_ConstructionDuration = CalculateConstructionDurationSeconds();

	if (GetIsValidSquadController())
	{
		M_OwningSquadController->TerminateMoveCommand();
	}

	AFieldConstruction* SpawnedConstruction = SpawnFieldConstructionActor();
	if (not IsValid(SpawnedConstruction))
	{
		DisableSquadWeapons(false);
		RemoveEquipmentFromSquad();
		StopConstructionAnimation();
		// The preview is optional here (AI orders have none, and the caller may have destroyed it already): no error.
		AStaticPreviewMesh* PreviewActor = M_ActiveConstructionState.M_PreviewActor.Get();
		DestroyPreviewActor(PreviewActor);
		if (GetIsValidSquadController())
		{
			M_OwningSquadController->DoneExecutingCommand(EAbilityID::IdFieldConstruction);
		}
		ResetConstructionState();
		return;
	}
	TeleportSquadUnitsAroundConstructionSite();
	M_FieldConstructionInProgress = SpawnedConstruction;
	// The preview is optional here (AI orders have none, and the caller may have destroyed it already): no error.
	AStaticPreviewMesh* PreviewActor = M_ActiveConstructionState.M_PreviewActor.Get();
	UStaticMeshComponent* PreviewMeshComponent = GetPreviewMeshComponent(PreviewActor);
	SetupSpawnedConstruction(SpawnedConstruction, PreviewMeshComponent);
	DestroyPreviewActor(PreviewActor);

	DisableSquadWeapons(true);
	AddEquipmentToSquad();
	PlayConstructionAnimation();

	StartConstructionProgressBar(SpawnedConstruction);
	StartConstructionTimer();
}

AFieldConstruction* UFieldConstructionAbilityComponent::SpawnFieldConstructionActor()
{
	if (not GetIsValidSquadController())
	{
		ReportError_InvalidConstructionState("SpawnFieldConstructionActor");
		return nullptr;
	}

	if (not FieldConstructionAbilitySettings.FieldConstructionClass)
	{
		RTSFunctionLibrary::ReportError("Cannot spawn field construction without FieldConstructionClass.");
		return nullptr;
	}

	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World missing while spawning field construction actor.");
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = M_OwningSquadController;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	SpawnParams.bNoFail = true;

	AFieldConstruction* SpawnedConstruction = World->SpawnActor<AFieldConstruction>(
		FieldConstructionAbilitySettings.FieldConstructionClass,
		M_ActiveConstructionState.M_TargetLocation,
		M_ActiveConstructionState.M_TargetRotation,
		SpawnParams);

	if (not IsValid(SpawnedConstruction))
	{
		RTSFunctionLibrary::ReportError("Failed to spawn field construction actor.");
		return nullptr;
	}

	SpawnedConstruction->OnDestroyed.AddUniqueDynamic(
		this, &UFieldConstructionAbilityComponent::OnConstructionActorDestroyed);
	M_ActiveConstructionState.M_SpawnedConstruction = SpawnedConstruction;
	return SpawnedConstruction;
}

UStaticMeshComponent* UFieldConstructionAbilityComponent::GetPreviewMeshComponent(AActor* StaticPreviewActor) const
{
	if (not IsValid(StaticPreviewActor))
	{
		return nullptr;
	}

	AStaticPreviewMesh* PreviewMeshActor = Cast<AStaticPreviewMesh>(StaticPreviewActor);
	if (not IsValid(PreviewMeshActor))
	{
		return nullptr;
	}

	return PreviewMeshActor->FindComponentByClass<UStaticMeshComponent>();
}

void UFieldConstructionAbilityComponent::SetupSpawnedConstruction(AFieldConstruction* SpawnedConstruction,
                                                                  UStaticMeshComponent* PreviewMeshComponent)
{
	if (not IsValid(SpawnedConstruction))
	{
		return;
	}
	SpawnedConstruction->InitialiseFromPreview(PreviewMeshComponent, M_ActiveConstructionState.M_ConstructionDuration);
}

void UFieldConstructionAbilityComponent::StartConstructionTimer()
{
	if (M_ActiveConstructionState.M_ConstructionDuration <= 0.f)
	{
		FinishConstruction();
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			M_FieldConstructionDurationHandle,
			this,
			&UFieldConstructionAbilityComponent::FinishConstruction,
			M_ActiveConstructionState.M_ConstructionDuration,
			false);
	}
}

struct FFieldConstructionBarPlayer
{
	static float Scale(const FFieldConstructionAbilitySettings& Settings)
	{
		constexpr float MinimumScale = 0.05f;
		return FMath::Max(MinimumScale, Settings.ConstructionBarSizeMlt);
	}

	static float CopyScale(AActor& Site)
	{
		// Runtime sites may have no builder link. Match the closest squad offering this exact site class.
		float Result = FFieldConstructionAbilitySettings().ConstructionBarSizeMlt;
		const auto* const Builder = Cast<ASquadController>(Site.GetOwner());
		if (IsValid(Builder) && TryScale(*Builder, Site, Result))
		{
			return Result;
		}
		double BestDistance = TNumericLimits<double>::Max();
		for (TActorIterator<ASquadController> Squad(Site.GetWorld()); Squad; ++Squad)
		{
			const ASquadController* const Candidate = *Squad;
			const double Distance = FVector::DistSquared(Candidate->GetActorLocation(), Site.GetActorLocation());
			if (Distance < BestDistance && TryScale(*Candidate, Site, Result))
			{
				BestDistance = Distance;
			}
		}
		return Result;
	}

	static bool TryScale(const ASquadController& Squad, const AActor& Site, float& OutScale)
	{
		const TInlineComponentArray<UFieldConstructionAbilityComponent*> Abilities(&Squad);
		for (const auto* const Ability : Abilities)
		{
			if (IsValid(Ability) && Ability->FieldConstructionAbilitySettings.FieldConstructionClass.Get() == Site.GetClass())
			{
				OutScale = Scale(Ability->FieldConstructionAbilitySettings);
				return true;
			}
		}
		return false;
	}

	static int32 Draw(URTSTimedProgressBarManager& Manager, USceneComponent* Anchor,
	                  const float Ratio, const float SecondsLeft, const float BarScale)
	{
		return Manager.ActivateTimedProgressBarAnchored(Anchor, FVector::ZeroVector, Ratio, SecondsLeft,
			true, ERTSProgressBarType::Default, false, TEXT(""), BarScale);
	}

	static int32 Show(AActor& Site, const float Ratio, const float SecondsLeft)
	{
		auto* const Pool = Site.GetWorld()->GetSubsystem<URTSTimedProgressBarWorldSubsystem>();
		auto* const Manager = IsValid(Pool) ? Pool->GetTimedProgressBarManager() : nullptr;
		if (not IsValid(Manager) || not IsValid(Site.GetRootComponent()))
		{
			return INDEX_NONE;
		}
		const int32 Activation = Draw(*Manager, Site.GetRootComponent(), Ratio, SecondsLeft, CopyScale(Site));
		return Activation > 0 ? Activation : INDEX_NONE;
	}
};

namespace FieldConstructionBar
{
	const bool Registered = []
	{
		URTSNetUnitBars::Register(ERTSNetUnitBar::FieldConstruction, FFieldConstructionBarPlayer::Show);
		return true;
	}();
}

void UFieldConstructionAbilityComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	URTSNetUnitBars::Stopped(M_ActiveConstructionState.M_SpawnedConstruction.Get(), ERTSNetUnitBar::FieldConstruction);
	Super::EndPlay(EndPlayReason);
}

void UFieldConstructionAbilityComponent::StartConstructionProgressBar(AFieldConstruction* SpawnedConstruction)
{
	if (M_ActiveConstructionState.M_ProgressBarActivationID != 0)
	{
		StopConstructionProgressBar();
	}

	if (not GetIsValidTimedProgressBarManager())
	{
		return;
	}

	if (not IsValid(SpawnedConstruction))
	{
		return;
	}

	USceneComponent* AnchorComponent = SpawnedConstruction->GetRootComponent();
	if (not IsValid(AnchorComponent))
	{
		return;
	}

	URTSTimedProgressBarManager* ProgressBarManager = M_TimedProgressBarManager.Get();
	if (not IsValid(ProgressBarManager))
	{
		return;
	}

	const float Duration = M_ActiveConstructionState.M_ConstructionDuration;
	URTSNetUnitBars::Started(SpawnedConstruction, ERTSNetUnitBar::FieldConstruction, Duration);
	M_ActiveConstructionState.M_ProgressBarActivationID = FFieldConstructionBarPlayer::Draw(
		*ProgressBarManager, AnchorComponent, 0.f, Duration, FFieldConstructionBarPlayer::Scale(FieldConstructionAbilitySettings));
}

void UFieldConstructionAbilityComponent::StopConstructionProgressBar()
{
	URTSNetUnitBars::Stopped(M_ActiveConstructionState.M_SpawnedConstruction.Get(), ERTSNetUnitBar::FieldConstruction);
	if (M_ActiveConstructionState.M_ProgressBarActivationID == 0)
	{
		return;
	}

	if (not GetIsValidTimedProgressBarManager())
	{
		M_ActiveConstructionState.M_ProgressBarActivationID = 0;
		return;
	}

	URTSTimedProgressBarManager* ProgressBarManager = M_TimedProgressBarManager.Get();
	if (not IsValid(ProgressBarManager))
	{
		M_ActiveConstructionState.M_ProgressBarActivationID = 0;
		return;
	}

	ProgressBarManager->ForceProgressBarDormant(M_ActiveConstructionState.M_ProgressBarActivationID);
	M_ActiveConstructionState.M_ProgressBarActivationID = 0;
}

void UFieldConstructionAbilityComponent::ApplyConstructionSpeedMultiplier(const float SpeedMultiplier)
{
	if (SpeedMultiplier <= 0.f)
	{
		RTSFunctionLibrary::ReportError("ApplyConstructionSpeedMultiplier needs a positive multiplier.");
		return;
	}
	M_ConstructionSpeedMultiplier *= SpeedMultiplier;
}

float UFieldConstructionAbilityComponent::GetFullSquadConstructionDurationSeconds() const
{
	return FieldConstructionAbilitySettings.ConstructionTime / M_ConstructionSpeedMultiplier;
}

float UFieldConstructionAbilityComponent::CalculateConstructionDurationSeconds() const
{
	const float BaseTime = GetFullSquadConstructionDurationSeconds();
	const int32 AliveUnits = GetAliveSquadUnitCount();
	if (AliveUnits <= 0)
	{
		RTSFunctionLibrary::ReportError("No squad units alive to construct field construction.");
		return BaseTime;
	}

	const int32 MaxUnits = GetMaxSquadUnitCount();
	if (MaxUnits <= 0)
	{
		RTSFunctionLibrary::ReportError("Invalid max squad unit count while calculating construction duration.");
		return BaseTime;
	}

	const float ConstructionScale = static_cast<float>(MaxUnits) / static_cast<float>(AliveUnits);
	return BaseTime * ConstructionScale;
}

int32 UFieldConstructionAbilityComponent::GetAliveSquadUnitCount() const
{
	if (not GetIsValidSquadController())
	{
		return 0;
	}
	return M_OwningSquadController->GetSquadUnitsChecked().Num();
}

int32 UFieldConstructionAbilityComponent::GetMaxSquadUnitCount() const
{
	if (not GetIsValidSquadController())
	{
		return 0;
	}
	TObjectPtr<USquadReinforcementComponent> ReinforcementComponent = M_OwningSquadController->
		GetSquadReinforcementComponent();
	if (not IsValid(ReinforcementComponent))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"SquadReinforcement",
			"UFieldConstructionAbilityComponent::GetMaxSquadUnitCount",
			M_OwningSquadController);
		return M_OwningSquadController->GetSquadUnitsChecked().Num();
	}
	return ReinforcementComponent->GetMaxSquadUnits();
}

void UFieldConstructionAbilityComponent::FinishConstruction()
{
	StopConstructionDurationTimer();
	StopConstructionProgressBar();
	SpawnCompletionEffect();
	DisableSquadWeapons(false);
	RemoveEquipmentFromSquad();
	StopConstructionAnimation();
	M_ActiveConstructionState.M_CurrentPhase = EFieldConstructionAbilityPhase::Completed;

	if (GetIsValidSquadController())
	{
		M_OwningSquadController->DoneExecutingCommand(EAbilityID::IdFieldConstruction);
	}
	else
	{
		ReportError_InvalidConstructionState("FinishConstruction");
	}
}

void UFieldConstructionAbilityComponent::SpawnCompletionEffect() const
{
	if (not IsValid(FieldConstructionAbilitySettings.OnCompletionEffect))
	{
		return;
	}

	if (not GetIsValidSpawnedConstruction())
	{
		return;
	}

	const FVector CompletionLocation = M_ActiveConstructionState.M_SpawnedConstruction->GetActorLocation();
	if (const AActor* const Squad = GetOwner())
	{
		FRTSNetCue Cue;
		Cue.Kind = ERTSNetCue::EffectAt;
		Cue.Amount = RTSNetLoadedAsset::Key(FieldConstructionAbilitySettings.OnCompletionEffect);
		Cue.Param = FRotator::CompressAxisToByte(M_ActiveConstructionState.M_TargetRotation.Yaw);
		Cue.Point = CompletionLocation;
		FRTSNetCues::Note(*Squad, Cue, ERTSNetCueAudience::Seers);
	}
	UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		this,
		FieldConstructionAbilitySettings.OnCompletionEffect,
		CompletionLocation,
		M_ActiveConstructionState.M_TargetRotation);
}

void UFieldConstructionAbilityComponent::AddEquipmentToSquad()
{
	if (M_FieldConstructionEquipment.Num() > 0)
	{
		return;
	}

	if (not IsValid(FieldConstructionEquipmentSettings.FieldConstructEquipment))
	{
		return;
	}

	if (not GetIsValidSquadController())
	{
		ReportError_InvalidConstructionState("AddEquipmentToSquad");
		return;
	}

	const TArray<ASquadUnit*> SquadUnits = M_OwningSquadController->GetSquadUnitsChecked();
	for (ASquadUnit* SquadUnit : SquadUnits)
	{
		if (IsValid(SquadUnit) && IsValid(SquadUnit->GetMesh()))
		{
			GiveTool(*SquadUnit);
		}
	}
}

void UFieldConstructionAbilityComponent::GiveTool(ASquadUnit& SquadUnit)
{
	if (not SquadUnit.GetMesh()->DoesSocketExist(FieldConstructionEquipmentSettings.FieldConstructSocketName))
	{
		// Each skeleton the squad AnimBP runs on needs the socket, or the equipment would sit at the unit's feet.
		RTSFunctionLibrary::ReportError("Field construction equipment socket " +
			FieldConstructionEquipmentSettings.FieldConstructSocketName.ToString() +
			" is missing on the mesh of " + SquadUnit.GetName());
	}

	UStaticMeshComponent* EquipmentMesh = NewObject<UStaticMeshComponent>(&SquadUnit);
	if (not IsValid(EquipmentMesh))
	{
		RTSFunctionLibrary::ReportError("Failed to create field construction equipment mesh.");
		return;
	}

	EquipmentMesh->SetStaticMesh(FieldConstructionEquipmentSettings.FieldConstructEquipment);
	EquipmentMesh->AttachToComponent(
		SquadUnit.GetMesh(),
		FAttachmentTransformRules::SnapToTargetIncludingScale,
		FieldConstructionEquipmentSettings.FieldConstructSocketName);
	EquipmentMesh->RegisterComponent();
	EquipmentMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EquipmentMesh->SetCanEverAffectNavigation(false);

	UNiagaraComponent* EquipmentEffect = nullptr;
	if (IsValid(FieldConstructionEquipmentSettings.FieldConstructEffect))
	{
		EquipmentEffect = UNiagaraFunctionLibrary::SpawnSystemAttached(
			FieldConstructionEquipmentSettings.FieldConstructEffect,
			EquipmentMesh,
			FieldConstructionEquipmentSettings.FieldConstructEffectSocketName,
			FVector::ZeroVector,
			FRotator::ZeroRotator,
			EAttachLocation::KeepRelativeOffset,
			true);
		if (IsValid(EquipmentEffect))
		{
			EquipmentEffect->SetAutoDestroy(true);
		}
	}

	FFieldConstructionUnitEquipmentState EquipmentState;
	EquipmentState.M_SquadUnit = &SquadUnit;
	EquipmentState.M_EquipmentMesh = EquipmentMesh;
	EquipmentState.M_EquipmentEffect = EquipmentEffect;
	M_FieldConstructionEquipment.Add(EquipmentState);
}

void UFieldConstructionAbilityComponent::RemoveEquipmentFromSquad()
{
	for (FFieldConstructionUnitEquipmentState& EquipmentState : M_FieldConstructionEquipment)
	{
		RemoveTool(EquipmentState);
	}

	M_FieldConstructionEquipment.Reset();
}

void UFieldConstructionAbilityComponent::RemoveTool(FFieldConstructionUnitEquipmentState& EquipmentState)
{
	if (IsValid(EquipmentState.M_EquipmentEffect))
	{
		EquipmentState.M_EquipmentEffect->DestroyComponent();
		EquipmentState.M_EquipmentEffect = nullptr;
	}
	if (IsValid(EquipmentState.M_EquipmentMesh))
	{
		EquipmentState.M_EquipmentMesh->DestroyComponent();
		EquipmentState.M_EquipmentMesh = nullptr;
	}
}

UFieldConstructionAbilityComponent* UFieldConstructionAbilityComponent::Net_GetByIndex(
	const ASquadUnit& Soldier, const int32 Index)
{
	const ASquadController* const Squad = Soldier.GetSquadControllerChecked();
	if (not IsValid(Squad))
	{
		return nullptr;
	}
	TInlineComponentArray<UFieldConstructionAbilityComponent*> Abilities(Squad);
	// The order components are added in is not the same promise as their names.
	Abilities.Sort([](const UFieldConstructionAbilityComponent& Left, const UFieldConstructionAbilityComponent& Right)
	{
		return Left.GetFName().LexicalLess(Right.GetFName());
	});
	return Abilities.IsValidIndex(Index) ? Abilities[Index] : nullptr;
}

int32 UFieldConstructionAbilityComponent::Net_FindTool(const ASquadUnit& Soldier)
{
	int32 Index = 0;
	while (const UFieldConstructionAbilityComponent* const Ability = Net_GetByIndex(Soldier, Index))
	{
		if (Ability->M_FieldConstructionEquipment.ContainsByPredicate(
			[&Soldier](const FFieldConstructionUnitEquipmentState& Each) { return Each.M_SquadUnit.Get() == &Soldier; }))
		{
			return Index;
		}
		++Index;
	}
	return INDEX_NONE;
}

void UFieldConstructionAbilityComponent::NetCopy_StartWork(ASquadUnit& Soldier)
{
	const bool bHasTool = M_FieldConstructionEquipment.ContainsByPredicate(
		[&Soldier](const FFieldConstructionUnitEquipmentState& Each) { return Each.M_SquadUnit.Get() == &Soldier; });
	if (not bHasTool && IsValid(FieldConstructionEquipmentSettings.FieldConstructEquipment) && IsValid(Soldier.GetMesh()))
	{
		GiveTool(Soldier);
	}
	if (USquadUnitAnimInstance* const AnimInstance = Soldier.GetAnimBP_SquadUnit())
	{
		PlayWork(*AnimInstance);
	}
}

void UFieldConstructionAbilityComponent::NetCopy_TakeTool(ASquadUnit& Soldier)
{
	for (int32 Index = M_FieldConstructionEquipment.Num() - 1; Index >= 0; --Index)
	{
		FFieldConstructionUnitEquipmentState& State = M_FieldConstructionEquipment[Index];
		if (not State.M_SquadUnit.IsValid() || State.M_SquadUnit.Get() == &Soldier)
		{
			RemoveTool(State);
			M_FieldConstructionEquipment.RemoveAt(Index);
		}
	}
}

void UFieldConstructionAbilityComponent::PlayWork(USquadUnitAnimInstance& AnimInstance) const
{
	if (FieldConstructionEquipmentSettings.WorkAnimation == EFieldConstructionWorkAnimation::Shovelling)
	{
		AnimInstance.PlayShovellingMontage();
		return;
	}
	AnimInstance.PlayWeldingMontage();
}

void UFieldConstructionAbilityComponent::DisableSquadWeapons(const bool bDisable) const
{
	if (not GetIsValidSquadController())
	{
		ReportError_InvalidConstructionState("DisableSquadWeapons");
		return;
	}

	const TArray<ASquadUnit*> SquadUnits = M_OwningSquadController->GetSquadUnitsChecked();
	for (ASquadUnit* SquadUnit : SquadUnits)
	{
		if (not IsValid(SquadUnit))
		{
			continue;
		}

		AInfantryWeaponMaster* InfantryWeapon = SquadUnit->GetInfantryWeapon();
		if (not IsValid(InfantryWeapon))
		{
			continue;
		}

		if (bDisable)
		{
			InfantryWeapon->DisableWeaponSearch(true, true);
		}
		else
		{
			InfantryWeapon->SetAutoEngageTargets(true);
		}
	}
}

void UFieldConstructionAbilityComponent::PlayConstructionAnimation() const
{
	if (not GetIsValidSquadController())
	{
		ReportError_InvalidConstructionState("PlayConstructionAnimation");
		return;
	}

	for (ASquadUnit* SquadUnit : M_OwningSquadController->GetSquadUnitsChecked())
	{
		if (not IsValid(SquadUnit))
		{
			continue;
		}

		FRotator LookAtRotation = UKismetMathLibrary::FindLookAtRotation(
			SquadUnit->GetActorLocation(),
			M_ActiveConstructionState.M_TargetLocation);
		LookAtRotation.Pitch = 0.0f;
		LookAtRotation.Roll = 0.0f;
		SquadUnit->SetActorRotation(LookAtRotation);

		USquadUnitAnimInstance* AnimInstance = SquadUnit->GetAnimBP_SquadUnit();
		if (not AnimInstance)
		{
			continue;
		}
		PlayWork(*AnimInstance);
	}
}

void UFieldConstructionAbilityComponent::StopConstructionAnimation() const
{
	if (not GetIsValidSquadController())
	{
		return;
	}

	for (ASquadUnit* SquadUnit : M_OwningSquadController->GetSquadUnitsChecked())
	{
		if (not IsValid(SquadUnit))
		{
			continue;
		}

		USquadUnitAnimInstance* AnimInstance = SquadUnit->GetAnimBP_SquadUnit();
		if (AnimInstance)
		{
			AnimInstance->StopAllMontages();
		}
	}
}

void UFieldConstructionAbilityComponent::DestroyPreviewActor(AActor* StaticPreviewActor) const
{
	if (IsValid(StaticPreviewActor))
	{
		StaticPreviewActor->Destroy();
	}
}

void UFieldConstructionAbilityComponent::OnConstructionActorDestroyed(AActor* DestroyedActor)
{
	if (M_ActiveConstructionState.M_CurrentPhase != EFieldConstructionAbilityPhase::Constructing)
	{
		return;
	}

	StopConstructionDurationTimer();
	DisableSquadWeapons(false);
	RemoveEquipmentFromSquad();
	StopConstructionAnimation();
	StopConstructionProgressBar();
	M_ActiveConstructionState.M_CurrentPhase = EFieldConstructionAbilityPhase::Completed;

	if (GetIsValidSquadController())
	{
		M_OwningSquadController->DoneExecutingCommand(EAbilityID::IdFieldConstruction);
	}
	ResetConstructionState();
}

void UFieldConstructionAbilityComponent::ResetConstructionState()
{
	StopConstructionProgressBar();
	StopConstructionRangeCheckTimer();
	StopConstructionDurationTimer();
	M_FieldConstructionEquipment.Reset();
	M_ActiveConstructionState.Reset();
}

void UFieldConstructionAbilityComponent::DestroyConstructionAtTerminateWhileConstructing()
{
	if (IsValid(M_FieldConstructionInProgress))
	{
		M_FieldConstructionInProgress->TriggerDestroyActor(ERTSDeathType::Scavenging);
	}
	M_FieldConstructionInProgress = nullptr;
}

void UFieldConstructionAbilityComponent::StopConstructionRangeCheckTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_FieldConstructionRangeCheckHandle);
	}
}

void UFieldConstructionAbilityComponent::StopConstructionDurationTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_FieldConstructionDurationHandle);
	}
}

void UFieldConstructionAbilityComponent::ReportError_InvalidConstructionState(const FString& ErrorContext) const
{
	const FString ContextMessage = "Field construction component in invalid state at: " + ErrorContext;
	RTSFunctionLibrary::ReportError(ContextMessage);
}

void UFieldConstructionAbilityComponent::TeleportSquadUnitsAroundConstructionSite()
{
	if (not GetIsValidSquadController())
	{
		ReportError_InvalidConstructionState("TeleportSquadUnitsAroundConstructionSite");
		return;
	}

	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World missing while teleporting squad units for field construction.");
		return;
	}

	const TArray<ASquadUnit*> SquadUnits = M_OwningSquadController->GetSquadUnitsChecked();
	if (SquadUnits.Num() <= 0)
	{
		return;
	}

	using DeveloperSettings::GamePlay::Navigation::SquadUnitFieldConstructionDistance;

	const FVector ConstructionCenter = M_ActiveConstructionState.M_TargetLocation;

	// Determine the construction XY footprint radius (half-extent) from the placed preview,
	// falling back to the configured preview mesh.
	float ConstructionFootprintRadiusXY = 0.f;
	if (M_ActiveConstructionState.M_PreviewActor.IsValid())
	{
		if (UStaticMeshComponent* PreviewMeshComponent = GetPreviewMeshComponent(
			M_ActiveConstructionState.M_PreviewActor.Get()))
		{
			const FVector PreviewBoxExtent = PreviewMeshComponent->Bounds.BoxExtent;
			ConstructionFootprintRadiusXY = FMath::Max(PreviewBoxExtent.X, PreviewBoxExtent.Y);
		}
	}
	else if (IsValid(FieldConstructionAbilitySettings.PreviewMesh))
	{
		const FVector PreviewBoxExtent = FieldConstructionAbilitySettings.PreviewMesh->GetBounds().BoxExtent;
		ConstructionFootprintRadiusXY = FMath::Max(PreviewBoxExtent.X, PreviewBoxExtent.Y);
	}

	float MaxUnitCollisionRadius = 0.f;
	TArray<TPair<ASquadUnit*, float>> UnitsWithAngles;
	UnitsWithAngles.Reserve(SquadUnits.Num());
	bool bHasMinimumTeleportZ = false;
	float MinimumTeleportZ = 0.f;

	for (ASquadUnit* SquadUnit : SquadUnits)
	{
		if (not IsValid(SquadUnit))
		{
			continue;
		}

		if (not bHasMinimumTeleportZ)
		{
			MinimumTeleportZ = SquadUnit->GetActorLocation().Z;
			bHasMinimumTeleportZ = true;
		}

		MaxUnitCollisionRadius = FMath::Max(MaxUnitCollisionRadius, SquadUnit->GetSimpleCollisionRadius());

		const FVector ToUnit = SquadUnit->GetActorLocation() - ConstructionCenter;
		const float AngleRadians = FMath::Atan2(ToUnit.Y, ToUnit.X);
		UnitsWithAngles.Add({SquadUnit, AngleRadians});
	}

	if (UnitsWithAngles.Num() <= 0 || not bHasMinimumTeleportZ)
	{
		return;
	}

	UnitsWithAngles.Sort([](const TPair<ASquadUnit*, float>& Left, const TPair<ASquadUnit*, float>& Right)
	{
		return Left.Value < Right.Value;
	});

	const float ConstructionSafetyMargin = 25.f;
	const float MinimumRadiusFromCenter = ConstructionFootprintRadiusXY + MaxUnitCollisionRadius +
		ConstructionSafetyMargin;

	// Keep units within the configured range when possible, but never inside the footprint ring.
	const float MaxRadiusFromCenter = FMath::Max(SquadUnitFieldConstructionDistance, MinimumRadiusFromCenter);

	const float AngleStepRadians = (2.f * PI) / static_cast<float>(UnitsWithAngles.Num());
	const float StartAngleRadians = UnitsWithAngles[0].Value;

	for (int32 UnitIndex = 0; UnitIndex < UnitsWithAngles.Num(); ++UnitIndex)
	{
		ASquadUnit* SquadUnit = UnitsWithAngles[UnitIndex].Key;
		if (not IsValid(SquadUnit))
		{
			continue;
		}

		const float SlotAngleRadians = StartAngleRadians + (AngleStepRadians * static_cast<float>(UnitIndex));

		// Take into account current distance: keep close units close (but outside footprint),
		// pull far units into range.
		const float CurrentDistanceToConstruction = FVector::Dist2D(SquadUnit->GetActorLocation(), ConstructionCenter);
		const float DesiredRadiusFromCenter = FMath::Clamp(CurrentDistanceToConstruction, MinimumRadiusFromCenter,
		                                                   MaxRadiusFromCenter);

		if (not TryTeleportSquadUnitToConstructionRing(
			SquadUnit,
			ConstructionCenter,
			SlotAngleRadians,
			DesiredRadiusFromCenter,
			MinimumTeleportZ))
		{
			RTSFunctionLibrary::PrintString("Failed to safely teleport a squad unit for field construction.");
		}
	}
}

bool UFieldConstructionAbilityComponent::TryTeleportSquadUnitToConstructionRing(ASquadUnit* SquadUnit,
	const FVector& ConstructionCenter,
	float TargetAngleRadians,
	float DesiredRadiusFromCenter,
	float MinimumTeleportZ) const
{
	if (not IsValid(SquadUnit))
	{
		return false;
	}

	const float UnitCollisionRadius = FMath::Max(10.f, SquadUnit->GetSimpleCollisionRadius());
	const float AngleJitterStepRadians = FMath::DegreesToRadians(20.f);
	const float RadiusStep = UnitCollisionRadius * 2.f;
	const int32 MaxAttempts = 10;
	constexpr float ProjectionScale = 1.f;
	constexpr float TeleportHeightOffset = 30.f;

	for (int32 AttemptIndex = 0; AttemptIndex < MaxAttempts; ++AttemptIndex)
	{
		const float SignedJitter = (AttemptIndex % 2 == 0) ? 1.f : -1.f;
		const float JitterMagnitude = static_cast<float>(AttemptIndex / 2);

		const float AttemptAngleRadians = TargetAngleRadians + (SignedJitter * JitterMagnitude *
			AngleJitterStepRadians);
		const float AttemptRadius = DesiredRadiusFromCenter + (JitterMagnitude * RadiusStep);

		const FVector Direction2D(FMath::Cos(AttemptAngleRadians), FMath::Sin(AttemptAngleRadians), 0.f);

		FVector CandidateLocation = ConstructionCenter + (Direction2D * AttemptRadius);
		CandidateLocation.Z = MinimumTeleportZ;
		bool bWasProjected = false;
		CandidateLocation = RTSFunctionLibrary::GetLocationProjected(
			this,
			CandidateLocation,
			true,
			bWasProjected,
			ProjectionScale);
		static_cast<void>(bWasProjected);
		CandidateLocation.Z = FMath::Max(CandidateLocation.Z, MinimumTeleportZ) + TeleportHeightOffset;

		FRotator CandidateRotation = UKismetMathLibrary::FindLookAtRotation(CandidateLocation, ConstructionCenter);
		CandidateRotation.Pitch = 0.f;
		CandidateRotation.Roll = 0.f;

		constexpr bool bIsATest = false;
		constexpr bool bNoCheck = false;
		if (SquadUnit->TeleportTo(CandidateLocation, CandidateRotation, bIsATest, bNoCheck))
		{
			return true;
		}
	}

	return false;
}
