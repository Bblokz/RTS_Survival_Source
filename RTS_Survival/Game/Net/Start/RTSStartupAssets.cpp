#include "RTSMapInventory.h"

void GatherCoopConstructionAssets(TSet<FSoftObjectPath>& Paths);

#include "Engine/AssetManager.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Enemy/Skirmish/Walls/SkirmishWallComponent.h"
#include "RTS_Survival/Units/Tanks/VehicleCrush/RTSVehicleCrushSettings.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "NiagaraSystem.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "PlatformFeatures.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Audio/Settings/RTSAudioDeveloperSettings.h"
#include "RTS_Survival/Behaviours/ProjectSettings/BehaviourButtonSettings.h"
#include "RTS_Survival/Environment/AmbientFx/RTSAmbientFxSettings.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/GameSettings/VeterancyFXSettings.h"
#include "RTS_Survival/GameUI/Healthbar/Healthbar_TargetTypeIconState/ProjectSettings/TargetTypeIconSettings.h"
#include "RTS_Survival/GameUI/IndicatorLamps/IndicatorLampSettings.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/RTSMinimapDeveloperSettings.h"
#include "RTS_Survival/GameUI/MiniMap/W_MiniMap.h"
#include "RTS_Survival/GameUI/Pooled_TimedProgressBars/Settings/RTSTimedProgressBarSettings.h"
#include "RTS_Survival/GameUI/Resources/WPlayerResource/W_PlayerResource.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutDataAsset.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutSettings.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderDeveloperSettings.h"
#include "RTS_Survival/Navigation/NavQueryFilterSettings/RTSNavQueryFilterSettings.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelAudioSubsystem.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelDebris.h"
#include "RTS_Survival/Units/Ragdoll/RTSRagdollSettings.h"
#include "RTS_Survival/Units/Variants/UnitVariantSettings.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Weapons/RTSWeaponVFXSettings/RTSWeaponVFXSettings.h"

namespace RTSStartupAssets
{
	using FPathsToLoad = TSet<FSoftObjectPath>;

	// Only inspect known startup providers. In particular never traverse map lists or instantiate a unit.
	void Gather(const UObject& Provider, FPathsToLoad& Paths)
	{
		for (FPropertyValueIterator It(FSoftObjectProperty::StaticClass(), Provider.GetClass(), &Provider); It; ++It)
		{
			const auto& Pair = *It;
			const auto* const Property = CastFieldChecked<FSoftObjectProperty>(Pair.Key);
			if (Property->HasAnyPropertyFlags(CPF_Transient | CPF_EditorOnly | CPF_Deprecated)
				|| Property->PropertyClass == UWorld::StaticClass())
			{
				continue;
			}
			const auto Path = Property->GetPropertyValue(Pair.Value).ToSoftObjectPath();
			if (Path.IsValid() && not Path.IsSubobject())
			{
				Paths.Add(Path);
			}
		}
	}

	FPathsToLoad Shared()
	{
		FPathsToLoad Paths;
		// Enemy controller initializes its ability templates immediately before placed squads start.
		Gather(*GetDefault<URTSGlobalAbilitySettings>(), Paths);
		Gather(*GetDefault<UVeterancyFXSettings>(), Paths);
		Gather(*GetDefault<URTSWeaponVFXSettings>(), Paths);
		Gather(*GetDefault<URTSRagdollSettings>(), Paths);
		Gather(*GetDefault<URTSNavQueryFilterSettings>(), Paths);
		Gather(*GetDefault<URTSCoverFinderDeveloperSettings>(), Paths);
		Gather(*GetDefault<URTSAudioDeveloperSettings>(), Paths);
		Gather(*GetDefault<URTSMinimapDeveloperSettings>(), Paths);
		Gather(*GetDefault<AFowManager>(), Paths);
		Gather(*GetDefault<URTSAmbientFxSettings>(), Paths);
		using namespace AddOnArmorPanelAudio;
		for (const TCHAR* const Sound : {LightSoundPath, MediumSoundPath, HeavySoundPath})
		{
			Paths.Add(FSoftObjectPath(Sound));
		}
		return Paths;
	}

	// What the Soviet AI builds and calls in. Its classes are native strings the inventory scan cannot see, so each
	// first building or reinforcement would otherwise load in the middle of the battle and stall the host.
	void GatherEnemyBase(FPathsToLoad& Paths)
	{
		GatherCoopConstructionAssets(Paths);
		Paths.Append(GetDefault<UShieldRailSettings>()->GetAssets());
		Gather(*GetDefault<USkirmishWallComponent>(), Paths);
		Gather(*GetDefault<URTSVehicleCrushSettings>(), Paths);
		Paths.Add(FSoftObjectPath(TEXT("/Game/RTS_Survival/Materials/LowPower/M_LowPower_Override.M_LowPower_Override")));
		for (const auto Kind : {ESkirmishWallPiece::Straight, ESkirmishWallPiece::FlagStraight,
			ESkirmishWallPiece::Corner, ESkirmishWallPiece::InnerCorner, ESkirmishWallPiece::Gate,
			ESkirmishWallPiece::HalfStraight, ESkirmishWallPiece::QuarterStraight})
		{
			Paths.Add(FSoftObjectPath(SkirmishWallLayout::GetPieceClassPath(Kind)));
		}
		Paths.Add(FSoftObjectPath(AddOnArmorPanelDebris::SystemPath));
		Paths.Add(FSoftObjectPath(TEXT("/Game/RTS_Survival/Blueprints/Player/EnemySkirmish/DA_SkirmishAIPersonalities.DA_SkirmishAIPersonalities")));
		for (const TCHAR* const Package : {
			TEXT("GroundVehicles/BaseAndNomadic/ChildBlueprints/RusHQ/Rus_HQ_Truck"),
			TEXT("GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Env_Dest_T34_76"),
			TEXT("Missions/MissionProps/FuelCrane/BP_MissionFuelCrane"),
			TEXT("Aircraft/RusAircraft/PE8Bomber/Rus_PE8_Aircraft_Transport"),
			TEXT("Squads/Rus/TankCrew/Rus_Inf_TankCrew_PPSH"),
			TEXT("Squads/Rus/TankCrew/Squad_Rus_TankCrew")})
		{
			Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/RTS_Survival/Blueprints/%s.%s_C"),
				Package, *FPaths::GetCleanFilename(FString(Package)))));
		}
	}

	void GatherHud(FPathsToLoad& Paths)
	{
		Paths.Add(FSoftObjectPath(TEXT("/Game/RTS_Survival/Blueprints/OutLineSystem/BP_Outliner_World_Actor.BP_Outliner_World_Actor_C")));
		Gather(*GetDefault<UBehaviourButtonSettings>(), Paths);
		Gather(*GetDefault<UIndicatorLampSettings>(), Paths);
		Gather(*GetDefault<UTargetTypeIconSettings>(), Paths);
		Gather(*GetDefault<URTSTimedProgressBarSettings>(), Paths);
		Gather(*GetDefault<UTrainingLayoutSettings>(), Paths);
		Gather(*GetDefault<UUnitVariantSettings>(), Paths);
		Paths.Add(FSoftObjectPath(TEXT("/Game/RTS_Survival/Blueprints/CardSystem/ProfileCardUI/Cards/DT_RTSCards.DT_RTSCards")));
		Gather(*GetDefault<UW_PlayerResource>(), Paths);
		Gather(*GetDefault<UW_MiniMap>(), Paths);
	}
}

void FRTSMapInventory::PrepareStartupAssets(const UWorld& World)
{
	using namespace RTSStartupAssets;
	auto Paths = Shared();
	// Set when this is a real co-op match; the load test runs the same enemy base on another map.
	bool bEnemyBase = Berlin.IsValid() || GetUsesCustomCoop(World);
#if RTS_WITH_MAP_TESTS
	bEnemyBase |= FParse::Param(FCommandLine::Get(), TEXT("NetSmokeCoopLoad"));
#endif
	if (bEnemyBase)
	{
		GatherEnemyBase(Paths);
	}
	const FString Map = UWorld::RemovePIEPrefix(FPackageName::GetShortName(World.GetOutermost()));
	Paths.Add(GetDefault<URTSAmbientFxSettings>()->GetSandMaskPath(Map));
	if (World.GetNetMode() != NM_DedicatedServer)
	{
		// Load the platform save provider without reading or applying the local profile.
		IPlatformFeaturesModule::Get().GetSaveGameSystem();
		GatherHud(Paths);
	}
	TArray<FSoftObjectPath> Available;
	for (const FSoftObjectPath& Path : Paths)
	{
		// Some maps have no baked mask and intentionally use the live trace fallback.
		if (Path.IsValid() && (Path.ResolveObject() || FPackageName::DoesPackageExist(Path.GetLongPackageName())))
		{
			Available.Add(Path);
		}
	}
	if (Available.IsEmpty())
	{
		return;
	}
	M_StartupLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Available, FStreamableDelegate());
	if (not M_StartupLoad)
	{
		Failure = {TEXT("StartupAssets"), TEXT("queued"), TEXT("failed")};
	}
}

bool FRTSMapInventory::StartupAssetsReady()
{
	if (not M_StartupLoad)
	{
		return true;
	}
	if (not M_StartupLoad->HasLoadCompleted())
	{
		return false;
	}
	TArray<UObject*> Loaded;
	M_StartupLoad->GetLoadedAssets(Loaded);
#if WITH_EDITOR
	// A completed async package can still be building its mesh or emitter data in an uncooked game.
	for (auto* const Asset : Loaded)
	{
		auto* const System = Cast<UNiagaraSystem>(Asset);
		const auto* const Mesh = Cast<USkeletalMesh>(Asset);
		if ((System && System->HasOutstandingCompilationRequests() && not System->PollForCompilationComplete()) || (Mesh && Mesh->IsCompiling()))
		{
			return false;
		}
	}
#endif
	M_Resident.Add(MoveTemp(M_StartupLoad));
	// The training layout provides the HUD texture table through another soft reference.
	for (const auto* const Asset : Loaded)
	{
		const auto* const Layout = Cast<UTrainingLayoutDataAsset>(Asset);
		if (not Layout || Layout->TrainingOptionIconTable.IsNull())
		{
			continue;
		}
		M_StartupLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			Layout->TrainingOptionIconTable.ToSoftObjectPath(), FStreamableDelegate());
		if (not M_StartupLoad)
		{
			Failure = {TEXT("StartupAssets"), TEXT("icon_table"), TEXT("failed")};
		}
		return false;
	}
	return true;
}

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSStartupProvidersTest, "RTS.Net.Start.StartupProviders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSStartupProvidersTest::RunTest(const FString&)
{
	const auto Assets = RTSStartupAssets::Shared();
	TestTrue(TEXT("enemy templates"), Assets.Contains(
		GetDefault<URTSGlobalAbilitySettings>()->GlobalAbilityDataAsset.ToSoftObjectPath()));
	TestTrue(TEXT("first salvo"), Assets.Contains(
		GetDefault<URTSWeaponVFXSettings>()->TankShellTrailNiagaraSystem.ToSoftObjectPath()));
	TestTrue(TEXT("crew mesh"), Assets.Contains(
		GetDefault<URTSRagdollSettings>()->GermanCrew.Mesh.ToSoftObjectPath()));
	for (const auto& Entry : GetDefault<URTSCoverFinderDeveloperSettings>()->M_SocketCoverActorClasses)
	{
		TestTrue(TEXT("socket cover class"), Assets.Contains(Entry.ActorClass.ToSoftObjectPath()));
	}
	for (const auto& Map : GetDefault<URTSAmbientFxSettings>()->ExcludedMaps)
	{
		TestFalse(TEXT("no excluded maps"), Assets.Contains(Map.ToSoftObjectPath()));
	}
	return true;
}
#endif
