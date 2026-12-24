// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Weapons/Net/NetAbilityLooks.h"
#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AirMinefield/AirDroppedMine.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ResourceDrop/ParachutedResourcePayload.h"
#include "RTS_Survival/Environment/Net/RTSNetWorldPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeSubsystem.h"
#include "RTS_Survival/GlobalAbilitySystem/EnemyAirWarnings/EnemyAirWarningSubsystem.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/RadixiteNuke/GA_RadixiteNuke.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/RadixiteNuke/RadixiteNuke.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Sonnengewehr/GA_Sonnengewehr.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/FireStrikes/GA_IncendiaryAirStrike.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/FlareCurtain/GA_FlareCurtain.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AirMinefield/GA_AirMinefield.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ResourceDrop/GA_ResourceDrop.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "EngineUtils.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Barrage/GA_Barrage.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace RTSWeaponReplay
{
	UGlobalAbility* Ability(UWorld* World, const uint8 Type)
	{
		// Reuse a lookup across the salvos of one barrage, without retaining its world across travel.
		static TWeakObjectPtr<UGlobalAbility> Cached[MAX_uint8 + 1];
		UGlobalAbility* const Previous = Cached[Type].Get();
		if (Previous && Previous->GetWorld() == World && uint8(Previous->GetAbilityType()) == Type)
		{
			return Previous;
		}
		// Enemy runs and the local panel can use different managers. Only live world instances have loaded settings.
		for (TObjectIterator<UGlobalAbility> It; It; ++It)
		{
			if (IsValid(*It) && not It->IsTemplate() && uint8(It->GetAbilityType()) == Type && It->GetWorld() == World)
			{
				Cached[Type] = *It;
				return *It;
			}
		}
		// Nobody here has it loaded: the other player has a commander with other abilities.
		auto* const Looks = World ? World->GetSubsystem<UNetAbilityLooks>() : nullptr;
		UGlobalAbility* const Copy = Looks ? Looks->FindOrCopy(EGlobalAbility(Type)) : nullptr;
		Cached[Type] = Copy;
		return Copy;
	}

	void Drop(UGlobalAbility* Settings, const FVector& Start, const FVector& End, const uint8 Player)
	{
		if (auto* Flare = Cast<UGA_FlareCurtain>(Settings))
		{
			Flare->NetCopy_Drop(Start, End, Player);
		}
		if (auto* Fire = Cast<UGA_IncendiaryAirStrike>(Settings))
		{
			Fire->NetCopy_Drop(Start, End, Player);
		}
	}

	void PlayAbility(const FRTSNetEventPlayArgs& Args)
	{
		FRTSNetEventBytes Reader(Args.Body, Args.NumBytes);
		const uint8 Flags = uint8(Reader.Take());
		const uint8 Type = uint8(Reader.Take());
		const uint8 Player = uint8(Reader.Take());
		const uint8 Variant = uint8(Reader.Take());
		const FVector Point = Reader.ReadPoint();
		const FVector End = (Flags & 1) ? Reader.ReadPoint() : Point;
		const uint8 Direction = (Flags & 2) ? uint8(Reader.Take()) : 0;
		if (not Reader.Good() || Args.bEndStateOnly)
		{
			return;
		}
		if (Flags & 2)
		{
			for (TActorIterator<ARadixiteNuke> It(Args.World); It; ++It)
			{
				It->NetCopy_Approach(Point, Direction);
			}
			return;
		}
		if (Type == MAX_uint8)
		{
			if (auto* Freeze = Args.World->GetSubsystem<UFreezeStrikeSubsystem>())
			{
				Freeze->NetCopy_Freeze(Point, Player);
			}
			return;
		}
		UGlobalAbility* Settings = Ability(Args.World, Type);
		if (Variant == 2)
		{
			if (const auto* Barrage = Cast<UGA_Barrage>(Settings))
			{
				Barrage->NetCopy_OffMapSound();
			}
			return;
		}
		if (Variant == 1)
		{
			Drop(Settings, Point, End, Player);
			return;
		}
		if (not FRTSPlayerStates::IsLocalPlayer(Args.World, Player))
		{
			if (auto* Warning = Args.World->GetSubsystem<UEnemyAirWarningSubsystem>())
			{
				Warning->OnEnemyAbilityExecuted(EGlobalAbility(Type));
			}
		}
		if (not IsValid(Settings))
		{
			return;
		}
		Settings->NetCopy_Marker((Point + End) * 0.5, Player);
		if (auto* Nuke = Cast<UGA_RadixiteNuke>(Settings))
		{
			Nuke->NetCopy_Strike(Point, End, Player);
		}
		if (auto* Beam = Cast<UGA_Sonnengewehr>(Settings))
		{
			Beam->NetCopy_Strike(Point, End, Player);
		}
	}

	void OneShot(const FRTSNetEventPlayArgs& Args)
	{
		RTSNetWorldPlayers::PlayOneShot(Args);
		FRTSNetEventBytes Reader(Args.Body, Args.NumBytes);
		const auto Kind = ERTSNetOneShot(Reader.Take());
		const uint8 Param = uint8(Reader.Take());
		const FVector Point = Reader.ReadPoint();
		if (not Reader.Good() || Args.bEndStateOnly)
		{
			return;
		}
		if (Kind == ERTSNetOneShot::Drop)
		{
			const FVector End = Reader.ReadPoint();
			auto* const AbilitySettings = Ability(Args.World, Param);
			if (const auto* const Mines = Cast<UGA_AirMinefield>(AbilitySettings))
			{
				Mines->NetCopy_Release(Point, End, Args.LateSeconds);
			}
			if (const auto* const Resources = Cast<UGA_ResourceDrop>(AbilitySettings))
			{
				Resources->NetCopy_Release(Point, End, Args.LateSeconds);
			}
			return;
		}
		if (Kind != ERTSNetOneShot::Landed)
		{
			return;
		}
		auto* Settings = Ability(Args.World, Param);
		if (auto* Minefield = Cast<UGA_AirMinefield>(Settings))
		{
			Minefield->NetCopy_Landing(Point);
		}
		if (auto* Supply = Cast<UGA_ResourceDrop>(Settings))
		{
			Supply->NetCopy_Landing(Point);
		}
	}

	template<typename TSettings>
	void Landing(const UObject* Context, const TSettings& Settings, const FVector& Point)
	{
		if (IsValid(Settings.LandingEffect))
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(Context, Settings.LandingEffect, Point);
		}
		if (IsValid(Settings.LandingSound))
		{
			UGameplayStatics::PlaySoundAtLocation(Context, Settings.LandingSound, Point);
		}
	}
}

void UGA_AirMinefield::NetCopy_Landing(const FVector& Point) const
{
	RTSWeaponReplay::Landing(this, M_MinefieldSettings.DropSettings, Point);
}

void UGA_ResourceDrop::NetCopy_Landing(const FVector& Point) const
{
	RTSWeaponReplay::Landing(this, M_ResourceDropSettings.FallSettings, Point);
}

void UGA_AirMinefield::NetCopy_Release(const FVector& Start, const FVector& End, const float Late) const
{
	if (not (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld())) || Late >= M_MinefieldSettings.DropSettings.FallSeconds)
	{
		return;
	}
	if (auto* const Copy = GetWorld()->SpawnActor<AAirDroppedMine>(Start, (End - Start).Rotation()))
	{
		Copy->StartFall(Start, End, nullptr, 0, M_MinefieldSettings.DropSettings);
		Copy->NetCopy_Seek(Late);
	}
}

void UGA_ResourceDrop::NetCopy_Release(const FVector& Start, const FVector& End, const float Late) const
{
	if (not (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld())) || Late >= M_ResourceDropSettings.FallSettings.FallSeconds)
	{
		return;
	}
	if (auto* const Copy = GetWorld()->SpawnActor<AParachutedResourcePayload>(Start, (End - Start).Rotation()))
	{
		Copy->StartFall(Start, End, nullptr, M_ResourceDropSettings);
		Copy->NetCopy_Seek(Late);
	}
}
