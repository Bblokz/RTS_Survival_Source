// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;
using System.Collections.Generic;

public class RTS_SurvivalShippingGCStressTarget : TargetRules
{
	public RTS_SurvivalShippingGCStressTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V4;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "RTS_Survival", "RTSGCStress" });

		GlobalDefinitions.Add("RTS_WITH_SHIPPING_MAP_TESTS=1");
		GlobalDefinitions.Add("RTS_WITH_ENEMY_AI_SHIPPING_TESTS=1");
		// The map smoke tests and command-line validators (RTSMapTests.h) default to non-shipping builds only;
		// this target compiles them into its Shipping executable too. The regular RTS_Survival target never sees it.
		GlobalDefinitions.Add("RTS_WITH_MAP_TESTS=1");
		// A Shipping build ignores the map URL on the command line (GameInstance.cpp); the map tests start one.
		GlobalDefinitions.Add("UE_ALLOW_MAP_OVERRIDE_IN_SHIPPING=1");
		// The added definition changes the global environment, so every configuration (also a DebugGame
		// package for debugging the tests) needs its own build environment.
		BuildEnvironment = TargetBuildEnvironment.Unique;

		if (Configuration == UnrealTargetConfiguration.Shipping)
		{
			bUseChecksInShipping = false;
			bUseLoggingInShipping = true;
		}
	}
}
