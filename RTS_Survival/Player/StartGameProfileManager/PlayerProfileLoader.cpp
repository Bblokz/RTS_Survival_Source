// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.


#include "PlayerProfileLoader.h"

#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerStart.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/CardSystem/PlayerProfile/PlayerProfileLoader/FRTS_Profile.h"
#include "RTS_Survival/CardSystem/PlayerProfile/SavePlayerProfile/USavePlayerProfile.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Game/UserSettings/LobbyProfile/RTSLobbyProfile.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptionLibrary/TrainingOptionLibrary.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerUnitVariantManager/PlayerUnitVariantManager.h"
#include "RTS_Survival/UnitData/NomadicVehicleData.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"


namespace PlayerProfileLoaderCampaign
{
	/** The cards, variants and techs one mission starts with, resolved from the campaign or the profile save. */
	struct FMissionCards
	{
		TArray<FCardSaveData> SelectedCards;
		TArray<FUnitVariantSelection> UnitVariantSelections;
		// Bought on the world map; researched for free on top of the deck's technology cards.
		TArray<ETechnology> CampaignTechnologies;
		bool bIsCampaignOperation = false;
		// Starting-unit and resource cards were cut from the campaign deck; GetCampaignDeckCards drops them.
		bool bUsesCampaignDeck = false;
	};

	/** A campaign started before the deck builder was opened carries no deck at all. */
	bool GetIsCardDataEmpty(const FPlayerCardSaveData& CardData)
	{
		return CardData.PlayerAvailableCards.IsEmpty()
			&& CardData.SelectedCards.IsEmpty()
			&& CardData.CardsInUnits.IsEmpty()
			&& CardData.CardsInTechResources.IsEmpty()
			&& CardData.NomadicBuildingLayouts.IsEmpty()
			&& CardData.UnitVariantSelections.IsEmpty()
			&& CardData.OwnedUnitVariants.IsEmpty();
	}

	bool GetIsCampaignDeckCardType(const ECardType CardType)
	{
		switch (CardType)
		{
		case ECardType::Technology:
		case ECardType::BarracksTrain:
		case ECardType::MechanicalDepotTrain:
		case ECardType::ForgeTrain:
		case ECardType::T2FactoryTrain:
		case ECardType::AirbaseTrain:
		case ECardType::ExperimentalFactoryTrain:
			return true;
		default:
			return false;
		}
	}

	TArray<FCardSaveData> GetCampaignDeckCards(const TArray<FCardSaveData>& SelectedCards)
	{
		TArray<FCardSaveData> CampaignDeckCards;
		for (const FCardSaveData& SelectedCard : SelectedCards)
		{
			if (GetIsCampaignDeckCardType(SelectedCard.CardType))
			{
				CampaignDeckCards.Add(SelectedCard);
			}
		}
		return CampaignDeckCards;
	}

	/**
	 * @brief Copies the mission context when this mission is a world-map campaign operation.
	 * @return false for survival, hangar playtests, direct map launches and PIE startup contexts.
	 */
	bool GetCampaignOperationContext(const UObject* WorldContextObject, FWorldMissionContext& OutMissionContext)
	{
		const URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(WorldContextObject);
		if (not IsValid(GameInstance))
		{
			return false;
		}
		OutMissionContext = GameInstance->GetWorldMissionContext();
		return OutMissionContext.GetIsCampaignOperation();
	}

	/** @return True on the map of the skirmish that was launched from the lobby. */
	bool GetIsLaunchedSkirmish(const UObject* WorldContextObject)
	{
		const URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(WorldContextObject);
		return IsValid(GameInstance) && GameInstance->GetHasActiveSkirmishMatch();
	}

	FMissionCards ResolveMissionCards(const UObject* WorldContextObject, const USavePlayerProfile& PlayerProfile)
	{
		FMissionCards MissionCards;
		FWorldMissionContext MissionContext;
		MissionCards.bIsCampaignOperation = GetCampaignOperationContext(WorldContextObject, MissionContext);
		if (MissionCards.bIsCampaignOperation)
		{
			MissionCards.CampaignTechnologies = MissionContext.CampaignResearchedTechnologies;
		}

		MissionCards.bUsesCampaignDeck = MissionCards.bIsCampaignOperation
			&& not GetIsCardDataEmpty(MissionContext.CampaignCardData);
		if (MissionCards.bUsesCampaignDeck)
		{
			MissionCards.SelectedCards = GetCampaignDeckCards(MissionContext.CampaignCardData.SelectedCards);
			MissionCards.UnitVariantSelections = MissionContext.CampaignCardData.UnitVariantSelections;
			return MissionCards;
		}

		MissionCards.SelectedCards = PlayerProfile.M_SelectedCards;
		MissionCards.UnitVariantSelections = GetIsLaunchedSkirmish(WorldContextObject)
			                                     ? RTSLobbyProfile::Get().Variants
			                                     : PlayerProfile.M_UnitVariantSelections;
		return MissionCards;
	}

	/** @return Whether this map's mission manager sets the starting resources, so profile resource cards are skipped. */
	bool GetDoesMissionSetStartingResources(const UObject* WorldContextObject)
	{
		// Survival and skirmish maps have no mission manager: their profile cards still apply.
		const AMissionManager* MissionManager = Cast<AMissionManager>(
			UGameplayStatics::GetActorOfClass(WorldContextObject, AMissionManager::StaticClass()));
		return IsValid(MissionManager)
			&& MissionManager->GetMissionStartingResources().GetOverridesProfileResourceCards();
	}

	/** Deck technologies plus campaign technologies, each once, so no technology is applied twice. */
	TArray<ETechnology> MergeTechnologies(const TArray<ETechnology>& CardTechnologies,
	                                      const TArray<ETechnology>& CampaignTechnologies)
	{
		TArray<ETechnology> MergedTechnologies;
		for (const ETechnology Technology : CardTechnologies)
		{
			if (Technology != ETechnology::Tech_NONE)
			{
				MergedTechnologies.AddUnique(Technology);
			}
		}
		for (const ETechnology Technology : CampaignTechnologies)
		{
			if (Technology != ETechnology::Tech_NONE)
			{
				MergedTechnologies.AddUnique(Technology);
			}
		}
		return MergedTechnologies;
	}
}

namespace PlayerProfileLoaderSkirmish
{
	/** @return True on a skirmish map launched from the lobby (a map opened directly in PIE has no setup). */
	bool GetIsLobbySkirmishMatch(const UObject* WorldContextObject)
	{
		const UWorld* World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
		const USkirmishMatchSubsystem* Match = World ? World->GetSubsystem<USkirmishMatchSubsystem>() : nullptr;
		return IsValid(Match) && Match->GetIsSkirmishMatchRunning();
	}

	/**
	 * @brief The fixed skirmish start next to the HQ truck: the faction's command tank, one scavenger squad and one
	 * harvester. Replaces the deck's starting-unit cards so every skirmish starts even.
	 * @param WorldContextObject Any object of the match world.
	 * @param AsyncSpawner Options without a spawner class are left out: a unit that never spawns would keep the
	 * profile load from completing.
	 */
	TArray<FTrainingOption> GetSkirmishStartingUnits(const UObject* WorldContextObject,
	                                                 const ARTSAsyncSpawner& AsyncSpawner)
	{
		if (ShieldRailPlayerStart::GetPlaysShieldRails(WorldContextObject))
		{
			return ShieldRailPlayerStart::GetStartingUnits();
		}
		// Test launches skip faction selection; without a chosen faction the doctrine's Pz IV commander is used.
		const URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(WorldContextObject);
		const bool bIsStrikeDivision = IsValid(GameInstance) && GameInstance->GetHasPlayerFaction()
			&& GameInstance->GetPlayerFaction() == ERTSFaction::GerStrikeDivision;
		const ETankSubtype CommandTank = bIsStrikeDivision
			                                 ? ETankSubtype::Tank_PzIII_J_Commander
			                                 : ETankSubtype::Tank_PzIV_F1_Commander;
		const TArray<FTrainingOption> Wanted = {
			FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(CommandTank)),
			FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Scavengers)),
			// The harvester the HQ trains.
			FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_PzI_Harvester))
		};
		TArray<FTrainingOption> Units;
		for (const FTrainingOption& Option : Wanted)
		{
			if (AsyncSpawner.GetHasClassForTrainingOption(Option))
			{
				Units.Add(Option);
				continue;
			}
			RTSFunctionLibrary::ReportError("Skirmish start: no spawner class for " + Option.GetTrainingName() +
				"; the player starts without it.");
		}
		FString Names;
		for (const FTrainingOption& Option : Units)
		{
			Names += Option.GetTrainingName() + TEXT(" ");
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_START player=1 faction=%s units=HQ %s"),
		       bIsStrikeDivision ? TEXT("StrikeDivision") : TEXT("Other"), *Names);
		return Units;
	}
}

// Sets default values for this component's properties
UPlayerProfileLoader::UPlayerProfileLoader()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UPlayerProfileLoader::LoadProfile(TObjectPtr<ARTSAsyncSpawner> AsyncSpawner, const FVector& SpawnCenter,
                                       ACPPController* PlayerController, const bool bDoNotLoadPlayerUnits)
{
	if (not IsValid(PlayerController))
	{
		RTSFunctionLibrary::ReportError("Could not load profile as the player controller is not valid");
		return;
	}
	M_PlayerController = MakeWeakObjectPtr(PlayerController);
	if (not IsValid(AsyncSpawner))
	{
		RTSFunctionLibrary::ReportError("Could not load profile as the async spawner is not valid");
		return;
	}
	USavePlayerProfile* PlayerProfile = FRTS_Profile::LoadPlayerProfile();
	if (not IsValid(PlayerProfile))
	{
		RTSFunctionLibrary::ReportError("Could not load profile as the player profile is not valid");
		return;
	}
	FRTS_Profile::DebugPrintProfile(PlayerProfile);
	// Outside a campaign operation this is exactly the profile save's cards and variants.
	const PlayerProfileLoaderCampaign::FMissionCards MissionCards =
		PlayerProfileLoaderCampaign::ResolveMissionCards(this, *PlayerProfile);

	// todo renable when done with world map for profile building.
	// UpdateNomadicUnit(ExtractTrainingOptionsOfType(PlayerProfile->M_SelectedCards, ECardType::BarracksTrain),
	//                   ENomadicSubtype::Nomadic_GerBarracks);
	// UpdateNomadicUnit(ExtractTrainingOptionsOfType(PlayerProfile->M_SelectedCards, ECardType::ForgeTrain),
	//                   ENomadicSubtype::Nomadic_GerLightSteelForge);
	// UpdateNomadicUnit(ExtractTrainingOptionsOfType(PlayerProfile->M_SelectedCards, ECardType::MechanicalDepotTrain),
	//                   ENomadicSubtype::Nomadic_GerMechanizedDepot);
	// Still off for campaign operations too: it would replace the per-faction training grids the game state sets
	// up, and unit-card unlocks now go through UTrainingLayoutSubsystem.
	// The editor and a packaged build read different profile saves, so their resource cards differ; a mission that sets
	// its own starting resources must not depend on them.
	if (PlayerProfileLoaderCampaign::GetDoesMissionSetStartingResources(this))
	{
		RTSFunctionLibrary::PrintToLog("Profile resource cards skipped: the mission manager sets the starting "
			"resources.", false);
	}
	else
	{
		ApplyResourceCards(ExtractResources(MissionCards.SelectedCards));
	}
	if (MissionCards.bIsCampaignOperation)
	{
		ApplyTechnologies(PlayerProfileLoaderCampaign::MergeTechnologies(
			ExtractTechnologies(MissionCards.SelectedCards), MissionCards.CampaignTechnologies));
	}
	else
	{
		ApplyTechnologies(ExtractTechnologies(MissionCards.SelectedCards));
	}
	// Before LoadInUnits so starting units spawn as variants, and before the early return because a map without
	// starting units still trains units through the spawner.
	ApplyUnitVariantSelections(MissionCards.UnitVariantSelections, PlayerController, AsyncSpawner);
	if (ShieldRailPlayerStart::GetPlaysShieldRails(this))
	{
		ShieldRailPlayerStart::RegisterPits(*AsyncSpawner);
	}
	if(bDoNotLoadPlayerUnits)
	{
		return;
	}
	// A lobby skirmish starts everyone with the same units; the deck's starting-unit cards do not apply there.
	if (PlayerProfileLoaderSkirmish::GetIsLobbySkirmishMatch(this))
	{
		LoadInUnits(AsyncSpawner, PlayerProfileLoaderSkirmish::GetSkirmishStartingUnits(this, *AsyncSpawner),
		            SpawnCenter);
		return;
	}
	// The campaign deck holds no starting-unit cards; LoadInUnits still spawns the HQ and completes the load.
	LoadInUnits(AsyncSpawner, ExtractUnitsToCreate(MissionCards.SelectedCards), SpawnCenter);
}

TArray<FCardSaveData> UPlayerProfileLoader::GetSelectedCardsForMission(const UObject* WorldContextObject)
{
	FWorldMissionContext MissionContext;
	const bool bIsCampaignOperation = PlayerProfileLoaderCampaign::GetCampaignOperationContext(
		WorldContextObject, MissionContext);
	if (bIsCampaignOperation && not PlayerProfileLoaderCampaign::GetIsCardDataEmpty(MissionContext.CampaignCardData))
	{
		return PlayerProfileLoaderCampaign::GetCampaignDeckCards(MissionContext.CampaignCardData.SelectedCards);
	}

	const USavePlayerProfile* PlayerProfile = FRTS_Profile::LoadPlayerProfile();
	if (not IsValid(PlayerProfile))
	{
		return TArray<FCardSaveData>();
	}
	return PlayerProfile->M_SelectedCards;
}


void UPlayerProfileLoader::BeginPlay()
{
	Super::BeginPlay();
}

void UPlayerProfileLoader::LoadInUnits(TObjectPtr<ARTSAsyncSpawner> AsyncSpawner,
                                       const TArray<FTrainingOption>& InUnits, const FVector& SpawnCenter)
{
	if (!IsValid(AsyncSpawner))
	{
		RTSFunctionLibrary::ReportError("Cannot load in units as the player camera pawn or async spawner is not valid");
		return;
	}
	// Sanity check.
	M_IsProfileUnitSpawned.Empty();
	SetupWaitForUnitsToSpawn(InUnits);

	constexpr float GridEdgeLength = DeveloperSettings::GamePlay::Formation::SpawnFormationEdgeLenght;

	// Spawn Hq first.
	RequestToSpawnHQ(AsyncSpawner, SpawnCenter);

	// Prepare the units to spawn 
	TArray<FTrainingOption> UnitsToSpawn = InUnits;

	const int32 NumUnits = UnitsToSpawn.Num();
	if (NumUnits == 0)
	{
		// No units to spawn besides the HQ
		return;
	}

	// Calculate the grid size (number of units per side)
	const int32 GridSize = FMath::CeilToInt(FMath::Sqrt(static_cast<float>(NumUnits)));

	// Handle edge cases where GridSize is less than 1
	if (GridSize < 1)
	{
		RTSFunctionLibrary::ReportError("Invalid grid size calculated for unit placement");
		return;
	}

	// Calculate the spacing between units
	float GridSpacing = 0.0f;
	if (GridSize > 1)
	{
		GridSpacing = GridEdgeLength / (GridSize - 1);
	}

	// Determine the starting positions for X and Y
	const float StartX = SpawnCenter.X - (GridEdgeLength / 2.0f);
	const float StartY = SpawnCenter.Y - (GridEdgeLength / 2.0f);
	const float SpawnZ = SpawnCenter.Z;

	int32 UnitIndex = 0;
	const TWeakObjectPtr<UPlayerProfileLoader> WeakProfileLoader = this;
	for (int32 Row = 0; Row < GridSize && UnitIndex < NumUnits; ++Row)
	{
		for (int32 Col = 0; Col < GridSize && UnitIndex < NumUnits; ++Col)
		{
			// Calculate the spawn location for the unit
			FVector UnitLocation;
			UnitLocation.X = StartX + Col * GridSpacing;
			UnitLocation.Y = StartY + Row * GridSpacing;
			UnitLocation.Z = SpawnZ;

			// Skip the center position where the HQ is placed
			if (UnitLocation.Equals(SpawnCenter, KINDA_SMALL_NUMBER))
			{
				continue; // Adjust if necessary to avoid overlapping with the HQ
			}

			const FTrainingOption UnitOption = UnitsToSpawn[UnitIndex];

			// Spawn the unit asynchronously at the calculated location
			if (not AsyncSpawner->AsyncSpawnOptionAtLocation(
				UnitOption,
				UnitLocation,
				this,
				0,
				[WeakProfileLoader](const FTrainingOption& Option, AActor* SpawnedActor, const int32 ID)
				{
					if (not WeakProfileLoader.IsValid())
					{
						return;
					}

					UPlayerProfileLoader* StrongProfileLoader = WeakProfileLoader.Get();
					StrongProfileLoader->OnOptionSpawned(Option);
				}, FRotator::ZeroRotator, ShieldRailPlayerStart::GetSpawnOwnerOverride(this)))
			{
				const FString ErrorMessage = FString::Printf(
					TEXT("Failed to spawn unit '%s' at location (%f, %f, %f)"),
					*UnitOption.GetTrainingName(),
					UnitLocation.X, UnitLocation.Y, UnitLocation.Z);
				RTSFunctionLibrary::ReportError(ErrorMessage);
			}

			++UnitIndex;
		}
	}
}

void UPlayerProfileLoader::UpdateNomadicUnit(const TArray<FTrainingOption>& NomadicTrainingOptions,
                                             const ENomadicSubtype NomadicType) const
{
	if (NomadicTrainingOptions.Num() == 0)
	{
		RTSFunctionLibrary::PrintToLog(
			"No " + UTrainingOptionLibrary::GetEnumValueName(EAllUnitType::UNType_Nomadic,
			                                                 static_cast<uint8>(NomadicType)) +
			" availabe, will not affect training cards");
		return;
	}
	ACPPGameState* GameState = FRTS_Statics::GetGameState(this);
	if (not IsValid(GameState))
	{
		RTSFunctionLibrary::ReportError(
			"Could not update " + UTrainingOptionLibrary::GetEnumValueName(
				EAllUnitType::UNType_Nomadic, static_cast<uint8>(NomadicType)) +
			" as the game state is not valid");
		return;
	}
	FNomadicData NomadicData = GameState->GetNomadicDataOfPlayer(1, NomadicType);
	NomadicData.TrainingOptions.Empty();
	NomadicData.TrainingOptions = NomadicTrainingOptions;
	GameState->UpgradeNomadicDataForPlayer(1, NomadicType, NomadicData);
}

void UPlayerProfileLoader::ApplyTechnologies(const TArray<ETechnology>& Technologies) const
{
	UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	if (TechManager)
	{
		for (auto EachTech : Technologies)
		{
			// Field modification kits are bought in the mission only; a saved or carded one would be free for good.
			if (Global_GetIsFieldModificationKit(EachTech))
			{
				RTSFunctionLibrary::ReportError("Skipped field modification kit " + Global_GetTechAsString(EachTech)
					+ " in the mission's starting technologies: kits are mission-only.");
				continue;
			}
			TechManager->OnTechResearched(EachTech);
		}
	}
}

void UPlayerProfileLoader::ApplyUnitVariantSelections(const TArray<FUnitVariantSelection>& UnitVariantSelections,
                                                      const ACPPController* PlayerController,
                                                      ARTSAsyncSpawner* AsyncSpawner) const
{
	UPlayerUnitVariantManager* PlayerUnitVariantManager = PlayerController->GetPlayerUnitVariantManager();
	if (not IsValid(PlayerUnitVariantManager))
	{
		RTSFunctionLibrary::ReportError("Could not apply unit variant selections as the player controller has no"
			" valid PlayerUnitVariantManager."
			"\nAt function: UPlayerProfileLoader::ApplyUnitVariantSelections");
		return;
	}
	PlayerUnitVariantManager->InitFromProfile(UnitVariantSelections);
	PlayerUnitVariantManager->ApplySelectionsToSpawner(AsyncSpawner);
}

void UPlayerProfileLoader::ApplyResourceCards(const TArray<FUnitCost>& ResourceBonuses) const
{
	UPlayerResourceManager* ResourceManager = FRTS_Statics::GetPlayerResourceManager(this);
	if (ResourceManager)
	{
		ResourceManager->ApplyResourceCards(ResourceBonuses);
	}
}


TArray<FTrainingOption> UPlayerProfileLoader::ExtractUnitsToCreate(const TArray<FCardSaveData>& SelectedCards)
{
	TArray<FTrainingOption> Units;
	for (auto EachData : SelectedCards)
	{
		if (EachData.CardType == ECardType::StartingUnit)
		{
			Units.Add(EachData.UnitToCreate);
		}
	}
	return Units;
}

TArray<FTrainingOption> UPlayerProfileLoader::ExtractTrainingOptionsOfType(
	const TArray<FCardSaveData>& SelectedCards, const ECardType TypeToExtract)
{
	TArray<FTrainingOption> TrainingOptions;
	for (auto EachData : SelectedCards)
	{
		if (EachData.CardType == TypeToExtract)
		{
			TrainingOptions.Add(EachData.TrainingOption);
		}
	}
	RTSFunctionLibrary::PrintToLog(
		"Amount of training options of " + Global_GetCardTypeAsString(TypeToExtract) + " is " + FString::FromInt(
			TrainingOptions.Num()));
	return TrainingOptions;
}

TArray<FUnitCost> UPlayerProfileLoader::ExtractResources(const TArray<FCardSaveData>& SelectedCards)
{
	TArray<FUnitCost> ResourceBonuses;
	for (auto EachData : SelectedCards)
	{
		if (EachData.CardType == ECardType::Resource)
		{
			ResourceBonuses.Add(EachData.Resources);
		}
	}
	return ResourceBonuses;
}

TArray<ETechnology> UPlayerProfileLoader::ExtractTechnologies(const TArray<FCardSaveData>& SelectedCards)
{
	TArray<ETechnology> Technologies;
	for (auto EachData : SelectedCards)
	{
		if (EachData.CardType == ECardType::Technology)
		{
			Technologies.Add(EachData.Technology);
		}
	}
	return Technologies;
}

void UPlayerProfileLoader::OnOptionSpawned(const FTrainingOption& Option)
{
	if (not IsWaitingForUnitToSpawn(Option))
	{
		return;
	}
	M_IsProfileUnitSpawned[Option] = true;
	if constexpr (DeveloperSettings::Debugging::GCardSystem_Compile_DebugSymbols)
	{
		DebugOnProfileUnitSpawned(Option);
	}
	// Check if all profile units have been spawned
	for (const auto& EachPair : M_IsProfileUnitSpawned)
	{
		if (not EachPair.Value)
		{
			return;
		}
	}
	if (M_PlayerController.IsValid())
	{
		M_PlayerController->OnPlayerProfileLoadComplete();
		return;
	}
	RTSFunctionLibrary::ReportError("Invalid player controller in UPlayerProfileLoader::OnOptionSpawned"
		"\n Cannot finish PlayerProfileLoad on CPPController!");
}

void UPlayerProfileLoader::SetupWaitForUnitsToSpawn(const TArray<FTrainingOption>& UnitsToSpawn)
{
	for (auto eachOption : UnitsToSpawn)
	{
		M_IsProfileUnitSpawned.Add(eachOption, false);
	}
}

bool UPlayerProfileLoader::IsWaitingForUnitToSpawn(const FTrainingOption& Option)
{
	if (not M_IsProfileUnitSpawned.Contains(Option))
	{
		RTSFunctionLibrary::ReportError("Profile Unit Spawned is not in the list of profile units!!"
			"\n Unit spawned: " + Option.GetTrainingName());
		return false;
	}
	return true;
}

void UPlayerProfileLoader::RequestToSpawnHQ(TObjectPtr<ARTSAsyncSpawner> AsyncSpawner, const FVector& SpawnCenter)
{
	// Spawn the HQ at the camera location
	const FTrainingOption HQOption = FTrainingOption(EAllUnitType::UNType_Nomadic,
	                                                 static_cast<uint8>(ENomadicSubtype::Nomadic_GerHq));
	M_IsProfileUnitSpawned.Add(HQOption, false);
	if (ShieldRailPlayerStart::GetPlaysShieldRails(this))
	{
		ShieldRailPlayerStart::SpawnHeadquarters(*GetWorld(), SpawnCenter);
		OnOptionSpawned(HQOption);
		return;
	}
	const TWeakObjectPtr<UPlayerProfileLoader> WeakProfileLoader = this;

	if (not AsyncSpawner->AsyncSpawnOptionAtLocation(
		HQOption,
		SpawnCenter,
		this,
		0,
		[WeakProfileLoader](const FTrainingOption& Option, AActor* SpawnedActor, const int32 ID)
		{
			if (not WeakProfileLoader.IsValid())
			{
				return;
			}

			UPlayerProfileLoader* StrongProfileLoader = WeakProfileLoader.Get();
			StrongProfileLoader->OnOptionSpawned(Option);
		}, FRotator::ZeroRotator))
	{
		RTSFunctionLibrary::ReportError("Failed to spawn HQ at the camera location");
	}
}

void UPlayerProfileLoader::DebugOnProfileUnitSpawned(const FTrainingOption& Option)
{
	FString UnitName = Option.GetTrainingName();
	RTSFunctionLibrary::PrintString("Unit spawned: " + UnitName +
		"\n still waiting for units:");
	for (auto eachPair : M_IsProfileUnitSpawned)
	{
		if (not eachPair.Value)
		{
			RTSFunctionLibrary::PrintString(eachPair.Key.GetTrainingName());
		}
	}
}
