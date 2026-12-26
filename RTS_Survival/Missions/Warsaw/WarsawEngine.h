// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

// Engine types that many gameplay headers use without including them. Include this right after the own header of a file,
// so that the file also compiles alone and not only behind others in a unity build.
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/TimerHandle.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationSystem.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "UObject/Class.h"
