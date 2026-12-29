// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RuinWalkMeshComponent.h"

#include "AI/Navigation/NavigationRelevantData.h"
#include "AI/Navigation/NavigationTypes.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

namespace RuinWalkMeshConstants
{
	// Between the soldiers' agent radius (35) and the light tanks' (120), cm.
	constexpr float MaxInfantryAgentRadius = 80.f;
}

URuinWalkMeshComponent::URuinWalkMeshComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	Mobility = EComponentMobility::Movable;
	bHiddenInGame = true;
	SetVisibleFlag(false);
	CastShadow = false;
	bReceivesDecals = false;
	SetGenerateOverlapEvents(false);
	SetUpWalkCollision();
	SetCanEverAffectNavigation(true);
}

void URuinWalkMeshComponent::OnRegister()
{
	// Blueprint templates may carry an older collision set-up.
	SetUpWalkCollision();
	Super::OnRegister();
}

void URuinWalkMeshComponent::SetUpWalkCollision()
{
	// Queries only: vehicle chassis are simulated bodies and share the soldiers' object channels, so a physics shape would
	// stop them. Soldiers walk by sweeps.
	BodyInstance.SetCollisionEnabled(ECollisionEnabled::QueryOnly, false);
	BodyInstance.SetObjectType(ECC_WorldStatic);
	BodyInstance.SetResponseToAllChannels(ECR_Ignore);
	BodyInstance.SetResponseToChannel(COLLISION_OBJ_PLAYER, ECR_Block);
	BodyInstance.SetResponseToChannel(COLLISION_OBJ_ENEMY, ECR_Block);
	// What makes a component part of the navmesh.
	BodyInstance.SetResponseToChannel(ECC_Pawn, ECR_Block);
	// Move orders land on the floor under the cursor.
	BodyInstance.SetResponseToChannel(ECC_Visibility, ECR_Block);
	BodyInstance.SetResponseToChannel(COLLISION_OBJ_BUILDING_PLACEMENT, ECR_Overlap);
}

bool URuinWalkMeshComponent::GetIsInfantryNavigation(const FNavDataConfig* const NavConfig)
{
	return NavConfig != nullptr && NavConfig->AgentRadius < RuinWalkMeshConstants::MaxInfantryAgentRadius;
}

void URuinWalkMeshComponent::GetNavigationData(FNavigationRelevantData& Data) const
{
	Super::GetNavigationData(Data);
	Data.ShouldUseGeometryDelegate = FNavigationRelevantData::FFilterNavDataDelegate::CreateStatic(&URuinWalkMeshComponent::GetIsInfantryNavigation);
}
