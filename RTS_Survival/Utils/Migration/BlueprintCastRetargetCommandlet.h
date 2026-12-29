// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "BlueprintCastRetargetCommandlet.generated.h"

/**
 * @brief Points the cast nodes of one Blueprint at another class, keeps their wires, compiles and saves.
 * Variables of the Blueprint and reroute points on those wires that have the old class as their type change with them.
 * Use it to repair a Blueprint whose setup chain stops at a cast that can never succeed, without opening the editor.
 * Run with UnrealEditor-Cmd -run=BlueprintCastRetarget -Blueprint=<package> -From=<class path> -To=<class path>
 * [-Graph=<graph name>] [-DryRun].
 * @note Close the Blueprint in any open editor first: that editor keeps its own copy and saves over this one.
 */
UCLASS()
class UBlueprintCastRetargetCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UBlueprintCastRetargetCommandlet();

	virtual int32 Main(const FString& Params) override;
};
