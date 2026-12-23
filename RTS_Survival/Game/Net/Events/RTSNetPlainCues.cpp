// Copyright (C) Bas Blokzijl - All rights reserved.

#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetLoadedAsset.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/AnimatedIconTypes.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalIcons/AnimatedIconWidgetPoolManager.h"
#include "RTS_Survival/PickupItems/Items/ResourcePickup/ResourcePickup.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

/** The guest's side of cues that need nothing but the unit's own settings or one loaded asset. */
namespace RTSNetPlainCues
{
	void Heal(const FRTSNetCuePlayArgs& Args)
	{
		auto* const Icons = FRTS_Statics::GetVerticalAnimatedIconWidgetPoolManager(&Args.World);
		if (Args.bEndStateOnly || not IsValid(Args.Target) || not IsValid(Icons))
		{
			return;
		}
		Icons->ShowAnimatedIconAttachedToActor(ERTSVerticalAnimatedIcon::Healing, Args.Target,
		                                       FVector(0.f, 0.f, Args.Cue.Amount));
	}

	void Effect(const FRTSNetCuePlayArgs& Args)
	{
		if (Args.bEndStateOnly || not Args.Cue.Point.IsSet())
		{
			return;
		}
		if (auto* const System = RTSNetLoadedAsset::Find<UNiagaraSystem>(Args.Cue.Amount))
		{
			const FRotator Turned(0.f, FRotator::DecompressAxisFromByte(Args.Cue.Param), 0.f);
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(&Args.World, System, Args.Cue.Point.GetValue(), Turned);
		}
	}

	void Sound(const FRTSNetCuePlayArgs& Args)
	{
		if (Args.bEndStateOnly || not Args.Cue.Point.IsSet())
		{
			return;
		}
		if (auto* const Wave = RTSNetLoadedAsset::Find<USoundBase>(Args.Cue.Amount))
		{
			UGameplayStatics::PlaySoundAtLocation(&Args.World, Wave, Args.Cue.Point.GetValue());
		}
	}

	void Rearmed(const FRTSNetCuePlayArgs& Args)
	{
		const auto* const Aircraft = Cast<AAircraftMaster>(Args.Target);
		if (IsValid(Aircraft) && not Args.bEndStateOnly)
		{
			Aircraft->NetCopy_PlayRearmed(Args.Cue.Param != 0);
		}
	}

	void DroppedOff(const FRTSNetCuePlayArgs& Args)
	{
		if (not Args.bEndStateOnly && Args.Cue.Point.IsSet())
		{
			AAircraftMaster::NetCopy_PlayDropOff(Args.World, Args.Cue.Amount, Args.Cue.Point.GetValue());
		}
	}

	void PickedUp(const FRTSNetCuePlayArgs& Args)
	{
		const auto* const Squad = Cast<ASquadController>(Args.Target);
		if (IsValid(Squad) && not Args.bEndStateOnly)
		{
			Squad->PlayPickupSound(nullptr);
		}
	}

	void Heat(const FRTSNetCuePlayArgs& Args)
	{
		auto* const Health = IsValid(Args.Target) ? Args.Target->FindComponentByClass<UHealthComponent>() : nullptr;
		if (IsValid(Health) && not Args.bEndStateOnly)
		{
			Health->NetCopy_ShowFireHeat(float(Args.Cue.Param) / MAX_uint8);
		}
	}

	const bool Registered = []
	{
		FRTSNetCues::Register(ERTSNetCue::HealIcon, Heal);
		FRTSNetCues::Register(ERTSNetCue::EffectAt, Effect);
		FRTSNetCues::Register(ERTSNetCue::SoundAt, Sound);
		FRTSNetCues::Register(ERTSNetCue::ResourceGain, AResourcePickup::NetCopy_ShowGain);
		FRTSNetCues::Register(ERTSNetCue::AircraftRearmed, Rearmed);
		FRTSNetCues::Register(ERTSNetCue::WeaponPickedUp, PickedUp);
		FRTSNetCues::Register(ERTSNetCue::AircraftDropOff, DroppedOff);
		FRTSNetCues::Register(ERTSNetCue::FireHeat, Heat);
		return true;
	}();
}
