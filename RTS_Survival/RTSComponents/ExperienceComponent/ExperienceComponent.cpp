#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTSNetExperience.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpVeterancy/BxpVeterancy.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"

#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceInterface/ExperienceInterface.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Game/GameSettings/VeterancyFXSettings.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/GameUI/ActionUI/ActionUIManager/ActionUIManager.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/UnitData/AircraftData.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "UObject/Class.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"


URTSExperienceComp::URTSExperienceComp()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void URTSExperienceComp::ReceiveExperience(const float Amount)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (M_UnitExperience.Levels.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(TEXT("ExperienceComponent: Cannot receive experience because no levels are configured."));
		return;
	}

	Debug_Experience("Level pre receive exp: " + FString::FromInt(M_UnitExperience.M_CurrentLevel));
	M_UnitExperience.M_CumulativeExperience += Amount * M_UnitExperience.M_ExperienceMultiplier;

	while (M_UnitExperience.M_CurrentLevel + 1 < M_UnitExperience.Levels.Num() &&
		M_UnitExperience.M_CumulativeExperience >= M_UnitExperience.Levels[M_UnitExperience.M_CurrentLevel + 1].
		CumulativeExperienceNeeded)
	{
		M_UnitExperience.M_CurrentLevel++;
		OnLevelUpOwner();
	}
	Debug_Experience(
		"Amount exp received: " + FString::SanitizeFloat(Amount * M_UnitExperience.M_ExperienceMultiplier) +
		"\n Level post receive exp: " + FString::FromInt(M_UnitExperience.M_CurrentLevel));

	// Only updates the UI if this component is selected.
	UpdateExperienceUI();
}


void URTSExperienceComp::GrantLevelsUpTo(const int32 LevelIndex)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not M_UnitExperience.Levels.IsValidIndex(LevelIndex) || M_UnitExperience.M_CurrentLevel >= LevelIndex)
	{
		return;
	}
	const int32 ExperienceNeeded = static_cast<int32>(M_UnitExperience.Levels[LevelIndex].CumulativeExperienceNeeded);
	M_UnitExperience.M_CumulativeExperience = FMath::Max(M_UnitExperience.M_CumulativeExperience, ExperienceNeeded);
	while (M_UnitExperience.M_CurrentLevel < LevelIndex)
	{
		M_UnitExperience.M_CurrentLevel++;
		OnLevelUpOwner();
	}
	UpdateExperienceUI();
}

void URTSExperienceComp::InitExperienceComponent(const TScriptInterface<IExperienceInterface>& Owner,
                                                 const FTrainingOption& UnitTypeAndSubtype,
                                                 const int8 OwningPlayer)
{
	M_Owner = Owner;
	M_OwningPlayer = OwningPlayer;
	(void)GetIsValidOwner();
	M_UnitExperience.M_VeterancyIconSet = ResolveVeterancyIconSet(UnitTypeAndSubtype.UnitType,
	                                                             UnitTypeAndSubtype.SubtypeValue);
	if (not FRTSPlayers::IsValidPlayer(OwningPlayer))
	{
		RTSFunctionLibrary::ReportError("Owning player is not valid! "
			"\n component: " + GetName()
			+ "\n Provided player: " + FString::FromInt(OwningPlayer));
		return;
	}
	SetupExperienceLevels(UnitTypeAndSubtype, OwningPlayer);
	if (UnitTypeAndSubtype.UnitType == EAllUnitType::UNType_Squad)
	{
		SetupDefaultSquadLevelUpBehaviours();
	}
}

void URTSExperienceComp::InitBuildingExpansionExperience(const TScriptInterface<IExperienceInterface>& Owner,
                                                         const TArray<FExperienceLevel>& Levels,
                                                         const int32 ExperienceWorth, const int8 OwningPlayer)
{
	M_Owner = Owner;
	M_OwningPlayer = OwningPlayer;
	(void)GetIsValidOwner();
	M_UnitExperience.Levels = Levels;
	M_UnitExperience.M_ExperienceMultiplier = 1;
	M_UnitExperience.M_CumulativeExperience = 0;
	M_ExperienceWorth = ExperienceWorth;
	M_UnitExperience.M_VeterancyIconSet = GetVeterancyIconSet();
	const UVeterancyFXSettings* VeterancySettings = UVeterancyFXSettings::Get();
	if (IsValid(VeterancySettings))
	{
		SetupDefaultLevelUpBehaviours(VeterancySettings->M_DefaultDefenseLevelUpBehaviours);
	}
}

void URTSExperienceComp::SetupDefaultSquadLevelUpBehaviours()
{
	const UVeterancyFXSettings* VeterancySettings = UVeterancyFXSettings::Get();
	if (not IsValid(VeterancySettings))
	{
		return;
	}
	SetupDefaultLevelUpBehaviours(VeterancySettings->M_DefaultSquadLevelUpBehaviours);
}

void URTSExperienceComp::SetupDefaultLevelUpBehaviours(const TArray<TSoftClassPtr<UBehaviour>>& DefaultBehaviours)
{
	if (not LevelUpBehaviourPerLevel.IsEmpty())
	{
		// The owner's Blueprint chose its own level-up behaviours.
		return;
	}
	for (const TSoftClassPtr<UBehaviour>& DefaultBehaviour : DefaultBehaviours)
	{
		// Small behaviour classes, loaded once and kept by the class registry afterwards.
		LevelUpBehaviourPerLevel.Add(DefaultBehaviour.LoadSynchronous());
	}
}

TFunction<void(float)> URTSExperienceComp::GetExperienceCallback()
{
	auto WeakThis = TWeakObjectPtr<URTSExperienceComp>(this);
	return [WeakThis](const float Amount)-> void
	{
		if (const auto This = WeakThis.Get())
		{
			This->ReceiveExperience(Amount);
		}
	};
}

void URTSExperienceComp::SetExperienceBarSelected(const bool bSetSelected, TObjectPtr<UActionUIManager> ActionUIManager)
{
	if (bSetSelected)
	{
		if (IsValid(ActionUIManager))
		{
			M_ActionUIManager = ActionUIManager;
			NetCopy_LoadDisplayLevels();
			return;
		}
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, TEXT("ActionUIManager"),
		                                                  TEXT("URTSExperienceComp::SetExperienceBarSelected"));
		return;
	}
	// Reset the action UI manager.
	M_ActionUIManager = nullptr;
}

bool URTSExperienceComp::GetIsValidActionUIManager() const
{
	if (IsValid(M_ActionUIManager))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_ActionUIManager", "GetIsValidActionUIManager", GetOwner());
	return false;
}

void URTSExperienceComp::UpdateExperienceUI() const
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		NetCopy_UpdateExperienceUI(true);
		return;
	}
	if (FRTSNetCues::GetIsProofOn() && GetLevelCount() > 0)
	{
		FRTSNetCues::Proof(GetOwner(), TEXT("Experience"), FString::FromInt(PackExperience()));
	}
	// Only set if this component is selected.
	if (M_ActionUIManager == nullptr || not GetIsValidActionUIManager())
	{
		return;
	}

	if (M_UnitExperience.Levels.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(TEXT("ExperienceComponent: Cannot update experience UI because no levels are configured."));
		return;
	}

	float ExpPercentage = 0.f;
	const int32 CumulativeExp = M_UnitExperience.M_CumulativeExperience;
	int32 ExpNeededForNextLevel = 0.f;

	// Check if there is a next level.
	if (M_UnitExperience.M_CurrentLevel + 1 < M_UnitExperience.Levels.Num())
	{
		if (M_UnitExperience.M_CurrentLevel >= 0)
		{
			ExpPercentage = GetPercentageProgressToNextLevel(ExpNeededForNextLevel, CumulativeExp);
		}
		else
		{
			if (not M_UnitExperience.Levels.IsValidIndex(0) || M_UnitExperience.Levels[0].CumulativeExperienceNeeded <= 0)
			{
				RTSFunctionLibrary::ReportError(TEXT("ExperienceComponent: First experience level is invalid."));
				return;
			}

			ExpPercentage = static_cast<float>(CumulativeExp) / static_cast<float>(M_UnitExperience.Levels[0].
				CumulativeExperienceNeeded);
			ExpNeededForNextLevel = M_UnitExperience.Levels[0].CumulativeExperienceNeeded;
		}
	}
	else
	{
		ExpPercentage = GetPercentageProgressAtMaxLevel(ExpNeededForNextLevel, CumulativeExp);
	}
	M_ActionUIManager->UpdateExperienceBar(ExpPercentage, CumulativeExp, ExpNeededForNextLevel,
	                                       M_UnitExperience.M_CurrentLevel, M_UnitExperience.Levels.Num(),
	                                       GetVeterancyIconSet());
	Debug_Experience("update ui with :"
		"\n ExpPercentage: " + FString::SanitizeFloat(ExpPercentage) +
		"\n CumulativeExp: " + FString::FromInt(CumulativeExp) +
		"\n ExpNeededForNextLevel: " + FString::FromInt(ExpNeededForNextLevel) +
		"\n CurrentLevel: " + FString::FromInt(M_UnitExperience.M_CurrentLevel));
}


bool URTSExperienceComp::GetIsValidOwner() const
{
	if (IsValid(M_Owner.GetObject()))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("the experience owner of the experience component is not valid!"
		"\n component: " + GetName());
	return false;
}

void URTSExperienceComp::OnLevelUpOwner()
{
	if (not GetIsValidOwner())
	{
		return;
	}

	const EVeterancyIconSet Icons = GetVeterancyIconSet();
	M_Owner->OnUnitLevelUp(GetCurrentLevel(), Icons);
	OnLevelUp_ApplyBehaviour();
	TryPlayVeterancyFX();
}

void URTSExperienceComp::TryPlayVeterancyFX() const
{
	if (not GetIsPlayerOneOwnedUnit())
	{
		return;
	}

	ACPPGameState* GameState = FRTS_Statics::GetGameState(this);
	if (not IsValid(GameState))
	{
		RTSFunctionLibrary::ReportError("Cannot play veterancy FX because game state is null.");
		return;
	}

	AActor* OwnerActor = GetOwnerActor();
	if (not IsValid(OwnerActor))
	{
		return;
	}

	const FVector VeterancyWorldLocation = OwnerActor->GetActorLocation() + M_VeterancyFXLocationOffset;
	const bool bIsPlayerOneOwnedUnit = GetIsPlayerOneOwnedUnit();
	GameState->PlayVeterancyFX(VeterancyWorldLocation, bIsPlayerOneOwnedUnit);
}

bool URTSExperienceComp::GetIsPlayerOneOwnedUnit() const
{
	AActor* OwnerActor = GetOwnerActor();
	if (not IsValid(OwnerActor))
	{
		return false;
	}

	const URTSComponent* RTSComponent = OwnerActor->FindComponentByClass<URTSComponent>();
	if (not IsValid(RTSComponent))
	{
		return FRTSPlayers::IsHumanPlayer(M_OwningPlayer);
	}

	return FRTSPlayers::IsHumanPlayer(RTSComponent->GetOwningPlayer());
}

void URTSExperienceComp::OnLevelUp_ApplyBehaviour()
{
	if (not GetIsValidOwnerActor())
	{
		return;
	}

	if (not TryCacheBehaviourComponent())
	{
		return;
	}

	if (not GetIsValidBehaviourComponent())
	{
		return;
	}

	const TSubclassOf<UBehaviour> BehaviourClass = GetLevelUpBehaviourClassForCurrentLevel();
	if (not BehaviourClass)
	{
		Debug_Experience("No level-up behaviour class set for level index: " + FString::FromInt(M_UnitExperience.M_CurrentLevel));
		return;
	}

	M_BehaviourComponent->AddBehaviour(BehaviourClass);
}

bool URTSExperienceComp::TryCacheBehaviourComponent()
{
	if (M_BehaviourComponent.IsValid())
	{
		return true;
	}

	AActor* OwnerActor = GetOwnerActor();
	if (not IsValid(OwnerActor))
	{
		return false;
	}

	M_BehaviourComponent = OwnerActor->FindComponentByClass<UBehaviourComp>();
	return M_BehaviourComponent.IsValid();
}

bool URTSExperienceComp::GetIsValidBehaviourComponent() const
{
	if (M_BehaviourComponent.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_BehaviourComponent",
		"GetIsValidBehaviourComponent",
		GetOwnerActor()
	);
	return false;
}

bool URTSExperienceComp::GetIsValidOwnerActor() const
{
	if (IsValid(GetOwnerActor()))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_Owner (AActor)",
		"GetIsValidOwnerActor",
		GetOwner()
	);
	return false;
}

TSubclassOf<UBehaviour> URTSExperienceComp::GetLevelUpBehaviourClassForCurrentLevel() const
{
	if (LevelUpBehaviourPerLevel.IsValidIndex(M_UnitExperience.M_CurrentLevel))
	{
		return LevelUpBehaviourPerLevel[M_UnitExperience.M_CurrentLevel];
	}

	return nullptr;
}

AActor* URTSExperienceComp::GetOwnerActor() const
{
	// Copies receive a rank without the authority-only experience initialization.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return GetOwner();
	}
	if (not GetIsValidOwner())
	{
		return nullptr;
	}

	UObject* OwnerObject = M_Owner.GetObject();
	return Cast<AActor>(OwnerObject);
}

float URTSExperienceComp::GetPercentageProgressToNextLevel(int32& OutExpNeededNextLevel,
                                                           const int32 InCumulativeExp) const
{
	if (not M_UnitExperience.Levels.IsValidIndex(M_UnitExperience.M_CurrentLevel) ||
		not M_UnitExperience.Levels.IsValidIndex(M_UnitExperience.M_CurrentLevel + 1))
	{
		RTSFunctionLibrary::ReportError(TEXT("ExperienceComponent: Invalid experience level index while calculating progress."));
		OutExpNeededNextLevel = InCumulativeExp;
		return 0.f;
	}

	const int32 CurrentLevelCumulative = M_UnitExperience.Levels[M_UnitExperience.M_CurrentLevel].
		CumulativeExperienceNeeded;
	const float NextLevelCumulative = M_UnitExperience.Levels[M_UnitExperience.M_CurrentLevel + 1].
		CumulativeExperienceNeeded;
	const int32 Range = NextLevelCumulative - CurrentLevelCumulative;
	const int32 Progress = InCumulativeExp - CurrentLevelCumulative;
	OutExpNeededNextLevel = NextLevelCumulative;
	return (Range > 0.f) ? (static_cast<float>(Progress) / static_cast<float>(Range)) : 0.f;
}

float URTSExperienceComp::GetPercentageProgressAtMaxLevel(int32& OutExpNeededNextLevel, int32 InCumulativeExp) const
{
	OutExpNeededNextLevel = InCumulativeExp;
	return 1.f;
}

void URTSExperienceComp::SetupExperienceLevels(const FTrainingOption& UnitTypeAndSubtype, const uint8 OwningPlayer)
{
	const auto CppGameState = FRTS_Statics::GetGameState(this);
	if (not CppGameState)
	{
		RTSFunctionLibrary::ReportError(
			"Cannot setup the experience levels on component: " + GetName() + " because the game state is null!");
		return;
	}
	switch (UnitTypeAndSubtype.UnitType)
	{
	case EAllUnitType::UNType_None:
		OnUnitTypeError("NONE");
		break;
	case EAllUnitType::UNType_Squad:
		SetupSquadExp(CppGameState, static_cast<ESquadSubtype>(UnitTypeAndSubtype.SubtypeValue), OwningPlayer);
		break;
	case EAllUnitType::UNType_Harvester:
		OnUnitTypeError("HARVESTER");
		break;
	case EAllUnitType::UNType_Tank:
		SetupTankExp(CppGameState, static_cast<ETankSubtype>(UnitTypeAndSubtype.SubtypeValue), OwningPlayer);
		break;
	case EAllUnitType::UNType_Nomadic:
		OnUnitTypeError("NOMADIC");
		break;
	case EAllUnitType::UNType_BuildingExpansion:
		OnUnitTypeError("BUILDING_EXPANSION");
		break;
	case EAllUnitType::UNType_Aircraft:
		SetupAircraftExp(CppGameState, static_cast<EAircraftSubtype>(UnitTypeAndSubtype.SubtypeValue), OwningPlayer);
		break;
	case EAllUnitType::UNType_StandaloneTurret:
		OnUnitTypeError("STANDALONE_TURRET");
		break;
	}
}

EVeterancyIconSet URTSExperienceComp::GetVeterancyIconSet() const
{
	// Copies can receive levels before (or without) InitExperienceComponent. A morph can also change the subtype.
	const AActor* const Unit = GetOwner();
	if (not IsValid(Unit))
	{
		return M_UnitExperience.M_VeterancyIconSet;
	}
	const ABuildingExpansion* const Expansion = Cast<ABuildingExpansion>(Unit);
	if (IsValid(Expansion) && Expansion->GetBuildingExpansionType() != EBuildingExpansionType::BXT_Invalid)
	{
		return ResolveVeterancyIconSet(EAllUnitType::UNType_BuildingExpansion,
		                               static_cast<uint8>(Expansion->GetBuildingExpansionType()));
	}
	// Adopted and map-placed guns can have their subtype before the new crew controller does.
	const ATeamWeaponController* const Crew = Cast<ATeamWeaponController>(Unit);
	const ATeamWeapon* const Gun = IsValid(Crew) ? Crew->GetControlledTeamWeaponNoReport() : nullptr;
	if (IsValid(Gun))
	{
		const ESquadSubtype GunSubtype = Gun->GetSquadSubtypeFromRTSComponent();
		if (GunSubtype != ESquadSubtype::Squad_None)
		{
			return ResolveVeterancyIconSet(EAllUnitType::UNType_Squad, static_cast<uint8>(GunSubtype));
		}
	}
	const URTSComponent* const Identity = Unit->FindComponentByClass<URTSComponent>();
	constexpr uint8 UninitializedSubtype = 0;
	if (not IsValid(Identity) || Identity->GetUnitSubType() == UninitializedSubtype)
	{
		return M_UnitExperience.M_VeterancyIconSet;
	}
	return ResolveVeterancyIconSet(Identity->GetUnitType(), Identity->GetUnitSubType());
}

namespace VeterancyIconsPrivate
{
	bool IsSovietAircraft(const EAircraftSubtype Subtype)
	{
		switch (Subtype)
		{
		case EAircraftSubtype::Aircraft_PE8:
		case EAircraftSubtype::Aircraft_PE8_4x1000:
		case EAircraftSubtype::Aircraft_PE8_1x3000:
		case EAircraftSubtype::Aircraft_PE2:
		case EAircraftSubtype::Aircraft_Sturmovic:
		case EAircraftSubtype::Aircraft_Yak:
		case EAircraftSubtype::Aircraft_MiG21:
		case EAircraftSubtype::Aircraft_Su2:
		case EAircraftSubtype::Aircraft_Su2Attack:
			return true;
		default:
			return false;
		}
	}

	bool IsSovietExpansion(const EBuildingExpansionType Subtype)
	{
		// The first four Soviet bunkers predate the BTX_Rus naming convention.
		switch (Subtype)
		{
		case EBuildingExpansionType::BTX_Bunker05_WithTurrets:
		case EBuildingExpansionType::BTX_Bunker05:
		case EBuildingExpansionType::BTX_Bunker02_ZIS:
		case EBuildingExpansionType::BTX_Bunker02_204MM:
			return true;
		default:
			return StaticEnum<EBuildingExpansionType>()->GetNameStringByValue(static_cast<uint8>(Subtype))
				.StartsWith(TEXT("BTX_Rus"), ESearchCase::CaseSensitive);
		}
	}

	bool IsSovietTurret(const EStandaloneTurretSubtype Subtype)
	{
		switch (Subtype)
		{
		case EStandaloneTurretSubtype::BallTurret_100mm:
		case EStandaloneTurretSubtype::BallTurret_50mm:
		case EStandaloneTurretSubtype::BallTurret_85mm:
		case EStandaloneTurretSubtype::RocketTurret:
		case EStandaloneTurretSubtype::SovietFlame:
		case EStandaloneTurretSubtype::SovietShrapnel:
			return true;
		default:
			return false;
		}
	}
}

EVeterancyIconSet URTSExperienceComp::ResolveVeterancyIconSet(const EAllUnitType UnitType, const uint8 SubtypeValue)
{
	using namespace VeterancyIconsPrivate;
	using EIcons = EVeterancyIconSet;
	switch (UnitType)
	{
	case EAllUnitType::UNType_Squad:
		return StaticEnum<ESquadSubtype>()->GetNameStringByValue(SubtypeValue)
			.StartsWith(TEXT("Squad_Rus_"), ESearchCase::CaseSensitive)
			? EIcons::EVI_RusInfantry : EIcons::EVI_GerInfantry;
	case EAllUnitType::UNType_Aircraft:
		return IsSovietAircraft(static_cast<EAircraftSubtype>(SubtypeValue))
			? EIcons::EVI_RusVehicles : EIcons::EVI_GerAircraft;
	case EAllUnitType::UNType_Harvester:
	case EAllUnitType::UNType_Tank:
		return Global_GetIsSovietTank(static_cast<ETankSubtype>(SubtypeValue))
			? EIcons::EVI_RusVehicles : EIcons::EVI_GerVehicles;
	case EAllUnitType::UNType_Nomadic:
		return static_cast<ENomadicSubtype>(SubtypeValue) == ENomadicSubtype::Nomadic_RusHq
			? EIcons::EVI_RusVehicles : EIcons::EVI_GerVehicles;
	case EAllUnitType::UNType_BuildingExpansion:
		return IsSovietExpansion(static_cast<EBuildingExpansionType>(SubtypeValue))
			? EIcons::EVI_RusVehicles : EIcons::EVI_GerVehicles;
	case EAllUnitType::UNType_StandaloneTurret:
		return IsSovietTurret(static_cast<EStandaloneTurretSubtype>(SubtypeValue))
			? EIcons::EVI_RusVehicles : EIcons::EVI_GerVehicles;
	case EAllUnitType::UNType_GarrisonBuilding:
		return EIcons::EVI_None;
	default:
		return EIcons::EVI_GerVehicles;
	}
}

void URTSExperienceComp::SetupTankExp(const ACPPGameState* GameState, const ETankSubtype TankSubType,
                                      const uint8 OwningPlayer)
{
	const auto TankData = GameState->GetTankDataOfPlayer(OwningPlayer, TankSubType);
	M_UnitExperience.Levels = TankData.ExperienceLevels;
	M_UnitExperience.M_ExperienceMultiplier = TankData.ExperienceMultiplier;
	M_UnitExperience.M_CumulativeExperience = TankData.ExperienceMultiplier;
	M_ExperienceWorth = TankData.ExperienceWorth;
}

void URTSExperienceComp::SetupSquadExp(const ACPPGameState* GameState, const ESquadSubtype SquadSubType,
                                       const uint8 OwningPlayer)
{
	const auto SquadData = GameState->GetSquadDataOfPlayer(OwningPlayer, SquadSubType);
	M_UnitExperience.Levels = SquadData.ExperienceLevels;
	M_UnitExperience.M_ExperienceMultiplier = SquadData.ExperienceMultiplier;
	M_UnitExperience.M_CumulativeExperience = SquadData.ExperienceMultiplier;
	M_ExperienceWorth = SquadData.ExperienceWorth;
}

void URTSExperienceComp::SetupAircraftExp(
	const ACPPGameState* GameState,
	const EAircraftSubtype AircraftTypeSubtype,
	const uint8 OwningPlayer)
{
	const auto AircraftData = GameState->GetAircraftDataOfPlayer(AircraftTypeSubtype, OwningPlayer);
	M_UnitExperience.Levels = AircraftData.ExperienceLevels;
	M_UnitExperience.M_ExperienceMultiplier = AircraftData.ExperienceMultiplier;
	M_UnitExperience.M_CumulativeExperience = AircraftData.ExperienceMultiplier;
	M_ExperienceWorth = AircraftData.ExperienceWorth;
}

void URTSExperienceComp::OnUnitTypeError(const FString& TypeAsString) const
{
	RTSFunctionLibrary::PrintString("Unit type is not valid for experience component! "
		"\n component: " + GetName()
		+ "\n Provided type: " + TypeAsString +
		"\n Ensure that at URTSExperienceComp::SetupExperienceLevels"
		"the proper type is supported");
}

void URTSExperienceComp::Debug_Experience(const FString& Message) const
{
	if constexpr (DeveloperSettings::Debugging::GExperienceSystem_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(Message, FColor::Purple);
	}
}

uint8 URTSExperienceComp::PackExperience() const
{
	const int32 Level = GetCurrentLevel();
	const int32 Cumulative = M_UnitExperience.M_CumulativeExperience;
	int32 Next = 0;
	if (Level + 1 >= GetLevelCount())
	{
		return RTSNetExperience::Pack(Level, GetPercentageProgressAtMaxLevel(Next, Cumulative));
	}
	if (Level >= 0)
	{
		return RTSNetExperience::Pack(Level, GetPercentageProgressToNextLevel(Next, Cumulative));
	}
	const int32 First = GetCumulativeExperienceNeededForLevel(0);
	return RTSNetExperience::Pack(Level, First > 0 ? float(Cumulative) / First : 0.f);
}

void URTSExperienceComp::NetCopy_LoadDisplayLevels()
{
	const auto* const Unit = GetOwner();
	if (not FRTSNetRole::GetIsConnectedClient(*this) || GetLevelCount() || not IsValid(Unit))
	{
		return;
	}
	// The selection widget also takes absolute thresholds. No multiplier, rewards or behaviours are initialized.
	if (const auto* const Expansion = Cast<ABuildingExpansion>(Unit))
	{
		const auto Type = FBxpVeterancy::GetVeterancyClass(Expansion->GetBuildingExpansionType());
		M_UnitExperience.Levels = FBxpVeterancy::GetExperienceLevels(
			Type == EBxpVeterancyClass::None ? EBxpVeterancyClass::Medium : Type);
		return;
	}
	const auto* const Identity = Unit->FindComponentByClass<URTSComponent>();
	const auto* const State = FRTS_Statics::GetGameState(this);
	if (not IsValid(Identity) || not IsValid(State) || not Identity->GetUnitSubType())
	{
		return;
	}
	const uint8 Subtype = Identity->GetUnitSubType();
	const uint8 Player = Identity->GetOwningPlayer();
	switch (Identity->GetUnitType())
	{
	case EAllUnitType::UNType_Squad:
		M_UnitExperience.Levels = State->GetSquadDataOfPlayer(Player, ESquadSubtype(Subtype)).ExperienceLevels;
		break;
	case EAllUnitType::UNType_Tank:
		M_UnitExperience.Levels = State->GetTankDataOfPlayer(Player, ETankSubtype(Subtype)).ExperienceLevels;
		break;
	case EAllUnitType::UNType_Aircraft:
		M_UnitExperience.Levels = State->GetAircraftDataOfPlayer(EAircraftSubtype(Subtype), Player).ExperienceLevels;
		break;
	default:
		break;
	}
}

void URTSExperienceComp::NetCopy_UpdateExperienceUI(const bool bNewSelection) const
{
	if (M_ActionUIManager == nullptr || not GetIsValidActionUIManager())
	{
		return;
	}
	const int32 Level = GetCurrentLevel();
	const uint8 Packed = M_NetExperience.Get(RTSNetExperience::Pack(Level, 0.f));
	// Keep the previous complete pair until both rows arrive. A new selection cannot retain another unit's bar.
	if (not bNewSelection && (not M_NetExperience.IsSet() || not RTSNetExperience::Matches(Packed, Level)))
	{
		return;
	}
	const float Fraction = RTSNetExperience::FractionOf(Packed, Level);
	const int32 Base = FMath::Max(0, GetCumulativeExperienceNeededForLevel(Level));
	const int32 Next = FMath::Max(Base, GetCumulativeExperienceNeededForLevel(Level + 1));
	const int32 Estimate = Base + FMath::RoundToInt((Next - Base) * Fraction);
	M_ActionUIManager->UpdateExperienceBar(Fraction, Estimate, Next, Level, GetLevelCount(), GetVeterancyIconSet());
	if (M_NetExperience.IsSet() && RTSNetExperience::Matches(Packed, Level))
	{
		FRTSNetCues::Proof(GetOwner(), TEXT("Experience"), FString::FromInt(Packed));
	}
}

/** @brief Supply the selection bar without running promotion callbacks or awarding experience on copies. */
struct FRTSExperienceLook
{
	static int32 Read(const AActor& Actor, uint8, const TArrayView<uint8> Out)
	{
		const auto* const Experience = Actor.FindComponentByClass<URTSExperienceComp>();
		if (not IsValid(Experience) || Out.IsEmpty())
		{
			return 0;
		}
		if (FRTSNetRole::GetIsConnectedClient(Actor))
		{
			if (not Experience->M_NetExperience.IsSet())
			{
				return 0;
			}
			Out[0] = Experience->M_NetExperience.GetValue();
			return sizeof(uint8);
		}
		if (not Experience->GetLevelCount() || (not FRTSPlayers::IsHumanPlayer(FRTSPlayers::GetOwningPlayerOfActor(&Actor))
			&& not FRTSNetFeedback::Allowed(&Actor)))
		{
			return 0;
		}
		Out[0] = Experience->PackExperience();
		return sizeof(uint8);
	}

	static void Apply(AActor& Actor, const TConstArrayView<uint8> Bytes, float)
	{
		if (Bytes.Num() != sizeof(uint8) || not FRTSNetRole::GetIsConnectedClient(Actor))
		{
			return;
		}
		auto* Experience = Actor.FindComponentByClass<URTSExperienceComp>();
		if (not IsValid(Experience) && Actor.IsA<ABuildingExpansion>())
		{
			// Unlisted armed expansions may create this only on their first kill on the host.
			Experience = NewObject<URTSExperienceComp>(&Actor);
			if (not IsValid(Experience))
			{
				return;
			}
			Actor.AddInstanceComponent(Experience);
			Experience->RegisterComponent();
		}
		if (not IsValid(Experience))
		{
			return;
		}
		Experience->M_NetExperience = Bytes[0];
		// Expansions present their three ranks through the building look, outside NetCopy_ApplyLevel.
		if (Actor.IsA<ABuildingExpansion>())
		{
			Experience->M_UnitExperience.M_CurrentLevel = RTSNetExperience::LevelOf(Bytes[0]);
		}
		Experience->NetCopy_UpdateExperienceUI();
	}
};

namespace
{
	const bool RegisteredExperienceLook = []()
	{
		FRTSNetLookFields::Register(ERTSNetLookField::Experience, FRTSExperienceLook::Read, FRTSExperienceLook::Apply);
		return true;
	}();
}
