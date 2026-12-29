// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "VelbertAuthoring.generated.h"

class UBlueprint;
class UPrimitiveComponent;

/**
 * @brief Lets the scripts in Tools/VelbertMap/mission/content make what Python cannot: stage graphs and single instanced
 * objects such as mission triggers. Does nothing outside the editor.
 * @note UCoopBerlinAuthoring already writes properties and instanced arrays; the scripts use it next to this one.
 */
UCLASS()
class UVelbertAuthoring : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * @brief Draws the event graph of a stage Blueprint, compiles and saves it. A second call replaces the first graph.
	 * @param Blueprint A child of UVelbertStage below the Velbert mission folder; anything else is refused.
	 * @param SpecJson One entry of "stages" in stages.json (variables, events).
	 * @return Empty on success, otherwise one problem per line. With problems nothing is saved.
	 */
	UFUNCTION(BlueprintCallable, Category = "Velbert|Authoring")
	static FString BuildStageGraph(UBlueprint* Blueprint, const FString& SpecJson);

	/**
	 * @brief Puts a new instanced object into a single object property, as picking a class in the details panel does.
	 * @param Owner Object that owns the property.
	 * @param PropertyName An instanced object property, for example MissionTrigger.
	 * @param Class Class of the new object; none clears the property.
	 * @return The new object, or none when the property does not take this class.
	 */
	UFUNCTION(BlueprintCallable, Category = "Velbert|Authoring")
	static UObject* SetInstanced(UObject* Owner, const FString& PropertyName, UClass* Class);

	/**
	 * @brief Gives a floor mesh the collision of a landscape: units and clicks find it and buildings may stand on it.
	 * @param Floor The mesh of a flat test floor.
	 */
	UFUNCTION(BlueprintCallable, Category = "Velbert|Authoring")
	static void MakeGround(UPrimitiveComponent* Floor);

	/** @return One line per node of the event graph (title, place), to compare two builds of the same graph. */
	UFUNCTION(BlueprintCallable, Category = "Velbert|Authoring")
	static FString DescribeGraph(UBlueprint* Blueprint);
};
