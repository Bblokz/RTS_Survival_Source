// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;

public class RTS_Survival : ModuleRules
{
	public RTS_Survival(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"AIModule",
			"NavigationSystem",
			"ChaosVehicles",
			"GeometryCollectionEngine",
			"GameplayTasks",
			"Navmesh",
			"MoviePlayer",
			"Chaos",
			"Landscape",
			"FieldSystemEngine",
			"PhysicsCore",
			"PCG",
			"DeveloperSettings",
			"GameplayTags",
			"MovieScene",
			"UMG",
			// Needed for UGameMapsSettings (EngineSettings/GameMapsSettings.h) used to read the project's default map when exiting to main menu.
			"EngineSettings",
			//// Saviour runtime headers expose JSON types and use JsonObjectConverter.
			//"Json",
			//"JsonUtilities"
		});

		AddEngineThirdPartyPrivateStaticDependencies(Target, "OpenSSL");
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicSystemLibraries.Add("Crypt32.lib");
			// The world builder reads the player's mp3, m4a, flac and wma files with Windows. Delayed, because Windows N has no
			// Media Foundation and the game has to start there too.
			PublicSystemLibraries.AddRange(new string[] { "mfplat.lib", "mfreadwrite.lib", "mfuuid.lib", "ole32.lib" });
			PublicDelayLoadDLLs.AddRange(new string[] { "mfplat.dll", "mfreadwrite.dll" });
		}
		// Imported sounds of the world builder: Opus in the map file, Ogg from the player's files.
		AddEngineThirdPartyPrivateStaticDependencies(Target, "libOpus");

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Niagara",
			"NetCore",
			"AsyncTickPhysics",
			"Slate",
			"SlateCore",
			// FDisplayMetrics (RTSGameUserSettings native-resolution cap).
			"ApplicationCore",
			"ProtoAnimatedText",
			"Json",
			"RenderCore",
			"RHI",
			"MovieSceneCapture",
			"AudioMixer",
			"VorbisAudioDecoder", "AudioExtensions",
			"EnhancedInput",
			// Shorts creator (Source/RTS_Survival/Shorts): drives Movie Render Queue from a -game process and
			// reads its Job.json with the JSON object converter.
			"MovieRenderPipelineCore",
			"MovieRenderPipelineRenderPasses",
			// UI renderer pass: floating combat texts are screen-space widgets.
			"MovieRenderPipelineSettings",
			"LevelSequence",
			"MovieSceneTracks",
			"CinematicCamera",
			"JsonUtilities",
			// V2 rocket crater rim: a ring of earth built at the blast to follow the ground under it.
			"ProceduralMeshComponent",
			//// Saviour-added:
			//"GameFeatures",
			//"GameplayAbilities",
			//"CustomizableObject"
		});

		if (Target.bBuildEditor)
		{
			// Landscape height editing updates any foliage attached to the modified terrain.
			PrivateDependencyModuleNames.Add("Foliage");
			// NiagaraEditor: the authoring step of the trace impact Niagara system edits emitter graphs.
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "AssetRegistry", "BlueprintGraph", "NiagaraEditor" });
			// Sequencer: NiagaraEditorUtilities.h (impact Niagara system authoring) includes Sequencer headers.
			PrivateDependencyModuleNames.Add("Sequencer");
			// PlanarCut and Voronoi: RTS.Aircraft.BuildCrashCollections fractures the aircraft into their crash pieces.
			PrivateDependencyModuleNames.AddRange(new string[] { "PlanarCut", "Voronoi" });
			// MeshDescription: the ragdoll pose bake (Units/Ragdoll/Tests/CorpsePoseBaker) builds static meshes.
			PrivateDependencyModuleNames.AddRange(new string[] { "MeshDescription", "StaticMeshDescription" });
			// MaterialEditor: RTS.AddOnArmor.BuildPanelHull adds the panel mask to a copy of the hull master material.
			PrivateDependencyModuleNames.Add("MaterialEditor");
			// PhysicsUtilities: the ragdoll physics fit commandlet refits capsules to a soldier's mesh.
			PrivateDependencyModuleNames.AddRange(new string[] { "PhysicsUtilities", "MeshUtilitiesCommon" });
		}

		// Uncomment if you are using online features
		PrivateDependencyModuleNames.AddRange(new string[] { "OnlineSubsystem", "OnlineSubsystemUtils" });
		DynamicallyLoadedModuleNames.Add("OnlineSubsystemNull");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
