// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FactionPlayerController.h"

#include "Blueprint/UserWidget.h"
#include "Components/AudioComponent.h"
#include "FactionBanner/FactionBanner.h"
#include "FactionUnitPreview.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/FactionSystem/FactionSelection/W_FactionDifficultyPicker.h"
#include "RTS_Survival/FactionSystem/FactionSelection/W_FactionPopup.h"
#include "RTS_Survival/FactionSystem/FactionSelection/W_FactionSelectionMenu.h"
#include "RTS_Survival/FactionSystem/FactionSelection/W_FactionWorldGenerationSettings.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/W_UnitVariantSelectionMenu.h"
#include "RTS_Survival/FactionSystem/FactionSelection/CommanderSelection/W_CommanderSelectionMenu.h"
#include "RTS_Survival/FactionSystem/FactionSelection/AbilityPreview/AbilityPreviewDirector.h"
#include "RTS_Survival/FactionSystem/FactionSelection/AbilityPreview/W_AbilityPreviewOverlay.h"
#include "EngineUtils.h"
#include "RTS_Survival/GlobalAbilitySystem/RTSCommanders/RTSCommander.h"
#include "RTS_Survival/CardSystem/PlayerProfile/PlayerProfileLoader/FRTS_Profile.h"
#include "RTS_Survival/CardSystem/PlayerProfile/SavePlayerProfile/USavePlayerProfile.h"
#include "RTS_Survival/Player/PlayerUnitVariantManager/PlayerUnitVariantManager.h"
#include "RTS_Survival/Units/Variants/UnitVariantDataAsset.h"
#include "RTS_Survival/Units/Variants/UnitVariantSettings.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Game/UserSettings/LobbyProfile/RTSLobbyProfile.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutDataAsset.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutSettings.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Music/RTSMusicManager/RTSMusicManager.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace FactionPlayerControllerPreview
{
	void DestroyTeamWeapon(ATeamWeapon* TeamWeapon)
	{
		if (not IsValid(TeamWeapon))
		{
			return;
		}

		TeamWeapon->Destroy();
	}

	// A squad preview owns its squad units and possibly a team weapon; those are separate actors.
	void DestroyPreviewActor(AActor* PreviewActor)
	{
		ASquadController* PreviewSquadController = Cast<ASquadController>(PreviewActor);
		ATeamWeapon* PreviewTeamWeapon = nullptr;
		if (ATeamWeaponController* PreviewTeamWeaponController = Cast<ATeamWeaponController>(PreviewSquadController))
		{
			PreviewTeamWeapon = PreviewTeamWeaponController->GetControlledTeamWeaponNoReport();
		}

		if (IsValid(PreviewSquadController))
		{
			TArray<ASquadUnit*> SquadUnits = PreviewSquadController->GetSquadUnitsChecked();
			for (ASquadUnit* SquadUnit : SquadUnits)
			{
				if (not IsValid(SquadUnit))
				{
					continue;
				}

				SquadUnit->Destroy();
			}
		}

		if (IsValid(PreviewActor))
		{
			PreviewActor->Destroy();
		}

		DestroyTeamWeapon(PreviewTeamWeapon);
	}
}

AFactionPlayerController::AFactionPlayerController()
{
	M_AnnouncementAudioComponent = CreateDefaultSubobject<UAudioComponent>(TEXT("AnnouncementAudioComponent"));
	M_AnnouncementAudioComponent->bAutoActivate = false;
	M_CommanderSelectionMenuClass = UW_CommanderSelectionMenu::StaticClass();
	M_ConfirmedCommander = ERTSCommander::NoCommander;
}

void AFactionPlayerController::BeginPlay()
{
	Super::BeginPlay();

	BeginPlay_InitMusic();
	BeginPlay_InitFactionBanners();
	if (not TryContinueAsShieldRails())
	{
		InitFactionPopup();
	}
	InitPreviewReferences();

	if (GetIsValidAnnouncementAudioComponent())
	{
		M_AnnouncementAudioComponent->OnAudioFinished.AddUniqueDynamic(
			this,
			&AFactionPlayerController::HandleAnnouncementFinished
		);
	}
}

void AFactionPlayerController::SpawnPreviewForTrainingOption(const FTrainingOption& TrainingOption)
{
	if (not GetIsValidRTSAsyncSpawner())
	{
		return;
	}

	if (not GetIsValidFactionUnitPreview())
	{
		return;
	}

	ClearCurrentPreview();

	const FVector FactionUnitSpawnLocation = M_FactionUnitPreview->GetActorLocation();
	// Set before the request: a loaded class spawns and calls back inside AsyncSpawnOptionAtLocation.
	const int32 PreviewSpawnRequestId = M_LatestPreviewSpawnId;
	TWeakObjectPtr<AFactionPlayerController> WeakThis(this);
	const bool bRequestStarted = M_RTSAsyncSpawner->AsyncSpawnOptionAtLocation(
		TrainingOption,
		FactionUnitSpawnLocation,
		this,
		PreviewSpawnRequestId,
		[WeakThis](const FTrainingOption& SpawnedOption, AActor* SpawnedActor, const int32 SpawnRequestId)
		{
			if (not WeakThis.IsValid())
			{
				return;
			}

			WeakThis->HandlePreviewSpawned(SpawnedOption, SpawnedActor, SpawnRequestId);
		}, FRotator::ZeroRotator
	);

	if (not bRequestStarted)
	{
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::SpawnPreviewForTrainingOption - Failed to start async spawn request."
		);
	}
}

void AFactionPlayerController::PlayAnnouncementSound(USoundBase* AnnouncementSound)
{
	if (not GetIsValidAnnouncementAudioComponent())
	{
		return;
	}

	if (AnnouncementSound == nullptr)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"AnnouncementSound",
			"PlayAnnouncementSound",
			this
		);
		return;
	}

	M_AnnouncementAudioComponent->SetSound(AnnouncementSound);
	M_AnnouncementAudioComponent->Play();
}

void AFactionPlayerController::StopAnnouncementSound()
{
	if (not GetIsValidAnnouncementAudioComponent())
	{
		return;
	}

	if (M_AnnouncementAudioComponent->IsPlaying())
	{
		M_AnnouncementAudioComponent->Stop();
	}
}

void AFactionPlayerController::HandleFactionSelectionChanged(const ERTSFaction SelectedFaction)
{
	M_SelectedFaction = SelectedFaction;
	NotifyFactionBannersOfFactionChange();
}

void AFactionPlayerController::HandleLaunchCampaignRequested(const ERTSFaction SelectedFaction)
{
	URTSGameInstance* RTSGameInstance = GetRTSGameInstance();
	if (RTSGameInstance == nullptr)
	{
		return;
	}

	if (not EnsurePreGameLaunchRequest(RTSGameInstance))
	{
		return;
	}

	M_SelectedFaction = SelectedFaction;
	RTSGameInstance->SetPlayerChosenFaction(M_SelectedFaction);
	if (GetUsesLobbyProfile())
	{
		FRTSLobbyProfile Profile = RTSLobbyProfile::Get();
		Profile.Faction = M_SelectedFaction;
		RTSLobbyProfile::Save(Profile);
	}

	// The training layout is what the faction trains; the menu's showcase list is only the fallback.
	TArray<FTrainingOption> FactionUnits = GetFactionUnitsFromTrainingLayout(M_SelectedFaction);
	if (GetIsValidFactionSelectionMenu())
	{
		if (FactionUnits.IsEmpty())
		{
			FactionUnits = M_FactionSelectionMenu->GetFactionTrainingOptions(M_SelectedFaction);
		}
		M_FactionSelectionMenu->RemoveFromParent();
		M_FactionSelectionMenu.Reset();
	}

	M_FactionUnitsForVariantSelection = FactionUnits;
	if (TryShowUnitVariantSelection(RTSGameInstance, FactionUnits))
	{
		return;
	}
	ShowCommanderSelection();
}

void AFactionPlayerController::HandleUnitVariantPreviewRequested(const FTrainingOption& Unit,
                                                                 const EUnitVariant Variant)
{
	if (not GetIsValidRTSAsyncSpawner() || not GetIsValidVariantDataAsset())
	{
		return;
	}
	(void)M_RTSAsyncSpawner->SetPlayerUnitVariant(*M_VariantDataAsset,
	                                              UPlayerUnitVariantManager::GetSpawnerKey(Unit), Variant);
	SpawnPreviewForTrainingOption(Unit);
}

TSoftClassPtr<AActor> AFactionPlayerController::GetUnitVariantClass(const FTrainingOption& Unit,
                                                                   const EUnitVariant Variant) const
{
	if (not GetIsValidVariantDataAsset() || not GetIsValidRTSAsyncSpawner())
	{
		return TSoftClassPtr<AActor>();
	}
	return M_RTSAsyncSpawner->GetUnitVariantClass(*M_VariantDataAsset, Unit, Variant);
}

void AFactionPlayerController::HandleUnitVariantSelectionConfirmed(
	const TMap<FTrainingOption, EUnitVariant>& Selections)
{
	// Choices of units outside this faction's list stay as they were saved.
	TMap<FTrainingOption, EUnitVariant> MergedSelections = LoadSavedVariantSelections();
	for (const TPair<FTrainingOption, EUnitVariant>& Selection : Selections)
	{
		const FTrainingOption SpawnerKey = UPlayerUnitVariantManager::GetSpawnerKey(Selection.Key);
		if (Selection.Value == EUnitVariant::Base)
		{
			MergedSelections.Remove(SpawnerKey);
			continue;
		}
		MergedSelections.Add(SpawnerKey, Selection.Value);
	}
	TArray<FUnitVariantSelection> SelectionsToSave;
	for (const TPair<FTrainingOption, EUnitVariant>& MergedSelection : MergedSelections)
	{
		FUnitVariantSelection SelectionToSave;
		SelectionToSave.Unit = MergedSelection.Key;
		SelectionToSave.Variant = MergedSelection.Value;
		SelectionsToSave.Add(SelectionToSave);
	}
	if (GetUsesLobbyProfile())
	{
		FRTSLobbyProfile Profile = RTSLobbyProfile::Get();
		Profile.Variants = SelectionsToSave;
		RTSLobbyProfile::Save(Profile);
	}
	else
	{
		(void)FRTS_Profile::SaveUnitVariantSelections(SelectionsToSave);
	}

	CloseUnitVariantSelection();
	ShowCommanderSelection();
}

void AFactionPlayerController::HandleUnitVariantSelectionBack()
{
	RestoreBaseVariantsInSpawner();
	CloseUnitVariantSelection();
	ClearCurrentPreview();
	InitFactionSelectionMenu();
	if (GetIsValidFactionSelectionMenu())
	{
		M_FactionSelectionMenu->ShowFaction(M_SelectedFaction);
	}
	InitInputModeForWidget(M_FactionSelectionMenu.Get());
}

void AFactionPlayerController::HandleCommanderSelectionConfirmed(const ERTSCommander Commander)
{
	URTSGameInstance* RTSGameInstance = GetRTSGameInstance();
	if (RTSGameInstance == nullptr)
	{
		return;
	}
	M_ConfirmedCommander = Commander;
	RTSGameInstance->SetPlayerCommander(Commander);
	if (GetUsesLobbyProfile())
	{
		FRTSLobbyProfile Profile = RTSLobbyProfile::Get();
		Profile.Commander = Commander;
		RTSLobbyProfile::Save(Profile);
	}
	CloseCommanderSelection();
	ShowFactionDifficultyPicker();
}

void AFactionPlayerController::HandleCommanderSelectionBack()
{
	CloseCommanderSelection();
	PlayMenuMusic(ERTSMusicType::MainTheme);
	// The variant screen saved its choices on Confirm, so it reopens on them.
	const TArray<FTrainingOption> FactionUnits = M_FactionUnitsForVariantSelection;
	if (TryShowUnitVariantSelection(GetRTSGameInstance(), FactionUnits))
	{
		return;
	}
	InitFactionSelectionMenu();
	if (GetIsValidFactionSelectionMenu())
	{
		M_FactionSelectionMenu->ShowFaction(M_SelectedFaction);
	}
	InitInputModeForWidget(M_FactionSelectionMenu.Get());
}

namespace FactionPlayerControllerAbilityPreview
{
	// Centre of the preview desert in RTS_FactionSelection, used when the level has no placed director.
	const FVector DefaultDirectorLocation(200000.f, 0.f, 0.f);
	constexpr float CountdownUpdateSeconds = 0.2f;
	constexpr int32 OverlayZOrder = 20;
	// The preview overlay's speed button plays the preview this many times faster.
	constexpr float SpedUpTimeDilation = 3.f;
}

AAbilityPreviewDirector* AFactionPlayerController::GetOrSpawnAbilityPreviewDirector()
{
	if (M_AbilityPreviewDirector.IsValid())
	{
		return M_AbilityPreviewDirector.Get();
	}
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return nullptr;
	}
	for (TActorIterator<AAbilityPreviewDirector> It(World); It; ++It)
	{
		M_AbilityPreviewDirector = *It;
		return *It;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAbilityPreviewDirector* const Director = World->SpawnActor<AAbilityPreviewDirector>(
		AAbilityPreviewDirector::StaticClass(), FactionPlayerControllerAbilityPreview::DefaultDirectorLocation,
		FRotator::ZeroRotator, SpawnParameters);
	M_AbilityPreviewDirector = Director;
	return Director;
}

bool AFactionPlayerController::HandleAbilityPreviewRequested(const FCommanderSelectionAbilitySlot& AbilitySlot)
{
	if (bM_IsAbilityPreviewOpen || not GetIsValidCommanderSelectionMenu())
	{
		return false;
	}
	AAbilityPreviewDirector* const Director = GetOrSpawnAbilityPreviewDirector();
	if (not IsValid(Director))
	{
		return false;
	}
	Director->SetPreviewTimeDilation(GetAbilityPreviewTimeDilation());
	if (not Director->StartPreview(AbilitySlot.Ability))
	{
		return false;
	}
	bM_IsAbilityPreviewOpen = true;
	Director->OnPreviewWantsToClose.BindUObject(this, &AFactionPlayerController::HandleAbilityPreviewBack);

	// A hard cut; the hangar camera comes back on Back.
	M_ViewTargetBeforeAbilityPreview = GetViewTarget();
	SetViewTargetWithBlend(Director, 0.f);
	if (IsValid(PlayerCameraManager))
	{
		PlayerCameraManager->SetGameCameraCutThisFrame();
	}

	M_CommanderSelectionMenu->SetVisibility(ESlateVisibility::Collapsed);
	UW_AbilityPreviewOverlay* const Overlay = CreateWidget<UW_AbilityPreviewOverlay>(
		this, UW_AbilityPreviewOverlay::StaticClass());
	if (IsValid(Overlay))
	{
		Overlay->AddToViewport(FactionPlayerControllerAbilityPreview::OverlayZOrder);
		Overlay->SetupOverlay(M_CommanderSelectionMenu->GetSelectionStyle(),
		                      M_CommanderSelectionMenu->GetAbilityRichTextStyle(), AbilitySlot);
		Overlay->OnBackRequested.BindUObject(this, &AFactionPlayerController::HandleAbilityPreviewBack);
		Overlay->SetSpeedUpActive(bM_IsAbilityPreviewSpedUp);
		Overlay->OnSpeedUpToggled.BindUObject(this, &AFactionPlayerController::HandleAbilityPreviewSpeedUpToggled);
		M_AbilityPreviewOverlay = Overlay;
		InitInputModeForWidget(Overlay);
	}
	if (UWorld* const World = GetWorld(); IsValid(World))
	{
		World->GetTimerManager().SetTimer(M_AbilityPreviewCountdownTimerHandle, this,
		                                  &AFactionPlayerController::UpdateAbilityPreviewCountdown,
		                                  FactionPlayerControllerAbilityPreview::CountdownUpdateSeconds, true);
	}
	PlayMenuMusic(ERTSMusicType::Combat);
	return true;
}

void AFactionPlayerController::UpdateAbilityPreviewCountdown()
{
	if (not M_AbilityPreviewDirector.IsValid() || not M_AbilityPreviewOverlay.IsValid())
	{
		return;
	}
	const float SecondsLeft = M_AbilityPreviewDirector->GetAutoReturnSecondsLeft();
	if (SecondsLeft >= 0.f)
	{
		M_AbilityPreviewOverlay->ShowAutoReturnCountdown(SecondsLeft);
	}
}

void AFactionPlayerController::HandleAbilityPreviewSpeedUpToggled(const bool bSpeedUp)
{
	bM_IsAbilityPreviewSpedUp = bSpeedUp;
	if (M_AbilityPreviewDirector.IsValid())
	{
		M_AbilityPreviewDirector->SetPreviewTimeDilation(GetAbilityPreviewTimeDilation());
	}
	if (M_AbilityPreviewOverlay.IsValid())
	{
		M_AbilityPreviewOverlay->SetSpeedUpActive(bSpeedUp);
	}
	UpdateAbilityPreviewCountdown();
}

float AFactionPlayerController::GetAbilityPreviewTimeDilation() const
{
	return bM_IsAbilityPreviewSpedUp ? FactionPlayerControllerAbilityPreview::SpedUpTimeDilation : 1.f;
}

void AFactionPlayerController::HandleAbilityPreviewBack()
{
	if (not bM_IsAbilityPreviewOpen)
	{
		return;
	}
	bM_IsAbilityPreviewOpen = false;
	if (UWorld* const World = GetWorld(); IsValid(World))
	{
		World->GetTimerManager().ClearTimer(M_AbilityPreviewCountdownTimerHandle);
	}
	if (M_AbilityPreviewDirector.IsValid())
	{
		M_AbilityPreviewDirector->OnPreviewWantsToClose.Unbind();
		M_AbilityPreviewDirector->StopPreview();
	}
	if (M_ViewTargetBeforeAbilityPreview.IsValid())
	{
		SetViewTargetWithBlend(M_ViewTargetBeforeAbilityPreview.Get(), 0.f);
		if (IsValid(PlayerCameraManager))
		{
			PlayerCameraManager->SetGameCameraCutThisFrame();
		}
	}
	M_ViewTargetBeforeAbilityPreview.Reset();
	if (M_AbilityPreviewOverlay.IsValid())
	{
		M_AbilityPreviewOverlay->OnBackRequested.Unbind();
		M_AbilityPreviewOverlay->OnSpeedUpToggled.Unbind();
		M_AbilityPreviewOverlay->RemoveFromParent();
	}
	M_AbilityPreviewOverlay.Reset();
	if (M_CommanderSelectionMenu.IsValid())
	{
		M_CommanderSelectionMenu->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		InitInputModeForWidget(M_CommanderSelectionMenu.Get());
		// The commander screen's own music comes back (ShowCommanderSelection).
		PlayMenuMusic(ERTSMusicType::TransportLoop);
	}
}

void AFactionPlayerController::ShowCommanderSelection()
{
	// The commander portrait takes the centre of the screen, where the hangar preview would stand.
	ClearCurrentPreview();
	UW_CommanderSelectionMenu* const CommanderSelectionMenu = GetIsValidCommanderSelectionMenuClass()
		                                                          ? CreateWidget<UW_CommanderSelectionMenu>(
			                                                          this, M_CommanderSelectionMenuClass)
		                                                          : nullptr;
	if (not IsValid(CommanderSelectionMenu))
	{
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::ShowCommanderSelection - Failed to create the commander selection; "
			"continuing with the game instance's current commander.");
		ShowFactionDifficultyPicker();
		return;
	}
	CommanderSelectionMenu->AddToViewport();
	M_CommanderSelectionMenu = CommanderSelectionMenu;
	const bool bFromProfile = M_ConfirmedCommander == ERTSCommander::NoCommander && GetUsesLobbyProfile();
	CommanderSelectionMenu->InitCommanderSelection(
		this, bFromProfile ? RTSLobbyProfile::Get().Commander : M_ConfirmedCommander);
	InitInputModeForWidget(CommanderSelectionMenu);
	PlayMenuMusic(ERTSMusicType::TransportLoop);
}

void AFactionPlayerController::CloseCommanderSelection()
{
	if (not GetIsValidCommanderSelectionMenu())
	{
		return;
	}
	M_CommanderSelectionMenu->RemoveFromParent();
	M_CommanderSelectionMenu.Reset();
}

void AFactionPlayerController::ShowFactionDifficultyPicker()
{
	InitFactionDifficultyPicker();
	InitInputModeForWidget(M_FactionDifficultyPicker.Get());
}

bool AFactionPlayerController::TryShowUnitVariantSelection(const URTSGameInstance* RTSGameInstance,
                                                           const TArray<FTrainingOption>& FactionUnits)
{
	if (not IsValid(RTSGameInstance) || not RTSGameInstance->GetAllowUnitVariantSelection())
	{
		return false;
	}
	M_VariantDataAsset = UUnitVariantSettings::Get()->LoadVariantDataAsset();
	if (not GetIsValidVariantDataAsset())
	{
		return false;
	}
	M_VariantSelectionUnits.Reset();
	for (const FTrainingOption& Unit : FactionUnits)
	{
		if (M_VariantDataAsset->GetImplementedVariantCount(UPlayerUnitVariantManager::GetSpawnerKey(Unit)) > 1)
		{
			M_VariantSelectionUnits.Add(Unit);
		}
	}
	if (M_VariantSelectionUnits.IsEmpty() || not GetIsValidUnitVariantSelectionMenuClass())
	{
		return false;
	}
	UW_UnitVariantSelectionMenu* const VariantSelectionMenu = CreateWidget<UW_UnitVariantSelectionMenu>(
		this, M_UnitVariantSelectionMenuClass);
	if (not IsValid(VariantSelectionMenu))
	{
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::TryShowUnitVariantSelection - Failed to create the unit variant selection.");
		return false;
	}
	VariantSelectionMenu->AddToViewport();
	M_UnitVariantSelectionMenu = VariantSelectionMenu;
	VariantSelectionMenu->InitVariantSelection(this, M_SelectedFaction, M_VariantSelectionUnits, M_VariantDataAsset,
	                                           LoadSavedVariantSelections());
	InitInputModeForWidget(VariantSelectionMenu);
	return true;
}

TMap<FTrainingOption, EUnitVariant> AFactionPlayerController::LoadSavedVariantSelections() const
{
	TMap<FTrainingOption, EUnitVariant> SavedSelections;
	if (GetUsesLobbyProfile())
	{
		for (const FUnitVariantSelection& Selection : RTSLobbyProfile::Get().Variants)
		{
			SavedSelections.Add(Selection.Unit, Selection.Variant);
		}
		return SavedSelections;
	}
	const USavePlayerProfile* PlayerProfile = FRTS_Profile::LoadPlayerProfile();
	if (not IsValid(PlayerProfile) || not GetIsValidVariantDataAsset())
	{
		return SavedSelections;
	}
	for (const FUnitVariantSelection& Selection : PlayerProfile->M_UnitVariantSelections)
	{
		// A saved variant the asset no longer implements is shown as Base, as a mission would spawn it.
		const FTrainingOption SpawnerKey = UPlayerUnitVariantManager::GetSpawnerKey(Selection.Unit);
		if (M_VariantDataAsset->GetIsVariantImplemented(SpawnerKey, Selection.Variant))
		{
			SavedSelections.Add(SpawnerKey, Selection.Variant);
		}
	}
	return SavedSelections;
}

bool AFactionPlayerController::GetUsesLobbyProfile() const
{
	const URTSGameInstance* GameInstance = Cast<URTSGameInstance>(GetGameInstance());
	return IsValid(GameInstance) && GameInstance->GetHasActiveSkirmishMatch();
}

TArray<FTrainingOption> AFactionPlayerController::GetFactionUnitsFromTrainingLayout(const ERTSFaction Faction)
{
	TArray<FTrainingOption> FactionUnits;
	const UTrainingLayoutDataAsset* TrainingLayout = UTrainingLayoutSettings::Get()->LoadTrainingLayout();
	const FTrainingLayoutFaction* FactionLayout = IsValid(TrainingLayout)
		                                              ? TrainingLayout->FactionLayouts.Find(Faction)
		                                              : nullptr;
	if (not FactionLayout)
	{
		return FactionUnits;
	}
	for (const TPair<ENomadicSubtype, FTrainingLayoutBuilding>& BuildingLayout : FactionLayout->Buildings)
	{
		for (const FTrainingLayoutSubSection& SubSection : BuildingLayout.Value.SubSections)
		{
			for (const FTrainingLayoutSlot& LayoutSlot : SubSection.Slots)
			{
				const FTrainingOption Unit = LayoutSlot.ToTrainingOption();
				if (not Unit.IsNone())
				{
					FactionUnits.AddUnique(Unit);
				}
			}
		}
	}
	return FactionUnits;
}

void AFactionPlayerController::RestoreBaseVariantsInSpawner()
{
	if (not GetIsValidRTSAsyncSpawner() || not GetIsValidVariantDataAsset())
	{
		return;
	}
	for (const FTrainingOption& Unit : M_VariantSelectionUnits)
	{
		(void)M_RTSAsyncSpawner->SetPlayerUnitVariant(*M_VariantDataAsset,
		                                              UPlayerUnitVariantManager::GetSpawnerKey(Unit),
		                                              EUnitVariant::Base);
	}
}

void AFactionPlayerController::CloseUnitVariantSelection()
{
	if (not GetIsValidUnitVariantSelectionMenu())
	{
		return;
	}
	M_UnitVariantSelectionMenu->RemoveFromParent();
	M_UnitVariantSelectionMenu.Reset();
}

void AFactionPlayerController::HandleFactionDifficultyChosen(
	const int32 DifficultyPercentage,
	const ERTSGameDifficulty SelectedDifficulty)
{
	URTSGameInstance* RTSGameInstance = GetRTSGameInstance();
	if (RTSGameInstance == nullptr)
	{
		return;
	}

	if (not EnsurePreGameLaunchRequest(RTSGameInstance))
	{
		return;
	}

	M_SelectedGameDifficulty.DifficultyPercentage = DifficultyPercentage;
	M_SelectedGameDifficulty.DifficultyLevel = SelectedDifficulty;
	M_SelectedGameDifficulty.bIsInitialized = true;
	RTSGameInstance->SetSelectedGameDifficulty(M_SelectedGameDifficulty);

	if (GetIsValidFactionDifficultyPicker())
	{
		M_FactionDifficultyPicker->RemoveFromParent();
		M_FactionDifficultyPicker.Reset();
	}

	ContinueAfterFactionDifficultySelected(RTSGameInstance);
}

void AFactionPlayerController::HandleWorldGenerationBackRequested()
{
	if (GetIsValidFactionWorldGenerationSettings())
	{
		M_FactionWorldGenerationSettings->RemoveFromParent();
		M_FactionWorldGenerationSettings.Reset();
	}

	InitFactionDifficultyPicker();
	InitInputModeForWidget(M_FactionDifficultyPicker.Get());
}

void AFactionPlayerController::HandleWorldGenerationSettingsGenerated(const FCampaignGenerationSettings& Settings)
{
	if (M_SelectedFaction == ERTSFaction::NotInitialised)
	{
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::HandleWorldGenerationSettingsGenerated - Faction was not selected."
		);
		return;
	}

	if (not M_SelectedGameDifficulty.bIsInitialized)
	{
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::HandleWorldGenerationSettingsGenerated - Difficulty was not selected."
		);
		return;
	}

	URTSGameInstance* RTSGameInstance = GetRTSGameInstance();
	if (RTSGameInstance == nullptr)
	{
		return;
	}

	if (not EnsurePreGameLaunchRequest(RTSGameInstance))
	{
		return;
	}

	const FRTSPreGameLaunchRequest LaunchRequest = RTSGameInstance->GetPreGameLaunchRequest();
	if (LaunchRequest.SetupFlow != ERTSPreGameSetupFlow::FactionAndDifficultyLoadCampaign)
	{
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::HandleWorldGenerationSettingsGenerated - The launch request was not a campaign flow."
		);
		return;
	}

	RTSGameInstance->SetCampaignGenerationSettings(Settings);
	RTSGameInstance->SetPlayerChosenFaction(M_SelectedFaction);
	RTSGameInstance->SetSelectedGameDifficulty(M_SelectedGameDifficulty);

	if (GetIsValidFactionWorldGenerationSettings())
	{
		M_FactionWorldGenerationSettings->RemoveFromParent();
		M_FactionWorldGenerationSettings.Reset();
	}

	LoadPreGameLaunchDestination(RTSGameInstance);
}

void AFactionPlayerController::HandleAnnouncementFinished()
{
	// The announcement can end after the player moved on to the variant or commander screen.
	if (not M_FactionSelectionMenu.IsValid())
	{
		return;
	}

	M_FactionSelectionMenu->HandleAnnouncementFinished();
}

void AFactionPlayerController::HandleFactionPopupAccepted()
{
	if (not GetIsValidFactionPopup())
	{
		return;
	}

	M_FactionPopup->RemoveFromParent();
	M_FactionPopup.Reset();

	InitFactionSelectionMenu();
	InitInputModeForWidget(M_FactionSelectionMenu.Get());
}

bool AFactionPlayerController::TryContinueAsShieldRails()
{
	URTSGameInstance* RTSGameInstance = GetRTSGameInstance();
	if (RTSGameInstance == nullptr ||
		RTSGameInstance->GetPreGameLaunchRequest().SetupFlow != ERTSPreGameSetupFlow::FactionAndDifficulty)
	{
		return false;
	}
	const FSkirmishMatchSetup& Setup = RTSGameInstance->GetSkirmishMatchSetup();
	const int32 HumanSlot = Setup.GetHumanSlotIndex();
	if (not Setup.Slots.IsValidIndex(HumanSlot) || not Setup.Slots[HumanSlot].bHumanUsesShieldRails)
	{
		return false;
	}
	// What asks for the player's faction elsewhere only knows German ones; the lobby slot decides about the base.
	M_SelectedFaction = ERTSFaction::GerStrikeDivision;
	RTSGameInstance->SetPlayerChosenFaction(M_SelectedFaction);
	RTSGameInstance->SetPlayerCommander(ERTSCommander::NoCommander);
	ShowFactionDifficultyPicker();
	return true;
}

void AFactionPlayerController::InitFactionPopup()
{
	if (not GetIsValidFactionPopupClass())
	{
		InitFactionSelectionMenu();
		InitInputModeForWidget(M_FactionSelectionMenu.Get());
		return;
	}

	UW_FactionPopup* FactionPopup = CreateWidget<UW_FactionPopup>(this, M_FactionPopupClass);
	if (not IsValid(FactionPopup))
	{
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::InitFactionPopup - Failed to create faction popup widget."
		);
		InitFactionSelectionMenu();
		InitInputModeForWidget(M_FactionSelectionMenu.Get());
		return;
	}

	FactionPopup->AddToViewport();
	FactionPopup->OnPopupAccepted.AddUniqueDynamic(this, &AFactionPlayerController::HandleFactionPopupAccepted);
	M_FactionPopup = FactionPopup;

	InitInputModeForWidget(FactionPopup);
}

void AFactionPlayerController::InitFactionSelectionMenu()
{
	if (not GetIsValidFactionSelectionMenuClass())
	{
		return;
	}

	UW_FactionSelectionMenu* FactionSelectionMenu = CreateWidget<UW_FactionSelectionMenu>(
		this,
		M_FactionSelectionMenuClass
	);
	if (not IsValid(FactionSelectionMenu))
	{
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::InitFactionSelectionMenu - Failed to create faction selection menu widget."
		);
		return;
	}

	FactionSelectionMenu->AddToViewport();
	FactionSelectionMenu->SetFactionPlayerController(this);
	M_FactionSelectionMenu = FactionSelectionMenu;
}

void AFactionPlayerController::InitFactionDifficultyPicker()
{
	if (not GetIsValidFactionDifficultyPickerClass())
	{
		return;
	}

	UW_FactionDifficultyPicker* FactionDifficultyPicker = CreateWidget<UW_FactionDifficultyPicker>(
		this,
		M_FactionDifficultyPickerClass
	);
	if (not IsValid(FactionDifficultyPicker))
	{
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::InitFactionDifficultyPicker - Failed to create faction difficulty picker widget."
		);
		return;
	}

	FactionDifficultyPicker->AddToViewport();
	FactionDifficultyPicker->SetFactionPlayerController(this);
	M_FactionDifficultyPicker = FactionDifficultyPicker;
}

void AFactionPlayerController::InitFactionWorldGenerationSettings()
{
	if (not GetIsValidFactionWorldGenerationSettingsClass())
	{
		return;
	}

	UW_FactionWorldGenerationSettings* WorldGenerationSettings = CreateWidget<UW_FactionWorldGenerationSettings>(
		this,
		M_FactionWorldGenerationSettingsClass
	);
	if (not IsValid(WorldGenerationSettings))
	{
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::InitFactionWorldGenerationSettings - Failed to create world generation settings widget."
		);
		return;
	}

	WorldGenerationSettings->AddToViewport();
	WorldGenerationSettings->SetFactionPlayerController(this);
	M_FactionWorldGenerationSettings = WorldGenerationSettings;
}

void AFactionPlayerController::ShowFactionWorldGenerationSettings()
{
	InitFactionWorldGenerationSettings();
	if (not GetIsValidFactionWorldGenerationSettings())
	{
		return;
	}

	M_FactionWorldGenerationSettings->SetDifficultyText(M_SelectedGameDifficulty.DifficultyLevel);
	InitInputModeForWidget(M_FactionWorldGenerationSettings.Get());
}

void AFactionPlayerController::BeginPlay_InitMusic()
{
	const URTSGameInstance* RTSGameInstance = GetRTSGameInstance();
	if (RTSGameInstance == nullptr)
	{
		return;
	}
	URTSMusicManager* MusicManager = RTSGameInstance->GetMusicManager();
	if (not IsValid(MusicManager))
	{
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::BeginPlay_InitMusic - The game instance has no music manager.");
		return;
	}
	MusicManager->SetupMusicManagerForNewWorld(this, ERTSMusicType::MainTheme);
}

void AFactionPlayerController::PlayMenuMusic(const ERTSMusicType MusicType) const
{
	const URTSGameInstance* RTSGameInstance = GetRTSGameInstance();
	if (RTSGameInstance == nullptr)
	{
		return;
	}
	URTSMusicManager* MusicManager = RTSGameInstance->GetMusicManager();
	if (not IsValid(MusicManager))
	{
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::PlayMenuMusic - The game instance has no music manager.");
		return;
	}
	constexpr bool bFadeOutCurrentTrack = true;
	MusicManager->PlayNewMusicTracks(MusicType, bFadeOutCurrentTrack);
}

URTSGameInstance* AFactionPlayerController::GetRTSGameInstance() const
{
	URTSGameInstance* RTSGameInstance = Cast<URTSGameInstance>(GetGameInstance());
	if (IsValid(RTSGameInstance))
	{
		return RTSGameInstance;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"RTSGameInstance",
		"GetRTSGameInstance",
		this
	);
	return nullptr;
}

bool AFactionPlayerController::EnsurePreGameLaunchRequest(URTSGameInstance* RTSGameInstance) const
{
	if (not IsValid(RTSGameInstance))
	{
		return false;
	}

	if (RTSGameInstance->GetPreGameLaunchRequest().GetIsValid())
	{
		return true;
	}

	if (M_CampaignWorld.IsNull())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_CampaignWorld",
			"EnsurePreGameLaunchRequest",
			this
		);
		return false;
	}

	RTSGameInstance->SetPreGameLaunchRequest(
		ERTSPreGameSetupFlow::FactionAndDifficultyLoadCampaign,
		M_CampaignWorld
	);
	return RTSGameInstance->GetPreGameLaunchRequest().GetIsValid();
}

void AFactionPlayerController::ContinueAfterFactionDifficultySelected(URTSGameInstance* RTSGameInstance)
{
	if (not IsValid(RTSGameInstance))
	{
		return;
	}

	const FRTSPreGameLaunchRequest LaunchRequest = RTSGameInstance->GetPreGameLaunchRequest();
	switch (LaunchRequest.SetupFlow)
	{
	case ERTSPreGameSetupFlow::FactionAndDifficulty:
		LoadPreGameLaunchDestination(RTSGameInstance);
		return;
	case ERTSPreGameSetupFlow::FactionAndDifficultyLoadCampaign:
		ShowFactionWorldGenerationSettings();
		return;
	case ERTSPreGameSetupFlow::NotInitialised:
	default:
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::ContinueAfterFactionDifficultySelected - Setup flow was not initialized."
		);
	}
}

void AFactionPlayerController::LoadPreGameLaunchDestination(URTSGameInstance* RTSGameInstance)
{
	if (not IsValid(RTSGameInstance))
	{
		return;
	}

	const FRTSPreGameLaunchRequest LaunchRequest = RTSGameInstance->GetPreGameLaunchRequest();
	if (not LaunchRequest.GetIsValid())
	{
		RTSFunctionLibrary::ReportError(
			"AFactionPlayerController::LoadPreGameLaunchDestination - Launch request was not initialized."
		);
		return;
	}

	const TSoftObjectPtr<UWorld> DestinationMap = LaunchRequest.DestinationMap;
	RTSGameInstance->ResetPreGameLaunchRequest();
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, DestinationMap);
}

void AFactionPlayerController::BeginPlay_InitFactionBanners()
{
	M_FactionBanners.Reset();

	TArray<AActor*> FoundBannerActors;
	UGameplayStatics::GetAllActorsOfClass(this, AFactionBanner::StaticClass(), FoundBannerActors);

	for (AActor* FoundBannerActor : FoundBannerActors)
	{
		AFactionBanner* FactionBanner = Cast<AFactionBanner>(FoundBannerActor);
		if (not IsValid(FactionBanner))
		{
			continue;
		}

		M_FactionBanners.Add(FactionBanner);
	}
}

void AFactionPlayerController::NotifyFactionBannersOfFactionChange()
{
	for (int32 BannerIndex = M_FactionBanners.Num() - 1; BannerIndex >= 0; --BannerIndex)
	{
		if (not M_FactionBanners.IsValidIndex(BannerIndex))
		{
			continue;
		}

		AFactionBanner* FactionBanner = M_FactionBanners[BannerIndex].Get();
		if (not IsValid(FactionBanner))
		{
			M_FactionBanners.RemoveAt(BannerIndex);
			continue;
		}

		FactionBanner->ShowFaction(M_SelectedFaction);
	}
}

void AFactionPlayerController::InitPreviewReferences()
{
	AActor* FoundPreviewActor = UGameplayStatics::GetActorOfClass(this, AFactionUnitPreview::StaticClass());
	if (not IsValid(FoundPreviewActor))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_FactionUnitPreview",
			"InitPreviewReferences",
			this
		);
	}
	else
	{
		M_FactionUnitPreview = Cast<AFactionUnitPreview>(FoundPreviewActor);
	}

	AActor* FoundSpawnerActor = UGameplayStatics::GetActorOfClass(this, ARTSAsyncSpawner::StaticClass());
	if (not IsValid(FoundSpawnerActor))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_RTSAsyncSpawner",
			"InitPreviewReferences",
			this
		);
	}
	else
	{
		M_RTSAsyncSpawner = Cast<ARTSAsyncSpawner>(FoundSpawnerActor);
	}
}

void AFactionPlayerController::InitInputModeForWidget(UUserWidget* WidgetToFocus)
{
	if (not IsValid(WidgetToFocus))
	{
		return;
	}

	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(WidgetToFocus->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);

	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
	SetIgnoreLookInput(true);
	SetIgnoreMoveInput(true);
}

void AFactionPlayerController::HandlePreviewSpawned(
	const FTrainingOption& TrainingOption,
	AActor* SpawnedActor,
	const int32 SpawnRequestId)
{
	(void)TrainingOption;

	if (not IsValid(SpawnedActor))
	{
		return;
	}

	if (SpawnRequestId != M_LatestPreviewSpawnId)
	{
		// A newer preview was requested (or the preview cleared) while this one was loading.
		FactionPlayerControllerPreview::DestroyPreviewActor(SpawnedActor);
		return;
	}

	SpawnedActor->SetActorRotation(M_PreviewSpawnRotation);
	M_CurrentPreviewActor = SpawnedActor;
	M_CurrentPreviewActorType = EPreviewActorType::None;
	M_NextPreviewAction = EPreviewActionType::None;

	if (ATankMaster* TankMaster = Cast<ATankMaster>(SpawnedActor))
	{
		M_CurrentPreviewActorType = EPreviewActorType::Tank;

		ICommands* CommandsInterface = Cast<ICommands>(TankMaster);
		if (CommandsInterface == nullptr)
		{
			M_CurrentCommandsInterface.SetObject(nullptr);
			M_CurrentCommandsInterface.SetInterface(nullptr);
			return;
		}

		M_CurrentCommandsInterface.SetObject(TankMaster);
		M_CurrentCommandsInterface.SetInterface(CommandsInterface);
		SetupTankPreviewActions();
		return;
	}

	if (ASquadController* SquadController = Cast<ASquadController>(SpawnedActor))
	{
		M_CurrentPreviewActorType = EPreviewActorType::Squad;

		ICommands* CommandsInterface = Cast<ICommands>(SquadController);
		if (CommandsInterface == nullptr)
		{
			M_CurrentCommandsInterface.SetObject(nullptr);
			M_CurrentCommandsInterface.SetInterface(nullptr);
			return;
		}

		M_CurrentCommandsInterface.SetObject(SquadController);
		M_CurrentCommandsInterface.SetInterface(CommandsInterface);
		SetupSquadPreviewActions();
		return;
	}

	if (AAircraftMaster* AircraftMaster = Cast<AAircraftMaster>(SpawnedActor))
	{
		M_CurrentPreviewActorType = EPreviewActorType::Aircraft;
		M_CurrentCommandsInterface.SetObject(nullptr);
		M_CurrentCommandsInterface.SetInterface(nullptr);
		AircraftMaster->SetPreviewTakeOffHeight(M_UnitPreviewActions.ZTakeOffOffset);
		SetupAircraftPreviewActions();
		return;
	}

	M_CurrentCommandsInterface.SetObject(nullptr);
	M_CurrentCommandsInterface.SetInterface(nullptr);
}

void AFactionPlayerController::ResetPreviewGeneralActionTimer()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	World->GetTimerManager().ClearTimer(M_PreviewGeneralActionTimerHandle);

	const float MinDelay = M_UnitPreviewActions.MinTimeTillGeneralAction;
	const float MaxDelay = M_UnitPreviewActions.MaxTimeTillGeneralAction;
	const float NextDelay = FMath::FRandRange(MinDelay, MaxDelay);

	FTimerDelegate PreviewActionDelegate;
	TWeakObjectPtr<AFactionPlayerController> WeakThis(this);
	PreviewActionDelegate.BindLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		WeakThis->HandlePreviewGeneralActionTimer();
	});

	World->GetTimerManager().SetTimer(M_PreviewGeneralActionTimerHandle, PreviewActionDelegate, NextDelay, false);
}

void AFactionPlayerController::HandlePreviewGeneralActionTimer()
{
	if (M_CurrentPreviewActorType == EPreviewActorType::Tank)
	{
		HandleTankPreviewAction();
		return;
	}

	if (M_CurrentPreviewActorType == EPreviewActorType::Squad)
	{
		HandleSquadPreviewAction();
		return;
	}

	if (M_CurrentPreviewActorType == EPreviewActorType::Aircraft)
	{
		HandleAircraftPreviewTakeOffAction();
	}
}

void AFactionPlayerController::HandlePreviewAircraftComeDownTimer()
{
	AActor* CurrentPreviewActor = M_CurrentPreviewActor.Get();
	AAircraftMaster* AircraftMaster = Cast<AAircraftMaster>(CurrentPreviewActor);
	if (not IsValid(AircraftMaster))
	{
		return;
	}

	AircraftMaster->StartVerticalLanding_Preview();
	ResetPreviewGeneralActionTimer();
}

void AFactionPlayerController::SetupTankPreviewActions()
{
	if (not GetIsValidCurrentCommandsInterface())
	{
		return;
	}

	if (not GetHasGroundAttackLocations())
	{
		return;
	}

	M_NextPreviewAction = GetRandomPreviewAction(EPreviewActionType::Rotate, EPreviewActionType::Attack);
	ResetPreviewGeneralActionTimer();
}

void AFactionPlayerController::SetupSquadPreviewActions()
{
	if (not GetIsValidCurrentCommandsInterface())
	{
		return;
	}

	if (not GetHasGroundAttackLocations() || not GetHasSquadMovementLocations())
	{
		return;
	}

	M_NextPreviewAction = GetRandomPreviewAction(EPreviewActionType::Move, EPreviewActionType::Attack);
	ResetPreviewGeneralActionTimer();
}

void AFactionPlayerController::SetupAircraftPreviewActions()
{
	M_NextPreviewAction = EPreviewActionType::TakeOff;
	ResetPreviewGeneralActionTimer();
}

void AFactionPlayerController::HandleTankPreviewAction()
{
	if (M_NextPreviewAction == EPreviewActionType::Rotate)
	{
		HandleTankPreviewRotateAction();
		FlipTankAction();
		ResetPreviewGeneralActionTimer();
		return;
	}

	if (M_NextPreviewAction == EPreviewActionType::Attack)
	{
		HandleTankPreviewAttackAction();
		FlipTankAction();
		ResetPreviewGeneralActionTimer();
	}
}

void AFactionPlayerController::HandleSquadPreviewAction()
{
	if (M_NextPreviewAction == EPreviewActionType::Move)
	{
		HandleSquadPreviewMoveAction();
		FlipSquadAction();
		ResetPreviewGeneralActionTimer();
		return;
	}

	if (M_NextPreviewAction == EPreviewActionType::Attack)
	{
		HandleSquadPreviewAttackAction();
		FlipSquadAction();
		ResetPreviewGeneralActionTimer();
	}
}

void AFactionPlayerController::HandleAircraftPreviewTakeOffAction()
{
	AActor* CurrentPreviewActor = M_CurrentPreviewActor.Get();
	AAircraftMaster* AircraftMaster = Cast<AAircraftMaster>(CurrentPreviewActor);
	if (not IsValid(AircraftMaster))
	{
		return;
	}

	AircraftMaster->TakeOffFromGroundOrOwner();

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	const float TimeTillComeDown = M_UnitPreviewActions.TimeTillOrderAircraftComeDown;
	FTimerDelegate AircraftComeDownDelegate;
	TWeakObjectPtr<AFactionPlayerController> WeakThis(this);
	AircraftComeDownDelegate.BindLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		WeakThis->HandlePreviewAircraftComeDownTimer();
	});

	World->GetTimerManager().ClearTimer(M_PreviewAircraftComeDownTimerHandle);
	World->GetTimerManager().SetTimer(M_PreviewAircraftComeDownTimerHandle, AircraftComeDownDelegate, TimeTillComeDown, false);
}

void AFactionPlayerController::HandleTankPreviewAttackAction()
{
	if (not GetIsValidCurrentCommandsInterface())
	{
		return;
	}

	if (not GetHasGroundAttackLocations())
	{
		return;
	}

	ICommands* CommandsInterface = M_CurrentCommandsInterface.GetInterface();
	if (CommandsInterface == nullptr)
	{
		return;
	}

	const FVector AttackLocation = GetRandomGroundAttackLocation();
	const bool bSetUnitToIdle = true;
	CommandsInterface->AttackGround(AttackLocation, bSetUnitToIdle);
}

void AFactionPlayerController::HandleTankPreviewRotateAction()
{
	if (not GetIsValidCurrentCommandsInterface())
	{
		return;
	}

	ICommands* CommandsInterface = M_CurrentCommandsInterface.GetInterface();
	if (CommandsInterface == nullptr)
	{
		return;
	}

	const FRotator Rotation = GetRandomTankPreviewRotation();
	const bool bSetUnitToIdle = true;
	CommandsInterface->RotateTowards(Rotation, bSetUnitToIdle);
}

void AFactionPlayerController::HandleSquadPreviewAttackAction()
{
	if (not GetIsValidCurrentCommandsInterface())
	{
		return;
	}

	if (not GetHasGroundAttackLocations())
	{
		return;
	}

	ICommands* CommandsInterface = M_CurrentCommandsInterface.GetInterface();
	if (CommandsInterface == nullptr)
	{
		return;
	}

	const FVector AttackLocation = GetRandomGroundAttackLocation();
	const bool bSetUnitToIdle = true;
	CommandsInterface->AttackGround(AttackLocation, bSetUnitToIdle);
}

void AFactionPlayerController::HandleSquadPreviewMoveAction()
{
	if (not GetIsValidCurrentCommandsInterface())
	{
		return;
	}

	if (not GetHasSquadMovementLocations())
	{
		return;
	}

	ICommands* CommandsInterface = M_CurrentCommandsInterface.GetInterface();
	if (CommandsInterface == nullptr)
	{
		return;
	}

	const FVector MoveLocation = GetRandomSquadMovementLocation();
	const bool bSetUnitToIdle = true;
	CommandsInterface->MoveToLocation(MoveLocation, bSetUnitToIdle, FRotator::ZeroRotator);
}

void AFactionPlayerController::FlipTankAction()
{
	if (M_NextPreviewAction == EPreviewActionType::Rotate)
	{
		M_NextPreviewAction = EPreviewActionType::Attack;
		return;
	}

	M_NextPreviewAction = EPreviewActionType::Rotate;
}

void AFactionPlayerController::FlipSquadAction()
{
	if (M_NextPreviewAction == EPreviewActionType::Move)
	{
		M_NextPreviewAction = EPreviewActionType::Attack;
		return;
	}

	M_NextPreviewAction = EPreviewActionType::Move;
}

FVector AFactionPlayerController::GetRandomSquadMovementLocation() const
{
	const int32 LocationCount = M_UnitPreviewActions.SquadMovementLocations.Num();
	if (LocationCount == 0)
	{
		return FVector::ZeroVector;
	}

	const int32 FirstIndex = 0;
	const int32 LastIndex = LocationCount - 1;
	const int32 RandomIndex = FMath::RandRange(FirstIndex, LastIndex);
	return M_UnitPreviewActions.SquadMovementLocations[RandomIndex];
}

FRotator AFactionPlayerController::GetRandomTankPreviewRotation() const
{
	if (not GetIsValidCurrentPreviewActor())
	{
		return FRotator::ZeroRotator;
	}

	const AActor* PreviewActor = M_CurrentPreviewActor.Get();
	const FVector PreviewLocation = PreviewActor->GetActorLocation();
	const FRotator CurrentRotation = PreviewActor->GetActorRotation();
	const float RandomYawOffset = FMath::FRandRange(
		M_UnitPreviewActions.MinYawOffsetForRotation,
		M_UnitPreviewActions.MaxYawOffsetForRotation
	);
	const float PreviewForwardDistance = 600.0f;
	const FRotator TargetRotationWithOffset(
		0.0f,
		CurrentRotation.Yaw + RandomYawOffset,
		0.0f
	);
	const FVector RotationTargetLocation =
		PreviewLocation + (TargetRotationWithOffset.Vector() * PreviewForwardDistance);
	return (RotationTargetLocation - PreviewLocation).Rotation();
}

EPreviewActionType AFactionPlayerController::GetRandomPreviewAction(
	const EPreviewActionType FirstAction,
	const EPreviewActionType SecondAction) const
{
	const bool bUseFirstAction = FMath::RandBool();
	if (bUseFirstAction)
	{
		return FirstAction;
	}

	return SecondAction;
}

bool AFactionPlayerController::GetIsValidCurrentCommandsInterface() const
{
	if (M_CurrentCommandsInterface.GetObject() != nullptr && M_CurrentCommandsInterface.GetInterface() != nullptr)
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_CurrentCommandsInterface",
		"GetIsValidCurrentCommandsInterface",
		this
	);
	return false;
}

bool AFactionPlayerController::GetIsValidCurrentPreviewActor() const
{
	if (M_CurrentPreviewActor.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_CurrentPreviewActor",
		"GetIsValidCurrentPreviewActor",
		this
	);
	return false;
}

bool AFactionPlayerController::GetHasGroundAttackLocations() const
{
	if (M_UnitPreviewActions.GroundAttackLocations.Num() > 0)
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_UnitPreviewActions.GroundAttackLocations",
		"GetHasGroundAttackLocations",
		this
	);
	return false;
}

bool AFactionPlayerController::GetHasSquadMovementLocations() const
{
	if (M_UnitPreviewActions.SquadMovementLocations.Num() > 0)
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_UnitPreviewActions.SquadMovementLocations",
		"GetHasSquadMovementLocations",
		this
	);
	return false;
}

FVector AFactionPlayerController::GetRandomGroundAttackLocation() const
{
	const int32 LocationCount = M_UnitPreviewActions.GroundAttackLocations.Num();
	if (LocationCount == 0)
	{
		return FVector::ZeroVector;
	}

	const int32 FirstIndex = 0;
	const int32 LastIndex = LocationCount - 1;
	const int32 RandomIndex = FMath::RandRange(FirstIndex, LastIndex);
	return M_UnitPreviewActions.GroundAttackLocations[RandomIndex];
}

void AFactionPlayerController::ClearCurrentPreview()
{
	UWorld* World = GetWorld();
	if (IsValid(World))
	{
		World->GetTimerManager().ClearTimer(M_PreviewGeneralActionTimerHandle);
		World->GetTimerManager().ClearTimer(M_PreviewAircraftComeDownTimerHandle);
	}

	// Spawns still loading would otherwise land next to the next preview.
	++M_LatestPreviewSpawnId;
	FactionPlayerControllerPreview::DestroyPreviewActor(M_CurrentPreviewActor.Get());

	M_CurrentPreviewActor.Reset();
	M_CurrentCommandsInterface.SetObject(nullptr);
	M_CurrentCommandsInterface.SetInterface(nullptr);
	M_CurrentPreviewActorType = EPreviewActorType::None;
	M_NextPreviewAction = EPreviewActionType::None;
}

bool AFactionPlayerController::GetIsValidAnnouncementAudioComponent() const
{
	if (not IsValid(M_AnnouncementAudioComponent))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_AnnouncementAudioComponent",
			"GetIsValidAnnouncementAudioComponent",
			this
		);
		return false;
	}

	return true;
}

bool AFactionPlayerController::GetIsValidFactionPopupClass() const
{
	if (M_FactionPopupClass == nullptr)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_FactionPopupClass",
			"GetIsValidFactionPopupClass",
			this
		);
		return false;
	}

	return true;
}

bool AFactionPlayerController::GetIsValidFactionPopup() const
{
	if (not M_FactionPopup.IsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_FactionPopup",
			"GetIsValidFactionPopup",
			this
		);
		return false;
	}

	return true;
}

bool AFactionPlayerController::GetIsValidFactionSelectionMenuClass() const
{
	if (M_FactionSelectionMenuClass == nullptr)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_FactionSelectionMenuClass",
			"GetIsValidFactionSelectionMenuClass",
			this
		);
		return false;
	}

	return true;
}

bool AFactionPlayerController::GetIsValidFactionSelectionMenu() const
{
	if (not M_FactionSelectionMenu.IsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_FactionSelectionMenu",
			"GetIsValidFactionSelectionMenu",
			this
		);
		return false;
	}

	return true;
}

bool AFactionPlayerController::GetIsValidFactionDifficultyPickerClass() const
{
	if (M_FactionDifficultyPickerClass == nullptr)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_FactionDifficultyPickerClass",
			"GetIsValidFactionDifficultyPickerClass",
			this
		);
		return false;
	}

	return true;
}

bool AFactionPlayerController::GetIsValidFactionDifficultyPicker() const
{
	if (not M_FactionDifficultyPicker.IsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_FactionDifficultyPicker",
			"GetIsValidFactionDifficultyPicker",
			this
		);
		return false;
	}

	return true;
}

bool AFactionPlayerController::GetIsValidFactionWorldGenerationSettingsClass() const
{
	if (M_FactionWorldGenerationSettingsClass == nullptr)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_FactionWorldGenerationSettingsClass",
			"GetIsValidFactionWorldGenerationSettingsClass",
			this
		);
		return false;
	}

	return true;
}

bool AFactionPlayerController::GetIsValidFactionWorldGenerationSettings() const
{
	if (not M_FactionWorldGenerationSettings.IsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_FactionWorldGenerationSettings",
			"GetIsValidFactionWorldGenerationSettings",
			this
		);
		return false;
	}

	return true;
}

bool AFactionPlayerController::GetIsValidUnitVariantSelectionMenuClass() const
{
	if (IsValid(M_UnitVariantSelectionMenuClass))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_UnitVariantSelectionMenuClass",
	                                                      "GetIsValidUnitVariantSelectionMenuClass", this);
	return false;
}

bool AFactionPlayerController::GetIsValidUnitVariantSelectionMenu() const
{
	if (M_UnitVariantSelectionMenu.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_UnitVariantSelectionMenu",
	                                                      "GetIsValidUnitVariantSelectionMenu", this);
	return false;
}

bool AFactionPlayerController::GetIsValidCommanderSelectionMenuClass() const
{
	if (IsValid(M_CommanderSelectionMenuClass))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_CommanderSelectionMenuClass",
	                                                      "GetIsValidCommanderSelectionMenuClass", this);
	return false;
}

bool AFactionPlayerController::GetIsValidCommanderSelectionMenu() const
{
	if (M_CommanderSelectionMenu.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_CommanderSelectionMenu",
	                                                      "GetIsValidCommanderSelectionMenu", this);
	return false;
}

bool AFactionPlayerController::GetIsValidVariantDataAsset() const
{
	if (IsValid(M_VariantDataAsset))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_VariantDataAsset", "GetIsValidVariantDataAsset",
	                                                      this);
	return false;
}

bool AFactionPlayerController::GetIsValidFactionUnitPreview() const
{
	if (not M_FactionUnitPreview.IsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_FactionUnitPreview",
			"GetIsValidFactionUnitPreview",
			this
		);
		return false;
	}

	return true;
}

bool AFactionPlayerController::GetIsValidRTSAsyncSpawner() const
{
	if (not M_RTSAsyncSpawner.IsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"M_RTSAsyncSpawner",
			"GetIsValidRTSAsyncSpawner",
			this
		);
		return false;
	}

	return true;
}
