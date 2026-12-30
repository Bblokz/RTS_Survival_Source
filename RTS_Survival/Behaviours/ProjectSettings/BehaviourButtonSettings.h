#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BehaviourButtonSettings.generated.h"

class UBehaviourIconStyleDataAsset;
struct FBehaviourIconWidgetStyle;
enum class EBehaviourIcon : uint8;

/**
 * @brief Project settings point behaviour widgets to the icon style Data Asset configured for this project.
 * Appears under Project Settings as: UI ► Behaviour Buttons.
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Behaviour Buttons"))
class UBehaviourButtonSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UBehaviourButtonSettings();

	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Behaviour Button Styles")
	TSoftObjectPtr<UBehaviourIconStyleDataAsset> BehaviourIconStyleDataAsset;

	// Replaces icons of the asset above on units with Soviet ranks. Only holds the icons that differ (the veterancy
	// ranks); keep them the same as the Rus rows of DT_VeterancyIcons, which the health bar and unit panel use.
	UPROPERTY(EditAnywhere, Config, BlueprintReadOnly, Category="Behaviour Button Styles")
	TSoftObjectPtr<UBehaviourIconStyleDataAsset> SovietBehaviourIconStyleDataAsset;

	/** Convenience accessor. */
	static const UBehaviourButtonSettings* Get()
	{
		return GetDefault<UBehaviourButtonSettings>();
	}

	const UBehaviourIconStyleDataAsset* GetBehaviourIconStyleDataAsset() const;

	/** @return The Soviet icon, or null when Soviet units use the normal icon for this behaviour. */
	const FBehaviourIconWidgetStyle* FindSovietIconStyle(EBehaviourIcon BehaviourIcon) const;
};
