// Copyright (C) Bas Blokzijl

#include "ResourceConverterComponent.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"

#include "RTS_Survival/Game/Players/EconomyAndOwnership.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/Healthbar/W_HealthBar.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/AnimatedTextWidgetPoolManager/AnimatedTextWidgetPoolManager.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/WorldSubSystem/AnimatedTextWorldSubsystem.h"

#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/RTSVerticalAnimatedText/RTSVerticalAnimatedText.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/ResourceConverter/ResourceConversionAbilityTypes.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"


// ===== ctor / UE lifecycle =====

class UAnimatedTextWorldSubsystem;

UResourceConverterComponent::UResourceConverterComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UResourceConverterComponent::BeginPlay()
{
	Super::BeginPlay();
	// Nothing implicit; InitResourceConverter must be called from BP.
}

void UResourceConverterComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopResourceTimer();
	StopConversionProgressBar();
	Super::EndPlay(EndPlayReason);
}


void UResourceConverterComponent::InitResourceConverter(const FResourceConverterSettings& InSettings)
{
	// Cache settings first.
	M_Settings = InSettings;
	bM_ConversionRequested = M_Settings.Tick.bStartEnabled;
	M_ConversionAbilityCustomType = static_cast<int32>(
		FResourceConversionAbilityTypes::GetTypeFromResourceDeltas(M_Settings.Tick.ResourceDeltas));

	// Cache RTS component on the owner.
	AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		RTSFunctionLibrary::ReportError(TEXT("ResourceConverter: Owner is invalid in InitResourceConverter."));
		return;
	}

	M_RTSComponent = Owner->FindComponentByClass<URTSComponent>();
	if (not GetIsValidRTSComponent())
	{
		return; // error logged in helper
	}

	// Only human economies run converters.
	const uint8 PlayerId = M_RTSComponent->GetOwningPlayer();
	if (not FRTSPlayers::IsHumanPlayer(PlayerId))
	{
		// AI units have no wallet.
		return;
	}
	if (not Init_SetupResourceAndPoolManagers())
	{
		return;
	}
	Init_SetupOptionalTickAudioComponent();

	// Validate tick rate.
	if (M_Settings.Tick.TickRate <= 0.f)
	{
		RTSFunctionLibrary::ReportError(TEXT("ResourceConverter: TickRate must be > 0."));
		return;
	}

	// If too many entries, log once up front (we’ll still apply all; UI will clamp to two).
	if (M_Settings.Tick.ResourceDeltas.Num() > 2)
	{
		RTSFunctionLibrary::ReportError(TEXT("ResourceConverter: ResourceDeltas contains more than two entries; "
			"vertical text can only display up to two. Extras will not be shown in text."));
	}

	bM_HasBeenInitialized = true;
	SetupBuildingExpansionOwner();
	RestoreOrInitializeBuildingExpansionConversionState();
	ApplyResourceConversionState();
}

void UResourceConverterComponent::SetResourceConversionEnabled(const bool bEnabled)
{
	bM_ConversionRequested = bEnabled;
	if (bM_IsOwnedByBuildingExpansion && GetIsValidBuildingExpansion())
	{
		M_BuildingExpansion->SetSavedResourceConversionState(
			bEnabled
				? EBuildingExpansionResourceConversionState::Enabled
				: EBuildingExpansionResourceConversionState::Disabled);
	}

	ApplyResourceConversionState();
}

void UResourceConverterComponent::SetResourceConversionTemporarilySuspended(const bool bSuspended)
{
	if (bM_TemporarilySuspended == bSuspended)
	{
		return;
	}

	bM_TemporarilySuspended = bSuspended;
	ApplyResourceConversionState();
}

void UResourceConverterComponent::OnBuildingExpansionAbilitiesInitialized()
{
	SetupBuildingExpansionOwner();
	if (not bM_HasBeenInitialized)
	{
		RemoveBuildingExpansionConversionAbilities();
		return;
	}

	ApplyResourceConversionState();
}

void UResourceConverterComponent::OnBuildingExpansionOwnerAssigned()
{
	SetupBuildingExpansionOwner();
	if (not bM_HasBeenInitialized)
	{
		RemoveBuildingExpansionConversionAbilities();
		return;
	}

	RestoreOrInitializeBuildingExpansionConversionState();
	ApplyResourceConversionState();
}

void UResourceConverterComponent::ApplyResourceConversionState()
{
	const bool bWasConversionEnabled = bM_Enabled;
	const bool bShouldRunConversion = GetCanRunResourceConversion();
	if (bM_Enabled != bShouldRunConversion)
	{
		bM_Enabled = bShouldRunConversion;
		if (bM_Enabled)
		{
			bM_Enabled = StartResourceTimer();
		}
		else
		{
			StopResourceTimer();
		}
	}

	UpdateConversionProgressBar();
	UpdateBuildingExpansionConversionAbility();
	NotifyBuildingExpansionOwnerConversionChanged();

	if (bWasConversionEnabled == bM_Enabled || not bM_IsOwnedByBuildingExpansion)
	{
		return;
	}
	if (not GetIsValidBuildingExpansion())
	{
		return;
	}

	if (bM_Enabled)
	{
		M_BuildingExpansion->BP_OnResourceConversionStarted();
		return;
	}

	M_BuildingExpansion->BP_OnResourceConversionStopped();
}

bool UResourceConverterComponent::GetCanRunResourceConversion() const
{
	if (not bM_HasBeenInitialized || not bM_ConversionRequested || bM_TemporarilySuspended)
	{
		return false;
	}

	if (not bM_IsOwnedByBuildingExpansion)
	{
		return true;
	}

	return GetIsValidBuildingExpansion() &&
		M_BuildingExpansion->GetStatus() == EBuildingExpansionStatus::BXS_Built;
}

void UResourceConverterComponent::SetupBuildingExpansionOwner()
{
	ABuildingExpansion* BuildingExpansion = Cast<ABuildingExpansion>(GetOwner());
	if (not IsValid(BuildingExpansion))
	{
		bM_IsOwnedByBuildingExpansion = false;
		M_BuildingExpansion.Reset();
		return;
	}

	bM_IsOwnedByBuildingExpansion = true;
	M_BuildingExpansion = BuildingExpansion;
	BuildingExpansion->OnBxpConstructed.RemoveAll(this);
	BuildingExpansion->OnBxpPackingUp.RemoveAll(this);
	BuildingExpansion->OnBxpCancelPackingUp.RemoveAll(this);
	BuildingExpansion->OnBxpConstructed.AddUObject(
		this, &UResourceConverterComponent::HandleBuildingExpansionConstructed);
	BuildingExpansion->OnBxpPackingUp.AddUObject(
		this, &UResourceConverterComponent::HandleBuildingExpansionPackingUp);
	BuildingExpansion->OnBxpCancelPackingUp.AddUObject(
		this, &UResourceConverterComponent::HandleBuildingExpansionPackingCancelled);
}

void UResourceConverterComponent::RestoreOrInitializeBuildingExpansionConversionState()
{
	if (not bM_IsOwnedByBuildingExpansion || not GetIsValidBuildingExpansion())
	{
		return;
	}

	const EBuildingExpansionResourceConversionState SavedState =
		M_BuildingExpansion->GetSavedResourceConversionState();
	if (SavedState == EBuildingExpansionResourceConversionState::Enabled)
	{
		bM_ConversionRequested = true;
		return;
	}
	if (SavedState == EBuildingExpansionResourceConversionState::Disabled)
	{
		bM_ConversionRequested = false;
		return;
	}

	M_BuildingExpansion->SetSavedResourceConversionState(
		bM_ConversionRequested
			? EBuildingExpansionResourceConversionState::Enabled
			: EBuildingExpansionResourceConversionState::Disabled);
}

void UResourceConverterComponent::HandleBuildingExpansionConstructed()
{
	ApplyResourceConversionState();
}

void UResourceConverterComponent::HandleBuildingExpansionPackingUp()
{
	ApplyResourceConversionState();
}

void UResourceConverterComponent::HandleBuildingExpansionPackingCancelled()
{
	ApplyResourceConversionState();
}

void UResourceConverterComponent::UpdateBuildingExpansionConversionAbility()
{
	if (not bM_IsOwnedByBuildingExpansion || not GetIsValidBuildingExpansion())
	{
		return;
	}

	ABuildingExpansion* BuildingExpansion = M_BuildingExpansion.Get();
	if (not bM_HasBeenInitialized || bM_TemporarilySuspended ||
		BuildingExpansion->GetStatus() != EBuildingExpansionStatus::BXS_Built)
	{
		RemoveBuildingExpansionConversionAbilities();
		return;
	}

	const EAbilityID DesiredAbility = bM_Enabled
		                                    ? EAbilityID::IdDisableResourceConversion
		                                    : EAbilityID::IdEnableResourceConversion;
	const EAbilityID OppositeAbility = bM_Enabled
		                                     ? EAbilityID::IdEnableResourceConversion
		                                     : EAbilityID::IdDisableResourceConversion;
	if (EnsureBuildingExpansionAbilityHasConversionType(DesiredAbility))
	{
		if (BuildingExpansion->HasAbility(OppositeAbility))
		{
			(void)BuildingExpansion->RemoveAbility(OppositeAbility);
		}
		return;
	}

	const FUnitAbilityEntry DesiredEntry = MakeConversionAbilityEntry(DesiredAbility);
	if (BuildingExpansion->HasAbility(OppositeAbility))
	{
		if (not BuildingExpansion->SwapAbility(OppositeAbility, DesiredEntry))
		{
			RTSFunctionLibrary::ReportError(TEXT("ResourceConverter: Failed to update the building expansion "
				"conversion ability."));
		}
		return;
	}

	if (not BuildingExpansion->AddAbility(DesiredEntry))
	{
		RTSFunctionLibrary::ReportError(TEXT("ResourceConverter: Failed to add the building expansion "
			"conversion ability."));
	}
}

void UResourceConverterComponent::NotifyBuildingExpansionOwnerConversionChanged() const
{
	if (not bM_IsOwnedByBuildingExpansion || not GetIsValidBuildingExpansion())
	{
		return;
	}
	// Unset while the expansion is still being spawned; its owner refreshes once the expansion is placed and built.
	IBuildingExpansionOwner* ExpansionOwner = M_BuildingExpansion->GetBuildingExpansionOwner().GetInterface();
	if (not ExpansionOwner)
	{
		return;
	}
	ExpansionOwner->OnExpansionResourceConversionChanged();
}

FUnitAbilityEntry UResourceConverterComponent::MakeConversionAbilityEntry(const EAbilityID ConversionAbility) const
{
	FUnitAbilityEntry Entry = FAbilityHelpers::CreateAbilityEntryFromId(ConversionAbility);
	Entry.CustomType = M_ConversionAbilityCustomType;
	return Entry;
}

bool UResourceConverterComponent::EnsureBuildingExpansionAbilityHasConversionType(
	const EAbilityID ConversionAbility) const
{
	if (not GetIsValidBuildingExpansion())
	{
		return false;
	}
	ABuildingExpansion* BuildingExpansion = M_BuildingExpansion.Get();
	if (not BuildingExpansion->HasAbility(ConversionAbility))
	{
		return false;
	}

	// A copy: the swap below changes the card.
	const TArray<FUnitAbilityEntry> CardEntries = BuildingExpansion->GetUnitAbilityEntries();
	for (const FUnitAbilityEntry& Entry : CardEntries)
	{
		if (Entry.AbilityId != ConversionAbility || Entry.CustomType == M_ConversionAbilityCustomType)
		{
			continue;
		}
		if (not BuildingExpansion->SwapAbility(ConversionAbility, Entry.CustomType,
		                                       MakeConversionAbilityEntry(ConversionAbility)))
		{
			RTSFunctionLibrary::ReportError(TEXT("ResourceConverter: Failed to set the conversion type on the "
				"building expansion conversion ability."));
		}
		break;
	}
	return true;
}

void UResourceConverterComponent::RemoveBuildingExpansionConversionAbilities()
{
	if (not bM_IsOwnedByBuildingExpansion || not GetIsValidBuildingExpansion())
	{
		return;
	}

	if (M_BuildingExpansion->HasAbility(EAbilityID::IdEnableResourceConversion))
	{
		(void)M_BuildingExpansion->RemoveAbility(EAbilityID::IdEnableResourceConversion);
	}
	if (M_BuildingExpansion->HasAbility(EAbilityID::IdDisableResourceConversion))
	{
		(void)M_BuildingExpansion->RemoveAbility(EAbilityID::IdDisableResourceConversion);
	}
}

// ===== timer control =====

bool UResourceConverterComponent::StartResourceTimer()
{
	if (not bM_Enabled)
	{
		return false;
	}
	if (not GetWorld())
	{
		RTSFunctionLibrary::ReportError(TEXT("ResourceConverter: GetWorld() returned null in StartResourceTimer."));
		return false;
	}
	if (M_Settings.Tick.TickRate <= 0.f)
	{
		return false;
	}
	// A client converts no resources: no timer. Answered as started, so its copy stays switched on with the
	// ability and look of a running converter, as on the host; only the progress reads 0.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return true;
	}

	// Clear old timer and set a new one.
	StopResourceTimer();

	TWeakObjectPtr<UResourceConverterComponent> WeakThis(this);
	FTimerDelegate Del;
	Del.BindLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		UResourceConverterComponent* StrongThis = WeakThis.Get();
		StrongThis->OnResourceTick();
	});

	GetWorld()->GetTimerManager().SetTimer(
		M_TickTimerHandle,
		Del,
		M_Settings.Tick.TickRate,
		/*bLoop=*/true);

	return true;
}

void UResourceConverterComponent::StopResourceTimer()
{
	if (UWorld* W = GetWorld())
	{
		W->GetTimerManager().ClearTimer(M_TickTimerHandle);
	}
}

// ===== conversion progress bar =====

namespace ResourceConverterProgressBar
{
	// Seconds between bar refreshes while conversion runs (bar is small on screen; 20 Hz reads as smooth).
	constexpr float RefreshInterval = 0.05f;
}

void UResourceConverterComponent::UpdateConversionProgressBar()
{
	if (not bM_Enabled)
	{
		StopConversionProgressBar();
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	FTimerManager& TimerManager = World->GetTimerManager();
	if (not TimerManager.IsTimerActive(M_ProgressBarState.RefreshTimerHandle))
	{
		TWeakObjectPtr<UResourceConverterComponent> WeakThis(this);
		FTimerDelegate RefreshDelegate;
		RefreshDelegate.BindLambda([WeakThis]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis->OnConversionProgressBarRefresh();
		});
		TimerManager.SetTimer(M_ProgressBarState.RefreshTimerHandle, RefreshDelegate,
		                      ResourceConverterProgressBar::RefreshInterval, /*bLoop=*/true);
	}
	OnConversionProgressBarRefresh();
}

void UResourceConverterComponent::StopConversionProgressBar()
{
	StopConversionProgressBarRefreshTimer();
	if (not M_ProgressBarState.bIsShown)
	{
		return;
	}
	M_ProgressBarState.bIsShown = false;
	if (GetHasProgressBarHealthWidget())
	{
		M_ProgressBarState.HealthWidget->SetConversionProgressVisible(false);
	}
}

void UResourceConverterComponent::StopConversionProgressBarRefreshTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ProgressBarState.RefreshTimerHandle);
	}
}

void UResourceConverterComponent::OnConversionProgressBarRefresh()
{
	if (not bM_Enabled)
	{
		StopConversionProgressBar();
		return;
	}

	// May be null for a while: the health component can create its widget after this converter starts.
	UW_HealthBar* HealthWidget = GetProgressBarHealthWidget();
	if (not IsValid(HealthWidget))
	{
		if (M_ProgressBarState.bHasReportedMissingBar)
		{
			// This owner's widget class has no bar; stop polling until conversion restarts.
			StopConversionProgressBarRefreshTimer();
		}
		return;
	}

	if (not M_ProgressBarState.bIsShown)
	{
		M_ProgressBarState.bIsShown = true;
		HealthWidget->SetConversionProgressVisible(true);
	}
	HealthWidget->SetConversionProgress(GetConversionProgress());
}

float UResourceConverterComponent::GetConversionProgress() const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || M_Settings.Tick.TickRate <= 0.f)
	{
		return 0.f;
	}

	const float Elapsed = World->GetTimerManager().GetTimerElapsed(M_TickTimerHandle);
	if (Elapsed < 0.f)
	{
		return 0.f;
	}
	return FMath::Clamp(Elapsed / M_Settings.Tick.TickRate, 0.f, 1.f);
}

UW_HealthBar* UResourceConverterComponent::GetProgressBarHealthWidget()
{
	if (GetHasProgressBarHealthWidget())
	{
		return M_ProgressBarState.HealthWidget.Get();
	}

	// The cached widget is gone (or never resolved); a new one starts with its bar collapsed.
	M_ProgressBarState.bIsShown = false;
	const AActor* Owner = GetOwner();
	const UHealthComponent* HealthComponent = IsValid(Owner) ? Owner->FindComponentByClass<UHealthComponent>() : nullptr;
	if (not IsValid(HealthComponent))
	{
		return nullptr;
	}

	UW_HealthBar* HealthWidget = HealthComponent->GetHealthBarWidget();
	if (not IsValid(HealthWidget))
	{
		return nullptr;
	}

	if (not HealthWidget->GetHasConversionProgressBar())
	{
		if (not M_ProgressBarState.bHasReportedMissingBar)
		{
			M_ProgressBarState.bHasReportedMissingBar = true;
			RTSFunctionLibrary::ReportWarning(TEXT("ResourceConverter: the owner's health widget ")
				+ HealthWidget->GetClass()->GetName()
				+ TEXT(" has no ConversionProgressBar; conversion progress is not shown for ")
				+ Owner->GetName());
		}
		return nullptr;
	}

	M_ProgressBarState.HealthWidget = HealthWidget;
	return HealthWidget;
}

bool UResourceConverterComponent::GetHasProgressBarHealthWidget() const
{
	// No error report: the widget is legitimately unresolved until the owner's health component creates it.
	return M_ProgressBarState.HealthWidget.IsValid();
}

// ===== core tick =====

struct FConverterTextPlayer
{
	static void Play(const FRTSNetCuePlayArgs& Args)
	{
		if (Args.bEndStateOnly || not IsValid(Args.Target) || Args.Target->IsHidden())
		{
			return;
		}
		const TInlineComponentArray<UResourceConverterComponent*> Converters(Args.Target);
		for (UResourceConverterComponent* const Converter : Converters)
		{
			if (IsValid(Converter) && Converter->GetConversionAbilityCustomType() == Args.Cue.Param
				&& (Converters.Num() == 1 || int32(FCrc::StrCrc32(*Converter->GetName())) == Args.Cue.Amount))
			{
				Show(*Converter);
				return;
			}
		}
	}

	static void Show(UResourceConverterComponent& Converter)
	{
		// The other player's wallet may be unavailable when the copy initialises.
		if (not Converter.bM_HasBeenInitialized && not Converter.bM_HasPreparedGuestFeedback)
		{
			Converter.bM_HasPreparedGuestFeedback = Converter.GetAnimTextMgrFromWorld();
			Converter.Init_SetupOptionalTickAudioComponent();
		}
		Converter.ShowResourceTextAtOwner(Converter.M_Settings.Tick.ResourceDeltas);
		Converter.PlayTickSoundAtOwner();
	}
};

namespace ConverterText
{
	const bool Registered = []
	{
		FRTSNetCues::Register(ERTSNetCue::ConverterText, FConverterTextPlayer::Play);
		return true;
	}();
}

void UResourceConverterComponent::PresentSuccessfulTick() const
{
	const AActor* const Owner = GetOwner();
	// Soft cues also pass through the channel's listener-distance filter.
	if (IsValid(Owner) && (not M_Settings.Tick.ResourceDeltas.IsEmpty() || IsValid(M_Settings.OnTickSound)))
	{
		FRTSNetCue Cue;
		Cue.Kind = ERTSNetCue::ConverterText;
		Cue.Param = uint8(GetConversionAbilityCustomType());
		// Different recipes can share the default ability subtype on one Blueprint.
		Cue.Amount = int32(FCrc::StrCrc32(*GetName()));
		FRTSNetCues::Note(*Owner, Cue, ERTSNetCueAudience::Seers, /*bMayGetLost=*/true);
	}
	ShowResourceTextAtOwner(M_Settings.Tick.ResourceDeltas);
	PlayTickSoundAtOwner();
}

#include "ResourceConverterComponent_ResourceTick.inl"

// ===== validity helpers =====

bool UResourceConverterComponent::GetIsValidRTSComponent() const
{
	if (IsValid(M_RTSComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_RTSComponent"),
		TEXT("GetIsValidRTSComponent"),
		this);
	return false;
}

bool UResourceConverterComponent::GetIsValidPlayerResourceManager() const
{
	if (M_PlayerResourceManager.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_PlayerResourceManager"),
		TEXT("GetIsValidPlayerResourceManager"),
		this);
	return false;
}

bool UResourceConverterComponent::GetIsValidAnimatedTextManager() const
{
	if (M_AnimatedTextManager.IsValid())
	{
		return true;
	}
	if (not bM_HasReportedInvalidAnimatedTextManager)
	{
		RTSFunctionLibrary::ReportWarning(TEXT("ResourceConverter: AnimatedTextManager is not set/valid. "
			"No vertical text will be shown."));
		bM_HasReportedInvalidAnimatedTextManager = true;
	}
	return false;
}

bool UResourceConverterComponent::GetIsValidOnTickAudioComponent() const
{
	if (IsValid(M_OnTickAudioComponent))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_OnTickAudioComponent"),
		TEXT("GetIsValidOnTickAudioComponent"),
		this
	);
	return false;
}

bool UResourceConverterComponent::GetIsValidBuildingExpansion() const
{
	if (M_BuildingExpansion.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_BuildingExpansion"),
		TEXT("GetIsValidBuildingExpansion"),
		this);
	return false;
}


bool UResourceConverterComponent::HasEnough(const uint8 Player, const ERTSResourceType Res,
                                            const int32 RequiredAbs) const
{
	// Delegate to GetCanPayForCost using a single-entry positive cost map.
	if (not GetIsValidPlayerResourceManager())
	{
		return false;
	}

	TMap<ERTSResourceType, int32> SingleCost;
	SingleCost.Add(Res, FMath::Max(0, RequiredAbs));
	return M_PlayerResourceManager.Get()->GetCanPayForCost(SingleCost) == EPlayerError::Error_None;
}

bool UResourceConverterComponent::ApplyDelta(const uint8 /*Player*/, const ERTSResourceType Res,
                                             const int32 Delta) const
{
	// Use PRM->AddResource for both positive (gain) and negative (cost) deltas.
	if (not GetIsValidPlayerResourceManager())
	{
		return false;
	}
	return M_PlayerResourceManager.Get()->AddResource(Res, Delta);
}

bool UResourceConverterComponent::TryApplyAllDeltasAtomic(
	const uint8 /*Player*/,
	const TMap<ERTSResourceType, int32>& Deltas) const
{
	if (not GetIsValidPlayerResourceManager())
	{
		return false;
	}

	// Deterministic order.
	TArray<ERTSResourceType> Keys;
	Deltas.GetKeys(Keys);
	Keys.Sort([](const ERTSResourceType& A, const ERTSResourceType& B)
	{
		return static_cast<uint8>(A) < static_cast<uint8>(B);
	});

	// Apply all via AddResource (negative deltas subtract).
	for (const ERTSResourceType Key : Keys)
	{
		const int32* Delta = Deltas.Find(Key);
		if (Delta == nullptr)
		{
			RTSFunctionLibrary::ReportError(TEXT("ResourceConverter: Missing resource delta while applying deltas."));
			return false;
		}
		if (not M_PlayerResourceManager.Get()->AddResource(Key, *Delta))
		{
			RTSFunctionLibrary::ReportError(TEXT("ResourceConverter: AddResource failed while applying deltas."));
			return false;
		}
	}
	return true;
}

// ===== UI / Audio =====

void UResourceConverterComponent::ShowResourceTextAtOwner(const TMap<ERTSResourceType, int32>& AppliedDeltas) const
{
	// Optional manager; if missing, skip quietly (we already logged a warning once).
	if (not GetIsValidAnimatedTextManager())
	{
		return;
	}

	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}

	// Build a display map (clamped to two entries for Resource*Text).
	TMap<ERTSResourceType, int32> DisplayMap = AppliedDeltas;
	ClampMapForDisplay(DisplayMap);

	TArray<ERTSResourceType> Keys;
	DisplayMap.GetKeys(Keys);

	const FVector WorldLoc = Owner->GetActorLocation() + M_Settings.VerticalText.TextOffset;

	// Single or double resource text using your pooled manager API.  
	if (Keys.Num() == 1)
	{
		const int32* ResourceDelta = DisplayMap.Find(Keys[0]);
		if (ResourceDelta == nullptr)
		{
			return;
		}

		FRTSVerticalSingleResourceTextSettings S;
		S.ResourceType = Keys[0];
		S.AddOrSubtractAmount = *ResourceDelta;

		(void)M_AnimatedTextManager->ShowSingleAnimatedResourceText(
			S,
			WorldLoc,
			/*bAutoWrap*/ M_Settings.VerticalText.bAutoWrap,
			M_Settings.VerticalText.InWrapAt,
			M_Settings.VerticalText.InJustification,
			M_Settings.VerticalText.InSettings // timings/delta Z  
		);
	}
	else if (Keys.Num() >= 2)
	{
		const int32* FirstResourceDelta = DisplayMap.Find(Keys[0]);
		const int32* SecondResourceDelta = DisplayMap.Find(Keys[1]);
		if (FirstResourceDelta == nullptr || SecondResourceDelta == nullptr)
		{
			return;
		}

		FRTSVerticalDoubleResourceTextSettings D;
		D.ResourceType1 = Keys[0];
		D.AddOrSubtractAmount1 = *FirstResourceDelta;
		D.ResourceType2 = Keys[1];
		D.AddOrSubtractAmount2 = *SecondResourceDelta;

		(void)M_AnimatedTextManager->ShowDoubleAnimatedResourceText(
			D,
			WorldLoc,
			/*bAutoWrap*/ M_Settings.VerticalText.bAutoWrap,
			M_Settings.VerticalText.InWrapAt,
			M_Settings.VerticalText.InJustification,
			M_Settings.VerticalText.InSettings
		);
	}
}

void UResourceConverterComponent::PlayTickSoundAtOwner() const
{
	if (not IsValid(M_Settings.OnTickSound))
	{
		return;
	}

	if (not GetIsValidOnTickAudioComponent())
	{
		return;
	}

	M_OnTickAudioComponent->Play(0.f);
}

// ===== utilities =====

void UResourceConverterComponent::ClampMapForDisplay(TMap<ERTSResourceType, int32>& InOutMap)
{
	if (InOutMap.Num() <= 2)
	{
		return;
	}

	// Deterministic: keep two lowest enum keys.
	TArray<ERTSResourceType> Keys;
	InOutMap.GetKeys(Keys);
	Keys.Sort([](const ERTSResourceType& A, const ERTSResourceType& B)
	{
		return static_cast<uint8>(A) < static_cast<uint8>(B);
	});

	// Preserve first two; remove the rest.
	for (int32 i = 2; i < Keys.Num(); ++i)
	{
		InOutMap.Remove(Keys[i]);
	}
}

bool UResourceConverterComponent::Init_SetupResourceAndPoolManagers()
{
	// Only reached with a valid RTS component (see InitResourceConverter).
	M_PlayerResourceManager = FRTSPlayerStates::GetResourceManagerOfPlayer(this, M_RTSComponent->GetOwningPlayer());
	const bool bSuccess = GetIsValidPlayerResourceManager();
	// Optional manager for visuals only; conversion should still run without it.
	(void)GetAnimTextMgrFromWorld();
	return bSuccess;
}

void UResourceConverterComponent::Init_SetupOptionalTickAudioComponent()
{
	if (not IsValid(M_Settings.OnTickSound))
	{
		return;
	}

	AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		RTSFunctionLibrary::ReportError(TEXT("ResourceConverter: Owner is invalid while creating tick audio component."));
		return;
	}

	if (M_OnTickAudioComponent != nullptr && GetIsValidOnTickAudioComponent())
	{
		M_OnTickAudioComponent->Stop();
		M_OnTickAudioComponent->DestroyComponent();
		M_OnTickAudioComponent = nullptr;
	}

	M_OnTickAudioComponent = NewObject<UAudioComponent>(Owner, TEXT("ResourceConverterTickAudioComponent"));
	if (not GetIsValidOnTickAudioComponent())
	{
		return;
	}

	M_OnTickAudioComponent->SetAutoActivate(false);
	M_OnTickAudioComponent->SetSound(M_Settings.OnTickSound);
	M_OnTickAudioComponent->bAutoDestroy = false;
	M_OnTickAudioComponent->bIsUISound = false;

	if (IsValid(M_Settings.OnTickAttenuation))
	{
		M_OnTickAudioComponent->AttenuationSettings = M_Settings.OnTickAttenuation;
	}

	if (IsValid(M_Settings.OnTickConcurrency))
	{
		M_OnTickAudioComponent->ConcurrencySet.Reset();
		M_OnTickAudioComponent->ConcurrencySet.Add(M_Settings.OnTickConcurrency);
	}

	USceneComponent* RootComponent = Owner->GetRootComponent();
	if (not IsValid(RootComponent))
	{
		RTSFunctionLibrary::ReportError(TEXT("ResourceConverter: Owner root component is invalid while creating tick audio component."));
		M_OnTickAudioComponent->DestroyComponent();
		M_OnTickAudioComponent = nullptr;
		return;
	}

	M_OnTickAudioComponent->SetupAttachment(RootComponent);
	M_OnTickAudioComponent->SetRelativeLocation(M_Settings.VerticalText.TextOffset);
	M_OnTickAudioComponent->RegisterComponent();
}

bool UResourceConverterComponent::GetAnimTextMgrFromWorld()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportWarning(
			TEXT("ResourceConverter: GetWorld() invalid while loading AnimatedTextManager. "
				"Conversion continues without vertical text."));
		return false;
	}

	// Retrieve the subsystem that owns the animated text pool.
	UAnimatedTextWorldSubsystem* const Subsystem = World->GetSubsystem<UAnimatedTextWorldSubsystem>();
	if (not IsValid(Subsystem))
	{
		RTSFunctionLibrary::ReportWarning(
			TEXT("ResourceConverter: Failed to get AnimatedTextWorldSubsystem from world. "
				"Conversion continues without vertical text."));
		return false;
	}

	UAnimatedTextWidgetPoolManager* const PoolManager = Subsystem->GetAnimatedTextWidgetPoolManager();
	if (not IsValid(PoolManager))
	{
		RTSFunctionLibrary::ReportWarning(
			TEXT("ResourceConverter: AnimatedTextWidgetPoolManager is invalid on subsystem. "
				"Conversion continues without vertical text."));
		return false;
	}

	M_AnimatedTextManager = PoolManager;
	bM_HasReportedInvalidAnimatedTextManager = false;
	return true;
}
