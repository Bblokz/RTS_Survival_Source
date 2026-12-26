// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderAtmosphere.h"

#include "Engine/World.h"
#include "RTS_Survival/Game/GameState/GameExplosionManager/ExplosionManager.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSCameraShakeSubsystem.h"
#include "RTS_Survival/Subsystems/FireSubsystem/ERTSFireType.h"
#include "RTS_Survival/Subsystems/FireSubsystem/FRTSFireEffectParams.h"
#include "RTS_Survival/Subsystems/FireSubsystem/RTSFireSubsystem.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "WorldBuilderMapLook.h"
#include "WorldBuilderMissionSubsystem.h"
#include "WorldBuilderPlaySubsystem.h"
#include "WorldBuilderTriggerEffects.h"

namespace WorldBuilderAtmospherePrivate
{
	using EKind = EWorldBuilderStatementKind;

	/** What the game shows for a size, and the calibre that shakes the camera as much. */
	struct FExplosion
	{
		ERTS_ExplosionType Type = ERTS_ExplosionType::Medium;
		int32 CalibreMm = 0;
	};

	FExplosion GetExplosion(const EWorldBuilderExplosionSize Size)
	{
		switch (Size)
		{
		case EWorldBuilderExplosionSize::Small: return {ERTS_ExplosionType::Small, 75};
		case EWorldBuilderExplosionSize::Large: return {ERTS_ExplosionType::Large, 210};
		case EWorldBuilderExplosionSize::Huge: return {ERTS_ExplosionType::Huge, 380};
		default: return {ERTS_ExplosionType::Medium, 120};
		}
	}

	ERTSFireType GetFire(const EWorldBuilderFireSize Size)
	{
		switch (Size)
		{
		case EWorldBuilderFireSize::Small: return ERTSFireType::SmallOptim;
		case EWorldBuilderFireSize::Large: return ERTSFireType::LargeOptim;
		default: return ERTSFireType::Medium;
		}
	}

	FWorldBuilderLighting GetLighting(const FWorldBuilderStatement& Action)
	{
		constexpr float Percent = 0.01f;
		FWorldBuilderLighting Lighting;
		Lighting.bIsCustom = true;
		Lighting.SunYaw = static_cast<float>(Action.SunYaw);
		Lighting.SunHeight = static_cast<float>(Action.SunHeight);
		Lighting.SunBrightness = static_cast<float>(Action.SunBrightness) * Percent;
		Lighting.FogDensity = static_cast<float>(Action.MapFog) * Percent;
		return Lighting;
	}

	/** Does what is about the light, the lamps, the fog and the background sounds. */
	bool TryChangeLook(FWorldBuilderMapLook& Look, const FWorldBuilderMission& Mission, const FWorldBuilderStatement& Action,
	                   const FWorldBuilderShownAction& Shown)
	{
		const FWorldBuilderPoint* const Region = Mission.FindRegion(Action.PointKey);
		const FWorldBuilderPoint Nowhere;
		switch (Action.Kind)
		{
		case EKind::PlayAmbience:
			Look.PlayAmbience(Action.Ambience);
			return true;
		case EKind::StopAmbience:
			Look.PlayAmbience(EWorldBuilderAmbience::None);
			return true;
		case EKind::ChangeLight:
			// The seconds that are left, for somebody who comes in the middle of it or later.
			Look.ChangeLight(GetLighting(Action), Shown.Numbers.IsEmpty() ? 0.f : static_cast<float>(Shown.Numbers.Last()));
			return true;
		case EKind::TurnLightsOn:
		case EKind::TurnLightsOff:
			Look.TurnLamps(Region ? *Region : Nowhere, Action.Kind == EKind::TurnLightsOn);
			return true;
		case EKind::ShowFog:
		case EKind::RemoveFog:
			Look.ShowFog(Region ? *Region : Nowhere, Action.Kind == EKind::ShowFog);
			return true;
		default:
			return false;
		}
	}
}

bool WorldBuilderAtmosphere::TryShow(UWorld& World, const FWorldBuilderMission& Mission, const FWorldBuilderStatement& Action,
                                     const FWorldBuilderShownAction& Shown)
{
	using namespace WorldBuilderAtmospherePrivate;
	UWorldBuilderPlaySubsystem* const Play = World.GetSubsystem<UWorldBuilderPlaySubsystem>();
	if (IsValid(Play) && TryChangeLook(Play->GetMapLook(), Mission, Action, Shown))
	{
		return true;
	}
	UWorldBuilderMissionSubsystem* const Match = World.GetSubsystem<UWorldBuilderMissionSubsystem>();
	if (not IsValid(Match))
	{
		return false;
	}
	if (Action.Kind == EKind::BattleMusic)
	{
		Match->GetScreen().SetMusicFollowsBattle(World, Action.Switch == EWorldBuilderSwitch::On);
		return true;
	}
	if (Action.Kind == EKind::ShakeCamera)
	{
		Match->GetScreen().Shake(World);
		return true;
	}
	if (Action.Kind == EKind::HoldCamera)
	{
		Match->GetScreen().HoldView(World, Action.Seconds);
		return true;
	}
	return false;
}

bool WorldBuilderAtmosphere::TryShowAt(const UWorld& World, const FVector& Place, const FWorldBuilderStatement& Action)
{
	using namespace WorldBuilderAtmospherePrivate;
	if (Action.Kind == EKind::ShowExplosion)
	{
		ShowExplosion(World, Place, Action.ExplosionSize);
		return true;
	}
	if (Action.Kind == EKind::ShowFire)
	{
		ShowFire(World, Place, Action.FireSize, Action.Seconds);
		return true;
	}
	return false;
}

void WorldBuilderAtmosphere::ShowExplosion(const UWorld& World, const FVector& Place, const EWorldBuilderExplosionSize Size)
{
	const auto Explosion = WorldBuilderAtmospherePrivate::GetExplosion(Size);
	if (UGameExplosionsManager* const Explosions = FRTS_Statics::GetGameExplosionsManager(&World); IsValid(Explosions))
	{
		constexpr bool bPlaysSound = true;
		Explosions->SpawnRTSExplosionAtLocation(Explosion.Type, Place, bPlaysSound);
	}
	URTSCameraShakeSubsystem* const Shakes = World.GetSubsystem<URTSCameraShakeSubsystem>();
	if (not IsValid(Shakes))
	{
		return;
	}
	FRTSCameraShakeRequest Request;
	Request.M_WorldLocation = Place;
	Request.M_CalibreMm = Explosion.CalibreMm;
	Request.M_EventType = ERTSCameraShakeEventType::Explosion;
	Shakes->RequestExplosionShake(Request);
}

void WorldBuilderAtmosphere::ShowFire(const UWorld& World, const FVector& Place,
                                      const EWorldBuilderFireSize Size, const float Seconds)
{
	URTSFireSubsystem* const Fires = World.GetSubsystem<URTSFireSubsystem>();
	if (not IsValid(Fires))
	{
		return;
	}
	const ERTSFireType Type = WorldBuilderAtmospherePrivate::GetFire(Size);
	(void)Fires->SpawnFireAtLocation(Type, Seconds, Place, FVector::OneVector, FRTSFireEffectParams());
}
