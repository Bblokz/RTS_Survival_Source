// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "NavLinkComponent.h"
#include "BridgeNavLinkComponent.generated.h"

/**
 * @brief Navmesh links over a laid bridge, made at runtime. Links count as dynamic modifiers, so they work with this
 * project's RuntimeGeneration=DynamicModifiersOnly, where new geometry would not.
 * @note First use of navigation links in the project.
 */
UCLASS(ClassGroup = (Navigation))
class UBridgeNavLinkComponent : public UNavLinkComponent
{
	GENERATED_BODY()

public:
	UBridgeNavLinkComponent(const FObjectInitializer& ObjectInitializer);

	/** @param NewLinks Both ends in this component's space; an empty list takes the links out of the navmesh. */
	void SetBridgeLinks(const TArray<FNavigationLink>& NewLinks);
};
