// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPlayerStart.h"

#include "Components/SceneComponent.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailShed.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "ShieldRailPlayerHQComponent.h"

namespace ShieldRailPlayerStartPrivate
{
	const TCHAR* const HeadquartersClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/RusHQ/"
			"Rus_HQ_Truck.Rus_HQ_Truck_C");
	// The truck falls onto the ground instead of starting in it.
	constexpr double SpawnLift = 100.0;

	/** @brief Adds rows to a table in memory; rows it already has stay, also one that an earlier match added. */
	void AddMissingRows(UDataTable* Shared, const UDataTable* Own)
	{
		if (not IsValid(Shared) || not IsValid(Own) || Shared->GetRowStruct() != Own->GetRowStruct())
		{
			RTSFunctionLibrary::ReportError(TEXT("Shield (Rails): the menus have no pictures and texts."));
			return;
		}
		for (const TPair<FName, uint8*>& Row : Own->GetRowMap())
		{
			if (not Shared->GetRowMap().Contains(Row.Key))
			{
				Shared->AddRow(Row.Key, Row.Value, Own->GetRowStruct());
			}
		}
	}

	void AddExtraVehicles(const UWorld& World)
	{
		ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(&World);
		if (not IsValid(Spawner))
		{
			return;
		}
		for (const TPair<ETankSubtype, TSoftClassPtr<AActor>>& Vehicle : GetDefault<UShieldRailSettings>()->ExtraVehicles)
		{
			Spawner->AddOptionIfMissing(
				FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(Vehicle.Key)), Vehicle.Value);
		}
	}
}

bool ShieldRailPlayerStart::GetPlaysShieldRails(const UObject* WorldContext)
{
	const UWorld* World = IsValid(WorldContext) ? WorldContext->GetWorld() : nullptr;
	const USkirmishMatchSubsystem* Match = World ? World->GetSubsystem<USkirmishMatchSubsystem>() : nullptr;
	return IsValid(Match) && Match->GetIsSkirmishMatchRunning() &&
		Match->GetResolvedPlayers().ContainsByPredicate([](const FSkirmishResolvedPlayer& Player)
		{
			return Player.bIsHuman && Player.bUsesShieldRails;
		});
}

int32 ShieldRailPlayerStart::GetSpawnOwnerOverride(const UObject* WorldContext)
{
	return GetPlaysShieldRails(WorldContext) ? RTSPlayers::HumanPlayer : INDEX_NONE;
}

UDataTable* ShieldRailPlayerStart::LoadSharedMenuTexts()
{
	return LoadObject<UDataTable>(
		nullptr, TEXT("/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DT_TrainingOptions.DT_TrainingOptions"));
}

UDataTable* ShieldRailPlayerStart::LoadSharedBuildingItems()
{
	return LoadObject<UDataTable>(
		nullptr, TEXT("/Game/RTS_Survival/Blueprints/GameUI/BuildingUI/ExpansionItems/DT_Items.DT_Items"));
}

void ShieldRailPlayerStart::AddMenuTexts()
{
	const UShieldRailSettings& Settings = *GetDefault<UShieldRailSettings>();
	ShieldRailPlayerStartPrivate::AddMissingRows(LoadSharedMenuTexts(), Settings.MenuTexts.LoadSynchronous());
	ShieldRailPlayerStartPrivate::AddMissingRows(LoadSharedBuildingItems(), Settings.BuildingItems.LoadSynchronous());
}

ANomadicVehicle* ShieldRailPlayerStart::SpawnHeadquarters(UWorld& World, const FVector& Location)
{
	using namespace ShieldRailPlayerStartPrivate;
	AddMenuTexts();
	AddExtraVehicles(World);
	UClass* Class = LoadClass<ANomadicVehicle>(nullptr, HeadquartersClassPath);
	const FTransform Start(FRotator::ZeroRotator, Location + FVector(0.0, 0.0, SpawnLift));
	ANomadicVehicle* Headquarters = not IsValid(Class)
		                                ? nullptr
		                                : Cast<ANomadicVehicle>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			                                World, Class, Start, static_cast<uint8>(RTSPlayers::HumanPlayer),
			                                ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn));
	if (not IsValid(Headquarters))
	{
		RTSFunctionLibrary::ReportError(TEXT("Shield (Rails): could not spawn the HQ truck of the player."));
		return nullptr;
	}
	Headquarters->InitializePlayerSovietHeadquarters();
	// The preview of the site and the building are those of the rail HQ from the start.
	if (UStaticMesh* Shed = GetDefault<UShieldRailSettings>()->ShedBuilding.LoadSynchronous())
	{
		Headquarters->SetReplacementBuilding(*Shed, AShieldRailShed::GetHealthBarPlace());
	}
	UShieldRailPlayerHQComponent::AddTo(*Headquarters);
	return Headquarters;
}

TArray<FTrainingOption> ShieldRailPlayerStart::GetStartingUnits()
{
	// Those of a Soviet AI.
	return {
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_T34_76)),
		FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Rus_Mosin)),
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_T34_Harvester))
	};
}

USceneComponent* ShieldRailPlayerStart::FindOrAddExit(AActor& Building)
{
	const FName ExitName(TEXT("AITrainingExit"));
	TInlineComponentArray<USceneComponent*> Components(&Building);
	for (USceneComponent* Component : Components)
	{
		if (IsValid(Component) && Component->GetFName() == ExitName)
		{
			return Component;
		}
	}
	constexpr double RoomInFront = 400.0;
	FVector Centre = FVector::ZeroVector;
	FVector HalfSize = FVector::ZeroVector;
	Building.GetActorBounds(true, Centre, HalfSize);
	const FVector Forward = Building.GetActorForwardVector().GetSafeNormal2D();
	const double Reach = FMath::Abs(Forward.X) * HalfSize.X + FMath::Abs(Forward.Y) * HalfSize.Y + RoomInFront;
	USceneComponent* Exit = NewObject<USceneComponent>(&Building, ExitName);
	Exit->SetupAttachment(Building.GetRootComponent());
	Exit->RegisterComponent();
	Exit->SetWorldLocationAndRotation(
		FVector(FVector2D(Centre + Forward * Reach), Building.GetActorLocation().Z), Forward.Rotation());
	return Exit;
}

void ShieldRailPlayerStart::RegisterPits(ARTSAsyncSpawner& Spawner)
{
	const FString Folder = TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/");
	const auto Register = [&Spawner, &Folder](
		const EBuildingExpansionType Type, const TCHAR* ClassPath, const TCHAR* MeshPath)
	{
		Spawner.AddBuildingExpansionIfMissing(
			Type, TSoftClassPtr<ABuildingExpansion>(FSoftObjectPath(Folder + ClassPath)),
			LoadObject<UStaticMesh>(nullptr, *(Folder + MeshPath)));
	};
	Register(EBuildingExpansionType::BTX_RusDShKPit, TEXT("RusDShKPit/Rus_BXP_DShKPit.Rus_BXP_DShKPit_C"),
	         TEXT("RusDShKPit/Meshes/SM_DShKPit.SM_DShKPit"));
	Register(EBuildingExpansionType::BTX_Rus53KPit, TEXT("Rus53KPit/Rus_BXP_53KPit.Rus_BXP_53KPit_C"),
	         TEXT("Rus53KPit/Meshes/SM_53KPit.SM_53KPit"));
}
