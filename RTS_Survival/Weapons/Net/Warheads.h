// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Weapons/Net/WeaponReplayMath.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Environment/ImpactDecals/LandscapeImpactDecalSubsystem.h"
#include "LandscapeProxy.h"

namespace RTSWeaponReplay
{
	inline void NoteWarhead(AActor& Actor, const uint16 Shot, const FHitResult& Hit, const uint8 Surface)
	{
		FRTSNetShellImpact Impact;
		Impact.World = Actor.GetWorld();
		Impact.Position = Hit.ImpactPoint;
		Impact.Normal = Hit.ImpactNormal;
		Impact.Surface = Surface;
		Impact.Result = Cast<ALandscapeProxy>(Hit.GetActor()) ? ERTSNetShellResult::ExplodedGround : ERTSNetShellResult::ExplodedActor;
		if (IsValid(Hit.GetActor()))
		{
			Impact.Target = FRTSNetEventNotes::AddressOf(*Hit.GetActor());
		}
		FRTSNetEventNotes::NoteShellImpact(Shot, Impact);
	}

	inline void Crater(AActor& Actor, const FWeaponData& Data, const FRTSNetShellImpact& Impact, AActor* Target)
	{
		if (Data.TNTExplosiveGrams > 0.f)
		{
			ULandscapeImpactDecalSubsystem::RequestBombImpactDecal(&Actor, Data.WeaponName, Data.TNTExplosiveGrams,
			                                                       Impact.Position, Impact.Normal, Target);
			return;
		}
		ULandscapeImpactDecalSubsystem::RequestImpactDecal(&Actor, Data.WeaponCalibre, Impact.Position, Impact.Normal, Target);
	}
}
