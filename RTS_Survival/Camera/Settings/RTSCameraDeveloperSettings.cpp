// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#include "RTSCameraDeveloperSettings.h"

#include "Engine/StaticMesh.h"

FRTSCameraTuningSettings FRTSCameraTuningSettings::MakeCinematicDefaults()
{
	FRTSCameraTuningSettings CinematicDefaults = FRTSCameraTuningSettings();
	CinematicDefaults.M_MinZoomLimit = 50.f;
	CinematicDefaults.M_MaxZoomLimit = 6000.f;
	CinematicDefaults.M_ZoomSpeed = 150.f;
	CinematicDefaults.M_CameraPitchLimit = 30.f;
	CinematicDefaults.M_CameraPanSpeed = 5.f;
	CinematicDefaults.M_DefaultCameraMovementSpeed = 15.f;
	CinematicDefaults.M_DefaultModifierCameraMovementSpeed = 1.f;
	return CinematicDefaults;
}

URTSCameraDeveloperSettings::URTSCameraDeveloperSettings()
{
	CategoryName = TEXT("RTS");
	SectionName = TEXT("Camera");
	InitDefaultTerrainFollowGroundMeshes();
}

void URTSCameraDeveloperSettings::InitDefaultTerrainFollowGroundMeshes()
{
	// The broken A4 viaduct on the Ore Mountains map: its piers and ends stand 8-11 m tall, and units drive under the
	// spur's arches, so the pieces keep BlockAll and only the camera rides over them. The flat rubble fans are left out.
	const TCHAR* const A4ViaductFolder = TEXT("/Game/RTS_Survival/Blueprints/Environment/OreMountains/A4Viaduct/");
	const TCHAR* const A4ViaductMeshNames[] = {
		TEXT("SM_A4Viaduct_P1_SouthEnd"), TEXT("SM_A4Viaduct_P2_SouthPier"), TEXT("SM_A4Viaduct_P3_NorthPier"),
		TEXT("SM_A4Viaduct_P4_NorthEnd"), TEXT("SM_A4Viaduct_R1_SouthSpan"), TEXT("SM_A4Viaduct_R2_NorthSpan"),
		TEXT("SM_A4Viaduct_Spur_Kurve")
	};
	for (const TCHAR* const MeshName : A4ViaductMeshNames)
	{
		const FString MeshPath = FString::Printf(TEXT("%s%s.%s"), A4ViaductFolder, MeshName, MeshName);
		M_TerrainFollowGroundMeshes.Add(TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(MeshPath)));
	}
	// The three crossings of the dry Seine on Coop_Paris: without them the camera sinks to the river bed below the deck.
	const TCHAR* const ParisDeckPaths[] = {
		TEXT("/Game/RTS_Survival/Blueprints/Environment/Paris/Tower/Mesh/SM_ParisTower_DeckA.SM_ParisTower_DeckA"),
		TEXT("/Game/RTS_Survival/Blueprints/Environment/Paris/Tower/Mesh/SM_ParisTower_DeckB.SM_ParisTower_DeckB"),
		TEXT("/Game/RTS_Survival/Blueprints/Environment/Paris/Seine/Meshes/SM_PSeine_BirHakeim_Deck.SM_PSeine_BirHakeim_Deck"),
		TEXT("/Game/RTS_Survival/Blueprints/Environment/Paris/Seine/Meshes/SM_PSeine_Concorde_Deck.SM_PSeine_Concorde_Deck")
	};
	for (const TCHAR* const DeckPath : ParisDeckPaths)
	{
		M_TerrainFollowGroundMeshes.Add(TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(DeckPath)));
	}
}

const URTSCameraDeveloperSettings* URTSCameraDeveloperSettings::Get()
{
	return GetDefault<URTSCameraDeveloperSettings>();
}

const FRTSCameraTuningSettings& URTSCameraDeveloperSettings::GetActiveCameraSettings() const
{
	return bM_UseCinematicCameraSettings ? M_CinematicCameraSettings : M_GameplayCameraSettings;
}
