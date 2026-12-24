// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NetAbilityLooks.generated.h"

class UGlobalAbility;
enum class EGlobalAbility : uint8;

/**
 * @brief Lets a guest show global abilities that nobody in its own world has loaded.
 * A guest only loads the kit of its own commander. The other player usually has another commander, so the settings of
 * their abilities (marker smoke, flares, strikes) come from copies of the templates that live as long as this world.
 */
UCLASS()
class UNetAbilityLooks : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * @brief Get settings to play a cast with. The copy has no manager and must never be executed.
	 * @param Type Ability that was cast.
	 * @return The copy, or nullptr when the ability data asset has no template for this type.
	 */
	UGlobalAbility* FindOrCopy(EGlobalAbility Type);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	// Destroying an ability removes its markers and cancels its loads, so every copy is kept until the world ends.
	UPROPERTY(Transient)
	TMap<EGlobalAbility, TObjectPtr<UGlobalAbility>> M_Copies;
};
