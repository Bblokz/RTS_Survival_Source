// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerNotices.h"
#include "Engine/World.h"
#include "RTS_Survival/Environment/Net/RTSNetUnitBars.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"

#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"

#include "RTS_Survival/Units/Squads/Reinforcement/ReinforcementPoint.h"
#include "DrawDebugHelpers.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/Pooled_TimedProgressBars/Pooling/WorldSubSystem/RTSTimedProgressBarWorldSubsystem.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/UnitData/SquadData.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"

namespace SquadReinforcementComponentFilePrivate
{
	constexpr float ReinforcementProgressOffsetZ = 500.0f;
	constexpr float ReinforcementProgressScale = 1.0f;
	constexpr int32 ReinforcementCostRoundingIncrement = 5;

	int32 Draw(URTSTimedProgressBarWorldSubsystem& Pool, AActor& Anchor, const float Ratio, const float SecondsLeft)
	{
		const int32 Activation = Pool.ActivateTimedProgressBarAnchored(
			Anchor.GetRootComponent(), FVector::UpVector * ReinforcementProgressOffsetZ, Ratio, SecondsLeft,
			true, ERTSProgressBarType::Default, false, TEXT(""), ReinforcementProgressScale);
		return Activation > 0 ? Activation : INDEX_NONE;
	}

	int32 Show(AActor& Copy, const float Ratio, const float SecondsLeft)
	{
		// The guest's controller does not follow the moving squad.
		AActor* const Anchor = FRTSNetFeedback::GuestAttachment(&Copy);
		auto* const Pool = Copy.GetWorld()->GetSubsystem<URTSTimedProgressBarWorldSubsystem>();
		return IsValid(Anchor) && IsValid(Pool) ? Draw(*Pool, *Anchor, Ratio, SecondsLeft) : INDEX_NONE;
	}

	const bool Registered = []
	{
		URTSNetUnitBars::Register(ERTSNetUnitBar::Reinforcement, Show);
		return true;
	}();

	/** @return The player that pays for and hears about this squad's reinforcement. Unknown owner: player 1. */
	int32 GetReinforcingPlayer(const ASquadController* SquadController)
	{
		const int32 OwningPlayer = FRTSPlayers::GetOwningPlayerOfActor(SquadController);
		return FRTSPlayers::CommandOwner(OwningPlayer);
	}
}

USquadReinforcementComponent::USquadReinforcementComponent(): bM_IsActivated(false), M_MaxSquadUnits(0),
                                                              bM_HasMissingSquadMembers(false),
                                                              bM_ReinforcementAbilityAdded(false)
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

UReinforcementPoint* USquadReinforcementComponent::GetActiveReinforcementPoint() const
{
	if (GetIsValidReinforcementPoint(false))
	{
		return M_ReinforcementPoint.Get();
	}
	return nullptr;
}

void USquadReinforcementComponent::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_InitSquadDataSnapshot();
}

void USquadReinforcementComponent::ActivateReinforcements(const bool bActivate, UReinforcementPoint* InstigatingPoint)
{
	if (bActivate)
	{
		bM_IsActivated = true;
		M_ReinforcementPoint = InstigatingPoint;
		UpdateMissingSquadMemberState();
		RefreshReinforcementAbility();
		return;
	}

	if (not GetCanDeactivateReinforcement(InstigatingPoint))
	{
		return;
	}

	bM_IsActivated = false;
	M_ReinforcementPoint.Reset();
	RemoveReinforcementAbility();
}

void USquadReinforcementComponent::NotifySquadMembershipChanged()
{
	UpdateMissingSquadMemberState();
	RefreshReinforcementAbility();
}

FUnitCost USquadReinforcementComponent::GetCurrentReinforcementCostForDisplay() const
{
	FUnitCost ReinforcementCost;
	TryResolveCurrentReinforcementCost(ReinforcementCost.ResourceCosts);
	return ReinforcementCost;
}

#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent_Reinforce.inl"
void USquadReinforcementComponent::AddExpectedSquadUnitClass(const TSubclassOf<ASquadUnit> UnitClass)
{
	if (not UnitClass)
	{
		return;
	}
	M_InitialSquadUnitClasses.Add(UnitClass);
	M_MaxSquadUnits = M_InitialSquadUnitClasses.Num();
	UpdateMissingSquadMemberState();
}

void USquadReinforcementComponent::GetUnpaidMissingUnitClasses(TArray<TSubclassOf<ASquadUnit>>& OutClasses) const
{
	OutClasses.Reset();
	GetMissingUnitClasses(OutClasses);
	if (not M_ReinforcementRequestState.bM_IsInProgress)
	{
		return;
	}
	for (const TSubclassOf<ASquadUnit>& Pending : M_ReinforcementRequestState.M_PendingClasses)
	{
		OutClasses.RemoveSingle(Pending);
	}
}

void USquadReinforcementComponent::BeginPlay_InitSquadDataSnapshot()
{
	M_SquadController = Cast<ASquadController>(GetOwner());
	if (not GetIsValidSquadController())
	{
		return;
	}

	for (const TSoftClassPtr<ASquadUnit>& SoftClass : M_SquadController->SquadUnitClasses)
	{
		if (SoftClass.IsNull())
		{
			continue;
		}
		M_InitialSquadUnitClasses.Add(SoftClass.LoadSynchronous());
	}
	M_MaxSquadUnits = M_InitialSquadUnitClasses.Num();
	UpdateMissingSquadMemberState();
}

bool USquadReinforcementComponent::GetIsValidSquadController() const
{
	if (M_SquadController.IsValid())
	{
		return true;
	}
	const FString OwnerName = IsValid(GetOwner()) ? GetOwner()->GetName() : FString("InvalidOwner");
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_SquadController",
	                                                      "GetIsValidSquadController" + OwnerName);
	return false;
}

bool USquadReinforcementComponent::GetIsValidRTSComponent() const
{
	if (not GetIsValidSquadController())
	{
		return false;
	}
	if (IsValid(M_SquadController->RTSComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportNullErrorComponent(this, "RTSComponent",
	                                             "USquadReinforcementComponent::GetIsValidRTSComponent");
	return false;
}

bool USquadReinforcementComponent::GetIsValidReinforcementPoint(const bool bReportIfMissing) const
{
	if (M_ReinforcementPoint.IsValid())
	{
		return true;
	}

	if (bReportIfMissing)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_ReinforcementPoint",
		                                                      "USquadReinforcementComponent::"
		                                                      "GetIsValidReinforcementPoint", GetOwner());
	}

	return false;
}

bool USquadReinforcementComponent::GetCanDeactivateReinforcement(UReinforcementPoint* InstigatingPoint) const
{
	if (not bM_IsActivated)
	{
		return false;
	}

	if (not IsValid(InstigatingPoint))
	{
		return false;
	}

	if (not GetIsValidReinforcementPoint())
	{
		return false;
	}

	return M_ReinforcementPoint.Get() == InstigatingPoint;
}

bool USquadReinforcementComponent::EnsureAbilityArraySized()
{
	if (not GetIsValidSquadController())
	{
		return false;
	}

	UCommandData* Commands = M_SquadController->GetIsValidCommandData();
	return IsValid(Commands) && Commands->EnsureAbilitySlot(ReinforcementAbilityIndex);
}

void USquadReinforcementComponent::AddReinforcementAbility()
{
	if (bM_ReinforcementAbilityAdded)
	{
		return;
	}
	if (not EnsureAbilityArraySized())
	{
		return;
	}

	const TArray<EAbilityID> CurrentAbilities = M_SquadController->GetUnitAbilities();
	if (CurrentAbilities.IsValidIndex(ReinforcementAbilityIndex) &&
		CurrentAbilities[ReinforcementAbilityIndex] == EAbilityID::IdReinforceSquad)
	{
		bM_ReinforcementAbilityAdded = true;
		return;
	}
	if (CurrentAbilities.IsValidIndex(ReinforcementAbilityIndex) &&
		CurrentAbilities[ReinforcementAbilityIndex] != EAbilityID::IdNoAbility)
	{
		RTSFunctionLibrary::ReportError("Reinforcement ability slot already occupied."
			"\nUSquadReinforcementComponent::AddReinforcementAbility");
		return;
	}
	if (not M_SquadController->AddAbility(EAbilityID::IdReinforceSquad, ReinforcementAbilityIndex))
	{
		return;
	}
	bM_ReinforcementAbilityAdded = true;
}

void USquadReinforcementComponent::RemoveReinforcementAbility()
{
	if (not GetIsValidSquadController())
	{
		return;
	}
	const TArray<EAbilityID> CurrentAbilities = M_SquadController->GetUnitAbilities();
	if (not CurrentAbilities.IsValidIndex(ReinforcementAbilityIndex) ||
		CurrentAbilities[ReinforcementAbilityIndex] != EAbilityID::IdReinforceSquad)
	{
		bM_ReinforcementAbilityAdded = false;
		return;
	}
	if (not M_SquadController->RemoveAbility(EAbilityID::IdReinforceSquad))
	{
		return;
	}
	bM_ReinforcementAbilityAdded = false;
}

void USquadReinforcementComponent::RefreshReinforcementAbility()
{
	if (not bM_IsActivated)
	{
		RemoveReinforcementAbility();
		return;
	}

	if (not bM_HasMissingSquadMembers)
	{
		RemoveReinforcementAbility();
		return;
	}

	AddReinforcementAbility();
}

void USquadReinforcementComponent::UpdateMissingSquadMemberState()
{
	bM_HasMissingSquadMembers = DoesSquadNeedReinforcement();
}

bool USquadReinforcementComponent::DoesSquadNeedReinforcement() const
{
	if (not GetIsValidSquadController())
	{
		return false;
	}
	if (M_MaxSquadUnits <= 0)
	{
		return false;
	}

	return M_SquadController->GetSquadUnitsCount() < M_MaxSquadUnits;
}

bool USquadReinforcementComponent::CanProcessReinforcement(UReinforcementPoint* ReinforcementPoint,
                                                           TArray<TSubclassOf<ASquadUnit>>& OutMissingUnitClasses,
                                                           FVector& OutReinforcementLocation)
{
	if (not bM_IsActivated)
	{
		return false;
	}
	if (M_ReinforcementRequestState.bM_IsInProgress)
	{
		return false;
	}
	if (not GetIsReinforcementAllowed(ReinforcementPoint))
	{
		return false;
	}
	if (not GetMissingUnitClasses(OutMissingUnitClasses))
	{
		return false;
	}

	bool bHasValidLocation = false;
	OutReinforcementLocation = ReinforcementPoint->GetReinforcementLocation(bHasValidLocation);
	return bHasValidLocation;
}

bool USquadReinforcementComponent::GetIsReinforcementAllowed(UReinforcementPoint* ReinforcementPoint)
{
	if (not GetIsValidSquadController())
	{
		return false;
	}
	if (not IsValid(ReinforcementPoint))
	{
		RTSFunctionLibrary::ReportError("Reinforcement point is null in Reinforce call."
			"\nUSquadReinforcementComponent::GetIsReinforcementAllowed");
		return false;
	}
	if (not GetIsReinforcementPointEnabled(ReinforcementPoint))
	{
		return false;
	}
	if (M_MaxSquadUnits <= 0)
	{
		RTSFunctionLibrary::ReportError("Max squad units not initialised for reinforcement."
			"\nUSquadReinforcementComponent::GetIsReinforcementAllowed");
		return false;
	}
	if (M_SquadController->GetSquadUnitsCount() >= M_MaxSquadUnits)
	{
		return false;
	}
	return true;
}

bool USquadReinforcementComponent::TryResolveReinforcementCost(const int32 MissingUnits,
                                                               TMap<ERTSResourceType, int32>& OutCost) const
{
	if (MissingUnits <= 0)
	{
		return false;
	}
	if (not GetIsValidRTSComponent())
	{
		return false;
	}
	OutCost.Reset();
	const int32 ClampedMaxSquadUnits = FMath::Max(M_MaxSquadUnits, 1);
	const float MissingRatio = static_cast<float>(MissingUnits) / static_cast<float>(ClampedMaxSquadUnits);
	bool bIsValidData = false;
	const FSquadData SquadData = FRTS_Statics::BP_GetSquadDataOfPlayer(
		M_SquadController->RTSComponent->GetOwningPlayer(),
		M_SquadController->RTSComponent->GetSubtypeAsSquadSubtype(),
		this,
		bIsValidData);
	if (not bIsValidData)
	{
		RTSFunctionLibrary::ReportError("Unable to retrieve squad data for reinforcement cost."
			"\nUSquadReinforcementComponent::TryResolveReinforcementCost");
		return false;
	}

	for (const auto& CostPair : SquadData.Cost.ResourceCosts)
	{
		const float ScaledCost = static_cast<float>(CostPair.Value) * MissingRatio;
		const int32 RoundedCost = FMath::CeilToInt(ScaledCost / SquadReinforcementComponentFilePrivate::ReinforcementCostRoundingIncrement)
			* SquadReinforcementComponentFilePrivate::ReinforcementCostRoundingIncrement;
		if (RoundedCost > 0)
		{
			OutCost.Add(CostPair.Key, RoundedCost);
		}
	}
	return OutCost.Num() > 0;
}

bool USquadReinforcementComponent::TryResolveCurrentReinforcementCost(TMap<ERTSResourceType, int32>& OutCost) const
{
	OutCost.Reset();
	TArray<TSubclassOf<ASquadUnit>> MissingUnitClasses;
	if (not GetMissingUnitClasses(MissingUnitClasses))
	{
		return false;
	}

	return TryResolveReinforcementCost(MissingUnitClasses.Num(), OutCost);
}

bool USquadReinforcementComponent::TryPayReinforcementCost(const TMap<ERTSResourceType, int32>& ReinforcementCost) const
{
	const int32 PayingPlayer = SquadReinforcementComponentFilePrivate::GetReinforcingPlayer(M_SquadController.Get());
	if (FRTSPlayers::HasMatchRoles() && not FRTSPlayers::IsValidPlayer(PayingPlayer))
	{
		return false;
	}
	if (not FRTSPlayerStates::HasPlayerState(this, PayingPlayer))
	{
		// An AI squad has no resources: it reinforces for free and nobody else pays for it.
		return true;
	}
	UPlayerResourceManager* ResourceManager = nullptr;
	if (not TryGetResourceManager(ResourceManager))
	{
		return false;
	}

	const EPlayerError PaymentError = ResourceManager->GetCanPayForCost(ReinforcementCost);
	if (PaymentError != EPlayerError::Error_None)
	{
		if (FRTSOwnerNotices::RouteError(*ResourceManager, PaymentError))
		{
			return false;
		}
		if (ACPPController* PlayerController = FRTSPlayerStates::GetControllerOfPlayer(this, PayingPlayer))
		{
			PlayerController->DisplayErrorMessage(PaymentError);
		}
		return false;
	}

	const bool bPaid = ResourceManager->PayForCosts(ReinforcementCost);
	if (bPaid)
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Failed to pay reinforcement costs despite validation."
		"\nUSquadReinforcementComponent::TryPayReinforcementCost");
	return false;
}

bool USquadReinforcementComponent::TryGetResourceManager(UPlayerResourceManager*& OutManager) const
{
	OutManager = FRTSPlayerStates::GetResourceManagerOfPlayer(this, SquadReinforcementComponentFilePrivate::GetReinforcingPlayer(M_SquadController.Get()));
	if (IsValid(OutManager))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("PlayerResourceManager not valid for reinforcement payment."
		"\nUSquadReinforcementComponent::TryGetResourceManager");
	return false;
}

bool USquadReinforcementComponent::TryGetTrainingMenuManager(UTrainingMenuManager*& OutMenuManager) const
{
	OutMenuManager = FRTS_Statics::GetTrainingMenuManager(this);
	if (IsValid(OutMenuManager))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("TrainingMenuManager not valid while calculating reinforcement time."
		"\nUSquadReinforcementComponent::TryGetTrainingMenuManager");
	return false;
}

float USquadReinforcementComponent::CalculateReinforcementTime(const int32 MissingUnits) const
{
	UTrainingMenuManager* TrainingMenuManager = nullptr;
	if (not TryGetTrainingMenuManager(TrainingMenuManager))
	{
		return 1.0f;
	}
	if (not GetIsValidSquadController() || not IsValid(M_SquadController->RTSComponent))
	{
		return 1.0f;
	}

	const FTrainingOption TrainingOption(EAllUnitType::UNType_Squad,
	                                     static_cast<uint8>(M_SquadController->RTSComponent->
	                                                                           GetSubtypeAsSquadSubtype()));
	const FTrainingOptionState OptionState = TrainingMenuManager->GetTrainingOptionState(TrainingOption);
	if (OptionState.TrainingTime <= 0)
	{
		return 1.0f;
	}

	const int32 ClampedMaxUnits = FMath::Max(M_MaxSquadUnits, 1);
	const float MissingRatio = static_cast<float>(MissingUnits) / static_cast<float>(ClampedMaxUnits);
	const float ReinforcementTime = OptionState.TrainingTime * MissingRatio;
	return FMath::Max(ReinforcementTime, 0.1f);
}

bool USquadReinforcementComponent::GetMissingUnitClasses(TArray<TSubclassOf<ASquadUnit>>& OutMissingUnitClasses) const
{
	if (not GetIsValidSquadController())
	{
		return false;
	}

	TMap<TSubclassOf<ASquadUnit>, int32> ExpectedCounts;
	for (const TSubclassOf<ASquadUnit> UnitClass : M_InitialSquadUnitClasses)
	{
		if (not UnitClass)
		{
			continue;
		}
		ExpectedCounts.FindOrAdd(UnitClass)++;
	}

	TMap<TSubclassOf<ASquadUnit>, int32> AliveCounts;
	const TArray<ASquadUnit*> CurrentUnits = M_SquadController->GetSquadUnitsChecked();
	for (ASquadUnit* SquadUnit : CurrentUnits)
	{
		if (not IsValid(SquadUnit))
		{
			continue;
		}
		AliveCounts.FindOrAdd(SquadUnit->GetClass())++;
	}

	for (const auto& Expected : ExpectedCounts)
	{
		const int32 AliveCount = AliveCounts.FindRef(Expected.Key);
		const int32 MissingCount = Expected.Value - AliveCount;
		for (int32 Index = 0; Index < MissingCount; Index++)
		{
			OutMissingUnitClasses.Add(Expected.Key);
		}
	}
	return OutMissingUnitClasses.Num() > 0;
}

void USquadReinforcementComponent::ScheduleReinforcement(const float ReinforcementTime, const FVector& SpawnLocation,
                                                         const TArray<TSubclassOf<ASquadUnit>>& MissingUnitClasses,
                                                         UReinforcementPoint* ReinforcementPoint)
{
	M_ReinforcementRequestState.bM_IsInProgress = true;
	M_ReinforcementRequestState.M_CachedLocation = SpawnLocation;
	M_ReinforcementRequestState.M_PendingClasses = MissingUnitClasses;
	M_ReinforcementRequestState.M_ReinforcementProvider = ReinforcementPoint;

	if (UWorld* World = GetWorld())
	{
		FTimerDelegate ReinforcementDelegate;
		ReinforcementDelegate.BindUObject(this, &USquadReinforcementComponent::SpawnMissingUnits);
		World->GetTimerManager().SetTimer(M_ReinforcementRequestState.M_TimerHandle,
		                                  ReinforcementDelegate, ReinforcementTime, false);

		URTSTimedProgressBarWorldSubsystem* ProgressSubsystem =
			World->GetSubsystem<URTSTimedProgressBarWorldSubsystem>();
		if (IsValid(ProgressSubsystem) && GetIsValidSquadController())
		{
			URTSNetUnitBars::Started(M_SquadController.Get(), ERTSNetUnitBar::Reinforcement, ReinforcementTime);
			SquadReinforcementComponentFilePrivate::Draw(*ProgressSubsystem, *M_SquadController.Get(), 0.f, ReinforcementTime);
		}
		return;
	}

	M_ReinforcementRequestState.bM_IsInProgress = false;
	M_ReinforcementRequestState.M_PendingClasses.Reset();
	M_ReinforcementRequestState.M_ReinforcementProvider.Reset();
}

void USquadReinforcementComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	URTSNetUnitBars::Stopped(GetOwner(), ERTSNetUnitBar::Reinforcement);
	Super::EndPlay(EndPlayReason);
}

void USquadReinforcementComponent::SpawnMissingUnits()
{
	URTSNetUnitBars::Stopped(GetOwner(), ERTSNetUnitBar::Reinforcement);
	M_ReinforcementRequestState.bM_IsInProgress = false;
	if (not GetIsValidSquadController())
	{
		M_ReinforcementRequestState.M_PendingClasses.Reset();
		M_ReinforcementRequestState.M_ReinforcementProvider.Reset();
		return;
	}

	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError(TEXT("World is invalid while spawning reinforcements.")
			TEXT("\nUSquadReinforcementComponent::SpawnMissingUnits"));
		M_ReinforcementRequestState.M_PendingClasses.Reset();
		M_ReinforcementRequestState.M_ReinforcementProvider.Reset();
		return;
	}

	World->GetTimerManager().ClearTimer(M_ReinforcementRequestState.M_TimerHandle);

	if (not GetIsReinforcementPointEnabled(M_ReinforcementRequestState.M_ReinforcementProvider.Get()))
	{
		if constexpr (DeveloperSettings::Debugging::GReinforcementAbility_Compile_DebugSymbols)
		{
			const FVector DebugLocation = M_ReinforcementRequestState.M_CachedLocation + FVector::UpVector * 120.0f;
			DrawReinforcementDebugString(TEXT("Reinforcement cancelled - provider disabled"), DebugLocation);
		}
		M_ReinforcementRequestState.M_PendingClasses.Reset();
		M_ReinforcementRequestState.M_ReinforcementProvider.Reset();
		return;
	}

	M_SquadController->BeginReinforcementSpawnGrid(M_SquadController->GetActorLocation());

	if constexpr (DeveloperSettings::Debugging::GReinforcementAbility_Compile_DebugSymbols)
	{
		DrawReinforcementDebugSphere(M_ReinforcementRequestState.M_CachedLocation, 110.0f, FColor::Green);
		DrawReinforcementDebugString(TEXT("Spawning reinforcements"), M_ReinforcementRequestState.M_CachedLocation +
			FVector::UpVector * 100.0f);
	}

	TArray<ASquadUnit*> SpawnedUnits;
	for (const TSubclassOf<ASquadUnit> UnitClass : M_ReinforcementRequestState.M_PendingClasses)
	{
		if (not UnitClass)
		{
			continue;
		}

		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride =
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

		ASquadUnit* SpawnedUnit = World->SpawnActor<ASquadUnit>(UnitClass, M_ReinforcementRequestState.M_CachedLocation,
		                                                        FRotator::ZeroRotator, SpawnParameters);
		if (not IsValid(SpawnedUnit))
		{
			RTSFunctionLibrary::ReportError("Failed to spawn squad unit during reinforcement."
				"\nUSquadReinforcementComponent::SpawnMissingUnits");
			continue;
		}

		// The reinforcement belongs to the player of its squad, whatever owner its own Blueprint has.
		M_SquadController->MatchSoldierToSquadOwner(SpawnedUnit);
		SpawnedUnit->SetSquadController(M_SquadController.Get());
		SpawnedUnit->OnSquadSpawned(false, 0.0f, M_ReinforcementRequestState.M_CachedLocation);
		SpawnedUnits.Add(SpawnedUnit);
		M_SquadController->RegisterReinforcedUnit(SpawnedUnit);

		if constexpr (DeveloperSettings::Debugging::GReinforcementAbility_Compile_DebugSymbols)
		{
			const FVector DebugLocation = SpawnedUnit->GetActorLocation() + FVector::UpVector * 100.0f;
			DrawReinforcementDebugString(TEXT("Reinforced unit spawned"), DebugLocation);
		}
	}
	// Sets the unit data on the squad units and fixes health-bar calculations.
	M_SquadController->OnSquadFullyReinforced();
	MoveSpawnedUnitsToController(SpawnedUnits);
	M_ReinforcementRequestState.M_PendingClasses.Reset();
	M_ReinforcementRequestState.M_ReinforcementProvider.Reset();
}

void USquadReinforcementComponent::MoveSpawnedUnitsToController(const TArray<ASquadUnit*>& SpawnedUnits) const
{
	if (not GetIsValidSquadController())
	{
		return;
	}
	const bool bIsMerging = M_SquadController->GetActiveCommandID() == EAbilityID::IdPDMerge;
	for (ASquadUnit* SpawnedUnit : SpawnedUnits)
	{
		if (not IsValid(SpawnedUnit))
		{
			continue;
		}
		// Keep newcomers in the waiting pack. Only the original offer can donate.
		if (bIsMerging)
		{
			SpawnedUnit->HoldPDMergePosition();
			continue;
		}
		const FVector TargetLocation = M_SquadController->GetNextReinforcementSpawnLocation();
		SpawnedUnit->ExecuteMoveToSelfPathFinding(TargetLocation, EAbilityID::IdMove);
	}
}

bool USquadReinforcementComponent::GetIsReinforcementPointEnabled(const UReinforcementPoint* ReinforcementPoint) const
{
	if (not IsValid(ReinforcementPoint))
	{
		return false;
	}

	return ReinforcementPoint->GetIsReinforcementEnabled();
}

void USquadReinforcementComponent::DrawReinforcementDebugString(const FString& DebugText,
                                                                const FVector& WorldLocation) const
{
	if constexpr (DeveloperSettings::Debugging::GReinforcementAbility_Compile_DebugSymbols)
	{
		if (UWorld* World = GetWorld())
		{
			DrawDebugString(World, WorldLocation, DebugText, nullptr, FColor::Green, 2.0f, true);
		}
	}
}

void USquadReinforcementComponent::DrawReinforcementDebugSphere(const FVector& WorldLocation, const float Radius,
                                                                const FColor& Color) const
{
	if constexpr (DeveloperSettings::Debugging::GReinforcementAbility_Compile_DebugSymbols)
	{
		if (UWorld* World = GetWorld())
		{
			DrawDebugSphere(World, WorldLocation, Radius, 12, Color, false, 2.0f, 0, 2.0f);
		}
	}
}
