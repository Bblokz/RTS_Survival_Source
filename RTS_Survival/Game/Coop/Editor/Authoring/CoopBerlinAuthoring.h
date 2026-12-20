#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CoopBerlinAuthoring.generated.h"

/**
 * @brief Lets the map scripts in Tools/Multiplayer/coop/berlin write content that Python cannot reach:
 * private or instanced properties, weak actor links and tagged marker components. Does nothing outside the editor.
 */
UCLASS()
class UCoopBerlinAuthoring : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * @brief Writes one property from Unreal's own text format.
	 * @param Target Asset, actor, component or class (a class means its defaults).
	 * @param Path Property name, or Struct.Member for a nested value.
	 * @param Text Value as a T3D export prints it.
	 * @return Empty on success, otherwise what went wrong.
	 */
	UFUNCTION(BlueprintCallable, Category="Coop|Authoring")
	static FString SetText(UObject* Target, const FString& Path, const FString& Text);

	UFUNCTION(BlueprintCallable, Category="Coop|Authoring")
	static FString GetText(UObject* Target, const FString& Path);

	/** @brief Adds an instanced object to an array property of its owner, as the details panel's plus button does. */
	UFUNCTION(BlueprintCallable, Category="Coop|Authoring")
	static UObject* AddInstanced(UObject* Owner, const FString& ArrayName, UClass* Class);

	/**
	 * @brief Adds one saved component to a placed actor.
	 * @param Owner Placed actor.
	 * @param Class Component class.
	 * @param Tag Component tag that the co-op code looks up, also used as name.
	 * @param World World transform.
	 */
	UFUNCTION(BlueprintCallable, Category="Coop|Authoring")
	static USceneComponent* AddMarker(AActor* Owner, TSubclassOf<USceneComponent> Class, FName Tag, const FTransform& World);

	/** @brief Creates or finds a Blueprint of a native parent at an exact package path. */
	UFUNCTION(BlueprintCallable, Category="Coop|Authoring")
	static UClass* MakeBlueprint(const FString& PackagePath, UClass* Parent);

	/** @return Distance to the landscape or static ground under a point, as a world height. */
	UFUNCTION(BlueprintCallable, Category="Coop|Authoring", meta=(WorldContext="Context"))
	static float GroundHeight(const UObject* Context, FVector2D Point, bool& bFound);

	/** @return First problem the match gate reports for the open map; empty when a match may start. */
	UFUNCTION(BlueprintCallable, Category="Coop|Authoring", meta=(WorldContext="Context"))
	static FString GateProblem(const UObject* Context, FString& OutDigest);
};
