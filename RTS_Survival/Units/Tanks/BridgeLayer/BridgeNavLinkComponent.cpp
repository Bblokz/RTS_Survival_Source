// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BridgeNavLinkComponent.h"

#include "NavigationSystem.h"

UBridgeNavLinkComponent::UBridgeNavLinkComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// The engine adds one default link in the constructor.
	Links.Reset();
	// Hangs on a bridge that is spawned at runtime; a less movable child would not attach to it.
	Mobility = EComponentMobility::Movable;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
}

void UBridgeNavLinkComponent::SetBridgeLinks(const TArray<FNavigationLink>& NewLinks)
{
	const bool bHadLinks = not Links.IsEmpty();
	Links = NewLinks;
	InitializeLinksAreaClasses();
	UpdateBounds();
	if (not IsRegistered())
	{
		return;
	}
	// The engine stores this once at registration, when the list is still empty, and then ignores every later update.
	bNavigationRelevant = IsNavigationRelevant();
	if (not bHadLinks && bNavigationRelevant)
	{
		UNavigationSystemV1::OnComponentRegistered(this);
		return;
	}
	if (bHadLinks && not bNavigationRelevant)
	{
		// Not relevant any more: take the old element out, which also marks its tiles for a rebuild.
		UNavigationSystemV1::OnComponentUnregistered(this);
		return;
	}
	UNavigationSystemV1::UpdateComponentInNavOctree(*this);
}
