// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "RTS_Survival/Behaviours/Icons/BehaviourIcon.h"
#include "RTS_Survival/Behaviours/LifeTime/BehaviourLifeTime.h"
#include "RTS_Survival/Behaviours/BuffDebuffType/BuffDebuffType.h"

#include "BehaviourUIData.generated.h"

USTRUCT()
struct FBehaviourUIData
{
	GENERATED_BODY()

	UPROPERTY()
	EBehaviourIcon BehaviourIcon = EBehaviourIcon::None;

	UPROPERTY()
	FString TitleText;

	UPROPERTY()
	FString DescriptionText;
	
	UPROPERTY()
	EBehaviourLifeTime LifeTimeType = EBehaviourLifeTime::None;

	UPROPERTY()
	float TotalLifeTime = 0.f;
	
	UPROPERTY()
	EBuffDebuffType BuffDebuffType = EBuffDebuffType::Neutral;

	// The behaviour is on a unit with Soviet ranks, so its veterancy icon has to be the Soviet one.
	UPROPERTY()
	bool bUsesSovietRankIcons = false;
};
