#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"

namespace RTSGuestCamera
{
	/**
	 * The controller Blueprint rotates the view (middle mouse) through a camera variable of its own. It fills that
	 * one from the possessed pawn, which a guest never has.
	 */
	static void ShareWithBlueprint(ACPPController& Viewer, ACameraPawn& Camera)
	{
		const auto* const Variable = FindFProperty<FObjectProperty>(Viewer.GetClass(), TEXT("Var_CameraPawnRef"));
		if (not Variable || not Camera.IsA(Variable->PropertyClass))
		{
			RTSFunctionLibrary::ReportError("The player controller Blueprint has no Var_CameraPawnRef for the guest's camera.");
			return;
		}
		Variable->SetObjectPropertyValue_InContainer(&Viewer, &Camera);
	}

	// RestartPlayer is deliberately disabled for the remote seat. Its view belongs to this process.
	static void Bind(ACPPController& Viewer, const FVector& Position)
	{
		auto* World = Viewer.GetWorld();
		if (not World || not Viewer.IsLocalController() || World->GetNetMode() != NM_Client)
		{
			return;
		}
		auto* Camera = Viewer.GetCameraPawn();
		if (not IsValid(Camera) || Camera->GetIsReplicated())
		{
			const auto* Defaults = World->GetWorldSettings()->DefaultGameMode.GetDefaultObject();
			UClass* CameraClass = Defaults ? Defaults->DefaultPawnClass.Get() : nullptr;
			if (not CameraClass || not CameraClass->IsChildOf(ACameraPawn::StaticClass()))
			{
				CameraClass = LoadClass<ACameraPawn>(nullptr, TEXT("/Game/RTS_Survival/Blueprints/Player/RTS_BP_CameraPawn.RTS_BP_CameraPawn_C"));
			}
			FActorSpawnParameters Params;
			Params.Owner = &Viewer;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Camera = CameraClass ? World->SpawnActor<ACameraPawn>(CameraClass, Position, FRotator::ZeroRotator, Params) : nullptr;
		}
		auto* Arm = IsValid(Camera) ? Camera->FindComponentByClass<USpringArmComponent>() : nullptr;
		auto* Movement = Viewer.GetValidPlayerCameraController();
		if (not IsValid(Arm) || not IsValid(Movement))
		{
			RTSFunctionLibrary::ReportError("Guest camera requires a camera pawn, spring arm and movement controller.");
			return;
		}
		Camera->SetReplicates(false);
		Viewer.CameraRef = Camera;
		Viewer.SpringarmRef = Arm;
		ShareWithBlueprint(Viewer, *Camera);
		Movement->InitPlayerCameraController(Camera, Arm);
		Viewer.bAutoManageActiveCameraTarget = false;
		Viewer.SetViewTarget(Camera);
	}
}

void ACPPController::InitPlayerController(
	UMainGameUI* NewMainGameUI,
	ARTSAsyncSpawner* NewRTSAsyncSpawner,
	const FVector& SpawnCenter, const TMap<ETechnology,
	                                       TSoftClassPtr<UTechnologyEffect>> Technologies,
	TSubclassOf<UW_HoveringActor> HoverWidgetClass,
	const bool bDoNotLoadPlayerProfileUnits,
	const EMiniMapStartDirection StartDirection)
{
	auto* Binding = FRTSPlayers::HasMatchRoles() ? FRTSControllerBinding::Find(this) : nullptr;
	if (FRTSPlayers::HasMatchRoles() && (not FRTSControllerBinding::Local(this) || (Binding && Binding->UserInterfaces)))
	{
		return;
	}
	if (Binding)
	{
		++Binding->UserInterfaces;
		RTSGuestCamera::Bind(*this, Binding->Start);
	}
	M_MainGameUI = NewMainGameUI;
	OnMainMenuCallbacks.OnMainMenuUIReady.Broadcast();
	// A skirmish lobby setup picks the human's start position; the Blueprint passes the map's player start.
	FVector EffectiveSpawnCenter = SpawnCenter;
	EMiniMapStartDirection EffectiveStartDirection = StartDirection;
	if (Binding)
	{
		EffectiveSpawnCenter = Binding->Start;
		EffectiveStartDirection = Binding->Direction;
		FocusCameraOnStartLocation(EffectiveSpawnCenter);
	}
	else
	{
		USkirmishMatchSubsystem::TryGetHumanStart(this, EffectiveSpawnCenter, EffectiveStartDirection);
	}
	// Needs the fow manager which is set in beginplay before the blueprint beginplay calls this init function.
	InitMiniMapWithFowDataOnMainMenu(EffectiveStartDirection);
	M_TechnologyEffectsMap = Technologies;
	if (GetIsValidPlayerTechManager())
	{
		M_PlayerTechManager->InitTechsInManager(this);
	}
	if (Binding)
	{
		M_RTSAsyncSpawner = NewRTSAsyncSpawner;
	}
	else if (NewRTSAsyncSpawner)
	{
		M_RTSAsyncSpawner = NewRTSAsyncSpawner;
		ApplyEnemyDirectorUnitOverrides();
		InitPlayerStartLocation(EffectiveSpawnCenter, bDoNotLoadPlayerProfileUnits);
	}
	else
	{
		RTSFunctionLibrary::ReportError("Async spawner is null! see InitPlayerController in CPPController.cpp");
	}
	if (IsValid(HoverWidgetClass))
	{
		M_HoveringActorWidgetClass = HoverWidgetClass;
		M_HoveringActorWidget = CreateWidget<UW_HoveringActor>(this, M_HoveringActorWidgetClass);
		if (GetIsValidHoverWidget())
		{
			M_HoveringActorWidget->AddToViewport();
			M_HoveringActorWidget->HideWidget();
		}
	}
	else
	{
		RTSFunctionLibrary::ReportError(
			"No valid hoverwidget class provided in InitPlayerController in CPPController.cpp");
	}
}

void ACPPController::PostInitializeComponents_SetupPlayer()
{
	if (FRTSPlayers::HasMatchRoles() && not FRTSControllerBinding::Local(this))
	{
		return;
	}
	M_PlayerCameraController = FindComponentByClass<UPlayerCameraController>();

	if (M_FormationController && not bM_IsMainMenuController)
	{
		const TSharedPtr<FPlayerFormationPositionEffects> FormationEffects = MakeShared<
			FPlayerFormationPositionEffects>(PlayerFormationEffects);
		M_FormationController->InitFormationController(FormationEffects);
	}
	if (GetIsValidFormationMovePreview())
	{
		M_FormationMovePreview->InitFormationMovePreview(M_FormationController);
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.bNoFail = true;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	FTransform DefaultTransform = FTransform::Identity;

	if (not FRTSControllerBinding::ReadOnly(this))
	{
		M_RTSNavigator = Cast<ARTSNavigator>(
			GetWorld()->SpawnActor(ARTSNavigator::StaticClass(), &DefaultTransform, SpawnParams));
	}

	if (M_PlayerCameraController)
	{
		M_PlayerCameraController->SetAutoActivate(true);
		M_PlayerCameraController->Activate();
	}

	PlayerStartGameControlComponent = FindComponentByClass<UPlayerStartGameControl>();
	if (not FRTSPlayers::HasMatchRoles() && not bM_IsMainMenuController && GetIsValidPlayerStartGameControlComponent())
	{
		PlayerStartGameControlComponent->InitPlayerStartGameControl(this);
	}

	// create aactionuicontroller on map using spawn actor.
	M_GameUIController = GetWorld()->SpawnActor<AGameUIController>(AGameUIController::StaticClass());
	if (GetIsValidGameUIController())
	{
		M_GameUIController->SetPlayerController(this);
	}
	// Attempt to find the Fow Manager on the map.
	InitFowManager();
}

void ACPPController::SetupGlobalAbilityManager(UMainGameUI* MainMenuWidget, const float AircraftHeightStart,
                                               const FVector PlayerStartLocation)
{
	const URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(this);
	const UCommanderSettings* CommanderDevSettings = UCommanderSettings::Get();
	UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not GetIsValidPlayerGlobalAbiliesManager() || not GameInstance || not IsValid(CommanderDevSettings)
		|| not IsValid(MainMenuWidget))
	{
		return;
	}

	const auto* Binding = FRTSPlayers::HasMatchRoles() ? FRTSControllerBinding::Find(this) : nullptr;
	if (FRTSPlayers::HasMatchRoles() && not FRTSControllerBinding::Local(this))
	{
		return;
	}
	FRTSCommanderSettings CommanderSettings;
	// Shield (Rails) has no commander yet.
	if (not ShieldRailPlayerStart::GetPlaysShieldRails(this))
	{
		const ERTSCommander Commander = Binding ? Binding->Choices.Commander : GameInstance->GetPlayerCommander();
		CommanderSettings = CommanderDevSettings->GetCommanderSettingsForType(Commander);
	}
	const AMissionManager* MissionManager = FRTS_Statics::GetGameMissionManager(this);
#if RTS_WITH_ALL_GLOBAL_ABILITIES
	// Ability test target: every ability with a template instead of the commander's kit, no mission tier cap, and the
	// panel stays visible on missions that hide it.
	(void)MissionManager;
	CommanderSettings.GlobalAbilities = RTS::AllGlobalAbilities::GetAllTemplatedAbilities();
	M_PlayerGlobabilitiesManager->SetPlayerMissionSettings(FMissionPlayerGlobalAbilitySettings());
	M_PlayerGlobabilitiesManager->InitGlobalAbilitiesManager(
		Binding ? Binding->Seat : RTSPlayers::HumanPlayer,
		CommanderSettings.GlobalAbilities,
		MainMenuWidget->GetGlobalAbilityPanel(),
		M_PlayerResourceManager,
		GameUnitManager,
		M_PlayerTechManager,
		Binding ? Binding->Start : PlayerStartLocation,
		AircraftHeightStart
	);
#else
	// Without a mission manager (skirmish, survival) the whole kit is available at its normal costs.
	FMissionPlayerGlobalAbilitySettings PlayerAbilitySettings = IsValid(MissionManager)
		                                                            ? MissionManager->GetPlayerGlobalAbilitySettings()
		                                                            : FMissionPlayerGlobalAbilitySettings();
	const FWorldMissionContext WorldMissionContext = Binding ? FWorldMissionContext() : GameInstance->GetWorldMissionContext();
	if (WorldMissionContext.GetIsCampaignOperation())
	{
		// In the campaign the player's rank caps the tier; the mission's own cap can only lower it further.
		PlayerAbilitySettings.MaxAllowedTier = FMath::Min(PlayerAbilitySettings.MaxAllowedTier,
		                                                  WorldMissionContext.CampaignGlobalAbilityTierCap);
	}
	M_PlayerGlobabilitiesManager->SetPlayerMissionSettings(PlayerAbilitySettings);

	M_PlayerGlobabilitiesManager->InitGlobalAbilitiesManager(
		Binding ? Binding->Seat : RTSPlayers::HumanPlayer,
		CommanderSettings.GlobalAbilities,
		MainMenuWidget->GetGlobalAbilityPanel(),
		M_PlayerResourceManager,
		GameUnitManager,
		M_PlayerTechManager,
		Binding ? Binding->Start : PlayerStartLocation,
		AircraftHeightStart
	);
	if (IsValid(MissionManager) && MissionManager->GetShouldHideGlobalAbilitiesForPlayer())
	{
		MainMenuWidget->HideGlobalAbilityPanelForMission();
		return;
	}
#endif
}
