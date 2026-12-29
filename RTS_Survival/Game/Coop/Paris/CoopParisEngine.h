// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

// Engine types that many gameplay headers use without including them. Include this right after the own header of a file,
// so that the file also compiles alone and not only behind others in a unity build.
// First: the engine headers behind it use it without including it.
#include "UObject/WeakObjectPtr.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SlateWrapperTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationSystem.h"
#include "NiagaraSystem.h"
#include "Sound/SoundCue.h"
#include "TimerManager.h"
